#include "LootScene.h"
#include "StorageScene.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr float kPadHold = 0.25f; // s: longer than a tap for reloading
constexpr const char* kSlot = "loot-test";
} // namespace

void LootScene::onEnter() {
    std::string error;
    if (!m_data.load(&error)) throw std::runtime_error("the loot files: " + error);
    YardScene::onEnter();
    m_loot = std::make_unique<Loot>(world(), physics(), m_art, m_data, &navigation());
    m_screen.build(*this, *m_loot, [this] { closePack(); });
    m_screen.setLeft([this] { return m_hadFocus && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0; });
    m_lootHud.build(*this);
    m_loot->start(m_lootOptions.seed, {{"yard", vec3(0.0f)}});
    if (m_lootOptions.trip) {
        m_loot->pack = m_lootOptions.trip->pack;
        m_loot->pack.fit(m_data);
        m_notice = "F10  go home with all you have.   Go down, and only the dry pouch comes home.";
    }
    for (const char* file : {"data/items.json", "data/loot.json"})
        m_lootWatches.push_back(app().assetWatcher().watch(file, [this, file] {
            LootData next;
            std::string why;
            if (next.load(&why)) m_data = std::move(next), m_notice = std::string(file) + " loaded";
            else m_notice = std::string(file) + " has a mistake: " + why;
        }));
    if (m_lootOptions.shot > 0) stageLoot();
}

void LootScene::onExit() {
    for (const WatchId id : m_lootWatches) app().assetWatcher().unwatch(id);
    YardScene::onExit();
}

// --- Devices --------------------------------------------------------------------------------

void LootScene::read() {
    const u64 frame = app().timing().frameIndex;
    if (m_readFrame == frame) return;
    m_readFrame = frame;
    Input& in = app().input();
    const bool open = m_screen.visible();
    if (open) in.consumePress(SDL_SCANCODE_Q); // the shoulder
    const float yaw = m_sim->yaw(), pitch = m_sim->pitch();
    gather();
    if (menuOpen()) {
        m_use = m_useHeld = false;
        return;
    }
    if (open) m_sim->setLook(yaw, pitch); // the mouse and the right stick belong to the pack

    // E, or X held on the pad: a tap of X still reloads.
    const bool x = in.held(SDL_GAMEPAD_BUTTON_WEST);
    if (m_padWait && !x) {
        if (!in.pressed(SDL_SCANCODE_R)) m_input.reloadPressed = false;
        m_padWait = false;
    }
    m_padHold = x && !open && !m_padWait ? m_padHold + static_cast<float>(app().timing().frameSeconds) : 0.0f;
    if (x && m_padHold >= kPadHold && m_loot->target().type != Loot::Target::Type::None) m_padUsed = true;
    if (m_padUsed && !x) {
        if (in.released(SDL_GAMEPAD_BUTTON_WEST) && !in.pressed(SDL_SCANCODE_R)) m_input.reloadPressed = false;
        m_padUsed = false;
    }
    m_useHeld = in.held(SDL_SCANCODE_E) || m_padUsed || m_stagedUse;
    m_use |= (m_useHeld && !m_useWas) || in.pressedSinceLastStep(SDL_SCANCODE_E);
    m_useWas = m_useHeld;
    if (open) m_use = false;

    // The UI takes the press of Tab for its focus, so the change is found here.
    const bool pack = in.held(SDL_SCANCODE_TAB) || in.held(SDL_GAMEPAD_BUTTON_BACK);
    if (pack && !m_packWas) {
        if (open) closePack();
        else if (m_sim->alive()) openPack(-1);
    }
    m_packWas = pack;
}

void LootScene::busyHands() {
    const bool open = m_screen.visible();
    if (!open && m_loot->opening() < 0) return;
    m_input.aim = m_input.fireHeld = m_input.firePressed = m_input.reloadPressed = m_input.healPressed = false;
    m_input.sprint = m_input.rollPressed = false;
    m_input.selectWeapon = -1;
    m_input.cycleWeapon = 0;
    m_input.walkOnly = true;
    if (!open) return;
    // The left stick, A and B work the pack; you can still walk with W A S D.
    const Input& in = app().input();
    m_input.jumpHeld = m_input.jumpPressed = m_input.crouchPressed = false;
    m_input.crouchHeld = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C);
    m_input.move = vec2(in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D), in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W));
    if (glm::length(m_input.move) > 1.0f) m_input.move = glm::normalize(m_input.move);
}

void LootScene::openPack(int caseIndex) {
    m_screen.open(caseIndex);
    m_sprintOn = m_aimOn = false;
    app().window().setRelativeMouse(false);
}

void LootScene::closePack() {
    m_screen.close();
    if (menuOpen()) return;
    app().window().setRelativeMouse(!m_options.selftest && m_options.shot < 0);
    // What was pressed in the pack stays there, as with the menus.
    Input& in = app().input();
    in.consumeStepEdges();
    m_crouchWas = in.held(SDL_SCANCODE_LCTRL) || in.held(SDL_SCANCODE_C) || in.held(SDL_GAMEPAD_BUTTON_EAST);
    m_useWas = true; // let go of it first
    m_padWait = in.held(SDL_GAMEPAD_BUTTON_WEST);
    m_padHold = 0.0f;
    m_sprintOn = m_aimOn = false;
    m_input = {};
    m_fireReady = false;
}

// --- The game -------------------------------------------------------------------------------

void LootScene::fixedUpdate(float dt) {
    read();
    if (menuOpen()) return;
    busyHands();
    // Without a kit the guns weigh what movement.json says; with one, what they weigh.
    m_sim->motor().setLoad(m_loot->pack.worn ? m_loot->pack.load(m_data) - m_tuning.move.carried : m_loot->carried());
    YardScene::fixedUpdate(dt);
    m_input.walkOnly = false;

    const PlayerMotor& motor = m_sim->motor();
    const CameraPose c = m_sim->camera(1.0f);
    LootInput in;
    in.feet = motor.feet();
    in.eye = c.eye;
    in.forward = c.forward();
    in.use = std::exchange(m_use, false);
    in.useHeld = m_useHeld;
    in.afloat = motor.state() == MoveState::Swim;
    in.able = m_sim->alive() && (motor.state() == MoveState::Ground || in.afloat) && !m_sim->bandaging() && !m_screen.visible();
    m_loot->step(in, dt);
    for (const Noise& n : m_loot->noises) m_sim->makeNoise(n);
    m_loot->noises.clear();
    // Sounds the game already has, until these have their own.
    for (const LootEvent& e : m_loot->events) {
        switch (e.type) {
        case LootEvent::Type::PickedUp: m_shown.push_back({Fx::PickUp, e.at}); break;
        case LootEvent::Type::Dropped: m_shown.push_back({.type = Fx::Land, .position = e.at, .strength = 0.2f}); break;
        case LootEvent::Type::CaseStarted: m_shown.push_back({Fx::ReloadStart, e.at}); break;
        case LootEvent::Type::CaseOpened: m_shown.push_back({Fx::ReloadDone, e.at}); [[fallthrough]];
        case LootEvent::Type::CaseLooked: openPack(e.index); break;
        case LootEvent::Type::CaseStopped:
        case LootEvent::Type::NoRoom: break;
        }
    }
    m_loot->events.clear();
}

void LootScene::update(float dt) {
    read();
    Input& in = app().input();
    const bool playing = !m_mainMenu.visible();
    if (m_screen.visible() && in.pressed(SDL_SCANCODE_F5)) closePack();
    // Once down it stays so, also when the area is started over meanwhile.
    m_down |= m_lootOptions.trip && !m_sim->alive();
    YardScene::update(dt);
    if (m_screen.visible() && (menuOpen() || !m_sim->alive())) closePack();
    if (playing && !menuOpen()) {
        const bool trip = m_lootOptions.trip != nullptr;
        if (trip && !m_down && in.pressed(SDL_SCANCODE_F10)) endTrip(true);
        // Saving in the middle would let you go out once and come home twice.
        if (trip && (in.pressed(SDL_SCANCODE_F6) || in.pressed(SDL_SCANCODE_F7) || in.pressed(SDL_SCANCODE_F8))) {
            m_notice = "Not while you are out from home";
            for (const Key k : {SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8}) in.consumePress(k);
        }
        if (in.pressed(SDL_SCANCODE_F6)) {
            const SaveResult r = app().saves().save(kSlot, *this, "Loot test", {.world = false, .thumbnail = false});
            m_notice = r ? "Loot saved" : "Not saved: " + r.error;
        }
        if (in.pressed(SDL_SCANCODE_F7)) {
            if (m_screen.visible()) closePack();
            const SaveResult r = app().saves().load(kSlot, *this);
            if (!r) m_notice = "Not loaded: " + r.error;
        }
        if (in.pressed(SDL_SCANCODE_F8)) newRaid(m_loot->seed() + 1);
        if (in.pressed(SDL_SCANCODE_F9)) fakeWreck();
    }
    if (m_down) {
        m_downFor += dt;
        if (m_downFor > 1.5f) endTrip(false);
    }
    if (m_screen.visible()) m_screen.update(in, {m_sim->motor().carried(), m_sim->motor().loadFactor()}, dt);
    // The pack shows a refusal itself; otherwise it goes where the game's own notices go.
    if (!m_loot->notice.empty() && !m_screen.visible()) m_notice = m_loot->notice;
    m_loot->notice.clear();
    hud();
}

void LootScene::hud() {
    LootHudState s;
    s.visible = !menuOpen() && !m_screen.visible() && m_sim->alive();
    s.kg = m_loot->carried();
    s.mostKg = m_loot->pack.carries;
    s.progress = m_loot->openProgress();
    const bool pad = app().input().lastDevice() == InputDevice::Gamepad;
    const Loot::Target t = m_loot->target();
    if (t.type == Loot::Target::Type::Item) {
        const Stack& stack = m_loot->ground()[static_cast<size_t>(t.index)].stack;
        const ItemDef* d = m_data.find(stack.item);
        char kg[24];
        std::snprintf(kg, sizeof(kg), "   %.1f kg", static_cast<double>(m_data.kg(stack.item) * static_cast<float>(stack.count)));
        s.prompt = std::string(pad ? "Hold X   " : "E   ") + (d ? d->name : stack.item) + (stack.count > 1 ? " x" + std::to_string(stack.count) : "") + kg;
    } else if (t.type == Loot::Target::Type::Case) {
        const Loot::Case& c = m_loot->cases()[static_cast<size_t>(t.index)];
        if (m_loot->opening() >= 0) s.prompt = "Opening the supply case";
        else if (c.sealed) s.prompt = std::string(pad ? "Hold X" : "Hold E") + "   Open the supply case";
        else s.prompt = std::string(pad ? "Hold X   " : "E   ") + c.name;
    }
    m_lootHud.update(s);
}

void LootScene::endTrip(bool gotOut) {
    Trip& trip = *m_lootOptions.trip;
    if (m_tripOver) return;
    m_tripOver = true;
    trip.gotOut = gotOut;
    trip.home = m_loot->pack.takeHome(gotOut ? Keep::All : Keep::Pouch);
    LootOptions next = m_lootOptions;
    next.trip = nullptr;
    ++next.part;
    ++next.seed; // other cases next time
    app().setScene(std::make_unique<StorageScene>(m_options, next, m_lootOptions.trip));
}

void LootScene::newRaid(u64 seed) {
    if (m_screen.visible()) closePack();
    m_loot->start(seed, {{"yard", vec3(0.0f)}});
    m_notice = "New cases, seed " + std::to_string(seed) + ": " + std::to_string(m_loot->cases().size());
}

void LootScene::fakeWreck() {
    static constexpr const char* kKinds[] = {"lark", "picker", "drover", "locker", "bulwark", "gantry"};
    const char* kind = kKinds[static_cast<size_t>(m_wrecks) % std::size(kKinds)];
    const int n = m_loot->machineBroke({kind, "stand-in " + std::to_string(++m_wrecks), m_sim->motor().feet() + yawForward(m_sim->yaw()) * 2.5f});
    m_notice = std::string("Stand-in for a broken ") + kind + ": " + std::to_string(n) + (n == 1 ? " thing" : " things");
}

void LootScene::onSave(SaveData& data) {
    data.game["loot"] = m_loot->save();
    data.game["wrecks"] = m_wrecks;
}

void LootScene::onLoad(const SaveData& data) {
    std::string error;
    const int wrecks = data.game.value("wrecks", 0); // first: a mistake here has to change nothing
    if (m_loot->load(data.game.value("loot", Json()), &error)) {
        m_wrecks = wrecks;
        m_notice = "Loot loaded";
    } else {
        m_notice = error;
    }
}

// --- Screenshots ----------------------------------------------------------------------------

void LootScene::standAt(const Loot::Case& c, float away) {
    const vec3 front = glm::angleAxis(c.spot.yaw, math::kUp) * vec3(0, 0, -1), at = c.spot.position + front * (0.4f + away);
    m_sim->motor().teleport(at);
    m_sim->setLook(std::atan2(front.x, front.z), -0.28f);
}

void LootScene::stageLoot() {
    const auto give = [this](std::initializer_list<Stack> things) {
        for (const Stack& s : things) m_loot->pack.bag.add(m_data, s.item, s.count);
    };
    const int n = m_lootOptions.shot;
    if (n == 7) { // with a kit on
        Pack& p = m_loot->pack;
        p.worn = true;
        p.kit.slots[Pack::kGuns] = {.item = "halyard", .count = 1, .own = 1, .mods = {"halyard_barrel_long", "halyard_sight_open"}, .rounds = 28};
        p.kit.slots[Pack::kGuns + 1] = {"bodkin", 1, 0, 1};
        p.kit.slots[Pack::kQuick] = {"bandage", 2, 2};
        p.kit.slots[Pack::kPack] = {"pack", 1, 1};
        p.fit(m_data);
        give({{"halyard_round", 60}, {"shell_plate", 2}, {"copper_cable", 3}, {"medicine", 2}});
        p.pouch.add(m_data, "hatch_key", 1);
        openPack(-1);
        return;
    }
    standAt(m_loot->cases().front(), n == 1 ? 3.2f : 1.1f);
    if (n >= 3) give({{"shell_plate", 2}, {"copper_cable", 4}, {"bolts", 7}, {"halyard_sight_open", 1}, {"medicine", 3}, {"tinned_food", 4}});
    if (n >= 3) m_loot->moveAny({Loot::Where::Pack, 4}, Loot::Where::Pouch, 3, -1);
    if (n == 4) give({{"wheel_motor", 2}, {"weapon_drawing", 1}, {"books", 2}, {"camera_glass", 3}, {"pump_valve", 3}});
    if (n == 2 || n == 3) m_stagedUse = true; // 2: caught in the middle, 3: until it is open
    if (n == 4) openPack(-1);
    if (n == 5 || n == 6) {
        m_sim->setLook(m_sim->yaw() + math::kPi, -0.35f);
        if (n == 6) m_wrecks = 4;
        fakeWreck();
        if (n == 5) fakeWreck(), fakeWreck();
        for (const char* id : {"halyard_barrel_long", "tinned_food", "power_cell", "ledger_page"}) {
            const float side = 0.45f * static_cast<float>(m_count++) - 0.7f;
            m_loot->place({id, 1}, m_sim->motor().feet() + yawForward(m_sim->yaw()) * 1.5f + yawRight(m_sim->yaw()) * side + vec3(0, 0.6f, 0));
        }
    }
}

// --- Self-test ------------------------------------------------------------------------------

// The yard's share of the storage's self-test, see StorageScene.
void LootScene::tripSelftest() {
    const auto check = [&](bool ok, const char* what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_lootOptions.failures;
    };
    const int t = m_step++;
    const bool out = m_lootOptions.part == 1; // or else go down
    Pack& pack = m_loot->pack;
    if (t == 10) {
        const Stack& gun = pack.kit.slots[Pack::kGuns];
        check(!gun.empty() && gun.own == 1, out ? "the gun came along, as your own" : "and again");
        check(std::abs(m_sim->motor().carried() - pack.load(m_data)) < 0.01f, "your legs carry what you took");
        check(pack.bag.add(m_data, "wheel_motor", 1) == 1 && pack.bag.slots[0].found() == 1, "a thing from the yard counts as found");
        pack.pouch.add(m_data, "medicine", 2);
    }
    SDL_Event e{};
    e.type = t == 20 ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = SDL_SCANCODE_F10;
    e.key.down = t == 20;
    if (out && (t == 20 || t == 24)) SDL_PushEvent(&e);
    if (!out && t == 20) m_sim->setHealth(0.0f);
    if (!out && (t == 40 || t == 44)) { // too late to go home
        e.type = t == 40 ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.down = t == 40;
        SDL_PushEvent(&e);
    }
    if (t == 400) {
        check(false, "the way home");
        app().quit(g_exitCode = 1);
    }
}

// Real keys on the real scene, as in YardScene.
void LootScene::selftestStep() {
    if (m_lootOptions.trip) return tripSelftest();
    auto press = [](SDL_Scancode key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        SDL_PushEvent(&e);
    };
    const int t = m_step - m_phaseStart;
    ++m_step;
    auto check = [&](bool ok, const char* what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_failures;
    };
    auto next = [&] {
        ++m_phase;
        m_phaseStart = m_step;
    };
    // Down at one step and up a few later.
    auto tap = [&](int at, SDL_Scancode key) {
        if (t == at) press(key, true);
        if (t == at + 4) press(key, false);
    };
    const auto filled = [](const Store& s) { return static_cast<int>(std::count_if(s.slots.begin(), s.slots.end(), [](const Stack& x) { return !x.empty(); })); };
    const Loot::Case& c = m_loot->cases().front();
    switch (m_phase) {
    case 0: // a case: let go too soon, then the whole three seconds
        if (t == 0) {
            check(m_loot->cases().size() >= 3 && m_loot->cases().size() <= 5, "three to five cases stand in the yard");
            check(m_loot->carried() == 0.0f, "the pack starts empty");
            standAt(c);
        }
        if (t == 20) check(m_loot->target().type == Loot::Target::Type::Case, "the case ahead can be used");
        if (t == 20) press(SDL_SCANCODE_E, true);
        if (t == 100) {
            check(m_loot->opening() == 0 && m_loot->openProgress() > 0.3f, "holding E opens it");
            check(m_sim->lastNoise() > 13.0f, "which can be heard");
            press(SDL_SCANCODE_E, false);
        }
        if (t == 110) check(m_loot->opening() < 0 && c.sealed, "letting go stops it");
        if (t == 120) press(SDL_SCANCODE_E, true);
        if (t == 290) check(c.sealed, "not open just before three seconds");
        if (t == 310) {
            check(!c.sealed && m_screen.visible() && m_screen.openCase() == 0, "open after three seconds, with the pack beside it");
            press(SDL_SCANCODE_E, false);
            m_count = filled(c.holds);
            next();
        }
        break;
    case 1: // move something over, close with Tab
        tap(10, SDL_SCANCODE_E);
        if (t == 20) {
            check(filled(c.holds) == m_count - 1 && m_loot->carried() > 0.0f, "E moves a stack into the pack");
            m_speed = m_sim->time();
        }
        if (t == 30) check(m_sim->time() > m_speed, "the game goes on behind the pack");
        tap(30, SDL_SCANCODE_TAB);
        if (t == 40) check(!m_screen.visible(), "Tab closes the pack");
        tap(45, SDL_SCANCODE_TAB);
        if (t == 55) check(m_screen.visible() && m_screen.openCase() < 0, "and opens it, without the case");
        tap(60, SDL_SCANCODE_G);
        if (t == 70) check(m_loot->ground().size() == 1, "G puts the stack on the ground");
        tap(75, SDL_SCANCODE_ESCAPE);
        if (t == 85) {
            check(!m_screen.visible() && !m_paused && !menuOpen(), "Esc closes the pack and does not pause");
        }
        if (t >= 85 && t < 130 && !m_loot->ground().empty()) { // look at what was dropped; the camera swings as you turn
            const vec3 d = m_loot->position(m_loot->ground().front()) - m_sim->camera(1.0f).eye;
            m_sim->setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
        }
        tap(140, SDL_SCANCODE_E);
        if (t == 150) {
            check(m_loot->ground().empty() && m_loot->carried() > 0.0f, "E picks it up again");
            next();
        }
        break;
    case 2: // save, change, load
        if (t == 0) m_saved = m_loot->save();
        tap(5, SDL_SCANCODE_F6);
        tap(15, SDL_SCANCODE_F8);
        if (t == 25) check(m_loot->save() != m_saved, "F8 puts out other cases");
        tap(30, SDL_SCANCODE_F7);
        if (t == 40) {
            check(m_loot->save() == m_saved, "F7 brings back the saved pack and cases");
            next();
        }
        break;
    case 3: // weight on the legs
        if (t == 0) {
            m_loot->pack.bag.slots.assign(m_loot->pack.bag.slots.size(), {});
            play(Area::Course);
            press(SDL_SCANCODE_W, true);
            press(SDL_SCANCODE_LSHIFT, true);
        }
        if (t == 50) {
            m_speed = m_sim->motor().horizontalSpeed();
            m_loot->pack.bag.add(m_data, "shell_plate", 9); // 36 kg, 44 with the guns
            play(Area::Course);
        }
        if (t == 100) {
            const float now = m_sim->motor().horizontalSpeed();
            SD_INFO("selftest: {:.2f} m/s empty, {:.2f} m/s with {:.0f} kg", m_speed, now, m_sim->motor().carried());
            check(m_sim->motor().sprinting() && now < m_speed - 1.0f, "a heavy pack slows a sprint");
            press(SDL_SCANCODE_W, false);
            press(SDL_SCANCODE_LSHIFT, false);
            next();
        }
        break;
    case 4: // what machines leave
        if (t == 20) m_count = static_cast<int>(m_loot->ground().size());
        for (int i = 0; i < 6; ++i) tap(21 + 10 * i, SDL_SCANCODE_F9);
        if (t == 140) {
            check(static_cast<int>(m_loot->ground().size()) > m_count + 3, "broken machines leave parts on the ground");
            g_exitCode = m_failures ? 1 : 0;
            SD_INFO("selftest: {}", m_failures ? "FAILED" : "all passed");
            app().quit(g_exitCode);
            next();
        }
        break;
    default: break;
    }
}

} // namespace wl
