// The player, the verbs (prune, water, pick, inspect), the day and the night step.
#include "Orchard.h"
#include "TreeMesh.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ho {

namespace {

constexpr float kReach = 2.8f;        // hands, shears and can
constexpr float kLookReach = 16.0f;   // things you can study from a distance
constexpr float kShearsMaxRadius = 0.045f;
constexpr float kCanPerSecond = 0.45f;  // a full can empties in a little over 2 s
constexpr float kWaterPerCan = 25.0f;   // GDD: a full can adds 25
constexpr int kBasketSize = 30;         // GDD: a crate holds 30

// +-1.5 semitones and +-2 dB for real one-shots (board 08); made things get none.
constexpr float kRealPitch = 0.09f;
constexpr float kRealVolume = 0.23f;

bool raySphere(const vec3& o, const vec3& d, const vec3& c, float r, float& t) {
    const vec3 oc = o - c;
    const float b = glm::dot(oc, d), cc = glm::dot(oc, oc) - r * r;
    const float h = b * b - cc;
    if (h < 0.0f) return false;
    t = -b - std::sqrt(h);
    if (t < 0.0f) t = -b + std::sqrt(h);
    return t >= 0.0f;
}

quat yawPitch(float yaw, float pitch) {
    return glm::angleAxis(yaw, math::kUp) * glm::angleAxis(pitch, math::kRight);
}

} // namespace

bool OrchardScene::flag(const std::string& f) const { return std::find(m_flags.begin(), m_flags.end(), f) != m_flags.end(); }
void OrchardScene::setFlag(const std::string& f) {
    if (!flag(f)) m_flags.push_back(f);
}

SoundRef OrchardScene::sound(const std::string& path) {
    SoundRef& s = (*m_sounds)[path];
    if (!s) s = app().audio().loadCached("audio/" + path + ".ogg");
    return s;
}

// Decoding a music track takes a few hundred milliseconds, so it never happens on the frame
// that wants it.
bool OrchardScene::soundReady(const std::string& path) {
    const auto [it, fresh] = m_sounds->try_emplace(path);
    if (!fresh) return it->second != nullptr;
    auto decoded = std::make_shared<SoundRef>();
    app().jobs().submit([decoded, file = assets::path("audio/" + path + ".ogg")] { *decoded = Audio::loadFile(file); },
                        [decoded, path, sounds = m_sounds] {
                            SoundRef& s = (*sounds)[path];
                            if (!s) s = *decoded;
                        });
    return false;
}

void OrchardScene::preloadSounds() {
    for (const char* folder : {"sfx", "ui", "hints", "burr", "ambience"}) {
        int count = 0;
        char** files = SDL_GlobDirectory((assets::root() + "audio/" + folder).c_str(), "*.ogg", 0, &count);
        for (int i = 0; i < count; ++i) {
            const std::string file = files[i];
            soundReady(std::string(folder) + "/" + file.substr(0, file.size() - 4));
        }
        SDL_free(files);
    }
}

std::vector<SoundRef> OrchardScene::takes(const std::string& stem, int count) {
    std::vector<SoundRef> out;
    for (int i = 1; i <= count; ++i) {
        char name[160];
        std::snprintf(name, sizeof(name), "%s_%02d", stem.c_str(), i);
        if (SoundRef s = sound(name)) out.push_back(s);
    }
    return out;
}

// Real things vary: a random take, pitch and level every time.
void OrchardScene::playReal(const std::vector<SoundRef>& variants, const vec3& at, float volume) {
    if (variants.empty()) return;
    app().audio().play3D(SoundGroup{variants}, at,
                         {.volume = volume, .volumeVariation = kRealVolume, .pitchVariation = kRealPitch, .maxDistance = 30.0f});
}

void OrchardScene::playRealUi(const std::vector<SoundRef>& variants, float volume) {
    if (variants.empty()) return;
    app().audio().play(SoundGroup{variants}, {.volume = volume, .bus = Bus::Voice, .volumeVariation = 0.1f, .pitchVariation = 0.03f});
}

void OrchardScene::onEnter() {
    app().setDebugOverlayVisible(false); // F3 brings the engine stats back
    camera.fovY = glm::radians(m_fov);
    camera.nearPlane = 0.05f;
    camera.farPlane = 1600.0f; // the far mountains
    environment.sky = true;
    environment.sun = true;
    environment.sunShadows = true;
    environment.fog = true;
    environment.fogNoise = 0.0f;
    environment.sunVolumetric = 0.3f;
    environment.shadowDistance = 60.0f;
    PostProcess& pp = environment.post;
    pp.tonemapper = Tonemapper::ACES; // deep shadows and full colours; AgX greys them
    pp.exposure = 1.3f;
    pp.contrast = 1.05f;
    // As the Painted storybook mockup: rich colour, warm highlights, a little cool in the
    // shadows, gentle ink.
    pp.saturation = 1.12f;
    pp.temperature = 0.05f; // more turns the evening sky green
    pp.highlightTint = vec3(0.05f, 0.025f, 0.0f);
    pp.shadowTint = vec3(0.0f, 0.012f, 0.03f);
    pp.inkLines = 0.45f;
    pp.pigmentEdges = 0.3f;
    pp.bloomIntensity = 0.1f;
    pp.vignette = 0.06f;
    pp.filmGrain = 0.0f;
    pp.chromaticAberration = 0.0f;
    pp.sharpen = 0.0f;
    pp.painterly = 1.0f;
    pp.brushSize = 7.0f;
    pp.detail = 0.85f; // small strokes on the leaves and flowers
    pp.paperGrain = 0.35f;

    preloadSounds();
    buildWorld();
    // Reflections come from one spot above the yard. Following the camera would redraw the whole
    // hill six times over in a single frame every three metres walked: a stutter at every step.
    environment.probeFollowsCamera = false;
    environment.probePosition = vec3(0.0f, ground(0.0f, 12.0f) + 5.0f, 12.0f);
    buildBurr();
    buildHints();
    loadSettings();
    buildHud();
    m_body = std::make_unique<CharacterController>(physics(), vec3(1.5f, ground(1.5f, 36.0f) + 0.1f, 36.0f));
    m_yaw = 0.0f;
    m_pitch = 0.02f;

    const bool hasSave = !m_opt.newGame && SDL_GetPathInfo(savePath().c_str(), nullptr);
    if (m_opt.selftest || m_opt.noTitle || m_opt.shot >= 0 || m_opt.startDay >= 0)
        startGame(hasSave && m_opt.startDay < 0 && !m_opt.selftest && m_opt.shot < 0);
    else
        showTitle(hasSave);
    updateEnvironment();
}

void OrchardScene::onExit() {
    if (m_playing && !m_opt.selftest && m_opt.shot < 0) saveGame();
    saveSettings();
    // The title page may come next (the Esc menu): it starts quiet.
    app().audio().stopAllSounds();
    app().audio().stopMusic(1.0f);
    app().audio().stopAmbience(1.0f);
    app().window().setRelativeMouse(false);
}

void OrchardScene::startGame(bool fromSave) {
    if (!fromSave || !loadGame()) {
        m_cal = Calendar{};
        if (m_opt.startDay > 0) {
            for (int d = 0; d < m_opt.startDay; ++d) advanceDay();
            m_hasShears = m_hasCan = true;
            m_canWater = 1.0f;
            setFlag("note");
        }
        m_cal.seconds = 20.0f;
        if (m_opt.startHour >= 5.0f) {
            // Find the seconds that put the clock at that hour.
            for (float s = 0.0f; s < kDaySeconds; s += 1.0f) {
                Calendar c = m_cal;
                c.seconds = s;
                if (c.clockHours() >= m_opt.startHour) {
                    m_cal.seconds = s;
                    break;
                }
            }
        }
    }
    refreshAllTrees();
    m_playing = true;
    if (m_opt.tool == 2 && m_hasShears) m_tool = Tool::Shears;
    if (m_opt.tool == 3 && m_hasCan) m_tool = Tool::Can;
    if (m_page) {
        m_page->remove();
        m_page = nullptr;
    }
    if (!m_opt.selftest && m_opt.shot < 0) app().window().setRelativeMouse(true);
    m_beltShown = 4.0f;
    if (m_cal.day == 0 && !flag("arrived")) {
        setFlag("arrived");
        caption("The last orchard still bearing fruit. Nobody asked you to come.", 6.0f);
    }
}

// --- One night ---------------------------------------------------------------------------

std::vector<std::string> OrchardScene::advanceDay() {
    std::vector<std::string> notes;
    const Season season = m_cal.season();
    const int dos = m_cal.dayOfSeason();
    NightContext ctx;
    ctx.dayOfYear = dayOfYear();
    ctx.season = season;
    // Weather (board 03a): spring rain, a summer drought on days 4-6, frost on spring night 4.
    Rng weather(static_cast<uint32_t>(m_cal.day) * 7919u + 3u);
    ctx.rain = season == Season::Spring ? weather.uniform() < 0.25f : season == Season::Summer ? weather.uniform() < 0.1f
                                                                                                : weather.uniform() < 0.3f;
    ctx.drought = season == Season::Summer && dos >= 4 && dos <= 6;
    if (ctx.drought) ctx.rain = false;
    const bool frost = season == Season::Spring && dos == 4 && m_cal.year() == 1;
    if (ctx.rain) notes.push_back("It rained in the night.");
    if (ctx.drought && dos == 4) notes.push_back("A dry wind. The soil is pale by morning.");
    if (frost) notes.push_back("Frost on the blossom at first light.");

    const float saplingBefore = m_saplingIndex >= 0 ? m_trees[static_cast<size_t>(m_saplingIndex)].tree.water : 0.0f;
    float thirsty = 0.0f;
    int interactive = 0;
    for (TreeSlot& s : m_trees) {
        if (!s.interactive) {
            s.tree.water = 70.0f; // the Old Grove never wants for anything
            s.tree.health = 100.0f;
            continue;
        }
        nightly(s.tree, ctx, m_rng);
        if (frost) s.tree.health = std::max(0.0f, s.tree.health - 0.0f); // frost hits the blossom, not the tree
        ++interactive;
        thirsty += s.tree.water < 35.0f ? 1.0f : 0.0f;
        s.meshDirty = true;
    }
    if (m_saplingIndex >= 0) {
        const float after = m_trees[static_cast<size_t>(m_saplingIndex)].tree.water;
        if (saplingBefore < 30.0f && after >= 25.0f && !flag("sapling_lifted")) {
            setFlag("sapling_lifted");
            notes.push_back("The sapling by the trough has lifted its leaves.");
            addNote("Watered the sapling by the trough. By morning it stood up.");
        }
    }
    if (thirsty >= 3) notes.push_back("Leaves are dull along the row. They want water.");
    // Blossom sets on the last night of bloom: bees within 30 m of a hive, frost-tender Hob's Scarlet.
    if (season == Season::Spring && dos == 7) {
        int set = 0, trees = 0;
        for (TreeSlot& s : m_trees) {
            if (!s.interactive || s.tree.age < 3.0f) continue;
            float bees = 0.5f;
            for (const vec3& k : m_skeps)
                if (glm::distance(vec2(k.x, k.z), vec2(s.base.x, s.base.z)) < 30.0f) bees = 1.0f;
            const float frostSurvival = s.tree.variety == 2 ? 0.55f : 0.85f;
            set += setFruit(s.tree, bees, frostSurvival, m_rng);
            ++trees;
            s.meshDirty = true;
        }
        notes.push_back("The blossom has set: about " + std::to_string(set) + " fruit across " + std::to_string(trees) + " trees.");
        addNote("Fruit has set along the row. The trees nearest the hives set heavier.");
    }
    // The next day.
    ++m_cal.day;
    if (m_cal.day >= kTotalDays) m_cal.day = kTotalDays - 1;
    if (m_cal.season() != season) {
        for (TreeSlot& s : m_trees) {
            seasonStep(s.tree, m_cal.season(), m_rng);
            s.meshDirty = true;
        }
        for (TreeSlot& s : m_decor) seasonStep(s.tree, m_cal.season(), m_rng);
        switch (m_cal.season()) {
        case Season::Summer: notes.push_back("Summer. The fruitlets are swelling."); break;
        case Season::Autumn: notes.push_back("Autumn. The first fruit is colouring."); break;
        case Season::Winter: notes.push_back("Winter. The last fruit fell in the night; the row is bare."); break;
        case Season::Spring: notes.push_back("Spring again. New shoots on every tip."); break;
        }
    }
    if (m_cal.season() == Season::Spring && m_cal.dayOfSeason() == 3) notes.push_back("The blossom is out.");
    if (m_cal.season() == Season::Autumn && m_cal.dayOfSeason() == 2) notes.push_back("The Linnet Pippins are ripe enough to pick.");
    // Day 3, night: Burr follows you home and eats from the tin (board 03d).
    if (m_cal.day == 3 && !flag("burr_adopts")) {
        setFlag("burr_adopts");
        notes.push_back("The old grey dog followed you home and ate from the tin. Mabry's collar tag says Burr.");
        addNote("The dog came home with me. Burr, says the tag.");
    }
    (void)interactive;
    return notes;
}

// --- Player ------------------------------------------------------------------------------

void OrchardScene::fixedUpdate(float dt) {
    if (!m_body) return;
    Input& in = app().input();
    vec3 wish{0.0f};
    if (m_playing && !m_inputLocked && !m_sleeping && m_opt.shot < 0) {
        const float fwd = in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W), side = in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D);
        vec2 stick = in.leftStick();
        const vec3 f{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)}, r{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
        vec3 dir = f * (fwd - stick.y) + r * (side + stick.x);
        if (glm::length(dir) > 1.0f) dir = glm::normalize(dir);
        const bool run = in.held(SDL_SCANCODE_LSHIFT) || in.held(SDL_GAMEPAD_BUTTON_LEFT_STICK);
        float speed = run ? tuning.move.runSpeed : tuning.move.walkSpeed;
        if (m_cal.phase() == Phase::Night) speed *= tuning.move.nightSpeed;
        if (m_inspecting) speed *= tuning.move.leanSpeed;
        wish = dir * speed;
    }
    applyMoveTuning();
    m_body->fixedUpdate(wish, false, dt);
    m_stillTime = glm::length(wish) < 0.1f ? m_stillTime + dt : 0.0f;
}

// The controller takes its settings when it is made: a changed one gets a new controller in place.
void OrchardScene::applyMoveTuning() {
    CharacterSettings want = m_body->settings();
    want.acceleration = tuning.move.acceleration;
    want.stepHeight = tuning.move.stepHeight;
    want.maxSlopeDegrees = tuning.move.maxSlope;
    want.gravityScale = tuning.move.gravity;
    const CharacterSettings& now = m_body->settings();
    if (want.acceleration == now.acceleration && want.stepHeight == now.stepHeight && want.maxSlopeDegrees == now.maxSlopeDegrees &&
        want.gravityScale == now.gravityScale)
        return;
    const vec3 feet = m_body->feet(), velocity = m_body->velocity();
    m_body = std::make_unique<CharacterController>(physics(), feet, want);
    m_body->setFeet(feet); // finds the ground it stands on
    m_body->setVelocity(velocity);
}

// Puts the camera at the eye. The feet follow every facet of the ground and jump up steps, so
// their height is smoothed; sideways the eye stays exactly on them.
void OrchardScene::placeEye(const vec3& feet, float dt) {
    const ViewTuning& view = tuning.view;
    constexpr float kMostLag = 0.3f; // metres the eye may be above or below where it belongs
    if (!m_eyeSettled || view.heightSmoothing <= 0.0f) m_eyeGround = feet.y;
    else m_eyeGround = std::clamp(math::damp(m_eyeGround, feet.y, 1.0f / view.heightSmoothing, dt), feet.y - kMostLag, feet.y + kMostLag);
    m_eyeSettled = true;
    camera.rotation = yawPitch(m_yaw, m_pitch);
    camera.position = vec3(feet.x, m_eyeGround + view.eyeHeight + std::sin(m_bob) * view.bobHeight * m_bobAmount, feet.z) +
                      camera.right() * (std::sin(m_bob * 0.5f) * view.bobSide * m_bobAmount);
}

void OrchardScene::render(Renderer& renderer, float alpha) {
    if (m_body && m_opt.shot < 0) {
        placeEye(m_body->interpolatedFeet(alpha), m_frameDt);
        m_frameDt = 0.0f;
    } else if (m_opt.shot >= 0) {
        // Fixed cameras for screenshots: {eye x, z, height above ground}, {target x, z, height above ground}.
        struct Shot {
            vec3 eye, target;
        };
        static constexpr Shot shots[] = {
            {{-27.0f, 9.0f, 1.7f}, {-6.0f, 1.0f, 2.2f}},   // the Lower Row from the path
            {{-12.6f, 6.2f, 1.6f}, {-11.2f, 2.0f, 2.0f}},  // the choked third tree
            {{2.0f, 6.5f, 1.7f}, {10.0f, 15.0f, 1.8f}},    // the house, the trough and the sapling
            {{0.5f, -26.0f, 1.7f}, {1.0f, -40.0f, 1.8f}},  // the Old Grove gate
            {{-38.0f, 34.0f, 16.0f}, {-2.0f, -2.0f, 0.0f}}, // the hill from above
            {{-12.6f, -5.2f, 1.6f}, {-14.25f, -10.5f, 0.9f}}, // the bee wall
            {{0.6f, -31.6f, 1.5f}, {2.2f, -34.2f, 0.5f}},    // Burr at the gate
            {{6.2f, 15.2f, 1.7f}, {9.7f, 16.6f, 1.4f}},      // the door, the note and the shears
            {{-9.0f, 3.5f, 1.7f}, {6.0f, 70.0f, -2.0f}},      // down the lower rows to the valley (the mockup's view)
        };
        const Shot& sh = shots[std::min<size_t>(static_cast<size_t>(m_opt.shot), std::size(shots) - 1)];
        const vec3 eye{sh.eye.x, ground(sh.eye.x, sh.eye.y) + sh.eye.z, sh.eye.y};
        const vec3 target{sh.target.x, ground(sh.target.x, sh.target.y) + sh.target.z, sh.target.y};
        const vec3 d = glm::normalize(target - eye);
        camera.position = eye;
        camera.rotation = yawPitch(std::atan2(-d.x, -d.z), std::asin(std::clamp(d.y, -1.0f, 1.0f)));
    }
    updateLods();
    updateHeldTool(0.0f);
    Scene::render(renderer, alpha);
}

void OrchardScene::updatePlayer(float dt) {
    Input& in = app().input();
    m_frameDt = dt;
    if (m_body) { // steps taken since the last frame, for the bob
        const float speed = glm::length(vec2(m_body->velocity().x, m_body->velocity().z));
        m_bob += speed * dt * math::kTau / std::max(tuning.view.bobStride, 0.1f);
        m_bobAmount = math::damp(m_bobAmount, std::min(speed / 3.0f, 1.6f), 8.0f, dt);
    }
    m_sway *= std::exp(-tuning.hand.swayReturn * dt);
    if (!m_playing || m_inputLocked || m_sleeping || m_opt.shot >= 0) {
        m_lookOwed = vec2(0.0f);
        return;
    }
    const ViewTuning& view = tuning.view;
    const float sens = glm::radians(view.mouseSpeed) * (m_inspecting ? view.leanMouse : 1.0f);
    m_lookOwed -= in.mouseDelta() * sens;
    const vec2 turn = m_lookOwed * (view.lookSmoothing > 0.0f ? 1.0f - std::exp(-dt / view.lookSmoothing) : 1.0f);
    m_lookOwed -= turn;
    const vec2 rs = in.rightStick();
    const vec2 before{m_yaw, m_pitch};
    m_yaw += turn.x - rs.x * 2.6f * dt;
    m_pitch = std::clamp(m_pitch + turn.y - rs.y * 2.0f * dt, -1.4f, 1.4f);
    m_sway = glm::clamp(m_sway + vec2(m_yaw, m_pitch) - before, vec2(-0.5f), vec2(0.5f));
    // Inspect: hold right mouse (or LT) to lean in and study; time slows a little.
    const bool inspect = in.held(MouseButton::Right) || in.leftTrigger() > 0.5f;
    if (inspect && !m_inspecting) {
        m_inspecting = true;
        m_inspectTime = 0.0f;
        m_inspectNoted = false;
        m_inspectKey.clear();
    } else if (!inspect) {
        m_inspecting = false;
    }
    m_fov = math::damp(m_fov, m_inspecting ? view.leanFov : view.fov, view.leanRate, dt);
    camera.fovY = glm::radians(m_fov);
    // Tools: 1-3, the wheel, or the shoulder buttons.
    const Tool held = m_tool;
    if (in.pressed(SDL_SCANCODE_1)) m_tool = Tool::Hands;
    if (in.pressed(SDL_SCANCODE_2) && m_hasShears) m_tool = Tool::Shears;
    if (in.pressed(SDL_SCANCODE_3) && m_hasCan) m_tool = Tool::Can;
    int step = 0;
    if (in.wheelDelta() > 0.0f || in.pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) step = 1;
    if (in.wheelDelta() < 0.0f || in.pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) step = -1;
    if (step != 0) {
        std::vector<Tool> owned{Tool::Hands};
        if (m_hasShears) owned.push_back(Tool::Shears);
        if (m_hasCan) owned.push_back(Tool::Can);
        auto it = std::find(owned.begin(), owned.end(), m_tool);
        int i = static_cast<int>(it - owned.begin()) + step;
        i = (i + static_cast<int>(owned.size())) % static_cast<int>(owned.size());
        m_tool = owned[static_cast<size_t>(i)];
    }
    if (m_tool != held) m_beltShown = 3.0f;
}

// --- Aim: what the centre of the screen is on ---------------------------------------------

void OrchardScene::updateAim() {
    m_aim = AimThing::None;
    m_aimTree = m_aimLimb = m_aimFruit = -1;
    if (!m_playing) return;
    const vec3 o = camera.position, d = camera.forward();
    float best = kLookReach;
    auto consider = [&](AimThing thing, const vec3& c, float r, float reach) {
        float t = 0.0f;
        if (raySphere(o, d, c, r, t) && t < best && t < reach) {
            best = t;
            m_aim = thing;
            m_aimTree = m_aimLimb = m_aimFruit = -1;
            return true;
        }
        return false;
    };
    // Trees: limbs and fruit, in tree space.
    for (size_t i = 0; i < m_trees.size(); ++i) {
        const TreeSlot& s = m_trees[i];
        if (glm::distance(o, s.base) > (s.interactive ? 7.0f : 30.0f) * s.scale) continue;
        const mat4 toWorld = treeMatrix(s);
        const mat4 inv = glm::inverse(toWorld);
        const vec3 lo = vec3(inv * vec4(o, 1.0f));
        const vec3 ld = glm::normalize(vec3(inv * vec4(d, 0.0f)));
        float t = 0.0f;
        const int limb = pickLimb(s.tree, lo, ld, best / s.scale, &t);
        if (limb >= 0 && t * s.scale < best) {
            best = t * s.scale;
            m_aim = s.interactive ? (static_cast<int>(i) == m_saplingIndex ? AimThing::Sapling : AimThing::Limb) : AimThing::Tree;
            m_aimTree = static_cast<int>(i);
            m_aimLimb = limb;
            m_aimFruit = -1;
        }
        if (!s.interactive) continue;
        for (size_t f = 0; f < s.tree.fruit.size(); ++f) {
            if (s.tree.fruit[f].picked) continue;
            const vec3 p = vec3(toWorld * vec4(fruitPosition(s.tree, s.tree.fruit[f]), 1.0f));
            float ft = 0.0f;
            if (raySphere(o, d, p, 0.09f, ft) && ft < best + 0.15f && ft < kReach + 0.4f) {
                best = std::min(best, ft);
                m_aim = AimThing::Fruit;
                m_aimTree = static_cast<int>(i);
                m_aimFruit = static_cast<int>(f);
                m_aimLimb = -1;
            }
        }
    }
    consider(AimThing::Door, m_houseDoor + vec3(0, 1.2f, 0), 0.9f, 4.0f);
    consider(AimThing::Trough, m_trough + vec3(0, 0.5f, 0), 0.9f, 4.0f);
    consider(AimThing::Crate, m_crate + vec3(0.3f, 0.3f, 0), 0.7f, 4.0f);
    consider(AimThing::Bird, m_birdPost + vec3(0, 0.12f, 0), 0.45f, kLookReach);
    for (const vec3& k : m_skeps) consider(AimThing::Skep, k + vec3(0, 0.7f, 0), 0.6f, 9.0f);
    consider(AimThing::Grave, m_grave + vec3(0, 0.6f, 0), 0.9f, kLookReach);
    consider(AimThing::Gate, m_gate + vec3(0, 1.0f, 0), 1.3f, 4.0f);
    if (m_burr != kNullEntity) consider(AimThing::Burr, m_burrPos + vec3(0, 0.45f, 0), 0.55f, 4.0f);
    m_aimDist = best;
}

// --- Tools ---------------------------------------------------------------------------------

void OrchardScene::updateTools(float dt) {
    Input& in = app().input();
    if (!m_playing || m_inputLocked || m_sleeping) return;
    const bool use = in.held(MouseButton::Left) || in.rightTrigger() > 0.5f;
    const bool usePressed = in.pressed(MouseButton::Left) || in.pressed(SDL_GAMEPAD_BUTTON_EAST);
    const bool interact = in.pressed(SDL_SCANCODE_E) || in.pressed(SDL_GAMEPAD_BUTTON_SOUTH);
    if (in.pressed(SDL_SCANCODE_J) || in.pressed(SDL_GAMEPAD_BUTTON_BACK)) {
        openAlmanac(true);
        return;
    }
    // Interact with what is in front of you (E, or the left button with bare hands).
    if (interact || (usePressed && m_tool == Tool::Hands && m_aim != AimThing::Fruit)) {
        switch (m_aim) {
        case AimThing::Door:
            if (!flag("note")) {
                showNote();
            } else if (m_cal.evening()) {
                sleep(false);
            } else {
                caption("Too early to turn in. The house can wait for evening.");
            }
            break;
        case AimThing::Trough:
            if (!m_hasCan) {
                m_hasCan = true;
                m_tool = Tool::Can;
                m_canWater = 1.0f;
                m_beltShown = 4.0f;
                caption("A full can, left by the trough as if someone meant to come back for it.");
                playReal({sound("sfx/sfx_crate_set")}, m_trough, 0.5f);
            } else {
                m_canWater = 1.0f;
                caption("The can is full.", 2.0f);
                app().audio().play3D(sound("sfx/sfx_water_pour"), m_trough, {.volume = 0.4f, .pitch = 0.8f, .pitchVariation = kRealPitch});
            }
            break;
        case AimThing::Crate:
            if (m_basket > 0) {
                m_crates += (m_basket + kBasketSize - 1) / kBasketSize;
                addNote("Set " + std::to_string(m_basket) + " fruit in the crates by the house.");
                caption("Into the crate. " + std::to_string(m_basket) + " fruit.", 3.0f);
                m_basket = 0;
                playReal({sound("sfx/sfx_crate_set")}, m_crate, 0.8f);
            } else {
                caption("Empty crates, stacked square, every corner true.");
            }
            break;
        case AimThing::Grave: caption("Mabry Holm, keeper. The gate is locked."); break;
        case AimThing::Gate: caption("Locked. Through the bars, the Old Grove: enormous, very old, and perfect."); break;
        case AimThing::Burr:
            if (m_burrMode == BurrMode::Follow) {
                caption("Burr leans into your hand.", 2.5f);
                playReal(takes("burr/burr_sigh", 2), m_burrPos, 0.9f);
                m_burrWag = 2.0f;
            } else {
                caption("The old dog steps back. Not yet.", 2.5f);
            }
            break;
        default: break;
        }
    }
    // Shears: hold to see the cut, release to cut.
    if (m_tool == Tool::Shears) {
        const bool onLimb = (m_aim == AimThing::Limb || m_aim == AimThing::Sapling) && m_aimDist <= kReach && m_aimLimb > 0;
        if (use && onLimb) {
            m_cutHeld = true;
            if (m_previewTree != m_aimTree || m_previewLimb != m_aimLimb) {
                if (m_cutPreview != kNullEntity) world().destroy(m_cutPreview);
                m_cutPreview = kNullEntity;
                m_previewTree = m_aimTree;
                m_previewLimb = m_aimLimb;
                const TreeSlot& s = m_trees[static_cast<size_t>(m_aimTree)];
                const std::vector<int> sub = subtree(s.tree, m_aimLimb);
                MeshData m = branchMesh(s.tree, &sub);
                for (Vertex& v : m.vertices) v.position += v.normal * 0.012f;
                m_cutPreview = world().create(Transform{}, "Cut preview");
                Material mat{vec4(1.0f, 0.93f, 0.7f, 1.0f)};
                mat.emissive = vec3(1.0f, 0.85f, 0.5f);
                mat.emissiveIntensity = 0.6f;
                mat.castShadows = false;
                world().add<MeshRenderer>(m_cutPreview, app().renderer().createMesh(m), mat);
                world().setParent(m_cutPreview, s.root, false);
            }
        } else if (!use && m_cutHeld) {
            m_cutHeld = false;
            if (onLimb && m_previewTree == m_aimTree && m_previewLimb == m_aimLimb)
                onCut(m_trees[static_cast<size_t>(m_aimTree)], m_aimLimb);
        }
        if (!use || !onLimb) {
            if (m_cutPreview != kNullEntity) world().destroy(m_cutPreview);
            m_cutPreview = kNullEntity;
            m_previewTree = m_previewLimb = -1;
            if (!use) m_cutHeld = false;
        }
    } else if (m_cutPreview != kNullEntity) {
        world().destroy(m_cutPreview);
        m_cutPreview = kNullEntity;
        m_previewTree = m_previewLimb = -1;
    }
    // Can: hold to pour on the tree in front of you.
    const bool aimingTree = (m_aim == AimThing::Limb || m_aim == AimThing::Sapling || m_aim == AimThing::Fruit) && m_aimTree >= 0 &&
                            m_trees[static_cast<size_t>(m_aimTree)].interactive;
    if (m_tool == Tool::Can && use && aimingTree && glm::distance(camera.position, m_trees[static_cast<size_t>(m_aimTree)].base) < 3.6f) {
        if (m_canWater <= 0.0f) {
            if (usePressed) caption("The can is empty. The trough is by the house.", 2.5f);
        } else {
            TreeSlot& s = m_trees[static_cast<size_t>(m_aimTree)];
            const float poured = std::min(m_canWater, kCanPerSecond * dt);
            m_canWater -= poured;
            s.tree.water = std::min(100.0f, s.tree.water + poured * kWaterPerCan);
            s.pourGlow = 3.0f;
            m_pourTime += dt;
            if (m_pourVoice == kNoVoice)
                m_pourVoice = app().audio().play3D(sound("sfx/sfx_water_pour"), s.base + vec3(0, 0.3f, 0),
                                                   {.volume = 0.7f, .volumeVariation = kRealVolume, .pitchVariation = kRealPitch, .fadeIn = 0.1f});
            if (m_canWater <= 0.0f) caption("Empty. " + readTree(s), 3.0f);
            if (m_aimTree == m_saplingIndex && s.tree.water >= 25.0f && !flag("sapling_watered")) {
                setFlag("sapling_watered");
                s.meshDirty = true;
                caption("The sapling drinks. Its leaves begin to lift.", 3.5f);
            }
            if (static_cast<int>((s.tree.water + 4.9f) / 5.0f) != static_cast<int>((s.tree.water - poured * kWaterPerCan + 4.9f) / 5.0f))
                refreshTree(s);
        }
    } else if (m_pourVoice != kNoVoice) {
        app().audio().stop(m_pourVoice, 0.25f);
        m_pourVoice = kNoVoice;
        if (m_pourTime > 0.3f) addNote("Watered " + (m_aimTree >= 0 ? m_trees[static_cast<size_t>(m_aimTree)].label : std::string("a tree")) + ".");
        m_pourTime = 0.0f;
    }
    // Hands: tap to twist a fruit free.
    if (m_tool == Tool::Hands && usePressed && m_aim == AimThing::Fruit && m_aimDist <= kReach + 0.4f)
        pickFruit(m_trees[static_cast<size_t>(m_aimTree)], m_aimFruit);
    // Inspect: after 2 s on something worth noting, a pencil scratch and an unmarked sketch.
    if (m_inspecting) {
        std::string key;
        switch (m_aim) {
        case AimThing::Bird: key = "bird"; break;
        case AimThing::Skep: key = "skep"; break;
        case AimThing::Grave: key = "grave"; break;
        case AimThing::Limb:
        case AimThing::Sapling:
        case AimThing::Fruit:
        case AimThing::Tree: key = "tree:" + std::to_string(m_aimTree); break;
        case AimThing::Burr: key = "burr"; break;
        default: break;
        }
        if (key != m_inspectKey) {
            m_inspectKey = key;
            m_inspectTime = 0.0f;
            m_inspectNoted = false;
        }
        m_inspectTime += dt;
        if (!key.empty() && m_inspectTime >= 2.0f && !m_inspectNoted) {
            m_inspectNoted = true;
            inspectFinished();
        }
    }
}

void OrchardScene::onCut(TreeSlot& slot, int limb) {
    const float r = slot.tree.radius[static_cast<size_t>(limb)];
    if (r > kShearsMaxRadius) {
        caption("Too thick for the shears. That wants a saw.", 3.0f);
        return;
    }
    const StructureReport before = evaluateStructure(slot.tree);
    const std::vector<int> sub = subtree(slot.tree, limb);
    dropCutLimb(slot, sub);
    playReal(takes("sfx/sfx_shears_snip", 3), slot.base + vec3(0, 1.5f, 0), 0.9f); // take 4 has a weak transient
    cut(slot.tree, limb);
    slot.meshDirty = true;
    refreshTree(slot);
    const StructureReport after = evaluateStructure(slot.tree);
    if (after.crossings.size() < before.crossings.size()) caption("Rubbing limbs, gone. The tree breathes a little.", 2.5f);
    else if (after.centre.size() < before.centre.size()) caption("The centre opens to the light.", 2.5f);
    else if (after.score < before.score - 0.5f) caption("Hm. That was wood worth keeping.", 2.5f);
    if (cutFraction(slot.tree) > 0.3f && !flag("overcut:" + slot.label)) {
        setFlag("overcut:" + slot.label);
        caption("That's a lot off one tree in a year. It will cost next year's buds.", 4.0f);
    }
    // Day 1, morning: the choked tree. Clearing it opens the view over the Lower Rows.
    if (&slot == &m_trees[static_cast<size_t>(m_chokedIndex)] && after.crossings.empty() && !flag("choked_cleared")) {
        setFlag("choked_cleared");
        caption("The last crossing limb comes away, and the view opens over the Lower Rows.", 5.0f);
        addNote("Opened up the third tree. Mabry would have done it years ago; someone stopped.");
    }
}

void OrchardScene::dropCutLimb(TreeSlot& slot, const std::vector<int>& limbs) {
    // The cut piece falls with physics: its own mesh around the cut point, a convex hull body.
    const vec3 cutPoint = slot.tree.start[static_cast<size_t>(limbs.front())];
    MeshData wood = branchMesh(slot.tree, &limbs, cutPoint);
    MeshData leafy = clumpMesh(slot.tree, std::max(slot.shownLeaves, 0.0f), slot.shownDroop, slot.tree.age < 3.0f ? 0.2f : 0.36f, 1u,
                               &limbs, cutPoint);
    if (wood.vertices.size() < 4) return;
    const vec3 worldPoint = vec3(treeMatrix(slot) * vec4(cutPoint, 1.0f));
    const quat rot = glm::angleAxis(slot.yaw, math::kUp);
    Entity piece = world().create(Transform{worldPoint, rot, vec3(slot.scale)}, "Cut limb");
    Material bark = world().get<MeshRenderer>(slot.bark).material;
    world().add<MeshRenderer>(piece, app().renderer().createMesh(wood), bark);
    if (!leafy.vertices.empty()) {
        Entity leaves = world().create("Cut limb leaves");
        world().add<MeshRenderer>(leaves, app().renderer().createMesh(leafy), world().get<MeshRenderer>(slot.leaves).material);
        world().setParent(leaves, piece, false);
    }
    RigidBody body;
    body.type = RigidBody::Type::Dynamic;
    body.mass = 1.5f + 2.0f * static_cast<float>(limbs.size());
    body.angularDamping = 0.4f;
    body.collidesWith = kLayerAll;
    world().add<RigidBody>(piece, body);
    world().add<CollisionShape>(piece, CollisionShape::convexHull(wood));
    tweens.after(40.0f, [this, piece] {
        if (world().valid(piece)) world().destroyWithChildren(piece);
    });
}

void OrchardScene::pickFruit(TreeSlot& slot, int index) {
    Fruit& f = slot.tree.fruit[static_cast<size_t>(index)];
    const vec3 at = vec3(treeMatrix(slot) * vec4(fruitPosition(slot.tree, f), 1.0f));
    if (ripeness(slot.tree, dayOfYear()) < 1.0f) {
        playReal({sound("sfx/sfx_apple_tear")}, at, 0.6f);
        caption("It resists, and the skin tears. Not ripe yet.", 2.5f);
        return;
    }
    if (m_basket >= kBasketSize) {
        caption("The basket is full. The crates are by the house.", 2.5f);
        return;
    }
    f.picked = true;
    if (Entity e = slot.fruit[static_cast<size_t>(index)]; e != kNullEntity) world().destroy(e);
    slot.fruit[static_cast<size_t>(index)] = kNullEntity;
    ++m_basket;
    ++m_picked[static_cast<size_t>(gradeFor(slot.tree))];
    playReal(takes("sfx/sfx_apple_pick", 3), at, 0.8f);
    if (m_basket == 1 && !flag("first_pick")) {
        setFlag("first_pick");
        addNote(std::string("First fruit of the year: ") + std::string(kVarieties[static_cast<size_t>(slot.tree.variety)].name) + ", " +
                std::string(gradeName(gradeFor(slot.tree))) + " grade.");
    }
}

// --- Reading a tree without a HUD (board 03b) ------------------------------------------------

std::string OrchardScene::readTree(const TreeSlot& s) const {
    const Tree& t = s.tree;
    const Variety& v = kVarieties[static_cast<size_t>(t.variety)];
    std::string out;
    if (!s.interactive) return "Older than anything else on the hill, and not a mark on it.";
    out = std::string(v.name) + (t.age < 3.0f ? ", a sapling. " : ", about " + std::to_string(static_cast<int>(t.age)) + " years. ");
    if (t.water < 20.0f) out += "Leaves hanging limp: badly thirsty. ";
    else if (t.water < 35.0f) out += "Leaves a little dull: thirsty. ";
    else if (t.water > 85.0f) out += "Soil dark and soaked. ";
    else out += "Leaves bright. ";
    if (t.health < 40.0f) out += "The bark is grey and tired. ";
    const StructureReport r = evaluateStructure(t);
    if (!r.crossings.empty()) out += "Limbs crossing in the middle. ";
    else if (!r.centre.empty()) out += "Something climbing up the centre. ";
    else if (t.age >= 3.0f) out += "Open, clean shape. ";
    if (t.fruitOnTree() > 0) {
        const float ripe = ripeness(t, dayOfYear());
        out += std::to_string(t.fruitOnTree()) + (ripe >= 1.0f ? " fruit, ripe." : ripe > 0.3f ? " fruit, colouring." : " fruitlets.");
    } else if (m_cal.season() == Season::Winter || m_cal.season() == Season::Spring) {
        out += t.buds > 60 ? "Fat fruit buds." : t.buds > 0 ? "A few fruit buds." : "No fruit buds to speak of.";
    }
    return out;
}

void OrchardScene::inspectFinished() {
    playRealUi(takes("sfx/sfx_pencil_scratch", 2), 0.6f);
    if (m_inspectKey.rfind("tree:", 0) == 0) {
        const int i = std::stoi(m_inspectKey.substr(5));
        const TreeSlot& s = m_trees[static_cast<size_t>(i)];
        caption(readTree(s), 6.0f);
        if (s.interactive) addNote("Looked over " + s.label + ". " + readTree(s));
        // Tier 1 hint: a trunk hums under your hand (OrchardHints.cpp plays it).
        if (glm::distance(camera.position - vec3(0, tuning.view.eyeHeight, 0), s.base) < 1.6f && s.interactive && !flag("sketch:hum")) {
            setFlag("sketch:hum");
            addNote("[sketch] A hand flat on bark. Three short lines for a sound.", true);
        }
        return;
    }
    if (m_inspectKey == "bird") {
        caption("A small brown bird on the post, singing. It sang that from there this morning, too.", 5.0f);
        if (!flag("sketch:bird")) {
            setFlag("sketch:bird");
            addNote("[sketch] The post by the wall, a bird on it, and a row of the same little marks above it, twice.", true);
        }
    } else if (m_inspectKey == "skep") {
        const bool bloom = m_cal.season() == Season::Spring && m_cal.dayOfSeason() >= 3 && m_cal.dayOfSeason() <= 7;
        caption(bloom ? "The bees are working the blossom. All of them on one note." : "Straw skeps, warm in the sun. Quiet.", 5.0f);
        if (bloom && !flag("sketch:bees")) {
            setFlag("sketch:bees");
            addNote("[sketch] A skep, and one long level line drawn out of it.", true);
        }
    } else if (m_inspectKey == "grave") {
        caption("MABRY HOLM, KEEPER. Moss in the letters. The grass on the mound is cut.", 5.0f);
        if (!flag("grave_read")) {
            setFlag("grave_read");
            addNote("Read the stone in the Old Grove through the bars. Mabry Holm, keeper.");
        }
    } else if (m_inspectKey == "burr") {
        caption("Grey round the muzzle, a burr caught in one ear. He watches you right back.", 4.0f);
    }
}

void OrchardScene::addNote(std::string text, bool sketch) {
    m_almanac.push_back({m_cal.day, std::move(text), sketch});
}

void OrchardScene::caption(std::string text, float seconds) {
    m_captionText = std::move(text);
    m_captionTime = seconds;
}

// --- The day -------------------------------------------------------------------------------

void OrchardScene::updateDay(float dt) {
    if (!m_playing || m_sleeping || m_inputLocked) return;
    m_cal.seconds += dt * tuning.light.daySpeed * (m_inspecting ? 0.5f : 1.0f);
    if (m_cal.midnight()) {
        caption("Burr noses at your hand and leads you home.", 4.0f);
        sleep(true);
    }
    for (TreeSlot& s : m_trees) s.pourGlow = std::max(0.0f, s.pourGlow - dt);
    // The dry sapling visibly lifts as soon as it has water.
    if (m_saplingIndex >= 0) {
        TreeSlot& sap = m_trees[static_cast<size_t>(m_saplingIndex)];
        const float droop = std::round(std::clamp((35.0f - sap.tree.water) / 30.0f, 0.0f, 1.0f) * 4.0f) / 4.0f;
        if (droop != sap.shownDroop) refreshTree(sap);
    }
}

void OrchardScene::sleep(bool ledHome) {
    if (m_sleeping) return;
    m_sleeping = true;
    if (m_pourVoice != kNoVoice) app().audio().stop(m_pourVoice, 0.2f);
    m_pourVoice = kNoVoice;
    app().audio().stopMusic(1.5f);
    if (!ledHome) playReal({sound("sfx/sfx_door_house")}, m_houseDoor, 0.8f);
    tweens.custom(1.2f, [this](float t) { m_dayFade = t; }).onComplete([this] { finishSleep(); });
}

void OrchardScene::finishSleep() {
    const int before = m_cal.day;
    std::vector<std::string> notes = advanceDay();
    refreshAllTrees();
    m_cal.seconds = 0.0f;
    m_body->setFeet(m_houseDoor + vec3(-1.6f, 0.1f, 0.0f));
    m_eyeSettled = false;
    m_yaw = glm::radians(90.0f);
    m_pitch = 0.0f;
    m_burrPos = m_houseDoor + vec3(-1.6f, 0.0f, 1.2f);
    if (!m_opt.selftest) saveGame();
    char title[96];
    std::snprintf(title, sizeof(title), "%s, day %d. Year %d.", std::string(seasonName(m_cal.season())).c_str(), m_cal.dayOfSeason(), m_cal.year());
    if (notes.empty()) notes.push_back("A quiet night. The row looks the same as it did, which on this hill is a kind of news.");
    (void)before;
    playRealUi(takes("sfx/sfx_page_turn", 2), 0.8f);
    showPage(title, notes);
    m_pageDone = [this] {
        m_sleeping = false;
        tweens.custom(1.0f, [this](float t) { m_dayFade = 1.0f - t; });
    };
}

// --- Environment by season and hour (the season controller, board 10) ----------------------

void OrchardScene::updateEnvironment() {
    const float h = m_cal.clockHours();
    const Season season = m_cal.season();
    // The sun rises in the east (+X), crosses the south (+Z, behind you as you climb) and sets west.
    const float dayT = std::clamp((h - 5.5f) / 15.0f, 0.0f, 1.0f);
    // Kept low all day (about 35 degrees at most in spring), so the hill always has long,
    // warm shadows and a golden morning and evening.
    const float elev = std::sin(dayT * math::kPi) * (season == Season::Winter ? 0.42f : season == Season::Summer ? 0.75f : 0.62f);
    const float az = glm::mix(-1.2f, 1.2f, dayT);
    const vec3 toSun = glm::normalize(vec3(std::cos(az) * -1.0f, std::max(elev, 0.02f) * 1.2f, 0.55f + 0.3f * std::sin(az)));
    const float night = std::clamp((h - 20.0f) / 1.5f, 0.0f, 1.0f) + std::clamp((5.7f - h) / 0.7f, 0.0f, 1.0f);
    const float low = 1.0f - std::clamp(elev / 0.62f, 0.0f, 1.0f); // golden near the horizon
    environment.sunDirection = -toSun;
    vec3 sunCol = glm::mix(vec3(1.0f, 0.92f, 0.8f), vec3(1.0f, 0.73f, 0.47f), low); // the sky takes this colour too
    float sunI = glm::mix(7.4f, 6.6f, low); // strong against the sky light, so shade is dark
    // Season palettes (board 07): spring hazy and pink, summer high and clear, autumn low and
    // gold, winter flat and foggy.
    vec3 fog = color::hex(0xdfe6d2), amb = color::hex(0xa9b8a0);
    float fogDensity = 0.002f, haze = 0.5f;
    switch (season) {
    case Season::Spring: fog = color::hex(0xf0dcc4); amb = color::hex(0xc4bca4); fogDensity = 0.0008f; haze = 0.2f; break;
    case Season::Summer: fog = color::hex(0xe6e2cc); amb = color::hex(0xb5bea2); fogDensity = 0.0007f; haze = 0.25f; break;
    case Season::Autumn: fog = color::hex(0xe9d3a8); amb = color::hex(0xbca88a); fogDensity = 0.0025f; haze = 0.9f;
        sunCol = glm::mix(sunCol, vec3(1.0f, 0.75f, 0.45f), 0.35f); break;
    case Season::Winter: fog = color::hex(0xc9d0d6); amb = color::hex(0xa8b0b8); fogDensity = 0.009f; haze = 2.4f; sunI *= 0.5f; break;
    }
    // Night: a cold moon, a dark blue hill.
    sunCol = glm::mix(sunCol, vec3(0.55f, 0.65f, 0.9f), night);
    sunI = glm::mix(sunI, 0.35f, night);
    if (night > 0.0f) environment.sunDirection = glm::normalize(glm::mix(-toSun, vec3(0.3f, -0.8f, 0.4f), night));
    environment.sunColor = sunCol;
    environment.sunIntensity = sunI * tuning.light.sun;
    environment.ambient = glm::mix(amb, vec3(0.16f, 0.2f, 0.32f), night);
    environment.ambientIntensity = glm::mix(0.45f, 0.4f, night) * tuning.light.ambient;
    environment.fogColor = glm::mix(fog, vec3(0.08f, 0.1f, 0.16f), night);
    environment.fogDensity = std::max(fogDensity * tuning.light.fog, 1e-6f); // 0 would mean "work it out from fogStart and fogEnd"
    environment.skyHaze = haze * tuning.light.haze;
    environment.skyIntensity = glm::mix(0.6f, 0.09f, night);
    environment.groundColor = glm::mix(fog, color::hex(0x8a9a6a), 0.35f); // past the hill's edge: lost in haze
    environment.post.exposure = glm::mix(0.8f, 0.55f, night) + tuning.light.exposure;
    // The clouds light themselves, so they follow the hour here: cream, peach at the ends of the
    // day, and dim blue shapes at night.
    if (m_clouds != kNullEntity) {
        Material& puff = world().get<MeshRenderer>(m_clouds).material;
        puff.color = vec4(glm::mix(glm::mix(color::hex(0xfbefe3), color::hex(0xffd2a8), low), color::hex(0x141c30), night), 1.0f);
        puff.emissive = vec3(puff.color);
        puff.emissiveIntensity = glm::mix(1.6f, 0.0f, night);
    }
    // In the eye's night exposure the pale far rock would glow like snow.
    if (m_farMountains != kNullEntity)
        world().get<MeshRenderer>(m_farMountains).material.color = vec4(glm::mix(color::hex(0x9ba2c0), color::hex(0x2e3650), night), 1.0f);
}

// --- Audio ---------------------------------------------------------------------------------

void OrchardScene::updateAudio(float /*dt*/) {
    Audio& audio = app().audio();
    const Phase phase = m_cal.phase();
    const std::string season = [&] {
        std::string s(seasonName(m_cal.season()));
        s[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[0])));
        return s;
    }();
    // Ambience: the season's bed by day, the night bed after dark.
    const std::string amb = phase == Phase::Night || (phase == Phase::Evening && m_cal.phaseFraction() > 0.6f) ? "amb_night" : "amb_" + season;
    if (amb != m_ambienceName && m_playing && soundReady("ambience/" + amb)) {
        m_ambienceName = amb;
        audio.playAmbience(sound("ambience/" + amb), 0.8f, 4.0f);
    }
    // Music: a track at dawn and again at evening, then it fades; none in the afternoon or at
    // night (board 08).
    const std::string cue = std::to_string(m_cal.day) + (phase == Phase::Dawn ? "dawn" : phase == Phase::Evening ? "evening" : "");
    if ((phase == Phase::Dawn || phase == Phase::Evening) && cue != m_musicName && m_playing && !m_sleeping && soundReady("music/mus_" + season)) {
        m_musicName = cue;
        audio.playMusic(sound("music/mus_" + season), 0.55f, 3.0f);
        m_musicPlaying = true;
    }
    if (m_musicPlaying && (phase == Phase::Afternoon || phase == Phase::Night || (phase == Phase::Morning && m_cal.phaseFraction() > 0.5f))) {
        audio.stopMusic(8.0f);
        m_musicPlaying = false;
    }
    // The almanac ducks music 6 dB.
    const float level = m_settings.music * m_settings.music;
    audio.setBusVolume(Bus::Music, m_almanacPanel && m_almanacPanel->visible() ? 0.5f * level : level, 0.4f);
}

// --- The tool in your hands ----------------------------------------------------------------

void OrchardScene::updateHeldTool(float /*dt*/) {
    if (m_heldTool == kNullEntity) {
        m_heldTool = world().create("Held tool");
        Material m{color::hex(0xa8312a, 1.0f)};
        m.castShadows = false;
        m.roughness = 0.5f;
        world().add<MeshRenderer>(m_heldTool, m_cube, m);
        world().add<NoInterpolation>(m_heldTool);
    }
    MeshRenderer& mr = world().get<MeshRenderer>(m_heldTool);
    Transform& t = world().get<Transform>(m_heldTool);
    mr.visible = m_playing && m_tool != Tool::Hands && (m_opt.shot < 0 || m_opt.shotHud) && !m_sleeping;
    const float bob = std::sin(m_bob) * tuning.hand.bobHeight * m_bobAmount;
    vec3 local{0.3f, -0.27f + bob, -0.55f};
    vec3 scale{0.05f, 0.05f, 0.28f};
    vec4 colour = color::hex(0xa8312a, 1.0f);
    quat tilt = glm::angleAxis(glm::radians(-12.0f), math::kRight) * glm::angleAxis(glm::radians(8.0f), math::kUp);
    if (m_tool == Tool::Can) {
        mr.mesh = m_sphere;
        scale = {0.22f, 0.24f, 0.3f};
        local = {0.32f, -0.33f + bob, -0.6f};
        colour = color::hex(0x5f7a5a, 1.0f);
        if (m_pourVoice != kNoVoice) tilt = glm::angleAxis(glm::radians(-35.0f), math::kRight) * tilt;
    } else {
        mr.mesh = m_cube;
        if (m_cutHeld) tilt = glm::angleAxis(glm::radians(6.0f), math::kRight) * tilt;
    }
    mr.material.color = colour;
    t.position = camera.position + camera.rotation * local;
    t.rotation = camera.rotation * tilt;
    t.scale = scale;

    // The modelled shears and can, where they exist, replace the stand-in shape. Both lie with
    // their working end to +Z, so turn them to point away from the eye.
    if (!m_heldModelsLoaded) {
        m_heldModelsLoaded = true;
        m_heldShears = placeModel("shears.glb", vec3(0.0f), 0.0f, 1.0f, "Held shears");
        m_heldCan = placeModel("watering_can.glb", vec3(0.0f), 0.0f, 1.0f, "Held can");
        m_gloveShears = placeModel("glove_shears.glb", vec3(0.0f), 0.0f, 1.0f, "Glove (shears)");
        m_gloveCan = placeModel("glove_can.glb", vec3(0.0f), 0.0f, 1.0f, "Glove (can)");
        // They are placed from the camera every frame: blended between fixed steps as well, they
        // would trail behind the view and shake.
        m_arm = placeModel("arm_sleeve.glb", vec3(0.0f), 0.0f, 1.0f, "Arm");
        for (Entity e : {m_heldShears, m_heldCan, m_gloveShears, m_gloveCan, m_arm})
            if (e != kNullEntity) world().add<NoInterpolation>(e);
    }
    const bool showing = mr.visible;
    const Entity model = m_tool == Tool::Shears ? m_heldShears : m_tool == Tool::Can ? m_heldCan : kNullEntity;
    setShown(m_heldShears, showing && model == m_heldShears && model != kNullEntity);
    setShown(m_heldCan, showing && model == m_heldCan && model != kNullEntity);
    if (model == kNullEntity || !showing) {
        setShown(m_arm, false);
        setShown(m_gloveShears, false);
        setShown(m_gloveCan, false);
        if (model == kNullEntity && m_gloveShears == kNullEntity) updateGlove(m_heldTool, showing);
        if (model == kNullEntity) return;
    }
    mr.visible = false;
    Transform& mt = world().get<Transform>(model);
    const quat away = glm::angleAxis(math::kPi, math::kUp);
    if (m_gloveShears != kNullEntity && m_gloveCan != kNullEntity) {
        // The glove leads and the tool sits in its grip. Both glove models close round a
        // handle along their +Y through (-0.032, 0, -0.1), fingers to -Z, the wrist at the origin.
        const auto basis = [](vec3 y, vec3 z) { // orthonormal frame from a wanted +Y and a rough +Z
            y = glm::normalize(y);
            const vec3 x = glm::normalize(glm::cross(y, z));
            return glm::quat_cast(mat3(x, y, glm::cross(x, y)));
        };
        const vec3 gripPoint{-0.032f, 0.0f, -0.1f};
        const bool shears = model == m_heldShears;
        const Entity glove = shears ? m_gloveShears : m_gloveCan;
        setShown(m_gloveShears, showing && shears);
        setShown(m_gloveCan, showing && !shears);
        setShown(m_arm, showing);
        const quat toolTurn = glm::quat_cast(mat3(vec3(-1, 0, 0), vec3(0, 0, 1), vec3(0, 1, 0))); // the tool's +Z along the grip
        vec3 gPos, arm; // the wrist, and the way from it to the elbow
        quat gRot, toolInGlove;
        vec3 heldPoint; // the part of the tool that is in the fist
        if (shears) {
            // Held up in front like the mockup, blades up and a little to the left.
            gPos = tuning.hand.shears;
            gRot = basis(vec3(-0.45f, 1.0f, -0.1f), vec3(0.35f, 0.0f, 0.9f));
            arm = gRot * vec3(0.0f, -0.616f, 0.788f); // straight out of the glove's bent cuff
            toolInGlove = toolTurn;
            heldPoint = vec3(0.0f, 0.011f, -0.075f); // the handles (the model is centred on its length)
        } else {
            // Carried by the top handle. The hand is rolled round the bar so that the arm comes in
            // from the side; the can hangs level whatever the hand does.
            const vec3 bar(0.45f, -0.12f, -0.85f);
            gPos = tuning.hand.can;
            gRot = basis(bar, vec3(0.88f, 0.0f, 0.45f));
            arm = gRot * vec3(0.0f, 0.0f, 1.0f);
            toolInGlove = glm::inverse(gRot) * basis(bar, vec3(0.15f, 1.0f, 0.2f)) * toolTurn;
            heldPoint = vec3(0.0f, 0.4f, 0.0f);
        }
        // Glove, tool and arm turn about the wrist together, so the arm stays in the cuff.
        const vec3 turn = glm::radians(tuning.hand.turn);
        quat wrist = glm::angleAxis(turn.y, math::kUp) * glm::angleAxis(turn.x, math::kRight) * glm::angleAxis(turn.z, vec3(0, 0, 1));
        if (shears && m_cutHeld) wrist = glm::angleAxis(glm::radians(-6.0f), math::kRight) * wrist;
        gRot = wrist * gRot;
        arm = wrist * arm;
        // Pouring tips the can in the still hand.
        if (!shears && m_pourVoice != kNoVoice) {
            const quat tip = glm::angleAxis(glm::radians(-35.0f), math::kRight);
            toolInGlove = glm::inverse(gRot) * tip * gRot * toolInGlove;
        }
        const vec3 toolPosInGlove = gripPoint - toolInGlove * heldPoint;
        gPos += vec3(std::sin(m_bob * 0.5f) * tuning.hand.bobSide * m_bobAmount, bob, 0.0f);
        // Trailing behind a turn: swung round the eye, back the way the view came from.
        const quat trail = glm::angleAxis(-m_sway.x * tuning.hand.sway, math::kUp) * glm::angleAxis(-m_sway.y * tuning.hand.sway, math::kRight);
        const quat view = camera.rotation * trail;
        Transform& gt = world().get<Transform>(glove);
        gt.position = camera.position + view * gPos;
        gt.rotation = view * gRot;
        mt.position = gt.position + gt.rotation * toolPosInGlove;
        mt.rotation = gt.rotation * toolInGlove;
        if (m_arm != kNullEntity) {
            Transform& at = world().get<Transform>(m_arm);
            const vec3 z = glm::normalize(arm), x = glm::normalize(glm::cross(gRot * math::kUp, z));
            at.position = gt.position;
            at.rotation = view * glm::quat_cast(mat3(x, glm::cross(z, x), z));
        }
        return;
    }
    if (model == m_heldShears) {
        // Held in the right hand, blades forward and turned on edge.
        mt.position = camera.position + camera.rotation * vec3(0.24f, -0.2f + bob, -0.62f);
        mt.rotation = camera.rotation * tilt * away * glm::angleAxis(glm::radians(70.0f), vec3(0, 0, 1));
    } else {
        // Carried low on the right by the handle, rose forward; tips forward while pouring.
        mt.position = camera.position + camera.rotation * vec3(0.34f, -0.62f + bob, -0.7f);
        mt.rotation = camera.rotation * tilt * away;
    }
    updateGlove(model, showing);
}

// --- Frame -----------------------------------------------------------------------------------

void OrchardScene::update(float dt) {
    Input& in = app().input();
    if (m_opt.selftest) runSelftest(dt);
    if (in.pressed(SDL_SCANCODE_ESCAPE) || in.pressed(SDL_GAMEPAD_BUTTON_START)) {
        if (m_menu) closeMenuPage(); // Start; Esc has already closed it
        else if (m_playing && !m_inputLocked && !m_sleeping) openMenu(MenuPage::Menu);
    }
    // Developer keys: F8 sleeps through to the next morning, F9 jumps a season.
    if (m_playing && !m_sleeping && !m_inputLocked) {
        if (in.pressed(SDL_SCANCODE_F8)) sleep(true);
        if (in.pressed(SDL_SCANCODE_F9)) {
            for (int i = 0; i < kDaysPerSeason - 1; ++i) advanceDay();
            refreshAllTrees();
            sleep(true);
        }
    }
    updatePlayer(dt);
    if (m_body && m_opt.shot < 0) {
        placeEye(m_body->feet(), 0.0f); // what you aim at; render() moves it between the fixed steps
    }
    updateAim();
    updateTools(dt);
    updateDay(dt);
    updateEnvironment();
    updateBurr(dt);
    updateHints(dt);
    updateAudio(dt);
    if (m_opt.shot < 0) camera.fovY = glm::radians(m_fov * m_settings.viewAngle / PlayerSettings{}.viewAngle);
    updateHud(dt);
}

} // namespace ho

namespace ho {

int g_exitCode = 0;

// --- Self-test (--selftest): a scripted first year through the real scene ----------------

void OrchardScene::runSelftest(float dt) {
    m_testTime += dt;
    auto check = [this](bool ok, const char* what) {
        SD_INFO("Hollow Orchard selftest: {} {}", ok ? "ok    " : "FAILED", what);
        if (!ok) m_testFailed = true;
    };
    ++m_testStep;
    const Input& in = app().input();
    const auto key = [](SDL_Scancode code, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = code;
        e.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
        e.key.down = down;
        SDL_PushEvent(&e);
    };
    switch (m_testStep) {
    case 1:
        m_testFrom = m_body->feet();
        key(SDL_SCANCODE_W, true);
        break;
    case 4:
        check(glm::dot(m_body->feet() - m_testFrom, camera.forward()) > 0.01f, "W walks the way you are looking");
        key(SDL_SCANCODE_W, false);
        break;
    case 5: {
        check(m_trees.size() == 15, "the hill has ten row trees, the sapling and four Old Grove trees");
        check(!evaluateStructure(m_trees[static_cast<size_t>(m_chokedIndex)].tree).crossings.empty(), "the third tree starts choked");
        size_t limbs = 0;
        for (const TreeSlot& s : m_trees) limbs += s.tree.limbs.size();
        check(limbs > 600, "the trees have grown real branch structures");
        break;
    }
    case 10: {
        // Take the note and shears, then water the sapling with the can.
        showNote();
        m_pageDone = nullptr;
        if (m_page) {
            m_page->remove();
            m_page = nullptr;
        }
        m_inputLocked = false;
        m_hasCan = true;
        m_canWater = 1.0f;
        TreeSlot& sap = m_trees[static_cast<size_t>(m_saplingIndex)];
        const float droopBefore = sap.shownDroop;
        sap.tree.water += kWaterPerCan;
        refreshTree(sap);
        check(m_hasShears && flag("note"), "the note gives the shears");
        check(sap.shownDroop < droopBefore, "watering lifts the sapling's leaves");
        break;
    }
    case 15: {
        // Open up the choked tree, one limb of each crossing pair.
        TreeSlot& t = m_trees[static_cast<size_t>(m_chokedIndex)];
        const float before = t.tree.structure;
        for (int guard = 0; guard < 40; ++guard) {
            const StructureReport r = evaluateStructure(t.tree);
            if (r.crossings.empty()) break;
            const auto [a, b] = r.crossings.front();
            const int limb = t.tree.radius[static_cast<size_t>(a)] <= t.tree.radius[static_cast<size_t>(b)] ? a : b;
            if (t.tree.radius[static_cast<size_t>(limb)] > kShearsMaxRadius) {
                cut(t.tree, limb); // a saw's job; the test only needs the tree open
                t.meshDirty = true;
                continue;
            }
            onCut(t, limb);
        }
        check(evaluateStructure(t.tree).crossings.empty(), "pruning removes every crossing");
        check(t.tree.structure > before, "pruning raises Structure");
        check(flag("choked_cleared"), "clearing the third tree opens the view (day 1 beat)");
        int pieces = 0;
        for (auto [e, n] : world().view<Name>().each())
            if (n.value == "Cut limb") ++pieces;
        check(pieces > 0, "cut limbs fall as physics bodies");
        break;
    }
    case 20: {
        // Sleep through to autumn: blossom, fruit set, swelling, ripening.
        while (dayOfYear() < 20) advanceDay();
        refreshAllTrees();
        int fruit = 0;
        for (const TreeSlot& s : m_trees)
            if (s.interactive) fruit += s.tree.fruitOnTree();
        check(fruit > 100, "fruit set along the row");
        check(flag("burr_adopts"), "Burr adopts you on the third night");
        check(ripeness(m_trees[0].tree, dayOfYear()) >= 1.0f, "Wren's Russet is ripe in autumn");
        SD_INFO("Hollow Orchard selftest: {} fruit on the row on {} day {}", fruit, std::string(seasonName(m_cal.season())), m_cal.dayOfSeason());
        break;
    }
    case 25: {
        // Pick by hand, from the first ripe tree carrying a crop (some rest every other year).
        size_t which = 0;
        for (size_t i = 0; i < m_trees.size(); ++i)
            if (m_trees[i].interactive && m_trees[i].tree.fruitOnTree() >= 12 && ripeness(m_trees[i].tree, dayOfYear()) >= 1.0f) {
                which = i;
                break;
            }
        TreeSlot& s = m_trees[which];
        int picked = 0;
        for (size_t i = 0; i < s.tree.fruit.size() && picked < 12; ++i)
            if (!s.tree.fruit[i].picked) {
                pickFruit(s, static_cast<int>(i));
                ++picked;
            }
        SD_INFO("Hollow Orchard selftest: basket {} picked {} of {} fruit, ripeness {}", m_basket, picked, s.tree.fruit.size(),
                ripeness(s.tree, dayOfYear()));
        check(m_basket == 12, "twelve fruit go in the basket");
        check(m_picked[0] + m_picked[1] + m_picked[2] == 12, "picked fruit are graded");
        break;
    }
    case 30: {
        // Hints: studying the bird, the skeps and a trunk leaves unmarked sketches.
        m_inspectKey = "bird";
        inspectFinished();
        const size_t sketches = static_cast<size_t>(std::count_if(m_almanac.begin(), m_almanac.end(), [](const AlmanacEntry& e) { return e.sketch; }));
        check(sketches >= 1 && flag("sketch:bird"), "studying the songbird adds a sketch");
        check(m_burrMode == BurrMode::Follow, "Burr follows");
        break;
    }
    case 35: {
        // Save, scramble, load.
        const int day = m_cal.day;
        const size_t limbs = m_trees[static_cast<size_t>(m_chokedIndex)].tree.limbs.size();
        const int basket = m_basket;
        check(saveGame(), "the game saves");
        m_cal.day = 0;
        m_basket = 0;
        m_trees[static_cast<size_t>(m_chokedIndex)].tree.limbs.resize(1);
        check(loadGame(), "the save loads");
        check(m_cal.day == day && m_basket == basket && m_trees[static_cast<size_t>(m_chokedIndex)].tree.limbs.size() == limbs,
              "the loaded game matches the saved one");
        refreshAllTrees();
        std::remove(savePath().c_str());
        break;
    }
    case 40: {
        // A whole year: winter wood ages, spring grows, buds form.
        while (m_cal.day < kDaysPerYear + 1) advanceDay();
        refreshAllTrees();
        check(m_cal.year() == 2 && m_cal.season() == Season::Spring, "the year turns");
        check(m_trees[1].tree.buds > 0, "buds formed over winter");
        break;
    }
    case 45: key(SDL_SCANCODE_ESCAPE, true); break;
    case 46: key(SDL_SCANCODE_ESCAPE, false); break;
    case 48:
        check(m_menuPage == MenuPage::Menu && m_inputLocked, "Esc opens the menu");
        m_testDay = m_cal.seconds;
        openMenu(MenuPage::Settings);
        m_settings.interfaceSize = 3;
        m_settings.mouseSpeed = 2.0f;
        applySettings();
        break;
    case 50:
        check(ui().size().y < 1000.0f && in.mouseScale().x == 2.0f, "settings take hold");
        check(m_cal.seconds == m_testDay, "the day waits while the menu is open");
        m_settings = PlayerSettings{};
        applySettings();
        key(SDL_SCANCODE_ESCAPE, true);
        break;
    case 51: key(SDL_SCANCODE_ESCAPE, false); break;
    case 53:
        check(m_menuPage == MenuPage::Menu, "Esc goes back from the settings to the menu");
        key(SDL_SCANCODE_ESCAPE, true);
        break;
    case 54: key(SDL_SCANCODE_ESCAPE, false); break;
    case 56: check(m_menuPage == MenuPage::None && !m_inputLocked, "and Esc again goes back to the hill"); break;
    case 60:
        SD_INFO("Hollow Orchard selftest: {}", m_testFailed ? "FAILED" : "PASSED");
        g_exitCode = m_testFailed ? 1 : 0;
        app().quit();
        break;
    default: break;
    }
}

} // namespace ho
