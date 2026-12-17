// LAMPLIT: an idle game about lighting a harbour town at night.
//
// The C++ side is small on purpose: it builds the harbour diorama from the game's models
// (assets/models, made by tools/make_models.py; UI art in assets/ui by tools/make_icons.py), moves
// the camera, styles the UI and hosts one entity ("Game") whose Luau script
// (assets/scripts/game.luau) runs the whole game: economy, UI, saving, offline progress.
//
// Script <-> C++ wiring (save globals; scripts/lamplit/*.luau has the other side):
//   C++ -> script   written in onEnter, read once by the script's start() and removed:
//                     lamplit.mode    "play" | "selftest" | "debug"
//                     lamplit.debug   debug state name (--debug-state early|mid|late|away|dawn)
//                     lamplit.legacy  the game string of a save from the first version (its
//                                     world-snapshot quicksave), when there is no new save yet
//   script -> C++   lamplit.view = {owned = {per tier}, dawns, strikes, session}, published
//                   by the script whenever it changes (harbour.luau; never saved). The scene
//                   lights lamps from it (balance.json "diorama"), ramps the sky when dawns
//                   goes up and flashes the quay when strikes changes, unless `session`
//                   changed too (a save was loaded, a new game: no effects, only the values).
// Everything else is the script's: it loads, saves (data-only slot "lamplit", autosave and
// on quit), computes offline progress and ends the selftest with app.quit(0 / 1).
//
// Sound (generated with ElevenLabs; tools/import_audio.py makes assets/sounds): this file starts the
// music and the harbour ambience on the engine's looping channels (Music / Ambience buses),
// ducks them while a Dawn breaks, gives the UI theme its hover / click sounds (voice bus)
// and plays a spatial "whoomp" where a lamp lights. Game events and the player's volume
// settings are the script's (scripts/lamplit/sound.luau).
//
// Command line (plus the engine's --frames N, --capture FILE, --size WxH, --novsync):
//   --selftest            scripted run of the economy, prestige, saves (old and new format),
//                         loads, offline progress; exits 0 and prints "SELFTEST PASSED", or
//                         exits 1 and prints "SELFTEST FAILED: ..."
//   --debug-state NAME    start from a canned state for screenshots: early, mid, late, away,
//                         dawn; "late/stats/sci" also opens a tab and sets the notation.
//                         "playtest" plays a new game through the UI like a player
//                         (scripts/lamplit/playtest.luau), taking screenshots on the way.
//                         Saves go to their own folder so the real save is untouched.
//   --shots DIR           where the playtest's screenshots go (default: the working folder)
//   --perf                print UI and script timings and the audio bus meters at exit
//   --hot-reload          watch the assets (scripts reload on save) in any build type
#include <Standard.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_main.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace sd;

namespace {

struct Options {
    bool selftest = false;
    bool perf = false; // --perf: print UI / script timings (ProfileStats) at exit
    bool hotReload = false;
    std::string debugState;
    std::string shotDir; // --shots: the playtest's screenshots
};

// One light source in the diorama that switches on with a generator tier.
struct Lamp {
    int tier = 0;            // 1..8
    int slot = 0;            // order within the tier: slot k lights when k < lit(tier)
    Entity glow = entt::null; // emissive mesh (bulb, flame, window)
    Entity light = entt::null; // optional point light (the renderer keeps the 32 most important)
    vec3 glowColor{1.0f};
    float glowIntensity = 8.0f;
    vec4 offColor{0.1f, 0.1f, 0.1f, 1.0f};
    float lightIntensity = 0.0f;
    float level = 0.0f;      // current 0..1 (fades)
    float flicker = 0.0f;    // 0 steady .. 1 flame
    float phase = 0.0f;
    bool hideOff = false;    // flames: hidden while out
    vec3 baseScale{1.0f};    // flames: the glow part's transform when fully lit,
    vec3 basePos{0.0f};      // and the point they grow from (bottom centre of the flame)
    vec3 pivot{0.0f};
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
        saves.setGameVersion(2, 1); // 2: data-only slot "lamplit"; 1: the first version's quicksave
        SaveGlobals& g = saves.globals();
        g.setString("lamplit.mode", m_opt.selftest ? "selftest" : !m_opt.debugState.empty() ? "debug" : "play");
        g.setString("lamplit.debug", m_opt.debugState);
        if (!m_opt.selftest && m_opt.debugState.empty()) importLegacySave();

        startLoops();

        // The game itself. Its calls get 0.5 s before they're stopped as endless loops
        // (the engine's default is 0.1 s): loading the modules reads and parses
        // balance.json, which a cold disk, a virus scanner or a sanitizer build can
        // stretch past 0.1 s, and the game must not fail to start over that.
        scripts().setCallBudget(0.5);
        m_game = world().create(Transform{}, "Game");
        world().add<Script>(m_game, Script{"scripts/game.luau"});
    }

    void onExit() override {
        if (m_opt.perf) {
            const ProfileStats& ps = ProfileStats::global();
            for (const char* scope : {"UI update", "UI layout", "UI draw", "Scripts update", "Scene render"}) {
                const ProfileStats::Entry e = ps.find(scope);
                std::printf("perf %-16s avg %6.3f ms  max %6.3f ms  calls/frame %u\n", scope, e.averageMs, e.maxMs, e.lastCalls);
            }
            // The mix as it ended: bus levels after their volumes (Master after the limiter).
            Audio& audio = app().audio();
            const AudioStats st = audio.stats();
            std::printf("audio voices %d (%d mixed), limiter gain %.2f\n", st.voices, st.realVoices, st.limiterGain);
            const char* names[] = {"master", "music", "ambience", "sfx", "voice"};
            for (int b = 0; b < 5; ++b) {
                const BusMeter m = audio.busMeter(static_cast<Bus>(b));
                std::printf("audio %-8s volume %.2f  peak %6.1f dBFS  rms %6.1f dBFS\n", names[b], audio.busVolume(static_cast<Bus>(b)),
                            20.0f * std::log10(std::max(m.peak, 1e-6f)), 20.0f * std::log10(std::max(m.rms, 1e-6f)));
            }
            std::fflush(stdout);
        }
    }

    void update(float dt) override {
        m_time += dt;
        fitUi();
        readView();
        updateCamera();
        updateLamps(dt);
        if (m_opt.selftest) watchSelftest();
        if (!m_opt.debugState.empty()) runBot();
    }

private:
    // The first version kept the game in the string global "lamplit.state" of a world-
    // snapshot quicksave. Its world is never loaded (the harbour is rebuilt by code); the
    // string is handed to the script once, which migrates it to the data-only slot.
    void importLegacySave() {
        SaveSystem& saves = app().saves();
        if (saves.exists("lamplit") || !saves.exists(SaveSystem::kQuickSlot)) return;
        SaveData old;
        if (SaveResult r = saves.read(SaveSystem::kQuickSlot, old); !r) {
            SD_WARN("Lamplit: the old save can't be read: {}", r.error);
            return;
        }
        const std::string state = old.globals.getString("lamplit.state");
        if (state.empty()) return;
        saves.globals().setString("lamplit.legacy", state);
        SD_INFO("Lamplit: found a save of the first version; the game migrates it");
    }

    // lamplit.view from the script; the last one stays while it is out of the globals
    // (the script takes it out of every save and publishes it again).
    void readView() {
        const SaveGlobals::Value* value = app().saves().globals().find("lamplit.view");
        const Json* view = value ? std::get_if<Json>(value) : nullptr;
        if (!view || !view->is_object()) return;
        const Json& v = *view;
        if (const auto it = v.find("owned"); it != v.end() && it->is_array())
            for (int t = 1; t <= kTiers; ++t)
                m_owned[t] = t - 1 < static_cast<int>(it->size()) && (*it)[t - 1].is_number() ? (*it)[t - 1].get<int>() : 0;
        const int session = v.value("session", 0), dawns = v.value("dawns", 0), strikes = v.value("strikes", 0);
        if (session == m_session) {
            if (dawns > m_dawns) {                        // a Dawn was called: the sky ramps
                m_dawnTime = 0.0f;
                app().audio().fadeMusicTo(kMusicVolume * 0.3f, 1.2f); // under the Dawn swell
                app().audio().fadeAmbienceTo(kAmbienceVolume * 0.6f, 1.2f);
            }
            if (strikes != m_strikes) m_flashLevel = 1.0f; // a match was struck
        } else {
            m_lampHush = 2.0f; // a load / new game relights the harbour: no whoomps for that
        }
        m_session = session;
        m_dawns = dawns;
        m_strikes = strikes;
    }

    // ---------------------------------------------------------------- playtest bot
    // The playtest (--debug-state playtest, scripts/lamplit/playtest.luau) plays like a
    // person: it queues commands in the save global "lamplit.bot" (an array of strings) and
    // this turns them into real SDL input events, so the UI gets a mouse click or a key
    // press exactly as from the hardware (hover, press, release, focus, Esc...):
    //   "click:<ui id>"        mouse to the node's centre and press; release next frame. A
    //                          node scrolled out of its list is wheeled into view first.
    //   "key:<SDL key name>"   press ("Escape", "Tab", "Down", "Return", "Space"); release next frame
    //   "shot:<name>"          capture this frame to <--shots>/<name>.png
    // One command per frame; what went wrong goes back in "lamplit.botError".
    void runBot() {
        SaveGlobals& g = app().saves().globals();
        if (const SaveGlobals::Value* v = g.find("lamplit.bot")) {
            if (const Json* j = std::get_if<Json>(v); j && j->is_array())
                for (const Json& c : *j)
                    if (c.is_string()) m_botQueue.push_back(c.get<std::string>());
            g.erase("lamplit.bot");
        }
        for (SDL_Event& e : m_botRelease) SDL_PushEvent(&e);
        m_botRelease.clear();
        while (!m_botQueue.empty()) {
            const std::string cmd = m_botQueue.front();
            m_botQueue.pop_front();
            const size_t colon = cmd.find(':');
            const std::string verb = cmd.substr(0, colon), arg = colon == std::string::npos ? "" : cmd.substr(colon + 1);
            if (verb == "shot") {
                const std::string dir = m_opt.shotDir.empty() ? "." : m_opt.shotDir;
                app().renderer().requestCapture(dir + "/" + arg + ".png");
                continue; // a screenshot takes no input: go on with the next command
            }
            if (verb == "click") botClick(arg);
            else if (verb == "key") botKey(arg);
            else botError("unknown command '" + cmd + "'");
            break;
        }
    }

    void botError(const std::string& what) {
        SD_WARN("Lamplit playtest: {}", what);
        app().saves().globals().setString("lamplit.botError", what);
    }

    void botKey(const std::string& name) {
        const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
        if (sc == SDL_SCANCODE_UNKNOWN) return botError("no key named '" + name + "'");
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = sc;
        e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
        e.key.down = true;
        SDL_PushEvent(&e);
        e.type = SDL_EVENT_KEY_UP;
        e.key.down = false;
        m_botRelease.push_back(e);
    }

    void botClick(const std::string& id) {
        UiNode* node = ui().root().find(id);
        bool shown = node != nullptr;
        for (const UiNode* n = node; n && shown; n = n->parent()) shown = n->visible();
        if (!shown) return botError("no visible UI node '" + id + "' to click");
        // Inside a scroll view: wheel it into view first (a few notches a frame), then click.
        UiRect r = node->screenRect();
        const UiRect clip = node->clipRect();
        if (clip.size.y < r.size.y * 0.9f) {
            UiNode* list = node->parent();
            while (list && !dynamic_cast<UiScrollView*>(list)) list = list->parent();
            if (!list || ++m_botScrolls > 60) {
                m_botScrolls = 0;
                return botError("can't scroll '" + id + "' into view");
            }
            const UiRect lr = list->screenRect();
            mouseTo(lr.center());
            SDL_Event w{};
            w.type = SDL_EVENT_MOUSE_WHEEL;
            w.wheel.y = r.center().y > lr.center().y ? -2.0f : 2.0f;
            w.wheel.mouse_x = lr.center().x;
            w.wheel.mouse_y = lr.center().y;
            SDL_PushEvent(&w);
            m_botQueue.push_front("click:" + id); // again next frame
            return;
        }
        m_botScrolls = 0;
        if (!clip.empty()) r = clip;
        const vec2 at = r.center();
        mouseTo(at);
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = true;
        e.button.clicks = 1;
        e.button.x = at.x;
        e.button.y = at.y;
        SDL_PushEvent(&e);
        e.type = SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.down = false;
        m_botRelease.push_back(e);
    }

    void mouseTo(vec2 at) {
        SDL_Event m{};
        m.type = SDL_EVENT_MOUSE_MOTION;
        m.motion.x = at.x;
        m.motion.y = at.y;
        m.motion.xrel = at.x - m_botMouse.x;
        m.motion.yrel = at.y - m_botMouse.y;
        m_botMouse = at;
        SDL_PushEvent(&m);
    }

    // The script ends the selftest with app.quit(0 / 1); this catches a script that died.
    // It also damages the save file when the script asks (save global "lamplit.damage" =
    // "truncate" | "garbage" | "newer"), so the start-up path for a damaged save (or one
    // from a newer version) can be tested.
    void watchSelftest() {
        if (m_exiting) return;
        SaveGlobals& g = app().saves().globals();
        if (const std::string how = g.getString("lamplit.damage"); !how.empty()) {
            g.erase("lamplit.damage");
            const std::string path = app().saves().pathOf("lamplit");
            std::string text;
            if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
                char buf[4096];
                for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);
                std::fclose(f);
            }
            if (how == "truncate") {
                text = text.substr(0, text.size() / 2);
            } else if (how == "newer") { // a save from a later version of the game
                Json j = Json::parse(text, nullptr, false);
                if (j.is_object() && j.contains("meta")) j["meta"]["gameVersion"] = 99;
                text = j.dump();
            } else {
                text = "\x01\x02 not a save {{{";
            }
            if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
                std::fwrite(text.data(), 1, text.size(), f);
                std::fclose(f);
            }
            SD_INFO("Lamplit selftest: damaged the save ({}): {}", how, path);
        }
        // Stopped with an error, or never started (game.luau or a module it requires
        // failed to load: the instance is there but the module isn't).
        const bool loaded = hasScripts() && scripts().hasInstance(m_game) && scripts().loaded("scripts/game.luau");
        const bool died = loaded ? scripts().failed(m_game) : m_time > 5.0f;
        if (!died && m_time <= 300.0f) return;
        std::printf("SELFTEST FAILED: %s\n", died ? "the game script stopped with an error (see the log)" : "no result after 300 s");
        std::fflush(stdout);
        m_exiting = true;
        app().quit(1);
    }

    // ---------------------------------------------------------------- UI theme
    // The UI is laid out for 1920x1080 and scales with the window (both axes count
    // half), but never below kMinUiScale: in a small window (960x600) the text would
    // shrink under 11 px. There the reference shrinks instead, so the panel takes a
    // larger share of the screen.
    static constexpr float kMinUiScale = 0.62f;
    static vec2 uiReference() { return {1920.0f, 1080.0f}; }
    void fitUi() {
        const Window& win = app().window();
        const vec2 screen(static_cast<float>(std::max(1, win.width())), static_cast<float>(std::max(1, win.height())));
        const float s = UiContext::computeScale(screen, uiReference(), 0.5f);
        const float k = s < kMinUiScale ? s / kMinUiScale : 1.0f;
        if (std::fabs(k - m_uiReferenceScale) > 1e-4f) {
            m_uiReferenceScale = k;
            ui().setReferenceResolution(uiReference() * k, 0.5f);
        }
    }

    void setupTheme() {
        UiContext& ui = this->ui();
        ui.setReferenceResolution(uiReference(), 0.5f);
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
        // Framed panels: a 9-slice picture (tools/make_icons.py) that carries its own colours,
        // so the state tint is white.
        if (TextureRef frame = app().renderer().loadTexture("ui/panel_frame.png")) {
            t.panel.image = frame;
            t.panel.imageSlice = vec4(32.0f);
            t.panel.imageScale = 0.75f;
            for (UiVisual* v : {&t.panel.normal, &t.panel.hover, &t.panel.pressed, &t.panel.focused, &t.panel.disabled})
                v->background = vec4(1.0f);
            t.panel.shadowColor = vec4(0.0f, 0.0f, 0.0f, 0.45f);
            t.panel.shadowBlur = 24.0f;
            t.panel.shadowOffset = vec2(0.0f, 8.0f);
        }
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

        // Sliders (the Sound settings): amber fill like the toggles.
        for (UiVisual* v : {&t.slider.normal, &t.slider.hover, &t.slider.pressed, &t.slider.focused, &t.slider.disabled}) {
            v->accent = amber;
            v->text = text;
        }

        // UI sounds (voice bus, the engine's "ui" alias; the script's effects slider sets it).
        Audio& audio = app().audio();
        const SoundRef hover = audio.loadCached("sounds/ui_hover.wav");
        const SoundRef click = audio.loadCached("sounds/ui_click.wav");
        if (!hover || !click) SD_WARN("Lamplit: the UI sounds are missing (tools/import_audio.py makes them)");
        for (UiStyle* st : {&t.button, &t.toggle, &t.dropdown, &t.slider}) {
            st->hoverSound = hover;
            st->clickSound = click;
            st->soundVolume = 0.7f; // hover plays at 70 % of this
        }
        ui.setTheme(t);
    }

    // ---------------------------------------------------------------- sound
    static constexpr float kMusicVolume = 0.5f;
    static constexpr float kAmbienceVolume = 0.45f;

    // The loops start quietly and fade in; the buses (the player's volumes) are the script's.
    void startLoops() {
        Audio& audio = app().audio();
        m_lampSound = audio.loadCached("sounds/lamp_on.wav");
        if (SoundRef amb = audio.loadCached("sounds/harbour_ambience.ogg")) audio.playAmbience(amb, kAmbienceVolume, 3.0f);
        if (SoundRef music = audio.loadCached("sounds/music_night.ogg")) audio.playMusic(music, kMusicVolume, 6.0f);
        if (!m_lampSound) SD_WARN("Lamplit: sounds/lamp_on.wav is missing");
    }

    // A lamp starts to light: a soft whoomp where it is (the listener is the camera).
    void lampSound(const Lamp& l) {
        if (!m_lampSound || m_lampHush > 0.0f) return;
        const auto* t = world().tryGet<Transform>(l.glow);
        if (!t) return;
        PlayParams p;
        p.volume = 0.7f + 0.05f * static_cast<float>(std::min(l.tier, 6));
        p.pitch = 1.15f - 0.05f * static_cast<float>(l.tier); // bigger lamps, deeper
        p.pitchVariation = 0.08f;
        p.volumeVariation = 0.15f;
        p.cooldown = 0.07f;   // a x100 purchase lights many at once: a flurry, not a wall
        p.maxInstances = 5;
        p.minDistance = 30.0f; // the camera orbits about 40 m out
        p.maxDistance = 120.0f;
        p.priority = 90;
        app().audio().play3D(m_lampSound, t->position, p);
    }

    // ---------------------------------------------------------------- environment
    void setupEnvironment() {
        environment.clearColor = color::hex(0x060a14);
        environment.ambient = color::hex(0x121a30);
        environment.ambientIntensity = 0.5f;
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
        environment.sunIntensity = 0.65f;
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
    // The harbour is built from the game's own low-poly models (assets/models/*.glb, made by
    // tools/make_models.py). Each model part becomes its own MeshRenderer entity so that every
    // lamp's glow part ("glow", "glow_0", ...) gets its own material to light up, and the
    // "walls" / "roof" / "hull" parts can be tinted per instance.
    struct Placed {
        std::vector<Entity> parts;
        std::vector<std::pair<std::string, Entity>> glows; // part name -> entity, in file order
        std::vector<Transform> base;                       // parts' transforms as placed (boats bob)
        vec3 pos{0.0f};
        float yaw = 0.0f;
        AABB bounds;                                       // model space
    };

    static Material mat(unsigned rgb, float rough = 0.8f, float metal = 0.0f) {
        Material m;
        m.color = color::hex(rgb, 1.0f);
        m.roughness = rough;
        m.metallic = metal;
        return m;
    }

    // Places models/<model>.glb at `pos`, turned by `yawDeg` about +Y (180 = its front faces
    // the camera / the water). Returns its part entities; empty if the file is missing.
    Placed place(const std::string& model, vec3 pos, float yawDeg = 180.0f, float scale = 1.0f) {
        Placed out;
        out.pos = pos;
        out.yaw = yawDeg;
        Renderer& r = app().renderer();
        ModelRef m = loadModel(model);
        if (!m) return out;
        out.bounds = m->bounds;
        const quat yaw = glm::angleAxis(math::radians(yawDeg), vec3(0, 1, 0));
        const mat4 inst = glm::translate(mat4(1.0f), pos) * glm::mat4_cast(yaw) * glm::scale(mat4(1.0f), vec3(scale));
        for (size_t i = 0; i < m->parts.size(); ++i) {
            const ModelPart& p = m->parts[i];
            const mat4 w = inst * p.transform;
            Transform t;
            t.position = vec3(w[3]);
            t.scale = vec3(glm::length(vec3(w[0])), glm::length(vec3(w[1])), glm::length(vec3(w[2])));
            t.rotation = glm::quat_cast(mat3(vec3(w[0]) / t.scale.x, vec3(w[1]) / t.scale.y, vec3(w[2]) / t.scale.z));
            Entity e = world().create(t, model + "/" + p.name);
            // Named in the mesh library, so a world-snapshot save could refer to it.
            const std::string meshName = "lamplit/" + model + "/" + std::to_string(i);
            if (!r.meshes().contains(meshName)) r.meshes().add(meshName, p.mesh);
            world().add<MeshRenderer>(e, p.mesh, p.material);
            out.parts.push_back(e);
            out.base.push_back(t);
            if (p.name.rfind("glow", 0) == 0) out.glows.emplace_back(p.name, e);
        }
        return out;
    }

    // The renderer caches models only while someone holds them: keep ours for the scene's
    // life, so every instance shares one set of meshes (and their mesh-library names).
    ModelRef loadModel(const std::string& model) {
        ModelRef& m = m_models[model];
        if (!m) m = app().renderer().loadModel("models/" + model + ".glb");
        if (!m) SD_WARN("Lamplit: models/{}.glb is missing", model);
        return m;
    }

    // World-space centre / extent of a part's mesh.
    AABB partBounds(Entity e) {
        const auto* mr = world().tryGet<MeshRenderer>(e);
        const auto* t = world().tryGet<Transform>(e);
        if (!mr || !mr->mesh || !t) return {};
        const AABB& b = mr->mesh->bounds();
        const mat4 m = t->matrix();
        AABB out{vec3(1e9f), vec3(-1e9f)};
        for (int k = 0; k < 8; ++k) {
            const vec3 c((k & 1) ? b.max.x : b.min.x, (k & 2) ? b.max.y : b.min.y, (k & 4) ? b.max.z : b.min.z);
            const vec3 p = vec3(m * vec4(c, 1.0f));
            out.min = glm::min(out.min, p);
            out.max = glm::max(out.max, p);
        }
        return out;
    }

    void tint(const Placed& p, const std::string& part, unsigned rgb) {
        for (Entity e : p.parts) {
            if (world().get<Name>(e).value.ends_with("/" + part))
                if (auto* mr = world().tryGet<MeshRenderer>(e)) mr->material.color = color::hex(rgb, 1.0f);
        }
    }

    // Adds a lamp of `tier`: an emissive glow mesh, plus a point light if `lightIntensity` > 0
    // (placed at the glow's centre + lightOffset). `slot` < 0 takes the tier's next slot;
    // lamps that share a slot light together. `hideOff`: flames vanish when out.
    Lamp& addLamp(int tier, const char* kind, Entity glow, vec3 glowColor, float glowIntensity, float flicker,
                  float lightIntensity = 0.0f, float radius = 8.0f, vec3 lightOffset = vec3(0.0f), int slot = -1,
                  bool hideOff = false) {
        Lamp l;
        l.tier = tier;
        l.slot = slot >= 0 ? slot : m_slotCount[tier];
        m_slotCount[tier] = std::max(m_slotCount[tier], l.slot + 1);
        l.glow = glow;
        l.glowColor = glowColor;
        l.glowIntensity = glowIntensity;
        l.flicker = flicker;
        l.hideOff = hideOff;
        l.phase = static_cast<float>(m_lamps.size()) * 1.731f;
        char nm[64];
        std::snprintf(nm, sizeof(nm), "lamp_%s_%02d", kind, l.slot + 1);
        world().get<Name>(glow).value = nm;
        if (auto* mr = world().tryGet<MeshRenderer>(glow)) {
            l.offColor = mr->material.color;
            mr->material.castShadows = false;
            mr->material.emissive = glowColor;
            mr->material.emissiveIntensity = 0.0f;
            if (hideOff) mr->visible = false;
        }
        if (const auto* t = world().tryGet<Transform>(glow)) {
            const AABB b = partBounds(glow);
            l.baseScale = t->scale;
            l.basePos = t->position;
            l.pivot = vec3(b.center().x, b.min.y, b.center().z);
        }
        if (lightIntensity > 0.0f) {
            const vec3 pos = partBounds(glow).center() + lightOffset;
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
        const vec3 candle = color::hex(0xffb050);
        const vec3 flame = color::hex(0xff9a3c);
        const vec3 sodium = color::hex(0xffc070);
        const float quayTop = 0.9f;

        // Water: a dark, glossy plane (the built-in plane mesh).
        {
            Material water = mat(0x07111e, 0.06f);
            water.castShadows = false;
            Entity e = world().create(Transform{{0, 0, 0}, quat(1, 0, 0, 0), vec3(240.0f, 1.0f, 240.0f)}, "Water");
            world().add<MeshRenderer>(e, r.meshes().get("plane"), water);
        }

        // Quay: six 4 m blocks, the water side at z = 2.5; one has steps down to the water.
        for (int i = 0; i < 6; ++i) {
            const float x = -12.0f + 4.0f * static_cast<float>(i);
            place(i == 2 ? "quay_steps" : "quay", {x, 0.0f, -1.5f});
        }
        place("hill", {-2.0f, 0.0f, -5.6f});
        place("pier", {7.0f, 0.0f, 6.5f});

        // Houses along the back of the quay, facing the water. Door x and the depth of the
        // front wall per model (model space; see make_models.py).
        struct HouseKind {
            const char* model;
            float doorX, doorTop, front;
        };
        const HouseKind kinds[] = {{"house_c", 0.6f, 1.72f, 1.4f}, {"house_a", -0.55f, 1.72f, 1.4f},
                                   {"house_d", 0.95f, 1.6f, 1.25f}, {"house_b", 0.0f, 1.72f, 1.3f},
                                   {"house_a", -0.55f, 1.72f, 1.4f}, {"house_d", 0.95f, 1.6f, 1.25f},
                                   {"house_c", 0.6f, 1.72f, 1.4f}};
        const unsigned wallTints[] = {0, 0, 0, 0, 0xb9c7a4, 0xd9b59a, 0x8e9aac};
        const unsigned roofTints[] = {0, 0, 0, 0, 0x4a5568, 0x7a3a2e, 0x3e4a3a};
        struct Window {
            int house, index;
            Entity glow;
        };
        std::vector<Window> windows;
        std::vector<std::pair<int, Entity>> shelves; // house -> candle shelf flames
        float x = -13.6f;
        const int houseCount = static_cast<int>(std::size(kinds));
        for (int h = 0; h < houseCount; ++h) {
            ModelRef m = loadModel(kinds[h].model);
            const float w = m ? (m->bounds.max.x - m->bounds.min.x) : 3.0f;
            const float cx = x + w * 0.5f;
            const vec3 pos{cx, quayTop, -4.1f};
            Placed house = place(kinds[h].model, pos);
            if (wallTints[h]) tint(house, "walls", wallTints[h]);
            if (roofTints[h]) tint(house, "roof", roofTints[h]);
            x += w + 0.12f;
            for (auto& [name, e] : house.glows)
                windows.push_back({h, std::atoi(name.c_str() + 5), e});
            // A shelf of candles on the ground-floor window's sill (glow_0).
            for (auto& [name, e] : house.glows) {
                if (name != "glow_0") continue;
                const AABB g = partBounds(e);
                Placed shelf = place("candle_shelf", {g.center().x, g.min.y - 0.2f, g.max.z - 0.02f}, 180.0f, 0.72f);
                for (auto& sg : shelf.glows) shelves.emplace_back(h, sg.second);
            }
            // The oil lamp over the door (tier 3).
            const vec3 lampPos{pos.x - kinds[h].doorX, pos.y + kinds[h].doorTop + 0.12f, pos.z + kinds[h].front + 0.02f};
            Placed oil = place("oil_lamp", lampPos);
            for (auto& [name, e] : oil.glows)
                addLamp(3, "oil", e, flame, 10.0f, 0.5f, (h == 1 || h == 5) ? 2.5f : 0.0f, 7.0f, vec3(0, -0.1f, 0.3f));
        }
        // Windows light round-robin across the houses (the first five lamps light five houses),
        // each house's ground window together with its candle shelf.
        std::sort(windows.begin(), windows.end(),
                  [](const Window& a, const Window& b) { return a.index != b.index ? a.index < b.index : a.house < b.house; });
        for (size_t i = 0; i < windows.size(); ++i) {
            const Window& wdw = windows[i];
            const int slot = static_cast<int>(i);
            addLamp(2, "candle", wdw.glow, candle, 3.5f, 0.25f, i == 3 ? 1.5f : 0.0f, 6.0f, vec3(0, 0, 0.8f), slot);
            if (wdw.index == 0)
                for (auto& [h, e] : shelves)
                    if (h == wdw.house) addLamp(2, "shelf", e, flame, 9.0f, 0.6f, 0.0f, 0.0f, vec3(0.0f), slot, true);
        }

        // Street lamps along the quay (each with a light, every other one real), lantern
        // strings between them, and match pots on the quay edge.
        std::vector<float> posts;
        for (int i = 0; i < 8; ++i) posts.push_back(-12.5f + 3.0f * static_cast<float>(i));
        for (size_t i = 0; i < posts.size(); ++i) {
            Placed lamp = place("street_lamp", {posts[i], quayTop, 1.7f}, 180.0f + (i % 2 ? 8.0f : -6.0f));
            for (auto& [name, e] : lamp.glows)
                addLamp(4, "street", e, sodium, 12.0f, 0.03f, i % 2 == 0 ? 3.6f : 0.0f, 10.0f, vec3(0, -0.3f, 0.3f));
        }
        const vec3 lanternColors[] = {color::hex(0xff7a50), color::hex(0xffcf6a), color::hex(0xff9e5e)};
        int li = 0;
        for (size_t i = 0; i + 1 < posts.size(); ++i) {
            Placed s = place("lantern_string", {posts[i], quayTop + 2.75f, 1.7f}, 0.0f);
            for (auto& [name, e] : s.glows) {
                const bool hasLight = li == 4 || li == 9;
                addLamp(5, "lantern", e, lanternColors[li % 3], 7.0f, 0.15f, hasLight ? 2.0f : 0.0f, 8.0f);
                ++li;
            }
        }
        {
            std::vector<vec3> pots;
            for (int i = 0; i < 7; ++i) pots.push_back({-11.0f + 3.0f * static_cast<float>(i), quayTop, 2.05f});
            // three on the steps down to the water (quay_steps at x = -4)
            for (int k : {0, 2, 4})
                pots.push_back({-2.775f - 0.55f * static_cast<float>(k), 0.9f - static_cast<float>(k + 1) * 0.9f / 6.5f, 3.0f});
            // pots light from the middle of the quay outward
            std::sort(pots.begin(), pots.end(), [](const vec3& a, const vec3& b) {
                return std::fabs(a.x + 2.0f) < std::fabs(b.x + 2.0f);
            });
            for (size_t i = 0; i < pots.size(); ++i) {
                Placed pot = place("match_pot", pots[i], 180.0f + static_cast<float>(i) * 47.0f);
                for (auto& [name, e] : pot.glows)
                    addLamp(1, "match", e, flame, 14.0f, 0.9f, i == 0 ? 1.6f : 0.0f, 9.0f, vec3(0, 0.3f, 0.5f), -1, true);
            }
        }

        // Odds and ends on the quay.
        place("crate", {4.3f, quayTop, 0.3f}, 168.0f);
        place("crate", {4.95f, quayTop, 0.45f}, 185.0f);
        place("crate", {4.6f, quayTop + 0.62f, 0.38f}, 176.0f);
        place("barrel", {9.3f, quayTop, 0.4f});
        place("barrel", {9.55f, quayTop, 1.15f}, 40.0f);
        place("barrel", {-8.6f, quayTop, -1.6f}, 75.0f);
        place("crate", {-7.9f, quayTop, -1.9f}, 200.0f);
        place("rope_coil", {-6.3f, quayTop, 1.9f}, 120.0f);
        place("rope_coil", {7.6f, 0.78f, 3.4f}, 30.0f);

        // Boats.
        m_floats.push_back(place("boat", {1.6f, 0.0f, 6.2f}, 180.0f + 18.0f));
        m_floats.push_back(place("boat", {-9.0f, 0.0f, 6.6f}, 180.0f - 72.0f));
        tint(m_floats.back(), "hull", 0x7a3a34);
        m_floats.push_back(place("boat", {10.4f, 0.0f, 7.2f}, 180.0f - 8.0f));
        tint(m_floats.back(), "hull", 0x3f6a4a);
        // Channel buoys out in the bay.
        m_floats.push_back(place("buoy", {-4.5f, 0.0f, 13.5f}, 30.0f));
        m_floats.push_back(place("buoy", {3.8f, 0.0f, 15.5f}, 75.0f));
        m_floats.push_back(place("buoy", {-13.5f, 0.0f, 9.5f}, 140.0f));

        // Beacon at the end of the pier.
        {
            Placed b = place("beacon", {7.0f, 0.78f, 9.7f});
            for (auto& [name, e] : b.glows)
                addLamp(6, "beacon", e, color::hex(0xff7a2a), 16.0f, 0.8f, 9.0f, 16.0f, vec3(0, 0.3f, 0), -1, true);
        }

        // Lighthouse on its rock, with a turning beam (spot light).
        {
            const vec3 rock{-17.6f, 0.0f, -0.6f};
            place("rock_outcrop", rock);
            Placed lh = place("lighthouse", rock + vec3(0.0f, 1.6f, 0.0f));
            for (auto& [name, e] : lh.glows) {
                Lamp& l = addLamp(7, "lighthouse", e, color::hex(0xfff0c8), 18.0f, 0.0f, 40.0f, 60.0f);
                PointLightComponent& pl = world().get<PointLightComponent>(l.light);
                pl.spotAngle = 22.0f;
                pl.spotSoftness = 0.5f;
                pl.volumetric = 2.5f;
                m_beam = l.light;
            }
        }

        // The flash of a struck match (Strike button), at the middle of the quay.
        {
            m_flash = world().create(Transform{{-1.5f, 1.5f, 2.2f}}, "light_strike");
            PointLightComponent pl;
            pl.color = color::hex(0xffb060);
            pl.intensity = 0.0f;
            pl.radius = 7.0f;
            pl.enabled = false;
            pl.castShadows = false;
            world().add<PointLightComponent>(m_flash, pl);
        }

        // Star Kiln on the hill's terrace, and the stars it fires into the sky.
        {
            Placed kiln = place("star_kiln", {-9.0f, 6.0f, -15.1f}, 180.0f - 25.0f);
            for (auto& [name, e] : kiln.glows)
                addLamp(8, "kiln", e, color::hex(0xffd8a0), 14.0f, 0.3f, 6.0f, 14.0f, vec3(0, -0.6f, 1.2f));
        }
        u32 seed = 12345u;
        auto rnd = [&seed] {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24);
        };
        for (int i = 0; i < 30; ++i) {
            const vec3 p{-55.0f + rnd() * 100.0f, 16.0f + rnd() * 24.0f, -62.0f - rnd() * 12.0f};
            Placed s = place("star", p, 180.0f, 0.8f + rnd() * 1.1f);
            for (Entity e : s.parts) {
                auto& t = world().get<Transform>(e);
                t.rotation = t.rotation * glm::angleAxis(rnd() * 0.6f - 0.3f, vec3(0, 0, 1));
            }
            for (auto& [name, e] : s.glows) {
                auto& mr = world().get<MeshRenderer>(e);
                mr.material.unlit = true;
                mr.material.color = vec4(0.03f, 0.04f, 0.07f, 1.0f);
                addLamp(8, "star", e, glm::mix(color::hex(0xfff2d0), color::hex(0xb8ccff), rnd()), 30.0f, 0.1f,
                        0.0f, 0.0f, vec3(0.0f), -1, true);
            }
        }
    }

    // ---------------------------------------------------------------- per frame
    void updateCamera() {
        // A slow drift around the harbour with a gentle bob, framed so the diorama (the
        // lighthouse rock on the left to the pier's beacon on the right) fills the part of
        // the screen left of the game's side panel, whatever the window's shape: the camera
        // slides right to put the harbour in the middle of that part, and backs off when it
        // is narrow (4:3, small windows) so the whole quay stays in view.
        const Window& win = app().window();
        const vec2 screen(static_cast<float>(std::max(1, win.width())), static_cast<float>(std::max(1, win.height())));
        const float fov = math::radians(46.0f);
        const float tanH = std::tan(fov * 0.5f) * (screen.x / screen.y); // half the view's width at 1 m
        float freeFrac = 0.57f;                                          // of the width, left of the panel
        if (hasUi()) {
            if (const UiNode* side = ui().root().find("side"); side && side->screenRect().size.x > 0.0f)
                freeFrac = std::clamp((side->screenRect().pos.x - 8.0f) / screen.x, 0.3f, 1.0f);
        }
        // The harbour wants ~0.43 of the view's half-width at 38 m (the 16:9 framing it
        // was composed for); keep that share of the free part.
        const float fit = 0.57f * 0.755f / (freeFrac * tanH);
        const float dist = 38.0f * std::clamp(fit, 0.85f, 1.9f);
        const float yaw = math::radians(-6.0f + 5.0f * std::sin(m_time * 0.045f));
        const float bob = 0.2f * std::sin(m_time * 0.31f);
        const vec3 pivot{-4.5f, 2.0f, -1.0f};
        camera.position = pivot + vec3(std::sin(yaw) * dist, 9.0f * dist / 38.0f + bob, std::cos(yaw) * dist);
        camera.fovY = fov;
        camera.lookAt(pivot);
        // Slide right so the pivot lands in the middle of the free part (NDC x = freeFrac - 1).
        const vec3 shift = camera.right() * ((1.0f - freeFrac) * tanH * dist);
        camera.position += shift;
        camera.lookAt(pivot + shift + vec3(0.0f, 0.1f * std::sin(m_time * 0.2f), 0.0f));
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

    // The lamp mapping from balance.json "diorama" (the script reads the rest itself).
    void loadBalance() {
        const auto text = assets::readText("data/balance.json");
        if (!text) {
            SD_ERROR("Lamplit: assets/data/balance.json is missing");
            return;
        }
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
        int lit[kTiers + 1] = {};
        float factor[kTiers + 1] = {};
        for (int t = 1; t <= kTiers; ++t) {
            const int owned = m_owned[t];
            lit[t] = litCount(t, owned, m_slotCount[t]);
            factor[t] = lightFactor(t, owned);
        }
        m_lampHush = std::max(0.0f, m_lampHush - dt);
        for (Lamp& l : m_lamps) {
            const float target = l.slot < lit[l.tier] ? 1.0f : 0.0f;
            if (target > 0.0f && l.level <= 0.0f) lampSound(l);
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
                if (l.hideOff) {
                    // Flames grow out of the wick as they light, and shrink as they go out.
                    mr->visible = l.level > 0.02f;
                    if (auto* t = world().tryGet<Transform>(l.glow)) {
                        const float f = (0.35f + 0.65f * std::sqrt(l.level)) * (0.92f + 0.08f * flick);
                        t->scale = l.baseScale * f;
                        t->position = l.pivot + (l.basePos - l.pivot) * f; // grows from the wick
                    }
                }
            }
            if (l.light != entt::null) {
                if (auto* pl = world().tryGet<PointLightComponent>(l.light)) {
                    pl->enabled = k > 0.001f;
                    pl->intensity = l.lightIntensity * k * factor[l.tier];
                }
            }
        }
        // Boats and buoys ride the swell: a slow roll and pitch about their own origin.
        for (size_t b = 0; b < m_floats.size(); ++b) {
            const Placed& boat = m_floats[b];
            const float ph = static_cast<float>(b) * 2.1f;
            const quat sway = glm::angleAxis(0.035f * std::sin(m_time * 0.9f + ph), vec3(0, 0, 1)) *
                              glm::angleAxis(0.02f * std::sin(m_time * 0.63f + ph * 1.7f), vec3(1, 0, 0));
            const quat yaw = glm::angleAxis(math::radians(boat.yaw), vec3(0, 1, 0));
            const quat rot = yaw * sway * glm::inverse(yaw);
            const vec3 lift(0.0f, 0.03f * std::sin(m_time * 0.8f + ph), 0.0f);
            for (size_t i = 0; i < boat.parts.size(); ++i) {
                if (auto* t = world().tryGet<Transform>(boat.parts[i])) {
                    const Transform& base = boat.base[i];
                    t->position = boat.pos + lift + rot * (base.position - boat.pos);
                    t->rotation = rot * base.rotation;
                }
            }
        }
        // The lighthouse beam turns.
        if (m_beam != entt::null) {
            if (auto* t = world().tryGet<Transform>(m_beam))
                t->rotation = quat(vec3(math::radians(-6.0f), m_time * 0.9f, 0.0f));
        }
        // A struck match flashes on the quay.
        m_flashLevel = std::max(0.0f, m_flashLevel - dt * 3.0f);
        if (auto* pl = world().tryGet<PointLightComponent>(m_flash)) {
            pl->enabled = m_flashLevel > 0.0f;
            pl->intensity = 4.0f * m_flashLevel * m_flashLevel;
        }
        // Dawn: the sky ramps to a pale pre-dawn colour while the lamps go out, then back to
        // night. Each Dawn also leaves the night a touch less dark.
        const int dawns = m_dawns;
        float pale = 0.0f;
        if (m_dawnTime >= 0.0f) {
            m_dawnTime += dt;
            pale = m_dawnTime < 2.0f ? m_dawnTime / 2.0f : std::max(0.0f, 1.0f - (m_dawnTime - 3.0f) / 3.0f);
            pale = pale * pale * (3.0f - 2.0f * pale);
            if (m_dawnTime > 6.0f) {
                m_dawnTime = -1.0f;
                app().audio().fadeMusicTo(kMusicVolume, 4.0f); // the night comes back
                app().audio().fadeAmbienceTo(kAmbienceVolume, 4.0f);
            }
        }
        const float night = 0.5f + 0.03f * static_cast<float>(std::min(dawns, 10));
        environment.ambientIntensity = glm::mix(night, 1.6f, pale);
        environment.ambient = glm::mix(color::hex(0x121a30), color::hex(0x8a7f9a), pale);
        environment.fogColor = glm::mix(color::hex(0x070c18), color::hex(0x8e8aa6), pale);
        environment.clearColor = glm::mix(color::hex(0x060a14), color::hex(0xb7a7b8), pale);
        environment.sunIntensity = glm::mix(0.65f, 1.4f, pale);
    }

    Options m_opt;
    std::vector<Lamp> m_lamps;
    std::vector<Placed> m_floats; // boats and buoys: bob on the water
    std::unordered_map<std::string, ModelRef> m_models;
    int m_slotCount[kTiers + 1] = {};
    int m_owned[kTiers + 1] = {}; // from lamplit.view
    int m_dawns = 0;
    int m_strikes = 0;
    int m_session = -1; // lamplit.view's session: effects only within one
    Entity m_game = entt::null;
    Entity m_beam = entt::null;
    Entity m_flash = entt::null;
    float m_flashLevel = 0.0f;
    float m_dawnTime = -1.0f; // seconds since a Dawn was called (sky ramp), < 0 = none
    SoundRef m_lampSound;
    float m_lampHush = 2.0f;  // seconds left without lamp sounds (start-up, loads)
    // Per tier, from balance.json "diorama" (defaults until it is read).
    struct TierLook {
        float ownedPerProp = 5.0f;
        float fullAt = 200.0f;
    };
    TierLook m_look[kTiers + 1];
    float m_uiReferenceScale = 1.0f; // fitUi
    float m_time = 0.0f;
    bool m_exiting = false;
    // The playtest bot (runBot).
    std::deque<std::string> m_botQueue;
    std::vector<SDL_Event> m_botRelease; // key / button releases, pushed next frame
    vec2 m_botMouse{0.0f};
    int m_botScrolls = 0;
};

} // namespace

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--selftest")) opt.selftest = true;
        else if (!std::strcmp(argv[i], "--debug-state") && i + 1 < argc) opt.debugState = argv[++i];
        else if (!std::strcmp(argv[i], "--shots") && i + 1 < argc) opt.shotDir = argv[++i];
        else if (!std::strcmp(argv[i], "--perf")) opt.perf = true;
        else if (!std::strcmp(argv[i], "--hot-reload")) opt.hotReload = true;
    }
    AppConfig cfg;
    cfg.assetsFolder = "lamplit_assets"; // bin/ is shared by every app: sd_add_assets in CMakeLists.txt
    cfg.window.title = "Lamplit";
    if (opt.hotReload) cfg.hotReload = true;
    cfg.window.width = 1600;
    cfg.window.height = 900;
    // The playtest steps fixed 1/60 s frames (like --frames, which can still override
    // this) so its pace doesn't depend on how fast the machine renders; it quits itself.
    if (opt.debugState == "playtest") cfg.maxFrames = 100000;
    cfg.orgName = "Standard";
    // Selftest and debug states save into their own folders, never over the player's save.
    cfg.appName = opt.selftest ? "Lamplit-selftest" : !opt.debugState.empty() ? "Lamplit-debug" : "Lamplit";
    Application app(cfg, argc, argv);
    app.setDebugOverlayVisible(false);
    app.setScene(std::make_unique<LamplitScene>(opt));
    return app.run(); // the selftest's app.quit(0 / 1)
}
