// Whole raids with the real parts and no screen: the machines, the tide, the pack and its guns, supply cases,
// quitting and going on, going down, and what comes home.
#include "GunMods.h"
#include "RaidGame.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <map>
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
        in.jumpPressed = in.crouchPressed = in.reloadPressed = in.healPressed = false;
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
    a.press();
    CHECK(a.game.loot().opening() == 0);
    REQUIRE(a.until([&] { return !a.game.loot().cases().front().sealed; }, 12.0f));
    a.use.looking = 0;
    REQUIRE(a.until([&] { return !a.game.loot().searching(a.game.loot().cases().front()); }, 12.0f));
    a.use.looking = -1;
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

namespace {
std::vector<int> wrecks(Play& p) { // which of the cases are
    std::vector<int> out;
    for (size_t i = 0; i < p.game.loot().cases().size(); ++i)
        if (!p.game.loot().cases()[i].machine.empty()) out.push_back(static_cast<int>(i));
    return out;
}
const Loot::Case& caseOf(Play& p, int i) { return p.game.loot().cases()[static_cast<size_t>(i)]; }
size_t robotOf(Play& p, RobotKind kind) {
    const auto& robots = p.game.sim().robots();
    const auto it = std::find_if(robots.begin(), robots.end(), [&](const auto& r) { return r->kind() == kind; });
    REQUIRE(it != robots.end());
    return static_cast<size_t>(it - robots.begin());
}
// Beside it, looking at it: from whichever of its sides there is room on.
void standBy(Play& p, int index) {
    const Loot::Case c = caseOf(p, index);
    const vec3 half = items().machines.at(c.machine).half;
    for (const vec3& side : {vec3(half.x + 0.9f, 0, 0), vec3(-half.x - 0.9f, 0, 0), vec3(0, 0, half.z + 0.9f), vec3(0, 0, -half.z - 0.9f)}) {
        const vec3 at = c.spot.position + glm::angleAxis(c.spot.yaw, math::kUp) * side;
        p.place(at + vec3(0, 0.3f, 0));
        p.run(0.4f);
        for (int i = 0; i < 4; ++i) { // the camera swings as you turn
            const vec3 d = c.spot.position + vec3(0, half.y, 0) - p.game.sim().camera(1.0f).eye;
            p.game.sim().setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, glm::length(vec2(d.x, d.z))));
            p.run(0.1f);
        }
        if (p.game.loot().target().type == Loot::Target::Type::Case && p.game.loot().target().index == index) return;
    }
}
} // namespace

TEST_CASE("raid: a machine that comes apart leaves one wreck where it lies, to be searched") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 7);
    const auto& robots = a.game.sim().robots();
    REQUIRE(robots.size() == 9);
    const size_t locker = robotOf(a, RobotKind::Locker); // the Keelyard's, seen from the embankment
    const size_t before = a.game.loot().ground().size(), cases = a.game.loot().cases().size();
    CHECK(wrecks(a).empty());
    a.place(on(40, -347));
    a.breakUp(locker);
    REQUIRE(a.until([&] { return robots[locker]->finished(); }, 20.0f));
    a.run(4.0f);
    CHECK(a.game.loot().ground().size() == before); // nothing falls out
    CHECK(a.game.loot().cases().size() == cases + 1);
    REQUIRE(wrecks(a).size() == 1);
    const int w = wrecks(a).front();
    const Loot::Case c = caseOf(a, w);
    CHECK(c.machine == "locker");
    CHECK(c.sealed);
    CHECK_FALSE(c.body); // the robot itself lies there
    CHECK(glm::length(c.spot.position - robots[locker]->position()) < 0.3f);
    CHECK(c.spot.yaw == robots[locker]->yaw());

    standBy(a, w);
    REQUIRE(a.game.loot().target().type == Loot::Target::Type::Case);
    REQUIRE(a.game.loot().target().index == w);
    a.press();
    CHECK(a.game.loot().opening() == w);
    a.run(0.5f);
    const Json heard = a.game.sim().hearing().save()["next"]; // what the machines hear in the next step
    CHECK(std::any_of(heard.begin(), heard.end(), [](const Json& n) { return n["radius"] == items().rules.searchNoise; }));
    a.run(items().machines.at("locker").openTime - 0.5f + 0.1f);
    CHECK_FALSE(caseOf(a, w).sealed);
    CHECK(a.game.loot().searching(caseOf(a, w)));
    a.use.looking = w;
    REQUIRE(a.until([&] { return !a.game.loot().searching(caseOf(a, w)); }, 12.0f));
    a.use.looking = -1;
    // The first thing goes into the pack and stays out of the wreck, also when you go on another day.
    const Stack first = c.holds.slots[0];
    a.pack().bag.slots.assign(a.pack().bag.slots.size(), {});
    CHECK(a.game.loot().moveAny({Where::Case, 0}, Where::Pack, first.count, w) == first.count);
    CHECK(a.pack().bag.count(first.item) == first.count);
    const RaidProfile kept = quit(p, a.game);
    Play b(true);
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    b.run(2.0f);
    REQUIRE(wrecks(b) == std::vector<int>{w});
    CHECK_FALSE(caseOf(b, w).sealed);
    CHECK(caseOf(b, w).holds.slots[0].empty());
    CHECK(caseOf(b, w).holds.slots == caseOf(a, w).holds.slots);
}

TEST_CASE("raid: every kind of machine leaves its own wreck, and each can be got at") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 20);
    const auto& robots = a.game.sim().robots();
    for (size_t i = 0; i < robots.size(); ++i) a.breakUp(i);
    REQUIRE(a.until([&] { return std::all_of(robots.begin(), robots.end(), [](const auto& r) { return r->finished(); }); }, 30.0f));
    a.run(1.0f);
    a.clock(500); // one Lark went down in the sea, and lies dry now
    std::map<std::string, int> kinds;
    for (const int w : wrecks(a)) {
        const Loot::Case& c = caseOf(a, w);
        INFO(c.machine, " at ", c.spot.position.x, ", ", c.spot.position.y, ", ", c.spot.position.z);
        ++kinds[c.machine];
        CHECK(c.body == (c.machine == "lark")); // only of a Lark nothing stays
        CHECK(a.physics.raycast(Ray{c.spot.position + vec3(0, 0.3f, 0), vec3(0, -1, 0)}, 0.7f, kLayerWorld)); // on the ground, or on what stands there
        a.game.sim().setHealth(100.0f);
        standBy(a, w);
        CHECK(a.game.loot().nearCase(w));
        CHECK(a.game.loot().target().type == Loot::Target::Type::Case);
        CHECK(a.game.loot().target().index == w);
    }
    CHECK(kinds == std::map<std::string, int>{{"bulwark", 1}, {"drover", 2}, {"lark", 2}, {"locker", 1}, {"picker", 3}});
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

TEST_CASE("raid: a machine that was broken stays broken, and its wreck lies where it was") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 14);
    const auto alive = [](Play& q) {
        return std::count_if(q.game.sim().robots().begin(), q.game.sim().robots().end(), [](const auto& r) { return !r->dead(); });
    };
    a.breakUp(2);
    a.run(12.0f);
    CHECK(alive(a) == 8);
    REQUIRE(wrecks(a).size() == 1);
    const Loot::Case lies = caseOf(a, wrecks(a).front());
    const RaidProfile kept = quit(p, a.game);
    Play b;
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    CHECK(alive(b) == 8);
    b.run(2.0f);
    CHECK(alive(b) == 8);
    REQUIRE(wrecks(b).size() == 1);
    const Loot::Case& still = caseOf(b, wrecks(b).front());
    CHECK(still.sealed);
    CHECK(still.machine == lies.machine);
    CHECK(still.spot.position == lies.spot.position);
    CHECK(still.spot.yaw == lies.spot.yaw);
    CHECK(still.holds.slots == lies.holds.slots);
}

TEST_CASE("raid: quit while a machine is still falling, it leaves its wreck when you go on") {
    Play a(true);
    RaidProfile p = fresh();
    a.game.begin(p, RaidGame::Kit::Own, 21);
    a.breakUp(robotOf(a, RobotKind::Bulwark));
    a.step();
    REQUIRE(wrecks(a).empty());
    const RaidProfile kept = quit(p, a.game);
    Play b(true);
    std::string error;
    REQUIRE_MESSAGE(b.game.resume(kept, &error), error);
    b.run(12.0f);
    a.run(12.0f);
    REQUIRE(wrecks(a).size() == 1);
    REQUIRE(wrecks(b).size() == 1);
    CHECK(caseOf(b, wrecks(b).front()).holds.slots == caseOf(a, wrecks(a).front()).holds.slots);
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
