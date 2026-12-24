#include "YardScene.h"
#include "core/Profile.h"
#include "HomeScene.h"
#include "ItemUi.h"
#include "Looks.h"
#include "RaidScene.h"
#include "SessionLog.h"
#include "UiSounds.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cstdio>
#include <random>

namespace wl {

int g_exitCode = 0;

// A pale tile with a line every metre and a fainter one every half: distances read at a glance.
TextureRef gridTexture(Renderer& r) {
    constexpr u32 n = 256;
    Image img;
    img.width = img.height = n;
    img.pixels.resize(static_cast<size_t>(n) * n * 4);
    for (u32 y = 0; y < n; ++y) {
        for (u32 x = 0; x < n; ++x) {
            const auto from = [](u32 v) { return std::min(v, n - 1 - v); };
            const auto half = [](u32 v) { return v > n / 2 ? v - n / 2 : n / 2 - v; };
            float c = 0.80f;
            if (((x / (n / 2)) ^ (y / (n / 2))) & 1u) c = 0.76f;
            if (std::min(half(x), half(y)) < 1) c = 0.68f;
            if (std::min(from(x), from(y)) < 2) c = 0.50f;
            const auto v = static_cast<u8>(c * 255.0f);
            const size_t i = (static_cast<size_t>(y) * n + x) * 4;
            img.pixels[i] = img.pixels[i + 1] = img.pixels[i + 2] = v;
            img.pixels[i + 3] = 255;
        }
    }
    return r.createTexture(img, true);
}

namespace {
// Through SDL, whose paths are UTF-8 on every system.
std::string readFile(const std::string& path) {
    size_t size = 0;
    char* data = static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
    std::string text = data ? std::string(data, size) : std::string();
    SDL_free(data);
    return text;
}

constexpr float kUseHold = 0.35f; // placeholder: s that X is held on a gamepad to use something

} // namespace

// --- Setting up -----------------------------------------------------------------------------

void yardLook(Scene& scene) {
    scene.app().renderer().settings().motionBlur = false;
    scene.camera.nearPlane = 0.1f; // keeps close faces apart further off; the camera stays 0.2 m from walls
    scene.camera.farPlane = 1800.0f;
    Environment& e = scene.environment;
    applySky(skyLook({}), e);
    // One capture of the yard is enough: following the camera would redraw it as you run.
    e.probeFollowsCamera = false;
    e.probePosition = vec3(-14.0f, 6.0f, 9.0f);
}

void yardArt(Renderer& r, Art& art, bool pass02) {
    art.make = [&r](const MeshData& d) { return r.createMesh(d); };
    art.grid = gridTexture(r);
    art.cube = r.createMesh(primitives::cube());
    art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
    art.cylinder = r.createMesh(Art::tube(0.5f, 20));
    art.wheel = r.createMesh(Art::tyre(20));
    art.cone = r.createMesh(Art::tube(0.0f, 20));
    art.loadModels(r, pass02);
}

void YardScene::onEnter() {
    if ((m_options.shot >= 17 && m_options.shot <= 22) || (m_options.shot >= 28 && m_options.shot <= 35)) m_options.gadgets = true; // staged moments of theirs
    app().setDebugOverlayVisible(false); // F3 brings the engine stats back
    Renderer& r = app().renderer();
    yardLook(*this);
    loadTuning(m_tuning);
    if (!m_options.selftest) loadSettings(app(), m_tuning);
    loadGraphics();
    m_sounds.build(&app().jobs()); // meanwhile
    m_art.dress = looks();
    yardArt(r, m_art, m_options.pass02);

    m_sim = &makeSim(m_options.selftest || m_options.shot >= 0 ? 1u : std::random_device{}());
    if (m_options.gadgets && !m_sim->gadgetsOn()) m_sim->tryGadgets();
    loadGunLevels(assets::readText("data/gun_levels.json").value_or(std::string()));
    loadGunMods(assets::readText("data/gun_mods.json").value_or(std::string()));
    if (!m_sim->field()) m_show.build(world(), m_art); // after the ways are baked: no robot comes here
    if (m_options.greyPlayer) m_art.player = nullptr;
    m_player.build(world(), m_art);
    m_parts.build(world(), m_art, m_player);
    m_effects.build(world(), m_art);
    m_effects.water(fluids());
    m_effects.marks().build(world(), r);
    m_weather.build(*this, m_art);
    m_weather.hold(m_options.weather, m_options.skyAt);
    m_screenFx.build(*this);
    if (!m_options.screen.empty() && !m_screenFx.hold(m_options.screen)) SD_WARN("--screen: there is no '{}'", m_options.screen);
    useGraphics();
    if (m_options.gadgets) {
        m_gadgetView.build(world(), physics(), m_art);
        m_lineView.build(world(), m_art);
    }
    m_rocketView.build(world(), m_art);
    m_gantryView.build(world(), m_art);
    m_signs.build(r);
    if (std::string error; m_soundscape.load(assets::path("audio"), &error, &app().jobs())) m_sounds.use(m_soundscape.bank());
    else SD_WARN("no recorded sounds: {}", error);
    m_sounds.finish();
    m_sounds.setVolume(m_tuning.controls.volume);
    useArt(*this);
    m_soundscape.setVolume(m_tuning.controls.volume);
    applyUiLook(ui(), "fonts");
    m_hud.build(*this);
    buildMenus();
    opened();
}

Dress YardScene::looks() const { return dressFrom(m_options.looks); }

Sim& YardScene::makeSim(u32 seed) {
    m_yardSim = std::make_unique<Sim>(world(), physics(), navigation(), m_tuning, m_art, seed);
    return *m_yardSim;
}

void YardScene::opened() {
    watchTuning();
    if (m_options.shot > 0) stage();
    else if (m_options.selftest) play(Area::Range);
    else if (m_options.area >= 0) play(static_cast<Area>(std::min(m_options.area, static_cast<int>(Area::Count) - 1)));
    else openMenu(true);
    if (m_options.graphicsPage) {
        openMenu(m_options.shot <= 0);
        (m_options.shot <= 0 ? m_mainMenu : m_pauseMenu).showGraphics(true);
    }
    if (m_options.bench) {
        play(Area::Range);
        openParts();
    }
}

void YardScene::onExit() {
    if (m_showGpu) app().renderer().setGpuTiming(false);
    m_soundscape.stop(app().audio());
    for (const WatchId id : m_watches) app().assetWatcher().unwatch(id);
    app().setTimeScale(1.0f);
    app().window().setRelativeMouse(false);
}

void YardScene::buildMenus() {
    MenuActions a;
    a.resume = [this] { closeMenus(); };
    a.restart = [this] { play(m_sim->area()); };
    a.quit = [this] {
        SessionLog::reason("Quit in the menu");
        app().quit();
    };
    a.toMenu = [this] { openMenu(true); };
    a.go = [this](Area area) { play(area); };
    a.game = [this]() -> MenuGame {
        if (m_options.shot >= 0) return {}; // a picture is the same on every machine
        std::string note;
        if (!m_campaign) {
            Campaign::Data data;
            if (!data.load(&note)) throw std::runtime_error("the game's files: " + note);
            m_campaign = std::make_shared<Campaign>(app().saves(), std::move(data));
            m_campaign->seed = m_options.seed;
        }
        m_gameNote.clear();
        switch (m_campaign->open(&note)) {
        case Campaign::File::None: return {};
        case Campaign::File::Refused: return {.there = true, .error = "Your game can't be read, and is left as it is: " + note + ". A new game puts it aside."};
        default: m_gameNote = note; return {.there = true, .where = m_campaign->where()};
        }
    };
    a.goOn = [this] { enterGame(m_gameNote); };
    a.newGame = [this] {
        if (std::string error; !m_campaign->startNew(&error)) return m_mainMenu.showError(error);
        if (!Campaign::teaches) {
            m_campaign->first.skip();
            if (std::string error; !m_campaign->save(&error)) return m_mainMenu.showError(error);
        }
        enterGame(m_campaign->first.due() ? "A new game. Go out when you are ready: the town has a job for you." : "A new game. Pack what you own, or go out with the free kit: it is always there.");
    };
    a.raid = [this] { app().setScene(std::make_unique<RaidScene>(RaidOptions{.graphics = m_options.graphics})); };
    a.home = [this] {
        const Options back{.gadgets = m_options.gadgets, .panel = m_options.panel, .graphics = m_options.graphics};
        app().setScene(std::make_unique<HomeScene>(Options{.graphics = m_options.graphics}, HomeOptions{.on = true, .back = [back] { return std::make_unique<YardScene>(back); }}));
    };
    a.settings = [this] { openSettings(); };
    a.graphics = graphicsActions();
    a.panel = m_options.panel;
    a.gadgets = m_options.gadgets;
    useUiSounds(*this, m_tuning.controls.volume); // for every page of the yard and the raid
    m_mainMenu.build(*this, true, a);
    m_pauseMenu.build(*this, false, a);
    m_mainMenu.show(false);
    m_pauseMenu.show(false);
    m_partsPage.build(*this, m_art.gunArt,
                      {.guns = [this] {
                           std::vector<SheetGun> all;
                           for (int g = 0; g < kWeaponCount; ++g) {
                               if (!m_sim->guns().has(g) && g != m_partsGun) continue;
                               SheetGun gun{g, g, m_sim->loadout().level(g), {}, {}};
                               for (size_t s = 0; s < kSlotCount; ++s)
                                   if (const GunMod* mod = m_sim->loadout().fitted(g, static_cast<GunSlot>(s))) gun.mods.push_back(mod->id);
                               all.push_back(std::move(gun));
                           }
                           return all;
                       },
                       .fit = [this](int gun, GunSlot slot, const std::string& id, std::string* why) { return m_sim->fitPart(gun, slot, id, why); },
                       .close = [this] { closeMenus(); },
                       .takesTime = true});
    m_partBar.build(ui());
}

// Where the game is: in a raid, or in High Staithe.
void YardScene::enterGame(const std::string& notice) {
    if (m_campaign->out()) app().setScene(std::make_unique<RaidScene>(RaidOptions{.panel = m_options.panel, .graphics = m_options.graphics, .game = m_campaign}));
    else app().setScene(std::make_unique<HomeScene>(Options{.gadgets = true, .panel = m_options.panel, .graphics = m_options.graphics}, HomeOptions{.on = true, .game = m_campaign, .notice = notice}));
}

// --- Gun mods -------------------------------------------------------------------------------

void YardScene::loadGunMods(const std::string& text) {
    GunModCatalog catalog = m_sim->loadout().catalog();
    std::string error;
    const bool ok = parseGunMods(catalog, text, &error);
    if (ok && !m_watches.empty()) m_partsPage.sheet().setCatalog(catalog);
    if (ok) m_sim->setGunMods(std::move(catalog));
    else SD_WARN("{}", error);
    m_notice = !ok ? error : m_watches.empty() ? std::string() : "gun_mods.json loaded"; // not at the start
    for (size_t at = 0; ok && at < m_options.mods.size();) { // --mods, once
        const size_t end = std::min(m_options.mods.find(',', at), m_options.mods.size());
        const std::string id = m_options.mods.substr(at, end - at);
        if (const int gun = weaponOf(id); gun >= 0) m_partsGun = gun;
        else if (!m_sim->startWith(id)) SD_WARN("--mods: there is no gun mod '{}'", id);
        at = end + 1;
    }
    if (ok) m_options.mods.clear();
    if (m_partsPage.visible()) m_partsPage.sheet().say(m_notice, !ok);
}

void YardScene::loadGunLevels(const std::string& text) {
    GunLevels levels;
    std::string error;
    if (!parseGunLevels(levels, text, &error)) {
        m_notice = error;
        SD_WARN("{}", error);
        return;
    }
    m_sim->setGunLevels(std::move(levels));
    if (!m_watches.empty()) m_notice = "gun_levels.json loaded";
}

void YardScene::openParts() {
    if (!m_sim->alive()) return;
    m_partsPage.show(m_partsGun >= 0 ? m_partsGun : m_sim->guns().current());
    m_partsHealth = m_sim->health();
    m_hud.setVisible(false);
    app().window().setRelativeMouse(false);
}

// The numbers can be changed in assets/data while the game runs, in Release too.
void YardScene::watchTuning() {
    AssetWatcher& w = app().assetWatcher();
    w.setEnabled(true);
    for (const char* file : {"movement", "weapons", "robots", "gadgets"}) {
        const std::string path = std::string("data/") + file + ".json";
        m_watches.push_back(w.watch(path, [this, path, name = std::string(file)] {
            std::string error;
            const bool ok = parseTuning(m_tuning, name, readFile(assets::path(path)), &error);
            if (name == "movement" && !m_options.selftest) loadSettings(app(), m_tuning); // your own mouse speed wins over the file
            m_notice = ok ? name + ".json loaded" : name + ".json has a mistake: " + error;
            if (!ok) SD_WARN("{}: {}", path, error);
            if (m_partsPage.visible()) m_partsPage.sheet().say(m_notice, !ok);
        }));
    }
    m_watches.push_back(w.watch("data/gun_levels.json", [this] { loadGunLevels(readFile(assets::path("data/gun_levels.json"))); }));
    m_watches.push_back(w.watch("data/gun_mods.json", [this] { loadGunMods(readFile(assets::path("data/gun_mods.json"))); }));
}

void YardScene::openSettings() {
    m_settings.open(*this, m_tuning, {.changed = [this] {
                                          m_sounds.setVolume(m_tuning.controls.volume);
                                          m_soundscape.setVolume(m_tuning.controls.volume);
                                      },
                                      .keep = !m_options.selftest && m_options.shot < 0});
}

// Pictures, self-tests and anything with counted frames show the defaults, never the player's own.
void YardScene::loadGraphics() {
    m_graphics = m_ownGraphics = {};
    if (!m_options.selftest && m_options.shot < 0 && app().config().maxFrames <= 0) {
        std::string problem;
        const std::string path = settingsPath(app());
        m_graphics = m_ownGraphics = readGraphics(path.empty() ? std::string() : readFile(path), &problem);
        if (!problem.empty()) SD_WARN("settings.json, graphics: {}. The defaults are used for that.", problem);
    }
    if (m_options.graphics) m_graphics = *m_options.graphics;
}

void YardScene::useGraphics() {
    applyGraphics(m_graphics, app().renderer());
    m_effects.setDetail(m_graphics.effects);
    m_mist.setDetail(m_graphics.effects);
    m_weather.setDetail(m_graphics.effects, m_graphics.weather);
    m_screenFx.setGraphics(m_graphics);
}

void YardScene::setGraphics(const GraphicsSettings& g) {
    m_graphics = g;
    useGraphics();
}

GraphicsActions YardScene::graphicsActions() {
    GraphicsActions a;
    a.now = [this] { return m_graphics; };
    a.set = [this](const GraphicsSettings& g) {
        setGraphics(g);
        m_options.graphics.reset(); // chosen here: from now on it is the player's own
        m_ownGraphics = g;
        saveGraphics();
    };
    a.support = [this] { return GraphicsSupport{app().renderer().dlssSupported(), app().renderer().rayTracingSupported()}; };
    return a;
}

void YardScene::saveGraphics() {
    if (m_options.selftest || m_options.shot >= 0) return;
    const std::string path = settingsPath(app());
    if (path.empty()) return;
    Json out = Json::parse(readFile(path), nullptr, false, true); // the other settings are in there too (SettingsPage.h)
    if (!out.is_object()) out = Json::object();
    out["Graphics"] = writeGraphics(m_ownGraphics);
    const std::string text = out.dump(2) + "\n";
    if (!SDL_SaveFile(path.c_str(), text.data(), text.size())) SD_WARN("settings not saved: {}", SDL_GetError());
}

// --- Menus ----------------------------------------------------------------------------------

void YardScene::clearShow() {
    m_effects.clear();
    m_weather.clear();
    m_screenFx.clear();
    m_gadgetView.clear();
    m_rocketView.clear();
    m_gantryView.clear();
    m_signs.clear();
    m_shown.clear();
    m_marks.clear();
    m_soundscape.arrive(app().audio());
}

void YardScene::play(Area a) {
    m_sim->start(a);
    clearShow();
    closeMenus();
}

void YardScene::openMenu(bool mainMenu) {
    m_mainMenu.show(mainMenu);
    m_pauseMenu.show(!mainMenu);
    m_hud.setVisible(false);
    m_player.setVisible(!mainMenu);
    m_parts.setVisible(!mainMenu);
    app().setTimeScale(0.0f);
    app().window().setRelativeMouse(false);
}

void YardScene::closeMenus() {
    m_settings.close();
    m_mainMenu.show(false);
    m_pauseMenu.show(false);
    m_partsPage.hide();
    m_hud.setVisible(true);
    m_player.setVisible(true);
    app().setTimeScale(1.0f);
    takeMouse();
}

void YardScene::takeMouse() {
    app().window().setRelativeMouse(!m_options.selftest && m_options.shot < 0);
    // What was pressed in the menu stays there: the click, B to go back, Alt+Tab.
    Input& in = app().input();
    in.consumeStepEdges();
    m_crouchWas = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_input = {};
    m_sim->gadgetInput = {.cancel = true};
    m_sim->lineInput = {.cancel = true};
    m_fireReady = false;
    m_sprintOn = m_aimOn = false;
}

// --- Devices --------------------------------------------------------------------------------

void YardScene::gather() {
    const u64 frame = app().timing().frameIndex;
    if (m_gathered == frame) return;
    m_gathered = frame;
    if (menuOpen() || m_options.shot > 0) return; // a staged moment keeps its own input
    Input& in = app().input();
    if (m_partsPage.visible()) { // the game goes on behind the page, with the hands on the gun
        const bool low = m_input.crouchHeld;
        m_input = {};
        m_input.crouchHeld = low;
        m_sim->lineInput = {.cancel = true};
        return;
    }
    const ControlSettings& c = m_tuning.controls;
    const float dt = math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);

    // Down and up again within one frame still counts: the engine remembers it until the next step.
    auto tapped = [&in](auto button) { return in.pressed(button) || in.pressedSinceLastStep(button); };

    // --- Move ---
    const vec2 stick = in.leftStick();
    vec2 move(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + stick.x, in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W) - stick.y);
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    m_input.move = move;
    const bool sprintKey = in.held(SDL_SCANCODE_LSHIFT);
    if (c.sprintToggle ? in.pressed(SDL_SCANCODE_LSHIFT) || in.pressed(SDL_GAMEPAD_BUTTON_LEFT_STICK) : in.pressed(SDL_GAMEPAD_BUTTON_LEFT_STICK))
        m_sprintOn = !m_sprintOn; // a stick click can't be held while steering, so it always stays on
    if (move.y < 0.3f) m_sprintOn = false;
    m_input.sprint = m_sprintOn || (!c.sprintToggle && sprintKey);

    m_input.jumpHeld = in.held(SDL_SCANCODE_SPACE) || in.held(SDL_GAMEPAD_BUTTON_SOUTH);
    m_input.jumpPressed |= tapped(SDL_SCANCODE_SPACE) || tapped(SDL_GAMEPAD_BUTTON_SOUTH);
    m_input.rollPressed |= tapped(SDL_SCANCODE_LALT) || tapped(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    const bool crouch = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_input.crouchHeld = crouch;
    m_input.holdToCrouch = c.crouchHold;
    m_input.crouchPressed |= (crouch && !m_crouchWas) || tapped(SDL_SCANCODE_LCTRL) || tapped(SDL_SCANCODE_C) || tapped(SDL_GAMEPAD_BUTTON_EAST);
    m_crouchWas = crouch;

    // --- Gun ---
    const bool aim = in.held(MouseButton::Right) || in.leftTrigger() > 0.3f;
    if (c.aimToggle && aim && !m_aimWas) m_aimOn = !m_aimOn;
    m_aimWas = aim;
    m_input.aim = c.aimToggle ? m_aimOn : aim;
    const bool trigger = in.held(MouseButton::Left) || in.rightTrigger() > 0.3f;
    if (!trigger) m_fireReady = true;
    const bool fire = trigger && m_fireReady;
    m_input.fireHeld = fire;
    m_input.firePressed |= (fire && !m_fireWas) || (m_fireReady && tapped(MouseButton::Left));
    m_fireWas = fire;
    // D-pad down: tapped it is a bandage, held a stim. Without a stim it is a bandage at once.
    const float heldDown = m_healHold;
    m_healHold = in.held(SDL_GAMEPAD_BUTTON_DPAD_DOWN) ? m_healHold + dt : 0.0f;
    const bool stims = m_sim->stims() > 0;
    m_input.healPressed |= tapped(SDL_SCANCODE_H) || (stims ? in.released(SDL_GAMEPAD_BUTTON_DPAD_DOWN) && heldDown < kUseHold : tapped(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    m_input.stimPressed |= tapped(SDL_SCANCODE_J) || (stims && heldDown < kUseHold && m_healHold >= kUseHold);
    // X: tapped it reloads, held it uses what is in front of you.
    const float held = m_useHold;
    m_useHold = in.held(SDL_GAMEPAD_BUTTON_WEST) ? m_useHold + dt : 0.0f;
    const bool usesX = m_options.gadgets && held >= kUseHold;
    m_input.reloadPressed |= tapped(SDL_SCANCODE_R) || (in.released(SDL_GAMEPAD_BUTTON_WEST) && !usesX);
    if (m_options.gadgets) {
        GadgetInput& g = m_sim->gadgetInput;
        g.held = in.held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        // Leaving the window lets go of every key before the pause menu is there: that is not a throw.
        g.cancel |= m_hadFocus && !m_options.selftest && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0;
        for (int i = 0; i < kGadgetCount; ++i) {
            const Key key = static_cast<Key>(SDL_SCANCODE_4 + i);
            if (tapped(key)) g.select = i;
            g.held |= in.held(key) || tapped(key); // a tap within one frame still throws
        }
        g.cycle |= tapped(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        g.usePressed |= tapped(SDL_SCANCODE_E) || (held < kUseHold && m_useHold >= kUseHold);
        // The line gun the same way. In the pack F is for half a stack, and the stick scrolls.
        LineInput& l = m_sim->lineInput;
        l.held = in.held(SDL_SCANCODE_F) || tapped(SDL_SCANCODE_F) || in.held(SDL_GAMEPAD_BUTTON_RIGHT_STICK) || tapped(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
        l.cancel |= g.cancel || handsFull();
    }
    for (int i = 0; i < kYardGuns; ++i) // in a raid the two guns you carry, wherever they are in the line-up
        if (tapped(static_cast<Key>(SDL_SCANCODE_1 + i))) m_input.selectWeapon = m_sim->guns().onKey(i);
    if (in.wheelDelta() != 0.0f) m_input.cycleWeapon = in.wheelDelta() < 0.0f ? 1 : -1;
    if (in.pressed(SDL_GAMEPAD_BUTTON_NORTH)) m_input.cycleWeapon = 1;
    if (in.pressed(SDL_SCANCODE_Q) || in.pressed(SDL_GAMEPAD_BUTTON_DPAD_UP)) m_sim->swapShoulder();

    // --- Look: raw mouse counts, and the stick with a soft start ---
    const float zoom = math::lerp(1.0f, c.aimSensitivity, m_sim->guns().aimBlend()) * m_sim->aimedTurn();
    constexpr float kDegreesPerCount = 0.05f;
    vec2 turn = m_options.selftest ? vec2(0.0f) : vec2(in.mouseDelta().x, -in.mouseDelta().y) * (kDegreesPerCount * c.sensitivity * zoom);
    const vec2 right = in.rightStick();
    const float amount = glm::length(right);
    if (amount > 0.0f) turn += vec2(right.x, -right.y) * (std::min(amount, 1.0f) * c.stickSpeed * zoom * dt);
    if (c.invertY) turn.y = -turn.y;
    m_sim->look(turn, m_input.fireHeld, dt);
}

void YardScene::fixedUpdate(float dt) {
    gather();
    if (menuOpen()) return;
    if ((m_options.shot >= 17 && m_options.shot <= 22) || m_options.shot == 26 || (m_options.shot >= 28 && m_options.shot <= 35)) stageStep();
    if (m_options.selftest) selftestStep();
    m_sim->step(m_input, dt);
    stepped();
}

void YardScene::stepped() {
    if (m_options.shot <= 0)
        m_input.jumpPressed = m_input.crouchPressed = m_input.rollPressed = m_input.firePressed = m_input.reloadPressed = false;
    m_input.healPressed = m_input.stimPressed = false;
    m_input.selectWeapon = -1;
    m_input.cycleWeapon = 0;
    if (!m_sim->notice.empty()) m_notice = std::exchange(m_sim->notice, std::string());
    m_shown.insert(m_shown.end(), m_sim->fx.begin(), m_sim->fx.end());
    m_marks.insert(m_marks.end(), m_sim->marks.begin(), m_sim->marks.end());
    m_sim->fx.clear();
    m_sim->marks.clear();
}

void YardScene::update(float dt) {
    (void)dt;
    gather();
    Input& in = app().input();
    const float real = math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
    // Pause when you leave the window (Alt+Tab, minimise).
    const bool focus = (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const bool left = m_hadFocus && !focus && !m_options.selftest && m_options.shot < 0;
    m_hadFocus = focus;
    const bool escape = left || in.pressed(SDL_SCANCODE_ESCAPE) || in.pressed(SDL_GAMEPAD_BUTTON_START);
    if (m_partsPage.visible()) {
        // Walking off, a hit or going down closes the page; the change itself goes on by its own rules.
        bool off = escape || !m_sim->alive() || m_sim->health() < m_partsHealth - 0.01f;
        for (const SDL_Scancode key : {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D}) off |= in.pressed(key);
        m_partsHealth = m_sim->health();
        if (off) closeMenus();
    } else if (escape && !menuOpen()) {
        openMenu(false);
    }
    if (!keysTaken() && (in.pressed(SDL_SCANCODE_G) || (!m_sim->gadgetsOn() && !menuOpen() && !m_partsPage.visible() && in.pressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT)))) {
        if (m_partsPage.visible()) closeMenus();
        else if (!menuOpen()) openParts();
    }
    if (restarts() && in.pressed(SDL_SCANCODE_F5) && !m_mainMenu.visible()) play(m_sim->area());
    if (testKeys() && in.pressed(SDL_SCANCODE_F2)) { // nothing, frames a second, and the graphics card's time too (measuring it costs a little)
        m_showGpu = m_showInfo && !m_showGpu;
        m_showInfo = m_showGpu || !m_showInfo;
        app().renderer().setGpuTiming(m_showGpu);
    }
    if (testKeys() && in.pressed(SDL_SCANCODE_F4)) {
        m_tuning.motion.fluid = !m_tuning.motion.fluid;
        m_notice = m_tuning.motion.fluid ? "New movement (F4 switches)" : "Movement as in version 3 (F4 switches)";
    }
    if (testKeys() && in.pressed(SDL_SCANCODE_F6)) {
        m_tuning.reload.fresh = !m_tuning.reload.fresh;
        m_notice = m_tuning.reload.fresh ? "New reload (F6 switches)" : "Reload as in version 4 (F6 switches)";
    }
    if (m_options.selftest && m_pauseMenu.visible()) {
        // The settings open over it, and closing them leads back to it.
        if (UiNode* set = ui().find("pause/settings")) set->click();
        m_paused = m_settings.visible();
        m_settings.close();
        m_paused = m_paused && m_pauseMenu.visible();
        closeMenus();
    }
    m_mainMenu.update(real);
    m_pauseMenu.update(real);
    if (m_partsPage.visible() && m_sim->motor().state() == MoveState::Ground && m_sim->motor().horizontalSpeed() < 0.1f)
        if (const GunMod* mod = m_sim->loadout().catalog().find(std::exchange(m_options.swap, {}))) { // --swap, once you stand
            m_partsPage.sheet().look(mod->slot);
            m_partsPage.sheet().choose(mod->id);
        }
    m_partsPage.update(m_sim->partChange(), m_sim->partProgress(), real);
    m_partBar.update(m_sim->partChange(), m_sim->loadout(), m_sim->partProgress(), menuOpen() || m_partsPage.visible() || partsShown());
}

// --- Drawing --------------------------------------------------------------------------------

vec2 YardScene::toScreen(const vec3& p) const {
    auto& window = const_cast<YardScene*>(this)->app().window();
    const vec2 size(static_cast<float>(window.width()), static_cast<float>(window.height()));
    const vec4 c = camera.projection(size.x / std::max(size.y, 1.0f)) * camera.view() * vec4(p, 1.0f);
    if (c.w <= 0.01f) return size * 0.5f;
    return {(c.x / c.w * 0.5f + 0.5f) * size.x, (0.5f - c.y / c.w * 0.5f) * size.y};
}

std::optional<vec2> YardScene::inFront(const vec3& p) const {
    if (glm::dot(p - camera.position, camera.rotation * vec3(0, 0, -1)) < 0.15f) return {};
    return toScreen(p);
}

// As the camera has it, so that a mark on a scale stands over the thing in the picture; but what is beside you or at your
// back is where your body has it, or the camera behind you would call it ahead.
float YardScene::bearing(const vec3& p) const {
    const vec3 d = p - m_view.feet;
    const float near = math::saturate((glm::length(vec2(d.x, d.z)) - 2.0f) / 5.0f);
    const vec3 to = p - glm::mix(m_view.feet, m_view.eye, near * near * (3.0f - 2.0f * near));
    return std::atan2(glm::dot(to, yawRight(m_view.yaw)), glm::dot(to, yawForward(m_view.yaw)));
}

bool YardScene::inSight(int id, const vec3& p) {
    constexpr int kLooks = 3; // rays a frame, for those that are known; a new one is looked up at once
    const std::optional<vec2> at = inFront(p);
    const vec2 size(static_cast<float>(app().window().width()), static_cast<float>(app().window().height()));
    if (!at || at->x < 0.0f || at->y < 0.0f || at->x > size.x || at->y > size.y) {
        m_sights.erase(id);
        return false;
    }
    const auto known = m_sights.find(id);
    if (known != m_sights.end() && (id < m_lookFrom || m_looks >= kLooks)) return known->second;
    if (known != m_sights.end() && ++m_looks == kLooks) m_lookFrom = id + 1;
    const vec3 to = p - camera.position;
    const float far = glm::length(to);
    const bool clear = !physics().raycast(Ray{camera.position, to / std::max(far, 0.01f)}, far - 0.05f, kLayerWorld) && m_sim->smoke().through(camera.position, p) < 2.0f;
    m_sights[id] = clear;
    return clear;
}

std::string YardScene::useKey(bool tap) const {
    return const_cast<YardScene*>(this)->app().input().lastDevice() != InputDevice::Gamepad ? "E" : tap ? "X" : "Hold X";
}

void YardScene::draw(float alpha, float dt) {
    if (m_mainMenu.visible()) {
        // A slow look round the yard behind the menu.
        m_menuTime += math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
        const float a = 0.9f + m_menuTime * 0.03f;
        camera.position = vec3(std::cos(a) * 58.0f, 26.0f, std::sin(a) * 46.0f);
        camera.fovY = math::radians(50.0f);
        camera.lookAt(vec3(0.0f, 0.0f, -4.0f));
        return;
    }
    const PlayerMotor& motor = m_sim->motor();
    const CameraPose c = m_sim->camera(alpha);
    m_effects.seenFrom(camera.position); // as last drawn: pictures of a place are taken from elsewhere
    camera.position = c.eye;
    camera.rotation = c.rotation();
    camera.fovY = math::radians(c.fov);
    if (m_options.beside) { // level with the chest, a little way off
        const float a = m_sim->yaw() + math::radians(*m_options.beside);
        const vec3 at = motor.feet() + vec3(0, 1.25f, 0);
        camera.position = at - 2.6f * yawForward(a) + vec3(0, 0.25f, 0);
        camera.fovY = math::radians(45.0f);
        camera.lookAt(at);
    }
    m_view = {motor.feet(alpha), c.eye, c.yaw, alpha};

    PlayerPose p = playerPose(*m_sim, alpha);
    dress(p);
    p.cameraDistance = glm::length(c.eye - c.pivot);
    p.fadeDistance = m_tuning.camera.fadeDistance;
    dressPose(p, alpha);
    m_player.pose(p, dt);
    m_parts.pose(m_player, m_sim->loadout(), m_sim->partChange().id());
    m_effects.marks().feet(*m_sim, m_player.steps(), skyClock().water);

    const vec3 muzzle = GunParts::muzzle(m_player, m_sim->loadout(), m_sim->guns().current());
    {
        SD_PROFILE_SCOPE("Effects");
        m_effects.update(dt); // before the new ones, so a flash is drawn at full strength at least once
    }
    m_sounds.setTail(shotTail());
    m_effects.on(*m_sim);
    for (const FxEvent& e : m_shown) {
        SD_PROFILE_SCOPE("Effects begin");
        m_effects.play(e, muzzle);
        m_screenFx.play(e, camera.position);
        m_sounds.play(app().audio(), e, camera.position);
        if (e.type == Fx::MuzzleFlash || e.type == Fx::RobotMuzzle) m_soundscape.radio().shots();
        if (e.type == Fx::PlayerHit) {
            const vec3 d = e.position - m_view.feet;
            m_hud.hurt(std::atan2(glm::dot(d, yawRight(m_view.yaw)), glm::dot(d, yawForward(m_view.yaw))), e.strength, static_cast<VestTook>(e.value));
        }
        if (e.type == Fx::RobotFall) m_shake = std::max(m_shake, math::saturate(1.0f - glm::length(e.position - motor.feet()) / 15.0f));
    }
    m_shown.clear();
    for (const Mark mark : m_marks) {
        m_hud.mark(mark);
        m_sounds.mark(app().audio(), static_cast<int>(mark));
    }
    m_marks.clear();
    {
        SD_PROFILE_SCOPE("Effects follow");
        m_effects.follow(*m_sim, skyClock().water, dt);
    }
    m_effects.drawBullets(m_sim->bullets(), alpha, muzzle);
    m_effects.drawThreats(m_sim->railLines(), m_sim->shells());
    if (m_options.gadgets) {
        m_gadgetView.update(*m_sim, alpha, dt);
        m_lineView.update(*m_sim, m_player, alpha, dt);
    }
    m_rocketView.draw(m_sim->rockets(), alpha);
    m_gantryView.draw(*m_sim, dt);

    // Heavy things falling nearby: up to 0.6 degrees for 0.3 s, and only if you want it.
    m_shake = std::max(m_shake - dt / 0.3f, 0.0f);
    if (m_shake > 0.0f && m_tuning.controls.shake) {
        const float t = static_cast<float>(app().timing().timeSeconds) * 38.0f, amount = math::radians(0.6f) * m_shake * m_shake;
        camera.rotation = camera.rotation * glm::angleAxis(std::sin(t) * amount, math::kUp) * glm::angleAxis(std::sin(t * 1.31f + 1.0f) * amount, math::kRight);
    }
}

void YardScene::updateHud(float dt) {
    SD_PROFILE_SCOPE("HUD");
    const PlayerMotor& motor = m_sim->motor();
    const GunRack& guns = m_sim->guns();
    auto& window = app().window();
    HudState s;
    s.screen = {static_cast<float>(window.width()), static_cast<float>(window.height())};
    s.heading = -m_view.yaw;
    s.keys = HudKeys::of(app().input().lastDevice() == InputDevice::Gamepad, static_cast<int>(m_sim->gadgets().chosen()));
    s.keys.use = useKey();
    const Sim::Aim aim = m_sim->aim(m_view.alpha);
    s.showAim = !m_sim->stance().gunLowered && !handsFull();
    s.spreadPixels = std::tan(math::radians(m_sim->spread())) / std::tan(0.5f * camera.fovY) * 0.5f * s.screen.y;
    s.aimBlend = guns.aimBlend();
    s.onRobot = aim.onRobot;
    s.onWeak = aim.weak && s.showAim;
    if (!aim.nothing) s.aimMetres = glm::length(aim.point - m_view.feet - vec3(0.0f, 1.4f, 0.0f)); // from your shoulder
    s.blocked = aim.blocked && s.showAim;
    if (s.blocked) s.blockedAt = toScreen(aim.blockedAt);
    for (const auto& r : m_sim->robots()) {
        if (!s.showAim || r->id() != aim.robot || r->dead() || r->kind() == RobotKind::Board || r->kind() == RobotKind::RackPlate) continue;
        HudState::Target t{.id = r->id(), .name = robotName(r->kind()), .metres = metresTo(r->position())};
        t.core = math::saturate(r->body().core / std::max(r->body().maxCore, 1.0f));
        const std::vector<BodyPart>& parts = r->body().parts;
        for (const PartKind kind : {PartKind::Plate, PartKind::Part})
            for (size_t i = 0; i < parts.size(); ++i)
                if (parts[i].kind == kind) t.pieces.push_back({parts[i].broken ? 0.0f : math::saturate(parts[i].health / std::max(parts[i].maxHealth, 1.0f)), kind == PartKind::Plate, static_cast<int>(i) == aim.part});
                else if (parts[i].kind == PartKind::Weak) t.weak = t.weak || !parts[i].broken;
        s.target = std::move(t);
    }
    s.weapon = guns.bare() ? guns.next() : guns.current(); // out of empty hands there is only the one that comes
    s.bare = guns.bare();
    s.level = m_sim->loadout().level(s.weapon);
    s.ammo = guns.ammo(s.weapon);
    s.magazine = guns.weapon(s.weapon).magazine;
    s.reserve = guns.reserve(s.weapon);
    s.automatic = guns.weapon(s.weapon).automatic;
    // The guns by their keys. In the yard you have all there are: the first three keys will do.
    std::vector<int> keys;
    for (int k = 0; k < kWeaponCount; ++k)
        if (guns.onKey(k) >= 0) keys.push_back(k);
    for (const int k : keys) {
        const int g = guns.onKey(k);
        if (g == s.weapon) s.gunKey = k + 1;
        else if (keys.size() <= 3 || k < 3) s.others.push_back({g, m_sim->loadout().level(g), guns.ammo(g), guns.weapon(g).magazine, guns.reserve(g), k + 1});
    }
    s.reload = guns.reloadProgress();
    s.swap = guns.swapProgress();
    s.health = m_sim->health();
    s.maxHealth = m_tuning.health.health;
    s.bandages = m_sim->bandages();
    s.bandage = m_sim->bandageProgress();
    s.bandageGives = m_tuning.health.bandageHeals;
    s.stims = m_sim->field() || m_sim->stims() > 0 ? m_sim->stims() : -1; // the yard has none
    s.stim = m_sim->stimProgress();
    s.vest = m_sim->vest();
    s.maxVest = m_sim->vestMost();
    s.stamina = motor.stamina();
    s.maxStamina = m_tuning.move.staminaMax;
    s.exhausted = motor.exhausted();
    s.alive = m_sim->alive();
    s.noise = m_sim->lastNoise();
    s.loadFactor = motor.loadFactor();
    bool last = true;
    for (const auto& r : m_sim->robots()) {
        if (r->dead() || r->kind() == RobotKind::Board || r->kind() == RobotKind::RackPlate || r->kind() == RobotKind::Dummy) continue;
        if (r->notice() < 0.05f && r->mood() == Mood::Working) continue;
        const vec3 eye = r->eye();
        s.watchers.push_back({bearing(eye), r->notice(), r->mood(), r->warning(), r->kind(), metresTo(r->position()), inSight(r->id(), eye)});
        s.watchers.back().id = r->id();
        if (HudState::Watcher& w = s.watchers.back(); w.inView) // where it is drawn, between two steps of the game
            w.at = inFront(vec3(0.0f, 0.7f, 0.0f) + (r->lamp() != kNullEntity && world().valid(r->lamp()) ? vec3(world().interpolatedWorldMatrix(r->lamp(), m_view.alpha)[3]) : eye));
        if (r->id() >= m_lookFrom) last = false;
    }
    if (last || m_looks < 3) m_lookFrom = 0; // round again
    m_looks = 0;
    // Where the figure is on the screen, so that nothing is drawn across it.
    const vec3 side = camera.rotation * vec3(0.55f, 0.0f, 0.0f); // the gun on the back sticks out
    const mat4 toClip = camera.projection(s.screen.x / std::max(s.screen.y, 1.0f)) * camera.view();
    bool any = false;
    for (const float up : {0.0f, motor.crouched() ? 1.35f : 1.95f}) {
        for (const float to : {-1.0f, 1.0f}) {
            const vec4 c = toClip * vec4(motor.feet() + vec3(0.0f, up, 0.0f) + side * to, 1.0f);
            if (c.w <= 0.05f) continue;
            const vec2 at{(c.x / c.w * 0.5f + 0.5f) * s.screen.x, (0.5f - c.y / c.w * 0.5f) * s.screen.y};
            s.figureFrom = any ? glm::min(s.figureFrom, at) : at;
            s.figureTo = any ? glm::max(s.figureTo, at) : at;
            any = true;
        }
    }
    m_figureFrom = s.figureFrom, m_figureTo = s.figureTo;
    s.area = m_sim->area();
    if (s.area == Area::Show) {
        // Names over the models ahead of you, and a line more for the one you look at.
        // The nearest first: a name that would cover a nearer one is left out.
        const vec3 ahead = camera.rotation * vec3(0, 0, -1);
        std::vector<const Show::Exhibit*> order;
        for (const Show::Exhibit& e : m_show.exhibits())
            if (glm::dot(e.top - camera.position, ahead) > 0.5f) order.push_back(&e);
        std::sort(order.begin(), order.end(), [&](const auto* a, const auto* b) { return glm::length(a->top - camera.position) < glm::length(b->top - camera.position); });
        const vec2 room = vec2(0.075f, 0.075f) * s.screen.y;
        float best = 0.90f;
        int looked = -1;
        for (const Show::Exhibit* e : order) {
            vec2 at = toScreen(e->top);
            at.y = std::max(at.y, 0.09f * s.screen.y); // the Gantry's stays in the picture
            if (std::any_of(s.labels.begin(), s.labels.end(), [&](const auto& l) { return std::abs(l.at.x - at.x) < 1.6f * room.x && std::abs(l.at.y - at.y) < room.y; })) continue;
            const vec3 foot = world().get<Transform>(e->entity).position + vec3(0.0f, 0.3f, 0.0f);
            const float facing = std::max(glm::dot(glm::normalize(e->top - camera.position), ahead), glm::dot(glm::normalize(foot - camera.position), ahead));
            if (facing > best) best = facing, looked = static_cast<int>(s.labels.size());
            s.labels.push_back({at, e->name, e->state, e->more, false});
        }
        if (looked >= 0) s.labels[static_cast<size_t>(looked)].looked = true;
    }
    if (m_options.gadgets && !handsFull()) {
        const Gadgets& g = m_sim->gadgets();
        s.gadgets = true;
        for (int i = 0; i < kGadgetCount; ++i) s.gadgetCounts[static_cast<size_t>(i)] = g.count(static_cast<Gadget>(i));
        s.gadget = static_cast<int>(g.chosen());
        s.gadgetAimed = g.aiming();
        if (g.aiming()) {
            s.gadgetDot = g.chosen() == Gadget::LimpetCharge;
            const bool there = !s.gadgetDot || g.spot(m_sim->hands()).found;
            s.doing = std::string(gadgetName(g.chosen())) + (!there ? ": nothing in reach to stick it to" : s.gadgetDot ? ": let go to stick it on, " : ": let go to throw, ") + (there ? "[" + s.keys.reload + "] to put it away" : "");
        }
        const LineGun& line = m_sim->line();
        s.lineGun = line.has();
        s.lineAimed = line.busy();
        s.lineReady = line.ready();
        s.linesUp = static_cast<int>(line.lines().size());
        if (line.aiming()) {
            const LineAim what = m_sim->lineAim();
            s.atDot = lineSays(what, m_tuning.lineGun.length);
            s.dotWorks = what.works();
            s.doing = "Line gun: let go to fire, [" + s.keys.reload + "] to put it away";
        } else if (line.pulling()) {
            s.linePulls = line.pulled();
            s.doing = "Pulling: stay close and keep it in sight, [" + s.keys.reload + "] to let go";
        } else if (const auto* ride = line.riding()) {
            const std::string jump = s.keys.pad ? "A" : "Space";
            s.doing = std::string(ride->waits ? "Nothing to step onto here. " : "") + "[" + s.keys.use + "] to turn round, [" + jump + "] to let go";
        } else if (m_sim->hands().free && !g.aiming() && !useTaken()) {
            if (const auto thing = m_sim->distractions().ahead(motor.feet(), yawForward(m_sim->yaw()))) {
                const bool cable = thing->kind == BreakKind::Cable;
                s.prompt = {.key = useKey(), .verb = cable ? "Cut" : "Tip", .thing = cable ? "Cable" : "Crate", .more = "Draws machines", .sign = "tool", .at = inFront(thing->at + vec3(0.0f, 0.15f, 0.0f))};
            } else if (line.endInReach(m_sim->lineHands())) {
                s.prompt = {.key = useKey(), .verb = "Take hold of", .thing = "Line", .more = "Along it, hand over hand or gliding", .sign = "tool"};
            }
        }
    }
    s.showBoard = s.area == Area::Range;
    s.board = m_sim->board();
    s.showFps = m_showInfo;
    s.fps = static_cast<float>(app().timing().fps);
    s.frameMs = s.fps > 0.0f ? 1000.0f / s.fps : 0.0f;
    if (m_showInfo) {
        char line[96];
        std::snprintf(line, sizeof(line), "%s  %.1f m/s", motor.sprinting() ? "Sprinting" : motor.state() == MoveState::Ground && motor.crouched() ? "Crouched" : moveStateName(motor.state()),
                      static_cast<double>(motor.horizontalSpeed()));
        s.line = line;
        if (const GpuFrameTiming& gpu = app().renderer().gpuFrameTiming(); m_showGpu && gpu.frame != 0) {
            m_gpuMs = m_gpuMs > 0.0f ? math::damp(m_gpuMs, gpu.gpuMs, 4.0f, dt) : gpu.gpuMs;
            std::snprintf(line, sizeof(line), "Graphics card %.1f ms  ", static_cast<double>(m_gpuMs));
            s.line = line + s.line;
        }
    }
    s.notice = std::exchange(m_notice, std::string());
    s.packOpen = handsFull();
    fillHud(s);
    if (menuOpen() || m_partsPage.visible() || handsFull() || !s.alive) s.prompt = {}; // the key belongs to somebody else
    m_hud.update(s, dt);
}

void YardScene::render(Renderer& renderer, float alpha) {
    const float dt = menuOpen() ? 0.0f : math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
    draw(alpha, dt);
    if (m_options.shot >= 40 && m_options.shot < 60) viewMarks(); // 60 and on: ways out and sites, see RaidScene
    {
        SD_PROFILE_SCOPE("Weather");
        m_weather.update(*this, skyClock(), dt);
    }
    {
        ScreenState s;
        s.playing = !menuOpen();
        s.health = math::saturate(m_sim->health() / std::max(m_tuning.health.health, 1.0f));
        s.alive = m_sim->alive();
        s.underWater = std::max(m_sim->waterAt(camera.position) - camera.position.y, 0.0f);
        s.aim = m_sim->guns().aimBlend();
        s.aimDistance = glm::length(m_sim->aim().point - camera.position);
        m_screenFx.update(*this, s, dt);
    }
    {
        SD_PROFILE_SCOPE("Soundscape");
        m_soundscape.update(app().audio(), *m_sim, soundPlace(), math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f));
    }
    if (!menuOpen() && !m_partsPage.visible()) updateHud(dt);
    Scene::render(renderer, alpha);
    m_signs.update(*m_sim, world(), camera, alpha, dt);
    drawRobotModels(world(), renderer, alpha);
    m_signs.draw(renderer, world(), alpha);
    m_effects.marks().draw(renderer, alpha);
    m_weather.draw(renderer);
    // Thicker in thick air; rain washes it out.
    m_mist.draw(renderer, *m_sim, skyClock().seconds, math::clamp(0.6f + 40.0f * environment.fogDensity, 0.6f, 1.0f) * (1.0f - 0.7f * environment.rain));
    if (m_options.gadgets) m_gadgetView.drawFog(renderer);
}

// --- Screenshots ------------------------------------------------------------------------------

void YardScene::stage() {
    struct Stage { vec3 at; float yaw, pitch; int weapon; bool aim, fire; vec2 move; bool sprint, roll = false, bandage = false; };
    const float east = -0.5f * math::kPi, west = 0.5f * math::kPi;
    const Stage stages[] = {
        {{-54, 0, 17}, east, -0.05f, 0, false, false, {0, 1}, true},          // 1 running the course
        {{-56.5f, 0, -35}, east + 0.02f, 0.0f, 0, true, true, {0, 0}, false}, // 2 firing lane, aiming
        {{-41.5f, 0, -8.5f}, west - 0.5f, 0.03f, 0, false, true, {0, 0}, false}, // 3 face to face with the Drover
        {{22, 0, -10.5f}, east, 0.04f, 1, false, false, {0, 0}, false},       // 4 the arena
        {{34, 0, 19}, east, -0.12f, 0, false, false, {0, 1}, false},          // 5 wading in
        {{-2, 3, 29}, west, -0.1f, 0, false, false, {0, 0}, false},           // 6 on the blocks, second leg
        {{-24.5f, 0, -36.8f}, east, 0.02f, 1, false, false, {0, 0}, false},   // 7 the still Drover, close
        {{-20, 0, 9}, east, -0.1f, 0, false, false, {0, 1}, false, true},     // 8 rolling, over and over
        {{-18, 0, -12}, west + 0.5f, -0.1f, 0, false, false, {0, 0}, false, false, true}, // 9 using a bandage
        {{35, 0, -27}, math::kPi, 0.05f, 0, false, false, {0, 0}, false}, // 10 the arena from its long side
        {{30, 0, -46}, -0.35f, 0.02f, 0, false, true, {0, 0}, false}, // 11 the Bulwark, woken by a shot
        {{2, 0, 43}, math::kPi + 0.05f, 0.12f, 0, false, false, {0, 0}, false}, // 12 the models side by side
        {{9.5f, 0, 47}, math::kPi, -0.05f, 0, false, false, {0, 0}, false},     // 13 the small ones
        {{-4, 0, 45}, math::kPi - 0.45f, 0.22f, 0, false, false, {0, 0}, false}, // 14 the Gantry
        {{17.5f, 0, 43.6f}, math::kPi, -0.15f, 0, false, false, {0, 0}, false}, // 15 the guns
        {{-59.4f, 0, 5}, east, 0.0f, 0, true, false, {0, 0}, false},            // 16 back to a wall: the figure turns glassy
        {{-23.2f, 0, -10.2f}, west - 0.12f, 0.02f, 0, false, false, {0, 0}, false},      // 17 about to throw a bell into the pen
        {{-39.5f, 0, -7.4f}, west - 0.5f, 0.0f, 0, false, false, {0, 0}, false}, // 18 fog between you and the Drover
        {{-22.2f, 0, -37.2f}, east, -0.38f, 0, false, false, {0, 0}, false},     // 19 a limpet on the still Drover
        {{20.1f, 0, -27.9f}, -0.1f, -0.1f, 0, false, false, {0, 0}, false},      // 20 a crate to tip
        {{-36.0f, 0, -13.0f}, west, 0.0f, 0, false, false, {0, 0}, false},       // 21 inside the fog
        {{20.0f, 0, -19.2f}, west + 0.1f, 0.0f, 0, false, false, {0, 0}, false}, // 22 a cable to cut
        {{-30, 0, -66}, west, 0.0f, 0, false, true, {0, 0}, false},             // 23 the Locker down its lane, woken by a shot
        {{-56.4f, 0, -37.6f}, 0.25f, -0.1f, 0, false, false, {0, 0}, false},     // 24 the firing lane
        {{47.0f, 0, 19}, east, 0.55f, 0, false, false, {0, 0}, false},          // 25 in the tank, looking up from under the water
        {{-20, 0, 9}, east, -0.1f, 0, false, false, {0, 0}, false},             // 26 a hit that the vest takes, and stims
        {{-54, 0, 17}, east, -0.05f, 0, false, false, {0, 0}, false},           // 27 the settings, over the main menu
        {{-23.4f, 0, -37.8f}, east, -0.10f, 0, false, false, {0, 0}, false},     // 28 the line gun pulls at a plate of the still Drover
        {{-23.4f, 0, -37.8f}, east, -0.10f, 0, false, false, {0, 0}, false},     // 29 aiming it at the next one
        {{-10.4f, 3, 29}, west, -0.05f, 0, false, false, {0, 0}, false},        // 30 sliding down a line (give it 100 frames)
        {{-10.4f, 3, 29}, west, -0.05f, 0, false, false, {0, 0}, false},        // 31 the same, hand over hand
        {{-23.4f, 0, -37.8f}, east, -0.10f, 0, false, false, {0, 0}, false},     // 32 the line gun from the back into the hands, a plate off, and away again (240 frames)
        {{-35.0f, 0, -7.4f}, west, -0.05f, 0, false, false, {0, 0}, false},      // 33 the Drover in the pen trips over the line (240 frames)
        {{-10.4f, 3, 29}, west, -0.05f, 0, false, false, {0, 0}, false},        // 34 all the way down a line (240 frames)
        {{-10.4f, 3, 29}, west, -0.05f, 0, false, false, {0, 0}, false},        // 35 the same, hand over hand (600 frames)
    };
    if (m_options.shot >= 40) return stageMarks();
    const Stage& s = stages[std::clamp(m_options.shot, 1, static_cast<int>(std::size(stages))) - 1];
    play(m_sim->yard().areaAt(s.at));
    m_sim->motor().teleport(s.at);
    m_sim->setLook(s.yaw, s.pitch);
    m_input.move = s.move;
    m_input.sprint = s.sprint;
    m_input.rollPressed = s.roll;
    m_input.healPressed = s.bandage;
    if (s.bandage) m_sim->setHealth(35.0f);
    m_input.aim = s.aim;
    m_input.fireHeld = m_input.firePressed = s.fire;
    m_input.selectWeapon = s.weapon;
    if (m_options.shot == 27) openMenu(true), openSettings();
}

// These moments go on: one step at a time, so they are the same on a slow machine.
void YardScene::stageStep() {
    GadgetInput& g = m_sim->gadgetInput;
    const int t = m_stageStep++;
    if (t == 0) m_tuning.gadgets.limpetFuse = 60.0f; // it is still there however long the picture takes
    if (m_options.shot == 17) {
        if (t == 0) g.select = static_cast<int>(Gadget::DecoyBell);
        g.held = t > 2;
    } else if (m_options.shot == 18 && t == 0) {
        m_sim->smoke().add({-44.5f, 0, -10.2f}, m_tuning.gadgets.fogWidth, m_tuning.gadgets.fogGrow, 60.0f);
    } else if (m_options.shot == 19) {
        if (t == 0) {
            g.select = static_cast<int>(Gadget::LimpetCharge);
            for (const auto& r : m_sim->robots())
                if (r->kind() == RobotKind::Dummy) r->hold(-0.6f, 0.1f, false); // its nose stays towards you
        }
        g.held = t > 2 && t < 12;
    } else if (m_options.shot == 26 && t % 30 == 0) { // over and over, so that any picture has it
        Sim::Supplies has = m_sim->supplies();
        has.guns.guns.fill(true);
        has.guns.rounds.fill(120);
        has.stims = 1;
        has.vest = has.vestMost = 50.0f;
        m_sim->supply(has);
        m_sim->context().hurtPlayer(18.0f, m_sim->motor().feet() + vec3(-1, 1, 5));
    } else if (m_options.shot == 28 || m_options.shot == 29) {
        if (t == 0) {
            m_tuning.lineGun.winchTime = 60.0f; // it still pulls however long the picture takes
            for (const auto& r : m_sim->robots())
                if (r->kind() == RobotKind::Dummy) r->hold(0.0f, 0.1f, false);
        }
        if (t == 5) aimLineAt(LineOn::Plate);
        m_sim->lineInput.held = t > 5 && (t < 12 || m_options.shot == 29);
    } else if (m_options.shot == 32) {
        if (t == 0)
            for (const auto& r : m_sim->robots())
                if (r->kind() == RobotKind::Dummy) r->hold(0.0f, 0.1f, false);
        if (t == 40) aimLineAt(LineOn::Plate);
        m_sim->lineInput.held = t > 20 && t < 65;
    } else if (m_options.shot == 33) {
        if (t < 60) m_input.fireHeld = m_input.firePressed = false;
        if (t >= 40 && t < 100 && t % 5 == 0 && m_sim->line().aiming()) m_lineOnIt = aimLineAt(LineOn::Wheel);
        m_sim->lineInput.held = t > 10 && !(t > 60 && m_lineOnIt) && t < 100;
    } else if (m_options.shot >= 30) { // over the gap between the blocks, and there it stays
        LineGunTuning& tune = m_tuning.lineGun;
        if (t == 0 && m_options.shot % 2 == 1) tune.slidesFrom = 90.0f;
        if (t < 5) {
            const vec3 d = glm::normalize(vec3(-17.0f, 2.7f, 29.0f) - m_sim->camera(1.0f).eye);
            m_sim->setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
        m_sim->lineInput.held = t > 5 && t < 10;
        m_lineOnIt |= m_options.shot >= 34 && m_sim->line().riding();
        m_sim->gadgetInput.usePressed = !m_lineOnIt && !m_sim->line().riding() && !m_sim->line().lines().empty();
        if (const auto* ride = m_sim->line().riding(); m_options.shot < 32 && ride && ride->at > 0.45f * m_sim->line().lines().front().length()) tune.handOverHand = tune.slideSpeed = 0.0f;
    } else if (m_options.shot == 21 && t == 0) {
        m_sim->smoke().add(m_sim->motor().feet(), m_tuning.gadgets.fogWidth, m_tuning.gadgets.fogGrow, 60.0f);
    }
}

// Turns to a place that is this to the hook, for the pictures and the self-test.
bool YardScene::aimLineAt(LineOn what) {
    const float yaw = m_sim->yaw(), pitch = m_sim->pitch();
    for (const float step : {0.04f, 0.015f}) // a wheel is small from far away
        for (float down = 0.0f; down < 0.5f; down += step)
            for (float side = 0.0f; side < 0.6f; side += step)
                for (const float to : {side, -side}) {
                    m_sim->setLook(yaw + to, -down);
                    if (m_sim->lineAim().on == what) return true;
                }
    m_sim->setLook(yaw, pitch);
    return false;
}

// --- Self-test --------------------------------------------------------------------------------

// Presses real keys on the real scene and checks what comes out. Counted in fixed steps, so it
// is the same on a slow machine.
void YardScene::selftestStep() {
    // Through SDL's own queue, so they arrive like any other key: on the next frame.
    auto press = [this](SDL_Scancode key, bool down) {
        m_heldUntil = app().timing().frameIndex + 2;
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        SDL_PushEvent(&e);
    };
    auto click = [this](Uint8 button, bool down) {
        m_heldUntil = app().timing().frameIndex + 2;
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = button;
        e.button.down = down;
        SDL_PushEvent(&e);
    };
    // A slow machine takes several steps in one frame: what was pressed has to reach the game before the next step counts.
    if (app().timing().frameIndex < m_heldUntil) return;
    const int t = m_step - m_phaseStart;
    ++m_step;
    auto check = [&](bool ok, const char* what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_failures;
    };
    const auto look = [&] { // LookSwitch.h: it lies over the scene, and says which one in a card of its own
        const UiNode* card = ui().find("picture_look");
        return card ? static_cast<int>(card->value()) : -1;
    };
    auto next = [&] {
        ++m_phase;
        m_phaseStart = m_step;
    };
    auto finish = [&] {
        g_exitCode = m_failures ? 1 : 0;
        SD_INFO("selftest: {}", m_failures ? "FAILED" : "all passed");
        app().quit(g_exitCode);
        m_phase = -1;
    };
    const vec3 feet = m_sim->motor().feet();
    switch (m_phase) {
    case 0: // the firing lane: aim, shoot, reload
        if (t == 0) {
            m_sim->setLook(-0.5f * math::kPi, 0.0f);
            const vec3 d = m_sim->yard().targetSpots[0] + vec3(0, 1.1f, 0) - m_sim->camera(1.0f).eye;
            m_sim->setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
            click(SDL_BUTTON_RIGHT, true);
        }
        if (t == 30) {
            m_before = static_cast<float>(m_sim->guns().ammo());
            click(SDL_BUTTON_LEFT, true);
            m_pressFrame = app().timing().frameIndex;
        }
        // The press arrives with the next frame; the first step of that frame has to fire.
        if (t > 30 && !m_fired) {
            m_fired = static_cast<float>(m_sim->guns().ammo()) < m_before;
            if (!m_fired && app().timing().frameIndex > m_pressFrame) ++m_waited;
        }
        if (t == 60) {
            click(SDL_BUTTON_LEFT, false);
            click(SDL_BUTTON_RIGHT, false);
            check(m_sim->guns().ammo() < static_cast<int>(m_before), "the mouse button fires the rifle");
            check(m_fired && m_waited <= 1, "in the first step after the press");
            check(m_sim->board().hits > 0 && m_sim->board().damage > 0.0f, "and hits the target the dot is on");
            press(SDL_SCANCODE_R, true);
        }
        if (t == 62) press(SDL_SCANCODE_R, false);
        if (t == 64) check(m_sim->guns().reloading(), "R reloads");
        if (t >= 66) { // F6 in the middle of it, there and back; counted in frames, a slow machine takes several steps in one
            const u64 frame = app().timing().frameIndex;
            if (t > 66 && frame < m_pressFrame + 3) break;
            m_pressFrame = frame;
            switch (m_seen++) {
            case 0: case 2: press(SDL_SCANCODE_F6, true); break;
            case 1: check(!m_tuning.reload.fresh, "F6 goes to the old reload"); press(SDL_SCANCODE_F6, false); break;
            default:
                check(m_tuning.reload.fresh, "and back to the new one");
                check(m_sim->guns().reloading(), "in the middle of a reload");
                press(SDL_SCANCODE_F6, false);
                m_seen = 0;
                play(Area::Course);
                next();
            }
        }
        break;
    case 1: // the course: sprint, climb, slide
        if (t == 0) {
            m_before = feet.x;
            press(SDL_SCANCODE_W, true);
            press(SDL_SCANCODE_LSHIFT, true);
        }
        if (t == 50) {
            check(m_sim->motor().sprinting(), "W and Shift sprint");
            press(SDL_SCANCODE_SPACE, true);
        }
        if (t == 20 || t == 30) press(SDL_SCANCODE_F4, true);
        if (t == 22 || t == 32) press(SDL_SCANCODE_F4, false);
        if (t == 26) check(!m_tuning.motion.fluid, "F4 goes to the old movement");
        if (t == 36) check(m_tuning.motion.fluid, "and back to the new one");
        if (t == 4 || t == 10 || t == 56) press(SDL_SCANCODE_L, true);
        if (t == 7 || t == 13 || t == 58) press(SDL_SCANCODE_L, false);
        if (t == 16) check(look() == 2, "L twice shows the third look, also while you run");
        if (t == 38) press(SDL_SCANCODE_O, true);
        if (t == 41) press(SDL_SCANCODE_O, false), check(look() == 1, "O goes back");
        if (t > 50) m_seen |= 1u << static_cast<u32>(m_sim->motor().state());
        if (t == 60) press(SDL_SCANCODE_SPACE, false); // over the first one
        if (t == 110) press(SDL_SCANCODE_SPACE, true);  // and up the second
        if (t == 190) {
            press(SDL_SCANCODE_SPACE, false);
            check(feet.x > m_before + 8.0f, "past the first hurdle");
            check((m_seen & (1u << static_cast<u32>(MoveState::Climb))) != 0, "Space climbs it");
        }
        if (t == 210) press(SDL_SCANCODE_C, true);
        if (t == 212) press(SDL_SCANCODE_C, false);
        if (t == 240) {
            press(SDL_SCANCODE_W, false);
            press(SDL_SCANCODE_LSHIFT, false);
            play(Area::Water);
            m_seen = 0;
            next();
        }
        break;
    case 2: // beside the tank: a roll, then a bandage
        if (t == 5) press(SDL_SCANCODE_LALT, true);
        if (t == 7) press(SDL_SCANCODE_LALT, false);
        if (t < 60) m_seen |= 1u << static_cast<u32>(m_sim->motor().state());
        if (t == 60) {
            check((m_seen & (1u << static_cast<u32>(MoveState::Roll))) != 0, "Alt rolls");
            m_sim->setHealth(50.0f);
            press(SDL_SCANCODE_H, true);
        }
        if (t == 62) press(SDL_SCANCODE_H, false);
        if (t == 70) check(m_sim->bandaging(), "H uses a bandage");
        if (t == 260) {
            check(std::abs(m_sim->health() - 90.0f) < 0.1f, "which gives 40 health");
            play(Area::Pen);
            m_seen = 0;
            next();
        }
        break;
    case 3: // the pen: a shot in the air wakes the Drover
        if (t == 5) click(SDL_BUTTON_LEFT, true);
        if (t == 9) click(SDL_BUTTON_LEFT, false);
        if (t == 40) {
            bool awake = false;
            for (const auto& r : m_sim->robots()) awake = awake || (r->kind() == RobotKind::Drover && r->mood() != Mood::Working);
            check(awake, "the Drover hears a shot");
            press(SDL_SCANCODE_ESCAPE, true);
        }
        if (t == 50) press(SDL_SCANCODE_ESCAPE, false);
        if (t == 60) { // the pause menu stopped the steps in between: update() went on from there
            check(m_paused, "Esc pauses, and the settings open and close over that");
            play(Area::Arena);
            next();
        }
        break;
    case 4: // the arena and the tank run for a while
        if (t == 0) {
            int count = 0;
            for (const auto& r : m_sim->robots()) count += r->dead() ? 0 : 1;
            check(count == 16, "all robots and targets are there");
            check(m_show.exhibits().size() == (m_options.pass02 ? 3u : 10u), "every new model stands in the show area");
            press(SDL_SCANCODE_W, true);
        }
        if (t == 90) {
            check(feet.x > 17.0f, "walked into the arena");
            play(Area::Water);
        }
        if (t == 480) {
            press(SDL_SCANCODE_W, false);
            check(m_sim->motor().state() == MoveState::Swim || m_sim->motor().waterDepth() > 0.3f, "walked into the water");
            check(world().valid(m_sim->robots().front()->root()), "robots still stand");
            play(Area::Show);
            next();
        }
        break;
    case 5: // between the models
        if (t == 2) press(SDL_SCANCODE_W, true);
        if (t == 90) {
            press(SDL_SCANCODE_W, false);
            check(m_sim->area() == Area::Show && m_sim->motor().feet().z > 46.0f, "walked up to the models");
            play(Area::Range);
            next();
        }
        break;
    case 6: { // G opens the parts, one goes on while you stand still, G closes them
        const auto click = [&](const char* id) {
            UiNode* n = ui().root().find(id);
            check(n && n->visible(), id);
            if (n) n->click();
        };
        if (t == 10) press(SDL_SCANCODE_G, true);
        if (t == 14) {
            press(SDL_SCANCODE_G, false);
            check(m_partsPage.visible(), "G opens the parts of the gun");
            click("sheet/place/magazine");
        }
        if (t == 20) click("sheet/part/halyard_magazine_long");
        if (t == 24) check(m_sim->partChange().active(), "a long magazine is on its way");
        if (t == 300) {
            check(m_sim->guns().weapon().magazine == 40, "and is on after some seconds");
            check(m_sim->returnedRounds(kHalyard) == 28, "and the rounds come back");
            press(SDL_SCANCODE_G, true);
        }
        if (t == 304) {
            press(SDL_SCANCODE_G, false);
            check(!m_partsPage.visible(), "G closes them again");
        }
        if (t == 540) {
            check(m_sim->guns().ammo() == 40, "then the gun loads 40");
            if (m_options.gadgets) {
                play(Area::Pen);
                next();
            } else {
                finish();
            }
        }
        break;
    }
    case 7: { // --gadgets: into the pen with a bell and a fog pot
        const Gadgets& g = m_sim->gadgets();
        const auto left = [&g](Gadget kind) { return static_cast<float>(g.count(kind)); };
        if (t == 0) {
            m_sim->setLook(0.5f * math::kPi, 0.1f);
            m_before = left(Gadget::DecoyBell);
        }
        if (t == 5) press(SDL_SCANCODE_4, true);
        if (t == 20) {
            check(g.aiming() && m_sim->stance().gunLowered, "holding 4 takes a bell in the hand");
            press(SDL_SCANCODE_R, true);
        }
        if (t == 22) press(SDL_SCANCODE_R, false);
        if (t == 30) press(SDL_SCANCODE_4, false);
        if (t == 40) {
            check(!g.aiming() && left(Gadget::DecoyBell) == m_before && g.things().empty(), "R puts it away");
            press(SDL_SCANCODE_4, true);
        }
        if (t == 55) {
            check(g.aiming(), "4 takes it out again");
            m_paused = false;
            press(SDL_SCANCODE_ESCAPE, true);
        }
        if (t == 65) press(SDL_SCANCODE_ESCAPE, false);
        if (t == 70) press(SDL_SCANCODE_4, false);
        if (t == 80) {
            check(m_paused && !g.aiming() && left(Gadget::DecoyBell) == m_before && g.things().empty(), "so does the pause menu");
            press(SDL_SCANCODE_4, true);
        }
        if (t == 90) press(SDL_SCANCODE_4, false);
        if (t == 100) {
            check(left(Gadget::DecoyBell) == m_before - 1.0f && g.things().size() == 1 && g.things().front().kind == Gadget::DecoyBell, "letting go of 4 throws it");
            m_before = left(Gadget::FogPot);
            press(SDL_SCANCODE_5, true);
        }
        if (t == 130) press(SDL_SCANCODE_5, false);
        if (t == 330) {
            check(left(Gadget::FogPot) == m_before - 1.0f && m_sim->smoke().clouds().size() == 1, "5 makes a cloud");
            play(Area::Range);
            m_sim->motor().teleport({-22.2f, 0, -37.2f});
            m_sim->setLook(-0.5f * math::kPi, -0.38f);
            next();
        }
        break;
    }
    case 8: { // a charge on the still Drover
        const Gadgets& g = m_sim->gadgets();
        if (t == 0) m_before = static_cast<float>(g.count(Gadget::LimpetCharge));
        if (t == 10) press(SDL_SCANCODE_6, true);
        if (t == 25) press(SDL_SCANCODE_6, false);
        if (t == 35) {
            check(static_cast<float>(g.count(Gadget::LimpetCharge)) == m_before - 1.0f && g.things().size() == 1 && g.things().front().robot >= 0, "6 sticks a charge on the still Drover");
            m_before = m_sim->board().damage;
        }
        if (t == 220) {
            check(g.things().empty(), "which goes off");
            play(Area::Arena);
            m_sim->motor().teleport({21.0f, 0, -27.6f});
            m_sim->setLook(0.0f, 0.0f);
            next();
        }
        break;
    }
    case 9: { // a crate
        const auto reach = [&] { return m_sim->distractions().inReach(feet, yawForward(m_sim->yaw())); };
        if (t == 10) {
            check(reach() == BreakKind::Crate, "a crate is in reach");
            press(SDL_SCANCODE_E, true);
        }
        if (t == 12) press(SDL_SCANCODE_E, false);
        if (t == 20) {
            check(!reach(), "E tips it");
            play(Area::Range);
            m_sim->motor().teleport({-23.4f, 0, -37.8f});
            m_sim->setLook(-0.5f * math::kPi, -0.1f);
            next();
        }
        break;
    }
    case 10: { // the line gun, at a plate of the still Drover
        const LineGun& line = m_sim->line();
        const auto plates = [&] {
            int count = 0;
            for (const auto& r : m_sim->robots())
                if (r->kind() == RobotKind::Dummy)
                    for (const BodyPart& p : r->body().parts) count += p.kind == PartKind::Plate && !p.broken ? 1 : 0;
            return static_cast<float>(count);
        };
        if (t == 0) m_before = plates();
        if (t == 10) check(aimLineAt(LineOn::Plate), "a plate is in reach of the line gun");
        if (t == 12) press(SDL_SCANCODE_F, true);
        if (t == 25) {
            check(line.aiming() && m_sim->stance().gunLowered, "holding F takes the line gun in hand");
            press(SDL_SCANCODE_R, true);
        }
        if (t == 27) press(SDL_SCANCODE_R, false);
        if (t == 30) press(SDL_SCANCODE_F, false);
        if (t == 40) {
            check(line.state() == LineGun::State::Away && plates() == m_before, "R puts it away");
            press(SDL_SCANCODE_F, true);
        }
        if (t == 50) press(SDL_SCANCODE_F, false);
        if (t == 80) check(line.pulling() && plates() == m_before, "letting go fires it, and the winch pulls");
        if (t == 50 + static_cast<int>((m_tuning.lineGun.winchTime + 1.0f) * 60.0f)) {
            check(!line.pulling() && plates() == m_before - 1.0f, "until the plate comes off");
            finish();
        }
        break;
    }
    default: break;
    }
}

} // namespace wl
