#include "Fight.h"

using namespace wl;

namespace {
// Down a clear lane from the player, 30 m apart, looking at them.
struct BulwarkFight : Fight {
    Robot& it;
    BulwarkFight(float away = 30.0f, std::vector<vec3> route = {})
        : it((widen(), add(RobotKind::Bulwark, {-1.0f, 0, -46.0f}, kEast, Zone{{-4, -49}, {59, -42}}, std::move(route)))) { me.feet = {-1.0f + away, 0, -46}; }
    vec3 aim() const { return it.gunWay(world); }
};
} // namespace

TEST_CASE("a Bulwark on patrol goes round its ground and cools at every stop") {
    Fight f;
    f.widen();
    Robot& b = f.add(RobotKind::Bulwark, f.yard.heavyRoute[0], 0.5f * math::kPi, f.yard.heavy, f.yard.heavyRoute);
    float open = 0.0f, fastest = 0.0f;
    int reached = 0;
    std::vector<bool> been(f.yard.heavyRoute.size(), false);
    vec3 before = b.position();
    for (float t = 0; t < 75.0f; t += kDt) {
        f.step();
        open += b.louvre() > 0.9f ? kDt : 0.0f;
        fastest = std::max(fastest, flat(before, b.position()) / kDt);
        before = b.position();
        for (size_t i = 0; i < been.size(); ++i) been[i] = been[i] || flat(b.position(), f.yard.heavyRoute[i]) < 1.0f;
    }
    reached = static_cast<int>(std::count(been.begin(), been.end(), true));
    MESSAGE("reached " << reached << " stops, louvres open for " << open << " s, fastest " << fastest << " m/s");
    CHECK(reached == 4);
    CHECK(open > 9.0f);
    CHECK(fastest < 1.7f);
    CHECK(b.mood() == Mood::Working);
}

TEST_CASE("a Bulwark charges for 1.5 s, its line follows you and freezes for the last 0.4 s") {
    for (const bool blind : {false, true}) {
        CAPTURE(blind);
        BulwarkFight f;
        if (blind) f.hit(f.it, "part_sight", 60);
        REQUIRE(f.until([&] { return f.it.warning(); }, 15.0f) >= 0.0f);
        CHECK(f.rails.empty());
        f.me.velocity = {0, 0, -1.2f};
        float charged = 0.0f, still = 0.0f, followed = 0.0f;
        vec3 before = f.aim(), from, way;
        bool frozen = false;
        while (f.rails.empty() && charged < 3.0f) {
            f.step();
            charged += kDt;
            if (!f.it.railLine(from, way, frozen, f.world)) continue;
            const float turned = glm::length(way - before) / kDt;
            before = way;
            if (frozen) still += kDt;
            else followed = std::max(followed, turned);
            if (still > 1.5f * kDt) CHECK_UNARY(turned == 0.0f);
        }
        MESSAGE("charged " << charged << " s, frozen for the last " << still << " s");
        CHECK(charged == doctest::Approx(1.5f).epsilon(0.03));
        CHECK(still == doctest::Approx(blind ? 0.8f : 0.4f).epsilon(0.08));
        CHECK(followed > 0.02f);
        REQUIRE(f.rails.size() == 1);
        CHECK(f.rails[0].damage == doctest::Approx(70.0f));
        // Where the shot goes is where the line stood.
        CHECK(glm::length(f.rails[0].direction - way) < 1e-5f);
        CHECK(glm::length(way - f.aim()) < 0.06f); // and the gun has not moved off it
    }
}

TEST_CASE("a Bulwark hits you when you stand and misses when you leave the line as it freezes") {
    const auto passes = [](const Fight& f) { // how far the shot goes by your middle
        const Fight::Shot& s = f.rails.back();
        const vec3 to = f.me.feet + vec3(0, 1.1f, 0) - s.from;
        return glm::length(to - s.direction * glm::dot(to, s.direction));
    };
    BulwarkFight still;
    REQUIRE(still.until([&] { return !still.rails.empty(); }, 15.0f) >= 0.0f);
    CHECK(passes(still) < 0.15f);
    BulwarkFight moves;
    vec3 a, b;
    bool frozen = false;
    REQUIRE(moves.until([&] { return moves.it.railLine(a, b, frozen, moves.world) && frozen; }, 15.0f) >= 0.0f);
    moves.me.velocity = {0, 0, -4.0f};
    REQUIRE(moves.until([&] { return !moves.rails.empty(); }, 2.0f) >= 0.0f);
    MESSAGE("misses by " << passes(moves) << " m");
    CHECK(passes(moves) > 1.0f);
}

TEST_CASE("a Bulwark shoots every six seconds and opens both radiators in between") {
    BulwarkFight f;
    float open = 0.0f;
    f.until([&] { open += f.rails.size() == 1 && f.it.louvre() > 0.5f ? kDt : 0.0f; return f.rails.size() >= 4; }, 40.0f);
    REQUIRE(f.rails.size() >= 4);
    for (size_t i = 1; i < 4; ++i) {
        CHECK(f.rails[i].time - f.rails[i - 1].time > 5.9f);
        CHECK(f.rails[i].time - f.rails[i - 1].time < 8.5f);
    }
    CHECK(open == doctest::Approx(3.5f).epsilon(0.1));
}

TEST_CASE("a Bulwark lobs three shells when you stay out of its sight") {
    BulwarkFight f(28.0f);
    REQUIRE(f.until([&] { return !f.rails.empty(); }, 15.0f) >= 0.0f);
    CHECK(f.lobs.empty());
    const vec3 seen = f.me.feet;
    f.me.feet = {48, 0, -36}; // behind the outer wall
    const float after = f.until([&] { return !f.lobs.empty(); }, 10.0f);
    MESSAGE("lobs after " << after << " s");
    CHECK(after > 3.9f);
    CHECK(after < 5.8f);
    REQUIRE(f.lobs.size() == 3);
    CHECK(flat(f.lobs[1].from, seen) < 0.6f);
    for (const Fight::Shot& s : f.lobs) {
        CHECK(s.damage == doctest::Approx(40.0f));
        CHECK(s.height == doctest::Approx(1.2f)); // its time in the air
        CHECK(flat(s.from, seen) < 4.0f);
    }
}

TEST_CASE("a Bulwark's tiles fall one by one, and the last at zero") {
    BulwarkFight f;
    f.run(0.1f);
    CHECK(f.it.tilesLeft() == 12);
    CHECK_FALSE(f.hit(f.it, "plate_side_R", 40).plateBroke); // 110 of 150
    CHECK(f.it.tilesLeft() == 12);
    f.hit(f.it, "plate_side_R", 20); // 90
    CHECK(f.it.tilesLeft() == 11);
    f.hit(f.it, "plate_side_R", 45); // 45
    CHECK(f.it.tilesLeft() == 10);
    CHECK(f.hit(f.it, "plate_side_R", 45).plateBroke);
    CHECK(f.it.tilesLeft() == 9);
    CHECK(f.it.body().core == doctest::Approx(700.0f));
    CHECK(f.hit(f.it, "plate_front", 200).plateBroke);
    CHECK(f.it.tilesLeft() == 7);
    // The turret's front tile shares the health of its own side, and only that.
    CHECK_FALSE(f.hit(f.it, "plate_turret_L", 74).plateBroke); // 76 of 150
    CHECK(f.it.tilesLeft() == 7);
    CHECK_FALSE(f.hit(f.it, "plate_turret_L", 2).plateBroke); // 74
    CHECK(f.it.tilesLeft() == 6);
    CHECK(f.hit(f.it, "plate_turret_L", 74).plateBroke);
    CHECK(f.it.tilesLeft() == 5);
    CHECK(f.it.body().parts[static_cast<size_t>(f.part(f.it, "plate_turret_R"))].health == doctest::Approx(150.0f));
    f.run(1.5f);
    CHECK(f.debris() == 7);
}

TEST_CASE("a Bulwark loses speed with every wheel, and cannot drive without one side") {
    BulwarkFight f(30.0f, {{50, 0, -46}});
    f.me.feet = {0, 0, 38};
    const auto speed = [&] {
        f.run(3.0f);
        const vec3 before = f.it.position();
        f.run(2.0f);
        return flat(before, f.it.position()) / 2.0f;
    };
    // Shot at, it goes looking; the hits must not wake it.
    const float whole = speed();
    const auto lose = [&](const char* wheel) {
        f.hit(f.it, wheel, 120);
        f.run(1.0f);
        f.until([&] { return f.it.mood() == Mood::Working; }, 40.0f);
    };
    CHECK(whole == doctest::Approx(1.5f).epsilon(0.05));
    lose("part_wheel_FL");
    CHECK(f.it.chassis()->lost() == 1);
    lose("part_wheel_ML");
    CHECK(f.it.chassis()->lost() == 2);
    lose("part_wheel_RL");
    const vec3 before = f.it.position();
    const float yaw = f.it.yaw();
    f.run(5.0f);
    CHECK(flat(before, f.it.position()) < 0.05f);
    CHECK(std::abs(f.it.yaw() - yaw) < 0.05f);
}

TEST_CASE("a Bulwark without its gun rams for 55, and stands still when it hits a wall") {
    BulwarkFight f;
    f.run(2.0f);
    CHECK(f.hit(f.it, "part_gun", 220).partBroke);
    CHECK(f.it.disarmed());
    SUBCASE("you stand still") {
        REQUIRE(f.until([&] { return f.hurt > 0.0f; }, 25.0f) >= 0.0f);
        CHECK(f.hurt == doctest::Approx(55.0f));
        CHECK(f.count(Fx::RobotWarning) == 1);
        CHECK(f.rails.empty());
    }
    SUBCASE("you step aside in front of a wall") {
        f.me.feet = {57.5f, 0, -46};
        float fastest = 0.0f;
        vec3 before = f.it.position();
        REQUIRE(f.until([&] { return f.count(Fx::RobotWarning) > 0; }, 40.0f) >= 0.0f);
        f.run(1.1f); // it is committed
        before = f.it.position();
        f.me.feet.z = -42.3f;
        f.until([&] { fastest = std::max(fastest, flat(before, f.it.position()) / kDt); before = f.it.position(); return f.count(Fx::RobotFall) > 0; }, 6.0f);
        MESSAGE("fastest " << fastest << " m/s");
        CHECK(f.count(Fx::RobotFall) == 1);
        CHECK(f.hurt == 0.0f);
        const vec3 stopped = f.it.position();
        f.run(2.7f);
        CHECK(flat(stopped, f.it.position()) < 0.6f);
        CHECK(f.it.louvre() > 0.9f);
    }
}

TEST_CASE("a Bulwark comes down and leaves a wreck in its own pieces") {
    for (const char* part : {"body", "weak_radiator_roof"}) {
        CAPTURE(part);
        BulwarkFight f;
        f.run(2.0f);
        CHECK(f.hit(f.it, part, 1000).killed);
        const float down = f.until([&] { return f.it.finished(); }, 8.0f);
        MESSAGE("a wreck after " << down << " s, " << f.debris() << " loose pieces");
        CHECK(down > 1.5f);
        CHECK(down < 4.0f);
        CHECK(f.debris() >= 3);
        CHECK(f.it.chassis()->sunk() > 0.9f);
        CHECK(f.rails.empty());
        for (const Chassis::Leg& leg : f.it.chassis()->legs()) CHECK((leg.lost || f.world.worldMatrix(leg.hub)[3].y > 0.44f - 0.06f)); // on the ground, not in it
        f.run(2.0f);
        for (auto e : f.world.registry().view<Debris, Transform>()) CHECK(f.world.get<Transform>(e).position.y > -0.3f);
    }
}


TEST_CASE("a Bulwark that loses its sight in the middle of a charge still fires along its line") {
    for (const float left : {1.0f, 0.6f, 0.2f}) {
        CAPTURE(left);
        BulwarkFight f;
        REQUIRE(f.until([&] { return f.it.warning(); }, 15.0f) >= 0.0f);
        f.run(1.5f - left);
        f.hit(f.it, "part_sight", 60);
        f.step();
        vec3 from, way;
        bool frozen = false;
        REQUIRE(f.it.railLine(from, way, frozen, f.world));
        CHECK(frozen == (left < 0.8f));
        REQUIRE(f.until([&] { return !f.rails.empty(); }, 2.0f) >= 0.0f);
        CHECK(glm::length(f.rails[0].from - f.it.muzzle(f.world)) < 0.4f); // it has kicked back since
        CHECK(glm::length(f.rails[0].direction) == doctest::Approx(1.0f));
        CHECK(f.count(Fx::RailLocked) == 1);
    }
}

TEST_CASE("a Bulwark lobs again every twelve seconds while you hide") {
    BulwarkFight f(28.0f);
    REQUIRE(f.until([&] { return !f.rails.empty(); }, 15.0f) >= 0.0f);
    f.me.feet = {48, 0, -36}; // behind the outer wall
    REQUIRE(f.until([&] { return f.lobs.size() >= 6; }, 20.0f) >= 0.0f);
    CHECK(f.lobs[3].time - f.lobs[0].time == doctest::Approx(12.0f).epsilon(0.02));
}

TEST_CASE("a Bulwark's radiators cannot be hit while its louvres are shut") {
    BulwarkFight f;
    f.it.hold(0.0f, 0.0f, false);
    f.physics.sync();
    const int rear = f.it.body().find("weak_radiator_rear"), roof = f.it.body().find("weak_radiator_roof");
    REQUIRE(f.it.louvre() < 0.01f);
    int hits = 0, weak = 0;
    const vec3 middle = f.it.position();
    for (int turn = 0; turn < 24; ++turn)
        for (const float down : {0.0f, 0.1f, 0.3f})
            for (float y = 0.95f; y < 1.72f; y += 0.01f)
                for (float x = -1.6f; x < 1.61f; x += 0.1f) {
                    const float a = static_cast<float>(turn) * math::kTau / 24.0f;
                    const vec3 way = glm::normalize(yawForward(a) - vec3(0, down, 0)), side = yawRight(a);
                    const RayHit hit = f.physics.raycast(Ray{middle + vec3(0, y, 0) + side * x - way * 6.0f, way}, 12.0f, kLayerRobotPart);
                    if (!hit) continue;
                    const auto* shape = f.world.tryGet<HitShape>(hit.entity);
                    if (!shape) continue;
                    ++hits;
                    weak += shape->part == rear || shape->part == roof;
                }
    CHECK(hits > 10000);
    CHECK(weak == 0);
}
