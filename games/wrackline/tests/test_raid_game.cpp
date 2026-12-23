// Whole raids with the real parts and no screen: the machines, the tide, the pack and its guns, supply cases,
// quitting and going on, going down, and what comes home.
#include "GunMods.h"
#include "RaidGame.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
constexpr size_t kLightshipSkip = 1, kHatch = 7;

const LootData& items() {
    static const LootData d = [] {
        const auto text = [](const char* name) {
            std::ifstream in(std::string(WL_DATA_DIR) + "/" + name);
            std::stringstream s;
            s << in.rdbuf();
            return s.str();
        };
        LootData data;
        std::string error;
        REQUIRE_MESSAGE(data.parseItems(text("items.json"), &error), error);
        REQUIRE_MESSAGE(data.parseLoot(text("loot.json"), &error), error);
        return data;
    }();
    return d;
}

// The game, freshly started, with somebody at the keys.
struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning;
    RaidRules rules;
    RaidGame game;
    PlayerInput in;
    RaidUse use;
    std::vector<RaidEvent> seen;

    // blind: no machine sees anybody. The raid puts the difficulty on what it was built with, so it can't change later.
    explicit Play(bool blind = false) : tuning(blind ? blinded() : Tuning{}), game(world, physics, nav, tuning, rules, items(), art) {
        std::ifstream in(std::string(WL_DATA_DIR) + "/gun_mods.json");
        std::stringstream s;
        s << in.rdbuf();
        GunModCatalog mods = game.sim().loadout().catalog();
        std::string error;
        REQUIRE_MESSAGE(parseGunMods(mods, s.str(), &error), error);
        game.sim().setGunMods(std::move(mods));
    }
    static Tuning blinded() {
        Tuning t;
        RobotTuning& r = t.robots;
        r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
        return t;
    }

    void step() {
        game.step(in, use, kDt);
        physics.step(kDt);
        in.jumpPressed = in.crouchPressed = in.reloadPressed = in.healPressed = in.stimPressed = false;
        in.selectWeapon = -1;
        use.pressed = false;
        for (RaidEvent& e : game.events) seen.push_back(std::move(e));
        game.events.clear();
        game.sim().fx.clear();
        game.sim().marks.clear();
        game.loot().events.clear();
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt && game.running(); t += kDt) step();
    }
    bool until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return true;
            step();
        }
        return done();
    }
    void press() { use.pressed = true, step(); }
    void place(const vec3& at, float yaw = 0.0f) {
        Sim& s = game.sim();
        s.motor().teleport(at);
        s.setLook(yaw, 0.0f);
        run(0.2f);
    }
    void clock(double seconds) { game.skipAhead(static_cast<float>(seconds - game.raid()->seconds())); }
    vec3 feet() const { return game.sim().motor().feet(); }
    Pack& pack() { return game.loot().pack; }
    bool has(RaidFx fx) const {
        return std::any_of(seen.begin(), seen.end(), [&](const RaidEvent& e) { return e.type == fx; });
    }
    const RaidResult& result() const { return game.raid()->result(); }
    void breakUp(size_t robot) {
        Robot& r = *game.sim().robots()[robot];
        for (int i = 0; i < 400 && !r.dead(); ++i) r.hit(game.sim().context(), kNullEntity, 0, 1000.0f, 1.0f, r.position() + vec3(0, 0.6f, 0), {1, 0, 0});
        REQUIRE(r.dead());
    }
};

float standing(float x, float z) { return RaidGround::height(x, z); }
vec3 on(float x, float z) { return {x, standing(x, z) + 0.02f, z}; }

RaidProfile fresh() {
    RaidProfile p;
    p.home = RaidGame::firstHome(items());
    return p;
}
int atHome(const RaidProfile& p, const std::string& id) {
    int lost = 0, n = 0;
    for (const Thing& t : thingsFrom(p.home, items(), lost)) n += t.stack.item == id ? t.stack.count : 0;
    return n;
}

struct TempDir {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "wrackline_test_raid_game";
    TempDir() { std::filesystem::remove_all(path); }
    ~TempDir() { std::filesystem::remove_all(path); }
};
// Written, and read by a game that was started again.
RaidProfile quit(RaidProfile p, const RaidGame& g) {
    p.raid = g.checkpoint();
    TempDir dir;
    std::string error;
    {
        SaveSystem saves(dir.path.string());
        REQUIRE_MESSAGE(RaidStore(saves).write(p, &error), error);
    }
    SaveSystem saves(dir.path.string());
    RaidProfile q;
    REQUIRE_MESSAGE(RaidStore(saves).read(q, &error), error);
    REQUIRE(q.toJson() == p.toJson());
    return q;
}
void die(Play& p) {
    p.game.hurt(1000.0f, p.feet() + vec3(1, 0, 0));
    p.step();
    REQUIRE_FALSE(p.game.running());
    REQUIRE(p.result().how == RaidEnd::Down);
}
void leaveByGate(Play& p) {
    p.place(on(-42.5f, -14.0f));
    p.run(0.2f);
    REQUIRE_FALSE(p.game.running());
    REQUIRE(p.result().how == RaidEnd::Left);
}
} // namespace

TEST_CASE("raid: you set out with your own gear, as much as you can carry, and it is what you shoot with") {
    Play a;
    RaidProfile p = fresh();
    const int rounds = atHome(p, "halyard_round");
    a.game.begin(p, RaidGame::Kit::Own, 1);
    REQUIRE(a.game.running());
    CHECK(a.game.sim().guns().has(kHalyard));
    CHECK(a.game.sim().guns().has(kScupper));
    CHECK_FALSE(a.game.sim().guns().has(kBodkin));
    CHECK(a.pack().count("halyard_round") + atHome(p, "halyard_round") == rounds);
    const int with = a.pack().count("halyard_round");
    REQUIRE(with > 28);
    // A shot takes a round out of the pack, a reload takes none.
    a.in.fireHeld = true;
    a.run(1.0f);
    a.in.fireHeld = false;
    const int after = a.pack().count("halyard_round");
    CHECK(after < with - 3);
    CHECK(after == a.game.sim().supplies().guns.rounds[kHalyard]);
    a.in.reloadPressed = true;
    a.run(4.0f);
    CHECK(a.pack().count("halyard_round") == after);
    // And the other gun its own.
    const int shells = a.pack().count("scupper_round");
    a.in.selectWeapon = kScupper;
    a.run(1.5f);
    a.in.firePressed = a.in.fireHeld = true;
    a.step();
    a.in.firePressed = a.in.fireHeld = false;
    a.run(0.2f);
    CHECK(a.pack().count("scupper_round") == shells - 1);
    CHECK(a.pack().count("halyard_round") == after);
}

TEST_CASE("raid: bandages and gadgets come out of the pack") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 2);
    const int bandages = a.pack().count("bandage"), bells = a.pack().count("decoy_bell");
    REQUIRE(bandages > 0);
    REQUIRE(bells > 0);
    a.game.hurt(40.0f, a.feet() + vec3(1, 0, 0));
    a.run(0.2f);
    a.in.healPressed = true;
    a.run(6.0f);
    CHECK(a.pack().count("bandage") == bandages - 1);
    CHECK(a.game.sim().health() > 65.0f);
    a.game.sim().gadgetInput.held = true;
    a.run(0.5f);
    a.game.sim().gadgetInput.held = false;
    a.run(1.0f);
    CHECK(a.pack().count("decoy_bell") == bells - 1);
    CHECK(a.game.sim().gadgets().count(Gadget::DecoyBell) == bells - 1);
}

TEST_CASE("raid: a stim comes out of the pack") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 2);
    const int stims = a.pack().count("stim");
    REQUIRE(stims > 0);
    a.run(0.2f);
    a.game.sim().motor().setStamina(0.0f);
    a.in.stimPressed = true;
    a.run(1.0f);
    CHECK(a.game.sim().stimming());
    CHECK(a.pack().count("stim") == stims - 1); // as soon as it is opened
    const float before = a.game.sim().motor().stamina();
    CHECK(before < 0.5f * a.tuning.move.staminaMax);
    a.run(0.6f);
    CHECK(a.game.sim().motor().stamina() == doctest::Approx(a.tuning.move.staminaMax));
    CHECK(a.pack().count("stim") == stims - 1);
}

namespace {
RaidProfile withVest(const char* vest = "vest_50") {
    RaidProfile p = fresh();
    p.home.push_back(toJson(Things{{{Where::Storage, 0}, {vest, 1, 1}}})[0]);
    return p;
}
} // namespace

TEST_CASE("raid: the vest you wear takes the hits, and its wear stays with it") {
    Play a(true);
    RaidProfile p = withVest();
    a.game.begin(p, RaidGame::Kit::Own, 3);
    a.run(0.2f);
    Stack& on = a.pack().kit.slots[Pack::kVest];
    REQUIRE(on.item == "vest_50");
    const Sim& sim = a.game.sim();
    CHECK(sim.vest() == 50.0f);
    const auto hit = [&](float damage) {
        a.game.hurt(damage, a.feet() + vec3(2, 1, 0));
        a.step();
    };
    hit(20.0f);
    CHECK(sim.vest() == doctest::Approx(30.0f));
    CHECK(sim.health() == 100.0f);
    a.run(5.0f);
    CHECK(sim.vest() == doctest::Approx(30.0f)); // nothing mends it here

    // Off: the next hit is yours. On again: as it was.
    Loot& loot = a.game.loot();
    const Loot::Slot kit{Where::Kit, Pack::kVest};
    REQUIRE(loot.moveAny(kit, Where::Pack, 1, -1) == 1);
    hit(10.0f);
    CHECK(sim.vestMost() == 0.0f);
    CHECK(sim.health() == doctest::Approx(90.0f));
    const auto inBag = [&] {
        for (size_t i = 0; i < a.pack().bag.slots.size(); ++i)
            if (a.pack().bag.slots[i].item == "vest_50") return static_cast<int>(i);
        return -1;
    };
    REQUIRE(loot.move({Where::Pack, inBag()}, kit, 1, -1) == 1);
    a.step();
    CHECK(sim.vest() == doctest::Approx(30.0f));

    // On the ground and up again.
    REQUIRE(loot.drop(kit, 1, -1) == 1);
    a.step();
    CHECK(sim.vestMost() == 0.0f);
    const auto lying = std::find_if(loot.ground().begin(), loot.ground().end(), [](const auto& i) { return i.stack.item == "vest_50"; });
    REQUIRE(lying != loot.ground().end());
    CHECK(lying->stack.worn == doctest::Approx(20.0f));

    // A better one over it, and used up to the last point.
    on = {"vest_75", 1};
    a.step();
    CHECK(sim.vest() == 75.0f);
    hit(80.0f);
    CHECK(sim.vest() == 0.0f);
    CHECK(sim.vestMost() == 75.0f);
    CHECK(sim.health() == doctest::Approx(85.0f));
    hit(5.0f);
    CHECK(sim.health() == doctest::Approx(80.0f));
}

TEST_CASE("raid: a worn vest is saved with the raid, and whole in the next one") {
    Play a(true);
    RaidProfile p = withVest();
    a.game.begin(p, RaidGame::Kit::Own, 3);
    a.game.hurt(33.3f, a.feet() + vec3(2, 1, 0));
    // Not even a step between the hit and the save.
    const RaidProfile kept = quit(p, a.game);
    {
        Play b(true);
        std::string error;
        REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
        CHECK(b.game.checkpoint() == a.game.checkpoint());
        CHECK(b.game.sim().vest() == doctest::Approx(16.7f));
        b.run(0.5f);
        CHECK(b.game.sim().vest() == doctest::Approx(16.7f));
        CHECK(b.game.sim().health() == 100.0f);
    }
    leaveByGate(a);
    p.finish(a.result());
    CHECK(atHome(p, "vest_50") == 1);
    a.game.begin(p, RaidGame::Kit::Own, 4);
    a.step();
    CHECK(a.game.sim().vest() == 50.0f);

    // The one in a lost pack too.
    a.place(on(0, -60));
    die(a);
    p.finish(a.result());
    REQUIRE(p.pack);
    a.game.begin(p, RaidGame::Kit::Free, 5);
    a.place(a.game.raid()->lostPack()->at + vec3(0.5f, 0.1f, 0));
    a.press();
    REQUIRE(a.pack().count("vest_50") == 1);
    a.step();
    CHECK(a.game.sim().vest() == 50.0f);
}

TEST_CASE("raid: quiet boots on your feet are quieter, in the pack they are not") {
    Play a(true);
    RaidProfile p;
    a.game.begin(p, RaidGame::Kit::Free, 3);
    a.in.move = {0, 1};
    const auto heard = [&] {
        float most = 0.0f;
        a.run(1.0f);
        for (int i = 0; i < 60; ++i) {
            a.step();
            most = std::max(most, a.game.sim().lastNoise());
        }
        return most;
    };
    Stack boots{"quiet_boots", 1};
    const float bare = heard();
    REQUIRE(bare > 10.0f);
    REQUIRE(a.pack().bag.add(items(), boots) == 1);
    CHECK(heard() == doctest::Approx(bare));
    a.pack().kit.slots[Pack::kBoots] = {"quiet_boots", 1};
    CHECK(heard() == doctest::Approx(0.6f * bare).epsilon(0.05));
}

TEST_CASE("raid: the settings chosen while one runs are there in the next") {
    Play a(true);
    RaidProfile p;
    a.game.begin(p, RaidGame::Kit::Free, 3);
    a.tuning.camera.fov = 66.0f;
    a.tuning.controls.invertY = true;
    a.run(0.2f);
    leaveByGate(a);
    p.finish(a.result());
    a.game.begin(p, RaidGame::Kit::Free, 4);
    CHECK(a.tuning.camera.fov == 66.0f);
    CHECK(a.tuning.controls.invertY);
    a.run(0.5f);
    CHECK(a.game.sim().camera(1.0f).fov == doctest::Approx(66.0f).epsilon(0.01));
}

TEST_CASE("raid: what you carry slows you down") {
    Play a(true);
    RaidProfile p;
    a.game.begin(p, RaidGame::Kit::Free, 3);
    a.step();
    const float light = a.game.sim().motor().load();
    Stack more{"halyard_round", 60};
    a.pack().bag.add(items(), more);
    a.step();
    CHECK(a.game.sim().motor().load() > light);
}

TEST_CASE("raid: a supply case is heard, and what was in it goes home through the gate") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 4);
    REQUIRE(a.game.loot().cases().size() > 5);
    const Loot::Case& c = a.game.loot().cases().front();
    const vec3 front = c.spot.position + quat(vec3(0, c.spot.yaw, 0)) * vec3(0, 0, 1.2f);
    a.place(front + vec3(0, 0.05f, 0), c.spot.yaw);
    a.game.sim().setLook(std::atan2(-(c.spot.position - a.feet()).x, -(c.spot.position - a.feet()).z), -0.5f);
    a.run(0.5f);
    REQUIRE(a.game.loot().target().type == Loot::Target::Type::Case);
    a.use.held = true;
    a.press();
    CHECK(a.game.loot().opening() == 0);
    REQUIRE(a.until([&] { return !a.game.loot().cases().front().sealed; }, 12.0f));
    a.use.held = false;
    Loot& l = a.game.loot();
    std::string found;
    int count = 0;
    for (size_t i = 0; i < l.cases().front().holds.slots.size(); ++i)
        if (const Stack s = l.cases().front().holds.slots[i]; !s.empty() && found.empty()) {
            count = l.moveAny({Where::Case, static_cast<int>(i)}, Where::Pack, s.count, 0);
            if (count > 0) found = s.item;
        }
    REQUIRE_FALSE(found.empty());
    const int before = atHome(p, found), with = a.pack().count(found);
    leaveByGate(a);
    p.finish(a.result());
    CHECK(atHome(p, found) == before + with);
    CHECK(atHome(p, "halyard") == 1);
}

TEST_CASE("raid: a skip that you call comes, takes you home, and is heard") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 5);
    a.clock(300);
    a.place(on(20, -83));
    REQUIRE_FALSE(a.game.prompt().empty());
    a.press();
    REQUIRE(a.has(RaidFx::SkipCalled));
    const Json next = a.game.sim().hearing().save()["next"]; // what the machines hear in the next step
    REQUIRE(next.size() == 1);
    CHECK(next[0]["kind"] == static_cast<int>(wl::Sound::Winch));
    CHECK(next[0]["radius"] == a.rules.times.skipNoise);
    a.place(on(20, -78));
    REQUIRE(a.until([&] { return !a.game.running(); }, 90.0f));
    CHECK(a.result().how == RaidEnd::Left);
    CHECK(a.result().exit == a.game.map().exits[kLightshipSkip].name);
}

TEST_CASE("raid: the hatch opens for the key, which lies in the hut by the ponds") {
    Play a(true);
    RaidProfile p;
    a.game.begin(p, RaidGame::Kit::Free, 6);
    a.clock(500); // the sea is off the ponds
    const std::vector<RaidThing> things = a.game.ground().things();
    const auto key = std::find_if(things.begin(), things.end(), [](const RaidThing& t) { return t.item == kHatchKey; });
    REQUIRE(key != things.end());
    a.place(on(key->at.x, key->at.z + 1.0f));
    a.game.sim().setLook(0.0f, -0.8f);
    a.run(0.3f);
    REQUIRE(a.game.loot().target().type == Loot::Target::Type::Item);
    a.press();
    CHECK_MESSAGE(a.pack().count(kHatchKey) == 1, a.game.loot().notice);
    const ExitPlace& e = a.game.map().exits[kHatch];
    a.place(e.at + vec3(0, 0.05f, 0));
    REQUIRE_FALSE(a.game.prompt().empty());
    a.press();
    a.until([&] { return !a.game.running(); }, 15.0f);
    REQUIRE_FALSE(a.game.running());
    CHECK(a.result().how == RaidEnd::Left);
}

TEST_CASE("raid: a full lost pack fits when you come for it with the free kit") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 18);
    a.place(on(0, -60));
    for (const char* id : {"books", "tools", "copper_cable", "medicine"}) REQUIRE(a.pack().bag.add(items(), id, 1) == 1);
    const std::vector<std::string> kinds{"halyard", "scupper", "halyard_round", "scupper_round", "bandage", "decoy_bell", "fog_pot", "limpet_charge", "books", "tools", "copper_cable", "medicine", "pack"};
    std::vector<int> had;
    for (const std::string& id : kinds) had.push_back(a.pack().count(id));
    die(a);
    p.finish(a.result());
    REQUIRE(p.pack);
    a.game.begin(p, RaidGame::Kit::Free, 19);
    std::vector<int> free;
    for (const std::string& id : kinds) free.push_back(a.pack().count(id));
    a.place(a.game.raid()->lostPack()->at + vec3(0.5f, 0.1f, 0));
    a.press();
    CHECK_FALSE(a.game.raid()->lostPack());
    for (size_t i = 0; i < kinds.size(); ++i) CHECK_MESSAGE(a.pack().count(kinds[i]) == had[i] + free[i], kinds[i]);
    CHECK(a.pack().kit.slots[Pack::kPack].item == "pack"); // on your back, with the small one in it
    CHECK(a.pack().count("small_pack") == 1);
}

TEST_CASE("raid: a machine that comes apart leaves its parts, once") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 7);
    const auto& robots = a.game.sim().robots();
    REQUIRE(robots.size() == 10);
    // The Keelyard's Locker, seen from the embankment.
    size_t locker = 0;
    for (size_t i = 0; i < robots.size(); ++i)
        if (robots[i]->kind() == RobotKind::Locker) locker = i;
    REQUIRE(robots[locker]->kind() == RobotKind::Locker);
    const size_t before = a.game.loot().ground().size();
    a.place(on(40, -347));
    a.breakUp(locker);
    REQUIRE(a.until([&] { return robots.size() <= locker || robots[locker]->finished(); }, 20.0f));
    a.run(1.0f);
    const size_t after = a.game.loot().ground().size();
    MESSAGE((after - before) << " stacks fell out");
    a.run(3.0f);
    CHECK(a.game.loot().ground().size() == after);
}

TEST_CASE("raid: the Gantry can be asked for its place, and what it was made of lies where you can get at it") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 7);
    const auto& robots = a.game.sim().robots();
    size_t it = 0;
    for (size_t i = 0; i < robots.size(); ++i)
        if (robots[i]->kind() == RobotKind::Gantry) it = i;
    REQUIRE(robots[it]->kind() == RobotKind::Gantry);
    REQUIRE(a.game.gantryAt());
    CHECK(*a.game.gantryAt() == robots[it]->position());
    CHECK(std::string(RaidGround::siteAt(a.game.gantryAt()->z)) == "Outfall");
    a.clock(500); // its round has begun
    a.run(20.0f);
    CHECK(*a.game.gantryAt() == robots[it]->position());
    a.place(on(40, -347));
    const vec3 stood = robots[it]->position();
    const auto before = a.game.loot().ground();
    a.breakUp(it);
    CHECK_FALSE(a.game.gantryAt());
    REQUIRE(a.until([&] { return robots[it]->finished(); }, 20.0f));
    a.run(1.0f);
    const auto& after = a.game.loot().ground();
    MESSAGE((after.size() - before.size()) << " stacks fell out");
    REQUIRE(after.size() > before.size());
    for (const auto& g : after) {
        if (std::any_of(before.begin(), before.end(), [&](const auto& b) { return b.entity == g.entity; })) continue;
        const vec3 at = a.game.loot().position(g);
        const float far = glm::length(vec2(at.x - stood.x, at.z - stood.z));
        CAPTURE(g.stack.item);
        CHECK(far > 1.8f); // not in the turret, which is 3.5 m wide
        CHECK(far < 7.0f);
    }
}

TEST_CASE("raid: a gun part out of the pack goes on in the field, and the old one goes into the pack") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 8);
    REQUIRE(a.game.hasPart("halyard_magazine_long"));
    a.run(1.0f); // onto the feet
    std::string why;
    // One that is not in the pack does not go on.
    CHECK_MESSAGE(a.game.sim().fitPart(kHalyard, GunSlot::Magazine, "halyard_magazine_heavy", &why) == Sim::FitAnswer::Started, why);
    a.run(12.0f);
    CHECK(a.game.sim().loadout().fitted(kHalyard, GunSlot::Magazine) == nullptr);
    REQUIRE(a.game.sim().fitPart(kHalyard, GunSlot::Magazine, "halyard_magazine_long", &why) == Sim::FitAnswer::Started);
    a.run(12.0f);
    REQUIRE(a.game.sim().loadout().fitted(kHalyard, GunSlot::Magazine));
    CHECK(a.game.sim().loadout().fitted(kHalyard, GunSlot::Magazine)->id == "halyard_magazine_long");
    CHECK(a.pack().bag.count("halyard_magazine_long") == 0);
    REQUIRE(a.game.sim().fitPart(kHalyard, GunSlot::Magazine, "", &why) == Sim::FitAnswer::Started);
    a.run(12.0f);
    CHECK(a.game.sim().loadout().fitted(kHalyard, GunSlot::Magazine) == nullptr);
    CHECK(a.pack().bag.count("halyard_magazine_long") == 1);
}

// --- The sea ----------------------------------------------------------------------------------

TEST_CASE("raid: the water comes up as the raid's clock says, and the last of it takes whoever is left") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 9);
    a.clock(500);
    const float low = a.game.water();
    a.clock(1200);
    a.step();
    CHECK(a.game.water() > low + 1.0f);
    a.clock(1590);
    REQUIRE(a.until([&] { return !a.game.running(); }, 60.0f));
    CHECK(a.result().how == RaidEnd::Sea);
    p.finish(a.result());
    CHECK(atHome(p, "halyard") == 0);
}

// --- Quitting and going on --------------------------------------------------------------------

namespace {
// Quits where it is and goes on in a second game: the same at once, and the same later.
void quitAndCompare(Play& a, const RaidProfile& p, bool blind, float seconds, const std::function<void(Play&, int)>& keys, float apart) {
    const RaidProfile kept = quit(p, a.game);
    Play b(blind);
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    const Json x = a.game.checkpoint(), y = b.game.checkpoint();
    CHECK_MESSAGE(x == y, Json::diff(x, y).dump().substr(0, 1500));
    CHECK(b.game.water() == a.game.water());
    float most = 0.0f;
    for (int i = 0; static_cast<float>(i) * kDt < seconds && (a.game.running() || b.game.running()); ++i) {
        for (Play* q : {&a, &b}) {
            keys(*q, i);
            q->step();
        }
        most = std::max(most, glm::length(a.feet() - b.feet()));
    }
    MESSAGE("bodies at most " << most << " m apart; health " << a.game.sim().health() << " and " << b.game.sim().health());
    CHECK(most < apart);
    CHECK(a.game.running() == b.game.running());
    CHECK(a.game.raid()->seconds() == b.game.raid()->seconds());
    CHECK(a.game.loot().pack.all() == b.game.loot().pack.all());
}
} // namespace

TEST_CASE("raid: quit and gone on with after a walk, a case and some shots, everything is as it was") {
    Play a;
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 10);
    a.in.move = {0, 1};
    a.in.fireHeld = true;
    a.run(2.0f);
    a.in.fireHeld = false;
    a.run(3.0f);
    a.in.move = {0, 0};
    a.run(1.0f);
    quitAndCompare(a, p, false, 20.0f, [](Play& q, int i) { q.in.move = {0, i > 60 && i < 400 ? 1.0f : 0.0f}; }, 0.1f);
}

TEST_CASE("raid: quit in the middle of a fight, the machines still know you and the fight goes on") {
    Play a;
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 11);
    a.place(on(2, -135), 0.0f);
    const auto fighting = [](Play& q) {
        return std::any_of(q.game.sim().robots().begin(), q.game.sim().robots().end(), [](const auto& r) { return r->mood() == Mood::Hostile; });
    };
    REQUIRE(a.until([&] { return fighting(a); }, 40.0f));
    a.run(1.5f);
    REQUIRE(a.game.sim().alive());
    const RaidProfile kept = quit(p, a.game);
    Play b;
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    CHECK(b.game.checkpoint() == a.game.checkpoint());
    CHECK(b.game.sim().health() == a.game.sim().health());
    // It goes on without being noticed anew.
    CHECK(fighting(b));
}

TEST_CASE("raid: quit while the skip is on its way, it comes and takes you home") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 12);
    a.clock(300);
    a.place(on(20, -83));
    a.press();
    REQUIRE(a.has(RaidFx::SkipCalled));
    a.place(on(20, -78));
    a.run(5.0f);
    quitAndCompare(a, p, true, 90.0f, [](Play&, int) {}, 0.05f);
    REQUIRE_FALSE(a.game.running());
    CHECK(a.result().how == RaidEnd::Left);
}

TEST_CASE("raid: quit while swimming, you swim there again and nothing hurt you") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 13);
    a.clock(1100);
    a.place(on(0, -291));
    REQUIRE(a.until([&] { return a.game.sim().motor().state() == MoveState::Swim; }, 20.0f));
    a.run(1.0f);
    const float health = a.game.sim().health();
    const RaidProfile kept = quit(p, a.game);
    Play b;
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    b.run(1.0f);
    CHECK(b.game.sim().motor().state() == MoveState::Swim);
    CHECK(b.game.sim().health() == doctest::Approx(health).epsilon(0.02));
}

TEST_CASE("raid: a machine that was broken stays broken, and its parts lie where they fell") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 14);
    const auto alive = [](Play& q) {
        return std::count_if(q.game.sim().robots().begin(), q.game.sim().robots().end(), [](const auto& r) { return !r->dead(); });
    };
    a.breakUp(2);
    a.run(12.0f);
    CHECK(alive(a) == 9);
    const size_t lies = a.game.loot().ground().size();
    const RaidProfile kept = quit(p, a.game);
    Play b;
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    CHECK(alive(b) == 9);
    b.run(2.0f);
    CHECK(alive(b) == 9);
    CHECK(b.game.loot().ground().size() == lies);
}

TEST_CASE("raid: a damaged checkpoint is refused with a reason, and undoing it gives everything back") {
    Play a;
    RaidProfile p = fresh();
    const int rounds = atHome(p, "halyard_round");
    a.game.begin(p, RaidGame::Kit::Own, 15);
    a.run(1.0f);
    RaidProfile kept = quit(p, a.game);
    const Json good = kept.raid;
    Play b;
    for (const char* where : {"/raid", "/carried", "/parts/loot", "/parts/game", "/parts/game/robots", "/parts/loot/cases", "/raid/seconds", "/parts/game/health"}) {
        CAPTURE(where);
        const Json::json_pointer at(where);
        REQUIRE(good.contains(at));
        kept.raid = good;
        kept.raid[at] = "?";
        std::string error;
        CHECK_FALSE(b.game.resume(kept, &error));
        CHECK_FALSE(error.empty());
        CHECK_FALSE(b.game.running());
        CHECK(b.pack().all().empty());
    }
    b.game.undo(kept);
    CHECK_FALSE(kept.inRaid());
    CHECK(atHome(kept, "halyard_round") == rounds);
    CHECK(atHome(kept, "halyard") == 1);
    // And the good one still works after all that.
    kept.raid = good;
    std::string error;
    CHECK_MESSAGE(b.game.resume(kept, &error), error);
    CHECK(b.game.running());
}

// --- Going down -------------------------------------------------------------------------------

TEST_CASE("raid: you go down, and in the next raid your pack lies on the wrack line with your gun in it") {
    Play a;
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 16);
    a.place(on(0, -60));
    const int rounds = a.pack().count("halyard_round");
    die(a);
    // It stays so: nothing goes on after it.
    const double when = a.game.raid()->seconds();
    a.run(2.0f);
    a.game.step(a.in, a.use, kDt);
    CHECK(a.game.raid()->seconds() == when);
    p.finish(a.result());
    CHECK_FALSE(p.inRaid());
    CHECK(atHome(p, "halyard") == 0);
    REQUIRE(p.pack);

    a.game.begin(p, RaidGame::Kit::Free, 17);
    CHECK(a.game.sim().alive());
    CHECK(a.game.sim().health() == a.tuning.health.health);
    CHECK_FALSE(a.game.sim().guns().has(kHalyard));
    CHECK(a.game.sim().guns().has(kBodkin));
    REQUIRE(a.game.raid()->lostPack());
    a.place(a.game.raid()->lostPack()->at + vec3(0.5f, 0.1f, 0));
    REQUIRE_FALSE(a.game.prompt().empty());
    a.press();
    CHECK_FALSE(a.game.raid()->lostPack());
    CHECK(a.pack().count("halyard") == 1);
    CHECK(a.pack().count("halyard_round") > 0);
    CHECK(a.pack().count("halyard_round") <= rounds);
    a.step();
    CHECK(a.game.sim().guns().has(kHalyard));
}

TEST_CASE("raid: down on Calm Water you keep what you set out with, on Spring Tide only the pouch") {
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Spring}) {
        CAPTURE(static_cast<int>(d));
        Play a;
        RaidProfile p = fresh();
        p.difficulty = d;
        a.game.begin(p, RaidGame::Kit::Own, 18);
        Stack found{"bolts", 5};
        REQUIRE(a.pack().bag.add(items(), found) == 5);
        a.step();
        die(a);
        p.finish(a.result());
        CHECK(atHome(p, "halyard") == (d == Difficulty::Calm ? 1 : 0));
        CHECK(atHome(p, "bolts") == 0);
        CHECK_FALSE(p.pack);
    }
}

TEST_CASE("raid: the free kit is there every time and never piles up at home") {
    Play a;
    RaidProfile p;
    for (int i = 0; i < 3; ++i) {
        a.game.begin(p, RaidGame::Kit::Free, 20 + static_cast<u32>(i));
        CHECK(a.game.sim().guns().has(kBodkin));
        CHECK(a.pack().count("bodkin_round") == 24);
        a.run(0.5f);
        leaveByGate(a);
        p.finish(a.result());
        CHECK(p.home.empty());
    }
}

// --- The guns of the longer line-up ------------------------------------------------------------

namespace {
GunLevels levels() {
    std::ifstream in(std::string(WL_DATA_DIR) + "/gun_levels.json");
    std::stringstream s;
    s << in.rdbuf();
    GunLevels l;
    std::string error;
    REQUIRE_MESSAGE(parseGunLevels(l, s.str(), &error), error);
    return l;
}
RaidProfile owning(const std::vector<Stack>& stacks) {
    RaidProfile p;
    Things t;
    for (const Stack& s : stacks) t.push_back({{Where::Storage, 0}, s});
    p.home = toJson(t);
    return p;
}
} // namespace

TEST_CASE("raid: two of the new guns with the same rounds, raised, saved and gone on with") {
    Play a(true), b(true);
    a.game.sim().setGunLevels(levels());
    b.game.sim().setGunLevels(levels());
    RaidProfile p = owning({{.item = "pack", .count = 1}, {.item = "donkey", .count = 1}, {.item = "gaff", .count = 1, .level = 4}, {.item = "halyard_round", .count = 60}, {.item = "halyard_round", .count = 25}});
    a.game.begin(p, RaidGame::Kit::Own, 5);
    REQUIRE(a.game.running());
    const auto& guns = a.game.sim().guns();
    CHECK(guns.has(kDonkey));
    CHECK(guns.has(kGaff));
    CHECK_FALSE(guns.has(kHalyard));
    CHECK(guns.onKey(0) == kDonkey);
    CHECK(guns.onKey(1) == kGaff);
    CHECK(guns.onKey(2) == -1);
    CHECK(guns.current() == kDonkey);
    CHECK(guns.weapon(kGaff).falloffStart == 60.0f); // level IV
    CHECK(guns.weapon(kDonkey) == a.tuning.weapons[kDonkey]);
    CHECK(guns.ammo(kDonkey) + guns.ammo(kGaff) + guns.reserve(kGaff) == 85);

    // You only walk while the Donkey is out.
    const auto speed = [&] {
        a.place(on(-20.0f, -20.0f));
        const vec3 from = a.feet();
        a.in.move = {0, 1};
        a.in.sprint = true;
        a.run(2.0f);
        a.in.move = {0, 0};
        a.in.sprint = false;
        a.run(0.5f);
        return glm::length(vec2(a.feet().x - from.x, a.feet().z - from.z)) / 2.0f;
    };
    const float slow = speed();

    int left = 85;
    const auto fire = [&](float seconds) {
        const int before = a.pack().count("halyard_round");
        a.in.fireHeld = a.in.firePressed = true;
        a.run(seconds);
        a.in.fireHeld = a.in.firePressed = false;
        a.step();
        left = a.pack().count("halyard_round");
        CHECK(left < before);
        CHECK(guns.ammo(kDonkey) + guns.ammo(kGaff) + guns.reserve(kGaff) == left); // both out of one supply
    };
    fire(1.0f);
    a.in.selectWeapon = guns.onKey(1);
    a.run(2.0f);
    REQUIRE(guns.current() == kGaff);
    const float quick = speed();
    MESSAGE("with the Donkey " << slow << " m/s, with the Gaff " << quick << " m/s");
    CHECK(quick > 1.5f * slow);
    fire(0.5f);
    a.in.reloadPressed = true;
    a.run(3.0f);
    CHECK(a.pack().count("halyard_round") == left); // a reload takes none

    p.raid = a.game.checkpoint();
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(p, &error), error);
    CHECK(a.game.checkpoint() == b.game.checkpoint());
    const auto& again = b.game.sim().guns();
    CHECK(again.current() == kGaff);
    CHECK(again.onKey(0) == kDonkey);
    CHECK(again.ammo(kGaff) == guns.ammo(kGaff));
    CHECK(again.ammo(kDonkey) == guns.ammo(kDonkey));
    CHECK(again.weapon(kGaff) == guns.weapon(kGaff));
    CHECK(b.pack().count("halyard_round") == left);

    // Home with it, and it is still level IV.
    leaveByGate(b);
    p.finish(b.result());
    int lost = 0, raised = 0;
    for (const Thing& t : thingsFrom(p.home, items(), lost)) raised += t.stack.item == "gaff" && t.stack.level == 4;
    CHECK(raised == 1);
    CHECK(atHome(p, "halyard_round") == left);
}

TEST_CASE("raid: a gun that is raised is lost with its level when you go down") {
    Play a(true);
    RaidProfile p = owning({{.item = "gaff", .count = 1, .level = 3}});
    p.difficulty = Difficulty::Spring;
    a.game.begin(p, RaidGame::Kit::Own, 6);
    die(a);
    p.finish(a.result());
    CHECK(atHome(p, "gaff") == 0);
}

TEST_CASE("raid: one saved when there were three guns can still be gone on with") {
    Play a(true), b(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 7);
    a.in.fireHeld = true;
    a.run(0.5f);
    a.in.fireHeld = false;
    a.run(0.5f);
    Json raid = a.game.checkpoint();
    int cut = 0;
    const std::function<void(Json&)> shorten = [&](Json& j) {
        if (j.is_object() && j.contains("ammo") && j["ammo"].is_array() && j["ammo"].size() == kWeaponCount) j["ammo"].erase(j["ammo"].begin() + 3, j["ammo"].end()), ++cut;
        if (j.is_structured())
            for (Json& x : j) shorten(x);
    };
    shorten(raid);
    REQUIRE(cut == 1);
    p.raid = raid;
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(p, &error), error);
    CHECK(b.game.sim().guns().ammo(kHalyard) == a.game.sim().guns().ammo(kHalyard));
    CHECK(b.game.sim().guns().ammo(kScupper) == a.game.sim().guns().ammo(kScupper));
}
