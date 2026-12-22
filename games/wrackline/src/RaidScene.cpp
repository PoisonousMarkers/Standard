#include "RaidScene.h"
#include "Hud.h"
#include "SessionLog.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <random>

namespace wl {

extern int g_exitCode; // YardScene.cpp

namespace {

constexpr float kCable = 14.0f; // height of the skips' cable
constexpr float kSeeTheEnd = 2.0f; // seconds
constexpr u32 kAmberPaint = 0xffa326, kSteel = 0x5d666b, kDark = 0x2a3034, kGold = 0xe3b23c;

// A pale tile with a line every metre, as in the yard.
TextureRef gridTexture(Renderer& r) {
    constexpr u32 n = 256;
    Image img;
    img.width = img.height = n;
    img.pixels.resize(static_cast<size_t>(n) * n * 4);
    for (u32 y = 0; y < n; ++y) {
        for (u32 x = 0; x < n; ++x) {
            const auto from = [](u32 v) { return std::min(v, n - 1 - v); };
            float c = (((x / (n / 2)) ^ (y / (n / 2))) & 1u) ? 0.76f : 0.80f;
            if (std::min(from(x), from(y)) < 2) c = 0.50f;
            const size_t i = (static_cast<size_t>(y) * n + x) * 4;
            img.pixels[i] = img.pixels[i + 1] = img.pixels[i + 2] = static_cast<u8>(c * 255.0f);
            img.pixels[i + 3] = 255;
        }
    }
    return r.createTexture(img, true);
}

std::string metres(float v) {
    char b[24];
    std::snprintf(b, sizeof(b), "%.1f m", static_cast<double>(v));
    return b;
}
std::string percent(float share) { return std::to_string(static_cast<int>(std::lround(share * 100.0f))) + "%"; }

// What a setting changes, from its numbers.
std::string changes(const DifficultyRules& d) {
    char line[128];
    const char* notice = d.noticeTime == 1.0f ? "Machines notice you as usual." : d.noticeTime > 1.0f ? "Machines notice you later." : "Machines notice you sooner.";
    std::snprintf(line, sizeof(line), "%g minutes. %s damage. %s\n", static_cast<double>(d.minutes), d.damageTaken == 1.0f ? "Normal" : percent(d.damageTaken).c_str(), notice);
    switch (d.whenDown) {
    case WhenDown::KeepAllButLoot: return std::string(line) + "Go down and you lose only what you found.";
    case WhenDown::OneRaidToFetch: return std::string(line) + "Go down and your pack waits on the wrack line for one raid.";
    default: return std::string(line) + "Go down and your pack is gone for good.";
    }
}

std::string where(float z) {
    const std::string site = RaidGround::siteAt(z);
    return site.empty() ? "Between two sites" : site;
}

} // namespace

// --- Setting up -------------------------------------------------------------------------------

// As YardScene::look(), with the reflections taken over the ground.
void RaidScene::look() {
    camera.nearPlane = 0.05f;
    camera.farPlane = 600.0f;
    Environment& e = environment;
    e.sky = e.sun = e.sunShadows = true;
    e.sunDirection = glm::normalize(vec3(-0.45f, -0.72f, -0.38f));
    e.sunColor = vec3(1.0f, 0.93f, 0.82f);
    e.sunIntensity = 2.6f;
    e.ambient = vec3(0.52f, 0.58f, 0.66f);
    e.skyHaze = 2.2f;
    e.fog = true;
    e.fogColor = vec3(0.62f, 0.66f, 0.70f);
    e.fogStart = 40.0f;
    e.fogEnd = 420.0f;
    e.fogNoise = 0.0f;
    e.sunVolumetric = 0.2f;
    e.shadowDistance = 70.0f;
    e.probeFollowsCamera = false;
    e.probePosition = vec3(0.0f, 9.0f, -30.0f);
    PostProcess& p = e.post;
    p.tonemapper = Tonemapper::AgX;
    p.exposure = 1.05f;
    p.bloomIntensity = 0.08f;
    p.vignette = 0.0f;
    p.filmGrain = 0.0f;
    p.chromaticAberration = 0.0f;
}

// The mouse speed set in the yard's menu counts here too. Only read, never written.
void RaidScene::loadControls() {
    if (m_options.selftest || m_options.shot > 0) return;
    char* pref = SDL_GetPrefPath("Standard", "Wrackline");
    const std::string path = pref ? std::string(pref) + "settings.json" : std::string();
    SDL_free(pref);
    size_t size = 0;
    char* data = path.empty() ? nullptr : static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
    if (data) {
        std::string error;
        if (!parseTuning(m_tuning, "movement", std::string(data, size), &error)) SD_WARN("settings.json ignored: {}", error);
    }
    SDL_free(data);
}

void RaidScene::onEnter() {
    app().setDebugOverlayVisible(false); // F3 brings the engine stats back
    Renderer& r = app().renderer();
    r.settings().motionBlur = false;
    look();
    loadTuning(m_tuning);
    loadControls();
    loadRaidRules(m_rules);

    m_art.make = [&r](const MeshData& d) { return r.createMesh(d); };
    m_art.grid = gridTexture(r);
    m_art.cube = r.createMesh(primitives::cube());
    m_art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
    m_art.cylinder = r.createMesh(Art::tube(0.5f, 20));
    m_art.wheel = r.createMesh(Art::tyre(20));
    m_art.cone = r.createMesh(Art::tube(0.0f, 20));
    m_art.loadModels(r, false);

    m_sim = std::make_unique<RaidSim>(world(), physics(), m_tuning, m_rules, m_art);
    m_player.build(world(), m_art);
    buildProps();
    applyUiLook(ui(), "fonts");
    m_hud.build(*this);
    RaidPageActions a;
    a.goOn = [this] { goOn(); };
    a.choose = [this](Difficulty d) {
        m_profile.difficulty = d;
        openStart(true);
    };
    a.setOut = [this](bool own) { setOut(own ? RaidSim::Kit::Own : RaidSim::Kit::Free); };
    a.resume = [this] { play(); };
    a.toStart = [this] {
        if (!m_saveError.empty()) save(); // else opening the pause page did it
        openStart();
    };
    a.saveAndQuit = [this] { // onQuit() tries again if the pause page could not save
        SessionLog::reason("Save and quit in the menu");
        app().quit();
    };
    a.quit = [this] {
        SessionLog::reason("Quit in the menu");
        app().quit();
    };
    m_pages.build(*this, std::move(a));

    if (m_options.shot > 0) {
        stage();
        return;
    }
    m_store = std::make_unique<RaidStore>(app().saves());
    if (m_options.selftest) app().saves().remove(RaidStore::kSlot);
    const bool first = !app().saves().exists(RaidStore::kSlot);
    m_store->read(m_profile, &m_error);
    if (first) {
        // A stand-in for what High Staithe would hold, so "Your own things" can be tried at once.
        using From = StandInPack::From;
        m_profile.home = StandInPack::write({{"halyard", 1, From::Own}, {"halyard_round", 56, From::Own}, {"bandage", 3, From::Own}, {"big_pack", 1, From::Own}});
        save();
    }
    openStart();
}

void RaidScene::onExit() {
    app().setTimeScale(1.0f);
    app().window().setRelativeMouse(false);
}

void RaidScene::onQuit() {
    const bool playing = m_page == Page::Play;
    if (playing || !m_saveError.empty()) save();
    if (!m_options.selftest || !playing || m_failures > 0) return;
    RaidProfile p;
    if (m_store->read(p) && p.raid == m_sim->checkpoint()) {
        SD_INFO("selftest: ok      closing the window in a raid saves it");
        SD_INFO("selftest: all passed");
    } else {
        SD_ERROR("selftest: FAILED  closing the window in a raid saves it");
        g_exitCode = 1;
    }
}

// --- Saving -----------------------------------------------------------------------------------

void RaidScene::save() {
    m_sinceSave = 0.0f;
    if (!m_store) return;
    if (m_sim->running() && m_page != Page::Start) m_profile.raid = m_sim->checkpoint();
    m_saveError.clear();
    m_store->write(m_profile, &m_saveError);
}

// --- Pages ------------------------------------------------------------------------------------

void RaidScene::halt(Page page) {
    m_page = page;
    if (m_sim->raid()) m_sim->raid()->setPaused(true);
    m_hud.setVisible(false);
    m_player.setVisible(page != Page::Start);
    app().setTimeScale(0.0f); // the water's waves stand still too
    app().window().setRelativeMouse(false);
}

void RaidScene::openStart(bool keepFocus) {
    halt(Page::Start);
    RaidStartInfo s;
    if (m_profile.inRaid()) {
        s.goOn = m_profile.raids;
        const Json& raid = m_profile.raid.is_object() ? m_profile.raid.value("raid", Json()) : m_profile.raid;
        int d = 0;
        double seconds = 0.0, length = 0.0;
        if (raid.is_object() && fromSave(raid, "difficulty", d) && d >= 0 && d < static_cast<int>(kDifficulties) && fromSave(raid, "seconds", seconds) && fromSave(raid, "length", length))
            s.where = m_rules.rules(static_cast<Difficulty>(d)).name + ", " + clockText(length - seconds) + " left";
    }
    for (size_t i = 0; i < kDifficulties; ++i) s.difficulties[i] = {m_rules.difficulties[i].name, changes(m_rules.difficulties[i])};
    s.chosen = m_profile.difficulty;
    const StandInPack& pack = m_sim->pack();
    std::vector<StandInPack::Item> free;
    for (const KitItem& k : m_rules.freeKit) free.push_back({k.id, k.count, StandInPack::From::Free, false});
    s.freeKit = pack.describe(StandInPack::write(free));
    s.own = pack.describe(m_profile.home);
    if (m_profile.pack) s.pack = pack.describe(m_profile.pack->things);
    s.error = m_error;
    if (!m_saveError.empty()) s.error += (s.error.empty() ? "" : "\n") + m_saveError;
    m_pages.start(s, keepFocus);
}

void RaidScene::openPause() {
    save();
    halt(Page::Pause);
    m_pages.pause(m_saveError);
}

void RaidScene::play() {
    m_pages.close();
    m_page = Page::Play;
    m_error.clear();
    if (m_sim->raid()) m_sim->raid()->setPaused(false);
    m_hud.setVisible(true);
    m_player.setVisible(true);
    app().setTimeScale(1.0f);
    app().window().setRelativeMouse(!m_options.selftest && m_options.shot <= 0);
    // What was pressed in the menu stays there: the click, B to go back, Alt+Tab.
    Input& in = app().input();
    in.consumeStepEdges();
    m_crouchWas = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_input = {};
    m_use = m_skip = m_hurt = m_sprintOn = false;
}

void RaidScene::setOut(RaidSim::Kit kit) {
    m_sim->begin(m_profile, kit, m_options.selftest || m_options.shot > 0 ? 1u : std::random_device{}());
    m_result.reset();
    m_hud.clear();
    m_healthWas = m_sim->health();
    play();
    save();
    placeProps(true);
}

void RaidScene::goOn() {
    std::string error;
    m_hud.clear();
    if (!m_sim->resume(m_profile, &error)) {
        m_profile.undo(m_sim->pack());
        m_error = error + ". You have everything back that you set out with.";
        SD_WARN("{}", error);
        save();
        openStart();
        return;
    }
    if (m_options.selftest) m_resumed = m_sim->checkpoint();
    m_result.reset();
    m_healthWas = m_sim->health();
    play();
    m_sinceSave = 0.0f;
    placeProps(true);
}

// At once, before anything is shown: a raid that is over can't be gone on with.
void RaidScene::finish() {
    const Raid& raid = *m_sim->raid();
    m_result = raid.result();
    m_oldPackGone = raid.lostPack().has_value();
    m_oldPackRaid = m_oldPackGone ? raid.lostPack()->raid : 0;
    std::vector<StandInPack::Item> with;
    StandInPack::read(m_profile.setOut, with);
    m_freeKit = std::any_of(with.begin(), with.end(), [](const auto& i) { return i.from == StandInPack::From::Free; });
    m_profile.finish(*m_result);
    save();
    if (m_result->how == RaidEnd::Left) {
        openEnd();
        return;
    }
    m_page = Page::Ending;
    m_ending = 0.0f;
}

void RaidScene::openEnd() {
    halt(Page::End);
    const RaidResult& r = *m_result;
    const StandInPack& pack = m_sim->pack();
    RaidEndInfo e;
    const std::string at = where(m_sim->motor().feet().z);
    e.title = r.how == RaidEnd::Left ? "You got out" : r.how == RaidEnd::Down ? "You went down" : "The sea took you";
    e.facts.push_back(r.how == RaidEnd::Left ? std::pair<std::string, std::string>{"Way out", r.exit} : std::pair<std::string, std::string>{"Where", at});
    e.facts.push_back({"Time", clockText(r.seconds) + " of " + clockText(r.lasts)});
    e.facts.push_back({"Difficulty", m_rules.rules(r.difficulty).name});
    e.home = pack.describe(r.home);
    e.lost = pack.describe(r.lost);
    if (r.pack) {
        const vec3 start = m_sim->ground().start().position;
        const std::string site = RaidGround::siteAt(r.pack->at.z);
        e.notes.push_back("Your pack lies on the wrack line, " + std::string(site == "Shore" ? "on the shore, " : site.empty() ? "" : "at " + site + ", ") +
                          std::to_string(static_cast<int>(std::lround(glm::length(r.pack->at - start)))) + " m from where a raid starts. It lies there in the next raid only.");
    } else if (!e.lost.empty()) {
        e.notes.push_back("What you lost is gone for good.");
    }
    if (m_oldPackGone) e.notes.push_back("The pack you lost in raid " + std::to_string(m_oldPackRaid) + " was not fetched. It is gone.");
    if (m_freeKit) e.notes.push_back("The free kit goes back. You can have it again for every raid.");
    e.error = m_saveError;
    m_pages.end(e);
}

// --- Devices ----------------------------------------------------------------------------------

// Moving and looking as in YardScene::gather().
void RaidScene::gather() {
    const u64 frame = app().timing().frameIndex;
    if (m_gathered == frame) return;
    m_gathered = frame;
    if (m_page != Page::Play || m_options.shot > 0) return;
    Input& in = app().input();
    const ControlSettings& c = m_tuning.controls;
    const float dt = math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
    // Down and up again within one frame still counts: the engine remembers it until the next step.
    const auto tapped = [&in](auto button) { return in.pressed(button) || in.pressedSinceLastStep(button); };

    const vec2 stick = in.leftStick();
    vec2 move(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + stick.x, in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W) - stick.y);
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    m_input.move = move;
    if (c.sprintToggle ? in.pressed(SDL_SCANCODE_LSHIFT) || in.pressed(SDL_GAMEPAD_BUTTON_LEFT_STICK) : in.pressed(SDL_GAMEPAD_BUTTON_LEFT_STICK)) m_sprintOn = !m_sprintOn;
    if (move.y < 0.3f) m_sprintOn = false;
    m_input.sprint = m_sprintOn || (!c.sprintToggle && in.held(SDL_SCANCODE_LSHIFT));
    m_input.jumpHeld = in.held(SDL_SCANCODE_SPACE) || in.held(SDL_GAMEPAD_BUTTON_SOUTH);
    m_input.jumpPressed |= tapped(SDL_SCANCODE_SPACE) || tapped(SDL_GAMEPAD_BUTTON_SOUTH);
    m_input.rollPressed |= tapped(SDL_SCANCODE_LALT) || tapped(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    const bool crouch = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_input.crouchHeld = crouch;
    m_input.holdToCrouch = c.crouchHold;
    m_input.crouchPressed |= (crouch && !m_crouchWas) || tapped(SDL_SCANCODE_LCTRL) || tapped(SDL_SCANCODE_C) || tapped(SDL_GAMEPAD_BUTTON_EAST);
    m_crouchWas = crouch;
    if (in.pressed(SDL_SCANCODE_Q) || in.pressed(SDL_GAMEPAD_BUTTON_DPAD_UP))
        m_sim->swapShoulder();

    m_use |= tapped(SDL_SCANCODE_E) || tapped(SDL_GAMEPAD_BUTTON_WEST);
    m_skip |= tapped(SDL_SCANCODE_T);
    m_hurt |= tapped(SDL_SCANCODE_K);

    // Raw mouse counts, and the stick with a soft start.
    constexpr float kDegreesPerCount = 0.05f;
    vec2 turn = m_options.selftest ? vec2(0.0f) : vec2(in.mouseDelta().x, -in.mouseDelta().y) * (kDegreesPerCount * c.sensitivity);
    const vec2 right = in.rightStick();
    const float amount = glm::length(right);
    if (amount > 0.0f) turn += vec2(right.x, -right.y) * (std::min(amount, 1.0f) * c.stickSpeed * dt);
    if (c.invertY) turn.y = -turn.y;
    m_sim->look(turn);
}

void RaidScene::takeEvents() {
    for (const RaidEvent& e : m_sim->events) {
        std::string line = e.text;
        if (e.type == RaidFx::Horn) line = "The Barrage horn sounds";
        if (e.type == RaidFx::PhaseBegins) {
            const Phase now = m_sim->raid()->phase();
            line += now == Phase::Slack ? ": the sea is at its lowest" : now == Phase::Flood ? ": the water is rising" : now == Phase::LastWater ? ": time to get out" : "";
        }
        m_hud.say(line);
    }
    m_sim->events.clear();
    const float lost = std::max(m_healthWas - m_sim->health(), 0.0f);
    for (const vec3& from : m_sim->hits) m_hud.hurt(angleTo(from), lost / static_cast<float>(m_sim->hits.size()));
    m_sim->hits.clear();
    m_healthWas = m_sim->health();
}

void RaidScene::fixedUpdate(float dt) {
    gather();
    if (!playing()) return;
    if (m_page == Page::Ending) {
        m_ending += dt;
        if (m_ending >= kSeeTheEnd) openEnd();
        return;
    }
    const bool skip = std::exchange(m_skip, false);
    if (skip) m_sim->skipAhead(60.0f);
    if (std::exchange(m_hurt, false)) m_sim->hurt(50.0f, m_sim->motor().feet() + yawForward(m_sim->yaw()) * 3.0f);
    m_sim->step(m_input, std::exchange(m_use, false), dt);
    m_input.jumpPressed = m_input.crouchPressed = m_input.rollPressed = false;
    takeEvents();
    placeProps(skip);
    if (m_sim->raid()->ended()) {
        finish();
        return;
    }
    m_sinceSave += dt;
    if (m_sinceSave >= m_rules.times.autosaveEvery) save();
}

void RaidScene::update(float dt) {
    (void)dt;
    if (m_options.selftest) selftestStep();
    gather();
    Input& in = app().input();
    // Pause when you leave the window (Alt+Tab, minimise).
    const bool focus = (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool left = m_hadFocus && !focus && !m_options.selftest && m_options.shot <= 0;
    m_hadFocus = focus;
    if (m_page == Page::Play && (left || in.pressed(SDL_SCANCODE_ESCAPE) || in.pressed(SDL_GAMEPAD_BUTTON_START))) openPause();
    m_pages.update();
}

// --- What stands on the ground ----------------------------------------------------------------

RaidScene::Prop RaidScene::prop(const vec3& at) { return {world().create(Transform{at}), {}}; }

Entity RaidScene::piece(Prop& p, const MeshRef& mesh, const vec3& at, const vec3& size, u32 colour, bool lit) {
    const Entity e = world().create(Transform{at, quat(1, 0, 0, 0), size});
    world().setParent(e, p.root, false);
    Material m;
    m.color = color::hex(colour, 1.0f);
    m.roughness = 0.7f;
    m.unlit = lit;
    m.castShadows = !lit;
    world().add<MeshRenderer>(e, mesh, m);
    p.pieces.push_back(e);
    return e;
}

void RaidScene::solid(const vec3& at, const vec3& size) {
    const Entity e = world().create(Transform{at});
    world().add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    world().add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
}

void RaidScene::put(Prop& p, const vec3& at, bool visible, bool jump, float yaw) {
    const Transform to{at, glm::angleAxis(yaw, math::kUp)};
    if (jump) world().setTransformImmediate(p.root, to);
    else world().get<Transform>(p.root) = to;
    for (const Entity e : p.pieces) world().get<MeshRenderer>(e).visible = visible;
}

void RaidScene::buildProps() {
    const MeshRef cube = m_art.cube, ball = m_art.sphere, tube = m_art.cylinder;
    const RaidMap map = m_sim->ground().map();
    constexpr float w = RaidGround::kHalfWidth, shore = RaidGround::kShore, barrage = RaidGround::kBarrage;

    m_water = world().create(Transform{{0.0f, m_rules.tide.start, 0.5f * (shore + barrage)}}, "Sea");
    WaterVolume sea;
    sea.size = {2.0f * w, shore - barrage};
    sea.depth = 20.0f;
    sea.waveHeight = 0.07f;
    sea.waveLength = 5.0f;
    sea.detail = 0.7f;
    sea.ripples = sea.buoyancy = sea.absorbFluid = false;
    sea.look.color = vec3(0.10f, 0.13f, 0.10f); // murky: you see less than a metre down
    sea.look.tintDistance = 0.7f;
    sea.look.opacity = 0.2f;
    sea.look.roughness = 0.14f;
    sea.look.foam = 0.0f;
    world().add<WaterVolume>(m_water, sea);

    Prop cable = prop({RaidGround::kSkips, kCable, 0.5f * (shore + barrage)});
    piece(cable, cube, {}, {0.08f, 0.08f, shore - barrage}, kDark);

    for (const ExitPlace& e : map.exits) {
        Prop thing, ride;
        switch (e.kind) {
        case ExitKind::Gate: {
            // An arch on the left wall; you leave over the plate in front of it.
            Prop arch = prop({-w, e.at.y, e.at.z});
            piece(arch, cube, {0.05f, 2.1f, 0.0f}, {0.1f, 4.2f, 4.0f}, 0x1d2326);
            for (const float side : {-1.0f, 1.0f}) {
                piece(arch, cube, {0.5f, 2.1f, side * 2.35f}, {1.0f, 4.2f, 0.7f}, 0x4f8f6a);
                solid(vec3(-w, e.at.y, e.at.z) + vec3(0.5f, 2.1f, side * 2.35f), {1.0f, 4.2f, 0.7f});
            }
            piece(arch, cube, {0.5f, 4.6f, 0.0f}, {1.0f, 0.8f, 5.4f}, 0x4f8f6a);
            piece(arch, cube, {e.at.x + w, 0.01f, 0.0f}, {2.0f * e.half.x, 0.03f, 2.0f * e.half.y}, 0x6fae88);
            m_gateLamp = prop({-w + 1.05f, e.at.y + 4.6f, e.at.z});
            piece(m_gateLamp, cube, {}, {0.1f, 0.3f, 2.4f}, 0xffffff, true);
            break;
        }
        case ExitKind::Skip: {
            // A mast with an arm over the place where the car stops, and the post with the call button.
            Prop pylon = prop({0.0f, 0.0f, 0.0f});
            const float high = kCable - e.board.y;
            const vec3 foot = e.board + vec3(3.4f, 0.5f * high, 0.0f);
            piece(pylon, cube, foot, {0.6f, high, 0.6f}, 0x3f6f9a);
            solid(foot, {0.6f, high, 0.6f});
            piece(pylon, cube, {e.board.x + 1.6f, kCable - 0.2f, e.board.z}, {4.2f, 0.4f, 0.4f}, 0x3f6f9a);
            piece(pylon, cube, e.at + vec3(0.0f, 0.65f, 0.0f), {0.35f, 1.3f, 0.35f}, 0x3f6f9a);
            solid(e.at + vec3(0.0f, 0.65f, 0.0f), {0.35f, 1.3f, 0.35f});
            piece(pylon, cube, e.at + vec3(0.0f, 1.4f, 0.0f), {0.3f, 0.2f, 0.3f}, 0x7cc4ff, true);
            // The car: something to stand on, four posts and a roof on a rod.
            ride = prop(e.board);
            piece(ride, cube, {0.0f, 0.06f, 0.0f}, {2.2f, 0.12f, 2.2f}, 0x7cb0dc);
            for (const float x : {-1.0f, 1.0f})
                for (const float z : {-1.0f, 1.0f}) piece(ride, cube, {x, 1.2f, z}, {0.1f, 2.3f, 0.1f}, 0x3f6f9a);
            piece(ride, cube, {0.0f, 2.4f, 0.0f}, {2.3f, 0.12f, 2.3f}, 0x7cb0dc);
            piece(ride, ball, {0.0f, 2.6f, 0.0f}, vec3(0.35f), kAmberPaint, true);
            piece(ride, cube, {}, vec3(1.0f), kDark); // the rod: its length is set in placeProps()
            break;
        }
        case ExitKind::Boat: {
            thing = prop(e.at);
            piece(thing, tube, {0.0f, 0.15f, 0.0f}, {1.2f, 0.7f, 1.2f}, 0xc8452f);
            piece(thing, m_art.cone, {0.0f, 1.2f, 0.0f}, {0.9f, 1.4f, 0.9f}, 0xe07a4a);
            piece(thing, ball, {0.0f, 1.95f, 0.0f}, vec3(0.42f), kGold);          // the bell
            piece(thing, cube, {0.0f, 2.35f, 0.0f}, {0.16f, 0.4f, 0.16f}, 0xfff0a0, true);
            ride = prop(e.board);
            piece(ride, cube, {0.0f, 0.05f, 0.0f}, {2.2f, 0.3f, 5.0f}, 0x7a4a32);
            for (const float x : {-1.1f, 1.1f}) piece(ride, cube, {x, 0.35f, 0.0f}, {0.12f, 0.5f, 5.0f}, 0xb5583a);
            for (const float z : {-2.5f, 2.5f}) piece(ride, cube, {0.0f, 0.35f, z}, {2.3f, 0.5f, 0.12f}, 0xb5583a);
            piece(ride, cube, {0.0f, 1.7f, 1.9f}, {0.12f, 3.0f, 0.12f}, kSteel);
            piece(ride, ball, {0.0f, 3.3f, 1.9f}, vec3(0.35f), kAmberPaint, true);
            break;
        }
        case ExitKind::Hatch: {
            Prop hatch = prop(e.at);
            piece(hatch, cube, {0.0f, 0.06f, 0.0f}, {2.4f, 0.12f, 2.4f}, 0x6b4f8c);
            piece(hatch, tube, {0.0f, 0.17f, 0.0f}, {1.5f, 0.12f, 1.5f}, 0xa98bd0);
            piece(hatch, cube, {0.0f, 0.28f, 0.0f}, {0.8f, 0.1f, 0.12f}, kDark);
            piece(hatch, cube, {1.6f, 1.5f, 0.0f}, {0.1f, 3.0f, 0.1f}, 0x6b4f8c);
            piece(hatch, cube, {1.6f, 3.1f, 0.0f}, {0.3f, 0.3f, 0.3f}, 0xc9a6ff, true);
            break;
        }
        }
        m_exitProps.push_back(std::move(thing));
        m_rides.push_back(std::move(ride));
    }

    for (const RaidLoot& l : m_sim->loot()) {
        Prop p = prop(l.at);
        const float size = l.pouch ? 0.28f : 0.5f;
        piece(p, cube, {0.0f, 0.5f * size, 0.0f}, {1.3f * size, size, size}, l.id == kHatchKey ? kGold : 0x37a3a0);
        piece(p, cube, {0.0f, size + 0.02f, 0.0f}, {1.34f * size, 0.04f, 0.3f * size}, 0xf2f4f5, true);
        m_lootProps.push_back(std::move(p));
    }

    // Tall enough to be seen from anywhere on the ground.
    m_packProp = prop({});
    piece(m_packProp, cube, {0.0f, 0.3f, 0.0f}, {0.75f, 0.6f, 0.5f}, 0x8a5a2c);
    piece(m_packProp, cube, {0.0f, 6.0f, 0.0f}, {0.12f, 12.0f, 0.12f}, kAmberPaint, true);

    for (size_t i = 0; i < m_sim->machines().size(); ++i) {
        Prop p = prop({});
        piece(p, ball, {0.0f, 1.95f, 0.0f}, vec3(0.4f), 0xffffff, true); // first: its colour changes
        piece(p, cube, {0.0f, 0.7f, 0.0f}, {1.5f, 0.9f, 2.3f}, kSteel);
        piece(p, cube, {0.0f, 1.45f, -0.5f}, {0.8f, 0.6f, 0.9f}, 0x79858b);
        piece(p, cube, {0.0f, 1.45f, -1.2f}, {0.12f, 0.12f, 0.7f}, kDark);
        for (const float x : {-0.8f, 0.8f}) piece(p, cube, {x, 0.3f, 0.0f}, {0.3f, 0.6f, 2.5f}, kDark);
        m_machineProps.push_back(std::move(p));
    }
    placeProps(true);
}

void RaidScene::placeProps(bool jump) {
    const Raid* raid = m_sim->raid();
    const auto paint = [&](Entity e, u32 colour) { world().get<MeshRenderer>(e).material.color = color::hex(colour, 1.0f); };
    Transform sea = world().get<Transform>(m_water);
    sea.position.y = raid ? raid->water() : m_rules.tide.start;
    if (jump) world().setTransformImmediate(m_water, sea);
    else world().get<Transform>(m_water) = sea;

    const RaidMap map = raid ? RaidMap{} : m_sim->ground().map();
    for (size_t i = 0; i < m_exitProps.size(); ++i) {
        const ExitPlace& place = raid ? raid->place(i) : map.exits[i];
        if (place.kind == ExitKind::Gate) paint(m_gateLamp.pieces[0], !raid || raid->open(i) ? 0x9dffb8 : 0xff5a4a);
        const auto afloat = [&](const vec3& at) { return vec3(at.x, std::max(at.y, sea.position.y), at.z); };
        if (m_exitProps[i].root != kNullEntity) put(m_exitProps[i], afloat(place.at), true, jump);
        if (m_rides[i].root == kNullEntity) continue;
        const vec3 at = afloat(place.board);
        const bool here = raid && raid->exit(i).state == Raid::ExitState::Here;
        put(m_rides[i], at, here, jump);
        if (place.kind == ExitKind::Skip) {
            const float rod = kCable - at.y - 2.4f;
            world().setTransformImmediate(m_rides[i].pieces.back(), Transform{{0.0f, 2.4f + 0.5f * rod, 0.0f}, quat(1, 0, 0, 0), {0.08f, rod, 0.08f}});
        }
    }
    for (size_t i = 0; i < m_lootProps.size(); ++i) put(m_lootProps[i], m_sim->loot()[i].at, !m_sim->taken(i), jump);
    const bool lost = raid && raid->lostPack();
    put(m_packProp, lost ? raid->lostPack()->at : vec3(0.0f), lost, jump);
    for (size_t i = 0; i < m_machineProps.size(); ++i) {
        const StandInMachine& m = m_sim->machines()[i];
        put(m_machineProps[i], m.position(), true, jump, m.yaw());
        paint(m_machineProps[i].pieces[0], m.doing() == StandInMachine::Doing::Fighting ? 0xff3a2a : m.doing() == StandInMachine::Doing::Listening ? kAmberPaint : 0x9dffb8);
    }
}

// --- Drawing ----------------------------------------------------------------------------------

float RaidScene::angleTo(const vec3& p) const {
    const vec3 d = p - m_sim->motor().feet();
    return std::atan2(glm::dot(d, yawRight(m_sim->yaw())), glm::dot(d, yawForward(m_sim->yaw())));
}

void RaidScene::draw(float alpha, float dt) {
    if (m_page == Page::Start) {
        // A slow look down the ground behind the page.
        m_menuTime += math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
        camera.position = vec3(std::sin(m_menuTime * 0.05f) * 12.0f, 19.0f, 12.0f);
        camera.fovY = math::radians(50.0f);
        camera.lookAt(vec3(0.0f, -2.0f, -62.0f));
        return;
    }
    const float a = m_sim->running() ? alpha : 1.0f; // once it is over the body stands still
    const PlayerMotor& motor = m_sim->motor();
    const CameraPose c = m_sim->camera(a);
    camera.position = c.eye;
    camera.rotation = c.rotation();
    camera.fovY = math::radians(c.fov);

    PlayerPose p;
    p.feet = motor.feet(a);
    p.velocity = motor.velocity();
    p.yaw = m_sim->yaw();
    p.pitch = m_sim->pitch();
    p.state = motor.state();
    p.sprinting = motor.sprinting();
    p.gunLowered = motor.gunLowered();
    p.alive = m_sim->alive();
    p.crouch = motor.crouchBlend(a);
    p.stride = motor.stridePhase(a);
    p.climb = motor.climbProgress(a);
    p.roll = motor.rollProgress(a);
    p.rollDirection = motor.rollDirection();
    p.slideDirection = motor.slideDirection();
    p.dip = m_sim->cameraRig().dip(a);
    p.side = m_sim->cameraRig().side(a);
    p.weapon = p.nextWeapon = kBodkin;
    p.gun = gunLine(p.feet, p.crouch, p.yaw, p.pitch, p.side, kBodkin);
    p.cameraDistance = glm::length(c.eye - c.pivot);
    p.fadeDistance = m_tuning.camera.fadeDistance;
    m_player.pose(p, dt);
    if (m_options.shot >= 13 && m_options.shot <= 19) { // a site from above
        const RaidSite& s = RaidGround::sites()[static_cast<size_t>(m_options.shot - 13)];
        camera.position = {-20.0f, s.height + 30.0f, s.from + 22.0f};
        camera.fovY = math::radians(70.0f);
        camera.lookAt({0.0f, s.height, s.middle() + 4.0f});
        m_hud.setVisible(false);
    }
}

void RaidScene::updateHud(float dt) {
    RaidHudState s;
    s.error = m_saveError;
    if (m_page == Page::Ending) {
        s.ending = m_result->how == RaidEnd::Down ? "You went down" : "The sea took you";
        m_hud.update(s, dt);
        return;
    }
    const Raid& raid = *m_sim->raid();
    const PlayerMotor& motor = m_sim->motor();
    const vec3 feet = motor.feet();
    s.left = clockText(raid.left()) + " left";
    s.phase = std::string(phaseName(raid.phase())) + ", clock " + clockText(raid.seconds()) + " of " + clockText(static_cast<double>(raid.times().length));
    s.hurry = raid.phase() == Phase::LastWater;

    const float ground = RaidGround::height(feet.x, feet.z), water = raid.water();
    s.place = where(feet.z);
    s.water = "Water " + metres(water) + (raid.phase() == Phase::Ebb ? ", falling" : raid.phase() == Phase::Slack ? ", at its lowest" : ", rising") + "; ground " + metres(ground);
    const double floods = raid.untilFlooded(ground);
    s.floods = floods <= 0.0 ? "Under water here, " + metres(water - ground) + " deep" : floods >= kNever ? "Stays dry here to the end" : "Floods here in " + clockText(floods);
    s.floodsSoon = floods < 60.0;

    for (size_t i = 0; i < raid.exits(); ++i) {
        const Raid::ExitState state = raid.exit(i).state;
        const ExitPlace& place = raid.place(i);
        const bool now = state == Raid::ExitState::Coming || state == Raid::ExitState::Here;
        const bool open = raid.open(i) && state != Raid::ExitState::Used && (place.kind != ExitKind::Hatch || m_sim->pack().count(kHatchKey) > 0);
        s.exits.push_back({place.name, raid.status(i), glm::length(raid.afloat(place.at) - feet), now, open});
    }
    if (raid.lostPack()) {
        s.lostPack = true;
        s.packDistance = glm::length(raid.lostPack()->at - feet);
        s.packAngle = angleTo(raid.lostPack()->at);
    }
    s.health = m_sim->health();
    s.maxHealth = m_tuning.health.health;
    s.stamina = motor.stamina();
    s.maxStamina = m_tuning.move.staminaMax;
    for (const StandInPack::Item& i : m_sim->pack().items())
        s.things.push_back({m_sim->pack().describe(StandInPack::write({i})).front() + (i.pouch ? " (dry pouch)" : ""), i.from == StandInPack::From::Found});
    s.prompt = m_sim->prompt();
    // "Skip, lightship: Opens at 4:00" only says why not.
    s.canUse = std::none_of(s.exits.begin(), s.exits.end(), [&](const auto& e) { return s.prompt.starts_with(e.name + ":"); });
    m_hud.update(s, dt);
}

void RaidScene::render(Renderer& renderer, float alpha) {
    const float dt = playing() ? math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f) : 0.0f;
    draw(alpha, dt);
    if (playing()) updateHud(dt);
    Scene::render(renderer, alpha);
    drawRobotModels(world(), renderer, alpha); // the player
}

// --- Screenshots ------------------------------------------------------------------------------

void RaidScene::stage() {
    using From = StandInPack::From;
    const Json own = StandInPack::write({{"halyard", 1, From::Own}, {"halyard_round", 56, From::Own}, {"bandage", 3, From::Own}, {"big_pack", 1, From::Own}});
    const RaidMap map = m_sim->ground().map();
    const auto exit = [&](const std::string& name) {
        for (size_t i = 0; i < map.exits.size(); ++i)
            if (map.exits[i].name == name) return i;
        return size_t(0);
    };
    const auto stand = [&](const vec3& at, float yaw, float pitch) {
        m_sim->motor().teleport(at);
        m_sim->setLook(yaw, pitch);
        for (int i = 0; i < 40; ++i) m_sim->step({}, false, 1.0f / 60.0f);
    };
    const auto use = [&] { m_sim->step({}, true, 1.0f / 60.0f); };
    const float west = 0.5f * math::kPi, up = math::kPi; // up: to the shore
    m_profile.home = own;
    m_profile.raids = 2;
    const LostPack old{map.wrack({4.0f, 0.0f, -70.0f}, m_rules.times.wrackLine), StandInPack::write({{"scupper", 1, From::Own}, {"scupper_round", 24, From::Own}, {"copper_cable", 3, From::Found}}), 2};

    switch (m_options.shot) {
    case 1:
        openStart();
        return;
    case 2: // at the gate at the start
        setOut(RaidSim::Kit::Free);
        stand({-36.5f, 5.0f, -16.5f}, west - 0.12f, -0.02f);
        break;
    case 3: // down the ground at slack water
        setOut(RaidSim::Kit::Free);
        m_sim->skipAhead(400.0f);
        stand({-2.0f, 5.0f, -46.0f}, 0.0f, -0.08f);
        break;
    case 4: { // the skip is here
        const ExitPlace& p = map.exits[exit("Skip, lightship")];
        setOut(RaidSim::Kit::Own);
        m_sim->skipAhead(300.0f);
        stand(p.at + vec3(-1.5f, 0.0f, -1.2f), up + 0.12f, 0.02f);
        use();
        m_sim->skipAhead(41.0f);
        break;
    }
    case 5: { // in the water at a bell buoy, and the boat is here
        const size_t i = exit("Boat, Pumphouse Nine");
        const ExitPlace& p = map.exits[i];
        setOut(RaidSim::Kit::Own);
        m_sim->skipAhead(static_cast<float>(m_sim->raid()->window(i).from) + 60.0f);
        stand(m_sim->raid()->afloat(p.at) + vec3(2.0f, -1.0f, -1.0f), up + 0.25f, -0.05f);
        use();
        m_sim->skipAhead(46.0f);
        for (int k = 0; k < 90; ++k) m_sim->step({}, false, 1.0f / 60.0f); // up to where the water is now
        break;
    }
    case 6: // the lost pack on the wrack line
        m_profile.pack = old;
        setOut(RaidSim::Kit::Free);
        stand({1.0f, 5.0f, -4.0f}, up + 0.25f, 0.05f);
        break;
    case 7: { // got out by the gate with something found
        m_profile.pack = old;
        setOut(RaidSim::Kit::Own);
        m_sim->skipAhead(500.0f);
        for (const size_t loot : {size_t(0), size_t(2)}) {
            stand(m_sim->loot()[loot].at + vec3(0.8f, 0.0f, 0.0f), 0.0f, 0.0f);
            use();
        }
        stand(map.exits[0].at, west, 0.0f);
        finish();
        return;
    }
    case 8: // went down, seen as the page after the two seconds
    case 11: // and in them
        setOut(RaidSim::Kit::Own);
        m_sim->skipAhead(500.0f);
        stand(m_sim->loot()[0].at + vec3(0.8f, 0.0f, 0.0f), 0.0f, 0.0f);
        use();
        m_sim->hurt(100.0f, {0.0f, 3.0f, -60.0f});
        use();
        finish();
        placeProps(true);
        if (m_options.shot == 8) openEnd();
        return;
    case 9: // paused
        setOut(RaidSim::Kit::Own);
        openPause();
        return;
    case 10: // the start page in the middle of a raid, with a pack lost before
        setOut(RaidSim::Kit::Own);
        m_sim->skipAhead(500.0f);
        m_profile.raid = m_sim->checkpoint();
        m_profile.pack = old;
        openStart();
        return;
    case 13: case 14: case 15: case 16: case 17: case 18: case 19: // the seven sites from above, dry; see draw()
        setOut(RaidSim::Kit::Free);
        m_sim->skipAhead(400.0f);
        break;
    default: // 12: as much on the screen as there can be
        m_profile.pack = old;
        setOut(RaidSim::Kit::Own);
        m_sim->skipAhead(1000.0f);
        for (size_t i = 0; i < m_sim->loot().size(); ++i) {
            m_sim->motor().teleport(m_sim->loot()[i].at);
            use();
        }
        stand(map.exits[exit("Skip, lightship")].at + vec3(-1.0f, 0.0f, -1.0f), up, 0.0f);
        m_sim->hurt(40.0f, m_sim->motor().feet() + vec3(-3.0f, 0.0f, 0.0f));
        m_saveError = "Not saved: can't write '/home/somebody/.local/share/Standard/Wrackline-raid/saves/wrackline-raid.save.tmp'";
        break;
    }
    placeProps(true);
}

// --- Self-test --------------------------------------------------------------------------------

// Presses real keys on the real scene and checks what comes out. Counted in drawn frames, because
// no step runs while a page is open; what has to take a certain time waits for it.
void RaidScene::selftestStep() {
    // Through SDL's own queue, so they arrive like any other key: on the next frame.
    const auto press = [](SDL_Scancode key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        SDL_PushEvent(&e);
    };
    const auto tap = [&](SDL_Scancode key) {
        press(key, true);
        m_releases.push_back({key, m_frame + 2});
    };
    const int t = m_frame - m_phaseStart;
    const bool slow = app().timing().timeSeconds - m_phaseTime > 60.0; // whatever it waits for won't come
    ++m_frame;
    std::erase_if(m_releases, [&](const auto& r) {
        if (m_frame <= r.second) return false;
        press(static_cast<SDL_Scancode>(r.first), false);
        return true;
    });
    const auto check = [&](bool ok, const std::string& what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_failures;
    };
    const auto go = [&](int phase) {
        m_phase = phase;
        m_phaseStart = m_frame, m_phaseTime = app().timing().timeSeconds;
        m_sub = 0;
    };
    const auto done = [&] {
        g_exitCode = m_failures ? 1 : 0;
        if (m_failures) SD_INFO("selftest: FAILED"); // else onQuit() has the last word
        app().quit(g_exitCode);
        go(-1);
    };
    // True once it is so; gives up after a while.
    const auto until = [&](bool ok, const std::string& what) {
        if (ok) check(true, what);
        else if (slow) {
            check(false, what);
            done();
        }
        return ok;
    };
    const auto read = [&] {
        RaidProfile p;
        std::string error;
        if (!m_store->read(p, &error)) check(false, "the file can be read: " + error);
        return p;
    };
    const auto stand = [&](const vec3& at, float yaw) {
        m_sim->motor().teleport(at);
        m_sim->setLook(yaw, 0.0f);
    };
    const auto place = [&](const std::string& name) {
        for (size_t i = 0; i < m_sim->raid()->exits(); ++i)
            if (m_sim->raid()->place(i).name == name) return i;
        return size_t(0);
    };
    const std::string blocked = app().saves().pathOf(RaidStore::kSlot) + ".tmp";
    static const char* const kExits[] = {"Causeway gate", "Skip, lightship", "Boat, Cable Halls", "Service hatch"};
    const Raid* raid = m_sim->raid();
    const float west = 0.5f * math::kPi, up = math::kPi;

    switch (m_phase) {
    case 0: // the start page, then the free kit
        if (t == 0) {
            check(m_page == Page::Start && !m_profile.inRaid() && m_profile.raids == 0, "a clean folder starts at home");
            check(app().timeScale() == 0.0f, "nothing moves behind the start page");
        }
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "Enter sets out")) {
            check(m_sim->pack().count("bodkin") == 1 && m_sim->pack().count("halyard") == 0, "with the free kit");
            check(read().inRaid() && read().raids == 1, "the raid is in the file as soon as it begins");
            m_feetWas = m_sim->motor().feet();
            press(SDL_SCANCODE_W, true);
            m_sinceSave = m_rules.times.autosaveEvery - 0.5f; // not a whole minute here
            go(1);
        }
        break;
    case 1: // walk, then pause
        if (m_sub == 0 && raid->seconds() > 1.5) {
            press(SDL_SCANCODE_W, false);
            check(m_sim->motor().feet().z < m_feetWas.z - 2.0f, "W walks toward the sea");
            const double saved = read().raid["raid"]["seconds"].get<double>();
            check(saved > 0.3 && saved < 1.0, "the raid was saved on the way");
            tap(SDL_SCANCODE_ESCAPE);
            m_sub = 1;
            break;
        }
        if (m_sub == 1 && until(m_page == Page::Pause, "Esc opens the pause page")) {
            m_secondsWas = raid->seconds();
            m_waterWas = world().get<Transform>(m_water).position.y;
            m_feetWas = m_sim->motor().feet();
            m_stepsWas = app().timing().fixedSteps;
            press(SDL_SCANCODE_W, true); // does nothing here
            go(2);
        }
        break;
    case 2: // nothing moves for a second and a half; save, and go on from the file
        if (m_sub == 0 && app().timing().timeSeconds - m_phaseTime > 1.5) {
            m_sub = m_frame;
            press(SDL_SCANCODE_W, false);
            check(raid->seconds() == m_secondsWas, "the raid's clock stands still while the page is open");
            check(world().get<Transform>(m_water).position.y == m_waterWas && m_sim->water() == m_waterWas, "so does the water");
            check(app().timing().fixedSteps == m_stepsWas && app().timeScale() == 0.0f, "so do its waves: no step ran");
            check(m_sim->motor().feet() == m_feetWas, "and you");
            check(read().raid == m_sim->checkpoint(), "the pause saved the raid");
            tap(SDL_SCANCODE_DOWN);
        }
        if (m_sub > 0 && m_frame == m_sub + 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub > 0 && m_frame > m_sub + 4 && until(m_page == Page::Start, "\"Save and go to the start page\" goes there")) {
            m_resumed = Json();
            m_profile = read(); // as after a new start
            check(m_profile.inRaid(), "the file has the raid");
            openStart();
            go(3);
        }
        break;
    case 3:
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "\"Go on with raid 1\" goes on")) {
            const Json& was = m_profile.raid;
            check(m_resumed["raid"] == was["raid"] && m_resumed["raid"]["seconds"] == m_secondsWas, "the clock and the exits are as they were");
            check(m_resumed["parts"]["player"] == was["parts"]["player"] && glm::length(m_sim->motor().feet() - m_feetWas) < 0.1f, "you stand where you stood");
            check(m_resumed["carried"] == was["carried"] && m_sim->pack().count("bodkin_round") == 24, "with the same pack");
            check(m_resumed == was, "and everything else is the same too");
            m_round = 0;
            go(5);
        }
        break;
    case 4: // on the start page: the next raid, with the free kit
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && m_page == Page::Play) go(5);
        else if (slow) until(false, "the next raid begins");
        break;
    case 5: { // each way out once
        const std::string name = kExits[m_round];
        const size_t i = place(name);
        const ExitPlace& p = raid->place(i);
        if (t == 0) {
            if (m_round == 0) {
                stand(p.at + vec3(4.0f, 0.05f, 0.0f), west);
                press(SDL_SCANCODE_W, true);
                go(6);
                break;
            }
            m_sim->skipAhead(static_cast<float>(m_round == 3 ? 300.0 : raid->window(i).from + 10.0));
            if (m_round == 3) stand(m_sim->loot()[1].at + vec3(1.0f, 0.05f, 0.0f), west);
            else stand(raid->afloat(p.at) + vec3(-1.0f, m_round == 2 ? -1.0f : 0.05f, 0.0f), up);
        }
        if (t == 3) tap(SDL_SCANCODE_E);
        if (t <= 3) break;
        if (m_round == 3) {
            if (m_sub == 0 && until(m_sim->pack().count(kHatchKey) == 1, "E takes the hatch key")) {
                stand(p.at + vec3(0.5f, 0.2f, 0.5f), up);
                m_sub = m_frame;
            } else if (m_sub > 0 && m_frame == m_sub + 4) {
                tap(SDL_SCANCODE_E);
                go(6);
            }
            break;
        }
        if (until(raid->exit(i).state == Raid::ExitState::Coming, m_round == 1 ? "E calls the skip" : "E rings for the boat")) {
            m_sim->skipAhead(m_round == 1 ? 41.0f : 46.0f);
            check(raid->exit(i).state == Raid::ExitState::Here, "and it comes");
            placeProps(true);
            check(world().get<MeshRenderer>(m_rides[i].pieces[0]).visible, "and can be seen");
            stand(raid->afloat(p.board) + vec3(0.0f, m_round == 2 ? -1.0f : 0.05f, -3.0f), up);
            press(SDL_SCANCODE_W, true);
            go(6);
        }
        break;
    }
    case 6: // out, and the last page
        if (m_sub == 0 && until(m_page == Page::End, std::string("out by: ") + kExits[m_round])) {
            press(SDL_SCANCODE_W, false);
            check(m_result && m_result->how == RaidEnd::Left && m_result->exit == kExits[m_round], "the last page says so");
            check(!read().inRaid(), "the file has no raid to go on with");
            m_sub = 1;
            m_phaseStart = m_frame, m_phaseTime = app().timing().timeSeconds;
            break;
        }
        if (m_sub == 1 && t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 1 && t > 4 && m_page == Page::Start) go(++m_round < 4 ? 4 : 7);
        else if (m_sub == 1 && slow) until(false, "Enter goes on to the start page");
        break;
    case 7: // your own things this time, and down
        if (t == 4) tap(SDL_SCANCODE_DOWN);
        if (t == 8) tap(SDL_SCANCODE_RETURN);
        if (t > 8 && until(m_page == Page::Play, "set out again")) {
            check(m_profile.raids == 5 && m_sim->pack().count("halyard") == 1 && m_sim->pack().count("bodkin") == 0, "with your own things, in raid 5");
            check(read().home.is_array() && read().home.empty(), "which are not at home any more");
            go(8);
        }
        break;
    case 8:
        if (t == 4) {
            check(m_rules.rules(raid->difficulty()).whenDown == WhenDown::OneRaidToFetch, "this is Fair Tide");
            tap(SDL_SCANCODE_K);
        }
        if (m_sub == 0 && t > 4 && until(std::abs(m_sim->health() - 50.0f) < 0.1f, "K takes 50 health")) {
            m_sub = m_frame + 4;
            break;
        }
        if (m_sub > 0 && m_frame == m_sub) tap(SDL_SCANCODE_K);
        if (m_sub > 0 && until(m_page == Page::Ending, "and again: down")) {
            m_stepsWas = app().timing().fixedSteps;
            const RaidProfile p = read();
            check(!p.inRaid() && p.pack.has_value(), "the file knows at once, and where the pack lies");
            go(9);
        }
        break;
    case 9:
        if (m_sub == 0 && until(m_page == Page::End, "then the last page")) {
            const u64 steps = app().timing().fixedSteps - m_stepsWas;
            check(steps >= 100 && steps <= 140, "after about two seconds");
            check(m_result && m_result->how == RaidEnd::Down && m_result->pack && !m_result->lost.empty(), "the pack is lost, and can be fetched");
            m_sub = 1;
            m_phaseStart = m_frame, m_phaseTime = app().timing().timeSeconds;
            break;
        }
        if (m_sub == 1 && t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 1 && t > 4 && m_page == Page::Start) go(10);
        else if (m_sub == 1 && slow) until(false, "Enter goes on to the start page");
        break;
    case 10: // fetch it
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "the next raid begins")) {
            check(raid->lostPack().has_value(), "the lost pack lies there");
            if (raid->lostPack()) stand(raid->lostPack()->at + vec3(-1.0f, 0.4f, 0.0f), -west);
            go(11);
        }
        break;
    case 11:
        if (t == 4) tap(SDL_SCANCODE_E);
        if (m_sub == 0 && t > 4 && until(!raid->lostPack() && m_sim->pack().count("halyard") == 1, "E takes it back")) {
            check(m_sim->pack().count("halyard_round") == 56 && !world().get<MeshRenderer>(m_packProp.pieces[0]).visible, "with all that was in it");
            m_secondsWas = raid->seconds();
            tap(SDL_SCANCODE_T);
            m_sub = 1;
            break;
        }
        if (m_sub == 1 && until(raid->seconds() > m_secondsWas + 60.0, "T jumps one minute ahead")) {
            std::filesystem::create_directory(blocked); // now nothing can be written there
            go(12);
        }
        break;
    case 12: // a save that fails, and one that can't be read
        if (t == 4) tap(SDL_SCANCODE_ESCAPE);
        if (m_sub == 0 && t > 4 && until(m_page == Page::Pause, "Esc opens the pause page")) {
            check(!m_saveError.empty(), "which says that it could not save: " + m_saveError);
            check(read().raid["raid"]["seconds"].get<double>() < 1.0, "the file from before is still good");
            std::filesystem::remove(blocked);
            tap(SDL_SCANCODE_DOWN);
            m_sub = m_frame + 4;
            break;
        }
        if (m_sub > 0 && m_frame == m_sub) tap(SDL_SCANCODE_RETURN);
        if (m_sub > 0 && until(m_page == Page::Start, "to the start page")) {
            check(m_saveError.empty() && read().raid == m_sim->checkpoint(), "saved on the second try");
            m_profile.raid["carried"] = "broken";
            openStart();
            go(13);
        }
        break;
    case 13:
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 0 && t > 4 && until(!m_error.empty(), "a raid that can't be read is not gone on with")) {
            const RaidProfile p = read();
            check(m_page == Page::Start && !p.inRaid() && p.raids == 5 && p.pack.has_value(), "it is as if you had never set out");
            m_sub = m_frame + 4;
            break;
        }
        if (m_sub > 0 && m_frame == m_sub) tap(SDL_SCANCODE_RETURN);
        if (m_sub > 0 && m_page == Page::Play) {
            m_sim->skipAhead(static_cast<float>(raid->left()) - 30.0f);
            go(14);
        }
        break;
    case 14: // to the last second
        if (t == 4) tap(SDL_SCANCODE_T);
        if (m_sub == 0 && t > 4 && until(m_page == Page::Ending, "the sea takes you at the end")) {
            check(m_result && m_result->how == RaidEnd::Sea && !read().inRaid(), "and the file knows");
            m_sub = 1;
        }
        if (m_sub == 1 && m_page == Page::End) {
            m_sub = 2;
            m_phaseStart = m_frame + 10;
        }
        if (m_sub == 2 && t == 4) tap(SDL_SCANCODE_RETURN);
        if (m_sub == 2 && m_page == Page::Start) go(15);
        else if (slow) until(false, "the last page and the start page after it");
        break;
    case 15: // and close the window in the middle of one: onQuit() has the last check
        if (t == 4) tap(SDL_SCANCODE_RETURN);
        if (t > 4 && until(m_page == Page::Play, "one more raid")) m_sub = 1, m_phase = 16;
        break;
    case 16:
        if (raid->seconds() > 0.5) done();
        break;
    default: break;
    }
}

} // namespace wl
