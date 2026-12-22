// The bell, the pot and the limpet charge: hands, flight, how long they work; and all of it through the whole game.
#include "Fight.h"
#include "Sim.h"

using namespace wl;

namespace {
using E = GadgetEvent;
const vec3 kNorth{0, 0, -1}, kEastWay{1, 0, 0};

// Hands that can be put anywhere in the yard, with what happened written down.
struct Bench : YardWorld {
    Gadgets gadgets{world, physics, tuning.gadgets};
    GadgetInput press;
    Hands hands;
    struct Line { float time; GadgetEvent event; };
    std::vector<Line> log;
    float time = 0.0f;
    std::function<float(const vec3&)> water = [this](const vec3& p) { return yard.tank.contains(p) ? Yard::kWater : -1.0e9f; };

    Bench() { stand({-20, 0, -35}, kEastWay); }
    void stand(const vec3& feet, const vec3& forward) {
        hands.chest = feet + vec3(0, 1.17f, 0);
        hands.grip = hands.eye = feet + vec3(0, 1.42f, 0);
        hands.forward = glm::normalize(forward);
    }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            time += kDt;
            for (const GadgetEvent& e : gadgets.step(press, hands, water, kDt)) log.push_back({time, e});
            press.select = -1;
            press.cycle = press.cancel = false;
            physics.step(kDt);
        }
    }
    void run(float seconds) { step(static_cast<int>(std::lround(seconds / kDt))); }
    void take(Gadget g) { press.select = static_cast<int>(g); }
    void use(Gadget g) { // a tap
        take(g);
        press.held = true;
        step();
        press.held = false;
        step();
    }
    int count(E::What w) const {
        return static_cast<int>(std::count_if(log.begin(), log.end(), [&](const Line& l) { return l.event.what == w; }));
    }
    const Line& first(E::What w) const {
        for (const Line& l : log)
            if (l.event.what == w) return l;
        FAIL("no such event: " << w);
        return log.front();
    }
    int left(Gadget g) const { return gadgets.count(g); }
};
} // namespace

// --- Hands -----------------------------------------------------------------------------------

TEST_CASE("gadgets: hold to aim, let go to throw") {
    Bench b;
    CHECK(b.gadgets.chosen() == Gadget::DecoyBell);
    CHECK(b.left(Gadget::DecoyBell) == 2);
    b.press.held = true;
    b.step(30);
    CHECK(b.gadgets.aiming());
    CHECK(b.gadgets.busy());
    CHECK(b.log.empty());
    CHECK(b.left(Gadget::DecoyBell) == 2);
    b.press.held = false;
    b.step();
    CHECK_FALSE(b.gadgets.aiming());
    CHECK(b.count(E::Thrown) == 1);
    CHECK(b.left(Gadget::DecoyBell) == 1);
    REQUIRE(b.gadgets.things().size() == 1);
    CHECK(b.gadgets.things()[0].kind == Gadget::DecoyBell);
    CHECK(b.gadgets.things()[0].position == b.hands.grip);
    int busy = 0;
    while (b.gadgets.busy() && busy < 100) b.step(), ++busy;
    CHECK(static_cast<float>(busy) * kDt == doctest::Approx(b.tuning.gadgets.handTime).epsilon(0.06));
    b.run(1.0f);
    CHECK(b.count(E::Thrown) == 1);
}

TEST_CASE("gadgets: a tap of one step throws, a press while the hands are busy waits for them") {
    Bench b;
    b.use(Gadget::FogPot);
    CHECK(b.count(E::Thrown) == 1);
    CHECK(b.left(Gadget::FogPot) == 1);
    b.press.held = true;
    b.step();
    CHECK_FALSE(b.gadgets.aiming());
    b.run(0.5f);
    CHECK(b.gadgets.aiming());
    b.press.held = false;
    b.step();
    CHECK(b.count(E::Thrown) == 2);
    CHECK(b.left(Gadget::FogPot) == 0);
}

TEST_CASE("gadgets: with none left it says so once a press") {
    Bench b;
    b.tuning.gadgets.bells = 0;
    b.gadgets.reset();
    b.press.held = true;
    b.step(40);
    CHECK_FALSE(b.gadgets.busy());
    CHECK(b.count(E::None) == 1);
    CHECK(b.first(E::None).event.thing.kind == Gadget::DecoyBell);
    b.press.held = false;
    b.step(5);
    CHECK(b.count(E::None) == 1);
    b.press.held = true;
    b.step(5);
    CHECK(b.count(E::None) == 2);
    CHECK(b.count(E::Thrown) == 0);
}

TEST_CASE("gadgets: it is put away, not used, by cancel and by hands that are needed elsewhere") {
    Bench b;
    SUBCASE("cancel") {
        b.press.held = true;
        b.step(5);
        b.press.cancel = true;
        b.step();
    }
    SUBCASE("a roll") {
        b.press.held = true;
        b.step(5);
        b.hands.free = false;
        b.step(10);
        b.hands.free = true;
    }
    SUBCASE("pressed in the middle of a roll") {
        b.hands.free = false;
        b.press.held = true;
        b.step(10);
        b.hands.free = true;
    }
    b.step(30); // still held
    CHECK_FALSE(b.gadgets.busy());
    b.press.held = false;
    b.step(5);
    CHECK(b.log.empty());
    CHECK(b.left(Gadget::DecoyBell) == 2);
    b.press.held = true;
    b.step(2);
    CHECK(b.gadgets.aiming());
    // Let go in the same step as the cancel: not thrown either.
    b.press.held = false;
    b.press.cancel = true;
    b.step();
    CHECK(b.log.empty());
    b.press.held = true;
    b.step();
    CHECK(b.gadgets.aiming());
}

TEST_CASE("gadgets: choosing another while aiming changes what is in the hand") {
    Bench b;
    b.press.held = true;
    b.step(5);
    b.take(Gadget::FogPot);
    b.step(5);
    CHECK(b.gadgets.aiming());
    CHECK(b.gadgets.chosen() == Gadget::FogPot);
    b.press.held = false;
    b.step();
    CHECK(b.left(Gadget::DecoyBell) == 2);
    CHECK(b.left(Gadget::FogPot) == 1);
    CHECK(b.first(E::Thrown).event.thing.kind == Gadget::FogPot);
    for (const Gadget next : {Gadget::LimpetCharge, Gadget::DecoyBell, Gadget::FogPot}) {
        b.press.cycle = true;
        b.step();
        CHECK(b.gadgets.chosen() == next);
    }
}

TEST_CASE("gadgets: what you carry") {
    Bench b;
    CHECK(b.gadgets.give(Gadget::LimpetCharge));
    CHECK(b.left(Gadget::LimpetCharge) == 3);
    CHECK_FALSE(b.gadgets.give(Gadget::LimpetCharge));
    CHECK(b.gadgets.give(Gadget::FogPot, 5));
    CHECK(b.left(Gadget::FogPot) == 3); // no more than you can carry
    b.use(Gadget::DecoyBell);
    b.press.held = true;
    b.run(0.5f);
    CHECK(b.gadgets.aiming());
    b.tuning.gadgets.limpets = 9;
    b.gadgets.reset();
    CHECK(b.gadgets.things().empty());
    CHECK_FALSE(b.gadgets.busy());
    CHECK(b.left(Gadget::DecoyBell) == 2);
    CHECK(b.left(Gadget::FogPot) == 2);
    CHECK(b.left(Gadget::LimpetCharge) == 3);
    b.step(5); // the key held from before is not a new press
    CHECK_FALSE(b.gadgets.aiming());
}

// --- Flight ------------------------------------------------------------------------------------

TEST_CASE("gadgets: the line you see while aiming is the way it flies") {
    Bench b;
    b.tuning.gadgets.bells = b.tuning.gadgets.most = 20;
    b.gadgets.reset();
    struct Row { vec3 feet, forward, velocity; };
    for (const Row& r : {Row{{-20, 0, -35}, kEastWay, vec3(0)}, Row{{-20, 0, -35}, {1, 0.8f, 0.1f}, vec3(3, 0, 1)}, Row{{-20, 0, -35}, {0.4f, 0.1f, 1}, vec3(0, 2, -4)},
                         Row{{-20, 0, -35}, {1, -1, 0}, vec3(0)}, Row{{51, 8, 36}, {0, 0.2f, -1}, vec3(0)}, Row{{26, 0, 20}, {1, 0, 0}, vec3(0)}}) {
        b.stand(r.feet, r.forward);
        b.hands.velocity = r.velocity;
        b.log.clear();
        b.press.held = true;
        b.run(0.5f);
        REQUIRE(b.gadgets.aiming());
        const std::vector<vec3> path = b.gadgets.path(b.hands, b.water);
        REQUIRE(path.size() > 5);
        b.press.held = false;
        b.step();
        const int id = b.gadgets.things().back().id;
        CHECK(glm::length(b.gadgets.things().back().position - path[0]) < 1.0e-4f);
        float worst = 0.0f;
        for (size_t i = 1; i < path.size(); ++i) {
            b.step();
            for (const GadgetThing& t : b.gadgets.things())
                if (t.id == id) worst = std::max(worst, glm::length(t.position - path[i]));
        }
        CHECK(worst < 0.03f);
        int touches = 0; // where the line ends
        for (const auto& l : b.log) touches += l.event.thing.id == id && (l.event.what == E::Bounced || l.event.what == E::Landed);
        CHECK(touches == 1);
    }
    b.take(Gadget::LimpetCharge);
    b.step();
    CHECK(b.gadgets.path(b.hands, b.water).empty());
}

TEST_CASE("gadgets: a throw goes a little above where you look and takes some of your speed along") {
    Bench b;
    const auto speed = [&] {
        b.gadgets.reset();
        b.use(Gadget::DecoyBell);
        return b.first(E::Thrown).event.thing.velocity;
    };
    const float lift = math::radians(b.tuning.gadgets.throwLift);
    vec3 v = speed();
    CHECK(glm::length(v) == doctest::Approx(16.0f));
    CHECK(std::atan2(v.y, v.x) == doctest::Approx(lift));
    b.log.clear();
    b.hands.velocity = {4, 3, 0}; // running, and falling or jumping makes no difference
    v = speed();
    CHECK(v.x == doctest::Approx(16.0f * std::cos(lift) + 4.0f * b.tuning.gadgets.throwCarry));
    CHECK(v.y == doctest::Approx(16.0f * std::sin(lift)));
    b.log.clear();
    b.hands.velocity = vec3(0.0f);
    b.hands.forward = glm::normalize(vec3(0.05f, 1, 0)); // not over the back of your head
    v = speed();
    CHECK(v.x >= -1.0e-3f);
    CHECK(v.y == doctest::Approx(16.0f).epsilon(0.001));
}

TEST_CASE("gadgets: whatever way it is thrown, it comes to rest outside of everything solid") {
    Bench b;
    b.tuning.gadgets.bells = b.tuning.gadgets.most = 1000;
    b.tuning.gadgets.handTime = 0.0f;
    // Narrow places, corners, cover, ramps, the ruin, the tank's edge, the tower.
    const vec3 stands[] = {{-51.4f, 0, 1.4f}, {-32, 0, -10}, {-13, 0, 17}, {39, 0, -12}, {53, 0, -29}, {24, 0, 24}, {30, 0, 29.5f}, {50, 8, 36}, {8, 2.2f, 29}, {-22.6f, 0, -12}};
    int thrown = 0, inside = 0, tunnelled = 0, restless = 0, noisy = 0, landed = 0, lost = 0;
    float longest = 0.0f;
    for (const vec3& at : stands) {
        b.gadgets.reset();
        b.log.clear();
        std::vector<int> ids;
        for (int i = 0; i < 24; ++i) {
            const float yaw = math::kTau * static_cast<float>(i) / 24.0f, pitch = -1.0f + 0.45f * static_cast<float>(i % 5);
            b.stand(at, lookDirection(yaw, pitch));
            b.use(Gadget::DecoyBell);
            ++thrown;
        }
        std::unordered_map<int, vec3> last;
        for (int s = 0; s < 60 * 9; ++s) {
            for (const GadgetThing& t : b.gadgets.things()) last[t.id] = t.position;
            b.step();
            for (const GadgetThing& t : b.gadgets.things()) {
                const auto was = last.find(t.id);
                if (was != last.end() && glm::length(t.position - was->second) > 1.0e-3f) {
                    const vec3 d = t.position - was->second;
                    const float length = glm::length(d);
                    const RayHit wall = b.physics.raycast(Ray{was->second, d / length}, length, kLayerWorld);
                    tunnelled += static_cast<bool>(wall);
                }
                if (!t.flying && s % 30 == 0) inside += !b.physics.overlapSphere(t.position, 0.05f, kLayerWorld, false).empty() && t.position.y > Yard::kWater + 0.01f;
                if (t.flying && t.touched >= 0.0f && t.air - t.touched > 4.5f) ++restless;
                if (t.flying && t.touched >= 0.0f) longest = std::max(longest, t.air - t.touched);
                noisy += t.bounces > 4;
            }
        }
        // From the tower and beside the outer wall some go over it: that is the only way to lose one.
        for (const auto& [id, at_last] : last)
            if (at_last.y < -5.0f) {
                ++lost;
                CHECK((std::abs(at_last.x) > 60.0f || std::abs(at_last.z) > 40.0f));
            }
        landed += b.count(E::Landed);
    }
    MESSAGE(thrown << " throws; the longest rolled " << longest << " s after its first touch; " << lost << " went over the outer wall");
    CHECK(landed + lost == thrown);
    CHECK(inside == 0);
    CHECK(tunnelled == 0);
    CHECK(restless == 0);
    CHECK(noisy == 0);
}

TEST_CASE("gadgets: with the hand through a wall it leaves from your side of it") {
    Bench b;
    b.stand({-24.5f, 0, 0.0f}, kNorth);
    b.hands.chest = {-22.35f, 1.17f, -5.5f}; // the pen's wall is from -22 to -21.6
    b.hands.grip = {-21.5f, 1.42f, -5.5f};
    b.hands.forward = kEastWay;
    const auto path = b.gadgets.path(b.hands, b.water);
    for (const vec3& p : path) CHECK(p.x < -22.0f);
    b.use(Gadget::DecoyBell);
    CHECK(b.first(E::Thrown).event.thing.position.x < -22.0f);
    b.run(5.0f);
    REQUIRE(b.count(E::Landed) == 1);
    CHECK(b.first(E::Landed).event.thing.position.x < -22.0f);
}

TEST_CASE("gadgets: it floats") {
    Bench b;
    for (const vec3& feet : {vec3(26, 0, 20), vec3(43, -1.25f, 14)}) {
        b.gadgets.reset();
        b.log.clear();
        b.stand(feet, {1, -0.1f, 0});
        b.hands.grip.y = std::max(b.hands.grip.y, 0.3f);
        b.hands.chest.y = std::max(b.hands.chest.y, 0.3f);
        b.use(Gadget::FogPot);
        b.run(3.0f);
        REQUIRE(b.count(E::Landed) == 1);
        CHECK(b.count(E::Bounced) == 0);
        const GadgetThing& t = b.gadgets.things().at(0);
        CHECK(t.position.y == doctest::Approx(Yard::kWater));
        CHECK(b.yard.tank.contains(t.position));
        CHECK_FALSE(t.flying);
        CHECK(b.first(E::Fog).time == b.first(E::Landed).time);
    }
}

TEST_CASE("gadgets: over the outer wall it is lost, and forgotten") {
    Bench b;
    b.stand({-40, 0, 38}, {0, 1.6f, 1});
    b.use(Gadget::DecoyBell);
    b.run(6.0f);
    CHECK(b.gadgets.things().empty());
    CHECK(b.count(E::Landed) == 0);
}

TEST_CASE("gadgets: it falls on when what it lies on is gone") {
    Bench b;
    const Entity shelf = b.world.create(Transform{{-17, 1.0f, -35}});
    b.world.add<RigidBody>(shelf, RigidBody::fixed(kLayerWorld));
    b.world.add<CollisionShape>(shelf, CollisionShape::box({1.5f, 0.05f, 1.5f}));
    b.stand({-18.2f, 0.6f, -35}, {0.3f, -1, 0});
    b.tuning.gadgets.throwSpeed = 3.0f;
    b.use(Gadget::DecoyBell);
    b.run(2.0f);
    REQUIRE(b.gadgets.things().size() == 1);
    CHECK(b.gadgets.things()[0].position.y == doctest::Approx(1.05f + GadgetThing::kRadius).epsilon(0.01));
    b.world.destroy(shelf);
    b.world.flushDestroyed();
    b.run(2.0f);
    CHECK(b.gadgets.things()[0].position.y == doctest::Approx(GadgetThing::kRadius).epsilon(0.1));
    CHECK_FALSE(b.gadgets.things()[0].flying);
    CHECK(b.count(E::Landed) == 1);
    CHECK(b.count(E::BellStarts) == 1);
}

TEST_CASE("gadgets: it does not stay on a machine") {
    Bench b;
    const Entity roof = b.world.create(Transform{{-20, 1.2f, -35}, quat(1, 0, 0, 0), {1.8f, 0.4f, 2.6f}}); // about a Drover's
    RigidBody rb = RigidBody::kinematic();
    rb.layer = kLayerRobotPart;
    b.world.add<RigidBody>(roof, rb);
    b.world.add<CollisionShape>(roof, CollisionShape::box(vec3(0.5f)));
    b.world.add<HitShape>(roof, HitShape{1, 0});
    b.tuning.gadgets.throwSpeed = 1.0f;
    b.stand({-20, 1.0f, -35}, {0, -1, 0});
    b.use(Gadget::DecoyBell);
    b.run(0.6f);
    CHECK(b.gadgets.things().at(0).touched > 0.0f);
    CHECK(b.gadgets.things().at(0).position.y > 1.4f);
    b.run(3.0f);
    const GadgetThing& t = b.gadgets.things().at(0);
    CHECK_FALSE(t.flying);
    CHECK(t.position.y == doctest::Approx(GadgetThing::kRadius).epsilon(0.1));
    CHECK(b.first(E::Landed).event.thing.position.y < 0.1f);
}

// --- How long they work ---------------------------------------------------------------------

TEST_CASE("gadgets: the bell rings every half second for 12 s and is gone a second later") {
    Bench b;
    b.use(Gadget::DecoyBell);
    b.run(18.0f);
    const float starts = b.first(E::BellStarts).time;
    const float touched = std::min(b.first(E::Landed).time, b.first(E::Bounced).time);
    CHECK(starts <= std::max(touched + 1.0f + 2 * kDt, 0.0f));
    CHECK(starts <= b.first(E::Landed).time + kDt);
    CHECK(b.first(E::BellStroke).time == starts);
    CHECK(b.count(E::BellStarts) == 1);
    CHECK(b.count(E::BellStroke) == 24);
    float before = -1.0f;
    for (const auto& l : b.log) {
        if (l.event.what != E::BellStroke) continue;
        if (before >= 0.0f) CHECK(l.time - before == doctest::Approx(0.5f).epsilon(0.05));
        before = l.time;
    }
    CHECK(b.first(E::BellEnds).time - starts == doctest::Approx(12.0f).epsilon(0.003));
    CHECK(b.gadgets.things().empty());
    Bench c;
    c.use(Gadget::DecoyBell);
    c.run(c.time >= 0.0f ? b.first(E::BellEnds).time + 0.9f - c.time : 0.0f);
    CHECK(c.gadgets.things().size() == 1);
    c.run(0.2f);
    CHECK(c.gadgets.things().empty());
}

TEST_CASE("gadgets: a pot that keeps rolling smokes a second after it first touched something") {
    Bench b;
    b.stand({-40, 0, -35}, {1, 0.7f, 0});
    b.tuning.gadgets.throwSpeed = 20.0f;
    b.tuning.gadgets.throwBounce = 0.8f; // rubber: it is still in the air then
    b.use(Gadget::FogPot);
    b.run(8.0f);
    CHECK(b.first(E::Fog).time - b.first(E::Bounced).time == doctest::Approx(1.0f).epsilon(0.03));
    CHECK(b.first(E::Landed).time > b.first(E::Fog).time + 0.1f);
    CHECK(b.count(E::Fog) == 1);
    CHECK(b.gadgets.things().size() == 1);
    b.run(b.first(E::Fog).time + 14.9f - b.time);
    CHECK(b.gadgets.things().size() == 1);
    b.run(0.2f);
    CHECK(b.gadgets.things().empty());
}

// --- The limpet ---------------------------------------------------------------------------------

TEST_CASE("gadgets: a limpet needs something within reach and nothing in between") {
    Bench b;
    b.take(Gadget::LimpetCharge);
    b.stand({-20, 0, -38.5f}, kNorth); // 1.5 m from the lane's wall
    b.step();
    const Gadgets::Spot s = b.gadgets.spot(b.hands);
    REQUIRE(s.found);
    CHECK(s.at.z == doctest::Approx(-40.0f));
    CHECK(s.normal.z == doctest::Approx(1.0f));
    CHECK(s.robot == -1);
    b.stand({-20, 0, -37.9f}, kNorth); // 2.1 m
    CHECK_FALSE(b.gadgets.spot(b.hands).found);
    b.use(Gadget::LimpetCharge);
    CHECK(b.count(E::OutOfReach) == 1);
    CHECK(b.left(Gadget::LimpetCharge) == 2);
    CHECK(b.gadgets.things().empty());
    CHECK_FALSE(b.gadgets.busy());
    // The eye looks past an edge that is between your chest and the spot.
    b.hands.chest = {-20, 1.17f, -38.5f};
    b.hands.eye = {-19.5f, 1.4f, -38.5f};
    b.hands.forward = glm::normalize(vec3(-19.8f, 1.3f, -40) - b.hands.eye);
    CHECK(b.gadgets.spot(b.hands).found);
    const Entity post = b.world.create(Transform{{-20, 1.2f, -39.2f}});
    b.world.add<RigidBody>(post, RigidBody::fixed(kLayerWorld));
    b.world.add<CollisionShape>(post, CollisionShape::box({0.3f, 1.2f, 0.05f}));
    CHECK_FALSE(b.gadgets.spot(b.hands).found);
}

TEST_CASE("gadgets: a limpet ticks faster and faster, and goes off after 2 s") {
    Bench b;
    b.stand({-20, 0, -38.5f}, kNorth);
    b.use(Gadget::LimpetCharge);
    REQUIRE(b.count(E::Placed) == 1);
    CHECK(b.left(Gadget::LimpetCharge) == 1);
    const float placed = b.first(E::Placed).time;
    CHECK(b.gadgets.busy());
    b.run(3.0f);
    std::vector<float> ticks;
    for (const auto& l : b.log)
        if (l.event.what == E::Tick) ticks.push_back(l.time - placed);
    REQUIRE(ticks.size() == 6);
    CHECK(ticks[0] == 0.0f);
    for (size_t i = 2; i < ticks.size(); ++i) CHECK(ticks[i] - ticks[i - 1] < ticks[i - 1] - ticks[i - 2] + 0.02f);
    CHECK(ticks[5] < 2.0f);
    REQUIRE(b.count(E::Blast) == 1);
    const auto& blast = b.first(E::Blast);
    CHECK(blast.time - placed == doctest::Approx(2.0f).epsilon(0.01));
    CHECK(blast.event.thing.position.z == doctest::Approx(-40.0f));
    CHECK(blast.event.thing.normal.z == doctest::Approx(1.0f));
    CHECK(blast.event.thing.robot == -1);
    CHECK(b.gadgets.things().empty());
}

TEST_CASE("gadgets: a limpet goes along with what it sticks to, however that is stretched") {
    Bench b;
    const Transform was{{-20, 1.2f, -37}, glm::angleAxis(0.6f, glm::normalize(vec3(1, 2, 0.5f))), {2.0f, 0.4f, 0.9f}};
    const Entity base = b.world.create(Transform{{0, 0, 0}});
    const Entity e = b.world.create(was);
    b.world.setParent(e, base);
    RigidBody rb = RigidBody::kinematic();
    rb.layer = kLayerRobotPart;
    b.world.add<RigidBody>(e, rb);
    b.world.add<CollisionShape>(e, CollisionShape::sphere(0.5f)); // stands in for a slanted face below
    b.world.add<CollisionShape>(e, CollisionShape::convexHull({{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f}, {-.5f, -.5f, .5f}, {.5f, -.5f, .5f}, {0, .5f, 0}})); // a pyramid
    b.world.add<HitShape>(e, HitShape{5, 3});
    b.physics.sync();
    b.stand({-20, 0, -35.6f}, {0.05f, -0.05f, -1});
    b.use(Gadget::LimpetCharge);
    REQUIRE(b.count(E::Placed) == 1);
    const GadgetThing placed = b.first(E::Placed).event.thing;
    CHECK(placed.robot == 5);
    CHECK(placed.part == 3);
    CHECK(glm::length(b.gadgets.things()[0].normal - placed.normal) < 1.0e-3f);
    // Move and turn the whole: point and normal turn with it as if they were glued on.
    const quat turn = glm::angleAxis(1.1f, glm::normalize(vec3(0.3f, 1, -0.2f)));
    b.world.get<Transform>(base) = Transform{{1, 2, 3}, turn};
    b.step();
    const GadgetThing& t = b.gadgets.things()[0];
    CHECK(glm::length(t.position - (vec3(1, 2, 3) + turn * placed.position)) < 1.0e-3f);
    CHECK(glm::length(t.normal - turn * placed.normal) < 1.0e-3f);
    b.run(2.1f);
    const GadgetThing& blast = b.first(E::Blast).event.thing;
    CHECK(blast.robot == 5);
    CHECK(blast.on == e);
    CHECK(glm::length(blast.normal - turn * placed.normal) < 1.0e-3f);
}

TEST_CASE("gadgets: when its plate is shot off, a limpet stays where it was and takes what is under it") {
    for (const bool bare : {true, false}) {
        Bench b;
        const auto box = [&](const vec3& at, int part) {
            const Entity e = b.world.create(Transform{at, quat(1, 0, 0, 0), {1, 1, 0.1f}});
            RigidBody rb = RigidBody::kinematic();
            rb.layer = kLayerRobotPart;
            b.world.add<RigidBody>(e, rb);
            b.world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
            b.world.add<HitShape>(e, HitShape{7, part});
            return e;
        };
        const Entity plate = box({-20, 1.4f, -36.5f}, 1), body = box({-20, 1.4f, bare ? -36.9f : -37.6f}, 0);
        b.physics.sync();
        b.stand({-20, 0, -35.2f}, kNorth);
        b.use(Gadget::LimpetCharge);
        REQUIRE(b.count(E::Placed) == 1);
        const vec3 at = b.first(E::Placed).event.thing.position;
        CHECK(b.first(E::Placed).event.thing.part == 1);
        b.run(0.5f);
        SUBCASE("destroyed") { b.world.destroy(plate); }
        SUBCASE("only no longer part of it") {
            b.world.remove<HitShape>(plate);
            b.world.remove<RigidBody>(plate);
        }
        b.run(0.2f);
        if (b.world.valid(plate)) b.world.get<Transform>(plate).position.y = 9.0f;
        b.world.flushDestroyed();
        b.run(2.0f);
        const GadgetThing& t = b.first(E::Blast).event.thing;
        CHECK(glm::length(t.position - at) < 1.0e-4f);
        CHECK(t.robot == (bare ? 7 : -1));
        CHECK(t.part == (bare ? 0 : -1));
        if (bare) CHECK(t.on == body);
    }
}

// --- Through the whole game -----------------------------------------------------------------------

namespace {
struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    std::vector<FxEvent> fx;
    std::vector<std::string> notices;

    Play() { sim.tryGadgets(); }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            sim.look(vec2(0.0f), in.fireHeld, kDt);
            sim.step(in, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
            fx.insert(fx.end(), sim.fx.begin(), sim.fx.end());
            sim.fx.clear();
            if (!sim.notice.empty()) notices.push_back(std::exchange(sim.notice, {}));
            in.firePressed = in.jumpPressed = in.reloadPressed = in.rollPressed = in.healPressed = false;
            in.selectWeapon = -1;
        }
    }
    void run(float seconds) { step(static_cast<int>(std::lround(seconds / kDt))); }
    void aimAt(const vec3& p) {
        for (int i = 0; i < 6; ++i) {
            const vec3 d = glm::normalize(p - sim.camera(1.0f).eye);
            sim.setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
    }
    int count(Fx f) const {
        return static_cast<int>(std::count_if(fx.begin(), fx.end(), [&](const FxEvent& e) { return e.type == f; }));
    }
    const Robot& robot(RobotKind k) {
        for (const auto& r : sim.robots())
            if (r->kind() == k) return *r;
        FAIL("no such robot");
        return *sim.robots().front();
    }
};
} // namespace

TEST_CASE("gadgets: in play, a bell takes the gun down while you aim and for a moment after") {
    Play g;
    g.sim.start(wl::Area::Range);
    g.step(30);
    REQUIRE(g.sim.gadgetsOn());
    g.sim.gadgetInput.held = true;
    g.sim.gadgetInput.select = 0;
    g.step(2);
    CHECK(g.sim.gadgets().aiming());
    g.fx.clear();
    g.in.fireHeld = g.in.firePressed = true;
    g.step(30);
    CHECK(g.count(Fx::MuzzleFlash) == 0);
    g.in.fireHeld = false;
    g.step();
    g.sim.gadgetInput.held = false;
    g.step();
    CHECK(g.count(Fx::GadgetThrow) == 1);
    CHECK(g.sim.gadgets().count(Gadget::DecoyBell) == 1);
    g.in.firePressed = true;
    g.step(5);
    CHECK(g.count(Fx::MuzzleFlash) == 0);
    g.run(g.tuning.gadgets.handTime);
    g.in.firePressed = true;
    g.step(20);
    CHECK(g.count(Fx::MuzzleFlash) == 1);
    g.run(3.0f);
    CHECK(g.count(Fx::GadgetLand) >= 1);
    CHECK(g.count(Fx::BellStroke) >= 3);
}

TEST_CASE("gadgets: in play, the gun keys work right after a throw, and while one is in the hand") {
    for (const bool thrown : {true, false}) {
        Play g;
        g.sim.start(wl::Area::Range);
        g.step(30);
        g.sim.gadgetInput = {.select = 0, .held = true};
        g.step(5);
        g.sim.gadgetInput.held = !thrown;
        g.step(3);
        REQUIRE(g.sim.gadgets().busy());
        g.in.selectWeapon = kScupper;
        g.step(90);
        CHECK(g.sim.guns().current() == kScupper);
        CHECK(g.count(Fx::GadgetThrow) == (thrown ? 1 : 0));
    }
}

TEST_CASE("gadgets: in play, a gun key or a roll puts it away") {
    Play g;
    g.sim.start(wl::Area::Range);
    g.step(30);
    for (const bool roll : {false, true}) {
        g.sim.gadgetInput.held = true;
        g.step(3);
        REQUIRE(g.sim.gadgets().aiming());
        if (roll) {
            g.in.move = {0, 1};
            g.in.rollPressed = true;
        } else {
            g.in.selectWeapon = 1;
        }
        g.step(4);
        CHECK_FALSE(g.sim.gadgets().aiming());
        g.sim.gadgetInput.held = false;
        g.in.move = vec2(0.0f);
        g.step(60);
    }
    CHECK(g.count(Fx::GadgetThrow) == 0);
    CHECK(g.sim.gadgets().count(Gadget::DecoyBell) == 2);
}

TEST_CASE("gadgets: in play, a pot fills the place with smoke that machines can't see through") {
    Play g;
    g.sim.start(wl::Area::Range);
    g.step(30);
    g.sim.gadgetInput = {.select = 1, .held = true};
    g.step(2);
    g.sim.gadgetInput.held = false;
    g.run(4.0f);
    CHECK(g.count(Fx::FogBurst) == 1);
    REQUIRE(g.sim.smoke().clouds().size() == 1);
    const Cloud c = g.sim.smoke().clouds()[0];
    CHECK(c.radius() == doctest::Approx(3.0f));
    CHECK(c.life == doctest::Approx(15.0f));
    CHECK(c.at.y < 0.1f);
    CHECK(g.sim.context().inSmoke(c.at + vec3(-5, 1, 0), c.at + vec3(5, 1, 0)));
    CHECK_FALSE(g.sim.context().inSmoke(c.at + vec3(-5, 1, 2.9f), c.at + vec3(5, 1, 2.9f)));
    g.run(14.0f);
    CHECK(g.sim.smoke().clouds().empty());
    CHECK(g.sim.gadgets().things().empty());
}

TEST_CASE("gadgets: in play, a limpet takes 150 from the plate it sticks to") {
    Play g;
    g.tuning.robots.sidePlate = 200.0f; // so that it holds
    g.sim.start(wl::Area::Range);
    g.step(20);
    const Robot& d = g.robot(RobotKind::Dummy); // a Drover that only turns
    const int id = d.id(), part = d.body().find("plate_hull_R");
    REQUIRE(part >= 0);
    const auto& side = d.body().parts[static_cast<size_t>(part)];
    const auto stick = [&] { // from beside it, on that plate
        g.sim.motor().teleport(vec3(d.position().x, 0, d.position().z) + yawRight(d.yaw()) * 2.0f);
        g.step(20);
        g.sim.gadgetInput = {.select = 2, .held = true};
        g.step(2);
        vec3 plate(0.0f);
        for (auto [e, s] : g.world.registry().view<HitShape>().each())
            if (s.robot == id && s.part == part) plate = vec3(g.world.worldMatrix(e)[3]);
        g.aimAt(plate);
        const Gadgets::Spot s = g.sim.gadgets().spot(g.sim.hands());
        REQUIRE(s.found);
        CHECK(s.robot == id);
        REQUIRE(s.part == part);
        g.sim.gadgetInput.held = false;
        g.step();
    };
    const float core = d.body().core;
    CHECK(side.health == doctest::Approx(200.0f));
    stick();
    CHECK(g.count(Fx::LimpetPlace) == 1);
    const vec3 before = g.sim.gadgets().things().at(0).position;
    g.run(1.9f);
    CHECK(glm::length(g.sim.gadgets().things().at(0).position - before) > 0.2f); // it turns with it
    CHECK(side.health == doctest::Approx(200.0f));
    g.run(0.3f);
    CHECK(g.count(Fx::LimpetTick) == 6);
    CHECK(g.count(Fx::LimpetBlast) == 1);
    CHECK(side.health == doctest::Approx(50.0f));
    CHECK(d.body().core == doctest::Approx(core));
    for (const BodyPart& p : d.body().parts)
        if (&p != &side) CHECK(p.health == doctest::Approx(p.maxHealth)); // no splash
    CHECK(g.sim.health() == doctest::Approx(g.tuning.health.health));
    // The other one breaks it, and what is too much is lost, like with a bullet.
    stick();
    g.run(2.2f);
    CHECK(g.count(Fx::LimpetBlast) == 2);
    CHECK(side.broken);
    CHECK(d.body().core == doctest::Approx(core));
    CHECK(g.sim.gadgets().count(Gadget::LimpetCharge) == 0);
    g.sim.gadgetInput.held = true;
    g.notices.clear();
    g.step(5);
    REQUIRE(g.notices.size() == 1);
    CHECK(g.notices[0] == "Limpet charge: none left");
}

TEST_CASE("gadgets: in play, a hand, a bullet and a charge all tip a crate, and starting over sets all back") {
    Play g;
    const vec3 crate = g.sim.distractions().spots().at(0).at;
    const auto go = [&] {
        g.sim.start(wl::Area::Pen);
        g.sim.motor().teleport(crate + vec3(0, 0, -1.6f));
        g.sim.setLook(math::kPi, 0.0f);
        g.step(10);
        g.fx.clear();
        REQUIRE(g.sim.distractions().inReach(g.sim.motor().feet(), yawForward(g.sim.yaw())) == BreakKind::Crate);
    };
    go();
    g.sim.gadgetInput.usePressed = true;
    g.step(5);
    CHECK(g.count(Fx::CrateTip) == 1);
    CHECK_FALSE(g.sim.distractions().inReach(g.sim.motor().feet(), yawForward(g.sim.yaw())));

    go();
    g.aimAt(crate + vec3(0, 0.8f, 0));
    g.in.firePressed = true;
    g.step(5);
    CHECK(g.count(Fx::MuzzleFlash) == 1);
    CHECK(g.count(Fx::CrateTip) == 1);

    go();
    g.aimAt(crate + vec3(0, 0.8f, 0));
    g.sim.gadgetInput = {.select = 2, .held = true};
    g.step(2);
    g.sim.gadgetInput.held = false;
    g.step(2);
    CHECK(g.sim.gadgets().count(Gadget::LimpetCharge) == 1);
    CHECK(g.count(Fx::CrateTip) == 0);
    g.run(2.1f);
    CHECK(g.count(Fx::CrateTip) == 1);

    // Everything out at once, then over again.
    g.sim.smoke().add(g.sim.motor().feet(), 6.0f, 0.8f, 15.0f);
    g.sim.gadgetInput = {.select = 0, .held = true};
    g.step(2);
    g.sim.gadgetInput.held = false;
    g.step(5);
    CHECK(g.sim.gadgets().things().size() == 1);
    g.sim.restart();
    CHECK(g.sim.gadgets().things().empty());
    CHECK(g.sim.smoke().clouds().empty());
    for (const Gadget k : {Gadget::DecoyBell, Gadget::FogPot, Gadget::LimpetCharge}) CHECK(g.sim.gadgets().count(k) == 2);
    CHECK(g.sim.distractions().inReach(crate + vec3(0, 0, -1.5f), {0, 0, 1}) == BreakKind::Crate);
}

TEST_CASE("gadgets: the test yard without them has none of it") {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    const Art art;
    const Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    sim.gadgetInput = {.select = 1, .held = true, .usePressed = true};
    for (int i = 0; i < 10; ++i) sim.step({}, kDt);
    sim.gadgetInput.held = false;
    for (int i = 0; i < 10; ++i) sim.step({}, kDt);
    CHECK(sim.gadgets().things().empty());
    CHECK(sim.gadgets().count(Gadget::FogPot) == 2);
    CHECK(sim.distractions().spots().empty());
}
