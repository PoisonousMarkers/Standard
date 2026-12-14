// RELIEF: a first-person exploration game for the Standard engine.
//
// You are the relief keeper for one night at Sallow Reach Wayhouse. The design
// is in the project's game/design.md (section numbers in comments refer to it)
// and every spoken or written word comes from narrative/script.md.
//
// This file is the whole game: the causeway and porch, the five rooms and the
// cellar, Wick, Tallow and Snuff, the eleven-step hidden sequence and both
// endings. It runs on the engine's FirstPersonController, Collider queries,
// tweens, model loading and audio channels.
//
// Timing: walking and collision run in fixedUpdate; everything else runs in
// update at frame rate through simulate(dt), which the self tests call several
// times a frame to play the game faster than real time.
#include <Standard.h>
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

using namespace sd;

namespace {

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

vec3 rgb(unsigned hex) { return color::hex(hex); }
vec4 rgba(unsigned hex, float a = 1.0f) { return color::hex(hex, a); }

constexpr float kWalkSpeed = 2.4f;
constexpr float kReach = 2.2f;
constexpr float kWallH = 3.0f;
constexpr float kWallT = 0.2f;
constexpr float kDoorH = 2.2f;
constexpr float kCellarY = -4.0f;
constexpr float kCellarH = 2.2f;
// The PBR renderer's lights fall off inverse-square: every LightCtl base is scaled by this.
constexpr float kLightGain = 2.6f;
constexpr float kFlameGlow = 12.0f; // emissiveIntensity for small flames (they bloom)

// Yaw (radians, 0 faces -Z) that turns a model's front toward a direction on XZ.
float yawToward(vec3 d) { return std::atan2(-d.x, -d.z); }

// ---------------------------------------------------------------------------
// Items (section 6)
// ---------------------------------------------------------------------------

struct ItemDef {
    const char* id;
    const char* name;
    const char* examine;
    unsigned color;
    unsigned dot; // flame dot colour, 0 = none
};

const ItemDef kItems[] = {
    {"papers", "Relief papers", "", 0xD8D0B8, 0},
    {"can_empty", "Oil can", "An oil can. Empty. Dented.", 0x7A7A70, 0},
    {"can_full", "Oil can (full)", "Pale oil. It smells of nothing.", 0xB8B49A, 0},
    {"charcoal", "Charcoal stub", "Charcoal from the stove. Still warm.", 0x1A1A1A, 0},
    {"lantern_unlit", "Lantern", "A small lantern. Cold. The brass tag is blank.", 0x3A3020, 0},
    {"lantern_named", "Lantern", "A small lantern. Cold. The tag says FLINT.", 0x3A3020, 0},
    {"lantern_pale", "Lantern", "Full of pale oil. The wick will not take it.", 0x3A3020, 0xB8B49A},
    {"lantern_dark", "Lantern", "Full of something dark. It is warmer than it should be.", 0x3A3020, 0x301008},
    {"lantern_lit", "Lantern (lit)", "It burns without flickering. You feel slightly less cold. Slightly less.", 0x3A3020, 0xFFD9A0},
    {"snuff_tag", "Brass tag", "SNUFF. It pulls, very gently, toward the stair.", 0xB09040, 0},
    {"snuff_lantern", "Old lantern", "The flame is the size of a seed. It leans away from you.", 0xA01808, 0},
};

const ItemDef* findItem(const std::string& id) {
    for (const auto& it : kItems)
        if (id == it.id) return &it;
    return nullptr;
}

bool isLantern(const std::string& id) { return id.rfind("lantern_", 0) == 0; }

// ---------------------------------------------------------------------------
// Game state (section 11.1 / 11.2)
// ---------------------------------------------------------------------------

struct GameState {
    std::unordered_map<std::string, int> flags;
    std::array<std::string, 4> slots;
    int selected = -1;

    int get(const std::string& k) const {
        auto it = flags.find(k);
        return it == flags.end() ? 0 : it->second;
    }
    void set(const std::string& k, int v) { flags[k] = v; }
    int seq() const { return get("seq"); }

    bool has(const std::string& id) const {
        for (const auto& s : slots)
            if (s == id) return true;
        return false;
    }
    std::string selectedItem() const { return selected >= 0 ? slots[selected] : std::string(); }
    bool give(const std::string& id) {
        for (auto& s : slots)
            if (s.empty()) {
                s = id;
                return true;
            }
        return false;
    }
    void take(const std::string& id) {
        for (int i = 0; i < 4; ++i)
            if (slots[i] == id) {
                slots[i].clear();
                if (selected == i) selected = -1;
            }
    }
    // Replace an item in place (keeps its slot and selection).
    void swap(const std::string& from, const std::string& to) {
        for (auto& s : slots)
            if (s == from) s = to;
    }
};

// ---------------------------------------------------------------------------
// Dialogue data (section 7, narrative/script.md section 2)
// ---------------------------------------------------------------------------

enum class NodeMode { Normal, Once, Cycle };

struct DialogueNode {
    std::string id; // also the voice file prefix: assets/voice/<id>_<n>.wav
    std::function<bool(const GameState&)> when; // empty = always
    NodeMode mode = NodeMode::Normal;
    std::vector<std::string> lines;
    std::function<void()> effect; // runs after the last line
    std::function<void(size_t)> onLine; // optional: runs as each line starts (0-based)
};

// A show rule: the node played when one of `items` is used on the NPC. First match wins.
struct ShowRule {
    std::vector<std::string> items;
    DialogueNode node;
};

struct NpcDef {
    std::string name;
    vec3 color;
    std::string blip;
    float charsPerSecond = 40.0f;
    std::vector<DialogueNode> talk;
    std::vector<ShowRule> show;
    std::string fallback;
    std::string fallbackId;
};

// ---------------------------------------------------------------------------
// Runtime structures
// ---------------------------------------------------------------------------

struct Interactable {
    std::string id;
    Entity collider = kNullEntity; // entity carrying the kLayerInteractable Collider
    std::function<void(const std::string& selected)> use;
};

// Component on an interactable's collider entity, pointing back at its rules.
struct InteractRef {
    Interactable* target = nullptr;
};

// A light whose intensity the game drives: base * flicker * global dip.
struct LightCtl {
    float base = 1.0f;
    float flicker = 0.0f; // fraction, e.g. 0.15 = +-15%
    float hz = 1.0f;
    float phase = 0.0f;
};

// How a wall run is dressed with the room kit (tools/blender/kit.py). No piece: flat boxes.
struct Kit {
    const char* piece = nullptr;
    vec4 tint{1.0f};
    float pieceH = kWallH;  // row height on the wall (pieces are stretched to it)
    float nativeH = kWallH; // the model's own height
    int side = 0;           // +1/-1: dress only the face toward +/- the wall normal (half depth, offset to it)
    float depth = 1.0f;     // depth scale (one-sided runs use 0.5)
    float shift = 0.0f;     // move the pieces along the wall normal
    bool frames = true;     // line doorway gaps with a door_frame
    bool casters = true;    // hidden shadow-caster boxes inside the pieces (the pieces cast none)
};

// A room colour as a gentle tint on the PBR art: keep its hue, not its darkness.
vec4 hueTint(unsigned hex, float amount = 0.5f) {
    vec3 c = rgb(hex);
    float m = std::max({c.r, c.g, c.b, 1e-3f});
    return vec4(glm::mix(vec3(1.0f), c / m, amount), 1.0f);
}

// Widths of the pieces that tile a run of `len` metres: 2 m modules stretched by at most 15%,
// else whole modules and one narrower end piece.
std::vector<float> kitSpans(float len) {
    int n = std::max(1, static_cast<int>(std::lround(len / 2.0f)));
    float s = len / (2.0f * static_cast<float>(n));
    if (s >= 0.85f && s <= 1.15f) return std::vector<float>(static_cast<size_t>(n), len / static_cast<float>(n));
    int whole = static_cast<int>(std::floor(len / 2.0f));
    std::vector<float> out(static_cast<size_t>(whole), 2.0f);
    out.push_back(len - 2.0f * static_cast<float>(whole));
    return out;
}

// A group of entities that move together (NPC bodies, doors, the hatch lid).
struct Rig {
    vec3 position{0.0f};
    float yaw = 0.0f;   // radians, 0 faces -Z
    float pitch = 0.0f; // about the rig's local X, applied after yaw
    struct Part {
        Entity e;
        Transform local;
    };
    std::vector<Part> parts;
};

struct Area {
    std::string id;
    AABB box;
    vec3 ambient;
    vec3 fogColor;
    float fogStart;
    float fogEnd;
    float music;
};

struct DialogueLine {
    std::string speaker;
    vec3 color;
    std::string text;
    float cps;
    std::string blip;
    std::string voice; // assets/voice/<voice>.wav, played when the line starts (silent if missing)
};

struct Options {
    bool selftest = false; // --selftest / --selftest-a play the game by script and save screenshots
    char path = 'B';       // which ending the self test drives
    int speed = 1;         // simulation steps per frame (self tests default to 4)
    bool captureTitle = false; // --capture-title: save relief_title.png from the title screen and quit
    bool perf = false;     // --perf logs frame times every 5 s (fps, 1% low, worst) per area
    int qaSeq = -1;        // --qa-ooo N: at seq N, try every interactable with every held item, then finish
};
Options g_options;
int g_exitCode = 0;
bool g_finishedOnce = false;  // an ending has been seen this session (the title then gets Wick's line)
bool g_titleMusicOn = false;  // the title screen left mus_dusk playing for the porch to pick up
std::unique_ptr<Scene> makeTitleScene();

// ---------------------------------------------------------------------------
// The game scene
// ---------------------------------------------------------------------------

class ReliefScene : public Scene {
public:
    void onEnter() override {
        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 24, 12));
        m_rng.seed(1907);

        camera.fovY = math::radians(70.0f);
        camera.nearPlane = 0.05f;
        camera.farPlane = 120.0f;

        m_player.walkSpeed = kWalkSpeed;
        m_player.runMultiplier = 1.0f; // no sprint (section 5)
        m_player.pitchLimit = math::radians(80.0f);
        m_player.lookSensitivity = 0.0024f;
        m_player.captureMouse = false; // the scene owns relative mouse mode (kept on during dialogue)

        buildAreas();
        buildPorch();
        buildHall();
        buildKitchen();
        buildPantry();
        buildDormitory();
        buildLampRoom();
        buildCellar();
        buildNpcs();
        defineDialogue();
        SD_INFO("RELIEF: {} room-kit pieces, {} entities", m_kitPieces, world().size());

        m_carriedLight = light({0, 0, 0}, 0xFFD9A0, 1.2f, 7.0f, 0.02f, 5.0f);
        world().get<PointLightComponent>(m_carriedLight).enabled = false;
        world().get<PointLightComponent>(m_carriedLight).volumetric = 0.3f; // do not haze your own view
        world().get<PointLightComponent>(m_carriedLight).castShadows = false;
        // Small fill lights on the people: no shadow maps, a little glow in the fog.
        for (Entity e : {m_wickLight, m_tallowLight, m_snuffLight, m_newcomerLight}) {
            auto& pl = world().get<PointLightComponent>(e);
            pl.castShadows = false;
            pl.volumetric = 0.5f;
        }
        setupLook();

        m_state.give("papers");
        m_state.set("clock_min", 340);

        // You start on the causeway, facing the house (section 4.1).
        m_player.setPosition({0.0f, 0.0f, 20.0f});
        m_player.setYawPitch(0.0f, -0.03f);
        applyAreaImmediate(areaAt(m_player.feet()));

        m_musicId = "mus_dusk";
        if (g_titleMusicOn && app().audio().musicPlaying()) app().audio().fadeMusicTo(currentMusicVolume(), 2.0f);
        else app().audio().playMusic(sound("mus_dusk"), currentMusicVolume(), 3.0f);
        g_titleMusicOn = false;
        m_ambienceId = "amb_wind";
        app().audio().playAmbience(sound("amb_wind"), ambienceVolume(), 3.0f);

        m_fade = 1.0f;
        drive(m_fade, 0.0f, 2.5f);
        m_titleTimer = g_options.selftest ? 6.0f : 0.0f; // the title screen has already said it

        if (g_options.selftest) buildSelftest();
        else {
            app().window().setRelativeMouse(true);
            m_skipLook = 2;
        }
    }

    // The look of the house under the HDR renderer: dark, cold shadows, warm flames.
    void setupLook() {
        environment.fogLightScattering = 0.25f;
        environment.fogNoise = 0.3f;
        auto& post = environment.post;
        post.exposureTarget = 0.1f;
        post.maxExposure = 1.5f; // a black room stays black instead of adapting up to grey haze
        post.shadowTint = vec3(-0.01f, 0.0f, 0.025f);
        post.highlightTint = vec3(0.03f, 0.012f, -0.015f);
        post.filmGrain = 0.045f;
        post.vignette = 0.45f;
        post.chromaticAberration = 0.15f;
        post.bloomIntensity = 0.07f;
    }

    void onExit() override {
        app().window().setRelativeMouse(false);
        releaseTestKeys();
    }

    // Walking and collision, at the fixed rate. Self tests run several steps per tick.
    void fixedUpdate(float dt) override {
        if (m_paused) return;
        for (int i = 0; i < g_options.speed; ++i) {
            if (g_options.selftest) driveWalker();
            m_player.setMovementLocked(!canMove());
            vec3 before = m_player.feet();
            m_player.fixedUpdate(world(), app().input(), dt);
            m_stepDistance += glm::length(m_player.feet() - before);
            if (m_stepDistance > 0.55f) {
                m_stepDistance = 0.0f;
                std::uniform_int_distribution<int> pick(1, 4);
                std::uniform_real_distribution<float> pitch(0.9f, 1.1f);
                sfx("step_wood_" + std::to_string(pick(m_rng)), 0.35f, pitch(m_rng));
            }
            checkTriggers();
        }
    }

    void update(float dtRaw) override {
        float dt = std::min(dtRaw, 0.1f);
        Input& in = app().input();

        if (in.pressed(SDL_SCANCODE_ESCAPE)) setPaused(!m_paused);
        if (m_paused) {
            if (in.pressed(SDL_SCANCODE_Q)) app().quit();
            if (in.pressed(MouseButton::Left)) setPaused(false);
            return;
        }
        if (in.pressed(SDL_SCANCODE_F2)) m_showFlags = !m_showFlags;

        // Mouse look. The first frames after capturing the mouse carry the cursor warp.
        if (m_skipLook > 0) --m_skipLook;
        else if (m_mode == Mode::Seated) {
            vec2 d = in.mouseDelta() * m_player.lookSensitivity;
            m_seatYaw = math::clamp(m_seatYaw - d.x, -math::radians(60.0f), math::radians(60.0f));
            m_seatPitch = math::clamp(m_seatPitch - d.y, -math::radians(40.0f), math::radians(40.0f));
        } else if (canLook()) {
            m_player.look(in.mouseDelta());
        }

        if (canInteract()) updateInventoryKeys(in);
        updateHover();

        bool interactPressed = in.pressed(SDL_SCANCODE_E) || in.pressed(MouseButton::Left);
        if (interactPressed) {
            if (m_endDone) return restart();
            if (dialogueActive()) {
                if (!m_dialogueAuto) advanceDialogue();
            } else if (m_panelOpen) closePanel();
            else if (canInteract() && m_hover) interact(*m_hover);
        }

        m_frameBreak = false;
        for (int i = 0; i < g_options.speed && !m_frameBreak; ++i) simulate(dt);
    }

    void render(Renderer& renderer, float alpha) override {
        if (m_mode == Mode::Seated || m_camBlend) {
            camera.position = m_camPos;
            camera.rotation = m_camRot;
            if (m_mode == Mode::Seated && !m_camBlend)
                camera.rotation = math::fromYawPitch(m_seatBaseYaw + m_seatYaw, m_seatPitch);
        } else {
            m_player.applyToCamera(camera, alpha);
        }
        // The carried lantern hangs just right of and below the eye (section 6).
        world().get<Transform>(m_carriedLight).position = camera.position + camera.rotation * vec3(0.25f, -0.3f, -0.4f);
        renderer.beginFrame(camera, environment);
        world().render(renderer, alpha); // things moved per frame carry NoInterpolation
        renderOverlay(renderer);
    }

    void renderOverlay(Renderer& r) override {
        if (g_options.perf) perfTick(); drawUi(r); }

private:
    enum class Mode { Play, Cutscene, Seated, LookOnly };

    bool uiOpen() const { return dialogueActive() || m_panelOpen; }
    bool canMove() const { return m_mode == Mode::Play && !uiOpen() && !m_lockMove && !m_paused; }
    bool canLook() const { return m_mode == Mode::LookOnly || (m_mode == Mode::Play && !uiOpen()); }
    bool canInteract() const { return m_mode == Mode::Play && !uiOpen() && !m_lockMove; }

    void setPaused(bool paused) {
        m_paused = paused;
        app().window().setRelativeMouse(!m_paused && !g_options.selftest);
        if (!m_paused) m_skipLook = 2;
        app().audio().fadeMusicTo(m_paused ? 0.25f * currentMusicVolume() : currentMusicVolume(), 0.3f);
    }

    // After an end card: back to the title screen.
    void restart() {
        g_finishedOnce = true;
        app().audio().stopAllSounds();
        app().audio().stopMusic(0.5f);
        app().setScene(makeTitleScene());
    }

    // One step of everything that is not walking: timers, rules, dialogue, world, lights.
    void simulate(float dt) {
        m_time += dt;
        m_titleTimer = std::max(0.0f, m_titleTimer - dt);
        m_lookTimer = std::max(0.0f, m_lookTimer - dt);
        m_invTimer = std::max(0.0f, m_invTimer - dt);
        m_flash = std::max(0.0f, m_flash - dt * 6.0f);
        m_dipTimer = std::max(0.0f, m_dipTimer - dt);

        m_tw.update(dt);
        if (g_options.selftest) runSelftest(dt);
        updateDialogue(dt);
        updateAreas(dt);
        updateWorld(dt);
        updateLights();
    }

    // ----- timers (engine tweens, on a clock the game can pause and speed up) ------

    TweenId tween(float duration, std::function<void(float)> apply) {
        apply(0.0f);
        return m_tw.custom(std::max(duration, 1e-3f), std::move(apply));
    }
    // Animate a member float. Tweens::to replaces whatever tween was driving it before.
    void drive(float& value, float target, float seconds) { m_tw.to(value, target, seconds); }
    void after(float seconds, std::function<void()> fn) { m_tw.after(seconds, std::move(fn)); }

    // ----- construction helpers ------------------------------------------------

    Material mat(unsigned hex, float a = 1.0f) { return Material{rgba(hex, a)}; }
    Material glow(unsigned hex, float strength = 1.0f, float intensity = 1.0f) {
        Material m{rgba(hex), rgb(hex) * strength};
        m.emissiveIntensity = intensity;
        m.castShadows = false; // emitters sit around their own light
        return m;
    }

    // A visible box. `layer` != 0 also makes it a collider on that layer.
    Entity block(vec3 center, vec3 size, const Material& m, u32 layer = 0) {
        Entity e = world().create(Transform{center, quat(1, 0, 0, 0), size});
        world().add<MeshRenderer>(e, m_cube, m);
        if (layer) world().add<Collider>(e, Collider::box(vec3(0.5f), layer));
        return e;
    }
    // An invisible collision box.
    Entity solid(vec3 center, vec3 size, u32 layer = kLayerDefault) {
        Entity e = world().create(Transform{center});
        world().add<Collider>(e, Collider::box(size * 0.5f, layer));
        return e;
    }
    Entity ball(vec3 center, float radius, const Material& m) {
        Entity e = world().create(Transform{center, quat(1, 0, 0, 0), vec3(radius * 2.0f)});
        world().add<MeshRenderer>(e, m_sphere, m);
        return e;
    }
    Entity light(vec3 pos, unsigned color, float intensity, float radius, float flicker = 0.0f, float hz = 1.0f) {
        Entity e = world().create(Transform{pos});
        world().add<PointLightComponent>(e, PointLightComponent{rgb(color), intensity, radius});
        world().add<LightCtl>(e, LightCtl{intensity, flicker, hz, static_cast<float>(m_lightCount++) * 1.7f});
        world().add<NoInterpolation>(e); // some follow people or the camera, written per frame
        return e;
    }

    ModelRef loadModel(const std::string& name) {
        auto it = m_models.find(name);
        if (it != m_models.end()) return it->second;
        ModelRef m = app().renderer().loadModel("models/" + name + ".glb");
        if (!m) SD_WARN("RELIEF: model '{}' missing, using a box", name);
        m_models[name] = m;
        return m;
    }
    // Attach a Blender model to an entity, or a plain box if the file will not load.
    // Returns the local transform the entity needs relative to the model origin.
    Transform attachModel(Entity e, const std::string& name, vec3 fbOffset, vec3 fbSize, unsigned fbColor, vec4 tint = vec4(1.0f)) {
        if (ModelRef m = loadModel(name)) {
            world().add<ModelRenderer>(e, ModelRenderer{m, tint});
            return Transform{};
        }
        world().add<MeshRenderer>(e, m_cube, Material{rgba(fbColor) * tint});
        return Transform{fbOffset, quat(1, 0, 0, 0), fbSize};
    }
    // A static prop: model origin at `pos`, turned by `yaw`. The fallback box is centred at pos + fbOffset.
    Entity prop(const std::string& name, vec3 pos, float yaw, vec3 fbOffset, vec3 fbSize, unsigned fbColor, vec4 tint = vec4(1.0f)) {
        Entity e = world().create();
        Transform local = attachModel(e, name, fbOffset, fbSize, fbColor, tint);
        quat q = glm::angleAxis(yaw, math::kUp);
        world().get<Transform>(e) = Transform{pos + q * local.position, q, local.scale};
        return e;
    }
    // The same as a movable rig part.
    void addModelPart(Rig& rig, const std::string& name, vec3 localPos, vec3 fbOffset, vec3 fbSize, unsigned fbColor) {
        Entity e = world().create();
        Transform local = attachModel(e, name, fbOffset, fbSize, fbColor);
        local.position += localPos;
        world().add<NoInterpolation>(e); // rigs are posed per frame in update()
        rig.parts.push_back({e, local});
    }
    void addPart(Rig& rig, MeshRef mesh, const Material& m, vec3 local, vec3 scale) {
        Entity e = world().create();
        world().add<MeshRenderer>(e, mesh, m);
        world().add<NoInterpolation>(e);
        rig.parts.push_back({e, Transform{local, quat(1, 0, 0, 0), scale}});
    }
    void applyRig(Rig& rig) {
        quat q = glm::angleAxis(rig.yaw, math::kUp) * glm::angleAxis(rig.pitch, math::kRight);
        for (auto& p : rig.parts) {
            Transform& t = world().get<Transform>(p.e);
            t.position = rig.position + q * p.local.position;
            t.rotation = q * p.local.rotation;
            t.scale = p.local.scale;
        }
    }
    void setRigVisible(Rig& rig, bool v) {
        for (auto& p : rig.parts) world().setActive(p.e, v);
    }

    Interactable& addInteractable(const std::string& id, vec3 center, vec3 size, std::function<void(const std::string&)> use) {
        m_interactables.push_back(std::make_unique<Interactable>(Interactable{id, kNullEntity, std::move(use)}));
        Interactable& it = *m_interactables.back();
        it.collider = world().create(Transform{center});
        world().add<Collider>(it.collider, Collider::box(size * 0.5f, kLayerInteractable));
        world().add<InteractRef>(it.collider, InteractRef{&it});
        return it;
    }
    Interactable& addInteractableSphere(const std::string& id, vec3 center, float radius, std::function<void(const std::string&)> use) {
        Interactable& it = addInteractable(id, center, vec3(1.0f), std::move(use));
        world().add<Collider>(it.collider, Collider::sphere(radius, kLayerInteractable));
        return it;
    }
    Interactable* findInteractable(const std::string& id) {
        for (auto& i : m_interactables)
            if (i->id == id) return i.get();
        return nullptr;
    }
    void setInteractableEnabled(const std::string& id, bool enabled) {
        if (Interactable* it = findInteractable(id)) world().get<Collider>(it->collider).enabled = enabled;
    }
    void setVisible(Entity e, bool v) {
        if (auto* mr = world().tryGet<MeshRenderer>(e)) mr->visible = v;
        if (auto* mr = world().tryGet<ModelRenderer>(e)) mr->visible = v;
    }
    void setEmissive(Entity e, vec3 emissive) {
        if (auto* mr = world().tryGet<MeshRenderer>(e)) mr->material.emissive = emissive;
    }

    // A wall collider box, drawn flat unless the kit dresses it.
    void wallBox(vec3 center, vec3 size, unsigned color, bool hidden, u32 layer = kLayerWall) {
        Entity e = world().create(Transform{center, quat(1, 0, 0, 0), size});
        if (!hidden) world().add<MeshRenderer>(e, m_cube, mat(color));
        world().add<Collider>(e, Collider::box(vec3(0.5f), layer));
    }
    // One kit model instance (no collider). Returns kNullEntity if the model will not load.
    Entity kitPiece(const std::string& name, vec3 pos, float yaw, vec3 scale, vec4 tint = vec4(1.0f)) {
        ModelRef m = loadModel(name);
        if (!m) return kNullEntity;
        // Walls, floors and ceilings are thousands of triangles a piece: drawing them into every shadow
        // cube face would multiply the frame's triangles tenfold. They cast no shadows; slim boxes
        // hidden inside them block the light instead (see kitWall, floorAndCeiling).
        static const char* const kNoShadow[] = {"wall_plank", "wall_plaster", "wall_stone", "floor_boards", "ceiling_boards", "post_lamp"};
        for (const char* n : kNoShadow)
            if (name == n)
                for (ModelPart& part : m->parts) part.material.castShadows = false;
        Entity e = world().create(Transform{pos, glm::angleAxis(yaw, math::kUp), scale});
        world().add<ModelRenderer>(e, ModelRenderer{m, tint});
        ++m_kitPieces;
        return e;
    }
    // A shadow caster for a stretch of kit wall: a box inside the pieces' core, never seen.
    void kitCaster(const Kit& k, bool alongX, float plane, float a, float b, float ya, float yb) {
        if (b - a < 0.01f) return;
        float n = plane + k.shift, d = 0.14f * k.depth;
        vec3 c = alongX ? vec3((a + b) * 0.5f, (ya + yb) * 0.5f, n) : vec3(n, (ya + yb) * 0.5f, (a + b) * 0.5f);
        block(c, alongX ? vec3(b - a, yb - ya, d) : vec3(d, yb - ya, b - a), mat(0x101010));
    }
    // Kit pieces for a rectangle of wall: along X (constant z = plane) or along Z (constant x),
    // from a to b, between heights ya and yb. Rows follow the kit grid up from the floor y0.
    void kitRun(const Kit& k, bool alongX, float plane, float a, float b, float ya, float yb, float y0, unsigned color) {
        float len = b - a;
        if (len < 0.01f || yb - ya < 0.01f) return;
        float n = plane + k.shift + static_cast<float>(k.side) * 0.05f;
        auto at = [&](float s, float y) { return alongX ? vec3(s, y, n) : vec3(n, y, s); };
        if (len < 0.6f) { // too short for a piece: a thin box in the room colour
            float d = kWallT * k.depth;
            block(at((a + b) * 0.5f, (ya + yb) * 0.5f), alongX ? vec3(len, yb - ya, d) : vec3(d, yb - ya, len), mat(color));
            return;
        }
        float yaw = alongX ? 0.0f : math::kPi * 0.5f;
        for (float cur = ya; cur < yb - 0.01f;) {
            float next = std::min(yb, y0 + (std::floor((cur - y0) / k.pieceH + 1e-3f) + 1.0f) * k.pieceH);
            float s = a;
            for (float w : kitSpans(len)) {
                kitPiece(k.piece, at(s + w * 0.5f, cur), yaw, {w * 0.5f, (next - cur) / k.nativeH, k.depth}, k.tint);
                s += w;
            }
            cur = next;
        }
    }
    // A whole wall run with doorway gaps: solid pieces, a squashed piece over each opening, a door_frame in it.
    void kitWall(const Kit& k, bool alongX, float plane, float a, float b, std::vector<std::pair<float, float>> gaps, float y0,
                 float h, unsigned color) {
        std::sort(gaps.begin(), gaps.end());
        if (k.casters) {
            // Down through the floor and up past the ceiling boards; kept 5 cm back from the door
            // jambs and the frame head so no caster face lies in a visible surface.
            float cur = a, top = y0 + h + 0.1f;
            for (auto [g0, g1] : gaps) {
                kitCaster(k, alongX, plane, cur == a ? a : cur + 0.05f, g0 - 0.05f, y0 - 0.1f, top);
                kitCaster(k, alongX, plane, g0 - 0.05f, g1 + 0.05f, y0 + kDoorH + 0.05f, top);
                cur = g1;
            }
            kitCaster(k, alongX, plane, cur == a ? a : cur + 0.05f, b, y0 - 0.1f, top);
        }
        float cur = a;
        for (auto [g0, g1] : gaps) {
            kitRun(k, alongX, plane, cur, g0, y0, y0 + h, y0, color);
            kitRun(k, alongX, plane, g0, g1, y0 + kDoorH, y0 + h, y0, color);
            if (k.frames) {
                float c = (g0 + g1) * 0.5f;
                kitPiece("door_frame", alongX ? vec3(c, y0, plane) : vec3(plane, y0, c), alongX ? 0.0f : math::kPi * 0.5f,
                         {(g1 - g0) / 1.2f, 1.0f, 1.0f});
            }
            cur = g1;
        }
        kitRun(k, alongX, plane, cur, b, y0, y0 + h, y0, color);
    }

    // Wall along X (constant z) from x0 to x1, with optional doorway gaps. y0 is the floor.
    // With a kit the colliders stay the same boxes, invisible, and the kit pieces are drawn instead.
    void wallX(float z, float x0, float x1, unsigned color, std::vector<std::pair<float, float>> gaps = {}, float y0 = 0.0f,
               float h = kWallH, const Kit& kit = {}) {
        bool art = kit.piece && loadModel(kit.piece);
        std::sort(gaps.begin(), gaps.end());
        float cur = x0;
        for (auto [g0, g1] : gaps) {
            if (g0 > cur) wallBox({(cur + g0) * 0.5f, y0 + h * 0.5f, z}, {g0 - cur, h, kWallT}, color, art);
            wallBox({(g0 + g1) * 0.5f, y0 + kDoorH + (h - kDoorH) * 0.5f, z}, {g1 - g0, h - kDoorH, kWallT}, color, art);
            cur = g1;
        }
        if (x1 > cur) wallBox({(cur + x1) * 0.5f, y0 + h * 0.5f, z}, {x1 - cur, h, kWallT}, color, art);
        if (art) kitWall(kit, true, z, x0, x1, gaps, y0, h, color);
    }
    // Wall along Z (constant x).
    void wallZ(float x, float z0, float z1, unsigned color, std::vector<std::pair<float, float>> gaps = {}, float y0 = 0.0f,
               float h = kWallH, const Kit& kit = {}) {
        bool art = kit.piece && loadModel(kit.piece);
        std::sort(gaps.begin(), gaps.end());
        float cur = z0;
        for (auto [g0, g1] : gaps) {
            if (g0 > cur) wallBox({x, y0 + h * 0.5f, (cur + g0) * 0.5f}, {kWallT, h, g0 - cur}, color, art);
            wallBox({x, y0 + kDoorH + (h - kDoorH) * 0.5f, (g0 + g1) * 0.5f}, {kWallT, h - kDoorH, g1 - g0}, color, art);
            cur = g1;
        }
        if (z1 > cur) wallBox({x, y0 + h * 0.5f, (cur + z1) * 0.5f}, {kWallT, h, z1 - cur}, color, art);
        if (art) kitWall(kit, false, x, z0, z1, gaps, y0, h, color);
    }
    // Tile a rectangle with a 2 x 2 kit tile (stretched to fit). False if the model will not load.
    bool kitGrid(const std::string& name, float x0, float x1, float z0, float z1, float y, vec4 tint, bool vary = true) {
        if (!loadModel(name)) return false;
        int nx = std::max(1, static_cast<int>(std::lround((x1 - x0) / 2.0f)));
        int nz = std::max(1, static_cast<int>(std::lround((z1 - z0) / 2.0f)));
        float wx = (x1 - x0) / static_cast<float>(nx), wz = (z1 - z0) / static_cast<float>(nz);
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < nz; ++j) {
                float yaw = vary && ((i * 7 + j * 3) % 2) ? math::kPi : 0.0f; // break up the repeat
                kitPiece(name, {x0 + wx * (static_cast<float>(i) + 0.5f), y, z0 + wz * (static_cast<float>(j) + 0.5f)}, yaw,
                         {wx * 0.5f, 1.0f, wz * 0.5f}, tint);
            }
        return true;
    }
    void floorAndCeiling(float x0, float x1, float z0, float z1, unsigned floorColor, unsigned ceilColor, float ceilY = kWallH,
                         float floorY = 0.0f, bool boards = true) {
        vec3 c{(x0 + x1) * 0.5f, 0.0f, (z0 + z1) * 0.5f};
        // With boards, a thinner box under them (seen only through the gaps) still blocks the light.
        if (!boards || !kitGrid("floor_boards", x0, x1, z0, z1, floorY, hueTint(floorColor)))
            block({c.x, floorY - 0.05f, c.z}, {x1 - x0, 0.1f, z1 - z0}, mat(floorColor));
        else
            block({c.x, floorY - 0.07f, c.z}, {x1 - x0, 0.06f, z1 - z0}, mat(floorColor));
        // The joists hang below the boards: the boards sit on the wall tops at ceilY.
        if (!kitGrid("ceiling_boards", x0, x1, z0, z1, ceilY - 0.12f, hueTint(ceilColor)))
            block({c.x, ceilY + 0.05f, c.z}, {x1 - x0, 0.1f, z1 - z0}, mat(ceilColor));
        else
            block({c.x, ceilY + 0.06f, c.z}, {x1 - x0, 0.06f, z1 - z0}, mat(ceilColor));
    }

    // ----- world (section 4) -----------------------------------------------------

    void buildAreas() {
        auto span = [](vec3 mn, vec3 mx) { return AABB{glm::min(mn, mx), glm::max(mn, mx)}; };
        m_areas = {
            {"cellar", span({-12, -5, -3}, {-4, -1.5f, 5}), rgb(0x020203), rgb(0x000000), 1.0f, 7.0f, 0.15f},
            {"hall", span({-4, -1, -5}, {4, 4, 5}), rgb(0x14110F), rgb(0x15130F), 4.0f, 26.0f, 1.0f},
            {"kitchen", span({-10, -1, -5}, {-4, 4, 1}), rgb(0x100C0A), rgb(0x120E0B), 3.0f, 18.0f, 0.9f},
            {"pantry", span({-10, -1, 1}, {-7, 4, 5}), rgb(0x0A0C10), rgb(0x0C0E12), 2.0f, 12.0f, 0.8f},
            {"dorm", span({4, -1, -4}, {10, 4, 4}), rgb(0x0C0E14), rgb(0x0E1018), 3.0f, 16.0f, 0.6f},
            {"lamp", span({-3, -1, -11}, {3, 7, -5}), rgb(0x181408), rgb(0x1A1608), 5.0f, 22.0f, 1.0f},
            {"porch", span({-40, -1, 5}, {40, 8, 80}), rgb(0x1C1F26), rgb(0x3A3F4A), 2.0f, 14.0f, 0.8f},
        };
    }

    void buildPorch() {
        // The tidal flat, the porch boards and the causeway out into the fog.
        block({0, -0.6f, 45.0f}, {120.0f, 0.2f, 79.6f}, mat(0x1E2024));
        if (loadModel("causeway")) {
            // Boardwalk tiles on piles: three by three for the porch, fifteen out along the causeway.
            // Alternate porch columns sit a hair apart in height so the board ends never z-fight.
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j)
                    kitPiece("causeway", {-2.0f + 2.0f * i, 0.003f * (i % 2), 5.1f + 5.9f / 3.0f * (j + 0.5f)}, 0.0f, {1.0f, 1.0f, 5.9f / 6.0f});
            for (int j = 0; j < 15; ++j) kitPiece("causeway", {0.0f, 0.0f, 11.0f + 29.0f / 15.0f * (j + 0.5f)}, 0.0f, {1.0f, 1.0f, 29.0f / 30.0f});
        } else {
            block({0, -0.1f, 8.05f}, {6.0f, 0.2f, 5.9f}, mat(0x2A2B2E));
            block({0, -0.1f, 25.5f}, {2.0f, 0.2f, 29.0f}, mat(0x33353A));
            for (int i = 0; i < 14; ++i) block({0, 0.004f, 12.0f + i * 2.0f}, {2.0f, 0.01f, 0.04f}, mat(0x26282C)); // plank seams
        }

        // House front: one long wall in front of the rooms, with the doorway cut out.
        const unsigned front = 0x3A3630;
        const float fz = 5.16f, fh = 3.6f;
        bool frontArt = loadModel("wall_plank") != nullptr;
        wallBox({-5.35f, fh * 0.5f, fz}, {9.5f, fh, 0.1f}, front, frontArt);
        wallBox({5.35f, fh * 0.5f, fz}, {9.5f, fh, 0.1f}, front, frontArt);
        wallBox({0, kDoorH + (fh - kDoorH) * 0.5f, fz}, {1.2f, fh - kDoorH, 0.1f}, front, frontArt);
        if (frontArt) {
            Kit k{"wall_plank", hueTint(front)};
            k.pieceH = fh;
            k.depth = 0.5f;
            k.frames = false;
            kitWall(k, true, fz, -10.1f, 10.1f, {{-0.6f, 0.6f}}, 0.0f, fh, front);
            // One deep frame lines both the hall wall and the house front.
            kitPiece("door_frame", {0.0f, 0.0f, 5.08f}, 0.0f, {1.0f, 1.0f, 1.73f});
        }
        block({0, fh + 0.1f, 5.6f}, {21.0f, 0.2f, 1.2f}, mat(0x24221F)); // eave

        // The post lamp, its flame inside the lamp head.
        vec3 post{-1.7f, 0.0f, 10.3f};
        bool postArt = kitPiece("post_lamp", post, 0.0f, vec3(1.0f)) != kNullEntity;
        wallBox(post + vec3(0, 1.2f, 0), {0.15f, 2.4f, 0.15f}, 0x2A2620, postArt, kLayerDefault);
        float glowY = postArt ? 2.55f : 2.5f;
        ball(post + vec3(0, glowY, 0), postArt ? 0.06f : 0.15f, glow(0xFFC47A, 1.4f, kFlameGlow));
        light(post + vec3(0, glowY, 0), 0xFFC47A, 1.2f, 8.0f, 0.05f, 0.7f);
        addInteractable("post_lamp", post + vec3(0, 1.4f, 0), {0.4f, 2.8f, 0.4f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look("It lights the causeway for nobody.");
        });

        // Invisible rails: the porch edge and both sides of the causeway.
        solid({-3.1f, 1.0f, 8.0f}, {0.2f, 2.0f, 6.0f});
        solid({3.1f, 1.0f, 8.0f}, {0.2f, 2.0f, 6.0f});
        solid({-2.05f, 1.0f, 11.1f}, {2.1f, 2.0f, 0.2f});
        solid({2.05f, 1.0f, 11.1f}, {2.1f, 2.0f, 0.2f});
        solid({-1.1f, 1.0f, 26.0f}, {0.2f, 2.0f, 30.0f});
        solid({1.1f, 1.0f, 26.0f}, {0.2f, 2.0f, 30.0f});
        solid({0.0f, 1.0f, 41.0f}, {2.4f, 2.0f, 0.2f});
    }

    void buildHall() {
        const unsigned wall = 0x3B342C;
        floorAndCeiling(-4, 4, -5, 5, 0x2B2622, 0x1E1A17);
        Kit plank{"wall_plank", hueTint(wall)};
        Kit hallSide = plank, noFrame = plank;
        hallSide.side = 1; // the Lamp Room dresses the other face in plaster
        hallSide.depth = 0.5f;
        noFrame.frames = false; // the porch lines the front doorway right through the house front
        wallX(-5, -4, 4, wall, {{-0.6f, 0.6f}}, 0.0f, kWallH, hallSide); // north, Lamp door
        wallX(5, -4, 4, wall, {{-0.6f, 0.6f}}, 0.0f, kWallH, noFrame);   // south, front door
        wallZ(-4, -5, 5, wall, {{-4.1f, -2.9f}}, 0.0f, kWallH, plank);   // west, kitchen arch
        wallZ(4, -5, 5, wall, {{-2.6f, -1.4f}}, 0.0f, kWallH, plank);    // east, dormitory arch

        // Front door, hinged on its west edge, opening into the hall. A bar drops across it.
        // The kit door's origin is its hinge edge, so it swings with the rig as the box did.
        bool doorArt = loadModel("door") != nullptr;
        m_frontDoor.position = {-0.6f, 0.0f, 5.0f};
        if (doorArt) addModelPart(m_frontDoor, "door", {0.02f, 0.0f, 0.0f}, {}, {}, 0);
        else {
            addPart(m_frontDoor, m_cube, mat(0x2A1E14), {0.6f, 1.1f, 0.0f}, {1.2f, 2.2f, 0.1f});
            addPart(m_frontDoor, m_cube, mat(0x1A1A1A), {1.05f, 1.05f, -0.07f}, {0.06f, 0.14f, 0.05f}); // latch
        }
        applyRig(m_frontDoor);
        m_frontDoorSolid = solid({0, 1.1f, 5.0f}, {1.2f, 2.2f, 0.16f}, kLayerWall);
        m_doorBar = block({0, 1.2f, 4.9f}, {1.5f, 0.12f, 0.08f}, mat(0x1A1A1A));
        setVisible(m_doorBar, false);
        addInteractable("front_door", {0, 1.1f, 5.0f}, {1.2f, 2.2f, 0.36f}, [this](const std::string&) { useFrontDoor(); });

        // Lamp Room door, hinged on its west edge, opening into the Lamp Room.
        m_lampDoor.position = {-0.6f, 0.0f, -5.0f};
        if (doorArt) addModelPart(m_lampDoor, "door", {0.02f, 0.0f, 0.0f}, {}, {}, 0);
        else addPart(m_lampDoor, m_cube, mat(0x2A1E14), {0.6f, 1.1f, 0.0f}, {1.2f, 2.2f, 0.08f});
        applyRig(m_lampDoor);
        m_lampDoorSolid = solid({0, 1.1f, -5.0f}, {1.2f, 2.2f, 0.16f}, kLayerWall);
        addInteractable("lamp_door", {0, 1.1f, -5.0f}, {1.2f, 2.2f, 0.36f}, [this](const std::string&) {
            if (m_lampDoorMoving) return;
            if (m_lampDoorOpen && playerInLampDoorway()) return sfx("clunk"); // the leaf would close on you
            sfx("door_creak", 0.8f);
            bool open = !m_lampDoorOpen;
            m_lampDoorOpen = open;
            m_lampDoorMoving = true;
            if (open) world().get<Collider>(m_lampDoorSolid).enabled = false;
            Interactable* it = findInteractable("lamp_door");
            // The handle follows the leaf: across the doorway when shut, along the jamb when open.
            world().get<Transform>(it->collider).position = open ? vec3(-0.6f, 1.1f, -5.65f) : vec3(0, 1.1f, -5.0f);
            world().get<Collider>(it->collider).halfExtents = open ? vec3(0.15f, 1.1f, 0.6f) : vec3(0.6f, 1.1f, 0.18f);
            float from = m_lampDoor.yaw, to = open ? math::kPi * 0.5f : 0.0f;
            tween(1.0f, [this, from, to](float t) { m_lampDoor.yaw = math::lerp(from, to, t); });
            after(1.0f, [this, open] {
                m_lampDoorMoving = false;
                if (!open) world().get<Collider>(m_lampDoorSolid).enabled = true;
            });
        });

        // Desk and the note.
        prop("desk", {1.6f, 0.0f, -3.2f}, 0.0f, {0, 0.4f, 0}, {1.6f, 0.8f, 0.7f}, 0x4A3A28);
        solid({1.6f, 0.4f, -3.2f}, {1.6f, 0.8f, 0.7f});
        block({1.95f, 0.806f, -3.15f}, {0.2f, 0.01f, 0.3f}, mat(0xD8D0B8));
        addInteractable("note", {1.95f, 0.84f, -3.15f}, {0.34f, 0.1f, 0.44f}, [this](const std::string&) {
            sfx("page", 0.6f);
            openPanel([this] { return noteText(); });
        });

        // Ledger on its lectern (turned so the reader stands on the hall side).
        prop("lectern", {3.2f, 0.0f, -4.2f}, math::kPi, {0, 0.55f, 0}, {0.5f, 1.1f, 0.4f}, 0x3A2C1E);
        solid({3.2f, 0.55f, -4.2f}, {0.5f, 1.1f, 0.44f});
        Entity ledger = block({3.2f, 1.05f, -4.2f}, {0.4f, 0.06f, 0.3f}, mat(0x5A1F1A));
        world().get<Transform>(ledger).rotation = glm::angleAxis(math::radians(20.0f), math::kRight);
        addInteractable("ledger", {3.2f, 1.1f, -4.2f}, {0.5f, 0.3f, 0.44f}, [this](const std::string& sel) { useLedger(sel); });

        // Long-case clock against the east wall, stopped at 5:40. The hands are ours.
        prop("clock", {3.775f, 0.0f, 0.5f}, math::kPi * 0.5f, {0, 0.9f, 0}, {0.5f, 1.8f, 0.25f}, 0x2A1C12);
        solid({3.775f, 0.9f, 0.5f}, {0.25f, 1.8f, 0.5f});
        m_hourHand.position = {3.642f, 1.45f, 0.5f};
        m_minuteHand.position = {3.636f, 1.45f, 0.5f};
        addPart(m_hourHand, m_cube, mat(0x101010), {0, 0.05f, 0}, {0.008f, 0.10f, 0.022f});
        addPart(m_minuteHand, m_cube, mat(0x101010), {0, 0.07f, 0}, {0.008f, 0.14f, 0.016f});
        setClockHands(340);
        addInteractable("clock", {3.7f, 1.0f, 0.5f}, {0.45f, 2.0f, 0.6f}, [this](const std::string& sel) {
            if (m_state.seq() >= 9) {
                sfx("clunk");
                if (sel.empty()) look("Twenty to six.");
                return;
            }
            if (!m_state.get("clock_wound") && sel.empty()) {
                sfx("clock_wind");
                m_state.set("clock_wound", 1);
                return;
            }
            tap();
        });

        // The bell on its bracket, and the rope with seven knots, the lowest one dark.
        prop("bell", {-1.2f, 2.55f, 4.5f}, 0.0f, {0, 0.15f, 0}, {0.22f, 0.3f, 0.22f}, 0x6A5A3A);
        block({-1.2f, 1.35f, 4.5f}, {0.04f, 2.4f, 0.04f}, mat(0x8A7A5A));
        for (int i = 0; i < 7; ++i)
            ball({-1.2f, 2.3f - 0.25f * i, 4.5f}, 0.05f, mat(i == 6 ? 0x1A1412 : 0xB8A888));
        addInteractable("bell_rope", {-1.2f, 1.45f, 4.5f}, {0.3f, 2.2f, 0.3f}, [this](const std::string&) { pullBell(); });

        // Coat hooks: seven pegs, six identical coats. The peg nearest the door is empty.
        // The kit rail's pegs are 0.36 apart: stretched a hair to the coats' 0.367.
        bool pegArt = kitPiece("peg_rail", {2.3f, 1.7f, 4.898f}, 0.0f, {2.2f / 2.16f, 1.0f, 1.0f}) != kNullEntity;
        for (int i = 0; i < 7; ++i) {
            float x = 1.2f + i * (2.2f / 6.0f);
            Entity coat = prop("coat", {x, 1.7f, 4.9f}, 0.0f, {0, -0.42f, -0.05f}, {0.35f, 0.9f, 0.1f}, 0x22252B);
            if (i == 0) {
                m_coat7 = coat;
                setVisible(coat, false);
                if (!pegArt) block({x, 1.7f, 4.86f}, {0.03f, 0.03f, 0.08f}, mat(0x3A2A1E)); // the bare peg
            }
        }
        addInteractable("coat_hooks", {2.3f, 1.35f, 4.82f}, {2.7f, 1.1f, 0.3f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look(m_state.seq() < 9 ? "Seven hooks. Six coats. They are all the same coat." : "Seven hooks. Seven coats.");
        });

        // The Row: a shelf with six lanterns and one empty place. The kit shelf runs along X with its
        // front toward -Z; turned -90 degrees its seven name-plates land under the lantern places.
        if (kitPiece("row_shelf", {-3.77f, 1.325f, 0.6f}, -math::kPi * 0.5f, vec3(1.0f)) == kNullEntity)
            block({-3.85f, 1.3f, 0.6f}, {0.25f, 0.05f, 4.6f}, mat(0x3A2C1E));
        struct RowDef {
            unsigned flame;
            float strength;
            float flameSize;
        };
        const RowDef defs[7] = {{0xA01808, 0.5f, 0.05f}, {0xC05010, 0.4f, 0.025f}, {0xC05010, 0.4f, 0.025f}, {0xC05010, 0.4f, 0.025f},
                                {0xE0A030, 0.8f, 0.05f}, {0xFFE0B0, 1.0f, 0.05f}, {0xFFD9A0, 1.6f, 0.055f}};
        for (int n = 1; n <= 7; ++n) {
            float z = -1.5f + 0.7f * (n - 1);
            vec3 base{-3.8f, 1.325f, z};
            const RowDef& d = defs[n - 1];
            // Lanterns face the room (+X) so their tag plates show.
            Entity body = prop("lantern", base, -math::kPi * 0.5f, {0, 0.1f, 0}, {0.12f, 0.2f, 0.12f}, 0x3A3020);
            Entity flame = block(base + vec3(0, 0.075f, 0), vec3(d.flameSize), glow(d.flame, d.strength, kFlameGlow));
            m_rowBody[n - 1] = body;
            m_rowFlame[n - 1] = flame;
            std::string id = n <= 6 ? "row_" + std::to_string(n) : "row_slot_7";
            vec3 size = n <= 6 ? vec3(0.26f, 0.32f, 0.26f) : vec3(0.26f, 0.32f, 0.4f);
            addInteractable(id, base + vec3(0, 0.11f, 0), size, [this, n](const std::string& sel) { useRow(n, sel); });
        }
        setVisible(m_rowBody[6], false);
        setVisible(m_rowFlame[6], false);

        light({0, 2.7f, 0}, 0xFFB070, 0.8f, 9.0f, 0.04f, 0.6f);
        Entity rowGlowA = light({-3.5f, 1.4f, 2.2f}, 0xFFD9A0, 0.5f, 3.0f, 0.08f, 2.0f);
        m_rowGlowB = light({-3.5f, 1.4f, -1.2f}, 0xA01808, 0.4f, 3.0f, 0.12f, 1.3f);
        for (Entity e : {rowGlowA, m_rowGlowB}) world().get<PointLightComponent>(e).castShadows = false; // accents: save shadow maps
    }

    void buildKitchen() {
        const unsigned wall = 0x34362E;
        floorAndCeiling(-10, -4, -5, 1, 0x26231F, 0x1A1714);
        Kit plank{"wall_plank", hueTint(wall)};
        wallX(-5, -10, -4, wall, {}, 0.0f, kWallH, plank);
        wallX(1, -10, -4, wall, {{-9.1f, -7.9f}}, 0.0f, kWallH, plank); // pantry arch
        wallZ(-10, -5, 1, wall, {}, 0.0f, kWallH, plank);

        // The range against the west wall, its firebox toward the room, and the pot.
        prop("stove", {-9.5f, 0.0f, -3.0f}, -math::kPi * 0.5f, {0, 0.45f, 0}, {1.2f, 0.9f, 0.7f}, 0x1C1C1C);
        solid({-9.5f, 0.45f, -3.0f}, {0.7f, 0.9f, 1.2f});
        addInteractable("stove", {-9.45f, 0.4f, -3.0f}, {0.8f, 0.8f, 1.25f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look("Banked low. It has never been allowed to go out.");
        });
        prop("pot", {-9.5f, 0.9f, -3.0f}, 0.0f, {0, 0.2f, 0}, {0.5f, 0.4f, 0.5f}, 0x2A2A2A);
        addInteractable("pot", {-9.5f, 1.12f, -3.0f}, {0.62f, 0.46f, 0.62f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look("It is not soup.");
        });
        prop("table", {-6.5f, 0.0f, -2.0f}, 0.0f, {0, 0.375f, 0}, {1.8f, 0.75f, 0.9f}, 0x3E3022);
        solid({-6.5f, 0.375f, -2.0f}, {1.8f, 0.75f, 0.9f});
        block({-6.9f, 0.8f, -2.1f}, {0.25f, 0.1f, 0.25f}, mat(0x5A5048)); // a bowl
        // The firebox glow sits inside the range: it must not be shadowed by it.
        world().get<PointLightComponent>(light({-8.95f, 0.6f, -3.0f}, 0xFF6A20, 1.4f, 6.0f, 0.15f, 7.0f)).castShadows = false;
    }

    void buildPantry() {
        const unsigned wall = 0x2E3036;
        floorAndCeiling(-10, -7, 1, 5, 0x22221F, 0x18181A);
        Kit plank{"wall_plank", hueTint(wall)};
        wallX(5, -10, -7, wall, {}, 0.0f, kWallH, plank);
        wallZ(-10, 1, 5, wall, {}, 0.0f, kWallH, plank);
        wallZ(-7, 1, 5, wall, {}, 0.0f, kWallH, plank);
        // Shelves on the west wall.
        for (int i = 0; i < 3; ++i) block({-9.8f, 0.7f + i * 0.55f, 3.2f}, {0.35f, 0.04f, 1.6f}, mat(0x3A2E22));
        for (int i = 0; i < 5; ++i) block({-9.8f, 0.82f + (i % 3) * 0.55f, 2.6f + i * 0.3f}, {0.15f, 0.2f, 0.15f}, mat(0x4A4A40));
        solid({-9.8f, 1.0f, 3.2f}, {0.35f, 2.0f, 1.6f});

        prop("drum_pale", {-9.5f, 0.0f, 2.0f}, -math::kPi * 0.5f, {0, 0.5f, 0}, {0.7f, 1.0f, 0.7f}, 0xB8B49A);
        solid({-9.5f, 0.5f, 2.0f}, {0.7f, 1.0f, 0.7f});
        addInteractable("drum_pale", {-9.5f, 0.52f, 2.0f}, {0.8f, 1.1f, 0.8f}, [this](const std::string& sel) {
            if (sel == "can_empty") {
                sfx("pour");
                m_state.swap("can_empty", "can_full");
                return;
            }
            if (sel == "lantern_named") {
                sfx("pour");
                m_state.swap("lantern_named", "lantern_pale");
                return;
            }
            if (sel == "lantern_unlit") return sfx("clunk");
            if (sel.empty()) return look("PALE, stencilled. Nearly worn away.");
            tap();
        });

        prop("cask_black", {-9.6f, 0.0f, 4.4f}, 0.0f, {0, 0.285f, 0}, {0.45f, 0.57f, 0.45f}, 0x0C0C0E);
        solid({-9.6f, 0.3f, 4.4f}, {0.45f, 0.6f, 0.45f});
        // The lid slides; the seventh tally mark is cut into it at step 4.
        m_caskLid.position = {-9.6f, 0.57f, 4.4f};
        m_caskLid.yaw = -math::kPi * 0.5f; // tally marks toward the room
        addModelPart(m_caskLid, "cask_lid", {0, 0, 0}, {0, 0.015f, 0}, {0.42f, 0.03f, 0.42f}, 0x141416);
        addPart(m_caskLid, m_cube, mat(0xD0A850), {0.14f, 0.029f, 0.04f}, {0.012f, 0.004f, 0.11f});
        m_caskTally7 = m_caskLid.parts.back().e;
        applyRig(m_caskLid);
        setVisible(m_caskTally7, false);
        addInteractable("cask_black", {-9.6f, 0.35f, 4.4f}, {0.56f, 0.76f, 0.56f}, [this](const std::string& sel) { useCask(sel); });

        // The hatch: hinged on its north edge, with the dark under it.
        m_hatchLid.position = {-8.5f, 0.0f, 2.9f};
        addModelPart(m_hatchLid, "hatch", {0, 0, 0}, {0, 0.03f, 0.6f}, {1.2f, 0.06f, 1.2f}, 0x3A2A1A);
        applyRig(m_hatchLid);
        Material hole{vec4(0, 0, 0, 1)};
        hole.unlit = true;
        m_hatchOpening = block({-8.5f, 0.012f, 3.5f}, {1.16f, 0.01f, 1.16f}, hole); // above the floor boards' top
        setVisible(m_hatchOpening, false);
        m_hatchLidSolid = solid({-8.5f, 0.6f, 2.88f}, {1.2f, 1.2f, 0.1f}, kLayerWall);
        world().get<Collider>(m_hatchLidSolid).enabled = false;
        addInteractable("hatch", {-8.5f, 0.08f, 3.5f}, {1.2f, 0.2f, 1.2f}, [this](const std::string&) { useHatch(); });

        light({-8.5f, 2.6f, 3.0f}, 0x8090A0, 0.75f, 4.5f, 0.03f, 0.4f);
    }

    void buildDormitory() {
        const unsigned wall = 0x2A2E38;
        floorAndCeiling(4, 10, -4, 4, 0x24242A, 0x18191E);
        Kit plank{"wall_plank", hueTint(wall)};
        wallX(-4, 4, 10, wall, {}, 0.0f, kWallH, plank);
        wallX(4, 4, 10, wall, {}, 0.0f, kWallH, plank);
        wallZ(10, -4, 4, wall, {}, 0.0f, kWallH, plank);
        // The hall's east wall closes off z -5..-4 and 4..5 beyond the dorm.

        const char* tags[6] = {"SNUFF.", "The name is scratched off.", "The name is scratched off.",
                               "The name is scratched off.", "TALLOW.", "WICK."};
        const vec4 dusty{0.53f, 0.54f, 0.555f, 1.0f};
        for (int i = 0; i < 7; ++i) {
            float z = -3.3f + 1.1f * i;
            vec3 c{8.95f, 0.0f, z};
            prop("bed", c, 0.0f, {0, 0.2f, 0}, {1.9f, 0.4f, 0.8f}, 0x2A2018);
            solid(c + vec3(0, 0.3f, 0), {1.9f, 0.6f, 0.8f});
            block(c + vec3(-0.97f, 0.36f, 0), {0.02f, 0.07f, 0.14f}, mat(0xB09040)); // foot tag
            if (i < 6) {
                prop("mattress", c + vec3(0, 0.4f, 0), 0.0f, {0, 0.06f, 0}, {1.85f, 0.12f, 0.75f}, 0xC8C4B8, dusty);
                std::string text = std::string(tags[i]) + " The dust is undisturbed.";
                addInteractable("bed_" + std::to_string(i + 1), c + vec3(0, 0.35f, 0), {1.9f, 0.7f, 0.8f},
                                [this, text](const std::string& sel) {
                                    if (!sel.empty()) return tap();
                                    look(text);
                                });
            } else {
                // Bed 7 starts as a bare frame. After step 1 it is made up, with something under the blanket.
                m_bed7Mattress = prop("mattress", c + vec3(0, 0.4f, 0), 0.0f, {0, 0.06f, 0}, {1.85f, 0.12f, 0.75f}, 0xC8C4B8);
                m_bed7Pillow = block(c + vec3(0.62f, 0.555f, 0), {0.4f, 0.07f, 0.55f}, mat(0xC8C4B8));
                m_bed7Blanket = block(c + vec3(-0.25f, 0.55f, 0), {1.25f, 0.05f, 0.78f}, mat(0x5A1F1A));
                m_bed7Lump = block(c + vec3(-0.25f, 0.62f, 0), {0.16f, 0.2f, 0.16f}, mat(0x5A1F1A));
                for (Entity e : {m_bed7Blanket, m_bed7Lump}) world().add<NoInterpolation>(e); // pulled back per frame
                m_bed7Lantern = prop("lantern", c + vec3(-0.25f, 0.52f, 0), -math::kPi * 0.5f, {0, 0.1f, 0}, {0.12f, 0.2f, 0.12f}, 0x3A3020);
                for (Entity e : {m_bed7Mattress, m_bed7Pillow, m_bed7Blanket, m_bed7Lump, m_bed7Lantern}) setVisible(e, false);
                addInteractable("bed7_blanket", c + vec3(0, 0.4f, 0), {1.9f, 0.7f, 0.8f}, [this](const std::string& sel) { useBed7(sel); });
            }
        }
        m_dormLight = light({7.0f, 2.7f, 0.0f}, 0x6070A0, 1.0f, 8.0f, 0.02f, 0.3f); // a touch up so the plank walls read
    }

    void buildLampRoom() {
        const unsigned wall = 0x302C24;
        floorAndCeiling(-3, 3, -11, -5, 0x2A2620, 0x14120E, 6.0f);
        // Lime plaster in two rows of 3 m.
        Kit plaster{"wall_plaster", hueTint(wall)};
        bool art = loadModel("wall_plaster") != nullptr;
        wallX(-11, -3, 3, wall, {}, 0.0f, 6.0f, plaster);
        wallZ(-3, -11, -5, wall, {}, 0.0f, 6.0f, plaster);
        wallZ(3, -11, -5, wall, {}, 0.0f, 6.0f, plaster);
        // Above the hall's north wall the Lamp Room is taller: close the gap.
        wallBox({0, 4.5f, -5.0f}, {6.0f, 3.0f, kWallT}, wall, art);
        if (art) {
            kitRun(plaster, true, -5.0f, -3.0f, 3.0f, 3.0f, 6.0f, 0.0f, wall);
            kitCaster(plaster, true, -5.0f, -3.0f, 3.0f, 2.9f, 6.1f);
            // The lower 3 m is the hall's wall: dress its Lamp Room face (the hall dresses its own).
            Kit lampSide = plaster;
            lampSide.side = -1;
            lampSide.depth = 0.5f;
            lampSide.frames = false;
            lampSide.casters = false; // the hall's run has them
            kitWall(lampSide, true, -5.0f, -3.0f, 3.0f, {{-0.6f, 0.6f}}, 0.0f, kWallH, wall);
        }
        // Windows onto the fog. The walls are solid behind them, so each pane is backed by a
        // fog-grey panel just in front of the plaster (it brightens at dawn).
        for (int i = -1; i <= 1; ++i) {
            bool win = kitPiece("window", {i * 1.6f, 2.5f, -10.85f}, 0.0f, vec3(1.0f)) != kNullEntity;
            Entity w = win ? block({i * 1.6f, 3.2f, -10.868f}, {0.94f, 1.34f, 0.004f}, mat(0x2A3038))
                           : block({i * 1.6f, 3.2f, -10.88f}, {0.9f, 1.6f, 0.05f}, mat(0x8090A0, 0.25f));
            m_windows.push_back(w);
        }
        addInteractable("windows", {0, 3.2f, -10.85f}, {4.2f, 1.7f, 0.1f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look("Fog. Far out on the flat there might be a light. Then there isn't.");
        });

        prop("plinth", {0, 0.0f, -8.0f}, 0.0f, {0, 0.5f, 0}, {1.2f, 1.0f, 1.2f}, 0x3A3A3A);
        solid({0, 0.5f, -8.0f}, {1.2f, 1.0f, 1.2f});
        prop("lamp_cage", {0, 1.0f, -8.0f}, 0.0f, {0, 1.0f, 0}, {0.1f, 2.0f, 0.1f}, 0x24221F);
        m_lampSphere = ball({0, 2.2f, -8.0f}, 0.7f, glow(0xFFD070, 0.6f, 2.0f));
        m_canOnPlinth = prop("oil_can", {0.43f, 1.0f, -7.52f}, math::radians(140.0f), {0, 0.12f, 0}, {0.15f, 0.24f, 0.1f}, 0x7A7A70);
        setVisible(m_canOnPlinth, false);
        m_lampLight = light({0, 2.2f, -8.0f}, 0xFFD070, 0.6f, 14.0f, 0.3f, 0.5f);
        {
            // The cage bars throw shafts across the room and through the fog.
            auto& pl = world().get<PointLightComponent>(m_lampLight);
            pl.castShadows = true;
            pl.volumetric = 1.4f;
            pl.sourceRadius = 0.05f;
        }
        addInteractableSphere("lamp", {0, 2.2f, -8.0f}, 0.9f, [this](const std::string& sel) { useLamp(sel); });
    }

    // Chair k (1..7) of the cellar ring, clockwise from the ladder (section 4.7).
    vec3 chairPos(int k) const {
        float a = math::radians(315.0f + (k - 1) * 360.0f / 7.0f); // clockwise from north, seen from above
        return m_cellarCentre + vec3(std::sin(a), 0.0f, -std::cos(a)) * 2.6f;
    }

    void buildCellar() {
        const unsigned dark = 0x0E0E10;
        const float y0 = kCellarY;
        // Earth floor (the kit has no stone floor), a boarded ceiling, rubble walls. The stones stand
        // proud of their core, so each wall sits 5 cm back to keep its face on the collider's.
        floorAndCeiling(-12, -4, -3, 5, dark, dark, y0 + kCellarH, y0, false);
        Kit stone{"wall_stone", hueTint(0x2E2E36)};
        stone.pieceH = stone.nativeH = kCellarH;
        auto back = [stone](float shift) {
            Kit k = stone;
            k.shift = shift;
            return k;
        };
        wallX(-3, -12, -4, dark, {}, y0, kCellarH, back(-0.05f));
        wallX(5, -12, -4, dark, {}, y0, kCellarH, back(0.05f));
        wallZ(-12, -3, 5, dark, {}, y0, kCellarH, back(-0.05f));
        wallZ(-4, -3, 5, dark, {}, y0, kCellarH, back(0.05f));

        // Ladder in the north-west corner.
        prop("ladder", {-11.0f, y0, -2.86f}, 0.0f, {0, 1.1f, 0}, {0.5f, 2.2f, 0.08f}, 0x3A2A1E);
        addInteractable("ladder_up", {-11.0f, y0 + 1.1f, -2.8f}, {0.6f, 2.2f, 0.2f}, [this](const std::string& sel) {
            if (m_state.seq() >= 10) {
                sfx("clunk");
                if (sel.empty()) look("The hatch is shut. You can hear the fog against the door upstairs.");
                return;
            }
            travel({-7.5f, 0.0f, 3.5f}, math::kPi * 0.5f, -0.5f);
        });

        // The well cover.
        Material black{vec4(0, 0, 0, 1)};
        block(m_cellarCentre + vec3(0, 0.025f, 0), {1.4f, 0.05f, 1.4f}, black);
        addInteractable("well", m_cellarCentre + vec3(0, 0.06f, 0), {1.4f, 0.14f, 1.4f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            sfx("clunk");
            look("It does not lift. It is warm underneath.");
        });

        // Seven chairs in a ring, facing the well.
        for (int k = 1; k <= 7; ++k) {
            vec3 p = chairPos(k);
            float yaw = yawToward(m_cellarCentre - p);
            quat q = glm::angleAxis(yaw, math::kUp);
            prop(k == 7 ? "chair_clean" : "chair", p, yaw, {0, 0.5f, 0}, {0.45f, 1.0f, 0.45f}, k == 7 ? 0x6A4A2A : 0x2A2018);
            solid(p + vec3(0, 0.5f, 0), {0.46f, 1.0f, 0.46f});
            vec3 seat = p + vec3(0, 0.45f, 0);
            if (k >= 2 && k <= 4) {
                Entity ash = block(seat + vec3(0, 0.04f, 0), {0.3f, 0.08f, 0.3f}, mat(0x1A1A1A));
                world().get<Transform>(ash).rotation = q;
                Entity tag = block(seat + vec3(0, 0.085f, 0) + q * vec3(0.05f, 0, -0.06f), {0.06f, 0.01f, 0.03f}, mat(0x8A7030));
                world().get<Transform>(tag).rotation = q;
            } else if (k == 5 || k == 6) {
                Entity tag = block(seat + vec3(0, 0.006f, 0) + q * vec3(0, 0, -0.1f), {0.07f, 0.012f, 0.035f}, mat(0xB09040));
                world().get<Transform>(tag).rotation = q;
            }
            if (k == 1) continue; // Snuff's
            vec3 centre = p + vec3(0, 0.55f, 0);
            if (k <= 4) {
                addInteractable("chair_" + std::to_string(k), centre, {0.56f, 1.1f, 0.56f}, [this](const std::string& sel) {
                    if (!sel.empty()) return tap();
                    look("A tag in the ash. The name has been scratched off.");
                });
            } else if (k <= 6) {
                std::string text = k == 5 ? "TALLOW. Nobody has sat here yet." : "WICK. Nobody has sat here yet.";
                addInteractable("chair_" + std::to_string(k), centre, {0.56f, 1.1f, 0.56f}, [this, text](const std::string& sel) {
                    if (!sel.empty()) return tap();
                    look(text);
                });
            } else {
                addInteractable("chair_7", centre, {0.56f, 1.1f, 0.56f}, [this](const std::string& sel) {
                    if (m_state.seq() == 10) return endB();
                    if (!sel.empty()) return tap();
                    look("No dust. It is the only thing in the house without dust.");
                });
            }
        }
        m_chair7Light = light(chairPos(7) + vec3(0, 0.9f, 0), 0xFFD9A0, 0.5f, 3.0f, 0.03f, 0.8f);
        world().get<PointLightComponent>(m_chair7Light).enabled = false;

        // Snuff's night count: tally marks along the south wall. They stop partway.
        std::uniform_real_distribution<float> lean(-0.14f, 0.14f), jitter(-0.012f, 0.012f);
        for (int row = 0; row < 5; ++row)
            for (int i = 0; i < 40; ++i) {
                if (row == 4 && i > 22) break; // the last row gives out
                float x = -11.6f + i * 0.11f + (i / 5) * 0.03f + jitter(m_rng);
                float y = y0 + 1.75f - row * 0.2f + jitter(m_rng);
                Entity m = block({x, y, 4.888f}, {0.012f, 0.13f, 0.006f}, mat(0x3C3C44)); // on the stones' faces
                world().get<Transform>(m).rotation = glm::angleAxis(lean(m_rng), vec3(0, 0, 1));
            }
        addInteractable("scratches", {-9.2f, y0 + 1.35f, 4.86f}, {5.0f, 1.1f, 0.1f}, [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look("Tally marks. Thousands. They stop partway along the wall.");
        });
    }

    // ----- NPCs (section 7) ----------------------------------------------------------

    void buildNpcs() {
        // Wick, by the desk. His second body (one arm gone) is for the last scene.
        m_wick.position = {1.2f, 0.0f, -2.0f};
        addModelPart(m_wick, "wick", {0, 0, 0}, {0, 0.875f, 0}, {0.5f, 1.75f, 0.3f}, 0x2C3440);
        addModelPart(m_wick, "wick_onearm", {0, 0, 0}, {0, 0.875f, 0}, {0.4f, 1.75f, 0.3f}, 0x2C3440);
        setVisible(m_wick.parts[1].e, false);
        m_wickLight = light({0, 0, 0}, 0xFFE0B0, 0.4f, 2.5f, 0.06f, 3.0f);
        m_wickTalk = addInteractableSphere("wick", {0, 0, 0}, 0.5f, [this](const std::string& sel) { talkTo(m_wickDef, sel); }).collider;
        m_wickSolid = solid({0, 0, 0}, {0.5f, 1.8f, 0.5f});
        placeWick();

        // Tallow at the range, back to the room, stirring with her one arm.
        m_tallow.position = {-8.9f, 0.0f, -3.0f};
        m_tallow.yaw = math::kPi * 0.5f; // faces west, toward the stove
        addModelPart(m_tallow, "tallow", {0, 0, 0}, {0, 0.85f, 0}, {0.5f, 1.7f, 0.4f}, 0x8A7E5A);
        addModelPart(m_tallow, "tallow_arm", {0.22f, 1.36f, 0.0f}, {-0.1f, -0.15f, -0.25f}, {0.1f, 0.4f, 0.5f}, 0x8A7E5A);
        m_tallowLight = light({0, 0, 0}, 0xE0A030, 0.35f, 2.5f, 0.08f, 2.0f);
        addInteractableSphere("tallow", m_tallow.position + vec3(0, 1.2f, 0), 0.5f, [this](const std::string& sel) { talkTo(m_tallowDef, sel); });
        solid(m_tallow.position + vec3(0, 0.9f, 0), {0.5f, 1.8f, 0.56f});

        // Snuff, what is left of it, on the first chair in the cellar.
        vec3 c1 = chairPos(1);
        m_snuff.position = c1 + vec3(0, 0.45f, 0);
        m_snuff.yaw = yawToward(m_cellarCentre - c1);
        addModelPart(m_snuff, "snuff", {0, 0, 0}, {0, 0.18f, 0}, {0.4f, 0.36f, 0.4f}, 0x141210);
        // Snuff is soot: lit by the PBR shader now, but matte, so the smoke never glints like stone.
        if (auto* mr = world().tryGet<ModelRenderer>(m_snuff.parts[0].e))
            for (ModelPart& part : mr->model->parts)
                if (part.material.color.a < 0.99f) {
                    part.material.roughness = 1.0f;
                    part.material.metallic = 0.0f;
                    part.material.castShadows = false;
                }
        applyRig(m_snuff);
        m_snuffLight = light(m_snuff.position + vec3(0, 0.2f, 0) + glm::normalize(m_cellarCentre - c1) * 0.25f, 0xA01808, 0.3f, 2.5f, 0.2f, 0.35f);
        addInteractableSphere("snuff", m_snuff.position + vec3(0, 0.25f, 0), 0.5f, [this](const std::string& sel) { talkTo(m_snuffDef, sel); });

        // The newcomer waits outside until the last scene.
        m_newcomer.position = {0.0f, 0.0f, 6.6f};
        addModelPart(m_newcomer, "newcomer", {0, 0, 0}, {0, 0.925f, 0}, {0.6f, 1.85f, 0.3f}, 0xE8E4DC);
        applyRig(m_newcomer);
        setRigVisible(m_newcomer, false);
        m_newcomerLight = light({0, 0, 0}, 0xE8E4DC, 0.7f, 4.5f, 0.02f, 1.0f);
        world().get<PointLightComponent>(m_newcomerLight).enabled = false;
    }

    void placeWick() {
        applyRig(m_wick);
        world().get<Transform>(m_wickTalk).position = m_wick.position + vec3(0, 1.2f, 0);
        world().get<Transform>(m_wickSolid).position = m_wick.position + vec3(0, 0.9f, 0);
    }

    void defineDialogue() {
        auto seqAtLeast = [](int n) { return [n](const GameState& s) { return s.seq() >= n; }; };
        auto dawn = [](const GameState& s) { return s.get("rung_out") && s.seq() < 9; };
        auto node = [](std::string id, std::function<bool(const GameState&)> when, NodeMode mode, std::vector<std::string> lines,
                       std::function<void()> effect = nullptr) {
            return DialogueNode{std::move(id), std::move(when), mode, std::move(lines), std::move(effect)};
        };
        auto show = [&](std::vector<std::string> items, std::string id, std::vector<std::string> lines,
                        std::function<bool(const GameState&)> when = nullptr, std::function<void()> effect = nullptr) {
            return ShowRule{std::move(items), node(std::move(id), std::move(when), NodeMode::Normal, std::move(lines), std::move(effect))};
        };

        // ---- Wick (script 2.1)
        m_wickDef.name = "WICK";
        m_wickDef.color = rgb(0xFFE0B0);
        m_wickDef.blip = "blip_wick";
        m_wickDef.fallback = "Keep that.";
        m_wickDef.fallbackId = "W_FALLBACK";
        m_wickDef.talk = {
            node("W_INTRO", [](const GameState& s) { return !s.get("met_wick"); }, NodeMode::Normal,
                 {"You're the relief? Good.", "Fill the Lamp. Wind the clock. Ring out at six.", "Touch nothing else."},
                 [this] {
                     m_state.give("can_empty");
                     m_state.set("met_wick", 1);
                     sfx("take");
                     m_invTimer = 3.0f;
                 }),
            node("W_SEATED", seqAtLeast(9), NodeMode::Cycle,
                 {"That's it, then.", "Flint.", "I would have stopped you. It doesn't count if I stop you.", "Go down. Your chair is cold. It warms."}),
            node("W_HATCH", seqAtLeast(6), NodeMode::Once,
                 {"The hatch is open. I can feel the cold of it from here.", "My chair is down there. I have never sat in it."}),
            node("W_LITTALK", seqAtLeast(5), NodeMode::Once,
                 {"You're warmer. I can see it on you from across the hall.", "Put it out.",
                  "...No. They don't go out. I'm sorry. I should have said that before you lit it.", "I couldn't have said that before you lit it."}),
            node("W_FLINT", seqAtLeast(3), NodeMode::Once,
                 {"I heard the book write. You can hear it from anywhere in the house.", "I'm not going to call you that.", "Ring out at six."}),
            node("W_ANSWERED", seqAtLeast(1), NodeMode::Once,
                 {"You answered it.", "Why would you answer it.", "Somebody has made up the seventh bed. I didn't make it up."}),
            node("W_DAWN", dawn, NodeMode::Once, {"Six. Door's open. Go on.", "Don't turn round on the causeway. Not for knocking."}),
            node("W_LATE", seqAtLeast(6), NodeMode::Cycle,
                 {"I'm not guarding it. I'm only standing here.", "Two hundred and twelve. I'm going to keep counting.",
                  "Ring out. Go home. That's all the bell is for. That's all it is for.", "Don't touch them. They feel it."}),
            node("W_MID", seqAtLeast(3), NodeMode::Cycle,
                 {"I had a name before Wick. I kept it. Mostly.", "Peter. It's Peter.", "The rope has seven knots. Don't count them.",
                  "I can't tell you anything. So I'm telling you nothing. Go home at six."}),
            node("W_IDLE", nullptr, NodeMode::Cycle,
                 {"Pale drum. In the pantry. The pale one.", "Two hundred and twelve nights. I keep a count. The others stopped.",
                  "If you hear knocking, it's the pipes.", "We don't have pipes.", "I can't tell you anything. It doesn't count if you're told."}),
        };
        m_wickDef.show = {
            show({"papers"}, "W_PAPERS9", {"Relieving Snuff.", "Mine says Relieving: nobody. Still."}, seqAtLeast(9)),
            show({"papers"}, "W_PAPERS", {"One night. That is what mine said."}),
            show({"can_empty", "can_full"}, "W_CAN", {"Pale drum, then the Lamp. Then leave it alone."}),
            show({"charcoal"}, "W_CHAR", {"She gave you that. Of course she did."}),
            show({"lantern_unlit"}, "W_UNLIT", {"Where did you -- that was under a blanket.", "Put it back. Make the bed over it. Ring out at six."}),
            show({"lantern_named", "lantern_pale", "lantern_dark"}, "W_NAMED",
                 {"Flint. Who told you Flint?", "Nobody tells. That's the rule.", "Leave it cold. A cold lantern is only brass."}),
            show({"lantern_lit"}, "W_LIT", {"It took.", "They were all lit off the big one. Every one of us.", "Them. Every one of them."}),
            show({"snuff_tag"}, "W_TAG", {"It gave you its tag.", "Put it back.", "No. You can't, can you."}),
            show({"snuff_lantern"}, "W_SNUFFL", {"Don't hold that up to me.", "That is all of it. That is the whole of Snuff, in there."}),
        };

        // ---- Tallow (script 2.2)
        m_tallowDef.name = "TALLOW";
        m_tallowDef.color = rgb(0xE0A030);
        m_tallowDef.blip = "blip_tallow";
        m_tallowDef.fallback = "That's yours, dear.";
        m_tallowDef.fallbackId = "T_FALLBACK";
        m_tallowDef.talk = {
            node("T_INTRO", [](const GameState& s) { return !s.get("met_tallow"); }, NodeMode::Normal,
                 {"Relief. They do keep sending relief.", "It knocks in threes, you'll notice. Nobody answers.",
                  "It would be rude to answer, wouldn't it.", "Nobody's used Flint. I only mention it."},
                 [this] { m_state.set("met_tallow", 1); }),
            node("T_SEATED", seqAtLeast(9), NodeMode::Cycle,
                 {"There. Doesn't that sit better.", "Snuff has been so tired, dear.",
                  "I'm oldest now. Somebody will be thorough for me. Somebody always is."}),
            node("T_HATCH", seqAtLeast(6), NodeMode::Once,
                 {"There's the draught. Somebody rang the long way round.",
                  "Snuff will want to see you. Snuff hasn't had company since before the causeway was stone.",
                  "It's dark for company. Take your light."}),
            node("T_LITTALK", seqAtLeast(5), NodeMode::Once,
                 {"I can smell it on you. Black burns sweet, doesn't it.",
                  "Wick never could stand the smell. He holds his breath when he passes the Row."}),
            node("T_FLINT", seqAtLeast(3), NodeMode::Once,
                 {"There you are, Flint.", "I heard the book. Sounds like a cat at a door, doesn't it.",
                  "I always liked Flint. Hard little name. Makes sparks."}),
            node("T_ANSWERED", seqAtLeast(1), NodeMode::Once,
                 {"Did you knock back? Oh, you did. I felt it in the pots.", "That's manners.",
                  "The dormitory's through the hall, dear, if you're tired. You will be tired."}),
            node("T_DAWN", dawn, NodeMode::Once, {"Six already. You could go. Most do.", "Most."}),
            node("T_LATE", seqAtLeast(5), NodeMode::Cycle,
                 {"Seven knots on that rope. Somebody tied the last one dark.", "Six is for the door, dear. I only mention it.",
                  "I'll be next, you know. After Snuff.", "Somebody will have to be kind to me too."}),
            node("T_MID", seqAtLeast(3), NodeMode::Cycle,
                 {"The big Lamp drinks pale. The little ones are fussy.", "Six marks on the black cask. I keep the tally. I'm good with tallies.",
                  "I can't tell you a thing. It doesn't count if I tell you."}),
            node("T_IDLE", nullptr, NodeMode::Cycle,
                 {"It's not for you, dear. It's not soup.", "Wick still counts his nights. Sweet. I stopped at three thousand.",
                  "I can't tell you a thing. It doesn't count if I tell you.", "It knocks in threes. Nobody answers.",
                  "Wick says it's the pipes. Bless him."}),
        };
        m_tallowDef.show = {
            show({"papers"}, "T_PAPERS9", {"Keeper. Oh, that's lovely. Somebody frame that."}, seqAtLeast(9)),
            show({"papers"}, "T_PAPERS", {"One night. Yes. They all say one."}),
            show({"can_empty", "can_full"}, "T_CAN", {"Pale drum for the big one. Not the black. The black isn't for the Lamp."}),
            show({"charcoal"}, "T_CHAR", {"Writes lovely, charcoal.", "The book's got a line spare. I only mention it."},
                 [](const GameState& s) { return s.seq() < 3; }),
            show({"lantern_unlit"}, "T_UNLIT",
                 {"Blank tag. Poor thing doesn't know who it is.", "Wick won't lend his pen. Stove's full of charcoal, though.", "Charcoal writes."},
                 nullptr,
                 [this] {
                     if (m_state.seq() == 2 && !m_state.get("charcoal_given")) {
                         m_state.give("charcoal");
                         m_state.set("charcoal_given", 1);
                         sfx("take");
                         m_invTimer = 3.0f;
                     }
                 }),
            show({"lantern_named", "lantern_pale"}, "T_NAMED",
                 {"Flint. Suits.", "The big Lamp drinks pale. The little ones never would.",
                  "Don't ask what's in the black cask. I render it. I don't name it."}),
            show({"lantern_dark"}, "T_DARK", {"Heavy, isn't it. For what it is.", "They were all lit the same place, dear."}),
            show({"lantern_lit"}, "T_LIT", {"Look at you. All lit up.", "Wick rings six and thinks that's all the bell knows.", "Six is for the door, dear."}),
            show({"snuff_tag"}, "T_TAG",
                 {"Oh, it let go. Good for Snuff.", "Nothing leaves the Row without its tag. I tried once.", "I used to have two of these."}),
            show({"snuff_lantern"}, "T_SNUFFL", {"Careful. That's a person, more or less.", "Less."}),
        };
        // "I used to have two of these.": the arm lifts.
        for (auto& rule : m_tallowDef.show)
            if (rule.node.id == "T_TAG")
                rule.node.onLine = [this](size_t line) {
                    if (line != 2) return;
                    tween(1.2f, [this](float t) { m_tallowArmLift = t; });
                    after(2.6f, [this] { tween(1.6f, [this](float t) { m_tallowArmLift = 1.0f - t; }); });
                };

        // ---- Snuff: a whisper at 12 characters a second (script 2.3)
        m_snuffDef.name = "SNUFF";
        m_snuffDef.color = rgb(0xC02818);
        m_snuffDef.blip = "blip_snuff";
        m_snuffDef.charsPerSecond = 12.0f;
        m_snuffDef.fallback = "...";
        m_snuffDef.fallbackId = "S_FALLBACK";
        auto first = [](const GameState& s) { return s.seq() == 6 && s.has("lantern_lit"); };
        auto firstEffect = [this] {
            m_state.give("snuff_tag");
            sfx("take");
            m_invTimer = 3.0f;
            advance(7);
        };
        const std::vector<std::string> firstLines = {"...relief.", "...six. always six.", "...take. mine."};
        m_snuffDef.talk = {
            node("S_FIRST", first, NodeMode::Normal, firstLines, firstEffect),
            node("S_WAIT", seqAtLeast(7), NodeMode::Cycle, {"...tired.", "...count them.", "...six.", "...marsh.", "...was. marsh."}),
        };
        m_snuffDef.show = {
            show({"lantern_lit"}, "S_FIRST", firstLines, first, firstEffect),
            show({"snuff_lantern"}, "S_RELIEVED", {"...relieved."}, [](const GameState& s) { return s.seq() == 9; },
                 [this] {
                     cutSnuffLeaves();
                     advance(10);
                 }),
            show({"snuff_lantern"}, "S_NOTYET", {"...not yet. six. always six."}, [](const GameState& s) { return s.seq() == 8; }),
        };
        for (auto& rule : m_snuffDef.show)
            if (rule.node.id == "S_NOTYET")
                rule.node.onLine = [this](size_t line) {
                    if (line == 0) sfx("hiss", 0.6f);
                };

        // ---- Flint: the player, in the last scene only (script 2.4)
        m_flintDef.name = "FLINT";
        m_flintDef.color = rgb(0xFFD9A0);
        m_flintDef.blip = "blip_wick";
    }

    // ----- interaction rules (section 11.4 / 11.5) ------------------------------------

    void interact(Interactable& it) {
        if (!world().get<Collider>(it.collider).enabled) return;
        it.use(m_state.selectedItem());
    }

    // The player's body overlaps the Lamp Room door, shut or swinging (hinge at x -0.6, leaf 1.2 m, swings to -Z).
    bool playerInLampDoorway() const {
        vec3 p = m_player.feet();
        float r = m_player.radius + 0.05f;
        bool inFrame = std::abs(p.x) < 0.6f + r && std::abs(p.z + 5.0f) < 0.08f + r;
        vec2 fromHinge{p.x + 0.6f, p.z + 5.0f};
        bool inSwing = fromHinge.y < 0.0f && fromHinge.x > -r && glm::length(fromHinge) < 1.2f + r;
        return inFrame || inSwing;
    }

    void setFrontDoor(bool open, float seconds) {
        m_frontDoorOpen = open;
        m_frontDoorMoving = true;
        world().get<Collider>(m_frontDoorSolid).enabled = !open;
        Interactable* it = findInteractable("front_door");
        world().get<Transform>(it->collider).position = open ? vec3(-0.6f, 1.1f, 4.35f) : vec3(0, 1.1f, 5.0f);
        world().get<Collider>(it->collider).halfExtents = open ? vec3(0.15f, 1.1f, 0.6f) : vec3(0.6f, 1.1f, 0.18f);
        // A new swing replaces one still in progress (the door shuts behind you while it is still opening).
        m_tw.cancel(m_frontDoorTween);
        m_tw.cancel(m_frontDoorTimer);
        float from = m_frontDoor.yaw, to = open ? math::kPi * 0.5f : 0.0f;
        m_frontDoorTween = tween(seconds, [this, from, to](float t) { m_frontDoor.yaw = math::lerp(from, to, t); });
        m_frontDoorTimer = m_tw.after(seconds, [this] { m_frontDoorMoving = false; });
    }

    void useFrontDoor() {
        if (m_frontDoorMoving) return;
        bool mayOpen = !m_state.get("entered") || (m_state.get("rung_out") && m_state.seq() < 9 && !m_state.get("door_barred"));
        if (mayOpen && !m_frontDoorOpen) {
            sfx("door_creak");
            setFrontDoor(true, 1.2f);
            return;
        }
        if (m_state.get("door_barred")) return sfx("door_rattle");
        tap();
    }

    void dropBar() {
        after(0.5f, [this] {
            sfx("bar_drop", 0.8f);
            setVisible(m_doorBar, true);
        });
    }

    // Position triggers (section 11.7), checked every fixed step.
    void checkTriggers() {
        if (m_mode != Mode::Play) return;
        vec3 p = m_player.feet();
        if (!m_state.get("entered") && p.y > -1.0f && std::abs(p.x) < 4.0f && p.z > 3.0f && p.z < 4.5f) {
            // You have stepped in: the door shuts and bars behind you.
            m_state.set("entered", 1);
            m_state.set("door_barred", 1);
            if (m_frontDoorOpen) setFrontDoor(false, 0.4f);
            after(0.35f, [this] { sfx("door_slam", 0.9f); });
            dropBar();
            m_knockTimer = 14.0f;
        }
        if (p.z >= 24.0f) {
            if (m_state.get("rung_out") && m_state.seq() < 9) return endA();
            // The causeway loops: you walk out of the fog toward the house again.
            m_player.setPosition({p.x, 0.0f, 16.0f});
            m_player.setYawPitch(m_player.yaw() + math::kPi, m_player.pitch());
            environment.fogEnd = 1.5f;
        }
    }

    void useHatch() {
        int seq = m_state.seq();
        if (seq == 0) {
            int count = (m_time - m_lastHatchHit <= 4.0f) ? m_state.get("hatch_count") + 1 : 1;
            m_lastHatchHit = m_time;
            m_state.set("hatch_count", count);
            sfx("knock_player");
            if (count == 3) {
                m_state.set("hatch_count", 0);
                m_lastHatchHit = -100.0f;
                after(1.5f, [this] { sfx("knock4"); });
                after(3.6f, [this] { advance(1); });
            }
            return;
        }
        if (seq <= 5) {
            sfx("knock_player");
            after(2.0f, [this] { sfx("knock1", 0.4f); });
            return;
        }
        if (seq <= 9 && m_hatchOpen) return travel({-11.0f, kCellarY, -2.0f}, math::radians(-135.0f), -0.1f);
        sfx("clunk");
    }

    void setHatch(bool open, float seconds) {
        m_hatchOpen = open;
        if (open) setVisible(m_hatchOpening, true);
        world().get<Collider>(m_hatchLidSolid).enabled = open;
        m_tw.cancel(m_hatchTween);
        float from = m_hatchLid.pitch, to = open ? -math::radians(100.0f) : 0.0f;
        m_hatchTween = tween(seconds, [this, from, to](float t) { m_hatchLid.pitch = math::lerp(from, to, t); });
        if (!open) after(seconds, [this] { setVisible(m_hatchOpening, false); });
    }

    // Fade out, move, fade in: the ladder between the pantry and the cellar.
    void travel(vec3 feet, float yaw, float pitch) {
        if (m_mode != Mode::Play) return;
        m_mode = Mode::Cutscene;
        sfx("step_wood_2", 0.5f, 0.8f);
        drive(m_fade, 1.0f, 0.6f);
        after(0.3f, [this] { sfx("step_wood_3", 0.5f, 0.75f); });
        after(0.65f, [this, feet, yaw, pitch] {
            m_player.setPosition(feet);
            m_player.setYawPitch(yaw, pitch);
            applyAreaImmediate(areaAt(feet));
            onAreaChanged();
            sfx("step_wood_1", 0.5f, 0.7f);
            drive(m_fade, 0.0f, 0.6f);
            m_mode = Mode::Play;
        });
    }

    void useBed7(const std::string& sel) {
        int seq = m_state.seq();
        if (seq >= 1 && !m_state.get("bed_open") && sel.empty()) {
            sfx("blanket");
            m_state.set("bed_open", 1);
            vec3 b0 = world().get<Transform>(m_bed7Blanket).position;
            vec3 l0 = world().get<Transform>(m_bed7Lump).position;
            tween(0.7f, [this, b0, l0](float t) {
                world().get<Transform>(m_bed7Blanket).position = b0 + vec3(-0.6f * t, 0.0f, 0.0f);
                world().get<Transform>(m_bed7Blanket).scale = vec3(1.25f - 0.6f * t, 0.05f + 0.05f * t, 0.78f);
                world().get<Transform>(m_bed7Lump).position = l0 + vec3(-0.6f * t, 0.0f, 0.0f);
            });
            after(0.4f, [this] {
                setVisible(m_bed7Lump, false);
                setVisible(m_bed7Lantern, true);
            });
            return;
        }
        if (m_state.get("bed_open") && seq == 1 && sel.empty()) {
            setVisible(m_bed7Lantern, false);
            m_state.give("lantern_unlit");
            m_invTimer = 3.0f;
            sfx("take");
            advance(2);
            return;
        }
        if (!sel.empty()) return tap();
        if (seq == 0) return look("A bare frame. No mattress.");
        if (seq >= 2) return look("Made up. Turned down. The pillow has a dent in it the shape of your head.");
        tap();
    }

    void useLedger(const std::string& sel) {
        int seq = m_state.seq();
        if (sel == "charcoal" && seq == 2 && m_state.has("lantern_unlit")) {
            sfx("scratch");
            m_ledgerWriteTime = m_time;
            openPanel([this] { return ledgerText(true); });
            m_state.take("charcoal");
            m_state.swap("lantern_unlit", "lantern_named");
            after(1.4f, [this] { sfx("whisper", 0.7f); });
            after(1.6f, [this] { advance(3); });
            return;
        }
        if (sel == "lantern_unlit" && seq < 3) return look("The tag is blank. The line is blank.");
        sfx("page", 0.6f);
        openPanel([this, seq] { return ledgerText(seq >= 3); });
    }

    void useCask(const std::string& sel) {
        int seq = m_state.seq();
        if (seq == 3 && (sel == "lantern_named" || sel == "lantern_pale")) {
            // The lid slides aside for the pour and back again, one mark heavier.
            tween(0.8f, [this](float t) { m_caskLid.position.x = -9.6f + 0.3f * t; });
            after(2.2f, [this] { tween(0.8f, [this](float t) { m_caskLid.position.x = -9.3f - 0.3f * t; }); });
            sfx("pour_dark");
            m_state.swap(sel, "lantern_dark");
            setVisible(m_caskTally7, true);
            after(2.0f, [this] { advance(4); });
            return;
        }
        if (sel == "can_empty" || sel == "can_full") return sfx("hiss");
        if (sel.empty()) return look(seq < 4 ? "Six tally marks on the lid, cut years apart." : "Seven tally marks. The last one is fresh.");
        sfx("clunk");
    }

    void setLamp(float seconds, float base, float flicker, float emissive, unsigned color) {
        float b0 = world().get<LightCtl>(m_lampLight).base, f0 = world().get<LightCtl>(m_lampLight).flicker;
        vec3 c0 = world().get<PointLightComponent>(m_lampLight).color, c1 = rgb(color);
        vec3 e0 = world().get<MeshRenderer>(m_lampSphere).material.emissive, e1 = rgb(color) * emissive;
        m_tw.cancel(m_lampTween);
        m_lampTween = tween(seconds, [=, this](float t) {
            auto& l = world().get<LightCtl>(m_lampLight);
            l.base = math::lerp(b0, base, t);
            l.flicker = math::lerp(f0, flicker, t);
            world().get<PointLightComponent>(m_lampLight).color = glm::mix(c0, c1, t);
            world().get<MeshRenderer>(m_lampSphere).material.emissive = glm::mix(e0, e1, t);
        });
    }

    void useLamp(const std::string& sel) {
        int seq = m_state.seq();
        bool fed = m_state.get("lamp_fed");
        if (!fed && sel == "can_full") {
            sfx("pour");
            m_state.take("can_full");
            setVisible(m_canOnPlinth, true);
            m_state.set("lamp_fed", 1);
            setLamp(2.0f, seq >= 9 ? 1.2f : 2.2f, 0.03f, 1.2f, 0xFFD070);
            return;
        }
        if (sel == "can_empty") return sfx("clunk");
        if (sel == "lantern_dark" && seq == 4) {
            if (fed) {
                sfx("flame_catch");
                m_state.swap("lantern_dark", "lantern_lit");
                after(0.6f, [this] { advance(5); });
            } else {
                // The Lamp gutters: it has nothing to spare.
                float b0 = world().get<LightCtl>(m_lampLight).base;
                tween(0.3f, [this, b0](float t) { world().get<LightCtl>(m_lampLight).base = math::lerp(b0, 0.2f, t); });
                after(0.3f, [this, b0] {
                    tween(0.7f, [this, b0](float t) { world().get<LightCtl>(m_lampLight).base = math::lerp(0.2f, b0, t); });
                });
                sfx("hiss");
            }
            return;
        }
        if (sel == "lantern_pale") {
            sfx("flame_catch");
            after(1.0f, [this] {
                sfx("hiss");
                m_state.swap("lantern_pale", "lantern_named");
            });
            return;
        }
        if (sel.empty()) return look(fed ? "It drinks. You can hear it drink." : "Warm. The only warm thing in the house.");
        tap();
    }

    void useRow(int n, const std::string& sel) {
        int seq = m_state.seq();
        if (n == 7 && seq < 9) {
            if (sel == "lantern_lit" && seq == 8) {
                // Step 9: your lantern takes the seventh place. There is no undoing it.
                m_state.take("lantern_lit");
                setVisible(m_rowBody[6], true);
                setVisible(m_rowFlame[6], true);
                sfx("take");
                advance(9);
                return;
            }
            if (sel == "lantern_lit") {
                // The Row holds six: it rests a moment and slides back into your hand.
                if (m_rowBusy) return;
                m_rowBusy = true;
                setVisible(m_rowBody[6], true);
                setVisible(m_rowFlame[6], true);
                after(0.6f, [this] {
                    setVisible(m_rowBody[6], false);
                    setVisible(m_rowFlame[6], false);
                    sfx("clunk");
                    m_rowBusy = false;
                });
                return;
            }
            return tap();
        }
        if (n == 1 && sel == "snuff_tag" && seq == 7) {
            m_state.take("snuff_tag");
            setVisible(m_rowBody[0], false);
            setVisible(m_rowFlame[0], false);
            setInteractableEnabled("row_1", false);
            m_state.give("snuff_lantern");
            m_invTimer = 3.0f;
            sfx("take");
            advance(8);
            return;
        }
        if (sel.empty()) {
            sfx("sting", 0.7f);
            m_flash = 0.6f;
            return;
        }
        if (sel == "snuff_tag") return sfx("hiss");
        tap();
    }

    void pullBell() {
        int seq = m_state.seq();
        if (seq >= 9) return sfx("clunk");
        if (m_bellBusy) return;
        if (m_state.get("six_reached") && !m_state.get("rung_out")) return ringOut();
        int count = (m_time - m_lastBellPull <= 3.0f) ? m_state.get("bell_count") + 1 : 1;
        m_lastBellPull = m_time;
        bool armed = seq == 5 && m_state.has("lantern_lit");
        if (count < 7) {
            m_state.set("bell_count", count);
            if (armed) sfx("bell_dull", 0.3f + 0.08f * count);
            else sfx("clunk", 1.0f, 1.0f - 0.04f * count);
            return;
        }
        m_state.set("bell_count", 0);
        if (armed) {
            // Step 6: seven for the seat. The bolt slides and the hatch swings open.
            m_bellBusy = true;
            sfx("bell_seven");
            after(2.0f, [this] { sfx("bolt"); });
            after(2.6f, [this] {
                sfx("hatch_open");
                setHatch(true, 1.5f);
            });
            after(3.0f, [this] {
                m_bellBusy = false;
                advance(6);
            });
        } else {
            sfx("clunk");
            after(0.5f, [this] { sfx("hiss", 0.5f); });
        }
    }

    // Ring out at six: the door unbars and dawn comes up over the flat (section 9, ending A).
    void ringOut() {
        m_state.set("rung_out", 1);
        m_state.set("door_barred", 0);
        m_state.set("bell_count", 0);
        sfx("bell_six");
        after(1.0f, [this] {
            sfx("bar_lift");
            setVisible(m_doorBar, false);
        });
        drive(m_dawn, 1.0f, 20.0f);
        refreshMusic();
    }

    // advance n: set seq, play the "right" cue, fire on_seq n (section 11.1, 11.7).
    void advance(int n) {
        // Steps only go forward one at a time: a delayed advance that lands late (or twice) is ignored.
        if (m_state.seq() != n - 1) {
            SD_WARN("RELIEF: advance({}) ignored at seq {}", n, m_state.seq());
            return;
        }
        m_state.set("seq", n);
        sfx("knock1");
        m_dipTimer = 0.4f;
        SD_INFO("RELIEF: seq -> {}", n);
        onSeq(n);
        refreshMusic();
    }

    void onSeq(int n) {
        // Snuff's lantern on the Row dims a little with every step.
        if (n < 8) setEmissive(m_rowFlame[0], rgb(0xA01808) * std::max(0.1f, 0.5f - 0.04f * n));
        switch (n) {
        case 1: {
            for (Entity e : {m_bed7Mattress, m_bed7Pillow, m_bed7Blanket, m_bed7Lump}) setVisible(e, true);
            Entity f = m_rowFlame[0];
            tween(0.2f, [this, f](float t) { setEmissive(f, rgb(0xA01808) * math::lerp(0.46f, 1.5f, t)); });
            after(0.2f, [this, f] { tween(0.8f, [this, f](float t) { setEmissive(f, rgb(0xA01808) * math::lerp(1.5f, 0.46f, t)); }); });
            break;
        }
        case 2: {
            vec3 c0 = rgb(0x6070A0), c1 = rgb(0xB08060);
            tween(3.0f, [this, c0, c1](float t) { world().get<PointLightComponent>(m_dormLight).color = glm::mix(c0, c1, t); });
            break;
        }
        case 5:
            setLamp(2.0f, 1.6f, 0.03f, 1.0f, 0xD8D060);
            drive(m_hallFogEnd, 20.0f, 5.0f);
            break;
        case 6: m_wickMovePending = true; break; // he moves while you are in another room
        case 8: {
            float b0 = world().get<LightCtl>(m_rowGlowB).base;
            tween(1.0f, [this, b0](float t) { world().get<LightCtl>(m_rowGlowB).base = b0 * (1.0f - t); });
            after(1.0f, [this] { world().get<PointLightComponent>(m_rowGlowB).enabled = false; });
            break;
        }
        case 9: {
            // Point of no return: the door bars, dawn drains away, the clock goes back to 5:40.
            m_state.set("door_barred", 1);
            if (m_frontDoorOpen) setFrontDoor(false, 0.3f);
            after(0.3f, [this] { sfx("door_slam"); });
            dropBar();
            drive(m_dawn, 0.0f, 4.0f);
            m_state.set("clock_min", 340);
            setClockHands(340);
            drive(m_hallFogEnd, 12.0f, 4.0f);
            setLamp(4.0f, 1.2f, 0.03f, 0.8f, 0xD8D060);
            setVisible(m_coat7, true);
            if (m_wickMovePending) moveWickToRow();
            break;
        }
        default: break;
        }
    }

    void moveWickToRow() {
        m_wickMovePending = false;
        m_wick.position = {-3.0f, 0.0f, 0.6f};
        m_wick.yaw = math::kPi * 0.5f;
        placeWick();
    }

    // ----- step 10: Snuff leaves (section 11.5, cut_snuff_leaves) ---------------------

    void cutSnuffLeaves() {
        m_lockMove = true;
        setInteractableEnabled("snuff", false);
        sfx("breath");
        Entity body = m_snuff.parts[0].e;
        tween(3.0f, [this, body](float t) {
            if (auto* mr = world().tryGet<ModelRenderer>(body)) mr->tint.a = 1.0f - t;
            if (auto* mr = world().tryGet<MeshRenderer>(body)) mr->material.color.a = 1.0f - t;
        });
        after(3.0f, [this] { setRigVisible(m_snuff, false); });
        after(1.0f, [this] {
            // Its lantern goes with it: a red light climbing the ladder.
            m_state.take("snuff_lantern");
            vec3 p0 = world().get<Transform>(m_snuffLight).position, p1{-11.0f, kCellarY + 2.1f, -2.7f};
            world().get<LightCtl>(m_snuffLight).base = 0.6f;
            tween(3.0f, [this, p0, p1](float t) {
                vec3 p = glm::mix(p0, p1, t);
                p.y = math::lerp(p0.y, p1.y, t * t); // along the floor first, then up
                world().get<Transform>(m_snuffLight).position = p;
            });
            after(3.0f, [this] { world().get<PointLightComponent>(m_snuffLight).enabled = false; });
        });
        // Overhead: footsteps, the bar lifting, the door, the wind, the bar again.
        for (int i = 0; i < 6; ++i) after(4.0f + 0.5f * i, [this, i] { sfx("step_wood_" + std::to_string(1 + i % 4), 0.5f, 0.85f); });
        after(7.0f, [this] { sfx("bar_lift", 0.7f); });
        after(7.6f, [this] { sfx("door_creak", 0.6f); });
        after(7.8f, [this] { sfx("gust", 0.7f); });
        after(8.6f, [this] { sfx("door_slam", 0.7f); });
        after(9.0f, [this] {
            sfx("bar_drop", 0.7f);
            sfx("clunk");
            setHatch(false, 0.3f);
            // The seventh chair begins to glow.
            auto& pl = world().get<PointLightComponent>(m_chair7Light);
            pl.enabled = true;
            tween(4.0f, [this](float t) { world().get<LightCtl>(m_chair7Light).base = 0.5f * t; });
            m_lockMove = false;
        });
    }

    // ----- endings (section 9) ----------------------------------------------------------

    void showCardLine(float at, const std::string& text, float hold = 3.0f) {
        after(at, [this, text, hold] {
            m_cardText = text;
            m_cardTextA = 0.0f;
            m_tw.to(m_cardTextA, 1.0f, 0.5f);
            after(hold - 0.5f, [this] { m_tw.to(m_cardTextA, 0.0f, 0.5f); });
        });
    }

    // Ending A, "Relieved": you rang out at six and walked off down the causeway.
    void endA() {
        if (m_ending) return;
        m_ending = 'A';
        m_mode = Mode::Cutscene;
        SD_INFO("RELIEF: ending A");
        m_whiteColor = rgb(0x9A9488);
        m_tw.to(m_white, 1.0f, 3.0f);
        app().audio().fadeMusicTo(0.35f * currentMusicVolume(), 3.0f);
        app().audio().fadeAmbienceTo(0.15f, 3.0f);
        float t = 3.0f;
        after(t, [this] {
            m_card = true;
            m_white = 0.0f;
        });
        t += 0.5f;
        for (const char* line : {"You were relieved at six.", "You did not look back.", "Behind you: six small lights and one large one."}) {
            showCardLine(t, line);
            t += 3.0f;
        }
        if (m_state.seq() >= 1) {
            // The only hint that there was more.
            after(t + 0.3f, [this] { sfx("knock3", 0.3f); });
            showCardLine(t + 2.2f, "Something knocks three times. Nobody answers.");
            t += 5.2f;
        }
        after(t + 0.5f, [this] {
            m_cardText.clear();
            m_cardTitle = "RELIEF";
            m_tw.to(m_cardTitleA, 1.0f, 1.5f);
            app().audio().stopMusic(4.0f);
            app().audio().stopAmbience(4.0f);
        });
        after(t + 4.5f, [this] { m_endDone = true; });
    }

    // Ending B, "Relief": step 11. You sit.
    void endB() {
        if (m_ending) return;
        m_ending = 'B';
        advance(11);
        SD_INFO("RELIEF: ending B");
        m_mode = Mode::Cutscene;
        m_state.selected = -1;

        // The camera settles into the seventh chair, facing the ring.
        vec3 chair = chairPos(7);
        vec3 p0 = camera.position, p1 = chair + vec3(0, 1.12f, 0) + glm::normalize(m_cellarCentre - chair) * 0.08f;
        quat r0 = camera.rotation;
        m_seatBaseYaw = yawToward(m_cellarCentre - chair);
        m_seatYaw = 0.0f;
        m_seatPitch = -0.14f;
        quat r1 = math::fromYawPitch(m_seatBaseYaw, m_seatPitch);
        m_camBlend = true;
        m_camPos = p0;
        m_camRot = r0;
        tween(1.5f, [this, p0, p1, r0, r1](float t) {
            m_camPos = glm::mix(p0, p1, t);
            m_camRot = glm::slerp(r0, r1, t);
        });
        after(1.5f, [this] {
            m_camBlend = false;
            m_mode = Mode::Seated;
        });
        // The chair's glow rises until the ash on chairs 2 to 4 can just be seen.
        tween(7.5f, [this](float t) {
            world().get<LightCtl>(m_chair7Light).base = math::lerp(0.5f, 1.5f, t);
            world().get<PointLightComponent>(m_chair7Light).radius = math::lerp(3.0f, 7.5f, t);
        });
        // Fade to black. The clock ticks faster, then stops.
        after(7.5f, [this] { drive(m_fade, 1.0f, 4.0f); });
        float tick = 7.5f, gap = 0.8f;
        for (int i = 0; i < 12; ++i) {
            after(tick, [this, i] { sfx("clock_tick", 0.7f, i % 2 ? 1.0f : 0.94f); });
            tick += gap;
            gap = std::max(0.12f, gap * 0.8f);
        }
        after(12.0f, [this] { endBHall(); });
    }

    // The last scene: time has passed. You stand where Wick stood. Someone knocks.
    void endBHall() {
        m_mode = Mode::LookOnly;
        m_endScene = true;
        m_player.setPosition({1.2f, 0.0f, -2.0f});
        m_player.lookAt({-0.4f, 1.45f, 4.5f});
        applyAreaImmediate(areaAt(m_player.feet()));
        onAreaChanged();
        m_skipLook = 2;

        // Wick stands one place further along the Row, with one arm fewer.
        setVisible(m_wick.parts[0].e, false);
        setVisible(m_wick.parts[1].e, true);
        m_wick.position = {-3.0f, 0.0f, 1.3f};
        m_wick.yaw = math::kPi * 0.5f;
        placeWick();

        after(1.0f, [this] { drive(m_fade, 0.0f, 2.5f); });
        after(5.5f, [this] { sfx("knock3", 1.0f); });
        after(8.0f, [this] {
            sfx("bar_lift");
            setVisible(m_doorBar, false);
        });
        after(8.8f, [this] {
            sfx("door_creak");
            sfx("gust", 0.8f);
            setFrontDoor(true, 1.6f);
            // Fog rolls in.
            drive(m_hallFogEnd, 6.0f, 2.0f);
            after(4.0f, [this] { drive(m_hallFogEnd, 9.0f, 4.0f); });
        });
        after(10.2f, [this] {
            // The newcomer: crisp, pale, more of a person than anyone in the house.
            setRigVisible(m_newcomer, true);
            world().get<PointLightComponent>(m_newcomerLight).enabled = true;
            tween(4.0f, [this](float t) { m_newcomer.position.z = math::lerp(6.6f, 2.6f, t); });
            for (int i = 0; i < 7; ++i) after(0.3f + 0.55f * i, [this, i] { sfx("step_wood_" + std::to_string(1 + i % 4), 0.5f); });
        });
        after(15.2f, [this] {
            playLines(m_flintDef, {"You're the relief? Good.", "Fill the Lamp. Wind the clock. Ring out at six.", "Touch nothing else."},
                      [this] { endBCard(); }, "F_END", 0, true);
        });
    }

    void endBCard() {
        // The figure's head turns toward the Row. A beat. Black.
        tween(1.4f, [this](float t) { m_newcomer.yaw = math::radians(62.0f) * t; });
        after(3.4f, [this] {
            m_card = true;
            m_mode = Mode::Cutscene;
            app().audio().stopMusic(0.0f);
            app().audio().stopAmbience(0.0f);
            app().audio().stopAllSounds();
        });
        after(4.9f, [this] {
            m_cardTitle = "RELIEF";
            m_tw.to(m_cardTitleA, 1.0f, 1.2f);
        });
        after(7.4f, [this] {
            m_cardSub = "Six for the door. Seven for the seat.";
            m_tw.to(m_cardSubA, 1.0f, 1.5f);
        });
        after(11.0f, [this] { m_endDone = true; });
    }

    // ----- dialogue ------------------------------------------------------------------

    void talkTo(NpcDef& npc, const std::string& sel) {
        if (!sel.empty()) {
            for (auto& rule : npc.show) {
                if (std::find(rule.items.begin(), rule.items.end(), sel) == rule.items.end()) continue;
                if (rule.node.when && !rule.node.when(m_state)) continue;
                return playNode(npc, rule.node);
            }
            return playLines(npc, {npc.fallback}, nullptr, npc.fallbackId, 0);
        }
        for (auto& node : npc.talk) {
            if (node.when && !node.when(m_state)) continue;
            if (node.mode == NodeMode::Once && m_state.get("once_" + node.id)) continue;
            return playNode(npc, node);
        }
        playLines(npc, {npc.fallback}, nullptr, npc.fallbackId, 0);
    }

    void playNode(NpcDef& npc, DialogueNode& node) {
        if (node.mode == NodeMode::Once) m_state.set("once_" + node.id, 1);
        if (node.mode == NodeMode::Cycle) {
            int i = m_state.get("cycle_" + node.id);
            m_state.set("cycle_" + node.id, i + 1);
            int k = i % static_cast<int>(node.lines.size());
            return playLines(npc, {node.lines[k]}, node.effect, node.id, k);
        }
        playLines(npc, node.lines, node.effect, node.id, 0);
        m_dialogueOnLine = node.onLine;
        if (m_dialogueOnLine) m_dialogueOnLine(0);
    }

    // firstLine: index of lines[0] within its node, for the voice file name.
    void playLines(const NpcDef& npc, const std::vector<std::string>& lines, std::function<void()> onDone,
                   const std::string& nodeId = {}, int firstLine = 0, bool autoAdvance = false) {
        m_dialogue.clear();
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string voice = nodeId.empty() ? std::string() : nodeId + "_" + std::to_string(firstLine + static_cast<int>(i) + 1);
            m_dialogue.push_back({npc.name, npc.color, lines[i], npc.charsPerSecond, npc.blip, voice});
        }
        m_dialogueIndex = 0;
        m_dialogueShown = 0.0f;
        m_dialogueAuto = autoAdvance;
        m_dialogueDone = std::move(onDone);
        m_dialogueOnLine = nullptr;
        startLineVoice();
    }

    void startLineVoice() {
        // A skipped or advanced line takes its voice with it, so lines never overlap.
        if (m_lineVoiceId != kNoVoice) app().audio().stop(m_lineVoiceId);
        m_lineVoiceId = kNoVoice;
        m_lineVoiced = false;
        m_lineTime = 0.0f;
        m_lineVoiceLength = 0.0f;
        if (!dialogueActive()) return;
        const std::string& v = m_dialogue[m_dialogueIndex].voice;
        if (v.empty()) return;
        SoundRef s = voice(v);
        if (s) {
            m_lineVoiceId = app().audio().play(s, 1.0f);
            m_lineVoiced = true;
            m_lineVoiceLength = s->durationSeconds();
        }
    }

    bool dialogueActive() const { return m_dialogueIndex < m_dialogue.size(); }

    void advanceDialogue() {
        const DialogueLine& line = m_dialogue[m_dialogueIndex];
        if (m_dialogueShown < static_cast<float>(line.text.size())) {
            m_dialogueShown = static_cast<float>(line.text.size()); // reveal the rest at once
            return;
        }
        ++m_dialogueIndex;
        m_dialogueShown = 0.0f;
        startLineVoice();
        if (dialogueActive()) {
            if (m_dialogueOnLine) m_dialogueOnLine(m_dialogueIndex);
            return;
        }
        m_dialogue.clear();
        m_dialogueIndex = 0;
        m_dialogueOnLine = nullptr;
        if (m_dialogueDone) {
            auto fn = std::move(m_dialogueDone);
            m_dialogueDone = nullptr;
            fn();
        }
    }

    void updateDialogue(float dt) {
        if (!dialogueActive()) return;
        const DialogueLine& line = m_dialogue[m_dialogueIndex];
        m_lineTime += dt;
        int before = static_cast<int>(m_dialogueShown);
        m_dialogueShown = std::min(static_cast<float>(line.text.size()), m_dialogueShown + dt * line.cps);
        int shown = static_cast<int>(m_dialogueShown);
        if (!m_lineVoiced)
            for (int c = before + 1; c <= shown; ++c)
                if (c % 3 == 0 && line.text[c - 1] != ' ') sfx(line.blip, 0.25f);
        // Auto-advancing lines wait for the text and for the voice to finish.
        if (m_dialogueAuto && m_dialogueShown >= static_cast<float>(line.text.size())) {
            float typed = static_cast<float>(line.text.size()) / line.cps;
            if (m_lineTime > std::max(typed + 1.6f, m_lineVoiceLength + 0.7f)) advanceDialogue();
        }
    }

    // ----- panels and look lines -----------------------------------------------------

    void openPanel(std::function<std::vector<std::string>()> content) {
        m_panelOpen = true;
        m_panel = std::move(content);
    }
    void closePanel() {
        m_panelOpen = false;
        m_panel = nullptr;
    }
    void look(const std::string& text) {
        m_lookText = text;
        m_lookTimer = 3.5f;
    }
    void tap() { sfx("tap", 0.6f); }

    std::vector<std::string> noteText() const {
        return {"RELIEF KEEPER --", "", "Fill the Lamp.", "Wind the clock.", "Ring out at six.", "Touch nothing else.", "",
                m_state.seq() >= 9 ? "-- F." : "-- W."};
    }
    std::vector<std::string> papersText() const {
        if (m_state.seq() >= 9) return {"SALLOW REACH WAYHOUSE", "KEEPER", "", "Name: FLINT", "Relieving: SNUFF"};
        return {"SALLOW REACH WAYHOUSE", "RELIEF KEEPER -- ONE NIGHT", "",
                std::string("Name: ") + (m_state.seq() >= 3 ? "FLINT" : "________"), "Relieving: ________"};
    }
    std::vector<std::string> ledgerText(bool named) const {
        std::vector<std::string> lines = {"KEEPERS OF THE LAMP AT SALLOW REACH", "", "~E. Marsh  ->  SNUFF", "(scratched out)",
                                          "(scratched out)", "(scratched out)", "Ines Koval  ->  TALLOW", "Peter Lund  ->  WICK"};
        if (!named) {
            lines.push_back("");
            return lines;
        }
        // While it writes itself, FLINT appears one letter at a time.
        float t = m_time - m_ledgerWriteTime;
        int letters = std::clamp(static_cast<int>(t / 0.22f), 0, 5);
        lines.push_back("________  ->  " + std::string("FLINT").substr(0, letters));
        lines.push_back("");
        if (letters == 5) lines.push_back("`Six for the door. Seven for the seat.");
        return lines;
    }

    // ----- player --------------------------------------------------------------------

    void updateInventoryKeys(Input& in) {
        const Key keys[4] = {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4};
        for (int i = 0; i < 4; ++i) {
            if (!in.pressed(keys[i])) continue;
            m_invTimer = 3.0f;
            if (m_state.selected == i || m_state.slots[i].empty()) m_state.selected = -1;
            else m_state.selected = i;
        }
        if (in.pressed(SDL_SCANCODE_Q) || in.pressed(MouseButton::Right)) {
            m_state.selected = -1;
            m_invTimer = 3.0f;
        }
        if (in.pressed(SDL_SCANCODE_F)) {
            std::string sel = m_state.selectedItem();
            if (sel == "papers") openPanel([this] { return papersText(); });
            else if (const ItemDef* d = findItem(sel)) {
                std::string text = d->examine;
                openPanel([text] { return std::vector<std::string>{text}; });
            }
        }
    }

    // What the centre of the screen points at: the engine's interaction probe. Walls block it.
    void updateHover() {
        m_hover = nullptr;
        if (m_mode != Mode::Play) return;
        RayHit hit = m_player.probe(world(), InteractionProbe{kReach, kLayerInteractable, kLayerWall});
        if (!hit) return;
        if (auto* ref = world().tryGet<InteractRef>(hit.entity)) m_hover = ref->target;
    }

    // ----- world updates ---------------------------------------------------------------

    void updateWorld(float dt) {
        int seq = m_state.seq();
        vec3 feet = m_player.feet();
        vec3 hatchPos{-8.5f, 0.0f, 3.5f};

        // The hook: three knocks from under the pantry floor every 35 s until answered.
        if (seq == 0 && m_state.get("entered") && m_area != "cellar" && !m_ending) {
            m_knockTimer -= dt;
            if (m_knockTimer <= 0.0f) {
                m_knockTimer = 35.0f;
                float d = glm::length(feet - hatchPos);
                sfx("knock3", std::max(0.15f, 1.0f - d / 20.0f));
            }
        }

        // The clock runs from 5:40 to 6:00, one minute every 6 s, once wound.
        if (m_state.get("clock_wound") && seq < 9 && m_state.get("clock_min") < 360) {
            m_clockTimer += dt;
            m_tickTimer += dt;
            if (m_tickTimer >= 1.0f) {
                m_tickTimer -= 1.0f;
                m_tickAlt = !m_tickAlt;
                if (m_area == "hall") sfx("clock_tick", 0.5f, m_tickAlt ? 1.0f : 0.94f);
            }
            if (m_clockTimer >= 6.0f) {
                m_clockTimer -= 6.0f;
                int minute = m_state.get("clock_min") + 1;
                m_state.set("clock_min", minute);
                setClockHands(minute);
                if (minute >= 360) {
                    m_state.set("six_reached", 1);
                    sfx("clock_six");
                }
            }
        }

        // Kitchen pot; Snuff's breath.
        std::uniform_real_distribution<float> bubble(5.0f, 9.0f), breath(8.0f, 12.0f);
        if (m_area == "kitchen" && seq < 9) {
            m_bubbleTimer -= dt;
            if (m_bubbleTimer <= 0.0f) {
                m_bubbleTimer = bubble(m_rng);
                sfx("bubble", 0.5f);
            }
        }
        if (m_area == "cellar" && seq < 10) {
            m_breathTimer -= dt;
            if (m_breathTimer <= 0.0f) {
                m_breathTimer = breath(m_rng);
                sfx("breath", 0.5f);
            }
        }

        // Wick turns to face you, until step 9: then he faces the wall and does not turn.
        float turn = 1.0f - std::exp(-4.0f * dt);
        if (seq < 9 && !m_endScene) {
            float target = yawToward(feet - m_wick.position);
            m_wick.yaw += std::remainder(target - m_wick.yaw, math::kTau) * turn;
        } else {
            m_wick.yaw += std::remainder(math::kPi * 0.5f - m_wick.yaw, math::kTau) * turn;
        }
        applyRig(m_wick);
        world().get<Transform>(m_wickLight).position = m_wick.position + glm::angleAxis(m_wick.yaw, math::kUp) * vec3(0, 1.17f, -0.45f);

        // Tallow stirs with her one arm and never turns, until step 9: then she turns round.
        Transform& arm = m_tallow.parts[1].local;
        if (seq < 9) m_stirPhase += dt;
        else m_tallow.yaw += std::remainder(-math::kPi * 0.5f - m_tallow.yaw, math::kTau) * (1.0f - std::exp(-1.5f * dt));
        float stir = m_stirPhase * math::kTau * 0.5f;
        arm.rotation = glm::angleAxis(0.10f * std::sin(stir), math::kUp) *
                       glm::angleAxis(0.06f * std::cos(stir) + math::radians(48.0f) * m_tallowArmLift, math::kRight);
        applyRig(m_tallow);
        world().get<Transform>(m_tallowLight).position = m_tallow.position + glm::angleAxis(m_tallow.yaw, math::kUp) * vec3(0, 1.14f, -0.5f);

        applyRig(m_newcomer);
        world().get<Transform>(m_newcomerLight).position = m_newcomer.position + vec3(0.3f, 1.5f, -0.9f);

        applyRig(m_frontDoor);
        applyRig(m_lampDoor);
        applyRig(m_hatchLid);
        applyRig(m_caskLid);

        // The carried light: your lantern, or only Snuff's seed of red (section 6).
        auto& pl = world().get<PointLightComponent>(m_carriedLight);
        auto& lc = world().get<LightCtl>(m_carriedLight);
        bool lit = m_state.has("lantern_lit"), old = m_state.has("snuff_lantern");
        pl.enabled = (lit || old) && !m_endScene;
        pl.color = rgb(lit ? 0xFFD9A0 : 0xB02010);
        pl.radius = lit ? 7.0f : 3.5f;
        lc.base = lit ? 1.2f : 0.5f;

        // Dawn shows in the Lamp Room windows.
        for (Entity w : m_windows) setEmissive(w, rgb(0x9A9488) * (0.35f * m_dawn));
    }

    void setClockHands(int minuteOfDay) {
        float minute = static_cast<float>(minuteOfDay % 60);
        float hour = static_cast<float>((minuteOfDay / 60) % 12) + minute / 60.0f;
        // The face looks west (-X); hands turn about the X axis, pivoting at the centre of the face.
        for (auto [rig, turns, half] : {std::tuple{&m_minuteHand, minute / 60.0f, 0.07f}, std::tuple{&m_hourHand, hour / 12.0f, 0.05f}}) {
            quat q = glm::angleAxis(turns * math::kTau, vec3(1, 0, 0));
            rig->parts[0].local.rotation = q;
            rig->parts[0].local.position = q * vec3(0, half, 0);
            applyRig(*rig);
        }
    }

    void updateLights() {
        float dip = m_dipTimer > 0.0f ? 0.3f : 1.0f;
        for (auto [e, light, ctl] : world().view<PointLightComponent, LightCtl>().each()) {
            float t = m_time * ctl.hz + ctl.phase;
            float noise = 0.6f * std::sin(t * 6.283f) + 0.3f * std::sin(t * 13.7f + 1.3f) + 0.1f * std::sin(t * 29.1f + 0.4f);
            light.intensity = ctl.base * kLightGain * (1.0f + ctl.flicker * noise) * dip;
        }
    }

    // ----- areas (section 4, 11.7) -----------------------------------------------------

    const Area* areaAt(vec3 p) const {
        for (const auto& a : m_areas)
            if (a.box.contains(p + vec3(0, 0.5f, 0))) return &a;
        return nullptr;
    }
    float currentMusicVolume() const {
        const Area* a = areaAt(m_player.feet());
        return 0.9f * (a ? a->music : 1.0f);
    }
    float ambienceVolume() const {
        if (m_area == "porch") return 0.55f;
        if (m_area == "cellar") return 0.5f;
        return m_area == "hall" ? 0.1f : 0.06f;
    }
    struct EnvTarget {
        vec3 ambient, fogColor;
        float fogStart, fogEnd;
    };
    EnvTarget envFor(const Area& a) const {
        EnvTarget t{a.ambient, a.fogColor, a.fogStart, a.fogEnd};
        if (a.id == "hall") t.fogEnd = m_hallFogEnd;
        if (a.id == "porch") {
            // Dawn after ring-out; whiteout at the far end of the causeway.
            t.fogColor = glm::mix(a.fogColor, rgb(0x9A9488), m_dawn);
            t.ambient = glm::mix(a.ambient, rgb(0x5A5952), m_dawn);
            t.fogEnd = math::lerp(a.fogEnd, 30.0f, m_dawn);
            float w = math::saturate((m_player.feet().z - 20.0f) / 4.0f);
            t.fogEnd = math::lerp(t.fogEnd, 1.5f, w);
            t.fogStart = math::lerp(t.fogStart, 0.1f, w);
        }
        return t;
    }
    void applyAreaImmediate(const Area* a) {
        if (!a) return;
        m_area = a->id;
        m_state.flags["area"] = static_cast<int>(a - m_areas.data());
        EnvTarget t = envFor(*a);
        environment.ambient = t.ambient;
        environment.fog = true;
        environment.fogColor = t.fogColor;
        environment.clearColor = t.fogColor;
        environment.fogStart = t.fogStart;
        environment.fogEnd = t.fogEnd;
    }
    void onAreaChanged() {
        if (m_ending != 'A' && !m_card) {
            app().audio().fadeMusicTo(currentMusicVolume(), 1.0f);
            const char* amb = m_area == "cellar" ? "amb_cellar" : "amb_wind";
            if (m_ambienceId != amb) {
                m_ambienceId = amb;
                app().audio().playAmbience(sound(amb), ambienceVolume(), 1.0f);
            } else {
                app().audio().fadeAmbienceTo(ambienceVolume(), 1.0f);
            }
        }
        // Wick moves to stand in front of the Row while you are in another room (on_seq 6).
        if (m_wickMovePending && m_area != "hall") moveWickToRow();
    }
    void updateAreas(float dt) {
        const Area* a = areaAt(m_player.feet());
        if (!a) return;
        if (a->id != m_area) {
            m_area = a->id;
            m_state.flags["area"] = static_cast<int>(a - m_areas.data());
            onAreaChanged();
        }
        // Ease the environment toward the current area's look (about a second).
        EnvTarget t = envFor(*a);
        bool whiteout = a->id == "porch" && m_player.feet().z > 20.0f;
        float k = 1.0f - std::exp(-(whiteout ? 10.0f : 3.0f) * dt);
        environment.ambient = glm::mix(environment.ambient, t.ambient, k);
        environment.fogColor = glm::mix(environment.fogColor, t.fogColor, k);
        environment.clearColor = environment.fogColor;
        environment.fogStart = math::lerp(environment.fogStart, t.fogStart, k);
        environment.fogEnd = math::lerp(environment.fogEnd, t.fogEnd, k);
    }

    // ----- audio -----------------------------------------------------------------------

    SoundRef sound(const std::string& id) {
        auto it = m_sounds.find(id);
        if (it != m_sounds.end()) return it->second;
        SoundRef s = app().audio().load("sounds/" + id + ".wav");
        m_sounds[id] = s;
        return s;
    }
    void sfx(const std::string& id, float volume = 1.0f, float pitch = 1.0f) { app().audio().play(sound(id), volume, pitch); }
    static bool voiceExists(const std::string& id) {
        std::error_code ec;
        return std::filesystem::exists(assets::path("voice/" + id + ".wav"), ec);
    }
    // Voice lines are optional: look once, remember a miss, and never log about it.
    SoundRef voice(const std::string& id) {
        auto it = m_voices.find(id);
        if (it != m_voices.end()) return it->second;
        SoundRef s;
        if (voiceExists(id)) s = app().audio().load("voice/" + id + ".wav");
        m_voices[id] = s;
        return s;
    }
    // The music bed follows progress (section 8, 10): dusk, lit, dawn after ring-out, seat from step 9.
    void refreshMusic() {
        int seq = m_state.seq();
        const char* want = seq >= 9 ? "mus_seat" : m_state.get("rung_out") ? "mus_dawn" : seq >= 5 ? "mus_lit" : "mus_dusk";
        if (m_musicId == want) return;
        m_musicId = want;
        app().audio().crossfadeMusic(sound(want), currentMusicVolume(), 2.0f, 2.0f);
    }

    // ----- UI (section 5) ----------------------------------------------------------------

    void drawUi(Renderer& r) {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);
        float ui = std::max(1.0f, h / 720.0f); // scale with window height
        bool open = uiOpen();
        bool playing = m_mode == Mode::Play;

        // Cursor: a dot, or a hollow square over anything interactable. It never hints at more.
        if (playing && !open && !m_paused) {
            vec2 c{w * 0.5f, h * 0.5f};
            if (m_hover && !m_lockMove) ov.rectOutline(c - vec2(5.0f * ui), vec2(10.0f * ui), {1, 1, 1, 0.6f}, 1.5f * ui);
            else ov.rect(c - vec2(1.5f * ui), vec2(3.0f * ui), {1, 1, 1, 0.35f});
        }

        // Inventory: four squares, bottom centre.
        bool showInv = m_state.selected >= 0 || m_invTimer > 0.0f;
        if (showInv && !open && playing) {
            float s = 40.0f * ui, gap = 8.0f * ui;
            float x0 = w * 0.5f - (4 * s + 3 * gap) * 0.5f, y0 = h - s - 48.0f * ui;
            for (int i = 0; i < 4; ++i) {
                vec2 p{x0 + i * (s + gap), y0};
                ov.rect(p, {s, s}, {0, 0, 0, 0.45f});
                const ItemDef* d = findItem(m_state.slots[i]);
                if (d) {
                    ov.rect(p + vec2(6.0f * ui), vec2(s - 12.0f * ui), rgba(d->color, 0.95f));
                    if (d->dot) ov.rect(p + vec2(s * 0.5f - 4.0f * ui, 10.0f * ui), vec2(8.0f * ui), rgba(d->dot));
                }
                char key[2] = {static_cast<char>('1' + i), 0};
                ov.text(p + vec2(3.0f * ui, 2.0f * ui), key, {1, 1, 1, 0.45f}, 1.2f * ui);
                ov.rectOutline(p, {s, s}, m_state.selected == i ? vec4(1, 1, 1, 0.9f) : vec4(1, 1, 1, 0.15f), m_state.selected == i ? 2.0f * ui : 1.0f);
            }
            if (const ItemDef* d = findItem(m_state.selectedItem()))
                ov.textCentered({w * 0.5f, y0 + s + 16.0f * ui}, d->name, TextStyle{{1, 1, 1, 0.8f}, 2.0f * ui, TextAlign::Center});
        }

        // Look line.
        if (m_lookTimer > 0.0f && !open && !m_card) {
            float a = math::saturate(m_lookTimer / 0.8f);
            TextStyle style{{0.85f, 0.83f, 0.78f, 0.9f * a}, 2.2f * ui, TextAlign::Center};
            style.lineSpacing = 1.25f;
            style.shadowColor = {0, 0, 0, 0.7f * a};
            ov.textBlock({w * 0.5f, h * 0.68f}, m_lookText, w * 0.6f, style);
        }

        // Dialogue box.
        if (dialogueActive() && !m_card) {
            const DialogueLine& line = m_dialogue[m_dialogueIndex];
            float bw = std::min(w * 0.7f, 900.0f * ui), bh = 130.0f * ui;
            vec2 p{w * 0.5f - bw * 0.5f, h - bh - 30.0f * ui};
            ov.rect(p, {bw, bh}, {0.02f, 0.02f, 0.03f, 0.82f});
            ov.rectOutline(p, {bw, bh}, vec4(line.color, 0.35f), 1.0f);
            ov.text(p + vec2(18.0f * ui, 14.0f * ui), line.speaker, vec4(line.color, 1.0f), 2.2f * ui);
            TextStyle style{{0.92f, 0.9f, 0.86f, 1.0f}, 2.4f * ui};
            ov.textBlock({p.x + 18.0f * ui, p.y + 44.0f * ui}, line.text, bw - 36.0f * ui, style, static_cast<size_t>(m_dialogueShown));
            if (!m_dialogueAuto && m_dialogueShown >= static_cast<float>(line.text.size()) && std::fmod(m_time, 1.0f) < 0.6f)
                ov.text(p + vec2(bw - 30.0f * ui, bh - 24.0f * ui), ">", {1, 1, 1, 0.6f}, 2.0f * ui);
        }

        // Reading panel: parchment in the middle of the screen.
        if (m_panelOpen && m_panel) {
            std::vector<std::string> raw = m_panel();
            float pw = std::min(w * 0.5f, 560.0f * ui), scale = 2.2f * ui;
            std::vector<std::pair<std::string, int>> lines; // text, style: 0 normal, 1 struck, 2 margin
            for (const auto& l : raw) {
                int style = 0;
                std::string text = l;
                if (!text.empty() && text[0] == '~') style = 1, text = text.substr(1);
                else if (!text.empty() && text[0] == '`') style = 2, text = text.substr(1);
                if (text.empty()) {
                    lines.push_back({"", 0});
                    continue;
                }
                for (auto& wl : ov.wrapText(text, pw - 60.0f * ui, scale)) lines.push_back({wl, style});
            }
            float lh = 24.0f * ui;
            float ph = lines.size() * lh + 60.0f * ui;
            vec2 p{w * 0.5f - pw * 0.5f, h * 0.5f - ph * 0.5f};
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.45f});
            ov.rect(p, {pw, ph}, rgba(0xD8D0B8, 0.97f));
            ov.rectOutline(p + vec2(6.0f * ui), {pw - 12.0f * ui, ph - 12.0f * ui}, rgba(0x8A7A5A, 0.6f), 1.0f);
            float y = p.y + 30.0f * ui;
            for (auto& [text, style] : lines) {
                float sc = style == 2 ? scale * 0.8f : scale;
                vec2 ts = ov.measureText(text, sc);
                float x = w * 0.5f - ts.x * 0.5f;
                vec4 col = style == 2 ? rgba(0x7A2A20, 0.9f) : rgba(0x2A2018);
                ov.text({x, y}, text, col, sc);
                if (style == 1) {
                    float nameW = ov.measureText("E. Marsh", sc).x;
                    ov.line({x - 4.0f, y + ts.y * 0.45f}, {x + nameW + 4.0f, y + ts.y * 0.45f}, rgba(0x2A2018), 1.5f * ui);
                }
                y += lh;
            }
        }

        // Title card at the start.
        if (m_titleTimer > 0.0f && !m_card)
            ov.textCentered({w * 0.5f, h * 0.32f}, "RELIEF",
                            TextStyle{{0.85f, 0.8f, 0.7f, 0.9f * (m_titleTimer > 4.5f ? (6.0f - m_titleTimer) / 1.5f : math::saturate(m_titleTimer / 1.5f))},
                                      6.0f * ui, TextAlign::Center});

        if (m_showFlags) drawFlags(ov, ui);

        // Flash and fades. They cover the whole frame; the end cards and the pause menu draw over them.
        bool over = m_card || m_paused;
        auto cover = [&](vec4 c) {
            if (c.a <= 0.0f) return;
            if (over) ov.rect({0, 0}, {w, h}, c);
            else ov.fullscreenFade(c);
        };
        cover({0.8f, 0.0f, 0.0f, 0.35f * m_flash});
        cover(vec4(m_whiteColor, m_white));
        cover({0, 0, 0, m_card ? 1.0f : m_fade});

        // End cards: lines on black, then the title.
        if (m_card) {
            if (!m_cardText.empty())
                ov.textCentered({w * 0.5f, h * 0.5f}, m_cardText, TextStyle{{0.85f, 0.83f, 0.78f, m_cardTextA}, 2.6f * ui, TextAlign::Center});
            if (!m_cardTitle.empty())
                ov.textCentered({w * 0.5f, h * 0.42f}, m_cardTitle, TextStyle{{0.85f, 0.8f, 0.7f, m_cardTitleA}, 7.0f * ui, TextAlign::Center});
            if (!m_cardSub.empty())
                ov.textCentered({w * 0.5f, h * 0.56f}, m_cardSub, TextStyle{{0.7f, 0.66f, 0.58f, m_cardSubA}, 2.0f * ui, TextAlign::Center});
            if (m_endDone && std::fmod(m_time, 1.6f) < 1.0f)
                ov.textCentered({w * 0.5f, h * 0.9f}, "E", TextStyle{{1, 1, 1, 0.25f}, 1.6f * ui, TextAlign::Center});
        }

        if (m_paused) {
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.6f});
            const char* lines[] = {"PAUSED", "", "Click or Esc to resume", "Q to quit", "",
                                   "WASD walk   Mouse look   E / click interact", "1-4 select item   Q / right click put away   F examine"};
            float y = h * 0.3f;
            for (const char* l : lines) {
                float sc = (l == lines[0] ? 5.0f : 2.2f) * ui;
                vec2 ts = ov.measureText(l, sc);
                ov.text({w * 0.5f - ts.x * 0.5f, y}, l, {1, 1, 1, 0.85f}, sc);
                y += ts.y + 12.0f * ui;
            }
        }
    }

    void drawFlags(Overlay2D& ov, float ui) {
        std::vector<std::string> keys;
        for (auto& [k, v] : m_state.flags) keys.push_back(k);
        std::sort(keys.begin(), keys.end());
        vec3 f = m_player.feet();
        char pos[96];
        std::snprintf(pos, sizeof pos, "pos %.1f %.1f %.1f  yaw %.0f\n", f.x, f.y, f.z, math::degrees(m_player.yaw()));
        std::string text = "area " + m_area + "\n" + pos + "hover " + (m_hover ? m_hover->id : std::string("-")) + "\n";
        for (auto& k : keys) text += k + " = " + std::to_string(m_state.get(k)) + "\n";
        text += "inv:";
        for (auto& s : m_state.slots) text += " [" + s + "]";
        ov.rect({8, 8}, {380.0f * ui, (keys.size() + 5) * 10.0f * ui}, {0, 0, 0, 0.6f});
        ov.text({14, 14}, text, {0.7f, 1.0f, 0.7f, 0.9f}, 1.2f * ui);
    }

    // ----- self tests -------------------------------------------------------------------
    // --selftest plays the true ending (all eleven steps, in order) and --selftest-a the
    // surface ending. The script walks the house with the real controller (it holds W and
    // steers), aims at each thing through the real interaction probe, and uses the same
    // rules the player would. It checks flags and inventory at every step, saves a few
    // screenshots and ends with "selftest PASSED" or a nonzero exit code.

    struct TestStep {
        float wait = 0.0f;
        std::string name;
        std::function<void()> fn;
        std::function<bool()> until;
        float timeout = 20.0f;
    };
    struct TestNode {
        vec3 pos;
        std::vector<std::string> links;
    };

    void fail(const std::string& what) {
        SD_ERROR("selftest FAILED: {}", what);
        m_testFailed = true;
    }
    void T(float wait, std::string name, std::function<void()> fn, std::function<bool()> until = nullptr, float timeout = 20.0f) {
        m_test.push_back({wait, std::move(name), std::move(fn), std::move(until), timeout});
    }
    void tWait(float seconds) { T(seconds, "wait", nullptr); }
    void tLink(const std::string& a, vec3 pa, const std::string& b, vec3 pb) {
        m_nodes[a].pos = pa;
        m_nodes[b].pos = pb;
        m_nodes[a].links.push_back(b);
        m_nodes[b].links.push_back(a);
    }
    void tAt(const std::string& node) {
        T(0.0f, "at " + node, [this, node] { m_testNode = node; });
    }
    // Walk from the current node to another along the links (breadth-first route).
    void tGo(const std::string& to) {
        T(0.1f, "walk to " + to,
          [this, to] {
              std::map<std::string, std::string> from;
              std::vector<std::string> queue{m_testNode};
              from[m_testNode] = "";
              for (size_t i = 0; i < queue.size() && !from.count(to); ++i)
                  for (auto& n : m_nodes[queue[i]].links)
                      if (!from.count(n)) {
                          from[n] = queue[i];
                          queue.push_back(n);
                      }
              if (!from.count(to)) return fail("no route from " + m_testNode + " to " + to);
              std::vector<vec3> path;
              for (std::string n = to; n != m_testNode; n = from[n]) path.push_back(m_nodes[n].pos);
              m_walkPath.assign(path.rbegin(), path.rend());
              m_testNode = to;
          },
          [this] { return m_walkPath.empty() && glm::length(m_player.velocity()) < 0.2f; }, 40.0f);
    }
    void tLook(vec3 target) {
        T(0.1f, "look", [this, target] { m_player.lookAt(target); });
    }
    void tShot(const std::string& name) {
        T(0.15f, "shot " + name, [this, name] {
            std::string file = std::string("relief_") + (g_options.path == 'A' ? "a_" : "b_") + name + ".png";
            app().renderer().requestCapture(file);
            const RenderStats& st = app().renderer().stats();
            SD_INFO("selftest shot {}: {} draws, {} instances, {} tris, {} lights ({} shadowed, {} shadow draws), {} entities", name,
                    st.drawCalls, st.instances, st.triangles, st.lights, st.shadowedLights, st.shadowDraws, world().size());
            m_frameBreak = true; // let this frame render before the script moves on
        });
        tWait(0.05f);
    }
    // Aim at an interactable from where the player stands and use it (with an item, or empty-handed).
    void tUse(const std::string& id, const std::string& item, bool keepUi = false) {
        T(0.25f, "use " + id, [this, id, item, keepUi] {
            m_state.selected = -1;
            for (int i = 0; i < 4; ++i)
                if (!item.empty() && m_state.slots[i] == item) m_state.selected = i;
            if (!item.empty() && m_state.selected < 0) return fail("not carrying " + item + " (for " + id + ")");
            Interactable* it = findInteractable(id);
            if (!it) return fail("no interactable " + id);
            if (m_mode != Mode::Play || uiOpen() || m_lockMove) return fail("cannot interact now (" + id + ")");
            m_player.lookAt(world().get<Transform>(it->collider).position);
            updateHover();
            if (m_hover != it) {
                vec3 f = m_player.feet();
                char pos[64];
                std::snprintf(pos, sizeof pos, "(%.2f, %.2f, %.2f)", f.x, f.y, f.z);
                return fail("cannot reach " + id + " from " + pos + ": the cursor is on " + (m_hover ? m_hover->id : std::string("nothing")));
            }
            interact(*it);
            SD_INFO("selftest ok: used {}{}", id, item.empty() ? std::string() : " with " + item);
            if (!keepUi) skipUi();
        });
    }
    void tSkip() {
        T(0.1f, "skip ui", [this] { skipUi(); });
    }
    void tExpect(const std::string& flag, int value) {
        T(0.1f, "expect " + flag, [this, flag, value] {
            int v = m_state.get(flag);
            if (v != value) fail(flag + " = " + std::to_string(v) + " (expected " + std::to_string(value) + ")");
            else SD_INFO("selftest ok: {} = {}", flag, v);
        });
        if (flag == "seq" && value == g_options.qaSeq && !m_qaMatrixAdded) qaMatrix(value);
    }
    void tExpectItem(const std::string& item, bool has = true) {
        T(0.1f, "expect item " + item, [this, item, has] {
            if (m_state.has(item) != has) fail(std::string(has ? "missing item " : "still carrying ") + item);
            else SD_INFO("selftest ok: {} {}", has ? "has" : "no longer has", item);
        });
    }
    void tExpectArea(const std::string& area) {
        T(0.1f, "expect area " + area, [this, area] {
            if (m_area != area) fail("area is " + m_area + " (expected " + area + ")");
            else SD_INFO("selftest ok: in the {}", area);
        });
    }
    void tCheck(const std::string& what, std::function<bool()> ok) {
        T(0.1f, "check " + what, [this, what, ok] {
            if (!ok()) fail(what);
            else SD_INFO("selftest ok: {}", what);
        });
    }
    void tUntil(const std::string& what, std::function<bool()> cond, float timeout) {
        T(0.0f, "until " + what, nullptr, std::move(cond), timeout);
        T(0.0f, "reached " + what, [what] { SD_INFO("selftest ok: {}", what); });
    }

    void buildTestMap() {
        const float c = kCellarY;
        tLink("causeway", {0, 0, 20}, "causeway16", {0, 0, 16});
        tLink("causeway16", {0, 0, 16}, "porch", {0, 0, 6.0f});
        tLink("porch", {0, 0, 6.0f}, "hallS", {0, 0, 3.4f});
        tLink("hallS", {0, 0, 3.4f}, "hall", {0, 0, 0});
        tLink("hall", {0, 0, 0}, "wickSpot", {0.9f, 0, -0.7f});
        tLink("hallS", {0, 0, 3.4f}, "bell", {-1.2f, 0, 3.6f});
        tLink("hall", {0, 0, 0}, "bell", {-1.2f, 0, 3.6f});
        tLink("hall", {0, 0, 0}, "rowMid", {-1.9f, 0, 0.6f});
        tLink("rowMid", {-1.9f, 0, 0.6f}, "rowA", {-2.6f, 0, -1.5f});
        tLink("rowMid", {-1.9f, 0, 0.6f}, "rowB", {-2.6f, 0, 2.7f});
        tLink("hall", {0, 0, 0}, "hallE", {2.8f, 0, -1.2f});
        tLink("hallE", {2.8f, 0, -1.2f}, "clockSpot", {2.9f, 0, 0.5f});
        tLink("hallE", {2.8f, 0, -1.2f}, "ledger", {3.2f, 0, -3.3f});
        tLink("hallE", {2.8f, 0, -1.2f}, "archE", {3.4f, 0, -2.0f});
        tLink("archE", {3.4f, 0, -2.0f}, "dorm", {4.8f, 0, -2.0f});
        tLink("dorm", {4.8f, 0, -2.0f}, "bed7", {7.5f, 0, 3.3f});
        tLink("hall", {0, 0, 0}, "lampDoorS", {0, 0, -4.0f});
        tLink("lampDoorS", {0, 0, -4.0f}, "lampIn", {0, 0, -6.7f});
        tLink("hall", {0, 0, 0}, "archW", {-3.2f, 0, -3.5f});
        tLink("lampDoorS", {0, 0, -4.0f}, "archW", {-3.2f, 0, -3.5f});
        tLink("rowA", {-2.6f, 0, -1.5f}, "archW", {-3.2f, 0, -3.5f});
        tLink("archW", {-3.2f, 0, -3.5f}, "kitchenE", {-4.8f, 0, -3.5f});
        tLink("kitchenE", {-4.8f, 0, -3.5f}, "kitchen", {-7.9f, 0, -3.6f});
        tLink("kitchen", {-7.9f, 0, -3.6f}, "tallowSpot", {-8.0f, 0, -3.0f});
        tLink("tallowSpot", {-8.0f, 0, -3.0f}, "kitchenS", {-8.2f, 0, -0.6f});
        tLink("kitchenS", {-8.2f, 0, -0.6f}, "pantryN", {-8.5f, 0, 0.3f});
        tLink("pantryN", {-8.5f, 0, 0.3f}, "pantry", {-8.6f, 0, 1.9f});
        tLink("pantry", {-8.6f, 0, 1.9f}, "hatchN", {-8.5f, 0, 2.45f});
        tLink("pantry", {-8.6f, 0, 1.9f}, "pantryE", {-7.5f, 0, 2.3f});
        tLink("pantryE", {-7.5f, 0, 2.3f}, "hatchE", {-7.5f, 0, 3.5f});
        tLink("hatchE", {-7.5f, 0, 3.5f}, "cask", {-8.6f, 0, 4.4f});
        tLink("cArrive", {-11.0f, c, -2.0f}, "cWest", {-10.9f, c, 0.2f});
        tLink("cWest", {-10.9f, c, 0.2f}, "cSnuff", {-9.2f, c, -0.1f});
        tLink("cSnuff", {-9.2f, c, -0.1f}, "cChair7", {-9.6f, c, 1.15f});
    }

    // Count the voice files the dialogue data expects (script.md section 8 lists the ones not yet recorded).
    void auditVoices() {
        int present = 0;
        std::string missing;
        auto check = [&](const std::string& id, size_t lines) {
            for (size_t i = 1; i <= lines; ++i) {
                std::string v = id + "_" + std::to_string(i);
                if (voiceExists(v)) ++present;
                else if (missing.find(v) == std::string::npos) missing += " " + v;
            }
        };
        for (NpcDef* npc : {&m_wickDef, &m_tallowDef, &m_snuffDef}) {
            for (auto& n : npc->talk) check(n.id, n.lines.size());
            for (auto& r : npc->show) check(r.node.id, r.node.lines.size());
            check(npc->fallbackId, 1);
        }
        check("F_END", 3);
        SD_INFO("selftest: voice lines present {}, not recorded yet:{}", present, missing.empty() ? " none" : missing);
    }

    void tEnterHouse() {
        T(0.1f, "walk up to the porch", [this] { m_walkPath = {vec3(0, 0, 10.2f)}; }, [this] { return m_walkPath.empty(); }, 20.0f);
        tLook({0.0f, 1.5f, 5.0f});
        tShot("00_porch");
        tAt("causeway16");
        tGo("porch");
        tUse("front_door", "");
        tGo("hallS"); // straight in, while the door is still swinging
        tWait(2.0f);
        tExpect("entered", 1);
        tExpect("door_barred", 1);
        tCheck("the front door shut behind you", [this] { return !m_frontDoorOpen && std::abs(m_frontDoor.yaw) < 0.01f; });
    }
    void tKnockBack() {
        tGo("hatchN");
        tUse("hatch", "");
        tWait(0.3f);
        tUse("hatch", "");
        tWait(0.3f);
        tUse("hatch", "");
        tWait(4.5f);
        tExpect("seq", 1);
    }
    void tDescend() {
        tGo("hatchE");
        tUse("hatch", "");
        tWait(1.8f);
        tExpectArea("cellar");
        tAt("cArrive");
    }
    void tClimb() {
        tGo("cArrive");
        tUse("ladder_up", "");
        tWait(1.8f);
        tExpectArea("pantry");
        tAt("hatchE");
    }

    void buildSelftest() {
        buildTestMap();
        auditVoices();
        m_testNode = "causeway";
        if (g_options.path == 'A') buildSelftestA();
        else buildSelftestB();
    }

    // The true ending: all eleven steps, in order.
    // QA: at one seq, use every interactable with empty hands and with each held item (skipping the
    // correct step, the hatch, the ladder, the front door and the Lamp door), then check that seq did
    // not move and the inventory is sane. The scripted run then carries on to the ending.
    void qaMatrix(int seq) {
        m_qaMatrixAdded = true;
        static const std::map<int, std::vector<std::pair<std::string, std::string>>> correct = {
            {1, {{"bed7_blanket", ""}}}, {2, {{"ledger", "charcoal"}}}, {3, {{"cask_black", "*"}}}, {4, {{"lamp", "lantern_dark"}}},
            {5, {{"bell_rope", "*"}}}, {6, {{"snuff", "*"}}}, {7, {{"row_1", "snuff_tag"}}}, {8, {{"row_slot_7", "lantern_lit"}}},
            {9, {{"snuff", "snuff_lantern"}}}, {10, {{"chair_7", "*"}}}};
        T(0.1f, "qa matrix", [seq] { SD_INFO("qa: out-of-order matrix at seq {}", seq); });
        std::vector<std::string> ids;
        for (auto& it : m_interactables)
            if (it->id != "hatch" && it->id != "ladder_up" && it->id != "front_door" && it->id != "lamp_door") ids.push_back(it->id);
        for (const auto& id : ids)
            for (int slot = -1; slot < 4; ++slot)
                T(0.15f, "qa " + id, [this, seq, id, slot] {
                    std::string item = slot < 0 ? std::string() : m_state.slots[slot];
                    if (slot >= 0 && item.empty()) return;
                    if (m_state.seq() != seq) return;
                    auto c = correct.find(seq);
                    if (c != correct.end())
                        for (auto& [cid, citem] : c->second)
                            if (cid == id && (citem == "*" || citem == item)) return;
                    // Chores the scripted run does itself later (keeps the script's own checks valid).
                    if (id == "clock" || ((id == "drum_pale" || id == "lamp") && item.rfind("can_", 0) == 0)) return;
                    Interactable* it = findInteractable(id);
                    if (!it) return;
                    m_state.selected = slot;
                    interact(*it);
                    skipUi();
                });
        T(5.0f, "qa matrix check", [this, seq] {
            skipUi();
            if (m_state.seq() != seq) fail("qa: seq moved to " + std::to_string(m_state.seq()) + " during the matrix at seq " + std::to_string(seq));
            std::vector<std::string> seen;
            for (auto& sl : m_state.slots) {
                if (sl.empty()) continue;
                if (std::find(seen.begin(), seen.end(), sl) != seen.end()) fail("qa: duplicate item " + sl);
                seen.push_back(sl);
            }
            std::string inv;
            for (auto& sl : m_state.slots) inv += (sl.empty() ? std::string("-") : sl) + " ";
            SD_INFO("qa: matrix at seq {} done, holding {}", seq, inv);
            m_state.selected = -1;
        });
    }

    void buildSelftestB() {
        tWait(2.0f);
        tShot("01_causeway");
        tEnterHouse();
        if (g_options.qaSeq == 0) qaMatrix(0);
        tLook({0.9f, 1.3f, -3.0f});
        tShot("02_hall");

        // Wick gives the can and the three instructions.
        tGo("wickSpot");
        tUse("wick", "", true);
        tWait(1.5f);
        tShot("03_wick");
        tSkip();
        tExpectItem("can_empty");
        tExpect("met_wick", 1);

        tGo("kitchenE");
        tLook({-9.4f, 0.9f, -2.8f});
        tShot("04_kitchen");
        tGo("tallowSpot");
        tUse("tallow", "", true);
        tWait(1.5f);
        tShot("04_tallow");
        tSkip();
        tExpect("met_tallow", 1);
        tGo("kitchenS");
        tLook({-9.3f, 1.0f, -3.0f});
        tShot("04_tallow_side");

        // Step 1: answer the knock.
        tKnockBack();
        // Step 2: the seventh bed.
        tGo("dorm");
        tLook({9.0f, 0.4f, 1.5f});
        tShot("05_dormitory");
        tGo("bed7");
        tUse("bed7_blanket", "");
        tWait(1.2f);
        tShot("05_bed7");
        tUse("bed7_blanket", "");
        tExpect("seq", 2);
        tExpectItem("lantern_unlit");
        // Wrong order: an unlit lantern will not fill, and the ledger only describes it.
        tGo("ledger");
        tUse("ledger", "lantern_unlit");
        tExpect("seq", 2);
        // Step 3: Tallow gives charcoal for the blank tag; the ledger writes the name.
        tGo("tallowSpot");
        tUse("tallow", "");
        tUse("tallow", "lantern_unlit");
        tExpectItem("charcoal");
        tGo("ledger");
        tUse("ledger", "charcoal", true);
        tWait(1.9f);
        tShot("06_ledger");
        tSkip();
        tWait(0.3f);
        tExpect("seq", 3);
        tExpectItem("lantern_named");
        tExpectItem("charcoal", false);
        // Chore on the way: fill the can. Wrong order: pale oil in the lantern.
        tGo("pantry");
        tUse("drum_pale", "can_empty");
        tExpectItem("can_full");
        tUse("drum_pale", "lantern_named");
        tExpectItem("lantern_pale");
        // Step 4: the black cask takes the pale lantern and fixes it.
        tGo("pantryE");
        tLook({-9.3f, 0.5f, 3.4f});
        tShot("07_pantry");
        tGo("cask");
        tUse("cask_black", "lantern_pale");
        tWait(2.6f);
        tExpect("seq", 4);
        tExpectItem("lantern_dark");
        // Step 5: light it from the Lamp, which must be fed first.
        tGo("lampDoorS");
        tUse("lamp_door", "");
        tWait(1.3f);
        tGo("lampIn");
        tUse("lamp", "lantern_dark");
        tWait(1.3f);
        tExpect("seq", 4);
        tExpectItem("lantern_dark");
        tUse("lamp", "can_full");
        tExpect("lamp_fed", 1);
        tExpectItem("can_full", false);
        tWait(2.2f);
        tUse("lamp", "lantern_dark");
        tWait(1.2f);
        tExpect("seq", 5);
        tExpectItem("lantern_lit");
        tWait(2.0f);
        T(0.1f, "step back", [this] { m_walkPath = {vec3(0, 0, -5.9f)}; }, [this] { return m_walkPath.empty(); }, 10.0f);
        tLook({0.0f, 2.3f, -8.0f});
        tShot("08_lamp");
        tAt("lampIn");
        // Wrong order: the Row holds six. The lantern slides back.
        tGo("rowB");
        tUse("row_slot_7", "lantern_lit");
        tWait(1.0f);
        tExpectItem("lantern_lit");
        tExpect("seq", 5);
        // Step 6: ring seven, carrying the light.
        tGo("bell");
        for (int i = 0; i < 7; ++i) tUse("bell_rope", "");
        tWait(3.4f);
        tExpect("seq", 6);
        // Step 7: down the hatch, to Snuff.
        tGo("hatchE");
        tWait(1.5f);
        tLook({-8.5f, 0.3f, 3.3f});
        tShot("09_hatch_open");
        tDescend();
        tWait(0.8f);
        tLook({-8.0f, kCellarY + 0.9f, 1.0f});
        tShot("10_cellar");
        tGo("cSnuff");
        tUse("snuff", "", true);
        tWait(1.6f);
        tShot("11_snuff");
        tSkip();
        tExpect("seq", 7);
        tExpectItem("snuff_tag");
        tClimb();
        // Step 8: take Snuff off the Row. Wick has moved to stand in front of it.
        tGo("rowA");
        tCheck("Wick stands in front of the Row", [this] { return m_wick.position.x < -2.5f; });
        tUse("row_1", "snuff_tag");
        tExpect("seq", 8);
        tExpectItem("snuff_lantern");
        tExpectItem("snuff_tag", false);
        // Wrong order: Snuff will not be relieved yet. Six, always six.
        tDescend();
        tGo("cSnuff");
        tUse("snuff", "snuff_lantern");
        tExpect("seq", 8);
        tExpectItem("snuff_lantern");
        tClimb();
        // Step 9: take your place.
        tGo("rowB");
        tUse("row_slot_7", "lantern_lit");
        tWait(1.5f);
        tExpect("seq", 9);
        tExpectItem("lantern_lit", false);
        tExpect("door_barred", 1);
        tGo("bell");
        tLook({-3.8f, 1.2f, 0.9f});
        tShot("12_row_seated");
        tUse("bell_rope", "");
        tGo("hallS");
        tUse("front_door", "");
        tExpect("rung_out", 0);
        // Step 10: relieve Snuff.
        tDescend();
        tGo("cSnuff");
        tUse("snuff", "snuff_lantern", true);
        tWait(1.6f);
        tShot("13_relieved");
        tSkip();
        tExpect("seq", 10);
        tWait(2.0f);
        tShot("14_snuff_leaving");
        tUntil("Snuff has left", [this] { return !m_lockMove; }, 14.0f);
        tExpectItem("snuff_lantern", false);
        tGo("cArrive");
        tUse("ladder_up", "");
        tWait(1.0f);
        tExpectArea("cellar");
        // Step 11: sit.
        tGo("cChair7");
        tWait(3.0f);
        tLook(chairPos(7) + vec3(0, 0.6f, 0));
        tShot("15_chair7");
        tUse("chair_7", "");
        tExpect("seq", 11);
        tWait(6.5f);
        tShot("16_endB_seated");
        tUntil("the last scene begins", [this] { return m_endScene; }, 20.0f);
        tWait(4.2f);
        tShot("17_endB_hall");
        tUntil("Flint speaks", [this] { return dialogueActive(); }, 30.0f);
        tCheck("the last lines are Wick's first lines", [this] {
            return m_dialogue.size() == 3 && m_dialogue[0].speaker == "FLINT" && m_dialogue[0].text == m_wickDef.talk[0].lines[0] &&
                   m_dialogue[1].text == m_wickDef.talk[0].lines[1] && m_dialogue[2].text == m_wickDef.talk[0].lines[2] &&
                   m_dialogue[0].voice == "F_END_1";
        });
        tWait(1.0f);
        tShot("18_endB_newcomer");
        tUntil("the end card", [this] { return m_cardSubA > 0.95f; }, 40.0f);
        tShot("19_endB_card");
        tUntil("ending B complete", [this] { return m_endDone && m_ending == 'B'; }, 20.0f);
    }

    // The surface ending: the three chores, ring out at six, leave by the causeway.
    void buildSelftestA() {
        tWait(1.0f);
        // Turn back before going in: the causeway brings you round again.
        T(0.1f, "walk into the fog", [this] { m_walkPath = {vec3(0, 0, 26.0f)}; },
          [this] {
              if (m_player.feet().z > 18.0f) return false;
              m_walkPath.clear();
              return true;
          },
          15.0f);
        tCheck("the causeway loops", [this] { return !m_ending && m_player.feet().z > 15.0f && m_player.feet().z < 18.5f; });
        tAt("causeway16");
        tEnterHouse();
        tGo("wickSpot");
        tUse("wick", "");
        tExpectItem("can_empty");
        // Chore: wind the clock. It runs from 5:40 to six.
        tGo("clockSpot");
        tUse("clock", "");
        tExpect("clock_wound", 1);
        // Too early: the bell is dead and the door is barred.
        tGo("bell");
        tUse("bell_rope", "");
        tExpect("rung_out", 0);
        tGo("hallS");
        tUse("front_door", "");
        tExpect("door_barred", 1);
        // Answer the knock on the way, so the ending carries its extra line.
        tKnockBack();
        // Chore: fill the Lamp.
        tGo("pantry");
        tUse("drum_pale", "can_empty");
        tExpectItem("can_full");
        tGo("lampDoorS");
        tUse("lamp_door", "");
        tWait(1.3f);
        tGo("lampIn");
        tUse("lamp", "can_full");
        tExpect("lamp_fed", 1);
        tWait(2.5f);
        T(0.1f, "step back", [this] { m_walkPath = {vec3(0, 0, -5.9f)}; }, [this] { return m_walkPath.empty(); }, 10.0f);
        tLook({0.0f, 2.3f, -8.0f});
        tShot("01_lamp_fed");
        tAt("lampIn");
        // Wait for six, then ring out.
        tGo("clockSpot");
        tUntil("the clock reaches six", [this] { return m_state.get("six_reached") == 1; }, 150.0f);
        tLook({3.64f, 1.45f, 0.5f});
        tShot("02_clock_six");
        tGo("bell");
        tUse("bell_rope", "");
        tWait(1.6f);
        tExpect("rung_out", 1);
        tExpect("door_barred", 0);
        tExpect("seq", 1);
        tGo("wickSpot");
        tUse("wick", "");
        tUse("wick", "", true);
        tCheck("Wick says the door is open", [this] { return dialogueActive() && m_dialogue[0].voice == "W_DAWN_1"; });
        tWait(1.2f);
        tShot("03_wick_dawn");
        tSkip();
        // Leave.
        tGo("hallS");
        tUse("front_door", "");
        tWait(1.4f);
        T(0.1f, "walk out", [this] { m_walkPath = {vec3(0, 0, 6.0f), vec3(0, 0, 10.6f)}; }, [this] { return m_walkPath.empty(); }, 20.0f);
        tExpectArea("porch");
        tWait(9.0f);
        tLook({0.0f, 1.7f, 5.0f});
        tShot("04_porch_dawn");
        tLook({0.0f, 1.5f, 30.0f});
        tWait(0.3f);
        tShot("05_causeway_dawn");
        T(0.1f, "walk down the causeway", [this] { m_walkPath = {vec3(0, 0, 26.0f)}; },
          [this] {
              if (m_ending != 'A') return false;
              m_walkPath.clear();
              return true;
          },
          20.0f);
        tWait(2.0f);
        tShot("06_endA_whiteout");
        tUntil("the ending lines", [this] { return m_cardText == "You did not look back." && m_cardTextA > 0.95f; }, 20.0f);
        tShot("07_endA_line");
        tUntil("the knocking line", [this] { return m_cardText.rfind("Something knocks", 0) == 0 && m_cardTextA > 0.95f; }, 30.0f);
        tShot("08_endA_knocks");
        tUntil("the title", [this] { return m_cardTitleA > 0.95f; }, 30.0f);
        tShot("09_endA_card");
        tUntil("ending A complete", [this] { return m_endDone && m_ending == 'A'; }, 20.0f);
    }

    bool m_qaMatrixAdded = false;
    std::vector<float> m_perfFrames, m_perfAll;
    std::chrono::steady_clock::time_point m_perfLast{}, m_perfWindow{};

    void perfTick() {
        auto now = std::chrono::steady_clock::now();
        if (m_perfLast.time_since_epoch().count() == 0) m_perfLast = m_perfWindow = now;
        float ms = std::chrono::duration<float, std::milli>(now - m_perfLast).count();
        m_perfLast = now;
        if (ms > 0.0f) m_perfFrames.push_back(ms), m_perfAll.push_back(ms);
        if (std::chrono::duration<float>(now - m_perfWindow).count() < 5.0f || m_perfFrames.empty()) return;
        m_perfWindow = now;
        auto stats = [](std::vector<float> f, const char* label, const std::string& area) {
            std::sort(f.begin(), f.end());
            double sum = 0;
            for (float v : f) sum += v;
            float avg = static_cast<float>(sum / f.size());
            float p99 = f[std::min(f.size() - 1, static_cast<size_t>(0.99 * f.size()))];
            size_t slow = 0;
            for (float v : f) slow += v > 16.7f;
            SD_INFO("perf {} [{}]: {:.1f} fps avg, p99 {:.2f} ms ({:.1f} fps), worst {:.2f} ms, {}/{} frames over 16.7 ms", label, area,
                    1000.0f / avg, p99, 1000.0f / p99, f.back(), slow, f.size());
        };
        stats(m_perfFrames, "window", m_area);
        stats(m_perfAll, "total", "all");
        m_perfFrames.clear();
    }

    void skipUi() {
        while (dialogueActive()) {
            m_dialogueShown = 1e6f;
            advanceDialogue();
        }
        closePanel();
    }

    // The walker: steer toward the next waypoint and hold W, through the real controller.
    void driveWalker() {
        Input& in = app().input();
        bool walk = false;
        while (!m_walkPath.empty()) {
            vec3 d = m_walkPath.front() - m_player.feet();
            d.y = 0.0f;
            if (glm::length(d) < 0.12f) {
                m_walkPath.erase(m_walkPath.begin());
                continue;
            }
            m_player.setYawPitch(yawToward(d), -0.05f);
            walk = true;
            break;
        }
        if (walk != m_walkKey) {
            in.onKey(SDL_SCANCODE_W, walk);
            m_walkKey = walk;
        }
    }
    void releaseTestKeys() {
        if (m_walkKey) app().input().onKey(SDL_SCANCODE_W, false);
        m_walkKey = false;
    }

    void finishSelftest() {
        if (m_testDone) return;
        m_testDone = true;
        m_walkPath.clear();
        if (m_testFailed) {
            vec3 f = m_player.feet();
            SD_ERROR("selftest FAILED (step {} of {}, seq {}, area {}, at {:.2f} {:.2f} {:.2f})", m_testIndex + 1, m_test.size(), m_state.seq(),
                     m_area, f.x, f.y, f.z);
            app().renderer().requestCapture(std::string("relief_") + (g_options.path == 'A' ? "a" : "b") + "_FAILED.png");
            g_exitCode = 1;
        } else {
            SD_INFO("selftest PASSED");
        }
        m_frameBreak = true;
        app().quit();
    }

    void runSelftest(float dt) {
        if (m_testDone) return;
        if (m_testIndex >= m_test.size()) return finishSelftest();
        TestStep& s = m_test[m_testIndex];
        m_testStepTime += dt;
        if (!m_testStarted) {
            if (m_testStepTime < s.wait) return;
            m_testStarted = true;
            m_testStepTime = 0.0f;
            if (s.fn) s.fn();
            if (m_testFailed) return finishSelftest();
        }
        if (s.until && !s.until()) {
            if (m_testStepTime > s.timeout) {
                fail("timed out: " + s.name);
                finishSelftest();
            }
            return;
        }
        ++m_testIndex;
        m_testStarted = false;
        m_testStepTime = 0.0f;
    }

    // ----- data ------------------------------------------------------------------------

    MeshRef m_cube, m_sphere;
    std::mt19937 m_rng;
    GameState m_state;
    FirstPersonController m_player;
    Tweens m_tw; // engine tweens on the game's own clock (pausable; the self tests run it fast)
    // Custom (callback) tweens have no target to replace by, so these keep their ids.
    TweenId m_frontDoorTween = kNullTween, m_frontDoorTimer = kNullTween, m_hatchTween = kNullTween, m_lampTween = kNullTween;

    std::vector<std::unique_ptr<Interactable>> m_interactables;
    std::vector<Area> m_areas;
    std::string m_area;
    Interactable* m_hover = nullptr;
    std::unordered_map<std::string, ModelRef> m_models;
    std::unordered_map<std::string, SoundRef> m_sounds;
    std::unordered_map<std::string, SoundRef> m_voices;
    std::string m_musicId, m_ambienceId;
    int m_lightCount = 0;
    int m_kitPieces = 0; // room-kit model instances (walls, floors, frames)

    // Player and camera
    Mode m_mode = Mode::Play;
    bool m_lockMove = false;
    float m_stepDistance = 0.0f;
    int m_skipLook = 0;
    bool m_camBlend = false;
    vec3 m_camPos{0.0f};
    quat m_camRot{1, 0, 0, 0};
    float m_seatBaseYaw = 0.0f, m_seatYaw = 0.0f, m_seatPitch = 0.0f;

    // UI
    std::vector<DialogueLine> m_dialogue;
    size_t m_dialogueIndex = 0;
    float m_dialogueShown = 0.0f;
    std::function<void()> m_dialogueDone;
    std::function<void(size_t)> m_dialogueOnLine;
    bool m_dialogueAuto = false, m_lineVoiced = false;
    float m_lineTime = 0.0f, m_lineVoiceLength = 0.0f;
    VoiceId m_lineVoiceId = kNoVoice;
    bool m_panelOpen = false;
    std::function<std::vector<std::string>()> m_panel;
    std::string m_lookText;
    float m_lookTimer = 0.0f, m_invTimer = 0.0f, m_flash = 0.0f, m_fade = 0.0f, m_titleTimer = 0.0f;
    float m_white = 0.0f;
    vec3 m_whiteColor{1.0f};
    bool m_paused = false, m_showFlags = false;

    // Endings
    char m_ending = 0; // 'A' or 'B' once one has begun
    bool m_endScene = false, m_endDone = false, m_card = false;
    std::string m_cardText, m_cardTitle, m_cardSub;
    float m_cardTextA = 0.0f, m_cardTitleA = 0.0f, m_cardSubA = 0.0f;

    // World entities
    const vec3 m_cellarCentre{-8.0f, kCellarY, 1.0f};
    Rig m_wick, m_tallow, m_snuff, m_newcomer;
    Rig m_frontDoor, m_lampDoor, m_hatchLid, m_caskLid, m_hourHand, m_minuteHand;
    NpcDef m_wickDef, m_tallowDef, m_snuffDef, m_flintDef;
    Entity m_wickLight = kNullEntity, m_tallowLight = kNullEntity, m_snuffLight = kNullEntity, m_newcomerLight = kNullEntity;
    Entity m_wickTalk = kNullEntity, m_wickSolid = kNullEntity;
    Entity m_frontDoorSolid = kNullEntity, m_lampDoorSolid = kNullEntity, m_doorBar = kNullEntity, m_coat7 = kNullEntity;
    bool m_frontDoorOpen = false, m_frontDoorMoving = false, m_lampDoorOpen = false, m_lampDoorMoving = false;
    Entity m_hatchOpening = kNullEntity, m_hatchLidSolid = kNullEntity;
    bool m_hatchOpen = false;
    std::array<Entity, 7> m_rowBody{}, m_rowFlame{};
    Entity m_rowGlowB = kNullEntity;
    bool m_rowBusy = false, m_bellBusy = false, m_wickMovePending = false;
    Entity m_caskTally7 = kNullEntity;
    Entity m_bed7Mattress = kNullEntity, m_bed7Pillow = kNullEntity, m_bed7Blanket = kNullEntity, m_bed7Lump = kNullEntity,
           m_bed7Lantern = kNullEntity;
    Entity m_dormLight = kNullEntity, m_lampLight = kNullEntity, m_lampSphere = kNullEntity, m_canOnPlinth = kNullEntity;
    Entity m_carriedLight = kNullEntity, m_chair7Light = kNullEntity;
    std::vector<Entity> m_windows;

    // Timers and state
    float m_time = 0.0f;
    float m_dipTimer = 0.0f;
    float m_knockTimer = 14.0f; // the first knock comes soon after you step in
    float m_clockTimer = 0.0f, m_tickTimer = 0.0f, m_bubbleTimer = 6.0f, m_breathTimer = 5.0f;
    bool m_tickAlt = false;
    float m_lastHatchHit = -100.0f, m_lastBellPull = -100.0f;
    float m_ledgerWriteTime = 0.0f;
    float m_hallFogEnd = 26.0f;
    float m_dawn = 0.0f; // 0 dusk .. 1 dawn, after ring-out
    float m_stirPhase = 0.0f, m_tallowArmLift = 0.0f;

    // Self test
    std::vector<TestStep> m_test;
    std::map<std::string, TestNode> m_nodes;
    std::string m_testNode;
    std::vector<vec3> m_walkPath;
    bool m_walkKey = false;
    size_t m_testIndex = 0;
    float m_testStepTime = 0.0f;
    bool m_testStarted = false, m_testFailed = false, m_testDone = false, m_frameBreak = false;
};

// ---------------------------------------------------------------------------
// The title screen: a light far out on the flat, the name, and a prompt.
// ---------------------------------------------------------------------------

class TitleScene : public Scene {
public:
    void onEnter() override {
        auto& r = app().renderer();
        MeshRef cube = r.createMesh(primitives::cube());
        MeshRef sphere = r.createMesh(primitives::sphere(0.5f, 24, 12));

        camera.fovY = math::radians(60.0f);
        camera.position = {0.0f, 1.6f, 0.0f};
        camera.rotation = math::fromYawPitch(0.0f, -0.02f);
        environment.clearColor = rgb(0x0B0C10);
        environment.ambient = rgb(0x101218);
        environment.fog = true;
        environment.fogColor = rgb(0x14161C);
        environment.fogStart = 2.0f;
        environment.fogEnd = 40.0f;
        environment.fogLightScattering = 0.5f;
        environment.post.exposureTarget = 0.08f;
        environment.post.maxExposure = 1.0f;
        environment.post.vignette = 0.55f;
        environment.post.filmGrain = 0.05f;
        environment.post.shadowTint = vec3(-0.01f, 0.0f, 0.025f);

        // The flat and the causeway, running out to the house's one light.
        auto box = [&](vec3 c, vec3 size, unsigned hex) {
            Entity e = world().create(Transform{c, quat(1, 0, 0, 0), size});
            world().add<MeshRenderer>(e, cube, Material{rgba(hex)});
        };
        box({0, -0.1f, -40.0f}, {200.0f, 0.2f, 100.0f}, 0x1A1C20);
        box({0, 0.0f, -20.0f}, {2.0f, 0.2f, 40.0f}, 0x2A2C30);
        Entity lamp = world().create(Transform{{1.6f, 1.9f, -18.0f}, quat(1, 0, 0, 0), vec3(0.22f)});
        Material flame{rgba(0xFFC47A), rgb(0xFFC47A)};
        flame.emissiveIntensity = 14.0f;
        flame.castShadows = false; // the light sits inside it
        world().add<MeshRenderer>(lamp, sphere, flame);
        world().add<PointLightComponent>(lamp, PointLightComponent{rgb(0xFFC47A), 8.0f, 14.0f});
        world().get<PointLightComponent>(lamp).volumetric = 1.0f;

        app().window().setRelativeMouse(false);
        app().audio().playMusic(app().audio().load("sounds/mus_dusk.wav"), 0.8f, 4.0f);
        app().audio().playAmbience(app().audio().load("sounds/amb_wind.wav"), 0.4f, 4.0f);

        // After an ending, Wick has one more thing to say (script 2.1, W_TITLE).
        std::error_code ec;
        if (g_finishedOnce && std::filesystem::exists(assets::path("voice/W_TITLE_1.wav"), ec)) {
            m_lineText = "There was one before you called Flint. Thorough.";
            m_line = app().audio().load("voice/W_TITLE_1.wav");
        }
    }

    void update(float dt) override {
        m_t += std::min(dt, 0.1f);
        Input& in = app().input();
        if (m_line && !m_lineStarted && m_t > 4.0f) {
            m_lineStarted = true;
            m_lineVoice = app().audio().play(m_line, 1.0f);
        }
        if (g_options.captureTitle) {
            if (m_t > 6.5f && !m_captured) {
                app().renderer().requestCapture("relief_title.png");
                m_captured = true;
            } else if (m_captured && m_t > 7.0f) {
                app().quit();
            }
            return;
        }
        if (in.pressed(SDL_SCANCODE_ESCAPE)) return app().quit();
        if (m_leaving < 0.0f && m_t > 1.0f && (in.pressed(SDL_SCANCODE_E) || in.pressed(MouseButton::Left))) m_leaving = 0.0f;
        if (m_leaving >= 0.0f) {
            m_leaving += dt;
            if (m_leaving > 1.2f) {
                if (m_lineVoice != kNoVoice) app().audio().stop(m_lineVoice);
                g_titleMusicOn = true;
                app().setScene(std::make_unique<ReliefScene>());
            }
        }
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);
        float ui = std::max(1.0f, h / 720.0f);
        auto fade = [this](float start, float len) { return math::saturate((m_t - start) / len); };
        ov.fullscreenFade({0, 0, 0, 1.0f - fade(0.0f, 3.5f)});
        ov.textCentered({w * 0.5f, h * 0.3f}, "RELIEF", TextStyle{{0.85f, 0.8f, 0.7f, 0.92f * fade(1.0f, 3.0f)}, 8.0f * ui, TextAlign::Center});
        ov.textCentered({w * 0.5f, h * 0.3f + 58.0f * ui}, "Sallow Reach Wayhouse. Relief keeper, one night.",
                        TextStyle{{0.7f, 0.66f, 0.58f, 0.45f * fade(2.5f, 3.0f)}, 1.8f * ui, TextAlign::Center});
        if (!m_lineText.empty() && m_t > 4.0f)
            ov.textCentered({w * 0.5f, h * 0.62f}, m_lineText,
                            TextStyle{{1.0f, 0.88f, 0.69f, 0.6f * fade(4.0f, 1.5f) * (1.0f - fade(11.0f, 2.0f))}, 2.0f * ui, TextAlign::Center});
        float pulse = 0.55f + 0.45f * std::sin(m_t * 2.2f);
        ov.textCentered({w * 0.5f, h * 0.85f}, "Press E or click to begin",
                        TextStyle{{0.85f, 0.83f, 0.78f, 0.5f * pulse * fade(4.5f, 1.5f)}, 1.8f * ui, TextAlign::Center});
        ov.textCentered({w * 0.5f, h * 0.85f + 26.0f * ui}, "Esc quits", TextStyle{{0.7f, 0.68f, 0.64f, 0.22f * fade(4.5f, 1.5f)}, 1.4f * ui, TextAlign::Center});
        if (m_leaving >= 0.0f) ov.fullscreenFade({0, 0, 0, math::saturate(m_leaving / 1.1f)});
    }

private:
    float m_t = 0.0f, m_leaving = -1.0f;
    bool m_captured = false, m_lineStarted = false;
    SoundRef m_line;
    std::string m_lineText;
    VoiceId m_lineVoice = kNoVoice;
};

std::unique_ptr<Scene> makeTitleScene() { return std::make_unique<TitleScene>(); }

} // namespace

int main(int argc, char** argv) {
    bool speedGiven = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--selftest") || !std::strcmp(argv[i], "--selftest-b")) g_options.selftest = true, g_options.path = 'B';
        else if (!std::strcmp(argv[i], "--perf")) g_options.perf = true;
        else if (!std::strcmp(argv[i], "--qa-ooo") && i + 1 < argc) g_options.selftest = true, g_options.qaSeq = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--selftest-a")) g_options.selftest = true, g_options.path = 'A';
        else if (!std::strcmp(argv[i], "--capture-title")) g_options.captureTitle = true;
        else if (!std::strcmp(argv[i], "--speed") && i + 1 < argc) g_options.speed = std::clamp(std::atoi(argv[++i]), 1, 16), speedGiven = true;
    }
    if (g_options.selftest && !speedGiven) g_options.speed = 4; // the script plays faster than real time
    if (!g_options.selftest) g_options.speed = 1;

    AppConfig config;
    config.window.title = "RELIEF";
    for (int i = 1; i + 1 < argc; ++i)
        if (!std::strcmp(argv[i], "--size")) std::sscanf(argv[i + 1], "%dx%d", &config.window.width, &config.window.height); // QA: e.g. --size 3440x1440
    Application app(config, argc, argv);
    app.setDebugOverlayVisible(false);
    // Self tests go straight to play; everyone else starts at the title screen.
    if (g_options.selftest) app.setScene(std::make_unique<ReliefScene>());
    else app.setScene(makeTitleScene());
    int result = app.run();
    return g_exitCode ? g_exitCode : result;
}
