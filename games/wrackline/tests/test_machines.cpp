// The second set of machines (Machine.h): that each is built from its model's notes, does what it is for, and
// comes apart the way it should.
#include "Fight.h"
#include "Machine.h"
#include "Rockets.h"
#include "Roster.h"
#include "Skeletons.h"
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
constexpr RobotKind kNew[] = {RobotKind::Skua, RobotKind::Rookery, RobotKind::Lurcher, RobotKind::Mantlet, RobotKind::Bailiff,
                              RobotKind::Heron, RobotKind::Gannet, RobotKind::Urchin, RobotKind::Conger};

struct Ring : Fight {
    Rockets rockets;
    Ring() {
        assets::setRoot(std::string(WL_DATA_DIR) + "/../");
        ctx.rockets = &rockets;
    }
    Robot& comes(RobotKind k, bool model = false) {
        const char* file = Automaton::fileOf(k);
        if (model) art.machines[file] = bonesOf(modelFile(file), file);
        if (k == RobotKind::Mantlet || k == RobotKind::Bailiff) widen();
        const bool heavy = k == RobotKind::Mantlet || k == RobotKind::Bailiff;
        const vec3 at = Automaton::airborne(k) ? vec3(42, 7.5f, -10) : heavy ? yard.heavyRoute[0] : yard.arenaRoute[0];
        me.feet = {-60, 0, 30}; // far off, until you stand there
        return heavy ? add(k, at, 0.5f * math::kPi, yard.heavy, yard.heavyRoute) : add(k, at, 0.5f * math::kPi, yard.arena, yard.arenaRoute);
    }
    // In the open, and the shot you just fired lets it know.
    void stand() {
        const Robot& r = *robots.back();
        me.feet = r.kind() == RobotKind::Mantlet || r.kind() == RobotKind::Bailiff ? vec3(16, 0, -66) : vec3(28, 0, -9);
        ctx.noises.push_back({me.feet, 60.0f, true});
        robots.back()->step(ctx, kDt);
        ctx.noises.clear();
    }
    void step() {
        Fight::step();
        rockets.step(ctx, kDt);
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) step();
    }
    float until(const std::function<bool()>& done, float limit) {
        for (float t = 0.0f; t < limit; t += kDt) {
            if (done()) return t;
            step();
        }
        return -1.0f;
    }
    // Just enough to break it: half of it goes on to the core.
    void breaks(Robot& r, const char* name) { hit(r, name, r.body().parts[static_cast<size_t>(part(r, name))].health + 0.5f, 1.0f); }
    bool gone(const Robot& r, const char* name) const { return r.body().parts[static_cast<size_t>(part(r, name))].broken; }
    float over(const Robot& r) const { return r.position().y; }
};
} // namespace

TEST_CASE("machines: their notes name what the model has") {
    assets::setRoot(std::string(WL_DATA_DIR) + "/../");
    for (const char* name : {"skua", "rookery", "lurcher", "mantlet", "bailiff", "heron", "gannet", "urchin", "conger"}) {
        CAPTURE(std::string(name));
        const auto print = Blueprint::of(name);
        REQUIRE(print);
        const ModelData file = modelFile(name);
        for (const Blueprint::Node& n : print->nodes) {
            CAPTURE(n.name);
            CHECK(std::any_of(file.skeleton.joints.begin(), file.skeleton.joints.end(), [&](const Joint& j) { return j.name == n.name; }));
        }
        for (const Blueprint::Mesh& m : print->meshes) {
            CAPTURE(m.name);
            CHECK(std::any_of(file.parts.begin(), file.parts.end(), [&](const ModelData::Part& p) { return p.name == m.name; }));
        }
        CHECK(print->hits.size() > 4);
    }
}

TEST_CASE("machines: at work they go about, and stay where they belong") {
    for (const RobotKind k : kNew) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        Robot& r = f.comes(k, true);
        const vec3 start = r.position();
        float farthest = 0.0f, fastest = 0.0f;
        for (int i = 0; i < 60 * 30; ++i) {
            const vec3 before = r.position();
            f.step();
            fastest = std::max(fastest, glm::length(r.position() - before) / kDt);
            farthest = std::max(farthest, flat(r.position(), start));
            const vec3 p = r.position();
            const Zone home = k == RobotKind::Mantlet || k == RobotKind::Bailiff ? f.yard.heavy : f.yard.arena;
            const float out = k == RobotKind::Gannet ? 12.0f : 0.5f; // it has to come round somewhere
            REQUIRE(p.x > home.min.x - out);
            REQUIRE(p.x < home.max.x + out);
            REQUIRE(p.z > home.min.y - out);
            REQUIRE(p.z < home.max.y + out);
            if (k == RobotKind::Heron) REQUIRE(p.y > -0.3f); // it comes down to stand
            else if (Automaton::airborne(k)) REQUIRE(p.y > 2.0f);
            else REQUIRE(std::abs(p.y) < 0.6f);
        }
        CHECK(farthest > 5.0f);
        CHECK(fastest < 12.0f);
        CHECK(r.mood() == Mood::Working);
        CHECK(f.shots.empty());
        CHECK(f.hurt == 0.0f);
    }
}

TEST_CASE("machines: none attacks without its warning") {
    for (const RobotKind k : kNew) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        Robot& r = f.comes(k);
        f.stand();
        REQUIRE(f.until([&] { return r.mood() == Mood::Hostile; }, 14.0f) >= 0.0f);
        // The first sign of an attack, and then how long until something is on its way.
        REQUIRE(f.until([&] { return r.threatens(); }, 20.0f) >= 0.0f);
        const size_t shots = f.shots.size();
        const float took = f.until([&] { return f.shots.size() > shots || f.hurt > 0.0f || f.count(Fx::Lob) > 0 || !f.rails.empty() || !f.lobs.empty(); }, 6.0f);
        CHECK(took >= 0.55f);
    }
}

TEST_CASE("machines: nothing on one lights up before it attacks") {
    std::vector<RobotKind> all(std::begin(kNew), std::end(kNew));
    all.insert(all.end(), {RobotKind::Drover, RobotKind::Bulwark, RobotKind::Picker, RobotKind::Lark});
    for (const RobotKind k : all) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        const bool isNew = Automaton::is(k);
        const auto bones = [](const char* name) { return bonesOf(modelFile(name), name); };
        if (k == RobotKind::Drover) f.art.drover = bones("drover");
        if (k == RobotKind::Bulwark) f.art.bulwark = bones("bulwark");
        if (k == RobotKind::Picker) f.art.picker = bones("picker");
        if (k == RobotKind::Lark) f.art.lark = bones("lark");
        Robot& r = isNew ? f.comes(k, true) : f.add(k, k == RobotKind::Lark ? vec3(-22, 6, -35) : vec3(-20, 0, -35), 0.5f * math::kPi, kOpen);
        // All that shines by itself, by its name; not the weak points, which have a beat of their own.
        std::map<std::string, float> was;
        const auto look = [&](const std::function<void(const std::string&, float)>& each) {
            if (const auto* model = f.world.tryGet<RobotModel>(r.root()); model && model->model)
                for (size_t i = 0; i < model->looks.size(); ++i)
                    if (const std::string& name = model->model->parts[i].name; !name.starts_with("weak_") && !model->looks[i].hidden) each(name, model->looks[i].glow);
        };
        if (isNew) f.stand();
        else f.me.feet = {-40, 0, -35}, r.alert(f.ctx, f.me.feet);
        REQUIRE(f.until([&] { return r.mood() == Mood::Hostile; }, 14.0f) >= 0.0f);
        const auto rests = [&] { look([&](const std::string& name, float glow) { was[name] = std::max(was.contains(name) ? was[name] : -1.0f, glow); }); };
        REQUIRE(f.until([&] { rests(); return r.threatens(); }, 20.0f) >= 0.0f);
        const size_t shots = f.shots.size();
        const auto fires = [&] { return f.shots.size() > shots || f.hurt > 0.0f || f.count(Fx::Lob) > 0 || !f.rails.empty() || !f.lobs.empty() || !f.pulses.empty(); };
        CHECK(f.until([&] {
            if (fires()) return true;
            look([&](const std::string& name, float glow) { CAPTURE(name); CHECK_UNARY(glow <= was[name] + 0.01f); });
            return false;
        }, 6.0f) >= 0.0f);
    }
}

TEST_CASE("machines: every shape is on one of its joints, and every part can break") {
    for (const RobotKind k : kNew) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        Robot& r = f.comes(k, true);
        std::vector<std::string> names;
        for (const BodyPart& p : r.body().parts)
            if (p.kind == PartKind::Part || p.kind == PartKind::Plate) names.push_back(p.name);
        CHECK(names.size() >= 5);
        f.run(0.5f);
        for (const std::string& n : names) {
            if (r.dead()) break;
            CAPTURE(n);
            if (k == RobotKind::Urchin) f.stand(), f.until([&] { return std::string(r.machine()->doing()) .find("shuts") == std::string::npos && std::string(r.machine()->doing()) != "rolls" && std::string(r.machine()->doing()) != "opens"; }, 20.0f); // shut, nothing hurts it
            f.breaks(r, n.c_str());
            f.run(0.1f);
            CHECK(r.body().parts[static_cast<size_t>(f.part(r, n.c_str()))].broken);
        }
        while (!r.dead()) f.hit(r, "body", 1000.0f);
        CHECK(f.until([&] { return r.finished(); }, 12.0f) >= 0.0f);
        const vec3 p = r.position();
        const RayHit under = f.physics.raycast(Ray{p + vec3(0, 0.1f, 0), vec3(0, -1, 0)}, 20.0f, kLayerWorld);
        CHECK(p.y - (under ? under.point.y : 0.0f) < 0.5f); // on the ground, or on what it fell on
    }
}

// --- Skua ------------------------------------------------------------------------------------

TEST_CASE("Skua: it warns, fires sixteen, and drops eight missiles where you were going") {
    Ring f;
    Robot& r = f.comes(RobotKind::Skua);
    f.stand();
    REQUIRE(f.until([&] { return r.warning(); }, 12.0f) >= 0.0f);
    CHECK(f.shots.empty());
    const float took = f.until([&] { return !f.shots.empty(); }, 2.0f);
    CHECK(took == doctest::Approx(f.tuning.skua.warning).epsilon(0.08));
    f.run(f.tuning.skua.burstTime + 0.1f);
    CHECK(f.shots.size() == 16);
    // They go to you.
    int close = 0;
    for (const auto& s : f.shots) {
        const vec3 to = f.me.chest() - s.from;
        close += glm::length(to - s.direction * glm::dot(to, s.direction)) < 1.2f;
    }
    CHECK(close > 10);
    REQUIRE(f.until([&] { return !f.rockets.all().empty(); }, 25.0f) >= 0.0f);
    CHECK(f.rockets.all().size() == 8);
}

TEST_CASE("Skua: on three motors it flies on, slower and lower; on two it falls") {
    Ring f;
    Robot& r = f.comes(RobotKind::Skua);
    f.stand();
    f.run(6.0f);
    const float health = f.tuning.skua.duct;
    f.hit(r, "part_duct_FL", health + 1.0f);
    CHECK(!r.dead());
    CHECK(!r.crippled());
    float low = 1.0e9f, lean = 0.0f;
    for (int i = 0; i < 60 * 8; ++i) {
        f.step();
        low = std::min(low, r.position().y);
        lean = std::max(lean, 1.0f - f.world.worldMatrix(r.machine()->joint("body"))[1].y);
    }
    CHECK(!r.dead());
    CHECK(low > 2.0f);
    CHECK(lean > 0.02f);
    const size_t before = f.shots.size();
    f.run(8.0f);
    CHECK(f.shots.size() > before); // and goes on firing
    f.hit(r, "part_duct_RR", health + 1.0f);
    CHECK(r.crippled());
    CHECK(f.until([&] { return r.dead(); }, 5.0f) > 0.2f);
    CHECK(f.until([&] { return r.finished(); }, 5.0f) >= 0.0f);
    CHECK(r.position().y < 0.6f);
}

TEST_CASE("Skua: its motors are the soft spot of its ducts") {
    Ring f;
    Robot& r = f.comes(RobotKind::Skua);
    const int duct = f.part(r, "part_duct_RL");
    f.hit(r, "part_duct_RL", 10.0f);
    const float plain = f.tuning.skua.duct - r.body().parts[static_cast<size_t>(duct)].health;
    const HitResult hit = f.hit(r, "weak_motor_RL", 10.0f);
    const float soft = f.tuning.skua.duct - plain - r.body().parts[static_cast<size_t>(duct)].health;
    CHECK(plain == doctest::Approx(10.0f));
    CHECK(soft == doctest::Approx(10.0f * f.tuning.shooting.weakPoint));
    CHECK(hit.kind == PartKind::Weak);
}

TEST_CASE("Skua: without its gun it has its missiles, without both nothing") {
    Ring f;
    Robot& r = f.comes(RobotKind::Skua);
    f.stand();
    f.run(3.0f);
    f.breaks(r, "part_gun");
    CHECK(!r.disarmed());
    const size_t shots = f.shots.size();
    REQUIRE(f.until([&] { return !f.rockets.all().empty(); }, 20.0f) >= 0.0f);
    CHECK(f.shots.size() == shots);
    f.breaks(r, "part_missiles_L");
    f.breaks(r, "part_missiles_R");
    CHECK(r.disarmed());
    f.run(4.0f);
    CHECK(f.rockets.all().empty());
}

// --- Rookery ---------------------------------------------------------------------------------

TEST_CASE("Rookery: a drone flares up, lets go and dives at you; what gets away from it comes home") {
    Ring f;
    Robot& r = f.comes(RobotKind::Rookery);
    f.stand();
    REQUIRE(f.until([&] { return r.threatens(); }, 12.0f) >= 0.0f);
    CHECK(f.until([&] { return f.count(Fx::Lob) > 0; }, 2.0f) == doctest::Approx(f.tuning.rookery.warning).epsilon(0.1));
    CHECK(f.until([&] { return f.hurt > 0.0f || f.count(Fx::RocketBurst) > 0; }, 8.0f) >= 0.3f);
    // One that stands still is hit sooner or later.
    f.run(8.0f);
    CHECK(f.hurt > 0.0f);
    CHECK(!r.dead());
}

TEST_CASE("Rookery: every drone lost costs it lift, and with two left it comes down") {
    Ring f;
    Robot& r = f.comes(RobotKind::Rookery);
    f.run(4.0f);
    const float high = r.position().y;
    for (const char* n : {"part_drone_A", "part_drone_D", "part_drone_E"}) {
        f.hit(r, n, 71.0f);
        f.run(3.0f);
        CHECK(!r.dead());
        CHECK(!r.crippled());
    }
    CHECK(r.position().y < high - 0.8f);
    f.hit(r, "part_drone_B", 71.0f);
    f.run(0.1f);
    CHECK(r.crippled());
    CHECK(f.until([&] { return r.finished(); }, 9.0f) >= 0.0f);
    CHECK(r.position().y < 0.7f);
}

TEST_CASE("Rookery: with three left it comes for you with the last of them") {
    Ring f;
    Robot& r = f.comes(RobotKind::Rookery);
    f.stand();
    f.run(3.0f);
    for (const char* n : {"part_drone_A", "part_drone_C", "part_drone_E"}) f.hit(r, n, 71.0f);
    if (r.crippled()) return; // one was out
    CHECK(f.until([&] { return r.dead(); }, 25.0f) >= 1.0f);
}

// --- Lurcher ---------------------------------------------------------------------------------

TEST_CASE("Lurcher: it runs, stands, warns and only then fires") {
    Ring f;
    Robot& r = f.comes(RobotKind::Lurcher);
    f.stand();
    float fastest = 0.0f, whileFiring = 0.0f;
    int bursts = 0;
    vec3 before = r.position();
    for (int i = 0; i < 60 * 20; ++i) {
        const size_t shots = f.shots.size();
        f.step();
        const float speed = flat(r.position(), before) / kDt;
        before = r.position();
        fastest = std::max(fastest, speed);
        if (f.shots.size() > shots) whileFiring = std::max(whileFiring, speed);
        bursts = r.bursts();
    }
    CHECK(fastest > 5.5f);
    CHECK(whileFiring < 0.6f);
    CHECK(bursts >= 3);
}

TEST_CASE("Lurcher: three legs carry it, two only drag it") {
    Ring f;
    Robot& r = f.comes(RobotKind::Lurcher);
    f.stand();
    f.run(4.0f);
    const auto fastest = [&] {
        float most = 0.0f;
        for (int i = 0; i < 60 * 8; ++i) {
            const vec3 p = r.position();
            f.step();
            most = std::max(most, flat(r.position(), p) / kDt);
        }
        return most;
    };
    const float whole = fastest();
    f.hit(r, "part_leg_FL", 90.0f);
    f.run(0.5f);
    const float three = fastest();
    f.hit(r, "part_leg_RR", 90.0f);
    f.run(0.8f);
    const float two = fastest();
    CHECK(!r.dead());
    CHECK(three < 0.75f * whole);
    CHECK(three > 2.0f);
    CHECK(two < 1.5f);
    const int bursts = r.bursts();
    f.run(8.0f);
    CHECK(r.bursts() > bursts);
}

TEST_CASE("Lurcher: its feet stand on the ground and do not slide while they do") {
    Ring f;
    Robot& r = f.comes(RobotKind::Lurcher, true);
    f.stand();
    f.run(1.0f);
    std::array<vec3, 4> last{};
    float slid = 0.0f, under = 0.0f;
    int stood = 0;
    for (int i = 0; i < 60 * 12; ++i) {
        f.step();
        for (size_t k = 0; k < 4; ++k) {
            const vec3 at = r.machine()->place(f.world, std::array{"foot_FL", "foot_FR", "foot_RL", "foot_RR"}[k]);
            under = std::min(under, at.y);
            if (at.y < 0.012f && last[k].y < 0.012f && i > 0) slid += flat(at, last[k]), ++stood;
            last[k] = at;
        }
    }
    CHECK(under > -0.05f);
    REQUIRE(stood > 300);
    CHECK(slid / static_cast<float>(stood) < 0.006f); // m in a sixtieth of a second
}

// --- Mantlet ---------------------------------------------------------------------------------

TEST_CASE("Mantlet: it comes at you face first and walks its fire up to you") {
    Ring f;
    Robot& r = f.comes(RobotKind::Mantlet);
    f.stand();
    const float far = flat(r.position(), f.me.feet);
    REQUIRE(f.until([&] { return r.warning(); }, 14.0f) >= 0.0f);
    REQUIRE(f.until([&] { return !f.shots.empty(); }, 2.0f) >= 0.0f);
    f.run(f.tuning.mantlet.burstTime + 0.1f);
    REQUIRE(f.shots.size() == static_cast<size_t>(f.tuning.mantlet.shots));
    // Where they meet the height of your chest or the ground, along the way to you.
    const auto lands = [&](const Fight::Shot& s) { return s.direction.y >= -0.001f ? 100.0f : s.from.y / -s.direction.y; };
    CHECK(lands(f.shots.front()) < flat(f.shots.front().from, f.me.feet) - 1.0f);
    CHECK(lands(f.shots.back()) > flat(f.shots.back().from, f.me.feet));
    f.run(14.0f);
    CHECK(flat(r.position(), f.me.feet) < far - 4.0f);
    CHECK(glm::dot(r.facing(), glm::normalize(f.me.feet - r.position())) > 0.95f);
}

TEST_CASE("Mantlet: with one track it only turns, with none it stands") {
    Ring f;
    Robot& r = f.comes(RobotKind::Mantlet);
    f.stand();
    f.run(5.0f);
    f.breaks(r, "part_track_L");
    f.run(1.0f);
    const vec3 at = r.position();
    f.run(5.0f);
    CHECK(flat(r.position(), at) < 0.4f);
    CHECK(!r.dead());
    f.breaks(r, "part_track_R");
    f.run(0.5f);
    const float yaw = r.yaw();
    f.run(3.0f);
    CHECK(std::abs(std::remainder(r.yaw() - yaw, math::kTau)) < 0.02f);
}
// --- Bailiff ---------------------------------------------------------------------------------

TEST_CASE("Bailiff: every attack goes with the arm that carries it") {
    Ring f;
    Robot& r = f.comes(RobotKind::Bailiff);
    f.stand();
    REQUIRE(f.until([&] { return !f.lobs.empty(); }, 14.0f) >= 0.0f);
    f.breaks(r, "part_cannon");
    f.run(0.5f);
    const size_t fired = f.lobs.size();
    // Without its cannon it only has the pile driver, and comes for you with it.
    REQUIRE(f.until([&] { return f.hurt > 0.0f; }, 25.0f) >= 0.0f);
    CHECK(f.lobs.size() == fired);
    f.breaks(r, "part_driver");
    f.run(1.0f);
    const float hurt = f.hurt;
    f.run(10.0f);
    CHECK(!r.dead());
    CHECK(f.hurt == hurt);
    CHECK(f.lobs.size() == fired);
}

// --- Heron -----------------------------------------------------------------------------------

TEST_CASE("Heron: it lands to fire, and its rail goes where it froze") {
    Ring f;
    Robot& r = f.comes(RobotKind::Heron);
    f.stand();
    REQUIRE(f.until([&] { return std::string(r.machine()->doing()) == "stands"; }, 20.0f) >= 0.0f);
    REQUIRE(f.until([&] { return r.warning(); }, 12.0f) >= 0.0f);
    REQUIRE(f.until([&] { return !f.rails.empty(); }, 6.0f) >= 0.0f);
    CHECK(std::string(r.machine()->doing()) == "stands");
    // Straight through your chest while you stand still.
    const vec3 to = f.me.feet + vec3(0, 1.0f, 0) - f.rails[0].from;
    CHECK(glm::length(to - f.rails[0].direction * glm::dot(to, f.rails[0].direction)) < 0.8f);
}

TEST_CASE("Heron: a wing brings it down for good, its rail leaves it nothing to shoot with") {
    {
        Ring f;
        Robot& r = f.comes(RobotKind::Heron);
        REQUIRE(f.until([&] { return f.over(r) > 5.0f && std::string(r.machine()->doing()) == "flies"; }, 30.0f) >= 0.0f);
        const float core = r.body().core;
        f.breaks(r, "part_wing_L");
        f.run(4.0f);
        CHECK(f.over(r) < 5.0f);
        CHECK(r.body().core < core - 120.0f); // the fall costs it more than the shot
        const vec3 at = r.position();
        f.run(20.0f);
        CHECK(flat(r.position(), at) < 0.5f); // it can still turn and fire, but it stays there
    }
    Ring f;
    Robot& r = f.comes(RobotKind::Heron);
    f.stand();
    f.breaks(r, "part_rail");
    f.run(20.0f);
    CHECK(!r.dead());
    CHECK(f.rails.empty());
}

// --- Gannet ----------------------------------------------------------------------------------

TEST_CASE("Gannet: six bombs in a row, across the place where you stand") {
    Ring f;
    f.comes(RobotKind::Gannet);
    f.stand();
    REQUIRE(f.until([&] { return f.lobs.size() >= 6; }, 40.0f) >= 0.0f);
    float nearest = 100.0f;
    for (size_t i = 0; i < 6; ++i) {
        nearest = std::min(nearest, flat(f.lobs[i].from, f.me.feet));
        if (i > 0) CHECK(flat(f.lobs[i].from, f.lobs[i - 1].from) < 2.0f * f.tuning.gannet.bombRadius); // no gap to stand in
    }
    CHECK(nearest < f.tuning.gannet.bombRadius);
    f.run(4.0f);
    CHECK(f.lobs.size() == 6); // it has to come round again
}

TEST_CASE("Gannet: it stays up on two of its three engines, not on one") {
    Ring f;
    Robot& r = f.comes(RobotKind::Gannet);
    f.run(2.0f);
    f.breaks(r, "part_fan_L");
    f.run(8.0f);
    CHECK(!r.dead());
    CHECK(f.over(r) > 4.0f);
    f.breaks(r, "part_jet");
    CHECK(f.until([&] { return r.dead(); }, 10.0f) >= 0.0f);
}

// --- Urchin ----------------------------------------------------------------------------------

TEST_CASE("Urchin: shut it shrugs shots off, open it doesn't") {
    Ring f;
    Robot& r = f.comes(RobotKind::Urchin);
    f.stand();
    const float core = r.body().core;
    f.run(0.2f);
    REQUIRE(std::string(r.machine()->doing()) == "rolls");
    f.hit(r, "part_guns", 30.0f);
    f.hit(r, "weak_core", 30.0f);
    CHECK(r.body().core == core);
    REQUIRE(f.until([&] { return !f.shots.empty(); }, 12.0f) >= 0.0f);
    f.hit(r, "weak_core", 30.0f);
    CHECK(r.body().core < core - 30.0f);
}

TEST_CASE("Urchin: its ring of fire passes over you and does not sit on you") {
    Ring f;
    Robot& r = f.comes(RobotKind::Urchin, true);
    f.stand();
    REQUIRE(f.until([&] { return !f.shots.empty(); }, 12.0f) >= 0.0f);
    f.run(f.tuning.urchin.fires + 0.3f);
    int hits = 0;
    for (const Fight::Shot& s : f.shots) {
        const vec3 to = f.me.feet + vec3(0, 0.9f, 0) - s.from;
        const float along = glm::dot(to, s.direction);
        const vec3 off = to - s.direction * along;
        hits += along > 0.0f && glm::length(vec3(off.x, 0, off.z)) < 0.35f && std::abs(off.y) < 0.9f;
    }
    CHECK(hits >= 1);
    CHECK(hits < static_cast<int>(f.shots.size()) / 6);
    CHECK(!r.dead());
}

// --- Conger ----------------------------------------------------------------------------------

TEST_CASE("Conger: what hangs behind a broken joint is gone, and the first joint is the end of it") {
    Ring f;
    Robot& r = f.comes(RobotKind::Conger);
    f.run(1.0f);
    f.breaks(r, "weak_joint_4");
    f.run(0.5f);
    CHECK(!r.dead());
    for (const char* gone : {"weak_joint_5", "part_tail", "part_screw_5L"}) CHECK(f.gone(r, gone));
    CHECK(!f.gone(r, "weak_joint_2"));
    f.breaks(r, "weak_joint_1");
    f.run(0.2f);
    CHECK(r.dead());
}

TEST_CASE("Conger: it comes to bite, and not at all without its jaws") {
    Ring f;
    f.comes(RobotKind::Conger);
    f.stand();
    CHECK(f.until([&] { return f.hurt >= f.tuning.conger.bite - 0.1f; }, 25.0f) >= 0.0f);
    Ring g;
    Robot& r = g.comes(RobotKind::Conger);
    g.stand();
    g.breaks(r, "part_jaw_L");
    g.breaks(r, "part_jaw_R");
    g.run(20.0f);
    CHECK(!r.dead());
    CHECK(g.hurt == 0.0f);
}

// --- Who stands on the posts of a raid ---------------------------------------------------------

TEST_CASE("roster: guests take the posts that suit them and leave the rest alone") {
    const std::vector<RobotKind> guests = guestsIn("skua, Rookery,mantlet,skua,lurcher,urchin,goose");
    REQUIRE(guests == std::vector<RobotKind>{RobotKind::Skua, RobotKind::Rookery, RobotKind::Mantlet, RobotKind::Lurcher}); // four at the most
    const auto posts = [](std::vector<RobotKind> kinds) {
        std::vector<Post> out;
        for (const RobotKind k : kinds) out.push_back({std::string("post ") + std::to_string(out.size()), k, {}, {}, {}});
        return out;
    };
    std::vector<Post> all = posts({RobotKind::Lark, RobotKind::Drover, RobotKind::Lark, RobotKind::Bulwark, RobotKind::Locker, RobotKind::Lark});
    enlist(all, guests);
    const RobotKind want[] = {RobotKind::Skua, RobotKind::Lurcher, RobotKind::Rookery, RobotKind::Mantlet, RobotKind::Lurcher, RobotKind::Skua};
    for (size_t i = 0; i < all.size(); ++i) {
        CHECK(all[i].kind == want[i]);
        CHECK(all[i].id == "post " + std::to_string(i));
    }
    std::vector<Post> some = posts({RobotKind::Lark, RobotKind::Drover, RobotKind::Bulwark, RobotKind::Picker});
    enlist(some, {RobotKind::Urchin});
    CHECK(some[0].kind == RobotKind::Lark);
    CHECK(some[1].kind == RobotKind::Urchin);
    CHECK(some[2].kind == RobotKind::Bulwark);
    CHECK(some[3].kind == RobotKind::Picker); // nothing else fits into its rooms
}

// --- With the others ------------------------------------------------------------------------

namespace {
// Several of them that know of each other, as on the raid's ground.
struct Gang : Ring {
    Robot& joins(RobotKind k, const vec3& at) { return add(k, at, 0.5f * math::kPi, yard.arena, yard.arenaRoute); }
    void step() {
        ctx.crew.clear();
        for (const auto& r : robots) ctx.crew.push_back(r->mate());
        Ring::step();
    }
    void wakes(const vec3& you) {
        me.feet = you;
        ctx.noises.push_back({me.feet, 90.0f, true});
        step();
        ctx.noises.clear();
    }
    // How deep the two came into each other, as a share of the room they need.
    float closest(float seconds, const std::function<void(float)>& each = {}) {
        const Robot &a = *robots[0], &b = *robots[1];
        float least = 1.0e9f;
        for (float t = 0.0f; t < seconds; t += kDt) {
            step();
            if (a.dead() || b.dead()) break; // where they come down is another matter
            const Mate p = a.mate(), q = b.mate();
            least = std::min(least, (p.flies && q.flies ? glm::length(p.at - q.at) : flat(p.at, q.at)) / (p.radius + q.radius));
            if (each) each(t);
        }
        return least;
    }
};
} // namespace

TEST_CASE("machines: the others know how big each is, how heavy, and whether it flies") {
    for (const RobotKind k : kNew) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        Robot& r = f.comes(k);
        const Mate m = r.mate();
        CHECK(m.radius > 0.4f);
        CHECK(m.radius < 2.5f);
        CHECK(m.weight > 1.0f);
        CHECK(m.height > 0.3f);
        if (k != RobotKind::Heron) CHECK(m.flies == Automaton::airborne(k)); // that one stands most of the time
        CHECK((r.drives() != nullptr) == !Automaton::airborne(k));
    }
}

TEST_CASE("machines: on the ground they go round each other and round the first set, and get there") {
    using K = RobotKind;
    for (const auto& [one, two] : {std::pair{K::Lurcher, K::Drover}, {K::Lurcher, K::Lurcher}, {K::Urchin, K::Drover}, {K::Conger, K::Lurcher}, {K::Mantlet, K::Drover}, {K::Bailiff, K::Lurcher}, {K::Mantlet, K::Urchin}, {K::Conger, K::Bailiff}}) {
        CAPTURE(std::string(robotName(one)));
        CAPTURE(std::string(robotName(two)));
        Gang f;
        f.widen();
        f.me.feet = {-60, 0, 38}; // nobody near: they meet head-on on their rounds
        const bool heavy = Automaton::heavy(one) || Automaton::heavy(two); // those have ways only in their own yard
        const vec3 west = heavy ? f.yard.heavyRoute[1] : vec3(-42, 0, -35), east = heavy ? f.yard.heavyRoute[0] : vec3(-14, 0, -35);
        const Zone home = heavy ? f.yard.heavy : kOpen;
        Robot& a = f.add(one, west, kEast, home, {west, east});
        Robot& b = f.add(two, east, -kEast, home, {east, west});
        float aFar = 0.0f, bFar = 0.0f;
        CHECK(f.closest(60.0f, [&](float) { aFar = std::max(aFar, flat(a.position(), west)), bFar = std::max(bFar, flat(b.position(), east)); }) > 0.75f);
        CHECK(aFar > flat(west, east) - 2.0f);
        CHECK(bFar > flat(west, east) - 2.0f);
    }
}

TEST_CASE("machines: in the air they keep off each other") {
    using K = RobotKind;
    for (const auto& [one, two] : {std::pair{K::Skua, K::Skua}, {K::Skua, K::Lark}, {K::Rookery, K::Rookery}, {K::Gannet, K::Skua}, {K::Gannet, K::Gannet}}) {
        CAPTURE(std::string(robotName(one)));
        CAPTURE(std::string(robotName(two)));
        Gang f;
        f.me.feet = {-60, 0, 30};
        f.joins(one, {42, 7.5f, -10});
        f.joins(two, {30, 7.5f, -14});
        f.wakes({28, 0, -9});
        CHECK(f.closest(45.0f) > 0.7f);
    }
}

TEST_CASE("machines: a place next to another one, or on its side of you, suits them less") {
    Mate m;
    m.id = 1;
    m.at = m.goal = {10, 0, 0};
    m.fights = true;
    const std::vector<Mate> crew{m};
    const vec3 you(0.0f), up(0, 1, 0);
    const auto points = [&](const vec3& at, bool flies = false) { return crowded(crew, 2, at, at + up, you, flies); };
    CHECK(points({-10, 0, 0}) == 0.0f);
    CHECK(points({0, 0, 10}) == 0.0f);
    CHECK(points({20, 0, 0}) > points({18, 0, 8}));
    CHECK(points({11, 0, 1}) > points({18, 0, 8}));
    CHECK(points({18, 0, 8}) > 0.0f);
    CHECK(points({11, 7, 1}, true) == 0.0f); // over it there is room
    CHECK(crowded(crew, 1, {11, 0, 1}, {11, 1, 1}, you, false) == 0.0f); // it doesn't mind itself
}

TEST_CASE("machines: they don't start to fire through one of their own") {
    for (const RobotKind k : {RobotKind::Lurcher, RobotKind::Mantlet, RobotKind::Skua}) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        Robot& r = f.comes(k);
        f.stand();
        // Somebody big, always between the two of you.
        const auto between = [&] {
            Mate m;
            m.id = 99;
            const vec3 from = r.muzzle(f.world), to = f.me.feet + vec3(0, 1.1f, 0);
            m.at = m.goal = glm::mix(from, to, 0.5f) - vec3(0, 2.0f, 0);
            m.radius = 1.5f, m.height = 4.0f, m.weight = 9.0f;
            f.ctx.crew.assign(1, m);
        };
        for (int i = 0; i < 60 * 15; ++i) between(), f.step();
        CHECK(r.mood() == Mood::Hostile);
        CHECK(f.shots.empty());
        f.ctx.crew.clear();
        CHECK(f.until([&] { return !f.shots.empty(); }, 12.0f) > 0.0f);
    }
}

TEST_CASE("machines: they look for you in more than one place, give up, and are wary after that") {
    for (const RobotKind k : kNew) {
        CAPTURE(std::string(robotName(k)));
        Ring f;
        Robot& r = f.comes(k);
        f.stand();
        REQUIRE(f.until([&] { return r.mood() == Mood::Hostile; }, 14.0f) >= 0.0f);
        f.me.feet = {-60, 0, 30}; // simply gone
        REQUIRE(f.until([&] { return r.mood() == Mood::Searching; }, 15.0f) >= 0.0f);
        const vec3 lost = r.position();
        float farthest = 0.0f, turned = 0.0f, yaw = r.yaw();
        const float took = f.until([&] {
            farthest = std::max(farthest, flat(r.position(), lost));
            turned += std::abs(std::remainder(r.yaw() - yaw, math::kTau));
            yaw = r.yaw();
            return r.mood() == Mood::Working;
        }, 40.0f);
        CHECK(took > 3.0f);
        CHECK(farthest + turned > 2.0f);
        CHECK(r.wary());
    }
}
