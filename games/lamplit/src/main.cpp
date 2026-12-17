// LAMPLIT: an idle game about lighting a harbour town at night.
//
// The C++ side is small on purpose: it builds the harbour diorama out of primitives, moves
// the camera, styles the UI and hosts one entity ("Game") whose Luau script
// (assets/scripts/game.luau) runs the whole game: economy, UI, saving, offline progress.
//
// Script <-> C++ wiring (until the engine has e:addLight / onQuit / app exit codes for scripts):
//   C++ -> script   save globals written in onEnter, read once by the script's start():
//                     lamplit.mode     "play" | "selftest" | "debug"
//                     lamplit.debug    debug state name (--debug-state early|mid|late|away)
//                     lamplit.hasSave  a quicksave exists (no save.exists in Luau yet)
//   loading         only the slot's *globals* are read (readSlotGlobals), never its world
//                   snapshot: the script keeps its whole state in the string global
//                   "lamplit.state" (written in onSave). At start, and again when the
//                   script sets lamplit.request = "reload" (then Game.onSlotLoaded runs).
//                     lamplit.balance  the text of assets/data/balance.json (no data.load yet)
//   script -> C++   save globals the scene polls every frame:
//                     lamplit.owned.<1..8>  owned count of each generator tier -> lamps lit
//                     lamplit.dawns         Dawns called (sky ramps to pre-dawn and back)
//                     lamplit.strikes       matches struck (a flash on the quay)
//                     lamplit.exit          set to "pass" / "fail: why" to quit with 0 / 1
//   quit            Scene::onExit calls the script's onQuit(self) (scripts().callFunction)
//                   and writes the quicksave synchronously, so the game saves on close.
//
// Command line (plus the engine's --frames N, --capture FILE, --size WxH, --novsync):
//   --selftest            scripted run of the economy, prestige, save, reload, offline
//                         progress; exits 0 and prints "SELFTEST PASSED", or prints FAILED
//   --debug-state NAME    start from a canned state for screenshots: early, mid, late, away,
//                         dawn; "late/stats/sci" also opens a tab and sets the notation.
//                         Saves go to their own folder so the real save is untouched.
//   --perf                print UI and script timings at exit
#include <Standard.h>
#include <SDL3/SDL_main.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace sd;

namespace {

int g_exitCode = 0;

struct Options {
    bool selftest = false;
    bool perf = false; // --perf: print UI / script timings (ProfileStats) at exit
    std::string debugState;
};

// One light source in the diorama that switches on with a generator tier.
struct Lamp {
    int tier = 0;            // 1..8
    int slot = 0;            // order within the tier: slot k lights when k < lit(tier)
    Entity glow = entt::null; // emissive mesh (bulb, flame, window)
    Entity light = entt::null; // optional point light (we keep <= 15 enabled: Renderer::kMaxPointLights is 16)
    vec3 glowColor{1.0f};
    float glowIntensity = 8.0f;
    vec4 offColor{0.1f, 0.1f, 0.1f, 1.0f};
    float lightIntensity = 0.0f;
    float level = 0.0f;      // current 0..1 (fades)
    float flicker = 0.0f;    // 0 steady .. 1 flame
    float phase = 0.0f;
};

constexpr int kTiers = 8;

class LamplitScene : public Scene {
public:
    explicit LamplitScene(Options opt) : m_opt(std::move(opt)) {}

    void onEnter() override {
        name = "lamplit";
        setupTheme();
        setupEnvironment();
        loadBalance();
        buildDiorama();

        SaveSystem& saves = app().saves();
        saves.setGameVersion(1, 1);
        SaveGlobals& g = saves.globals();
        const bool debug = !m_opt.debugState.empty();
        if (m_opt.selftest || debug) saves.remove(SaveSystem::kQuickSlot); // own folder; start clean
        else readSlotGlobals(); // the script's start() finds "lamplit.state" there
        g.setString("lamplit.mode", m_opt.selftest ? "selftest" : debug ? "debug" : "play");
        g.setString("lamplit.debug", m_opt.debugState);
        g.setBool("lamplit.hasSave", saves.exists(SaveSystem::kQuickSlot));
        g.setString("lamplit.balance", m_balanceJson); // the script's data.load stand-in
        g.erase("lamplit.exit");
        g.erase("lamplit.request");

        // The game itself.
        m_game = world().create(Transform{}, "Game");
        world().add<Script>(m_game, Script{"scripts/game.luau"});
        // The selftest and the debug states fast-forward hours of play in one call; lift the
        // 0.1 s call budget for them (a script can't ask for more time itself).
        if (m_opt.selftest || debug) scripts().setCallBudget(10.0);
    }

    void onExit() override {
        if (m_opt.perf) {
            const ProfileStats& ps = ProfileStats::global();
            for (const char* scope : {"UI update", "UI layout", "UI draw", "Scripts update", "Scene render"}) {
                const ProfileStats::Entry e = ps.find(scope);
                std::printf("perf %-16s avg %6.3f ms  max %6.3f ms  calls/frame %u\n", scope, e.averageMs, e.maxMs, e.lastCalls);
            }
            std::fflush(stdout);
        }
        // Stand-in for the engine's script onQuit + save-on-quit: give the script its
        // onQuit, then save synchronously (deferred requests would never run now).
        if (m_opt.selftest || !hasScripts() || !scripts().hasInstance(m_game) || scripts().failed(m_game)) return;
        scripts().callFunction(m_game, "onQuit");
        if (SaveResult r = app().saves().save(SaveSystem::kQuickSlot, *this, "Lamplit"); !r)
            SD_WARN("Lamplit: save on quit failed: {}", r.error);
    }

    void update(float dt) override {
        m_time += dt;
        // The script asked to load the slot again (Saves.reload: the selftest, and the
        // stand-in for the contract's save.load(slot)).
        if (app().saves().globals().getString("lamplit.request") == "reload") {
            app().saves().globals().erase("lamplit.request");
            readSlotGlobals();
            scripts().callFunction(m_game, "onSlotLoaded");
        }
        updateCamera();
        updateLamps(dt);
        checkExit();
    }

private:
    // Loads only the globals of the save slot (the game's state is the string global
    // "lamplit.state"), not the world snapshot: the diorama is rebuilt by code, so saves
    // keep loading when it changes between versions. The session keys stay as they are.
    bool readSlotGlobals() {
        SaveSystem& saves = app().saves();
        if (!saves.exists(SaveSystem::kQuickSlot)) return false;
        SaveData data;
        if (SaveResult r = saves.read(SaveSystem::kQuickSlot, data); !r) {
            SD_WARN("Lamplit: can't read the save: {}", r.error);
            return false;
        }
        SaveGlobals& g = saves.globals();
        const std::string mode = g.getString("lamplit.mode"), debug = g.getString("lamplit.debug");
        g = data.globals;
        if (!mode.empty()) g.setString("lamplit.mode", mode);
        g.setString("lamplit.debug", debug);
        g.setString("lamplit.balance", m_balanceJson); // never the copy inside an old save
        saves.setPlayTime(data.meta.playTime);
        SD_INFO("Lamplit: loaded the game state from slot '{}'", SaveSystem::kQuickSlot);
        return true;
    }

    // ---------------------------------------------------------------- UI theme
    void setupTheme() {
        UiContext& ui = this->ui();
        ui.setReferenceResolution({1920, 1080}, 0.5f);
        UiTheme t = UiTheme::dark();
        const vec4 amber = color::hex(0xffb347, 1.0f);
        const vec4 navyPanel(0.035f, 0.055f, 0.10f, 0.90f);
        const vec4 text(0.96f, 0.92f, 0.84f, 1.0f);
        const vec4 dim(0.52f, 0.55f, 0.62f, 1.0f);
        t.accent = amber;
        t.focusRing = amber;
        for (UiVisual* v : {&t.panel.normal, &t.panel.hover, &t.panel.pressed, &t.panel.focused, &t.panel.disabled}) {
            v->background = navyPanel;
            v->border = vec4(1.0f, 0.75f, 0.4f, 0.10f);
            v->text = text;
        }
        t.panel.radius = 14.0f;
        for (UiVisual* v : {&t.label.normal, &t.label.hover, &t.label.pressed, &t.label.focused}) v->text = text;

        UiStyle& b = t.button;
        b.normal.background = color::hex(0x1c2a44, 1.0f);
        b.normal.border = vec4(1.0f, 0.75f, 0.4f, 0.18f);
        b.normal.text = text;
        b.hover = b.normal;
        b.hover.background = color::hex(0x2a3d60, 1.0f);
        b.hover.border = vec4(amber.r, amber.g, amber.b, 0.7f);
        b.pressed = b.hover;
        b.pressed.background = color::hex(0x15203a, 1.0f);
        b.pressed.scale = 0.97f;
        b.focused = b.hover;
        b.focused.scale = 1.0f;
        b.focused.border = amber;
        b.disabled = b.normal;
        b.disabled.background = color::hex(0x121a2b, 0.85f);
        b.disabled.border = vec4(1.0f, 1.0f, 1.0f, 0.05f);
        b.disabled.text = dim;
        b.fontSize = 24.0f;
        b.radius = 10.0f;

        t.progress.normal.background = vec4(0.0f, 0.0f, 0.0f, 0.4f);
        t.progress.normal.border = vec4(1.0f, 0.75f, 0.4f, 0.12f);
        t.progress.normal.accent = amber;
        t.progress.hover = t.progress.pressed = t.progress.focused = t.progress.disabled = t.progress.normal;
        t.progress.radius = 5.0f;
        t.progress.fontSize = 16.0f;

        t.scroll.normal.background = vec4(0.0f);
        t.scroll.normal.accent = vec4(1.0f, 0.75f, 0.4f, 0.35f);
        t.scroll.hover = t.scroll.pressed = t.scroll.focused = t.scroll.disabled = t.scroll.normal;

        // Toggles: amber track when on (styles copy their accent at theme creation).
        for (UiVisual* v : {&t.toggle.normal, &t.toggle.hover, &t.toggle.pressed, &t.toggle.focused, &t.toggle.disabled}) {
            v->accent = amber;
            v->text = text;
            v->border = color::hex(0x2a3550, 1.0f);
        }
        t.toggle.disabled.text = dim;

        t.dropdown = b;
        t.dropdown.bold = false;
        t.tooltip.normal.background = color::hex(0x0a1020, 0.97f);
        t.tooltip.normal.border = vec4(amber.r, amber.g, amber.b, 0.4f);
        t.tooltip.hover = t.tooltip.normal;
        ui.setTheme(t);
    }

    // ---------------------------------------------------------------- environment
    void setupEnvironment() {
        environment.clearColor = color::hex(0x060a14);
        environment.ambient = color::hex(0x121a30);
        environment.ambientIntensity = 0.45f;
        environment.fog = true;
        environment.fogColor = color::hex(0x070c18);
        environment.fogStart = 12.0f;
        environment.fogEnd = 110.0f;
        environment.fogNoise = 0.55f;
        environment.fogNoiseScale = 0.12f;
        environment.fogAnisotropy = 0.7f;
        environment.fogLightScattering = 0.8f;
        environment.fogHeightFalloff = 0.12f;
        environment.fogHeight = 0.0f;
        environment.sun = true; // the moon
        environment.sunDirection = glm::normalize(vec3(-0.5f, -0.55f, -0.65f));
        environment.sunColor = color::hex(0x7f9cff);
        environment.sunIntensity = 0.5f;
        environment.sunVolumetric = 0.6f;
        PostProcess& pp = environment.post;
        pp.exposureTarget = 0.07f;
        pp.maxExposure = 0.5f; // don't let the eye adapt the night into dusk
        pp.vignette = 0.45f;
        pp.bloomIntensity = 0.12f;
        pp.filmGrain = 0.015f;
        pp.motionBlur = 0.0f;
        pp.chromaticAberration = 0.0f;
        pp.shadowTint = vec3(-0.01f, 0.0f, 0.03f);
        pp.highlightTint = vec3(0.03f, 0.01f, -0.02f);
    }

    // ---------------------------------------------------------------- diorama
    Entity box(const char* nm, vec3 center, vec3 size, const Material& m, quat rot = quat(1, 0, 0, 0)) {
        Entity e = world().create(Transform{center, rot, size}, nm);
        world().add<MeshRenderer>(e, m_cube, m);
        return e;
    }
    Entity ball(const std::string& nm, vec3 center, vec3 size, const Material& m) {
        Entity e = world().create(Transform{center, quat(1, 0, 0, 0), size}, nm);
        world().add<MeshRenderer>(e, m_sphere, m);
        return e;
    }
    static Material mat(unsigned rgb, float rough = 0.8f, float metal = 0.0f) {
        Material m;
        m.color = color::hex(rgb, 1.0f);
        m.roughness = rough;
        m.metallic = metal;
        return m;
    }

    // Adds a lamp of `tier`: an emissive glow mesh, plus a point light if `lightIntensity` > 0.
    Lamp& addLamp(int tier, const char* kind, Entity glow, vec3 glowColor, float glowIntensity, float flicker,
                  float lightIntensity = 0.0f, float radius = 8.0f, vec3 lightOffset = vec3(0.0f)) {
        Lamp l;
        l.tier = tier;
        l.slot = m_slotCount[tier]++;
        l.glow = glow;
        l.glowColor = glowColor;
        l.glowIntensity = glowIntensity;
        l.flicker = flicker;
        l.phase = static_cast<float>(m_lamps.size()) * 1.731f;
        char nm[64];
        std::snprintf(nm, sizeof(nm), "lamp_%s_%02d", kind, l.slot + 1);
        world().get<Name>(glow).value = nm;
        if (auto* mr = world().tryGet<MeshRenderer>(glow)) {
            l.offColor = mr->material.color;
            mr->material.castShadows = false;
        }
        if (lightIntensity > 0.0f) {
            const vec3 pos = world().get<Transform>(glow).position + lightOffset;
            std::snprintf(nm, sizeof(nm), "light_%s_%02d", kind, l.slot + 1);
            l.light = world().create(Transform{pos}, nm);
            PointLightComponent pl;
            pl.color = glowColor;
            pl.intensity = 0.0f;
            pl.radius = radius;
            pl.enabled = false;
            pl.castShadows = false;
            pl.volumetric = 1.0f;
            pl.sourceRadius = 0.05f;
            world().add<PointLightComponent>(l.light, pl);
            l.lightIntensity = lightIntensity;
        }
        m_lamps.push_back(l);
        return m_lamps.back();
    }

    void buildDiorama() {
        Renderer& r = app().renderer();
        // Built-in library meshes: saves restore MeshRenderers by mesh name.
        m_cube = r.meshes().get("cube");
        m_sphere = r.meshes().get("sphere");
        MeshRef plane = r.meshes().get("plane");

        const Material stone = mat(0x3b3f48, 0.85f);
        const Material darkStone = mat(0x23262d, 0.9f);
        const Material wood = mat(0x3a2a1e, 0.75f);
        const Material iron = mat(0x1b1d22, 0.5f, 0.8f);
        const Material roofM = mat(0x2a1e1e, 0.7f);
        const Material glassOff = mat(0x10151f, 0.25f);
        Material water = mat(0x081322, 0.08f);
        water.castShadows = false;

        // Water and land.
        {
            Entity e = world().create(Transform{{0, 0, 0}, quat(1, 0, 0, 0), vec3(200.0f, 1.0f, 200.0f)}, "Water");
            world().add<MeshRenderer>(e, plane, water);
        }
        box("Quay", {-2.0f, 0.25f, 0.5f}, {26.0f, 1.1f, 4.0f}, stone);
        box("Quay edge", {-2.0f, 0.82f, 2.45f}, {26.0f, 0.08f, 0.18f}, darkStone);
        box("Land", {-2.0f, 0.3f, -6.0f}, {25.0f, 1.2f, 9.0f}, darkStone);
        box("Hill", {-6.0f, 1.0f, -16.0f}, {34.0f, 4.0f, 12.0f}, mat(0x161a20, 0.95f), quat(vec3(math::radians(-8.0f), 0, 0)));
        // Pier with posts.
        box("Pier", {7.0f, 0.62f, 6.2f}, {1.8f, 0.16f, 8.4f}, wood);
        for (int i = 0; i < 4; ++i)
            for (float sx : {-0.8f, 0.8f}) box("Pier post", {7.0f + sx, 0.2f, 3.2f + i * 2.4f}, {0.2f, 1.2f, 0.2f}, wood);
        // Boats.
        box("Boat", {2.5f, 0.12f, 5.0f}, {2.6f, 0.35f, 1.0f}, mat(0x40261a, 0.7f), quat(vec3(0, math::radians(14.0f), 0)));
        box("Boat", {-6.0f, 0.12f, 6.5f}, {2.2f, 0.32f, 0.9f}, mat(0x23304a, 0.7f), quat(vec3(0, math::radians(-9.0f), 0)));

        // Houses with windows (Candle Shelf) and door lamps (Oil Lamp).
        const unsigned walls[] = {0x5a4a3c, 0x46505c, 0x5c4440, 0x4a5246, 0x584e3e, 0x3e4656, 0x56463e};
        const float heights[] = {2.6f, 3.3f, 2.4f, 3.0f, 2.8f, 3.5f, 2.5f};
        const vec3 candle = color::hex(0xffb050);
        const vec3 flame = color::hex(0xff9a3c);
        for (int i = 0; i < 7; ++i) {
            const float x = -12.0f + i * 2.75f, h = heights[i], z = -4.0f;
            box("House", {x, 0.9f + h * 0.5f, z}, {2.3f, h, 2.4f}, mat(walls[i], 0.9f));
            box("Roof", {x, 0.9f + h, z}, {2.5f, 1.75f, 1.75f}, roofM, quat(vec3(math::radians(45.0f), 0, 0)));
            box("Door", {x - 0.45f, 0.9f + 0.6f, z + 1.21f}, {0.55f, 1.2f, 0.04f}, wood);
            // Two windows each: upper floor and beside the door.
            const vec3 wins[2] = {{x + 0.5f, 0.9f + 0.9f, z + 1.215f}, {x, 0.9f + h - 0.7f, z + 1.215f}};
            for (int w = 0; w < 2; ++w) {
                Entity win = box("Window", wins[w], {0.5f, 0.55f, 0.03f}, glassOff);
                addLamp(2, "candle", win, candle, 3.5f, 0.25f, i == 3 && w == 0 ? 1.5f : 0.0f, 6.0f, vec3(0, 0, 0.8f));
            }
            Entity oil = ball("Oil lamp", {x - 0.05f, 0.9f + 1.55f, z + 1.4f}, vec3(0.16f), glassOff);
            box("Bracket", {x - 0.05f, 0.9f + 1.75f, z + 1.3f}, {0.04f, 0.04f, 0.25f}, iron);
            // Only two oil lamps carry a point light (light budget); the rest glow.
            const bool lit = i == 1 || i == 5;
            addLamp(3, "oil", oil, flame, 10.0f, 0.5f, lit ? 2.5f : 0.0f, 7.0f, vec3(0, 0, 0.3f));
        }

        // Match pots along the quay edge (one shared light).
        for (int i = 0; i < 8; ++i) {
            const float x = -12.5f + i * 3.1f;
            box("Pot", {x, 0.95f, 2.15f}, {0.28f, 0.22f, 0.28f}, mat(0x4a2f22, 0.9f));
            Entity f = ball("Match flame", {x, 1.12f, 2.15f}, vec3(0.1f, 0.16f, 0.1f), glassOff);
            addLamp(1, "match", f, flame, 14.0f, 0.9f, i == 3 ? 1.6f : 0.0f, 9.0f, vec3(0, 0.3f, 0.6f));
        }

        // Street lamps (each with a light) and the lantern row strung between them.
        const vec3 sodium = color::hex(0xffc070);
        std::vector<vec3> heads;
        for (int i = 0; i < 8; ++i) {
            const float x = -13.2f + i * 3.1f + 1.55f;
            box("Lamp post", {x, 0.8f + 1.5f, 1.6f}, {0.12f, 3.0f, 0.12f}, iron);
            box("Lamp cap", {x, 0.8f + 3.15f, 1.6f}, {0.42f, 0.08f, 0.42f}, iron);
            Entity bulb = box("Lamp head", {x, 0.8f + 2.95f, 1.6f}, {0.28f, 0.3f, 0.28f}, glassOff);
            // Every other post carries a real light (budget); all of them glow.
            addLamp(4, "street", bulb, sodium, 12.0f, 0.03f, i % 2 == 0 ? 3.6f : 0.0f, 10.0f, vec3(0, -0.4f, 0.4f));
            heads.push_back({x, 0.8f + 3.15f, 1.6f});
        }
        const vec3 lanternColors[] = {color::hex(0xff7a50), color::hex(0xffcf6a), color::hex(0xff9e5e)};
        int li = 0;
        for (size_t i = 0; i + 1 < heads.size(); ++i) {
            for (int k = 1; k <= 2; ++k) {
                const float t = static_cast<float>(k) / 3.0f;
                vec3 p = glm::mix(heads[i], heads[i + 1], t);
                p.y -= 0.45f * std::sin(t * math::kPi); // sagging string
                Entity lan = ball("Lantern", p, vec3(0.2f, 0.26f, 0.2f), glassOff);
                const bool hasLight = li == 4 || li == 9;
                addLamp(5, "lantern", lan, lanternColors[li % 3], 9.0f, 0.15f, hasLight ? 2.0f : 0.0f, 8.0f);
                ++li;
            }
        }

        // Beacon at the end of the pier.
        box("Beacon stand", {7.0f, 1.4f, 10.0f}, {0.25f, 1.5f, 0.25f}, iron);
        box("Beacon basket", {7.0f, 2.25f, 10.0f}, {0.6f, 0.3f, 0.6f}, iron);
        Entity fire = ball("Beacon fire", {7.0f, 2.6f, 10.0f}, vec3(0.55f, 0.7f, 0.55f), glassOff);
        addLamp(6, "beacon", fire, color::hex(0xff7a2a), 18.0f, 0.8f, 9.0f, 16.0f, vec3(0, 0.4f, 0));

        // Lighthouse on a rock, with a turning beam (spot light).
        const vec3 lh{-15.0f, 0.0f, -6.0f};
        ball("Rock", lh + vec3(0, 0.2f, 0), vec3(6.0f, 3.0f, 6.5f), mat(0x1e2228, 0.95f));
        ball("Rock", lh + vec3(1.8f, 0.0f, 3.2f), vec3(3.0f, 1.4f, 2.6f), mat(0x252930, 0.95f));
        const unsigned stripes[] = {0xc9c4ba, 0x8a2d2a, 0xc9c4ba, 0x8a2d2a, 0xc9c4ba};
        for (int i = 0; i < 5; ++i) {
            const float w = 1.7f - i * 0.17f;
            box("Lighthouse", lh + vec3(0, 1.6f + i * 1.15f, 0), {w, 1.15f, w}, mat(stripes[i], 0.7f));
        }
        box("Gallery", lh + vec3(0, 7.25f, 0), {1.5f, 0.12f, 1.5f}, iron);
        Entity lens = box("Lens", lh + vec3(0, 7.75f, 0), {0.8f, 0.85f, 0.8f}, glassOff);
        box("Lantern roof", lh + vec3(0, 8.3f, 0), {1.0f, 0.25f, 1.0f}, iron);
        Lamp& lighthouse = addLamp(7, "lighthouse", lens, color::hex(0xfff0c8), 22.0f, 0.0f, 40.0f, 60.0f);
        {
            PointLightComponent& pl = world().get<PointLightComponent>(lighthouse.light);
            pl.spotAngle = 22.0f;
            pl.spotSoftness = 0.5f;
            pl.volumetric = 2.5f;
            m_beam = lighthouse.light;
        }

        // The flash of a struck match (Strike button), at the middle of the quay.
        {
            m_flash = world().create(Transform{{-1.5f, 1.4f, 2.4f}}, "light_strike");
            PointLightComponent pl;
            pl.color = color::hex(0xffb060);
            pl.intensity = 0.0f;
            pl.radius = 7.0f;
            pl.enabled = false;
            pl.castShadows = false;
            world().add<PointLightComponent>(m_flash, pl);
        }

        // Star Kiln on the hill, and the stars it fires into the sky.
        box("Kiln", {-9.0f, 4.0f, -15.0f}, {2.2f, 2.0f, 2.2f}, mat(0x3a2f2a, 0.9f));
        box("Kiln chimney", {-8.4f, 5.6f, -15.0f}, {0.5f, 1.6f, 0.5f}, mat(0x302624, 0.9f));
        Entity mouth = box("Kiln mouth", {-9.0f, 3.7f, -13.88f}, {0.9f, 0.8f, 0.05f}, glassOff);
        addLamp(8, "kiln", mouth, color::hex(0xffd8a0), 20.0f, 0.3f, 6.0f, 14.0f, vec3(0, 0.3f, 1.2f));
        u32 seed = 12345u;
        auto rnd = [&seed] {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24);
        };
        for (int i = 0; i < 40; ++i) {
            const vec3 p{-60.0f + rnd() * 120.0f, 18.0f + rnd() * 30.0f, -70.0f - rnd() * 10.0f};
            Material sm = glassOff;
            sm.unlit = true;
            sm.color = vec4(0.03f, 0.04f, 0.07f, 1.0f);
            Entity s = ball("Star", p, vec3(0.25f + rnd() * 0.25f), sm);
            addLamp(8, "star", s, glm::mix(color::hex(0xfff2d0), color::hex(0xb8ccff), rnd()), 30.0f, 0.1f);
        }
    }

    // ---------------------------------------------------------------- per frame
    void updateCamera() {
        // A slow drift around the harbour with a gentle bob, framed so the diorama sits left
        // of the game's right-hand panel.
        const float yaw = math::radians(-8.0f + 9.0f * std::sin(m_time * 0.045f));
        const float bob = 0.25f * std::sin(m_time * 0.31f);
        const vec3 pivot{-3.0f, 2.0f, -1.0f};
        const float dist = 31.0f;
        camera.position = pivot + vec3(std::sin(yaw) * dist, 9.0f + bob, std::cos(yaw) * dist);
        camera.fovY = math::radians(50.0f);
        camera.lookAt(pivot + vec3(0.0f, 0.0f, 0.0f));
        // Shift the view so the harbour appears in the left ~60 % of the screen.
        const vec3 shift = camera.right() * 9.0f;
        camera.position += shift;
        camera.lookAt(pivot + shift + vec3(0.0f, 0.5f * std::sin(m_time * 0.2f) * 0.2f, 0.0f));
    }

    // DESIGN.md "Diorama lighting": one prop per owned_per_prop owned (the first at 1 owned),
    // point lights at base * min(1, 0.35 + 0.65 * log10(1 + own) / log10(1 + full_at)).
    int litCount(int tier, int owned, int slots) const {
        if (owned <= 0) return 0;
        const int n = static_cast<int>(std::ceil(static_cast<float>(owned) / std::max(1.0f, m_look[tier].ownedPerProp)));
        return std::clamp(n, 1, slots);
    }
    float lightFactor(int tier, int owned) const {
        if (owned <= 0) return 0.0f;
        const float f = 0.35f + 0.65f * std::log10(1.0f + static_cast<float>(owned)) /
                                    std::log10(1.0f + std::max(1.0f, m_look[tier].fullAt));
        return std::min(1.0f, f);
    }

    // balance.json -> the script (as a string global until data.load exists) and the lamp mapping.
    void loadBalance() {
        const auto text = assets::readText("data/balance.json");
        if (!text) {
            SD_ERROR("Lamplit: assets/data/balance.json is missing");
            return;
        }
        m_balanceJson = *text;
        try {
            const auto j = nlohmann::json::parse(*text);
            const auto& gens = j.at("generators");
            const auto& tiers = j.at("diorama").at("tiers");
            for (const auto& t : tiers) {
                for (size_t i = 0; i < gens.size() && i < static_cast<size_t>(kTiers); ++i) {
                    if (gens[i].value("id", "") != t.value("id", "")) continue;
                    m_look[i + 1].ownedPerProp = t.value("owned_per_prop", 5.0f);
                    m_look[i + 1].fullAt = t.value("full_at", 200.0f);
                }
            }
        } catch (const std::exception& e) {
            SD_ERROR("Lamplit: balance.json: {}", e.what());
        }
    }

    void updateLamps(float dt) {
        const SaveGlobals& g = app().saves().globals();
        int lit[kTiers + 1] = {};
        float factor[kTiers + 1] = {};
        for (int t = 1; t <= kTiers; ++t) {
            const int owned = g.getInt("lamplit.owned." + std::to_string(t), 0);
            lit[t] = litCount(t, owned, m_slotCount[t]);
            factor[t] = lightFactor(t, owned);
        }
        for (Lamp& l : m_lamps) {
            const float target = l.slot < lit[l.tier] ? 1.0f : 0.0f;
            // Lamps light one after another (staggered), fade out quicker.
            const float speed = target > l.level ? 1.2f : 2.5f;
            l.level = target > l.level ? std::min(target, l.level + dt * speed) : std::max(target, l.level - dt * speed);
            const float flick = 1.0f - l.flicker * 0.35f * (0.5f + 0.5f * std::sin(m_time * 11.0f + l.phase) *
                                                                       std::sin(m_time * 7.3f + l.phase * 2.1f));
            const float k = l.level * flick;
            if (auto* mr = world().tryGet<MeshRenderer>(l.glow)) {
                mr->material.emissive = l.glowColor;
                mr->material.emissiveIntensity = l.glowIntensity * k;
                mr->material.color = glm::mix(l.offColor, vec4(l.glowColor, 1.0f), l.level * 0.6f);
            }
            if (l.light != entt::null) {
                if (auto* pl = world().tryGet<PointLightComponent>(l.light)) {
                    pl->enabled = k > 0.001f;
                    pl->intensity = l.lightIntensity * k * factor[l.tier];
                }
            }
        }
        // The lighthouse beam turns.
        if (m_beam != entt::null) {
            if (auto* t = world().tryGet<Transform>(m_beam))
                t->rotation = quat(vec3(math::radians(-6.0f), m_time * 0.9f, 0.0f));
        }
        // A struck match flashes on the quay.
        const int strikes = g.getInt("lamplit.strikes", 0);
        if (m_lastStrikes >= 0 && strikes != m_lastStrikes) m_flashLevel = 1.0f;
        m_lastStrikes = strikes;
        m_flashLevel = std::max(0.0f, m_flashLevel - dt * 3.0f);
        if (auto* pl = world().tryGet<PointLightComponent>(m_flash)) {
            pl->enabled = m_flashLevel > 0.0f;
            pl->intensity = 4.0f * m_flashLevel * m_flashLevel;
        }
        // Dawn: the sky ramps to a pale pre-dawn colour while the lamps go out, then back to
        // night. Each Dawn also leaves the night a touch less dark.
        const int dawns = g.getInt("lamplit.dawns", 0);
        if (m_lastDawns >= 0 && dawns > m_lastDawns) m_dawnTime = 0.0f;
        m_lastDawns = dawns;
        float pale = 0.0f;
        if (m_dawnTime >= 0.0f) {
            m_dawnTime += dt;
            pale = m_dawnTime < 2.0f ? m_dawnTime / 2.0f : std::max(0.0f, 1.0f - (m_dawnTime - 3.0f) / 3.0f);
            pale = pale * pale * (3.0f - 2.0f * pale);
            if (m_dawnTime > 6.0f) m_dawnTime = -1.0f;
        }
        const float night = 0.45f + 0.03f * static_cast<float>(std::min(dawns, 10));
        environment.ambientIntensity = glm::mix(night, 1.6f, pale);
        environment.ambient = glm::mix(color::hex(0x121a30), color::hex(0x8a7f9a), pale);
        environment.fogColor = glm::mix(color::hex(0x070c18), color::hex(0x8e8aa6), pale);
        environment.clearColor = glm::mix(color::hex(0x060a14), color::hex(0xb7a7b8), pale);
        environment.sunIntensity = glm::mix(0.5f, 1.4f, pale);
    }

    void checkExit() {
        const SaveGlobals& g = app().saves().globals();
        if (m_opt.selftest && !m_exiting && m_time > 300.0f && !g.has("lamplit.exit")) {
            std::printf("SELFTEST FAILED: no result after 300 s (script error? see the log)\n");
            g_exitCode = 1;
            m_exiting = true;
            app().quit();
            return;
        }
        if (!g.has("lamplit.exit") || m_exiting) return;
        const std::string result = g.getString("lamplit.exit");
        m_exiting = true;
        if (result == "pass") {
            std::printf("SELFTEST PASSED\n");
            g_exitCode = 0;
        } else {
            std::printf("SELFTEST FAILED: %s\n", result.c_str());
            g_exitCode = 1;
        }
        std::fflush(stdout);
        app().quit();
    }

    Options m_opt;
    std::string m_balanceJson;
    MeshRef m_cube, m_sphere;
    std::vector<Lamp> m_lamps;
    int m_slotCount[kTiers + 1] = {};
    Entity m_game = entt::null;
    Entity m_beam = entt::null;
    Entity m_flash = entt::null;
    int m_lastStrikes = -1;
    float m_flashLevel = 0.0f;
    int m_lastDawns = -1;
    float m_dawnTime = -1.0f; // seconds since a Dawn was called (sky ramp), < 0 = none
    // Per tier, from balance.json "diorama" (defaults until it is read).
    struct TierLook {
        float ownedPerProp = 5.0f;
        float fullAt = 200.0f;
    };
    TierLook m_look[kTiers + 1];
    float m_time = 0.0f;
    bool m_exiting = false;
};

} // namespace

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--selftest")) opt.selftest = true;
        else if (!std::strcmp(argv[i], "--debug-state") && i + 1 < argc) opt.debugState = argv[++i];
        else if (!std::strcmp(argv[i], "--perf")) opt.perf = true;
    }
    // The game's own assets folder (bin/ is shared by every app of the repo).
    assets::setRoot(assets::baseDir() + "lamplit_assets/");

    AppConfig cfg;
    cfg.window.title = "Lamplit";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    cfg.orgName = "Standard";
    // Selftest and debug states save into their own folders, never over the player's save.
    cfg.appName = opt.selftest ? "Lamplit-selftest" : !opt.debugState.empty() ? "Lamplit-debug" : "Lamplit";
    Application app(cfg, argc, argv);
    app.setDebugOverlayVisible(false);
    app.setScene(std::make_unique<LamplitScene>(opt));
    const int rc = app.run();
    return rc != 0 ? rc : g_exitCode;
}
