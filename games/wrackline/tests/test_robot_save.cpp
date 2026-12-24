// Robots saved in the middle of what they do, and put back: what they are, and that they go on just
// as the ones that were never saved.
#include "Fight.h"
#include "Gantry.h"
#include "Hearing.h"
#include "Locker.h"
#include "Machine.h"
#include "Rockets.h"
#include "Skeletons.h"
#include <set>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
Json again(const Json& j) { return Json::parse(j.dump()); } // through a file

// The yard with one robot in it.
struct Pit : Fight {
    Rockets rockets;
    RobotKind kind;
    vec3 start{0.0f};
    Zone home;
    std::vector<vec3> route;

    explicit Pit(RobotKind k, bool models = false) : kind(k) {
        ctx.rockets = &rockets;
        assets::setRoot(std::string(WL_DATA_DIR) + "/../"); // the second set reads what it is made of
        if (const char* file = Automaton::fileOf(kind); file && models) art.machines[file] = bones(file);
        if (models) {
            art.drover = bones("drover"), art.lark = bones("lark"), art.picker = bones("picker");
            art.bulwark = bones("bulwark"), art.locker = bones("locker"), art.gantry = bones("gantry");
        }
        switch (kind) {
        case RobotKind::Drover: home = yard.pen, route = yard.penRoute; break;
        case RobotKind::Bulwark: widen(), home = yard.heavy, route = yard.heavyRoute; break;
        case RobotKind::Locker: home = yard.locker, route = yard.lockerRoute; break;
        case RobotKind::Gantry: home = yard.heavy, route = {{18, 0, -66}, {32, 0, -66}, {32, 0, -60}}; break;
        case RobotKind::Picker: home = yard.arena, route = yard.pickerSpots; break;
        case RobotKind::Lark: home = yard.arena; break;
        case RobotKind::Mantlet:
        case RobotKind::Bailiff: widen(), home = yard.heavy, route = yard.heavyRoute; break;
        default: home = yard.range; break;
        }
        if (Automaton::is(kind) && route.empty()) home = yard.arena, route = yard.arenaRoute;
        start = Automaton::airborne(kind) ? yard.arenaRoute[0] + vec3(0, 7.5f, 0) : kind == RobotKind::Lark ? vec3(42, 7.5f, -10) : route.empty() ? vec3(-20, 0, -35) : route[0];
        build();
    }
    static ModelRef bones(const std::string& name) { return bonesOf(modelFile(name), name); }
    Robot& it() { return *robots[0]; }
    const RobotModel* model() { return world.valid(it().root()) ? world.tryGet<RobotModel>(it().root()) : nullptr; }
    void build() {
        for (auto& r : robots) r->remove(ctx);
        robots.clear();
        rockets.clear();
        world.flushDestroyed();
        add(kind, start, 0.7f, home, route);
        physics.sync();
    }
    void step() {
        past.push_back(me);
        if (past.size() > 16) past.pop_front();
        ctx.player = me;
        ctx.playerThen = past.front();
        ctx.time = time;
        it().step(ctx, kDt);
        rockets.step(ctx, kDt);
        fx.clear();
        nav.step(kDt);
        physics.step(kDt);
        world.flushDestroyed();
        time += kDt;
    }
    void run(float seconds) {
        for (float s = 0.0f; s < seconds - 0.5f * kDt; s += kDt) step();
    }
    bool until(const std::function<bool()>& done, float limit) {
        for (float s = 0.0f; s < limit; s += kDt) {
            if (done()) return true;
            step();
        }
        return false;
    }
    bool flying() const {
        return std::any_of(rockets.all().begin(), rockets.all().end(), [](const Rocket& r) { return r.state == Rocket::State::Flying; });
    }
    // A new robot from what another was. The rest of what goes on, as the game saves it.
    bool loadFrom(Pit& other) {
        build();
        if (!it().load(ctx, again(other.it().save()))) return false;
        world.flushDestroyed();
        me = other.me;
        past = other.past;
        time = other.time;
        rng = other.rng;
        ctx.attacks = other.ctx.attacks;
        nav.setSeed(5), other.nav.setSeed(5);
        if (wide) wide->setSeed(5), other.wide->setSeed(5);
        return true;
    }
    int bodies() { // hit shapes there are
        int n = 0;
        for ([[maybe_unused]] auto e : world.registry().view<HitShape, RigidBody>()) ++n;
        return n;
    }
};

std::string firstDifference(const Json& a, const Json& b, const std::string& at = "") {
    if (a == b) return "";
    if (a.is_object() && b.is_object()) {
        for (const auto& [key, value] : a.items())
            if (!b.contains(key)) return at + "/" + key + " is missing";
            else if (const std::string d = firstDifference(value, b[key], at + "/" + key); !d.empty()) return d;
    } else if (a.is_array() && b.is_array() && a.size() == b.size()) {
        for (size_t i = 0; i < a.size(); ++i)
            if (const std::string d = firstDifference(a[i], b[i], at + "/" + std::to_string(i)); !d.empty()) return d;
    }
    return at + ": " + a.dump() + " and " + b.dump();
}

// Someone who runs about in front of it, seen and unseen.
struct Walker {
    std::mt19937 rng{3};
    float turn = 0.0f;
    vec3 way{0.0f};
    void step(PlayerView& me, const Zone& in) {
        const auto random = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
        if ((turn -= kDt) < 0.0f) {
            turn = random(0.5f, 4.0f);
            const float a = random(0.0f, math::kTau);
            way = vec3(std::cos(a), 0, std::sin(a)) * random(0.0f, 5.0f);
            me.crouched = random(0, 1) < 0.2f;
        }
        const bool inside = in.contains(me.feet + way * kDt);
        me.velocity = inside ? way : vec3(0.0f);
        me.feet += me.velocity * kDt;
    }
};

// The same pieces of the model gone, and every bone in the same place.
void looksAlike(Pit& one, Pit& two, float close) {
    const RobotModel *a = one.model(), *b = two.model();
    REQUIRE((a != nullptr) == (b != nullptr));
    if (!a) return;
    // What is still coming off is gone already.
    const bool hangs = one.it().chassis() && one.it().chassis()->lost() != two.it().chassis()->lost();
    int differ = 0;
    for (size_t i = 0; i < a->looks.size(); ++i) differ += a->looks[i].hidden != b->looks[i].hidden && !(hangs && b->looks[i].hidden);
    CHECK(differ == 0);
    if (hangs) return;
    const std::vector<mat4> at = a->pose(one.world, one.it().root(), -1.0f), bt = b->pose(two.world, two.it().root(), -1.0f);
    float most = 0.0f;
    std::string which;
    for (size_t i = 0; i < at.size(); ++i)
        for (int k = 0; k < 4; ++k)
            if (const float d = glm::length(at[i][k] - bt[i][k]); d > most) most = d, which = a->model->skeleton.joints[i].name;
    CHECK_MESSAGE(most <= close, which);
}

// One goes on for `seconds`. Every `every` it is saved, and a new one made from that goes on beside it.
void goesOnAlike(Pit& one, Pit& two, float seconds, float every, bool walks) {
    Walker walker;
    const Zone room{one.home.min + 3.0f, one.home.max - 3.0f};
    for (float t = 0.0f; t < seconds; t += every) {
        bool same = !one.flying(); // those rockets are gone
        const Json was = again(one.it().save());
        REQUIRE(two.loadFrom(one));
        const Json is = again(two.it().save());
        CAPTURE(one.time);
        CHECK_MESSAGE(is == was, firstDifference(was, is));
        CHECK(two.it().dead() == one.it().dead());
        CHECK(two.it().finished() == one.it().finished());
        if (one.time > 0.0f) looksAlike(one, two, 1.0e-3f); // before that it stands as it was built
        // A wheel that was still hanging on its leg is off at once.
        if (const Chassis* wheels = one.it().chassis()) same = same && wheels->lost() == two.it().chassis()->lost();
        for (float s = 0.0f; s < every; s += kDt) {
            if (walks) walker.step(one.me, room);
            two.me = one.me;
            one.step();
            two.step();
        }
        const Json then = one.it().save(), now = two.it().save();
        if (!same) continue;
        CHECK_MESSAGE(then == now, firstDifference(then, now));
        looksAlike(one, two, 1.0e-5f);
    }
}
constexpr RobotKind kAll[] = {RobotKind::Drover, RobotKind::Lark, RobotKind::Picker, RobotKind::Bulwark, RobotKind::Locker, RobotKind::Gantry,
                              RobotKind::Skua, RobotKind::Rookery, RobotKind::Lurcher, RobotKind::Mantlet,
                              RobotKind::Bailiff, RobotKind::Heron, RobotKind::Gannet, RobotKind::Urchin, RobotKind::Conger};
constexpr RobotKind kOthers[] = {RobotKind::Board, RobotKind::RackPlate, RobotKind::Dummy};
vec3 room(const Pit& p) { return vec3(p.home.centre().x, 0.0f, p.home.centre().z) + vec3(8, 0, 8); }
// Shut, nothing hurts an Urchin: it has to see you and open first.
void open(Pit& p) {
    if (p.it().kind() != RobotKind::Urchin) return;
    p.me.feet = room(p);
    REQUIRE(p.until([&] { return std::string(p.it().machine()->doing()) == "fires"; }, 40.0f));
}
} // namespace

TEST_CASE("robots: saved on their round, they go on with it") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind), two(kind);
        if (Automaton::is(kind)) one.me.feet = {-300, 0, 0}; // some of them see far
        goesOnAlike(one, two, 24.0f, 3.0f, false);
        CHECK(one.it().mood() == Mood::Working);
        CHECK(flat(one.it().position(), two.it().position()) == 0.0f);
    }
}

TEST_CASE("robots: saved in a fight, they go on with it") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind, true), two(kind, true);
        one.me.feet = room(one);
        goesOnAlike(one, two, 40.0f, 1.3f, true);
    }
}

TEST_CASE("robots: saved after every part that breaks, until they are gone") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind, true), two(kind, true);
        one.me.feet = room(one);
        one.run(2.0f);
        std::vector<std::string> names;
        for (const BodyPart& p : one.it().body().parts)
            if (p.kind == PartKind::Part) names.push_back(p.name);
        for (const std::string& name : names) {
            if (one.it().dead()) break;
            CAPTURE(name);
            one.hit(one.it(), name.c_str(), 1000.0f);
            if (Automaton::is(kind)) one.step(); // it flinches at once, but shows it with its next step
            goesOnAlike(one, two, 0.8f, 0.4f, true);
        }
        while (!one.it().dead()) one.hit(one.it(), one.it().body().parts[0].name.c_str(), 1000.0f, 1.0f);
        goesOnAlike(one, two, 8.0f, 0.45f, true);
        CHECK(one.it().finished());
        CHECK(two.it().finished());
    }
}

TEST_CASE("robots: the firing lane's boards and plates come back too") {
    for (const RobotKind kind : kOthers) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind), two(kind);
        goesOnAlike(one, two, 1.0f, 0.5f, false);
        one.hit(one.it(), one.it().body().parts[0].name.c_str(), 1000.0f);
        goesOnAlike(one, two, 4.0f, 0.3f, false);
    }
}

TEST_CASE("robots: what was shot off is not there to be hit afterwards") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind), two(kind);
        const int whole = two.bodies();
        one.run(0.5f);
        open(one);
        for (const BodyPart& p : std::vector<BodyPart>(one.it().body().parts))
            if (p.kind == PartKind::Part && !one.it().dead()) one.hit(one.it(), p.name.c_str(), 1000.0f);
        one.run(3.0f); // until nothing hangs any more
        REQUIRE(two.loadFrom(one));
        CHECK(two.bodies() < whole);
        CHECK(two.bodies() == one.bodies());
        CHECK(two.debris() == 0);
        // Nor are they thrown off again.
        two.run(2.0f);
        CHECK((two.it().dead() || two.debris() == 0));
        for (size_t i = 0; i < one.it().body().parts.size(); ++i) CHECK(two.it().body().parts[i].broken == one.it().body().parts[i].broken);
    }
}

TEST_CASE("robots: a wreck lies where it lay, and stays there") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind, true), two(kind, true);
        one.run(1.0f);
        open(one);
        while (!one.it().dead()) one.hit(one.it(), one.it().body().parts[0].name.c_str(), 1000.0f, 1.0f);
        REQUIRE(one.until([&] { return one.it().finished(); }, 12.0f));
        REQUIRE(two.loadFrom(one));
        CHECK(two.it().dead());
        CHECK(two.it().finished());
        const vec3 at = two.it().position();
        CHECK(at == one.it().position());
        two.me.feet = at + vec3(4, 0, 0);
        two.run(5.0f);
        CHECK(two.it().position() == at);
        CHECK(two.it().finishedFor() > 4.9f);
        CHECK(two.rng == one.rng); // it does nothing at all
    }
}

TEST_CASE("robots: saved before their first step") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind), two(kind);
        goesOnAlike(one, two, 1.0f, 1.0f, false);
    }
}

TEST_CASE("robots: a Locker's marks come back with it, and its salvo ends") {
    Pit one(RobotKind::Locker), two(RobotKind::Locker);
    one.me.feet = one.start + vec3(0, 0, one.start.z < one.home.centre().z ? 22.0f : -22.0f);
    const auto marked = [](const Pit& p) {
        std::vector<int> numbers;
        for (const Rocket& r : p.rockets.all())
            if (r.state == Rocket::State::Marked) numbers.push_back(r.number);
        std::sort(numbers.begin(), numbers.end());
        return numbers;
    };
    using Stage = Locker::Stage;
    REQUIRE(one.until([&] { return one.it().locker()->stage() == Stage::Warn && one.it().locker()->stageTime() > 0.4f; }, 40.0f));
    REQUIRE(two.loadFrom(one));
    CHECK(marked(two).size() == 9);
    CHECK(marked(two) == marked(one));
    REQUIRE(one.until([&] { return one.it().locker()->stage() == Stage::Sweep && marked(one).size() < 6; }, 10.0f));
    REQUIRE(two.loadFrom(one));
    CHECK(marked(two) == marked(one)); // the others are on their way, and lost
    for (const Rocket& r : two.rockets.all())
        for (const Rocket& s : one.rockets.all())
            if (r.number == s.number && s.state == Rocket::State::Marked) {
                CHECK(glm::length(r.mark() - s.mark()) < 0.02f);
                CHECK(r.due - r.age == doctest::Approx(s.due - s.age).epsilon(0.02));
            }
    // It does not wait for the ones that are gone.
    CHECK(two.until([&] { return two.it().locker()->stage() == Stage::Reload; }, 20.0f));
    CHECK(two.until([&] { return two.it().locker()->stage() == Stage::Ready; }, 30.0f));
    CHECK(marked(two).empty());
}

TEST_CASE("robots: a Gantry goes on from the middle of its ring, its beam, its knees and its fall") {
    using Stage = Gantry::Stage;
    const auto marked = [](const Pit& p) { return std::count_if(p.rockets.all().begin(), p.rockets.all().end(), [](const Rocket& r) { return r.state == Rocket::State::Marked; }); };
    for (int stage = 0; stage < 4; ++stage) {
        CAPTURE(stage);
        Pit one(RobotKind::Gantry), two(RobotKind::Gantry);
        const Gantry &a = *one.it().gantry();
        one.me.feet = one.it().position() + vec3(3.0f, 0, 1.0f);
        const auto comes = [&](Stage s, float time) { return one.until([&] { return a.stage() == s && a.stageTime() > time; }, 40.0f); };
        if (stage == 0) REQUIRE(comes(Stage::Ring, 0.1f)); // all of them still in their tubes
        if (stage == 1) REQUIRE(comes(Stage::Beam, 1.0f));
        if (stage == 2) {
            one.hit(one.it(), "part_leg_RL", 1000.0f);
            REQUIRE(comes(Stage::Kneels, 3.0f));
        }
        if (stage == 3) {
            one.hit(one.it(), "body", 2000.0f);
            one.run(0.7f);
            REQUIRE(one.it().dead());
            REQUIRE_FALSE(one.it().finished());
        }
        REQUIRE(two.loadFrom(one));
        two.me = one.me;
        two.past = one.past;
        const Gantry& b = *two.it().gantry();
        CHECK(b.stage() == a.stage());
        CHECK(b.stageTime() == doctest::Approx(a.stageTime()));
        CHECK(marked(one) == (stage == 0 ? 18 : 0));
        CHECK(marked(two) == marked(one));
        one.hurt = two.hurt = 0.0f;
        const float from = one.it().position().y;
        for (int i = 0; i < 40; ++i) {
            one.run(0.1f), two.run(0.1f);
            CHECK(b.stage() == a.stage());
            CHECK(b.lowered() == doctest::Approx(a.lowered()).epsilon(0.001));
            CHECK(glm::length(b.ring() - a.ring()) < 0.02f);
            CHECK(glm::length(two.it().position() - one.it().position()) < 0.02f);
            CHECK(two.hurt == doctest::Approx(one.hurt));
        }
        CHECK(one.it().position().y == from);
        if (stage < 2) CHECK(one.hurt >= 100.0f); // it went on burning
        CHECK(one.it().finished() == (stage == 3));
        CHECK(two.it().finished() == (stage == 3));
    }
}

// --- Damaged saves --------------------------------------------------------------------------

namespace {
// Every place in it that holds something, one after the other.
void eachPlace(Json& j, const std::function<void(Json&)>& visit) {
    if (j.is_object()) for (auto& [key, value] : j.items()) eachPlace(value, visit);
    else if (j.is_array()) for (Json& value : j) eachPlace(value, visit);
    visit(j);
}
std::string anotherKind(RobotKind k) { return robotName(k == RobotKind::Lark ? RobotKind::Drover : RobotKind::Lark); }
} // namespace

TEST_CASE("robots: a damaged save is refused, and the robot left as it is") {
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind), two(kind);
        one.me.feet = room(one);
        one.run(6.0f);
        one.hit(one.it(), one.it().body().parts[1].name.c_str(), 1000.0f);
        one.run(1.0f);
        const Json good = one.it().save(), before = two.it().save();
        const int shapes = two.bodies();
        const auto refused = [&](const Json& bad) { return !two.it().load(two.ctx, bad) && two.it().save() == before && two.bodies() == shapes; };

        for (const Json& bad : {Json(), Json(3), Json("drover"), Json::array(), Json::object(), Json::array({good})}) CHECK(refused(bad));
        // Anything of the wrong sort, wherever it is.
        Json j = good;
        const std::vector<Json> wrong{Json(), Json("x"), Json::object(), Json(1.0e300), Json(std::numeric_limits<double>::quiet_NaN()), Json(std::numeric_limits<double>::infinity()),
                                      Json(std::numeric_limits<i64>::max()), Json(std::numeric_limits<u64>::max())};
        int accepted = 0;
        std::string which;
        eachPlace(j, [&](Json& at) {
            const Json was = at;
            for (const Json& w : wrong) {
                at = w;
                if (!refused(j)) ++accepted, which += " " + was.dump().substr(0, 40) + " -> " + w.dump();
            }
            at = was;
        });
        CHECK_MESSAGE(accepted == 0, which);
        // Anything missing, but for what came after the first saves.
        const auto later = [](const std::string& key) {
            static const std::set<std::string> keys{"headUp", "headYaw", "look", "raised", "held", "yields", "aside", "wants", "shoves", "blocked", "stuckAt", "began", "youWent", "looksAt", "stops",
                                                    "searched", "wary", "ducks", "sinceHit", "after", "hunts", "about", "shut", "search", "partShot"};
            return keys.count(key) > 0;
        };
        for (const auto& [key, value] : good.items()) {
            j = good;
            j.erase(key);
            if (!later(key)) CHECK_MESSAGE(refused(j), key);
            for (const auto& inner : value.items()) {
                if (!value.is_object()) break;
                j = good;
                j[key].erase(inner.key());
                if (!later(inner.key())) CHECK_MESSAGE(refused(j), (key + "/" + inner.key()));
            }
        }
        j = good, j["kind"] = anotherKind(kind);
        CHECK(refused(j));
        j = good, j["parts"].erase(0);
        CHECK(refused(j));
        j = good, j["parts"].push_back(j["parts"][0]);
        CHECK(refused(j));
        j = good, j["parts"][1]["name"] = "a_part_it_never_had";
        CHECK(refused(j));
        j = good, j["mood"] = 17;
        CHECK(refused(j));
        j = good, j["leg"] = 1000;
        CHECK(refused(j));
        j = good, j["dead"] = false, j["finished"] = true;
        CHECK(refused(j));
        j = good, j["dead"] = false, j["core"] = 0.0f;
        CHECK(refused(j));
        if (good.contains("chassis")) {
            j = good, j["chassis"]["legs"].erase(0);
            CHECK(refused(j));
        }
        // An older one, without those.
        Pit three(kind);
        j = good, j.erase("headUp"), j.erase("headYaw");
        if (j.contains("gantry")) j["gantry"].erase("look");
        if (j.contains("locker")) j["locker"].erase("raised");
        CHECK(three.it().load(three.ctx, j));
        // And the good one is taken all the same.
        CHECK(two.it().load(two.ctx, good));
        CHECK(two.it().save() == good);
    }
}

TEST_CASE("robots: numbers that are only odd don't hang or crash it") {
    std::mt19937 dice(11);
    const auto random = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(dice); };
    for (const RobotKind kind : kAll) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind), two(kind);
        one.me.feet = room(one);
        one.run(8.0f);
        const Json good = one.it().save();
        int taken = 0;
        for (int i = 0; i < 60; ++i) {
            Json j = good;
            eachPlace(j, [&](Json& at) {
                if (at.is_number_float() && random(0, 1) < 0.08f) at = random(0, 1) < 0.5f ? at.get<float>() * random(-3.0f, 3.0f) : random(0, 1) < 0.5f ? random(-1.0e6f, 1.0e6f) : random(-1, 1);
                else if (at.is_boolean() && random(0, 1) < 0.05f) at = !at.get<bool>();
                else if (at.is_number_integer() && random(0, 1) < 0.05f) at = static_cast<int>(random(0, 5));
            });
            two.build();
            if (!two.it().load(two.ctx, j)) continue;
            ++taken;
            // What does not go together has been put right, once and for all.
            const Json is = two.it().save();
            two.build();
            REQUIRE(two.it().load(two.ctx, is));
            CHECK(two.it().save() == is);
            two.me.feet = room(two);
            two.run(0.5f);
            const vec3 p = two.it().position();
            CHECK((std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)));
        }
        CHECK(taken > 0);
    }
}

// --- What they hear -------------------------------------------------------------------------

TEST_CASE("hearing: saved with everything that still sounds") {
    Fight f;
    Hearing hearing(f.tuning.hearing), other(f.tuning.hearing);
    hearing.setRules(true), other.setRules(true);
    f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    f.add(RobotKind::Drover, {-44, 0, -5}, 0.0f, f.yard.pen, f.yard.penRoute);
    const auto awake = [](const Robot&) { return true; };
    CHECK(other.load(again(hearing.save())));
    const int bell = hearing.start(wl::Sound::DecoyBell, {-30, 0, -13}, 5.0f);
    hearing.broke({-25, 0, -10});
    for (int i = 0; i < 200; ++i) {
        if (i % 20 == 0) hearing.make(wl::Sound::Gunfire, {-27, 0, -18}, 180.0f);
        hearing.step(f.ctx, f.robots, awake, kDt);
    }
    hearing.make(wl::Sound::Body, {1, 0, 2}, 18.0f); // not heard yet
    const Json j = again(hearing.save());
    REQUIRE(other.load(j));
    CHECK(other.save() == j);
    CHECK(other.sounding(bell));
    CHECK(other.errands().size() == hearing.errands().size());
    for (int i = 0; i < 300; ++i) {
        hearing.step(f.ctx, f.robots, awake, kDt);
        other.step(f.ctx, f.robots, awake, kDt);
        CHECK(other.loudest() == hearing.loudest());
    }
    CHECK(other.save() == hearing.save());
    CHECK_FALSE(other.sounding(bell));

    Json bad = j;
    const Json before = other.save();
    int accepted = 0;
    eachPlace(bad, [&](Json& at) {
        const Json was = at;
        for (const Json& w : {Json(), Json("x"), Json(1.0e300), Json(std::numeric_limits<double>::quiet_NaN())}) {
            at = w;
            accepted += other.load(bad) || other.save() != before;
        }
        at = was;
    });
    CHECK(accepted == 0);
}

TEST_CASE("robots: tripped over a line, saved where they lie, they get up at the same time and rest as long") {
    for (const RobotKind kind : {RobotKind::Drover, RobotKind::Picker}) {
        CAPTURE(std::string(robotName(kind)));
        Pit one(kind, true), two(kind, true);
        one.run(2.0f);
        CHECK_FALSE(one.it().save().contains("lies")); // only while it lasts
        CHECK_FALSE(one.it().save().contains("tripRest"));
        one.it().trip(one.ctx, 3.0f, 8.0f);
        one.run(0.5f);
        REQUIRE(one.it().lies());
        goesOnAlike(one, two, 14.0f, 0.9f, false);
        CHECK_FALSE(one.it().lies());
        CHECK(one.it().tripsAgain());
        CHECK(two.it().tripsAgain());
    }
    Pit one(RobotKind::Drover), two(RobotKind::Drover);
    one.run(1.0f);
    one.it().trip(one.ctx, 3.0f, 8.0f);
    const Json good = again(one.it().save());
    REQUIRE(good.contains("lies"));
    for (const Json& wrong : {Json("?"), Json(-1.0f), Json(1.0e6f)}) {
        Json bad = good;
        bad["lies"] = wrong;
        two.build();
        CHECK_FALSE(two.it().load(two.ctx, bad));
    }
}
