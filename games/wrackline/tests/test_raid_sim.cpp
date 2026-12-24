// Whole raids on the grey ground without a screen: played, quit, resumed, lost and won.
#include "RaidSim.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <filesystem>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
constexpr size_t kLightshipSkip = 1, kKeelyardSkip = 3, kPumphouseBoat = 4, kHatch = 7;

// The game, freshly started, with somebody at the keys.
struct Play {
    World world;
    PhysicsWorld physics{world};
    Art art; // nothing is drawn
    Tuning tuning;
    RaidRules rules;
    RaidSim sim;
    PlayerInput in;
    std::vector<RaidEvent> seen;

    static Tuning harmless() {
        Tuning t;
        t.robots.burstDamage = 0.0f;
        return t;
    }
    explicit Play(const Tuning& t = {}) : tuning(t), sim(world, physics, tuning, rules, art) {}

    void step(bool use = false) {
        sim.step(in, use, kDt);
        physics.step(kDt);
        in.jumpPressed = in.crouchPressed = in.rollPressed = false;
        for (RaidEvent& e : sim.events) seen.push_back(std::move(e));
        sim.events.clear();
        sim.hits.clear();
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt && sim.running(); t += kDt) step();
    }
    bool until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return true;
            step();
        }
        return done();
    }
    // Turns that way, keeps forward pressed and lets go when it is there. Walks and swims.
    bool go(float x, float z, float near = 0.3f, float limit = 120.0f) {
        const auto off = [&] { return vec2(x - feet().x, z - feet().z); };
        in.move = {0, 1};
        const bool there = until(
            [&] {
                sim.setLook(std::atan2(-off().x, -off().y), 0.0f);
                return !sim.running() || glm::length(off()) < near;
            },
            limit);
        in.move = {0, 0};
        return there && glm::length(off()) < near;
    }
    // Still, and with all the breath back.
    void rest() {
        in.move = {0, 0};
        run(6.0f);
    }
    // The clock runs on to a time without the sea of steps in between.
    void clock(double seconds) { sim.skipAhead(static_cast<float>(seconds - sim.raid()->seconds())); }
    vec3 feet() const { return sim.motor().feet(); }
    bool has(RaidFx fx) const {
        return std::any_of(seen.begin(), seen.end(), [&](const RaidEvent& e) { return e.type == fx; });
    }
    const RaidResult& result() const { return sim.raid()->result(); }
};

// Down one of the two lanes that are free of cover, to a place in it.
bool downLeft(Play& p, float z) { return p.go(-36.0f, -12.0f) && p.go(-36.0f, z); }
bool downRight(Play& p, float z) { return p.go(28.0f, -12.0f) && p.go(28.0f, z); }
// From the start to the lightship's skip, to the radio valve, and to the swimmers' way to the Pumphouse's buoy.
bool toSkip(Play& p) { return downRight(p, -83.0f) && p.go(20.0f, -83.0f); }
bool toValve(Play& p) { return downRight(p, -89.5f); }
bool toBuoy(Play& p) { return p.go(-36.0f, -146.5f, 0.5f) && p.go(-26.0f, -146.5f, 0.5f); }

struct TempDir {
    std::filesystem::path path = std::filesystem::temp_directory_path() / "wrackline_test_raid_sim";
    TempDir() { std::filesystem::remove_all(path); }
    ~TempDir() { std::filesystem::remove_all(path); }
};

// Written, and read by a game that was started again.
RaidProfile throughFile(const RaidProfile& p) {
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

RaidProfile quit(RaidProfile p, const RaidSim& sim) {
    p.raid = sim.checkpoint();
    return throughFile(p);
}

// Everything that has to be the same, but for the body.
Json all(const RaidSim& s) {
    Json j = {{"raid", s.raid()->save()}, {"water", s.water()}, {"health", s.health()}, {"pack", s.pack().save()}, {"machines", Json::array()}, {"taken", Json::array()}};
    for (const StandInMachine& m : s.machines()) j["machines"].push_back(m.save());
    for (size_t i = 0; i < s.loot().size(); ++i) j["taken"].push_back(s.taken(i));
    if (s.raid()->ended()) {
        const RaidResult& r = s.raid()->result();
        j["result"] = {{"how", static_cast<int>(r.how)}, {"exit", r.exit}, {"seconds", r.seconds}, {"home", r.home}, {"lost", r.lost}, {"pack", r.pack ? toSave(*r.pack) : Json()}};
    }
    return j;
}

using Script = std::function<void(Play&, int step)>; // the keys before each step
void hold(Play&, int) {}

// The same keys in the raid that was never quit and in the one that was resumed.
struct Twins {
    float apart = 0.0f; // the furthest the two bodies ever were from each other, m
    int different = -1; // the first step after which anything else differed
    std::string what;
    int steps = 0;
};
Twins playOn(Play& a, Play& b, float seconds, const Script& script) {
    Twins t;
    for (; static_cast<float>(t.steps) * kDt < seconds && (a.sim.running() || b.sim.running()); ++t.steps) {
        for (Play* p : {&a, &b}) {
            script(*p, t.steps);
            p->step(std::exchange(p->in.firePressed, false)); // the script's use key
        }
        t.apart = std::max(t.apart, glm::length(a.feet() - b.feet()));
        if (t.different >= 0 || (t.steps % 20 != 0 && a.sim.running() && b.sim.running())) continue;
        const Json x = all(a.sim), y = all(b.sim);
        if (x == y) continue;
        t.different = t.steps;
        t.what = Json::diff(x, y).dump();
    }
    return t;
}

// Quits `a` where it is, resumes in a second game, and plays both on.
Twins quitAndCompare(Play& a, const RaidProfile& profile, float seconds, const Script& script, const Tuning& t = {}) {
    const RaidProfile kept = quit(profile, a.sim);
    Play b(t);
    std::string error;
    REQUIRE_MESSAGE(b.sim.resume(kept, &error), error);
    CHECK(all(b.sim) == all(a.sim));
    CHECK(b.feet() == a.feet());
    CHECK(b.sim.yaw() == a.sim.yaw());
    CHECK(b.sim.pitch() == a.sim.pitch());
    const Twins r = playOn(a, b, seconds, script);
    CHECK(a.sim.running() == b.sim.running());
    MESSAGE(r.steps << " steps, bodies at most " << r.apart << " m apart");
    return r;
}

void sameToTheEnd(const Twins& t, float apart = 0.02f) {
    CHECK_MESSAGE(t.different < 0, "different after step " << t.different << ": " << t.what);
    CHECK(t.apart < apart);
}

RaidProfile owning(std::vector<StandInPack::Item> things) {
    RaidProfile p;
    p.home = StandInPack::write(things);
    return p;
}
int atHome(const RaidProfile& p, const char* id) {
    StandInPack pack;
    if (!p.home.is_null()) REQUIRE(pack.load(p.home));
    return pack.count(id);
}
void die(Play& p) {
    p.sim.hurt(1000.0f, p.feet() + vec3(1, 0, 0));
    p.step();
    REQUIRE_FALSE(p.sim.running());
    REQUIRE(p.result().how == RaidEnd::Down);
}
// Straight to the gate from the start: a raid with nothing in it.
void leaveByGate(Play& p) {
    p.go(-42.5f, -10.0f);
    p.go(-42.5f, -14.0f);
    REQUIRE_FALSE(p.sim.running());
    REQUIRE(p.result().how == RaidEnd::Left);
}
using From = StandInPack::From;
} // namespace

// --- Quitting and going on --------------------------------------------------------------------

TEST_CASE("resumed after a walk with something found, everything goes on the same") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 11);
    REQUIRE(toValve(a));
    a.step(true); // the radio valve
    REQUIRE(a.sim.taken(0));
    a.rest();
    const Twins t = quitAndCompare(a, p, 60.0f, hold);
    sameToTheEnd(t);
}

TEST_CASE("resumed while the skip is on its way, it comes when it would have and takes you home") {
    Play a(Play::harmless());
    RaidProfile p = owning({{"scupper", 1, From::Own, false}});
    a.sim.begin(p, RaidSim::Kit::Own, 12);
    a.clock(300);
    REQUIRE(toSkip(a));
    a.step(true);
    REQUIRE(a.has(RaidFx::SkipCalled));
    REQUIRE(a.go(20, -78, 0.2f));
    a.rest();
    REQUIRE(a.sim.raid()->exit(kLightshipSkip).state == Raid::ExitState::Coming);
    const Twins t = quitAndCompare(a, p, 60.0f, hold, Play::harmless());
    sameToTheEnd(t);
    REQUIRE_FALSE(a.sim.running());
    CHECK(a.result().how == RaidEnd::Left);
}

TEST_CASE("resumed in the water while the boat waits, it leaves without you at the same moment") {
    Play a(Play::harmless());
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 13);
    REQUIRE(downLeft(a, -100));
    REQUIRE(a.until([&] { a.clock(a.sim.raid()->seconds() + 1.0); return a.sim.raid()->open(kPumphouseBoat); }, 60.0f));
    REQUIRE(toBuoy(a));
    REQUIRE(a.sim.motor().state() == MoveState::Swim);
    a.step(true);
    REQUIRE(a.has(RaidFx::BellRung));
    REQUIRE(a.until([&] { return a.has(RaidFx::BoatHere); }, 60.0f));
    a.run(2.0f);
    REQUIRE(a.sim.raid()->exit(kPumphouseBoat).state == Raid::ExitState::Here);
    const Twins t = quitAndCompare(a, p, 40.0f, hold, Play::harmless());
    sameToTheEnd(t, 0.1f);
    CHECK(a.has(RaidFx::BoatGone));
}

TEST_CASE("resumed in the middle of a fight, the same shots hit and you go down at the same moment") {
    Play a;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}});
    a.sim.begin(p, RaidSim::Kit::Own, 14);
    a.clock(300);
    REQUIRE(downRight(a, -112));
    const auto fighting = [&] { return a.sim.machines()[0].doing() == StandInMachine::Doing::Fighting; };
    REQUIRE(a.until(fighting, 60.0f));
    REQUIRE(a.until([&] { return a.sim.health() < 95.0f; }, 20.0f));
    a.run(2.5f);
    REQUIRE(fighting());
    REQUIRE(a.sim.alive());
    const Twins t = quitAndCompare(a, p, 90.0f, hold);
    sameToTheEnd(t);
    REQUIRE_FALSE(a.sim.running());
    CHECK(a.result().how == RaidEnd::Down);
}

TEST_CASE("resumed with the lost pack still lying there, it can be fetched") {
    Play a;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}, {"bandage", 3, From::Own, false}});
    a.sim.begin(p, RaidSim::Kit::Own, 15);
    a.run(1.0f);
    die(a);
    p.finish(a.result());
    a.sim.begin(p, RaidSim::Kit::Free, 16);
    REQUIRE(a.sim.raid()->lostPack());
    const vec3 lies = a.sim.raid()->lostPack()->at;
    a.rest();
    const Twins t = quitAndCompare(a, p, 40.0f, [&](Play& q, int) {
        const vec2 off(lies.x - q.feet().x, lies.z - q.feet().z);
        const bool there = glm::length(off) < 1.0f;
        q.in.move = {0, there ? 0.0f : 1.0f};
        if (!there) q.sim.setLook(std::atan2(-off.x, -off.y), 0.0f);
        q.in.firePressed = there && q.sim.raid()->lostPack();
    });
    sameToTheEnd(t, 0.2f); // the first step is off the ground, so the walk begins a moment later
    CHECK_FALSE(a.sim.raid()->lostPack());
    CHECK(a.sim.pack().count("scupper") == 1);
    CHECK(a.sim.pack().count("bandage") == 2 + 3); // and the two of the free kit
}

TEST_CASE("resumed in the last water, the sea comes at the same moment") {
    Play a;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}});
    a.sim.begin(p, RaidSim::Kit::Own, 17);
    REQUIRE(a.go(0, 20));
    a.rest();
    a.clock(1400);
    REQUIRE(a.sim.raid()->phase() == Phase::LastWater);
    const Twins t = quitAndCompare(a, p, 200.0f, hold);
    sameToTheEnd(t);
    REQUIRE_FALSE(a.sim.running());
    CHECK(a.result().how == RaidEnd::Sea);
}

TEST_CASE("a raid quit and resumed every four seconds goes like one that was never quit") {
    Play a(Play::harmless());
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 171);
    a.clock(300);
    REQUIRE(toSkip(a));
    a.step(true); // the skip: noise, both machines, and a car that leaves without you
    a.rest();
    auto b = std::make_unique<Play>(Play::harmless());
    REQUIRE(b->sim.resume(quit(p, a.sim)));
    bool fought = false;
    for (int i = 0; i < 25; ++i) {
        CAPTURE(i);
        sameToTheEnd(playOn(a, *b, 4.0f, hold));
        for (const StandInMachine& m : a.sim.machines()) fought = fought || m.doing() == StandInMachine::Doing::Fighting;
        const RaidProfile kept = quit(p, b->sim);
        b = std::make_unique<Play>(Play::harmless());
        REQUIRE(b->sim.resume(kept));
    }
    CHECK(fought);
    CHECK(a.has(RaidFx::CarGone));
}

TEST_CASE("walking on after a resume is the same to within a stride, machines and all") {
    Play a(Play::harmless());
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 18);
    a.clock(300);
    REQUIRE(downLeft(a, -60));
    a.rest();
    const RaidProfile kept = quit(p, a.sim);
    Play b(Play::harmless());
    REQUIRE(b.sim.resume(kept));
    const Twins t = playOn(a, b, 40.0f, [](Play& q, int step) {
        q.in.move = {0, step < 1200 ? 1.0f : 0.0f};
        q.in.sprint = step > 300;
        q.sim.setLook(0.0f, 0.0f);
    });
    MESSAGE("bodies at most " << t.apart << " m apart; anything else first differed after step " << t.different);
    CHECK(t.apart < 0.7f);
    CHECK(a.sim.raid()->seconds() == b.sim.raid()->seconds());
    for (size_t i = 0; i < a.sim.machines().size(); ++i) {
        const StandInMachine &x = a.sim.machines()[i], &y = b.sim.machines()[i];
        CHECK(x.doing() == y.doing());
        CHECK(glm::length(x.position() - y.position()) < 1.5f);
    }
}

TEST_CASE("quit twice without a step in between, nothing is lost the second time") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 19);
    a.go(3, -14);
    a.sim.look({0, 20});
    SUBCASE("standing") {}
    SUBCASE("crouched") { a.in.crouchPressed = true; }
    a.rest();
    const RaidProfile once = quit(p, a.sim);
    Play b;
    REQUIRE(b.sim.resume(once));
    const Json changed = Json::diff(once.raid, quit(once, b.sim).raid);
    CHECK_MESSAGE(changed.empty(), "changed: " << changed.dump());
}

TEST_CASE("resumed crouched, you are crouched again at once") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 20);
    a.run(1.0f);
    a.in.crouchPressed = true;
    a.run(1.0f);
    REQUIRE(a.sim.motor().crouched());
    Play b;
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    b.run(0.1f);
    CHECK(b.sim.motor().crouched());
    b.run(2.0f);
    CHECK(b.sim.motor().crouched());
    CHECK(glm::length(b.feet() - a.feet()) < 0.02f);
}

TEST_CASE("resumed swimming, you swim in the same place and nothing hurt you") {
    Play a(Play::harmless());
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 21);
    REQUIRE(downLeft(a, -62));
    a.clock(1300); // the sea has come up to where you stand
    REQUIRE(a.until([&] { return a.sim.motor().state() == MoveState::Swim; }, 30.0f));
    a.run(3.0f);
    Play b(Play::harmless());
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    b.run(0.1f);
    CHECK(b.sim.motor().state() == MoveState::Swim);
    CHECK(b.sim.health() == a.sim.health());
    CHECK(glm::length(b.feet() - a.feet()) < 0.1f);
}

TEST_CASE("resumed from a roll, you are back where it began, and can roll again: known gap") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 221);
    a.rest();
    const vec3 from = a.feet();
    a.in.move = {0, 1};
    a.in.rollPressed = true;
    a.run(0.5f);
    REQUIRE(a.sim.motor().state() == MoveState::Roll);
    REQUIRE(glm::length(a.feet() - from) > 2.0f);
    Play b;
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    CHECK(glm::length(b.feet() - from) < 0.2f);
}

TEST_CASE("resumed from a jump, you stand where you jumped from and not in the air") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 22);
    a.rest();
    const vec3 from = a.feet();
    a.in.jumpPressed = true;
    a.in.move = {0, 1};
    a.run(0.35f);
    REQUIRE(a.sim.motor().airborne());
    REQUIRE(a.feet().y > from.y + 0.5f);
    Play b;
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    b.run(0.5f);
    CHECK(b.sim.motor().state() == MoveState::Ground);
    CHECK(glm::length(b.feet() - from) < 0.2f);
    CHECK(b.sim.health() == 100.0f);
}

TEST_CASE("quitting in the middle of a fall does not keep the fall: known gap") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 23);
    a.rest();
    a.sim.motor().teleport(a.feet() + vec3(0, 5.5f, 0));
    a.run(0.5f);
    REQUIRE(a.sim.motor().airborne());
    Play b;
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    a.run(3.0f);
    b.run(3.0f);
    CHECK(a.sim.health() < 100.0f);
    CHECK(b.sim.health() == 100.0f);
}

TEST_CASE("stamina is full again after a resume: known gap") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 24);
    a.in.move = {0, 1};
    a.in.sprint = true;
    a.run(3.0f);
    REQUIRE(a.sim.motor().stamina() < 80.0f);
    Play b;
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    CHECK(b.sim.motor().stamina() == 100.0f);
    CHECK(b.sim.motor().horizontalSpeed() == 0.0f);
}

TEST_CASE("the game pauses, and the tide and everything else with it") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 25);
    a.run(20.0f);
    const Json was = a.sim.checkpoint();
    const float water = a.sim.water();
    a.sim.raid()->setPaused(true);
    a.in.move = {0, 1};
    a.run(20.0f);
    a.step(true);
    a.sim.skipAhead(100.0f);
    CHECK(a.sim.water() == water);
    CHECK(a.sim.checkpoint() == was);
    // Quit from the pause menu: the same raid, going on.
    Play b;
    REQUIRE(b.sim.resume(quit(p, a.sim)));
    CHECK(all(b.sim) == all(a.sim));
    a.sim.raid()->setPaused(false);
    a.in.move = {0, 0};
    a.run(5.0f);
    CHECK(a.sim.water() < water);
    CHECK(a.sim.raid()->seconds() == doctest::Approx(25.0).epsilon(0.002));
}

// --- A save that can't be used ----------------------------------------------------------------

TEST_CASE("a damaged checkpoint is refused with a reason and leaves no raid") {
    Play a;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}});
    p.pack = LostPack{{2, 7, 9.3f}, StandInPack::write({{"medicine", 1, From::Found, false}}), 0};
    a.sim.begin(p, RaidSim::Kit::Own, 26);
    a.run(3.0f);
    const RaidProfile good = quit(p, a.sim);
    Play b;

    const auto refused = [&](const Json& raid) {
        RaidProfile q = good;
        q.raid = raid;
        std::string error;
        const bool resumed = b.sim.resume(q, &error);
        CHECK(resumed == b.sim.running());
        CHECK(resumed == (b.sim.raid() != nullptr));
        CHECK(resumed == error.empty());
        if (!resumed) {
            CHECK(b.sim.pack().items().empty());
            b.step(true); // nothing to step, and it doesn't mind
        }
        return !resumed;
    };
    for (const Json& j : {Json(), Json("raid"), Json::array(), Json::object(), Json(7)}) {
        CAPTURE(j.dump());
        CHECK(refused(j));
    }
    Json j = good.raid;
    j["raid"]["exits"][2]["name"] = "Somewhere else";
    CHECK(refused(j));
    j = good.raid;
    j["raid"]["exits"].erase(0);
    CHECK(refused(j));
    j = good.raid;
    j["raid"]["seconds"] = 1.0e6;
    CHECK(refused(j));
    j = good.raid;
    j["raid"]["difficulty"] = 3;
    CHECK(refused(j));
    j = good.raid;
    j["parts"]["player"]["health"] = 0.0;
    CHECK(refused(j));
    j = good.raid;
    j["parts"]["ground"]["random"] = "not numbers";
    CHECK(refused(j));
    j = good.raid;
    j["parts"]["machines"].erase(1);
    CHECK(refused(j));
    for (const char* part : {"player", "machines", "ground"}) {
        j = good.raid;
        j["parts"].erase(part);
        CHECK(refused(j));
    }
    // The good one still works after all that, and so does a new raid.
    CHECK_FALSE(refused(good.raid));
    CHECK(all(b.sim) == all(a.sim));
    RaidProfile fresh;
    b.sim.begin(fresh, RaidSim::Kit::Free, 1);
    CHECK(b.sim.running());
}

TEST_CASE("a refused checkpoint leaves no raid, also when one was being played") {
    Play a;
    RaidProfile p;
    a.sim.begin(p, RaidSim::Kit::Free, 261);
    a.run(1.0f);
    SUBCASE("nothing that looks like a raid") { p.raid = 7; }
    SUBCASE("a part is missing") {
        p.raid = a.sim.checkpoint();
        p.raid["parts"].erase("player");
    }
    std::string error;
    REQUIRE_FALSE(a.sim.resume(p, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(a.sim.running());
    CHECK(a.sim.raid() == nullptr);
}

TEST_CASE("a lost pack that can't be read is noticed when the raid is resumed, not when you get there") {
    Play a;
    RaidProfile p;
    p.pack = LostPack{{2, 7, 9.3f}, StandInPack::write({{"medicine", 1, From::Found, false}}), 0};
    a.sim.begin(p, RaidSim::Kit::Free, 262);
    a.run(1.0f);
    p.raid = a.sim.checkpoint();
    p.raid["raid"]["pack"]["things"] = "medicine";
    if (!a.sim.resume(p)) return;
    REQUIRE(a.go(2, 9.3f, 1.0f));
    a.step(true);
    CHECK_FALSE(a.sim.raid()->lostPack()); // else it lies there for good and never fits
}

TEST_CASE("whichever value of a checkpoint is of the wrong kind, it is refused") {
    Play a;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}});
    p.pack = LostPack{{2, 7, 9.3f}, StandInPack::write({{"medicine", 1, From::Found, false}}), 0};
    a.sim.begin(p, RaidSim::Kit::Own, 27);
    a.run(3.0f);
    p.raid = a.sim.checkpoint();
    const Json flat = p.raid.flatten();
    Play b;
    std::vector<std::string> accepted;
    for (const auto& [path, value] : flat.items()) {
        if (path.rfind("/raid/pack/things", 0) == 0) continue; // the test above has these
        RaidProfile q = p;
        q.raid[Json::json_pointer(path)] = Json::object({{"no", "sense"}});
        if (b.sim.resume(q)) accepted.push_back(path);
    }
    MESSAGE(flat.size() << " values tried");
    CHECK(flat.size() > 60);
    std::string list;
    for (const std::string& s : accepted) list += s + " ";
    CHECK_MESSAGE(accepted.empty(), "taken as good: " << list);
}

TEST_CASE("a raid that can't be resumed is undone: own kit and lost pack are back for the next one") {
    Play a;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}});
    p.raids = 6;
    p.pack = LostPack{{2, 7, 9.3f}, StandInPack::write({{"medicine", 1, From::Found, false}}), 6};
    a.sim.begin(p, RaidSim::Kit::Own, 28);
    a.run(1.0f);
    p.raid = a.sim.checkpoint();
    p.raid["parts"].erase("machines");
    p = throughFile(p);
    Play b;
    std::string error;
    REQUIRE_FALSE(b.sim.resume(p, &error));
    CHECK(error.find("machines") != std::string::npos);
    p.undo(b.sim.pack());
    p = throughFile(p);
    CHECK_FALSE(p.inRaid());
    CHECK(p.raids == 6);
    CHECK(atHome(p, "scupper") == 1);
    b.sim.begin(p, RaidSim::Kit::Own, 29);
    CHECK(b.sim.pack().count("scupper") == 1);
    REQUIRE(b.sim.raid()->lostPack());
    CHECK(b.sim.raid()->lostPack()->at == vec3(2, 7, 9.3f));
}

// --- Going down, and the pack -----------------------------------------------------------------

TEST_CASE("you go down, and in the next raid your pack lies on the wrack line above that place") {
    Play g;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}, {"bandage", 3, From::Own, false}});
    g.sim.begin(p, RaidSim::Kit::Own, 30);
    CHECK(atHome(p, "scupper") == 0); // it is with you
    REQUIRE(toValve(g));
    g.step(true); // the radio valve, in the dry pouch
    const vec3 fell = g.feet();
    p.raid = g.sim.checkpoint(); // as the game saves it now and then
    die(g);
    p.finish(g.result());
    CHECK_FALSE(p.inRaid());
    CHECK(atHome(p, "scupper") == 0);
    CHECK(atHome(p, "radio_valve") == 1);
    p = throughFile(p);

    // The second raid.
    g.sim.begin(p, RaidSim::Kit::Free, 31);
    REQUIRE(g.sim.raid()->lostPack());
    const vec3 lies = g.sim.raid()->lostPack()->at;
    CHECK(lies.y == doctest::Approx(g.rules.times.wrackLine).epsilon(0.01));
    CHECK(lies.y == doctest::Approx(RaidGround::height(lies.z)));
    CHECK(std::abs(lies.x - fell.x) < 0.01f); // straight up the shore
    CHECK(lies.z > fell.z);

    SUBCASE("fetched by walking there and pressing use") {
        REQUIRE(g.go(lies.x, lies.z, 1.0f));
        CHECK(g.sim.prompt() == "Take your lost pack");
        g.step(true);
        CHECK_FALSE(g.sim.raid()->lostPack());
        CHECK(g.sim.pack().count("scupper") == 1);
        leaveByGate(g);
        p.finish(g.result());
        CHECK(atHome(p, "scupper") == 1);
        CHECK(atHome(p, "bandage") == 3); // not the free one
        CHECK(atHome(p, "bodkin") == 0);
        CHECK_FALSE(p.pack);
    }
    SUBCASE("not fetched, it is gone in the raid after") {
        leaveByGate(g);
        p.finish(g.result());
        g.sim.begin(p, RaidSim::Kit::Free, 32);
        CHECK_FALSE(g.sim.raid()->lostPack());
        CHECK(atHome(p, "scupper") == 0);
    }
    SUBCASE("quitting and going on is not another raid") {
        for (int i = 0; i < 3; ++i) {
            g.run(1.0f);
            p = quit(p, g.sim);
            REQUIRE(g.sim.resume(p));
        }
        CHECK(p.raids == 2);
        CHECK(g.sim.raid()->number() == 2);
        REQUIRE(g.sim.raid()->lostPack());
        CHECK(g.sim.raid()->lostPack()->at == lies);
        REQUIRE(g.go(lies.x, lies.z, 1.0f));
        g.step(true);
        CHECK(g.sim.pack().count("scupper") == 1);
        // Quit again: it must not lie there a second time.
        p = quit(p, g.sim);
        REQUIRE(g.sim.resume(p));
        CHECK_FALSE(g.sim.raid()->lostPack());
        CHECK(g.sim.pack().count("scupper") == 1);
    }
    SUBCASE("down again, the new pack replaces it") {
        REQUIRE(g.go(-10, -14));
        g.sim.pack().put({"gun_coil", 1, From::Found, false});
        die(g);
        p.finish(g.result());
        g.sim.begin(p, RaidSim::Kit::Free, 33);
        REQUIRE(g.sim.raid()->lostPack());
        const LostPack& next = *g.sim.raid()->lostPack();
        CHECK(next.raid == 2);
        CHECK(std::abs(next.at.x + 10.0f) < 0.5f);
        REQUIRE(g.go(next.at.x, next.at.z, 1.0f));
        g.step(true);
        CHECK(g.sim.pack().count("gun_coil") == 1);
        CHECK(g.sim.pack().count("scupper") == 0);
    }
    SUBCASE("down again with the pack fetched, it lies there once more") {
        REQUIRE(g.go(lies.x, lies.z, 1.0f));
        g.step(true);
        die(g);
        p.finish(g.result());
        g.sim.begin(p, RaidSim::Kit::Free, 34);
        REQUIRE(g.sim.raid()->lostPack());
        g.sim.pack().add(g.sim.raid()->lostPack()->things);
        CHECK(g.sim.pack().count("scupper") == 1);
    }
}

TEST_CASE("down on Calm Water you lose only the loot, on Spring Tide all but the pouch, and no pack lies there") {
    for (const Difficulty d : {Difficulty::Calm, Difficulty::Spring}) {
        CAPTURE(static_cast<int>(d));
        Play g;
        RaidProfile p = owning({{"scupper", 1, From::Own, false}});
        p.difficulty = d;
        g.sim.begin(p, RaidSim::Kit::Own, 35);
        g.sim.pack().put({"gun_coil", 2, From::Found, false});
        g.sim.pack().put({"weapon_plan", 1, From::Found, true});
        g.run(1.0f);
        die(g);
        p.finish(g.result());
        CHECK(atHome(p, "scupper") == (d == Difficulty::Calm ? 1 : 0));
        CHECK(atHome(p, "gun_coil") == 0);
        CHECK(atHome(p, "weapon_plan") == 1);
        CHECK_FALSE(p.pack);
        g.sim.begin(p, RaidSim::Kit::Free, 36);
        CHECK_FALSE(g.sim.raid()->lostPack());
    }
}

TEST_CASE("the free kit is there every time, with nothing at home, and never piles up there") {
    Play g;
    RaidProfile p;
    for (int raid = 0; raid < 5; ++raid) {
        CAPTURE(raid);
        g.sim.begin(p, RaidSim::Kit::Free, 40u + static_cast<u32>(raid));
        for (const KitItem& k : g.rules.freeKit) CHECK(g.sim.pack().count(k.id) == k.count);
        CHECK_FALSE(g.sim.raid()->lostPack()); // nothing of yours was lost
        if (raid % 2 == 0) leaveByGate(g);
        else die(g);
        p.finish(g.result());
        CHECK_FALSE(p.pack);
        for (const KitItem& k : g.rules.freeKit) CHECK(atHome(p, k.id.c_str()) == 0);
    }
    CHECK(p.raids == 5);
}

TEST_CASE("setting out with the free kit leaves what you own at home") {
    Play g;
    RaidProfile p = owning({{"scupper", 1, From::Own, false}, {"bandage", 2, From::Own, false}});
    g.sim.begin(p, RaidSim::Kit::Free, 45);
    g.run(1.0f);
    die(g);
    p.finish(g.result());
    CHECK(atHome(p, "scupper") == 1);
    CHECK(atHome(p, "bandage") == 2);
}

// --- Difficulty -------------------------------------------------------------------------------

TEST_CASE("machines and falls hurt 60, 100 and 130 % on the three settings") {
    const float share[] = {0.6f, 1.0f, 1.3f};
    float shot[3] = {}, fall[3] = {};
    for (int d = 0; d < 3; ++d) {
        RaidProfile p;
        p.difficulty = static_cast<Difficulty>(d);
        Play g;
        g.sim.begin(p, RaidSim::Kit::Free, 50);
        g.run(1.0f);
        g.sim.motor().teleport(g.feet() + vec3(0, 7.0f, 0));
        g.run(3.0f);
        fall[d] = 100.0f - g.sim.health();
        // On to the first machine, until its first hit.
        g.clock(300);
        REQUIRE(downRight(g, -112));
        const float health = g.sim.health();
        REQUIRE(g.until([&] { return g.sim.health() < health; }, 90.0f));
        shot[d] = health - g.sim.health();
    }
    MESSAGE("a fall of 7 m: " << fall[0] << ", " << fall[1] << ", " << fall[2] << "; a hit: " << shot[0] << ", " << shot[1] << ", " << shot[2]);
    CHECK(fall[1] == doctest::Approx(36.0f).epsilon(0.03)); // 12 for every metre over 4
    REQUIRE(shot[1] > 0.0f);
    for (int d = 0; d < 3; ++d) {
        CAPTURE(d);
        CHECK(fall[d] == doctest::Approx(fall[1] * share[d]).epsilon(0.001));
        CHECK(shot[d] == doctest::Approx(shot[1] * share[d]).epsilon(0.001));
    }
}

namespace {
// One machine on an empty plain, facing -Z.
struct Plain {
    World world;
    PhysicsWorld physics{world};
    Tuning tuning;
    PlayerView player;
    std::vector<Noise> noises;
    std::mt19937 rng{3};
    StandInMachine machine{1, {vec3(0, 0, 0), vec3(0, 0, -100)}};
    void step() {
        StandInMachine::View v;
        v.player = &player;
        v.noises = &noises;
        v.tuning = &tuning;
        v.physics = &physics;
        v.ground = [](const vec3&) { return 0.0f; };
        v.rng = &rng;
        v.hurt = [](float, const vec3&) {};
        machine.step(v, kDt);
        noises.clear();
    }
};
} // namespace

TEST_CASE("machines need 150, 100 and 75 % of the time to notice you on the three settings") {
    const RaidRules rules;
    for (const float metres : {5.0f, 20.0f}) {
        CAPTURE(metres);
        float seconds[3] = {};
        for (int d = 0; d < 3; ++d) {
            Plain p;
            p.tuning = tuningFor(Tuning{}, rules.rules(static_cast<Difficulty>(d)));
            p.player.feet = {0, 0, 1000};
            p.step();
            while (p.machine.doing() != StandInMachine::Doing::Fighting && seconds[d] < 20.0f) {
                p.player.feet = p.machine.position() + vec3(0, 0, -metres);
                p.step();
                seconds[d] += kDt;
            }
        }
        MESSAGE("noticed at " << metres << " m after " << seconds[0] << ", " << seconds[1] << ", " << seconds[2] << " s");
        CHECK(seconds[1] > 0.3f);
        CHECK(std::abs(seconds[0] - 1.5f * seconds[1]) < 2.1f * kDt); // a step each to round to
        CHECK(std::abs(seconds[2] - 0.75f * seconds[1]) < 2.1f * kDt);
    }
}

// --- Noise ------------------------------------------------------------------------------------

TEST_CASE("the bell and the winch bring a machine within their range, and none beyond it") {
    Play g(Play::harmless());
    RaidProfile p;
    g.sim.begin(p, RaidSim::Kit::Free, 60);
    float range = 0.0f;
    std::vector<RaidEvent> heard;
    SUBCASE("the winch, 120 m") {
        g.clock(300);
        REQUIRE(toSkip(g));
        g.step(true);
        g.run(10.0f);
        range = 120.0f;
    }
    SUBCASE("the bell, 200 m") {
        REQUIRE(downLeft(g, -100));
        REQUIRE(g.until([&] { g.clock(g.sim.raid()->seconds() + 1.0); return g.sim.raid()->open(kPumphouseBoat); }, 60.0f));
        REQUIRE(toBuoy(g));
        g.step(true);
        range = 200.0f;
    }
    for (const RaidEvent& e : g.seen)
        if (e.noise > 0.0f) heard.push_back(e);
    REQUIRE_FALSE(heard.empty());
    if (range < 150.0f) CHECK(heard.size() >= 3); // the call, and the winch again and again
    for (const RaidEvent& e : heard) {
        CHECK(e.noise == range);
        for (const float metres : {range - 1.0f, range + 1.0f}) {
            CAPTURE(metres);
            Plain q;
            q.player.feet = {0, 0, 1000};
            q.noises = {{vec3(metres, 0, 0), e.noise, false}};
            q.step();
            CHECK((q.machine.doing() == StandInMachine::Doing::Listening) == (metres < range));
        }
    }
}

TEST_CASE("on the ground itself, the lightship's skip is heard at the Pumphouse but not at the far end of the Keelyard") {
    Play g(Play::harmless());
    RaidProfile p;
    g.sim.begin(p, RaidSim::Kit::Free, 61);
    g.clock(300);
    REQUIRE(toSkip(g));
    const auto far = [&] { return glm::length(g.sim.machines()[1].position() - g.sim.raid()->place(kLightshipSkip).at) > 122.0f; };
    REQUIRE(g.until(far, 120.0f));
    REQUIRE(g.sim.machines()[0].doing() == StandInMachine::Doing::Round);
    g.step(true);
    g.run(0.1f);
    CHECK(g.sim.machines()[0].doing() == StandInMachine::Doing::Listening);
    CHECK(g.sim.machines()[1].doing() == StandInMachine::Doing::Round);
    const float before = glm::length(g.sim.machines()[0].position() - g.feet());
    g.run(3.0f);
    CHECK(glm::length(g.sim.machines()[0].position() - g.feet()) < before - 5.0f); // and it comes
}

// --- The ground can be played -----------------------------------------------------------------

TEST_CASE("at slack water you can walk to the Outfall and back up to the gate") {
    Play g(Play::harmless()); // about the ground, not the machines
    RaidProfile p;
    g.sim.begin(p, RaidSim::Kit::Free, 70);
    g.clock(300);
    std::vector<std::string> sites;
    bool dry = true;
    const auto along = [&](float x, float z) {
        g.in.move = {0, 1};
        return g.until(
            [&] {
                const vec2 off(x - g.feet().x, z - g.feet().z);
                g.sim.setLook(std::atan2(-off.x, -off.y), 0.0f);
                const std::string here = RaidGround::siteAt(g.feet().z);
                if (!here.empty() && (sites.empty() || sites.back() != here)) sites.push_back(here);
                dry = dry && g.sim.motor().state() == MoveState::Ground;
                return glm::length(off) < 0.3f || !g.sim.running();
            },
            120.0f);
    };
    g.run(0.5f);
    REQUIRE(along(-36, -12));
    REQUIRE(along(-36, -405));
    CHECK(sites == std::vector<std::string>{"Causeway", "Marigold lightship", "Pumphouse Nine", "Settling Ponds", "Cable Halls", "Keelyard", "Outfall"});
    CHECK(g.feet().y == doctest::Approx(-8.0f).epsilon(0.01));
    REQUIRE(along(-36, -22));
    REQUIRE(along(-42.5f, -20));
    along(-42.5f, -14);
    CHECK(dry); // no hop, no swim
    REQUIRE_FALSE(g.sim.running());
    CHECK(g.result().how == RaidEnd::Left);
    CHECK(g.result().exit == "Causeway gate");
    MESSAGE("down and up in " << g.result().seconds - 300.0 << " s, health " << g.sim.health());
    CHECK(g.result().seconds < 780.0); // within the slack
}

TEST_CASE("you can call a skip, wait for it and leave with what you found") {
    Play g(Play::harmless());
    RaidProfile p;
    g.sim.begin(p, RaidSim::Kit::Free, 71);
    g.clock(250);
    REQUIRE(downLeft(g, -330.5f));
    g.step(true);
    REQUIRE(g.sim.pack().count("power_cell") == 1);
    REQUIRE(g.go(-36, -305));
    REQUIRE(g.go(28, -305));
    REQUIRE(g.go(28, -328));
    REQUIRE(g.go(20, -328));
    CHECK(g.sim.prompt() == "Call the skip, 40 s");
    g.step(true);
    REQUIRE(g.has(RaidFx::SkipCalled));
    const double called = g.sim.raid()->seconds();
    REQUIRE(g.go(20, -323));
    REQUIRE(g.until([&] { return !g.sim.running(); }, 60.0f));
    CHECK(g.result().how == RaidEnd::Left);
    CHECK(g.result().exit == g.sim.raid()->place(kKeelyardSkip).name);
    CHECK(g.result().seconds == doctest::Approx(called + 40.0).epsilon(0.0001));
    p.finish(g.result());
    CHECK(atHome(p, "power_cell") == 1);
}

TEST_CASE("on the flood you can swim to a bell buoy, ring, and leave with the boat") {
    Play g(Play::harmless());
    RaidProfile p;
    g.sim.begin(p, RaidSim::Kit::Free, 72);
    REQUIRE(downLeft(g, -100));
    CHECK_FALSE(g.sim.raid()->open(kPumphouseBoat));
    REQUIRE(g.until([&] { g.clock(g.sim.raid()->seconds() + 1.0); return g.sim.raid()->open(kPumphouseBoat); }, 60.0f));
    REQUIRE(toBuoy(g));
    CHECK(g.sim.motor().state() == MoveState::Swim);
    CHECK(g.sim.prompt() == "Ring for the boat, 45 s");
    g.step(true);
    REQUIRE(g.has(RaidFx::BellRung));
    REQUIRE(g.go(-26, -142, 0.5f));
    REQUIRE(g.until([&] { return !g.sim.running(); }, 60.0f));
    CHECK(g.has(RaidFx::BoatHere));
    CHECK(g.result().how == RaidEnd::Left);
    CHECK(g.result().exit == g.sim.raid()->place(kPumphouseBoat).name);
    CHECK(g.sim.health() == 100.0f);
}

TEST_CASE("you can find the hatch key, and the hatch opens for it and for nothing else") {
    Play g(Play::harmless());
    RaidProfile p;
    g.sim.begin(p, RaidSim::Kit::Free, 73);
    g.clock(250);
    const vec3 hatch = g.sim.raid()->place(kHatch).at;
    // Across the slope between the two sites, and back.
    const auto toHatch = [&] { return g.go(-36, -178) && g.go(28, -178) && g.go(28, hatch.z) && g.go(hatch.x, hatch.z, 1.0f); };
    REQUIRE(downLeft(g, -170));
    REQUIRE(toHatch());
    g.step(true);
    CHECK(g.sim.running());
    CHECK(g.has(RaidFx::Refused));
    REQUIRE(g.go(28, hatch.z));
    REQUIRE(g.go(28, -178));
    REQUIRE(g.go(-36, -178));
    REQUIRE(g.go(-36, -161, 1.0f));
    CHECK(g.sim.prompt() == "Take: Hatch key");
    g.step(true);
    REQUIRE(g.sim.pack().count(kHatchKey) == 1);
    REQUIRE(toHatch());
    CHECK(g.sim.prompt() == "Open the hatch and leave");
    g.step(true);
    REQUIRE_FALSE(g.sim.running());
    CHECK(g.result().how == RaidEnd::Left);
    CHECK(g.result().exit == "Service hatch");
    p.finish(g.result());
    CHECK(atHome(p, kHatchKey) == 0); // used up
}

TEST_CASE("a machine under water neither sees nor hears") {
    for (const float water : {-5.0f, 3.0f}) {
        World world;
        PhysicsWorld physics{world};
        const Tuning tuning;
        std::mt19937 rng{3};
        PlayerView me;
        me.feet = {0, 2, -8};
        const std::vector<Noise> noises{{{0, 0, -6}, 50.0f, false}};
        StandInMachine machine{1, {vec3(0, 0, 0), vec3(0, 0, -100)}};
        StandInMachine::View v;
        v.player = &me;
        v.noises = &noises;
        v.tuning = &tuning;
        v.physics = &physics;
        v.ground = [](const vec3&) { return 0.0f; };
        v.water = water;
        v.rng = &rng;
        v.hurt = [](float, const vec3&) {};
        for (int i = 0; i < 120; ++i) machine.step(v, kDt);
        CAPTURE(water);
        CHECK((machine.doing() == StandInMachine::Doing::Round) == (water > 0.0f));
    }
}
