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
constexpr const char* kSlot = "loot-test";
constexpr vec3 kLane(-20.0f, 0.0f, -35.0f); // empty
} // namespace

void LootScene::onEnter() {
    std::string error;
    if (!m_data.load(&error)) throw std::runtime_error("the loot files: " + error);
    YardScene::onEnter();
    m_yardLoot = std::make_unique<Loot>(world(), physics(), m_art, m_data, &navigation());
    buildPack(*m_yardLoot);
    m_loot->start(m_lootOptions.seed, {{"yard", vec3(0.0f)}});
    if (m_lootOptions.trip) {
        m_loot->pack = m_lootOptions.trip->pack;
        m_loot->pack.fit(m_data);
        m_notice = "F10  go home with all you have.   Go down, and only the dry pouch comes home.";
    }
    for (const char* file : {"data/items.json", "data/containers.json", "data/loot.json"})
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

// --- The game -------------------------------------------------------------------------------

void LootScene::fixedUpdate(float dt) {
    read();
    if (menuOpen()) return;
    busyHands();
    // Without a kit the guns weigh what movement.json says; with one, what they weigh.
    m_sim->motor().setLoad(m_loot->pack.worn ? m_loot->pack.load(m_data) - m_tuning.move.carried : m_loot->carried());
    YardScene::fixedUpdate(dt);
    m_input.walkOnly = false;
    if (showsContainers()) return stepContainers(dt);

    const PlayerMotor& motor = m_sim->motor();
    const CameraPose c = m_sim->camera(1.0f);
    LootInput in;
    in.feet = motor.feet();
    in.eye = c.eye;
    in.forward = c.forward();
    if (m_lootOptions.shot == 8) {
        if (++m_shotStep == 30) m_use = true;
        if (m_screen.visible() && !m_loot->searching(m_loot->cases().back())) closePack();
    }
    in.use = std::exchange(m_use, false);
    in.looking = m_screen.openCase();
    in.afloat = motor.state() == MoveState::Swim;
    in.able = m_sim->alive() && (motor.state() == MoveState::Ground || in.afloat) && !m_sim->tending() && !m_screen.visible();
    m_loot->step(in, dt);
    m_sim->stepUp.at(*m_loot, in.looking, in.feet, m_sim->physics(), dt);
    for (const Noise& n : m_loot->noises) m_sim->makeNoise(n);
    m_loot->noises.clear();
    lootEvents();
}

// What the kit shows on the figure.
void LootScene::dress(PlayerPose& p) const {
    const Pack& pack = m_loot->pack;
    if (!pack.worn) return; // a trial without a kit
    const auto& on = pack.kit.slots;
    const std::string& bag = on[Pack::kPack].item;
    p.pack = bag == "small_pack" ? PlayerPose::Pack::Small : bag == "pack" ? PlayerPose::Pack::Standard : bag == "big_pack" ? PlayerPose::Pack::Big : PlayerPose::Pack::None;
    p.quietBoots = on[Pack::kBoots].item == "quiet_boots";
}

static void pressLootKey(SDL_Scancode key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = key;
    e.key.down = down;
    SDL_PushEvent(&e);
}

void LootScene::update(float dt) {
    if (m_lootOptions.shot == 10 && m_screen.visible()) {
        ++m_shotStep;
        if (m_shotStep == 20 || m_shotStep == 24) pressLootKey(SDL_SCANCODE_E, m_shotStep == 20);
    }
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
        if (in.pressed(SDL_SCANCODE_F9)) fakeWreck(m_sim->motor().feet() + yawForward(m_sim->yaw()) * 2.5f, m_sim->yaw());
    }
    if (m_down) {
        m_downFor += dt;
        if (m_downFor > 1.5f) endTrip(false);
    }
    if (showsContainers()) return;
    updatePack(dt);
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

void LootScene::fakeWreck(const vec3& at, float yaw) {
    static constexpr const char* kKinds[] = {"lark", "picker", "drover", "locker", "bulwark", "gantry"};
    const char* kind = kKinds[static_cast<size_t>(m_wrecks) % std::size(kKinds)];
    const int n = m_loot->machineBroke({kind, "stand-in " + std::to_string(++m_wrecks), at, yaw, true});
    m_notice = std::string("Stand-in for a broken ") + kind + ": " + std::to_string(n) + (n == 1 ? " thing in it" : " things in it");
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
    const vec3 front = glm::angleAxis(c.spot.yaw, math::kUp) * vec3(0, 0, -1), at = c.spot.position + front * (m_loot->kindOf(c)->half().z + away);
    m_sim->motor().teleport(at);
    m_sim->setLook(std::atan2(front.x, front.z), -0.28f);
}

void LootScene::stageLoot() {
    const auto give = [this](std::initializer_list<Stack> things) {
        for (const Stack& s : things) m_loot->pack.bag.add(m_data, s.item, s.count);
    };
    const int n = m_lootOptions.shot;
    if (n >= kContainerShot) return stageContainers();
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
    if (n == 2 || n == 3 || n == 10) m_stagedUse = true; // 2: caught in the middle, 3: until it is searched
    if (n == 4) openPack(-1);
    if (n == 5 || n == 6 || n == 8 || n == 9) {
        if (n == 5) m_sim->motor().teleport({-34, 0, -35}); // the empty lane
        const float yaw = n == 5 ? 0.5f * math::kPi : m_sim->yaw() + math::kPi;
        const vec3 feet = m_sim->motor().feet(), ahead = yawForward(yaw), right = yawRight(yaw);
        m_sim->setLook(yaw, n == 5 ? -0.2f : -0.35f);
        m_wrecks = n == 5 ? 14 : n == 9 ? 1 : 4; // Drover, Picker or Bulwark
        if (n == 5) fakeWreck(feet + ahead * 3.6f + right * 0.9f, yaw + math::kPi + 0.5f), m_notice.clear();
        else fakeWreck(feet + ahead * (n == 9 ? 1.8f : 2.6f) + right * 0.5f, yaw + math::kPi + 0.4f);
        if (n == 8 || n == 9) m_notice.clear();
        m_stagedUse = n == 6; // until it is searched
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
        if (t == at) pressLootKey(key, true);
        if (t == at + 4) pressLootKey(key, false);
    };
    const auto filled = [](const Store& s) { return static_cast<int>(std::count_if(s.slots.begin(), s.slots.end(), [](const Stack& x) { return !x.empty(); })); };
    const Loot::Case& c = m_loot->cases().front();
    switch (m_phase) {
    case 0: // a case: walk off too soon, then stay the whole second
        if (t == 0) {
            check(m_loot->cases().size() >= 3 && m_loot->cases().size() <= 5, "three to five cases stand in the yard");
            check(m_loot->carried() == 0.0f, "the pack starts empty");
            standAt(c);
        }
        if (t == 20) check(m_loot->target().type == Loot::Target::Type::Case, "the case ahead can be used");
        tap(20, SDL_SCANCODE_E);
        if (t == 60) {
            check(m_loot->opening() == 0 && m_loot->openProgress() > 0.3f && c.lift > 0.3f, "one press of E opens it, and the lid moves");
            check(m_sim->lastNoise() > 13.0f, "which can be heard");
            standAt(c, 4.0f);
        }
        if (t == 90) check(m_loot->opening() < 0 && c.sealed && c.lift == 0.0f, "walking off stops it, and the lid falls shut");
        if (t == 90) standAt(c);
        tap(120, SDL_SCANCODE_E);
        if (t == 170) check(c.sealed, "not open just before a second");
        if (t == 190) {
            check(!c.sealed && m_screen.visible() && m_screen.openCase() == 0, "open after a second, with the pack beside it");
            check(m_loot->searching(c) && m_loot->hidden({Loot::Where::Case, 0}, 0), "and it has to be searched first");
        }
        if (t > 190 && t < 600 && !m_loot->searching(c)) {
            check(!m_loot->at({Loot::Where::Case, 0}, 0).empty(), "its things turn up one after another");
            next();
        }
        if (t == 600) check(false, "the search comes to an end"), next();
        break;
    case 1: // move something over, close with Tab
        tap(10, SDL_SCANCODE_E);
        if (t == 20) {
            check(c.holds.empty() && m_loot->carried() > 0.0f, "E takes all the stacks into the pack");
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
            pressLootKey(SDL_SCANCODE_W, true);
            pressLootKey(SDL_SCANCODE_LSHIFT, true);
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
            pressLootKey(SDL_SCANCODE_W, false);
            pressLootKey(SDL_SCANCODE_LSHIFT, false);
            next();
        }
        break;
    case 4: { // what machines leave: walk up to a wreck, search it, look inside
        const Loot::Case& wreck = m_loot->cases().back();
        const auto wrecks = [&] { return std::count_if(m_loot->cases().begin(), m_loot->cases().end(), [](const Loot::Case& x) { return !x.machine.empty(); }); };
        const int last = static_cast<int>(m_loot->cases().size()) - 1;
        if (t == 0) m_loot->pack.bag.slots.assign(m_loot->pack.bag.slots.size(), {});
        if (t == 20) m_count = static_cast<int>(m_loot->ground().size());
        tap(21, SDL_SCANCODE_F9);
        if (t == 30) {
            check(wrecks() == 1 && wreck.machine == "lark" && wreck.sealed && static_cast<int>(m_loot->ground().size()) == m_count, "a broken machine leaves a wreck, and nothing on the ground");
            check(m_loot->target().type == Loot::Target::Type::None, "out of reach from where you stand");
            pressLootKey(SDL_SCANCODE_W, true);
        }
        if (t == 45) pressLootKey(SDL_SCANCODE_W, false);
        if (t == 60) {
            check(m_loot->target().type == Loot::Target::Type::Case && m_loot->target().index == last, "a few steps, and it can be searched");
        }
        tap(61, SDL_SCANCODE_E);
        if (t == 110) {
            check(m_loot->opening() == last && wreck.sealed && !m_screen.visible(), "one press of E gets into it");
            check(m_sim->lastNoise() > 18.0f, "which can be heard");
        }
        if (t == 165) {
            check(!wreck.sealed && m_screen.visible() && m_screen.openCase() == last, "the pack opens beside what is in it");
            check((wreck.core != kNullEntity) == m_loot->foundCore(wreck) && (wreck.glow != kNullEntity) == m_loot->foundCore(wreck), "only a discovered core and its light can show");
            m_count = filled(wreck.holds);
            check(m_count > 0, "and it is not empty");
        }
        tap(175, SDL_SCANCODE_R);
        if (t == 185) check(filled(wreck.holds) == m_count - 1 && m_loot->carried() > 0.0f, "R moves a part of it into the pack");
        tap(190, SDL_SCANCODE_TAB);
        for (int i = 0; i < 5; ++i) tap(200 + 10 * i, SDL_SCANCODE_F9);
        if (t == 260) {
            check(!m_screen.visible() && wrecks() == 6, "and so for each kind of machine");
            for (const Loot::Case& c : m_loot->cases())
                if (c.sealed && m_loot->holdsCore(c)) check(c.core == kNullEntity && c.glow == kNullEntity, "an unsearched wreck gives no hint of its core");
            m_count = -1;
            next();
        }
        break;
    }
    case 5: { // one of each kind of container: one press, and it is searched to the end
        const auto& kinds = m_data.containers;
        if (t == 0) {
            if (m_screen.visible()) closePack();
            ++m_count;
            const Container& k = kinds[static_cast<size_t>(m_count)];
            m_loot->start(m_lootOptions.seed, {{"yard", vec3(0.0f), {{{kLane, 0.0f}, k.id, "tools", 1}}}});
            standAt(m_loot->cases().front(), k.opening.stand);
        }
        const std::string name = kinds[static_cast<size_t>(m_count)].name;
        if (t == 20) check(m_loot->target().type == Loot::Target::Type::Case && c.view.tagged(), (name + ": ahead, with its tag on").c_str());
        tap(20, SDL_SCANCODE_E);
        if (t < 90) break;
        const bool done = !c.sealed && m_screen.visible() && !m_loot->searching(c);
        if (!done && t < 400) break;
        check(done && !c.view.tagged() && static_cast<int>(c.view.things().size()) == filled(c.holds) && filled(c.holds) > 0, (name + ": one press opens it, and what turned up lies in it").c_str());
        if (m_count + 1 < static_cast<int>(kinds.size())) {
            m_phaseStart = m_step; // the next one
            break;
        }
        {
            g_exitCode = m_failures ? 1 : 0;
            SD_INFO("selftest: {}", m_failures ? "FAILED" : "all passed");
            app().quit(g_exitCode);
            next();
        }
        break;
    }
    default: break;
    }
}

} // namespace wl
