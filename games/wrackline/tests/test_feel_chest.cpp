// The player at a container, a wreck and a bag: the body walks up to it on its own feet, the hands are on what they
// open, no door or lid goes through the figure, nothing jumps whenever it is broken off, and the rules stay the same.
#include "Containers.h"
#include "Feel.h"
#include "Loot.h"
#include "LootFiles.h"
#include <cmath>

namespace wl {

namespace {

struct Seen {
    float time = 0.0f;
    std::map<std::string, Transform> joints; // in the world
    SearchView at;
    vec3 feet{0.0f};
    bool sealed = true, moving = false;
    float open = 0.0f;
};

struct Script {
    std::string what = "case";
    vec2 from{0.0f, 1.1f};       // to the right of its middle and out from its front, as you stand before it
    float seconds = 3.0f, hz = 60.0f;
    float leave = 99.0f, close = 99.0f; // s after the press
    bool walk = true, left = false, fluid = true, told = true, steps = true; // told: the figure knows of it; steps: the body walks up
    int gun = kHalyard;
    float look = 0.0f;           // degrees off
};

const char* const kJoints[] = {"pelvis", "chest", "head", "shin_L", "shin_R", "foot_L", "foot_R", "arm_L", "arm_R", "fore_L", "fore_R", "hand_L", "hand_R", "grip1_L", "grip1_R"};

struct Chest {
    Feel f;
    LootData data = shippedLoot();
    Art looks; // only so that the lid is there; nobody draws it
    std::unique_ptr<Loot> loot;
    std::vector<Seen> seen;
    std::vector<std::pair<float, LootEvent>> events;

    Chest() {
        alignas(16) static char nothing[16];
        looks.cube = MeshRef(MeshRef{}, reinterpret_cast<Mesh*>(nothing));
        loot = std::make_unique<Loot>(f.world, f.physics, looks, data);
    }

    void run(const Script& s) {
        std::vector<Entity> others;
        for (auto [e, m] : f.world.registry().view<RobotModel>().each()) others.push_back(e);
        f.figure = PlayerModel{};
        f.figure.build(f.world, f.art);
        Entity body = kNullEntity;
        for (auto [e, m] : f.world.registry().view<RobotModel>().each())
            if (m.model == f.art.player && std::find(others.begin(), others.end(), e) == others.end()) body = e;
        REQUIRE(body != kNullEntity);
        f.tuning.motion.fluid = s.fluid;
        f.sim->start(Area::Course);
        int one = 0;
        vec3 half(0.0f);
        const Spot lane{{-46.0f, 0.0f, 8.0f}, 0.5f * math::kPi};
        const std::string what = s.what == "case" ? kSealedCase : s.what;
        const Container* kind = data.container(what);
        if (kind) loot->start(3, {{"yard", vec3(0.0f), {{lane, what, "", 3}}}}), half = kind->half();
        else loot->start(3, {{"yard", vec3(0.0f)}});
        if (s.what == "bag") one = loot->leaveBag("Your lost pack", lane, {{"medicine", 2}}), half = {0.275f, 0.18f, 0.19f};
        else if (!kind) {
            loot->machineBroke({s.what, s.what + " here", lane.position, lane.yaw, true});
            one = static_cast<int>(loot->cases().size()) - 1, half = data.machines.at(s.what).half;
        }
        const Spot spot = loot->cases()[static_cast<size_t>(one)].spot;
        const vec3 feet = spot.position + yawForward(spot.yaw) * (half.z + s.from.y) - yawRight(spot.yaw) * s.from.x, to = spot.position - feet;
        f.sim->motor().teleport(feet);
        f.sim->setLook(std::atan2(-to.x, -to.z) + math::radians(s.look), -0.28f);
        if (s.left != (f.sim->cameraRig().side(1.0f) < 0.0f)) f.sim->swapShoulder();
        seen.clear(), events.clear();
        int looking = -1;
        float left = 0.0f, now = -1.5f;
        bool pressed = false;
        const float dt = 1.0f / s.hz;
        const int count = static_cast<int>(std::lround((s.seconds + 1.5f) * s.hz));
        for (int i = 0; i < count; ++i, now = static_cast<float>(i) / s.hz - 1.5f) {
            left += dt;
            while (left >= kStep - 1.0e-6f) {
                PlayerInput in;
                if (i == 0) in.selectWeapon = s.gun;
                const bool gone = now >= s.leave;
                if (gone && s.walk) in.move = {0.4f, -1.0f};
                in.walkOnly = looking >= 0 || loot->opening() >= 0;
                if (gone || now >= s.close) looking = -1;
                f.world.snapshotTransforms();
                f.sim->step(in, kStep);
                LootInput l;
                l.feet = f.sim->motor().feet();
                l.eye = l.feet + vec3(0, 1.65f, 0);
                l.forward = glm::normalize(spot.position + vec3(0, half.y, 0) - l.eye);
                l.use = !pressed && now >= -1e-4f;
                l.looking = looking, l.able = looking < 0 && !(gone && !s.walk);
                pressed |= l.use;
                loot->step(l, kStep);
                if (s.steps) f.sim->stepUp.at(*loot, l.looking, l.feet, f.physics, kStep);
                for (const LootEvent& e : loot->events) {
                    events.push_back({now, e});
                    if (e.type == LootEvent::Type::CaseOpened || e.type == LootEvent::Type::CaseLooked) looking = e.index;
                }
                loot->events.clear(), loot->noises.clear(), f.sim->fx.clear(), f.sim->marks.clear();
                f.physics.step(kStep);
                f.world.flushDestroyed();
                left = std::max(left - kStep, 0.0f);
            }
            const float alpha = math::saturate(left / kStep);
            PlayerPose p = playerPose(*f.sim, alpha);
            p.cameraDistance = 2.6f;
            Seen x;
            x.at = searchView(*loot, looking, alpha);
            if (s.told) p.search = x.at;
            f.figure.pose(p, dt);
            if (now < -0.3f) continue;
            x.time = now, x.feet = p.feet, x.open = loot->cases()[static_cast<size_t>(one)].lift, x.sealed = loot->cases()[static_cast<size_t>(one)].sealed;
            const RobotModel& drawn = f.world.get<RobotModel>(body);
            for (const char* name : kJoints) x.joints[name] = f.world.get<Transform>(drawn.joints[static_cast<size_t>(drawn.model->skeleton.find(name))]);
            seen.push_back(std::move(x));
        }
    }
    static constexpr float kStep = 1.0f / 60.0f;
};

float toLine(const vec3& p, const vec3& a, const vec3& b) {
    const vec3 l = b - a;
    return glm::length(p - a - l * math::saturate(glm::dot(p - a, l) / glm::dot(l, l)));
}
vec3 palmOfHand(const Seen& s, const char* side) { return 0.5f * (s.joints.at(std::string("hand") + side).position + s.joints.at(std::string("grip1") + side).position); }
// From the middle of a hand to a grip, wherever that is now; along the edge of a lid it may lie anywhere.
float toGrip(const Seen& s, const char* side, const Opening::Grip& g) {
    const Opening& o = *s.at.how;
    const float slide = g.on == 0 && std::abs(o.parts[0].axis.x) > 0.7f && o.parts[0].angle != 0.0f ? s.at.half.x : 0.0f;
    const auto on = [&](const vec3& p) { return s.at.point(vec3(o.pose(g.on, s.at.open) * vec4(p, 1.0f))); };
    if (slide == 0.0f) return glm::length(palmOfHand(s, side) - on(g.at));
    return toLine(palmOfHand(s, side), on({-slide, g.at.y, g.at.z}), on({slide, g.at.y, g.at.z}));
}
// How far a point is from the lid, door or drawer that is on its way, taken as a board.
float toPart(const Seen& s, const vec3& p) {
    const Opening& o = *s.at.how;
    float least = 9.0f;
    for (size_t i = 0; i < o.parts.size(); ++i) {
        const Opening::Part& part = o.parts[i];
        vec3 low, high;
        const vec3 h = s.at.half;
        if (part.on >= 0 || (i > 0 && std::abs(part.axis.y) < 0.7f) || part.to < 0.9f) continue;
        if (part.angle == 0.0f) low = o.inside - o.insideHalf - part.slide, high = o.inside + o.insideHalf - part.slide;
        else if (std::abs(part.axis.y) > 0.7f) { // to the last grip on it, and a little more
            float far = 0.0f;
            for (const Opening::Grip& g : o.grips)
                if (g.on == static_cast<int>(i) || (g.on >= 0 && o.parts[static_cast<size_t>(g.on)].on == static_cast<int>(i))) far = g.at.x - part.hinge.x;
            low = {std::min(part.hinge.x, part.hinge.x + 1.1f * far), s.at.mount + 0.03f, part.hinge.z - 0.015f}, high = {std::max(part.hinge.x, part.hinge.x + 1.1f * far), s.at.mount + 2.0f * h.y - 0.03f, part.hinge.z + 0.015f};
        } else low = {-h.x, part.hinge.y, -h.z}, high = {h.x, std::max(2.0f * h.y, part.hinge.y + 0.03f), part.hinge.z};
        const vec3 q(glm::inverse(o.pose(static_cast<int>(i), s.at.open)) * vec4(s.at.local(p), 1.0f)), d = glm::max(glm::max(low - q, q - high), vec3(0.0f));
        least = std::min(least, glm::length(d));
    }
    return least;
}
struct Hardest {
    float speed = 0.0f, jolt = 0.0f; // m/s, m/s^2
    std::string who, whoJolt;
    float when = 0.0f, whenJolt = 0.0f;
};
Hardest hardest(const std::vector<Seen>& s, float from, float to) {
    Hardest r;
    for (size_t i = 2; i < s.size(); ++i) {
        if (s[i].time < from || s[i].time > to) continue;
        const float dt = s[i].time - s[i - 1].time;
        for (const auto& [name, t] : s[i].joints) {
            const vec3 a = s[i - 2].joints.at(name).position - s[i - 2].feet, b = s[i - 1].joints.at(name).position - s[i - 1].feet, c = t.position - s[i].feet;
            const float v = glm::length(c - b) / dt, j = glm::length(c - 2.0f * b + a) / (dt * dt);
            if (v > r.speed) r.speed = v, r.who = name, r.when = s[i].time;
            if (j > r.jolt) r.jolt = j, r.whoJolt = name, r.whenJolt = s[i].time;
        }
    }
    return r;
}

const Script kPlaces[] = {
    {.from = {0.0f, 1.1f}}, {.from = {-0.5f, 1.8f}}, {.from = {1.35f, -0.35f}}, {.from = {-1.4f, -0.2f}}, {.from = {0.3f, -1.5f}}, {.from = {-0.4f, 0.4f}, .look = 35.0f},
    {.from = {0.2f, 0.9f}, .left = true, .gun = kBodkin}, {.from = {0.0f, 1.1f}, .hz = 144.0f}, {.from = {0.0f, 1.1f}, .hz = 30.0f},
};


const char* const kKinds[] = {"sealed_case", "wood_crate", "stores_box", "cargo_box", "crew_locker", "switch_cabinet", "tool_drawers", "chart_drawers", "steel_drum", "wall_box", "medicine_box", "safe"};

// Every place to start from at the sealed case, and every kind of container from before it and from both sides.
std::vector<Script> everywhere() {
    std::vector<Script> all(std::begin(kPlaces), std::end(kPlaces));
    for (const char* kind : kKinds) {
        const float side = shippedLoot().container(kind)->half().x + 0.45f;
        for (const vec2& from : {vec2(0.0f, 1.1f), vec2(side, 0.7f), vec2(-side, 0.7f)}) all.push_back({.what = kind, .from = from});
    }
    return all;
}

} // namespace

TEST_CASE("chest: a hand is on every grip while its part moves") {
    Chest o;
    for (const Script& s : everywhere()) {
        o.run(s);
        CAPTURE(s.what); CAPTURE(s.from.x); CAPTURE(s.from.y); CAPTURE(s.hz);
        std::map<size_t, int> n;
        std::map<size_t, float> worst;
        for (const Seen& x : o.seen) {
            if (std::getenv("SAY") && s.hz == 60.0f && x.at.how && x.at.opening && std::string(std::getenv("SAY")) == s.what) {
                std::printf("%5.2f open %.2f feet %.2f", static_cast<double>(x.time), static_cast<double>(x.open), static_cast<double>(glm::length(vec2(x.feet.x - standBefore(x.at, x.feet, nullptr).at.x, x.feet.z - standBefore(x.at, x.feet, nullptr).at.z))));
                for (const Opening::Grip& grip : x.at.how->grips) std::printf("  %.2f/%.2f", static_cast<double>(toGrip(x, "_L", grip)), static_cast<double>(toGrip(x, "_R", grip)));
                const auto say = [&](const char* n) { const vec3 q = x.at.local(x.joints.at(n).position); std::printf("  %s %.2f %.2f %.2f", n, static_cast<double>(q.x), static_cast<double>(q.y), static_cast<double>(q.z)); };
                say("chest"), say("pelvis"), say("hand_L"), say("hand_R");
                std::printf("\n");
            }
            if (!x.at.opening || !x.at.how) continue;
            for (size_t g = 0; g < x.at.how->grips.size(); ++g) {
                const Opening::Grip& grip = x.at.how->grips[g];
                const Opening::Part& part = x.at.how->parts[static_cast<size_t>(grip.on)];
                float late = 0.08f; // of the whole: the part has hardly moved by then
                for (const Opening::Grip& before : x.at.how->grips) // the hand comes from another one; until then the other hand has it
                    if (before.to < grip.from + 0.01f) late = 0.30f;
                if (x.open < std::max(part.from, grip.from) + late || x.open > std::min({part.to, grip.to, 0.55f})) continue;
                ++n[g];
                worst[g] = std::max(worst[g], std::min(toGrip(x, "_L", grip), toGrip(x, "_R", grip)));
            }
        }
        for (const auto& [g, far] : worst) {
            CAPTURE(g);
            CHECK(n[g] >= 2);
            // From the side it is on its feet until the last moment, and from behind the lid is a little ahead of it.
            CHECK(far < (s.from.y < -1.0f ? 0.34f : std::abs(s.from.x) > 0.6f ? 0.24f : 0.085f));
        }
    }
}

TEST_CASE("chest: no lid and no door goes through the head or the chest") {
    Chest o;
    for (const Script& s : everywhere()) {
        o.run(s);
        float least = 9.0f, when = 0.0f, chest = 9.0f, whenChest = 0.0f;
        for (const Seen& x : o.seen) {
            if (x.at.id < 0 || !x.at.how || x.sealed != x.at.opening) continue;
            const Transform& head = x.joints.at("head");
            if (const float d = toPart(x, head.position + head.rotation * vec3(0, 0.12f, 0)); d < least) least = d, when = x.time;
            if (const float d = toPart(x, x.joints.at("chest").position); d < chest) chest = d, whenChest = x.time;
        }
        CAPTURE(s.what); CAPTURE(s.from.x); CAPTURE(s.from.y); CAPTURE(when); CAPTURE(whenChest);
        CHECK(least > 0.14f);
        CHECK(chest > 0.14f);
    }
}

TEST_CASE("chest: for every thing that turns up a hand has been in it") {
    Chest o;
    for (const char* kind : kKinds) {
        o.run({.what = kind, .seconds = 3.2f});
        const Opening& how = o.data.container(kind)->opening;
        float last = 0.0f;
        for (const auto& [t, e] : o.events) {
            if (e.type == LootEvent::Type::CaseOpened) last = t;
            if (e.type != LootEvent::Type::ItemFound) continue;
            float least = 9.0f;
            for (const Seen& x : o.seen) {
                if (x.time < last || x.time > t) continue;
                if (std::getenv("SAY") && std::string(std::getenv("SAY")) == kind) {
                    const vec3 l = x.at.local(palmOfHand(x, "_L")), r = x.at.local(palmOfHand(x, "_R")), a = x.at.local(x.joints.at("arm_L").position), c = x.at.local(x.joints.at("chest").position), f = x.at.local(x.feet), h = x.at.local(x.joints.at("pelvis").position);
                    std::printf("%5.2f find %.2f L %.2f %.2f %.2f R %.2f %.2f %.2f arm %.2f %.2f chest %.2f %.2f feet %.2f pelvis %.2f %.2f\n", static_cast<double>(x.time), static_cast<double>(x.at.find), static_cast<double>(l.x), static_cast<double>(l.y), static_cast<double>(l.z), static_cast<double>(r.x),
                                static_cast<double>(r.y), static_cast<double>(r.z), static_cast<double>(a.y), static_cast<double>(a.z), static_cast<double>(c.y), static_cast<double>(c.z), static_cast<double>(f.z), static_cast<double>(h.y), static_cast<double>(h.z));
                }
                for (const char* side : {"_L", "_R"}) least = std::min(least, glm::length(glm::max(glm::abs(x.at.local(palmOfHand(x, side)) - how.inside) - how.insideHalf, vec3(0.0f))));
            }
            CAPTURE(kind); CAPTURE(t);
            CHECK(least < 0.07f);
            last = t;
        }
    }
}

// --- The steps up to it -----------------------------------------------------------------------

TEST_CASE("chest: the body walks up to it by itself, and stands there") {
    Chest o;
    for (const Script& s : everywhere()) {
        if (s.what == "case" && s.from.y < 0.0f && std::abs(s.from.x) > 1.0f) continue; // round the corner, below
        o.run(s);
        SearchView before = o.seen.back().at;
        const vec3 to = standBefore(before, o.seen.front().feet, nullptr).at; // where it searches
        before.opening = true, before.open = 0.0f;
        const vec3 first = standBefore(before, o.seen.front().feet, nullptr).at; // and where it opens it, a little further off
        float there = 9.0f;
        for (const Seen& x : o.seen)
            if (there > 8.0f && glm::length(vec2(x.feet.x - first.x, x.feet.z - first.z)) < 0.10f) there = x.time;
        CAPTURE(s.what); CAPTURE(s.from.x); CAPTURE(s.from.y);
        CHECK(there < (s.from.y < -1.0f ? 1.15f : 0.55f)); // round a corner of the sealed case it is a long way
        CHECK(glm::length(vec2(o.seen.back().feet.x - to.x, o.seen.back().feet.z - to.z)) < 0.06f);
        // The figure is where the body is.
        const Seen& x = o.seen.back();
        const vec3 middle = 0.5f * (x.joints.at("foot_L").position + x.joints.at("foot_R").position);
        CHECK(glm::length(vec2(middle.x - x.feet.x, middle.z - x.feet.z)) < 0.10f);
    }
}

namespace {
// Only the rules: a case at the origin of its lane, a body before it, and what is in the way.
struct Walk {
    Chest c;
    std::vector<vec3> way;
    std::vector<int> events; // step and type
    void run(const vec2& from, const std::function<void(PlayerInput&, int)>& keys = {}, bool steps = true, float yawOff = 0.0f, float up = 0.0f) {
        const Spot lane{{-46.0f, up, 8.0f}, 0.5f * math::kPi};
        c.f.sim->start(Area::Course);
        c.loot->start(3, {{"yard", vec3(0.0f), {{lane, "sealed_case", "", 3}}}});
        const vec3 feet = lane.position + yawForward(lane.yaw) * from.y - yawRight(lane.yaw) * from.x, to = lane.position - feet;
        c.f.sim->motor().teleport(feet);
        c.f.sim->setLook(std::atan2(-to.x, -to.z) + yawOff, -0.28f);
        way.clear(), events.clear();
        for (int i = -30; i < 90; ++i) {
            PlayerInput in;
            if (keys && i >= 0) keys(in, i);
            c.f.sim->step(in, kDt1);
            LootInput l;
            l.feet = c.f.sim->motor().feet(), l.eye = l.feet + vec3(0, 1.65f, 0), l.forward = glm::normalize(lane.position + vec3(0, 0.3f, 0) - l.eye), l.use = i == 0;
            l.able = c.f.sim->motor().state() == MoveState::Ground;
            c.loot->step(l, kDt1);
            if (steps) c.f.sim->stepUp.at(*c.loot, -1, l.feet, c.f.physics, kDt1);
            for (const LootEvent& e : c.loot->events) events.push_back(1000 * i + static_cast<int>(e.type));
            c.loot->events.clear(), c.loot->noises.clear(), c.f.sim->fx.clear(), c.f.sim->marks.clear();
            c.f.physics.step(kDt1);
            c.f.world.flushDestroyed();
            if (i >= 0) way.push_back(l.feet);
        }
    }
    static constexpr float kDt1 = 1.0f / 60.0f;
};
} // namespace

TEST_CASE("chest: the steps up to it are the same every time, and change nothing about the opening") {
    Walk w;
    for (const vec2& from : {vec2(0.0f, 1.9f), vec2(1.3f, 0.1f), vec2(0.4f, -1.6f)}) {
        w.run(from);
        const auto way = w.way;
        const auto events = w.events;
        w.run(from);
        CHECK(way == w.way);
        CHECK(events == w.events);
        w.run(from, {}, false);
        CHECK(events == w.events);
        CHECK(events.size() == 2); // started, and open after its second
        CHECK(glm::length(w.way.back() - w.way.front()) < 0.01f); // without them nobody moves
    }
    // Whichever way you look.
    w.run({0.2f, 1.7f});
    const vec3 end = w.way.back();
    for (const float off : {-1.5f, 0.9f, 3.0f}) {
        w.run({0.2f, 1.7f}, {}, true, off);
        CHECK(glm::length(w.way.back() - end) < 0.08f);
    }
}

TEST_CASE("chest: any key to move ends the steps up to it") {
    Walk w;
    w.run({0.0f, 1.9f}, [](PlayerInput& in, int i) { if (i >= 8 && i < 12) in.move = {0.0f, -1.0f}; });
    const vec3 stopped = w.way.back();
    CHECK(glm::length(w.way[40] - stopped) < 0.02f); // and they don't begin again
    w.run({0.0f, 1.9f});
    CHECK(glm::length(w.way.back() - stopped) > 0.25f);
    w.run({0.0f, 1.9f}, [](PlayerInput& in, int i) { if (i >= 8) in.move = {0.0f, -1.0f}; });
    CHECK(glm::length(w.way.back() - w.way.front()) > 1.5f); // it goes where the player wants
}

TEST_CASE("chest: a wall in the way stops the steps, an edge too") {
    Walk w;
    const quat turn = glm::angleAxis(0.5f * math::kPi, math::kUp);
    const vec3 case0(-46.0f, 0.0f, 8.0f);
    const Entity wall = w.c.f.world.create(Transform{case0 + yawForward(0.5f * math::kPi) * 1.25f + vec3(0, 0.25f, 0), turn, vec3(1.0f)});
    w.c.f.world.add<RigidBody>(wall, RigidBody::fixed(kLayerWorld));
    w.c.f.world.add<CollisionShape>(wall, CollisionShape::box({1.5f, 0.25f, 0.05f}));
    w.c.f.physics.sync();
    w.run({0.0f, 1.9f});
    CHECK(glm::length(w.way.back() - w.way.front()) < 0.45f);
    CHECK(glm::length(w.way.back() - w.way[60]) < 0.01f); // it doesn't go on pushing
    CHECK(w.events.size() == 2);
    w.c.f.world.destroyImmediate(wall);
    // High up, with a gap between you and it: it doesn't walk into that.
    const vec3 up = case0 + vec3(0, 6.0f, 0), front = yawForward(0.5f * math::kPi);
    for (const float along : {-0.55f, 2.6f}) { // from half a metre before its front to there the floor is missing
        const Entity floor = w.c.f.world.create(Transform{up + front * along - vec3(0, 0.1f, 0), turn, vec3(1.0f)});
        w.c.f.world.add<RigidBody>(floor, RigidBody::fixed(kLayerWorld));
        w.c.f.world.add<CollisionShape>(floor, CollisionShape::box({2.0f, 0.1f, 1.0f}));
    }
    w.c.f.physics.sync();
    w.run({0.0f, 1.95f}, {}, true, 0.0f, 6.0f);
    for (const vec3& at : w.way) CHECK(at.y > 5.9f);
    CHECK(glm::length(w.way.back() - w.way.front()) < 0.5f);
}

TEST_CASE("chest: knees and feet stay out of the case") {
    Chest o;
    for (const Script& s : everywhere()) {
        o.run(s);
        float least = 9.0f, when = 0.0f;
        std::string who;
        for (const Seen& x : o.seen) {
            if (x.at.id < 0) continue;
            for (const char* name : {"shin_L", "shin_R", "foot_L", "foot_R", "pelvis"}) {
                const vec3 h = x.at.half, d = glm::abs(x.at.local(x.joints.at(name).position) - vec3(0, x.at.mount + h.y, 0)) - h;
                const float out = std::max({d.x, d.y, d.z});
                if (out < least) least = out, who = name, when = x.time;
            }
        }
        CAPTURE(s.what); CAPTURE(s.from.x); CAPTURE(s.from.y); CAPTURE(who); CAPTURE(when);
        CHECK(least > 0.035f);
    }
}

TEST_CASE("chest: nothing jumps, whenever it is broken off") {
    Chest o;
    for (const std::string what : {"case", "crew_locker", "tool_drawers", "steel_drum", "drover", "lark", "bag"})
        for (const bool walk : {true, false})
            for (float leave = 0.05f; leave < 2.6f; leave += what == "case" ? 0.15f : 0.35f) {
                o.run({.what = what, .seconds = leave + 0.8f, .leave = leave, .walk = walk});
                const Hardest h = hardest(o.seen, -0.1f, 9.0f);
                if (std::getenv("SAY") && h.jolt > 450.0f)
                    for (const Seen& x : o.seen) {
                        if (std::abs(x.time - h.whenJolt) > 0.09f) continue;
                        const Transform& c = x.joints.at("chest");
                        const auto in = [&](const char* n) { return glm::inverse(c.rotation) * (x.joints.at(n).position - c.position); };
                        const vec3 a = in("hand_R"), e = in("fore_R");
                        std::printf("%s %d leave %.2f  %.2f  hand %.2f %.2f %.2f  fore %.2f %.2f %.2f\n", what.c_str(), walk, static_cast<double>(leave), static_cast<double>(x.time), static_cast<double>(a.x), static_cast<double>(a.y), static_cast<double>(a.z), static_cast<double>(e.x), static_cast<double>(e.y), static_cast<double>(e.z));
                    }
                CAPTURE(what); CAPTURE(walk); CAPTURE(leave); CAPTURE(h.who); CAPTURE(h.when); CAPTURE(h.whoJolt); CAPTURE(h.whenJolt);
                CHECK(h.speed < 12.5f);
                CHECK(h.jolt < 690.0f); // 11 m/s from one picture to the next at 60 Hz, as in test_feel.cpp: a hand that is called off turns round
            }
}

TEST_CASE("chest: it lets go at once") {
    Chest o;
    Script s{.seconds = 3.0f, .leave = 1.8f};
    o.run(s);
    std::vector<Seen> with = o.seen;
    s.told = false;
    o.run(s);
    for (size_t i = 0; i < with.size(); ++i) { // a third of a second later the chest is as high as if there had been nothing
        if (with[i].time < s.leave + 0.33f) continue;
        CHECK(std::abs(with[i].joints["chest"].position.y - o.seen[i].joints["chest"].position.y) < 0.10f);
        break;
    }
}

TEST_CASE("chest: what the case does and where the body is stay the same") {
    Chest o;
    for (const char* what : {"case", "drover", "bag"}) {
        Script s{.what = what, .seconds = 3.6f, .leave = 3.0f};
        o.run(s);
        const auto events = o.events;
        const auto seen = o.seen;
        s.told = false;
        o.run(s);
        REQUIRE(o.events.size() == events.size());
        for (size_t i = 0; i < events.size(); ++i) {
            CHECK(events[i].first == o.events[i].first);
            CHECK(events[i].second.type == o.events[i].second.type);
        }
        for (size_t i = 0; i < seen.size(); ++i) CHECK(seen[i].feet == o.seen[i].feet);
        if (std::string(what) == "case")
            for (const auto& [t, e] : events)
                if (e.type == LootEvent::Type::CaseOpened) CHECK(t == doctest::Approx(1.0f).epsilon(0.03));
    }
}

TEST_CASE("chest: the old way to move knows nothing of it") {
    Chest with, without; // one each: a second run in the same one starts from other steps of the feet
    Script s{.seconds = 2.5f, .leave = 1.7f, .fluid = false};
    with.run(s);
    s.told = false;
    without.run(s);
    REQUIRE(with.seen.size() == without.seen.size());
    for (size_t i = 0; i < with.seen.size(); ++i)
        for (const auto& [name, t] : with.seen[i].joints) REQUIRE(t.position == without.seen[i].joints[name].position);
}

} // namespace wl
