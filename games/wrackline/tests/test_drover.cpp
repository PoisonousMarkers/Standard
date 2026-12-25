#include "Fight.h"
#include "render/Model.h"

using namespace wl;

namespace {
Robot& drover(Fight& f) { return *f.robots.front(); }
vec3 at(const Fight& f, Entity e) { return vec3(f.world.worldMatrix(e)[3]); }
} // namespace

TEST_CASE("a Drover on patrol drives its round, stops and opens its louvres") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, f.yard.penRoute[0], 0.0f, f.yard.pen, f.yard.penRoute);
    std::vector<bool> visited(f.yard.penRoute.size());
    float fastest = 0.0f, sideways = 0.0f, open = 0.0f;
    vec3 before = d.position();
    for (float t = 0; t < 110.0f; t += kDt) {
        f.step();
        for (size_t i = 0; i < visited.size(); ++i)
            if (flat(d.position(), f.yard.penRoute[i]) < 1.0f) visited[i] = true;
        const vec3 v = (d.position() - before) / kDt;
        before = d.position();
        fastest = std::max(fastest, flat(v, vec3(0.0f)));
        const vec3 local = glm::inverse(f.world.get<Transform>(d.root()).rotation) * v;
        sideways = std::max(sideways, std::abs(local.x));
        open += d.louvre() > 0.9f ? kDt : 0.0f;
        CHECK_UNARY(f.yard.pen.contains(d.position()));
    }
    MESSAGE("fastest " << fastest << " m/s, sideways " << sideways << " m/s, louvres open " << open << " s of 110");
    for (const bool v : visited) CHECK(v);
    CHECK(fastest < 2.1f);
    CHECK(fastest > 1.8f);
    CHECK(sideways < 0.45f); // wheels don't slide, except along a wall
    CHECK(open > 12.0f);
    CHECK(d.mood() == Mood::Working);
    CHECK(f.shots.empty());
}

TEST_CASE("a Drover's wheels stand on the ground and turn as far as it drives") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    f.run(1.0f);
    const Chassis& c = *d.chassis();
    REQUIRE(c.legs().size() == 4);
    for (const Chassis::Leg& leg : c.legs()) CHECK(at(f, leg.wheel).y == doctest::Approx(0.25f).epsilon(0.03));
    d.alert(f.ctx, {-22, 0, -37});
    f.run(2.0f);
    const vec3 from = d.position();
    float turned = 0.0f, last = c.legs()[0].spin;
    for (int i = 0; i < 60; ++i) {
        f.step();
        turned += std::remainder(c.legs()[0].spin - last, math::kTau);
        last = c.legs()[0].spin;
    }
    const float metres = flat(from, d.position());
    CHECK(metres > 2.0f);
    CHECK(-turned * 0.25f == doctest::Approx(metres).epsilon(0.03)); // top toward the front
}

TEST_CASE("a Drover climbs a low step and a ramp, with every wheel down") {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    const auto box = [&](const vec3& min, const vec3& max, const quat& turn = quat(1, 0, 0, 0)) {
        const Entity e = world.create(Transform{0.5f * (min + max), turn, max - min});
        world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    };
    box({-20, -1, -20}, {20, 0, 20});
    box({-5, 0, -14}, {5, 0.35f, -4});
    physics.sync();
    NavMeshSettings s = Yard::navigation();
    REQUIRE(nav.build(s));
    ChassisSpec spec;
    spec.hull = {0, 0.865f, 0};
    for (const float x : {-1.0f, 1.0f})
        for (const float z : {-1.0f, 1.0f}) spec.wheels.push_back({"W", {0.357f * x, 0.843f, 0.365f * z}, {0.5885f * x, 0.704f, 0.6f * z}, {0.6f * x, 0.25f, 0.67f * z}});
    const Entity root = world.create(Transform{{0, 0, 4}});
    Chassis c;
    c.build(world, root, spec);
    vec3 position{0, 0, 4};
    float yaw = 0.0f, worst = 0.0f;
    c.go(nav, position, {0, 0.35f, -9}, 3.0f, false);
    for (int i = 0; i < 60 * 12 && c.going(); ++i) {
        c.step(world, physics, nav, position, yaw, 1.05f, 5.0f, kDt);
        Transform& t = world.get<Transform>(root);
        t.position = position;
        t.rotation = glm::angleAxis(yaw, math::kUp);
        worst = std::max(worst, std::abs(world.get<Transform>(c.hull()).position.y - 0.865f));
    }
    CHECK(position.z < -8.0f);
    CHECK(position.y == doctest::Approx(0.35f).epsilon(0.05));
    CHECK(worst < 0.15f);
    for (const Chassis::Leg& leg : c.legs()) CHECK(vec3(world.worldMatrix(leg.wheel)[3]).y == doctest::Approx(0.60f).epsilon(0.05));
}

TEST_CASE("a Drover hears steps and gunfire, until its mast is gone") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
    const vec3 noise{-27, 0, -18};
    f.step();
    f.ctx.noises.push_back({noise, 5.0f, false}); // too quiet to carry
    f.step();
    CHECK(d.mood() == Mood::Working);
    f.ctx.noises.push_back({noise, 18.0f, false});
    f.step();
    CHECK(d.mood() == Mood::Curious);
    CHECK(f.until([&] { return flat(d.position(), noise) < 2.0f; }, 7.9f) > 0.0f); // goes to look
    CHECK(f.until([&] { return d.mood() == Mood::Working; }, 10.0f) >= 0.0f);
    CHECK(f.time == doctest::Approx(8.0f).epsilon(0.05));
    f.ctx.noises.push_back({noise, 180.0f, true});
    f.step();
    CHECK(d.mood() == Mood::Searching);
    CHECK(f.until([&] { return d.mood() == Mood::Working; }, 30.0f) == doctest::Approx(20.0f).epsilon(0.03));
    CHECK(f.shots.empty());
    CHECK(f.hit(d, "part_mast", 45).partBroke);
    f.until([&] { return d.mood() == Mood::Working; }, 30.0f); // being hit made it look
    f.ctx.noises.push_back({noise, 180.0f, true});
    f.step();
    CHECK(d.mood() == Mood::Working);
}

TEST_CASE("a Drover notices sooner up close, later when you crouch, and close behind it") {
    auto notice = [](float metres, bool crouched, bool blind = false) {
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-46, 0, -37}, kEast, kOpen); // past the plate rack
        if (blind) {
            f.hit(d, "part_mast", 45);
            f.until([&] { return d.mood() == Mood::Working; }, 30.0f);
            f.run(1.0f); // it has turned as it looked for whoever that was
        }
        f.me.feet = d.position() + yawForward(d.yaw()) * metres;
        f.me.crouched = crouched;
        if (crouched) f.me.height = 1.2f;
        return f.until([&] { return d.mood() == Mood::Hostile; }, 5.0f);
    };
    const float near = notice(5, false), middle = notice(25, false), low = notice(25, true);
    MESSAGE("5 m " << near << " s, 25 m " << middle << " s, 25 m crouched " << low << " s, behind " << notice(-5, false) << " s");
    CHECK(near == doctest::Approx(0.4f).epsilon(0.1));
    CHECK(middle == doctest::Approx(1.45f).epsilon(0.3)); // the turret sweeps: not always looking
    CHECK(low > 1.6f * middle);
    CHECK(notice(50, false) < 0.0f);         // out of range
    CHECK(notice(-5, false) >= 0.0f);        // senses you behind it
    CHECK(notice(-5, true) < 0.0f);          // unless you crouch
    CHECK(notice(-10, false) < 0.0f);        // or stay further off
    CHECK(notice(-5, false, true) < 0.0f);   // or its mast is gone
    CHECK(notice(25, false, true) < 0.0f);   // which leaves it 20 m of sight
}

TEST_CASE("a Drover spins up, fires twelve, and after two bursts dashes off with its louvres open") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-46, 0, -33}, kEast, kOpen);
    f.me.feet = {-28, 0, -34};
    float open = 0.0f, fastest = 0.0f, firing = 0.0f; // metres a second, the last at each shot
    int opened = 0;
    bool was = false;
    vec3 before = d.position();
    for (float t = 0; t < 40.0f; t += kDt) {
        f.step();
        const float speed = flat(before, d.position()) / kDt;
        before = d.position();
        fastest = std::max(fastest, speed);
        if (!f.shots.empty() && f.shots.back().time > f.time - 1.5f * kDt) firing = std::max(firing, speed);
        const bool now = d.louvre() > 0.5f;
        opened += now && !was;
        was = now;
        open += now ? kDt : 0.0f;
    }
    REQUIRE(d.mood() == Mood::Hostile);
    REQUIRE(f.shots.size() >= 72);
    std::vector<float> warnings, bursts;
    for (const auto& [t, e] : f.log)
        if (e == Fx::BarrelsSpin) warnings.push_back(t);
    for (size_t i = 0; i < f.shots.size(); ++i)
        if (i == 0 || f.shots[i].time - f.shots[i - 1].time > 0.5f) bursts.push_back(f.shots[i].time);
    REQUIRE(warnings.size() >= bursts.size());
    for (size_t i = 0; i < bursts.size(); ++i) CHECK(bursts[i] - warnings[i] == doctest::Approx(0.6f).epsilon(0.06));
    CHECK(bursts[1] - bursts[0] == doctest::Approx(1.6f).epsilon(0.15));
    for (size_t i = 0; i + 12 <= f.shots.size(); i += 12) {
        CHECK(f.shots[i + 11].time - f.shots[i].time == doctest::Approx(0.3f).epsilon(0.06)); // as long as the old four
        float damage = 0.0f;
        for (size_t k = i; k < i + 12; ++k) damage += f.shots[k].damage;
        CHECK(damage == doctest::Approx(36.0f));
    }
    int near = 0;
    for (const Fight::Shot& s : f.shots) {
        const vec3 to = f.me.chest() - s.from;
        near += glm::length(to - s.direction * glm::dot(to, s.direction)) < 0.45f;
    }
    CHECK(near > static_cast<int>(f.shots.size()) * 9 / 10); // close to a player who stands still
    MESSAGE(bursts.size() << " bursts in 40 s, louvres opened " << opened << " times for " << open << " s, fastest " << fastest << " m/s, while firing " << firing);
    CHECK(opened >= d.bursts() / 2 - 1);
    CHECK(open / static_cast<float>(std::max(opened, 1)) == doctest::Approx(3.1f).epsilon(0.1));
    CHECK(fastest > 3.5f);
    CHECK(fastest < 5.7f);
    CHECK(firing < 2.3f);
}

TEST_CASE("a Drover's turret cannot keep up with someone sprinting round it") {
    auto missed = [](float radius, float speed) {
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-6, 0, -20}, kEast, Zone{{-7, -21}, {-5, -19}}); // the open middle
        f.me.feet = d.position() + vec3(radius, 0, 0);
        f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f);
        float a = 0.0f, worst = 0.0f;
        for (float t = 0; t < 4.0f; t += kDt) {
            a += speed / radius * kDt;
            f.me.velocity = vec3(0.0f);
            f.me.feet = d.position() + vec3(std::cos(a) * radius, 0, std::sin(a) * radius);
            f.step();
            const vec3 to = glm::normalize(f.me.feet - d.position());
            worst = std::max(worst, std::acos(math::clamp(glm::dot(to, d.facing()), -1.0f, 1.0f)));
        }
        return glm::degrees(worst);
    };
    const float close = missed(4.0f, 6.6f), far = missed(9.0f, 6.6f);
    MESSAGE("behind by " << close << " degrees at 4 m, " << far << " at 9 m");
    CHECK(close > 60.0f);
    CHECK(far < 30.0f);
}

TEST_CASE("a fighting Drover keeps its distance and stays home") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, kEast, f.yard.pen, f.yard.penRoute);
    f.me.feet = {-24, 0, -13};
    REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f) >= 0.0f);
    f.run(6.0f);
    int moves = 0, steps = 0, good = 0;
    bool moving = false;
    vec3 before = d.position();
    for (float t = 0; t < 60.0f; t += kDt) {
        f.step();
        const float speed = flat(before, d.position()) / kDt;
        before = d.position();
        if (speed > 2.8f && !moving) ++moves;
        moving = moving ? speed > 1.0f : speed > 2.8f;
        const float gap = flat(d.position(), f.me.feet);
        ++steps;
        good += gap > 9.5f && gap < 27.0f;
        CHECK_UNARY(f.yard.pen.contains(d.position()));
    }
    MESSAGE(moves << " dashes, " << d.bursts() << " bursts, right distance " << 100 * good / steps << "%");
    CHECK(moves >= 5);
    CHECK(d.bursts() >= 8);
    CHECK(good > steps * 7 / 10);
}

TEST_CASE("a Drover loses you after six seconds and gives up after twenty") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, kEast, f.yard.pen, f.yard.penRoute);
    f.me.feet = {-24, 0, -13};
    REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f) >= 0.0f);
    f.me.feet = {0, 0, 38};
    const float lost = f.until([&] { return d.mood() != Mood::Hostile; }, 10.0f);
    CHECK(d.mood() == Mood::Searching);
    CHECK(lost == doctest::Approx(6.0f).epsilon(0.03));
    CHECK(f.until([&] { return flat(d.position(), {-24, 0, -13}) < 2.5f; }, 19.0f) >= 0.0f); // looks where it last saw you
    CHECK(f.until([&] { return d.mood() == Mood::Working; }, 25.0f) >= 0.0f);
}

TEST_CASE("a searching Drover goes to each new shot it hears") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, f.yard.penRoute[3], 0.0f, f.yard.pen, f.yard.penRoute);
    f.run(0.5f);
    for (const vec3& shot : {vec3(-48, 0, -24), vec3(-26, 0, -4), vec3(-48, 0, -2)}) {
        f.ctx.noises.push_back({shot, 180.0f, true});
        f.step();
        CHECK(d.mood() == Mood::Searching);
        INFO("shot at ", shot.x, ", ", shot.z);
        CHECK(f.until([&] { return flat(d.position(), shot) < 2.5f; }, 19.0f) >= 0.0f);
        f.run(1.0f);
    }
}

TEST_CASE("shut louvres are armour, open ones leave the radiator bare") {
    Fight f;
    Robot& d = f.add(RobotKind::Dummy, {-30, 0, -34}, kEast, kOpen); // facing +X
    d.hold(0.0f, 0.0f, false);
    f.run(0.5f);
    auto look = [&](const vec3& from, const vec3& to) -> std::string {
        const vec3 v = to - from;
        const RayHit h = f.physics.raycast(Ray{from, glm::normalize(v)}, glm::length(v) + 1.0f, kLayerRobotPart);
        const HitShape* s = h ? f.world.tryGet<HitShape>(h.entity) : nullptr;
        return s ? d.body().parts[static_cast<size_t>(s->part)].name : "nothing";
    };
    const vec3 back(-36, 0.86f, -34), front(-24, 0.89f, -34), middle(-30, 0.87f, -34);
    CHECK(look(back, middle) == "plate_hull_B");
    CHECK(look(front, middle) == "plate_hull_F");
    CHECK(look({-24, 1.17f, -34}, {-30, 1.17f, -34}) == "part_gun");
    CHECK(look({-30, 0.92f, -40}, {-30, 0.92f, -34}) == "plate_hull_L"); // facing +X, its left is -Z
    CHECK(look({-30, 0.92f, -28}, {-30, 0.92f, -34}) == "plate_hull_R");
    CHECK(look({-30, 1.17f, -40}, {-30, 1.17f, -34}) == "plate_turret_L");
    CHECK(look({-24, 1.40f, -34}, {-30, 1.40f, -34}) == "part_mast");
    CHECK(look({-29.33f, 0.2f, -40}, {-29.33f, 0.2f, -34}) == "part_wheel_FL");
    CHECK(look({-30, 0.3f, -40}, {-30, 0.3f, -34}) == "nothing"); // under it, between the wheels
    CHECK(look({-24, 2.0f, -34}, {-30, 2.0f, -34}) == "nothing");
    d.hold(0.0f, 0.0f, true);
    f.run(0.6f);
    CHECK(d.louvre() == 1.0f);
    CHECK(look(back, middle) == "weak_vent");
    d.hold(0.0f, 0.0f, false);
    f.run(0.8f);
    CHECK(look(back, middle) == "plate_hull_B");
    CHECK(f.hit(d, "plate_hull_B", 65).plateBroke); // shot off: bare for good
    f.run(0.2f);
    CHECK(look(back, middle) == "weak_vent");
}

TEST_CASE("plates and wheels come off as real objects") {
    Fight f;
    Robot& d = f.add(RobotKind::Dummy, {-30, 0, -13}, 0.0f, f.yard.pen);
    f.step();
    CHECK(f.hit(d, "plate_hull_F", 80).kind == PartKind::Plate);
    CHECK(f.debris() == 0);
    CHECK(d.body().core == doctest::Approx(240.0f));
    CHECK(f.hit(d, "plate_hull_F", 20).plateBroke);
    f.step();
    CHECK(f.debris() == 0); // shakes on its bracket first
    f.run(0.4f);
    CHECK(f.debris() == 1);
    CHECK(f.count(Fx::Tear) == 1);
    CHECK(f.count(Fx::PlateBreak) == 1);
    CHECK(f.hit(d, "plate_hull_F", 20).damage == doctest::Approx(20.0f)); // bare now
    CHECK(f.hit(d, "part_wheel_RL", 75).partBroke);
    CHECK(d.chassis()->lost() == 0); // the leg comes down when the wheel is off
    f.run(2.0f);
    CHECK(f.debris() == 2);
    CHECK(d.chassis()->lost() == 1);
    for (auto e : f.world.registry().view<Debris, Transform>()) {
        const vec3 p = f.world.get<Transform>(e).position;
        CHECK(p.y > -0.1f);
        CHECK(p.y < 0.6f); // it fell to the floor
    }
}

TEST_CASE("a Drover without its gun rams: step aside or up") {
    auto ram = [](int dodge) { // 0 stand still, 1 step aside in the warning, 2 stand on a half metre block
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-46, 0, -34}, kEast, kOpen);
        f.me.feet = {-34, dodge == 2 ? 0.5f : 0.0f, -34};
        f.until([&] { return d.mood() == Mood::Hostile; }, 3.0f);
        CHECK(f.hit(d, "part_gun", 120).partBroke);
        CHECK(d.disarmed());
        const size_t fired = f.shots.size();
        const int before = f.count(Fx::RobotWarning);
        CHECK(f.until([&] { return f.count(Fx::RobotWarning) > before; }, 12.0f) >= 0.0f);
        const float warned = f.time;
        f.run(0.4f);
        if (dodge == 1) f.me.feet.z += 3.2f;
        float open = 0.0f, fastest = 0.0f;
        vec3 was = d.position();
        while (f.time < warned + 5.0f && f.hurt <= 0.0f && open < 0.5f) {
            f.step();
            fastest = std::max(fastest, flat(was, d.position()) / kDt);
            was = d.position();
            open = std::max(open, d.louvre());
        }
        CHECK(f.time - warned > 0.9f);
        CHECK(f.shots.size() == fired);
        if (dodge != 0) CHECK(open >= 0.5f); // spent, and open to you
        MESSAGE("dodge " << dodge << ": hurt " << f.hurt << ", " << f.time - warned << " s after the warning, " << fastest << " m/s");
        return f.hurt;
    };
    CHECK(ram(0) == doctest::Approx(25.0f));
    CHECK(ram(1) == 0.0f);
    CHECK(ram(2) == 0.0f);
}

TEST_CASE("a Drover gets slower with every wheel it loses") {
    auto pace = [](int gone) {
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
        const char* wheels[] = {"part_wheel_FL", "part_wheel_RR"};
        for (int i = 0; i < gone; ++i) f.hit(d, wheels[i], 75);
        d.alert(f.ctx, {24, 0, -37});
        f.run(3.0f);
        const vec3 a = d.position();
        f.run(3.0f);
        return flat(a, d.position()) / 3.0f;
    };
    const float whole = pace(0), one = pace(1), two = pace(2);
    MESSAGE("whole " << whole << " m/s, one gone " << one << ", two gone " << two);
    CHECK(whole > 3.0f);
    CHECK(one == doctest::Approx(0.7f * whole).epsilon(0.08));
    CHECK(two == doctest::Approx(0.4f * whole).epsilon(0.08));
}

TEST_CASE("a dead Drover goes down leg by leg, comes apart and stays as a wreck") {
    for (const bool burst : {false, true}) { // through the hull, or through the radiator
        CAPTURE(burst);
        Fight f;
        Robot& d = f.add(RobotKind::Drover, {-33, 0, -13}, 0.0f, f.yard.pen, f.yard.penRoute);
        f.step();
        if (burst) {
            CHECK(f.hit(d, "weak_vent", 50).damage == doctest::Approx(125.0f)); // 2.5 times
            CHECK(f.hit(d, "weak_vent", 50).killed);
        } else {
            CHECK(f.hit(d, "body", 240).killed);
        }
        CHECK(d.dead());
        const auto hull = [&] { return at(f, d.chassis()->hull()).y; };
        const auto given = [&] { return std::count_if(d.chassis()->legs().begin(), d.chassis()->legs().end(), [](const Chassis::Leg& l) { return l.buckle > 0.0f; }); };
        CHECK(f.until([&] { return given() == 1; }, 1.0f) >= 0.0f); // one first
        CHECK(hull() > 0.75f);
        CHECK(f.until([&] { return f.count(Fx::RobotFall) == 1; }, 1.5f) >= 0.0f);
        CHECK(hull() < 0.45f);
        CHECK_FALSE(d.finished());
        f.run(1.1f);
        CHECK(d.finished());
        CHECK(d.louvre() == 1.0f);
        CHECK(f.count(Fx::RobotDown) == 1);
        CHECK(f.debris() >= 2); // the turret, and what the blow shook off
        CHECK(f.debris() <= 9);
        CHECK(hull() < 0.35f);
        CHECK(hull() > 0.15f); // on the ground, not in it
        const vec3 there = d.position();
        f.run(3.0f);
        for (auto e : f.world.registry().view<Debris, Transform>()) {
            const vec3 p = f.world.get<Transform>(e).position;
            CHECK(p.y > 0.0f);
            CHECK(p.y < 1.0f);
            CHECK(flat(p, there) < 5.0f);
        }
        CHECK(d.finishedFor() > 2.8f);
        CHECK(flat(there, d.position()) < 0.01f);
        CHECK(f.world.valid(d.root()));
        d.remove(f.ctx);
    }
}

TEST_CASE("drover.glb has the bones and pieces the game uses, where the game expects them") {
    const auto file = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/stage-03/drover.glb");
    REQUIRE(file);
    Fight f;
    Robot& d = f.add(RobotKind::Dummy, vec3(0.0f), 0.0f, kOpen);
    for (const BodyPart& p : d.body().parts) {
        if (p.kind == PartKind::Core) continue;
        CAPTURE(p.name);
        CHECK(std::any_of(file->parts.begin(), file->parts.end(), [&](const ModelData::Part& m) { return m.name == p.name; }));
    }
    std::vector<mat4> rest(file->skeleton.joints.size());
    int found = 0;
    for (size_t i = 0; i < rest.size(); ++i) {
        const Joint& j = file->skeleton.joints[i];
        rest[i] = (j.parent >= 0 ? rest[static_cast<size_t>(j.parent)] : mat4(1.0f)) * j.preTransform * j.rest.matrix();
        for (auto [e, name] : f.world.registry().view<Name>().each())
            if (name.value == j.name) {
                CAPTURE(j.name);
                CHECK(glm::length(vec3(rest[i][3]) - at(f, e)) < 0.005f);
                CHECK(glm::length(vec3(rest[i][0]) - vec3(1, 0, 0)) < 0.001f); // its axes are the model's
                CHECK(glm::length(vec3(rest[i][1]) - vec3(0, 1, 0)) < 0.001f);
                ++found;
            }
    }
    CHECK(found == 18); // hull, turret, gun, barrel, muzzle, louvre and three for each wheel
    // What bullets hit is as big as what you see.
    for (auto [e, hit, shape] : f.world.registry().view<HitShape, CollisionShape>().each()) {
        const BodyPart& p = d.body().parts[static_cast<size_t>(hit.part)];
        if (p.kind == PartKind::Core || p.name == "part_gun" || p.name == "part_mast") continue; // the gun is two boxes, the mast has aerials
        vec3 lo(1.0e9f), hi(-1.0e9f);
        for (const ModelData::Part& m : file->parts)
            if (m.name == p.name)
                for (const Vertex& v : m.mesh.vertices) {
                    lo = glm::min(lo, v.position);
                    hi = glm::max(hi, v.position);
                }
        CAPTURE(p.name);
        CHECK(glm::length(0.5f * (lo + hi) - at(f, e)) < 0.02f);
        CHECK(glm::length(hi - lo - f.world.get<Transform>(e).scale) < 0.04f);
    }
}
