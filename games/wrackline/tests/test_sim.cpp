// The whole test without a screen: aiming through the camera, bullets, the rules of the areas.
#include "Sim.h"
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

namespace wl {

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct Game {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    std::vector<FxEvent> fx;
    std::vector<Mark> marks;

    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            sim.look(vec2(0.0f), in.fireHeld, kDt);
            sim.step(in, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
            fx.insert(fx.end(), sim.fx.begin(), sim.fx.end());
            marks.insert(marks.end(), sim.marks.begin(), sim.marks.end());
            sim.fx.clear();
            sim.marks.clear();
            in.melee = in.firePressed = in.jumpPressed = in.reloadPressed = in.rollPressed = in.healPressed = in.stimPressed = false;
            in.selectWeapon = -1;
        }
    }
    // Turn until the dot is on a point.
    void aimAt(const vec3& p) {
        for (int i = 0; i < 6; ++i) {
            const CameraPose c = sim.camera(1.0f);
            const vec3 d = glm::normalize(p - c.eye);
            sim.setLook(std::atan2(-d.x, -d.z), std::asin(d.y));
        }
    }
    const Robot& robot(RobotKind k) {
        for (const auto& r : sim.robots())
            if (r->kind() == k) return *r;
        FAIL("no such robot");
        return *sim.robots().front();
    }
    int count(Fx f) const {
        int n = 0;
        for (const FxEvent& e : fx) n += e.type == f;
        return n;
    }
};
} // namespace

TEST_CASE("sim: a kick needs no rounds and strikes once at the reach of the boot") {
    Game g;
    g.sim.start(Area::Range);
    const vec3 target = g.sim.yard().targetSpots.front();
    g.sim.motor().teleport(target - vec3(1.0f, 0, 0));
    g.sim.setLook(-0.5f * math::kPi, 0.0f);
    Sim::Supplies s;
    s.guns.guns[static_cast<size_t>(g.sim.guns().current())] = true;
    g.sim.supply(s);
    g.step(10);
    REQUIRE(g.sim.guns().ammo() == 0);
    SUBCASE("the hit comes with the foot and another press during recovery does nothing") {
        g.in.melee = true;
        g.step(10);
        CHECK(g.sim.melee(1.0f) < 0.40f);
        CHECK(g.marks.empty());
        g.step(6);
        REQUIRE(g.marks.size() == 1);
        CHECK(g.sim.board().damage > 0.0f);
        g.in.melee = true;
        g.step(30);
        CHECK(g.marks.size() == 1);
        CHECK(g.sim.melee(1.0f) == 1.0f);
        g.in.melee = true;
        g.step(20);
        CHECK(g.marks.size() == 2);
        CHECK(g.sim.guns().ammo() == 0);
        CHECK(g.sim.bullets().empty());
    }
    SUBCASE("an empty magazine waits for the foot to come back before reloading") {
        s.guns.supply(g.sim.guns().current()) = 8;
        g.sim.supply(s);
        g.in.melee = true;
        g.step(20);
        CHECK(g.sim.melee(1.0f) < 1.0f);
        CHECK_FALSE(g.sim.guns().reloading());
        g.step(20);
        CHECK(g.sim.guns().reloading());
    }
    SUBCASE("empty hands can finish a target") {
        g.sim.supply({});
        REQUIRE(g.sim.guns().bare());
        for (int i = 0; i < 16 && g.count(Fx::BoardDown) == 0; ++i) {
            g.in.melee = true;
            g.step(40);
        }
        CHECK(g.count(Fx::BoardDown) == 1);
        REQUIRE_FALSE(g.marks.empty());
        CHECK(g.marks.back() == Mark::Kill);
    }
    SUBCASE("a step too far") {
        g.sim.motor().teleport(target - vec3(1.6f, 0, 0));
        g.step(5);
        g.in.melee = true;
        g.step(40);
        CHECK(g.marks.empty());
    }
    SUBCASE("a turn as the foot comes up can miss") {
        g.in.melee = true;
        g.step(6);
        g.sim.setLook(0.5f * math::kPi, 0.0f);
        g.step(34);
        CHECK(g.marks.empty());
    }
    SUBCASE("a wall stops the boot") {
        const Entity e = g.world.create(Transform{target + vec3(-0.35f, 0.6f, 0), quat(1, 0, 0, 0), vec3(0.1f, 1.2f, 1)});
        g.world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        g.world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        g.physics.sync();
        g.in.melee = true;
        g.step(40);
        CHECK(g.marks.empty());
    }
}

TEST_CASE("sim: the camera stays out of walls and the dot is honest") {
    Game g;
    g.sim.start(Area::Range);
    g.step(20);
    SUBCASE("full distance in the open, closer when aiming") {
        CHECK(g.sim.camera(1.0f).distance == doctest::Approx(2.6f).epsilon(0.02));
        g.in.aim = true;
        g.step(40);
        CHECK(g.sim.camera(1.0f).distance == doctest::Approx(1.3f).epsilon(0.02));
        CHECK(g.sim.camera(1.0f).fov == doctest::Approx(40.0f).epsilon(0.01));
    }
    SUBCASE("never inside anything, wherever you look") {
        for (const vec3& at : {vec3(-59.4f, 0, -39.4f), vec3(-52.1f, 0, -37), vec3(-9.65f, 0, 17), vec3(39, 0, -14)}) {
            g.sim.motor().teleport(at);
            g.step(5);
            int inside = 0;
            for (int i = 0; i < 48; ++i) {
                g.sim.setLook(math::kTau * static_cast<float>(i) / 48.0f - math::kPi, -1.0f + 0.4f * static_cast<float>(i % 6));
                g.step();
                inside += !g.physics.overlapSphere(g.sim.camera(1.0f).eye, 0.1f, kLayerWorld, false).empty();
            }
            CHECK(inside == 0);
        }
    }
    SUBCASE("bullets land where the dot is, near and far") {
        g.in.aim = true;
        g.tuning.shooting.moveSpreadAim = 0.0f;
        g.tuning.weapons[kHalyard].aimSpread = 0.0f;
        for (const vec3& p : g.sim.yard().targetSpots) {
            g.step(30);
            // Over the bullet's drop: 7 cm at 50 m, 18 cm at 80.
            const float flight = (p.x + 56.5f) / 420.0f;
            g.aimAt(p + vec3(-0.1f, 1.25f + 0.5f * 9.81f * flight * flight, 0.0f));
            CHECK(g.sim.aim().weak); // the display knows before the shot
            CHECK_FALSE(g.sim.aim().nothing);
            g.marks.clear();
            g.in.firePressed = g.in.fireHeld = true;
            g.step(1);
            g.in.fireHeld = false;
            g.step(20);
            const float metres = p.x + 56.5f;
            INFO("target at ", metres);
            REQUIRE(g.marks.size() == 1);
            CHECK(g.marks[0] == Mark::Weak);
            CHECK(g.sim.board().distance == doctest::Approx(metres).epsilon(0.08));
        }
        CHECK(g.sim.board().shots == 4);
        CHECK(g.sim.board().hits == 4);
    }
}

TEST_CASE("sim: the swimming camera cannot rise through a flooded roof") {
    Game g;
    g.sim.start(Area::Range);
    g.sim.motor().teleport({52.0f, -1.5f, 19.5f});
    g.sim.setLook(0.0f, 0.4f);
    g.step(60);
    REQUIRE(g.sim.motor().state() == MoveState::Swim);
    const vec3 open = g.sim.camera(1.0f).eye;
    REQUIRE(open.y > Yard::kWater + 0.2f);
    const Entity slab = g.world.create(Transform{{open.x, Yard::kWater + 0.1f, open.z}});
    g.world.add<RigidBody>(slab, RigidBody::fixed(kLayerWorld));
    g.world.add<CollisionShape>(slab, CollisionShape::box({0.5f, 0.04f, 0.5f}));
    g.physics.sync();
    const vec3 eye = g.sim.camera(1.0f).eye;
    CHECK(eye.y <= Yard::kWater + 0.06f - g.tuning.camera.sweepRadius);
    CHECK(g.physics.overlapSphere(eye, 0.1f, kLayerWorld, false).empty());
}

TEST_CASE("sim: looking up while you swim doesn't put the camera under the water") {
    Game g;
    g.sim.start(Area::Range);
    g.sim.motor().teleport({52.0f, -1.5f, 19.5f});
    g.step(60);
    REQUIRE(g.sim.motor().state() == MoveState::Swim);
    for (int i = 0; i < 16; ++i) {
        g.sim.setLook(math::kTau * static_cast<float>(i) / 16.0f - math::kPi, 0.2f + 0.2f * static_cast<float>(i % 5));
        g.step();
        CHECK(g.sim.camera(1.0f).eye.y > Yard::kWater + 0.2f);
    }
}

TEST_CASE("sim: a wall in front of the gun is shown and takes the bullet") {
    Game g;
    g.sim.start(Area::Pen);
    // Peeking past the right edge of a wall: the camera sees by, the gun does not.
    g.sim.motor().teleport({-37.4f, 0, -14.2f});
    g.step(30);
    g.sim.setLook(0.5f * math::kPi, 0.0f);
    const Sim::Aim a = g.sim.aim();
    CHECK(a.blocked);
    CHECK_FALSE(a.weak);
    g.sim.setLook(0.5f * math::kPi, 1.0f);
    CHECK(g.sim.aim().nothing); // the sky
    g.sim.setLook(0.5f * math::kPi, 0.0f);
    CHECK(a.distance > 5.0f);
    CHECK(a.blockedAt.x == doctest::Approx(-38.0f).epsilon(0.01));
    g.fx.clear();
    g.in.firePressed = true;
    g.step(2);
    bool wall = false;
    for (const FxEvent& e : g.fx) wall = wall || (e.type == Fx::WallHit && std::abs(e.position.x + 38.0f) < 0.1f);
    CHECK(wall);
}

TEST_CASE("sim: the flash comes in the step of the press") {
    Game g;
    g.sim.start(Area::Range);
    g.step(30);
    g.fx.clear();
    g.in.firePressed = true;
    g.step(1);
    CHECK(g.count(Fx::MuzzleFlash) == 1);
}

TEST_CASE("sim: every gun kills a target in the time the design gives it") {
    // Body shots on a bare 240 core, dot held on it from 10 m, aiming.
    struct Row { int gun; bool semi; };
    for (const Row row : {Row{kHalyard, false}, Row{kScupper, true}, Row{kBodkin, true}}) {
        Game g;
        g.sim.start(Area::Range);
        g.in.selectWeapon = row.gun;
        g.step(60);
        g.in.aim = true;
        g.step(40);
        const vec3 body = g.sim.yard().targetSpots[0] + vec3(0.0f, 0.85f, 0.0f);
        for (int i = 0; i < 1200 && g.count(Fx::BoardDown) == 0; ++i) {
            g.aimAt(body);
            g.in.fireHeld = !row.semi || i % 2 == 0;
            g.in.firePressed = g.in.fireHeld && (row.semi || i == 0);
            g.step();
        }
        CHECK(g.count(Fx::BoardDown) == 1);
        MESSAGE(weaponName(row.gun), " kills a bare target at 10 m in ", g.sim.board().timeToKill, " s");
        const WeaponTuning& w = g.tuning.weapons[static_cast<size_t>(row.gun)];
        const float shots = std::ceil(240.0f / (w.damage * static_cast<float>(w.pellets)));
        const float reloads = std::floor((shots - 1.0f) / static_cast<float>(w.magazine));
        const float ideal = (shots - 1.0f) * static_cast<float>(w.stepsBetweenShots) / 60.0f + reloads * w.reloadEmpty;
        CHECK(g.sim.board().timeToKill >= ideal - 0.05f);
        if (row.gun != kScupper) CHECK(g.sim.board().timeToKill <= ideal * 1.2f + 0.1f);
    }
}

TEST_CASE("sim: the pen Drover fights back, you go down and the area starts over") {
    Game g;
    g.sim.start(Area::Pen);
    g.sim.motor().teleport({-28.0f, 0, -13}); // in the open, standing still
    float lowest = 100.0f;
    int downs = 0;
    for (int i = 0; i < 60 * 40 && downs == 0; ++i) {
        g.step();
        lowest = std::min(lowest, g.sim.health());
        downs = g.count(Fx::PlayerDown);
    }
    CHECK(downs == 1);
    CHECK(g.count(Fx::BarrelsSpin) >= 2);
    CHECK(g.count(Fx::RobotMuzzle) >= 8);
    g.step(200);
    CHECK(g.sim.alive());
    CHECK(g.sim.health() == doctest::Approx(100.0f));
    CHECK(glm::length(g.sim.motor().feet() - g.sim.yard().start(Area::Pen).position) < 0.5f);
}

TEST_CASE("sim: health only comes back from a bandage") {
    Game g;
    g.sim.start(Area::Course);
    g.sim.motor().teleport({0.0f, 6.5f, 10.0f});
    g.step(90);
    const float hurt = g.sim.health();
    CHECK(hurt < 80.0f);
    CHECK(hurt > 60.0f);
    g.step(60 * 15);
    CHECK(g.sim.health() == doctest::Approx(hurt));

    g.sim.setHealth(30.0f);
    REQUIRE(g.sim.bandages() == 2);
    g.in.healPressed = true;
    g.in.move = {0, 1};
    g.in.sprint = g.in.aim = true;
    g.step(90);
    CHECK(g.sim.bandaging());
    CHECK(g.sim.bandageProgress() == doctest::Approx(0.5f).epsilon(0.02));
    CHECK(g.sim.health() == doctest::Approx(50.0f).epsilon(0.02));
    CHECK(g.sim.bandages() == 1);
    CHECK(g.sim.motor().horizontalSpeed() == doctest::Approx(g.tuning.move.aimSpeed).epsilon(0.05)); // walking, not sprinting
    CHECK(g.sim.guns().aimBlend() == 0.0f);
    g.step(89);
    CHECK(g.sim.bandaging());
    g.step(2);
    CHECK_FALSE(g.sim.bandaging());
    CHECK(g.sim.health() == doctest::Approx(70.0f));
    CHECK(g.count(Fx::BandageStart) == 1);
    CHECK(g.count(Fx::BandageDone) == 1);

    // Close to full: it stops there.
    g.sim.setHealth(90.0f);
    g.in.healPressed = true;
    g.step(60);
    CHECK_FALSE(g.sim.bandaging());
    CHECK(g.sim.health() == doctest::Approx(100.0f));
    CHECK(g.sim.bandages() == 0);
    g.sim.setHealth(50.0f);
    g.in.healPressed = true;
    g.step(10);
    CHECK(g.sim.health() == doctest::Approx(50.0f));
    CHECK(g.sim.notice == "No bandages left");
}

TEST_CASE("sim: what stops a bandage, and that it is not spent for nothing") {
    Game g;
    g.sim.start(Area::Course);
    g.step(20);
    g.in.healPressed = true;
    g.step(5);
    CHECK_FALSE(g.sim.bandaging()); // not hurt
    CHECK(g.sim.bandages() == 2);
    using Press = bool PlayerInput::*;
    for (const Press stop : {&PlayerInput::firePressed, &PlayerInput::jumpPressed, &PlayerInput::rollPressed, &PlayerInput::healPressed}) {
        g.sim.start(Area::Course);
        g.step(20);
        g.sim.setHealth(50.0f);
        g.in.healPressed = true;
        g.step(60);
        REQUIRE(g.sim.bandaging());
        const float kept = g.sim.health();
        CHECK(kept > 60.0f);
        g.in.*stop = true;
        g.step(60);
        CHECK_FALSE(g.sim.bandaging());
        CHECK(g.sim.health() == doctest::Approx(kept));
        CHECK(g.sim.bandages() == 1);
    }
}

TEST_CASE("sim: the vest takes hits before your health, but no fall") {
    Game g;
    g.sim.start(Area::Course);
    g.step(20);
    const vec3 from = g.sim.motor().feet() + vec3(3, 1, 0);
    const auto hit = [&](float damage) {
        g.fx.clear();
        g.sim.context().hurtPlayer(damage, from);
        g.step();
        for (const FxEvent& e : g.fx)
            if (e.type == Fx::PlayerHit) return e.value;
        return -1;
    };
    CHECK(g.sim.vestMost() == 0.0f);
    CHECK(hit(10.0f) == kVestNone);
    CHECK(g.sim.health() == doctest::Approx(90.0f));

    g.sim.wearVest(50.0f, 50.0f);
    CHECK(hit(30.0f) == kVestAll);
    CHECK(g.sim.vest() == doctest::Approx(20.0f));
    CHECK(g.sim.health() == doctest::Approx(90.0f));
    CHECK(hit(30.0f) == kVestSome); // what is over goes through
    CHECK(g.sim.vest() == 0.0f);
    CHECK(g.sim.health() == doctest::Approx(80.0f));
    CHECK(g.sim.notice == "Your vest is used up");
    CHECK(hit(10.0f) == kVestNone);
    CHECK(g.sim.health() == doctest::Approx(70.0f));

    // It never comes back by itself.
    g.sim.wearVest(20.0f, 50.0f);
    g.step(600);
    CHECK(g.sim.vest() == doctest::Approx(20.0f));
    CHECK(g.sim.health() == doctest::Approx(70.0f));

    // Off something high: all of it on your legs.
    g.sim.motor().teleport(g.sim.motor().feet() + vec3(0, 7, 0));
    g.step(150);
    CHECK(g.sim.motor().state() == MoveState::Ground);
    CHECK(g.sim.vest() == doctest::Approx(20.0f));
    CHECK(g.sim.health() < 60.0f);

    g.sim.context().hurtPlayer(1000.0f, from);
    CHECK_FALSE(g.sim.alive());
}

TEST_CASE("sim: a stim fills up your stamina at its end, and you only walk until then") {
    Game g;
    g.sim.start(Area::Course);
    g.step(20);
    Sim::Supplies has = g.sim.supplies();
    has.stims = 2;
    g.sim.supply(has);
    g.in.stimPressed = true;
    g.step(5);
    CHECK_FALSE(g.sim.stimming()); // nothing to gain
    CHECK(g.sim.stims() == 2);

    g.tuning.move.staminaRefill = 0.0f; // so that all there is comes from it
    g.sim.motor().setStamina(5.0f);
    g.in.stimPressed = true;
    g.in.move = {0, 1};
    g.in.sprint = g.in.aim = true;
    g.step(80); // of 90
    CHECK(g.sim.stimming());
    CHECK(g.sim.stims() == 1);
    CHECK(g.sim.motor().stamina() == doctest::Approx(5.0f));
    CHECK(g.sim.motor().horizontalSpeed() == doctest::Approx(g.tuning.move.aimSpeed).epsilon(0.05));
    CHECK(g.sim.guns().aimBlend() == 0.0f);
    CHECK(g.sim.stance().gunLowered);
    g.in.move = {0, 0};
    g.in.sprint = g.in.aim = false;
    g.step(12);
    CHECK_FALSE(g.sim.stimming());
    CHECK(g.sim.motor().stamina() == doctest::Approx(g.tuning.move.staminaMax));
    CHECK(g.count(Fx::BandageStart) == 1);
    CHECK(g.count(Fx::BandageDone) == 1);
}

TEST_CASE("sim: what stops a stim, which is then used up for nothing") {
    using Press = bool PlayerInput::*;
    const Press stops[] = {&PlayerInput::firePressed, &PlayerInput::jumpPressed, &PlayerInput::rollPressed, &PlayerInput::reloadPressed, &PlayerInput::stimPressed, &PlayerInput::healPressed};
    for (size_t i = 0; i < std::size(stops) + 1; ++i) {
        CAPTURE(i);
        Game g;
        g.tuning.move.staminaRefill = 0.0f;
        g.sim.start(Area::Course);
        g.step(20);
        Sim::Supplies has = g.sim.supplies();
        has.stims = 1;
        g.sim.supply(has);
        g.sim.setHealth(50.0f);
        g.sim.motor().setStamina(40.0f);
        g.in.stimPressed = true;
        g.step(45);
        REQUIRE(g.sim.stimming());
        if (i < std::size(stops)) g.in.*stops[i] = true;
        else g.in.selectWeapon = kScupper;
        g.step(2);
        CHECK_FALSE(g.sim.stimming());
        CHECK(g.sim.stims() == 0);
        g.step(100);
        CHECK(g.sim.motor().stamina() <= 40.0f);
        CHECK(g.count(Fx::BandageDone) == 0);
        // H goes on to a bandage: one pair of hands, one of them at a time.
        CHECK(g.sim.bandaging() == (i == 5));
        g.in.stimPressed = true;
        g.step();
        CHECK(g.sim.notice == "No stims left");
    }
}

TEST_CASE("sim: the gun waits for a roll and for a bandage") {
    Game g;
    g.sim.start(Area::Range);
    g.step(20);
    const int full = g.sim.guns().ammo();
    // Trigger held all the way through: the first shot comes 0.2 s after the roll.
    g.in.rollPressed = true;
    g.step();
    REQUIRE(g.sim.motor().state() == MoveState::Roll);
    g.in.fireHeld = true;
    int rolling = 0, after = 0;
    while (g.sim.motor().state() == MoveState::Roll) {
        g.step();
        ++rolling;
        CHECK(g.sim.guns().ammo() == full);
    }
    while (g.sim.guns().ammo() == full && after < 60) {
        g.step();
        ++after;
    }
    CHECK(rolling >= 34);
    CHECK(static_cast<float>(after) * kDt == doctest::Approx(0.2f).epsilon(0.12));
    g.in.fireHeld = false;

    g.sim.setHealth(80.0f);
    g.in.healPressed = true;
    g.step(30);
    REQUIRE(g.sim.bandaging());
    const int left = g.sim.guns().ammo();
    g.in.fireHeld = true; // held only: the bandage goes on
    g.step(30);
    CHECK(g.sim.bandaging());
    CHECK(g.sim.guns().ammo() == left);
}

TEST_CASE("sim: bandages lie in the yard, can be carried up to a limit and come back") {
    Game g;
    g.sim.start(Area::Pen);
    const auto& spots = g.sim.yard().bandageSpots;
    REQUIRE(spots.size() >= 4);
    const auto visit = [&](size_t i) {
        g.sim.motor().teleport(spots[i]);
        g.step(3);
    };
    visit(0);
    CHECK(g.sim.bandages() == 3);
    CHECK_FALSE(g.sim.bandageAt(0));
    visit(0);
    CHECK(g.sim.bandages() == 3);
    visit(3);
    CHECK(g.sim.bandages() == 4);
    visit(4);
    CHECK(g.sim.bandages() == 4); // full: it stays there
    CHECK(g.sim.bandageAt(4));
    CHECK(g.count(Fx::PickUp) == 2);
    g.sim.motor().teleport({-54, 0, 17});
    g.step(60 * 19);
    CHECK_FALSE(g.sim.bandageAt(0));
    g.step(60 * 2);
    CHECK(g.sim.bandageAt(0));
}

TEST_CASE("sim: plates, targets and the arena come back") {
    Game g;
    g.sim.start(Area::Range);
    const auto alive = [&](RobotKind k) {
        int n = 0;
        for (const auto& r : g.sim.robots()) n += r->kind() == k && !r->dead();
        return n;
    };
    CHECK(alive(RobotKind::RackPlate) == 4);
    CHECK(alive(RobotKind::Board) == 4);
    g.in.selectWeapon = kScupper;
    g.step(60);
    g.sim.motor().teleport({-47.0f, 0, -34.6f});
    for (int i = 0; i < 200 && alive(RobotKind::RackPlate) == 4; ++i) {
        g.aimAt(g.sim.yard().plateSpots[0]);
        g.in.firePressed = i % 60 == 0;
        g.step();
    }
    CHECK(alive(RobotKind::RackPlate) == 3);
    CHECK(g.count(Fx::PlateBreak) == 1);
    g.step(150);
    CHECK(alive(RobotKind::RackPlate) == 4);
}

TEST_CASE("sim: ten minutes of a bot running about breaks nothing") {
    Game g;
    std::mt19937 rng(3);
    auto pick = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    int falls = 0, bad = 0;
    for (int area = 0; area < static_cast<int>(Area::Count); ++area) {
        g.sim.start(static_cast<Area>(area));
        for (int i = 0; i < 60 * 24; ++i) {
            if (i % 40 == 0) {
                g.sim.setLook(g.sim.yaw() + pick(-0.7f, 0.7f), pick(-0.3f, 0.3f));
                g.in.move = {pick(-0.4f, 0.4f), pick(0.3f, 1.0f)};
                g.in.sprint = pick(0, 1) < 0.5f;
                g.in.jumpHeld = g.in.jumpPressed = pick(0, 1) < 0.4f;
                g.in.crouchPressed = pick(0, 1) < 0.2f;
                g.in.rollPressed = pick(0, 1) < 0.15f;
                g.in.healPressed = pick(0, 1) < 0.15f;
                g.in.fireHeld = g.in.firePressed = pick(0, 1) < 0.4f;
                g.in.aim = pick(0, 1) < 0.3f;
                if (pick(0, 1) < 0.1f) g.in.selectWeapon = static_cast<int>(pick(0, 2.99f));
            }
            g.step();
            g.in.crouchPressed = false;
            const vec3 f = g.sim.motor().feet();
            falls += f.y < -2.6f || std::abs(f.x) > 60.5f || f.z > 70.5f || (f.z > 40.5f && std::abs(f.x) > 22.5f) || f.z < -90.5f; // the outer walls
            bad += !std::isfinite(f.x + f.y + f.z + g.sim.yaw() + g.sim.pitch());
        }
    }
    CHECK(falls == 0);
    CHECK(bad == 0);
    CHECK(g.sim.bullets().size() < 200);
}

TEST_CASE("sim: values typed into a file stay within their sliders' ranges") {
    Tuning t;
    CHECK(parseTuning(t, "movement", R"({"Camera": {"Field Of View": 0}, "Movement": {"Slide Time": -3}})"));
    CHECK(t.camera.fov == doctest::Approx(50.0f));
    CHECK(t.move.slideTime == doctest::Approx(0.2f));
    CHECK(parseTuning(t, "weapons", R"({"SCUPPER": {"Pellets": 0, "Damage": 12}})"));
    CHECK(t.weapons[kScupper].pellets == 1);
    CHECK(t.weapons[kScupper].damage == doctest::Approx(12.0f));
    std::string error;
    CHECK_FALSE(parseTuning(t, "weapons", "{ \"SCUPPER\": ", &error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("sim: the shipped numbers are the design's") {
    Tuning defaults, loaded;
    loaded.move.jogSpeed = 1.0f;
    loaded.weapons[0].damage = 1.0f;
    loaded.robots.droverCore = 1.0f;
    for (const char* file : {"movement", "weapons", "robots", "gadgets"}) {
        std::ifstream in(std::string(WL_DATA_DIR) + "/" + file + ".json");
        REQUIRE(in.good());
        std::stringstream text;
        text << in.rdbuf();
        std::string error;
        CHECK_MESSAGE(parseTuning(loaded, file, text.str(), &error), error);
        CHECK(writeTuning(loaded, file) == writeTuning(defaults, file));
    }
}

TEST_CASE("sim: a Picker's pulses hit you standing, not in the air, on a ledge or behind cover") {
    Game g;
    g.sim.start(Area::Course);
    const vec3 at(-20.0f, 0.0f, -35.0f);
    const auto fire = [&](float ahead) { // the whole burst, from 5 m off
        const vec3 from = at + vec3(5, 0, 0);
        for (const float side : {-1.0f, 1.0f})
            for (const float slot : {-0.075f, 0.0f, 0.075f}) g.sim.context().pulse(from + vec3(-0.554f, 0.4375f + slot, 0.198f * side), {-1, 0, 0}, 4.0f, 0.44f + slot);
        g.step(static_cast<int>(ahead));
    };
    const auto box = [&](const vec3& where, const vec3& size) {
        const Entity e = g.world.create(Transform{where, quat(1, 0, 0, 0), size});
        g.world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        g.world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        g.physics.sync();
    };
    const auto lost = [&] { return g.tuning.health.health - g.sim.health(); };
    SUBCASE("standing: all six") {
        g.sim.motor().teleport(at);
        g.step(5);
        fire(40);
        CHECK(lost() == doctest::Approx(24.0f));
    }
    SUBCASE("a step to the side")  {
        g.sim.motor().teleport(at + vec3(0, 0, 0.7f));
        g.step(5);
        fire(40);
        CHECK(lost() == 0.0f);
    }
    SUBCASE("in the air") {
        g.sim.motor().teleport(at);
        g.step(5);
        g.in.jumpPressed = true;
        g.step(8);
        fire(40);
        CHECK(lost() == 0.0f);
    }
    SUBCASE("on a ledge of 0.6 m") {
        box(at + vec3(0, 0.3f, 0), {2, 0.6f, 2});
        g.sim.motor().teleport(at + vec3(0, 0.62f, 0));
        g.step(20);
        fire(40);
        CHECK(lost() == 0.0f);
    }
    SUBCASE("behind cover of 0.6 m") {
        box(at + vec3(1.0f, 0.3f, 0), {0.4f, 0.6f, 2.6f});
        g.sim.motor().teleport(at);
        g.step(20);
        fire(40);
        CHECK(lost() == 0.0f);
    }
    SUBCASE("farther off: they do not stop in the air") {
        g.sim.motor().teleport(at - vec3(4.5f, 0, 0));
        g.step(5);
        fire(100);
        CHECK(lost() == doctest::Approx(24.0f));
        CHECK(g.sim.bullets().empty());
    }
}

TEST_CASE("sim: a Picker's burst hits you when you stand, and a run to the side beats it") {
    struct Row { const char* how; vec2 move; bool aims, sprints; };
    float each[4] = {};
    const Row rows[] = {{"stands", {0, 0}, false, false}, {"walks aiming", {1, 0}, true, false}, {"jogs", {1, 0}, false, false}, {"sprints", {1, 0}, false, true}};
    for (size_t i = 0; i < 4; ++i) {
        Game g;
        g.sim.setGuests({RobotKind::Picker});
        g.sim.start(Area::Arena);
        g.sim.motor().teleport({28, 0, -9});
        const Robot& p = g.robot(RobotKind::Picker);
        const_cast<Robot&>(p).attend(g.sim.context(), {28, 0, -9});
        float lost = 0.0f, side = 1.0f;
        int bursts = 0;
        for (int k = 0; k < 40 * 60; ++k) {
            const vec3 d = p.position() - g.sim.motor().feet();
            g.sim.setLook(std::atan2(-d.x, -d.z), -0.1f);
            if (p.leaving() && p.bursts() > bursts) bursts = p.bursts(), side = -side; // the other way next time, so that it stays off the walls
            g.in.move = rows[i].move * (p.threatens() ? side : 0.0f); // it moves when it is warned
            g.in.aim = rows[i].aims, g.in.sprint = rows[i].sprints;
            const float before = g.sim.health();
            g.step();
            lost += std::max(before - g.sim.health(), 0.0f);
            g.sim.setHealth(100.0f);
        }
        each[i] = lost / static_cast<float>(std::max(bursts, 1));
        MESSAGE("who " << std::string(rows[i].how) << " loses " << each[i] << " to a burst, " << bursts << " bursts in 40 s");
        CHECK(bursts >= 4);
    }
    CHECK(each[0] > 15.0f);
    CHECK(each[2] < 4.0f);
    CHECK(each[3] < 2.0f);
}

TEST_CASE("sim: the rail gun goes through sheet metal, not concrete, and shells land where they are marked") {
    Game g;
    g.sim.start(Area::Heavy);
    const auto lost = [&] { return g.tuning.health.health - g.sim.health(); };
    const auto rail = [&](const vec3& from, const vec3& at) { g.sim.context().rail(from, glm::normalize(at - from), 70.0f, 150.0f); };
    SUBCASE("in the open") {
        g.sim.motor().teleport({50, 0, -46});
        g.step(3);
        rail({30, 1.86f, -46}, {50, 1.1f, -46});
        CHECK(lost() == doctest::Approx(70.0f));
    }
    SUBCASE("a step to the side of the line") {
        g.sim.motor().teleport({50, 0, -46});
        g.step(3);
        rail({30, 1.86f, -46}, {50, 1.1f, -46.8f});
        CHECK(lost() == 0.0f);
    }
    SUBCASE("behind the sheet") { // x 37 to 40, z -71 to -70.9
        g.sim.motor().teleport({38.5f, 0, -70.0f});
        g.step(3);
        rail({38.5f, 1.86f, -86}, {38.5f, 1.1f, -70});
        CHECK(lost() == doctest::Approx(70.0f));
    }
    SUBCASE("behind concrete") { // x 41 to 44, z -60 to -56, 2.5 m high
        g.sim.motor().teleport({42.5f, 0, -55.2f});
        g.step(3);
        rail({42.5f, 1.86f, -70}, {42.5f, 1.1f, -55.2f});
        CHECK(lost() == 0.0f);
    }
    SUBCASE("a shell hurts within three metres, after 1.2 s") {
        g.sim.motor().teleport({50, 0, -46});
        g.step(3);
        g.sim.context().lob({30, 2, -60}, {48, 0, -46}, 1.2f, 40.0f, 3.0f);
        REQUIRE(g.sim.shells().size() == 1);
        g.step(70);
        CHECK(lost() == 0.0f);
        g.step(4);
        CHECK(lost() == doctest::Approx(40.0f));
        CHECK(g.sim.shells().empty());
        g.sim.context().lob({30, 2, -60}, {46.5f, 0, -46}, 1.2f, 40.0f, 3.0f);
        g.step(80);
        CHECK(lost() == doctest::Approx(40.0f)); // 3.5 m off
    }
}

TEST_CASE("sim: you can drop onto the Bulwark's roof and stand there") {
    Game g;
    g.sim.start(Area::Heavy);
    const Robot& b = g.robot(RobotKind::Bulwark);
    g.sim.motor().teleport(b.position() + vec3(0, 2.6f, 0) - yawForward(b.yaw()) * 1.0f); // over the back
    g.step(40);
    const float up = g.sim.motor().feet().y;
    CHECK(up > 1.5f);
    CHECK(up < 1.75f);
}

TEST_CASE("sim: what lies on a wreck falls down when the wreck is taken away") {
    int held = 0;
    for (const Area area : {Area::Heavy, Area::Pen})
        for (int turn = 0; turn < 6; ++turn) {
            CAPTURE(static_cast<int>(area));
            CAPTURE(turn);
            Game g;
            g.sim.start(area);
            g.step(30 + 40 * turn); // another spot and another random fall each time
            // The robot of this area: there is a second Drover in the arena.
            const RobotKind kind = area == Area::Heavy ? RobotKind::Bulwark : RobotKind::Drover;
            const vec3 home = area == Area::Heavy ? g.sim.yard().heavyRoute[0] : g.sim.yard().penRoute[3];
            const auto nearest = std::min_element(g.sim.robots().begin(), g.sim.robots().end(), [&](const auto& a, const auto& b) {
                const auto away = [&](const Robot& o) { return o.kind() == kind ? glm::length(o.position() - home) : 1.0e9f; };
                return away(*a) < away(*b);
            });
            Robot& r = **nearest;
            REQUIRE(r.kind() == kind);
            const int id = r.id();
            const char* vent = area == Area::Heavy ? "weak_radiator_roof" : "weak_vent";
            r.hit(g.sim.context(), kNullEntity, r.body().find(turn % 2 ? vent : "body"), 5000.0f, 1.0f, r.position() + vec3(0, 1.2f, 0), {1, 0, 0});
            const auto there = [&] { return std::any_of(g.sim.robots().begin(), g.sim.robots().end(), [&](const auto& o) { return o->id() == id; }); };
            int steps = 0;
            std::vector<std::pair<Entity, float>> before;
            while (there() && steps++ < 1200) {
                before.clear();
                for (auto [e, debris, t] : g.world.view<Debris, Transform>().each())
                    if (debris.life > 2.0f) before.emplace_back(e, t.position.y);
                g.step();
            }
            REQUIRE_FALSE(there());
            g.step(75);
            // Nothing hangs in the air: straight below each piece is the floor, a block of cover or another piece.
            for (const auto& [e, high] : before) {
                if (!g.world.valid(e) || !g.world.has<RigidBody>(e)) continue;
                const Transform& t = g.world.get<Transform>(e);
                held += high - t.position.y > 0.15f;
                CAPTURE(high);
                CAPTURE(t.position.y);
                CAPTURE(t.scale.x);
                const RayHit below = g.physics.raycast(Ray{t.position, vec3(0, -1, 0)}, 5.0f, kLayerWorld);
                const float reach = 0.5f * glm::length(t.scale) + 0.05f;
                bool onAnother = false; // a turret's gun or a wheel lies up to a metre high
                for (int i = 0; i < 64 && !onAnother; ++i) {
                    const vec3 from = t.position + 0.9f * reach * vec3(static_cast<float>(i % 8) / 3.5f - 1.0f, 0.0f, static_cast<float>(i / 8) / 3.5f - 1.0f);
                    const RayHit on = g.physics.raycast(Ray{from - vec3(0, 0.01f, 0), vec3(0, -1, 0)}, reach, kLayerDebris);
                    onAnother = on && on.entity != e;
                }
                CHECK((onAnother || t.position.y - (below ? below.point.y : 0.0f) < reach));
                CHECK_FALSE((high > 0.6f && std::abs(high - t.position.y) < 0.01f && g.physics.sleeping(e)));
            }
        }
    MESSAGE(held << " pieces dropped when their wreck went");
    CHECK(held > 0);
}

} // namespace wl
