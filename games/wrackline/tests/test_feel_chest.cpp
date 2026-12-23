// The player at a supply case, a wreck and a bag: the hands are on what they open, nothing jumps whenever
// it is broken off, and none of it changes what the case or the body does.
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
};

struct Script {
    std::string what = "case";
    vec2 from{0.0f, 1.1f};       // to the right of its middle and out from its front, as you stand before it
    float seconds = 3.0f, hz = 60.0f;
    float leave = 99.0f, close = 99.0f; // s after the press
    bool walk = true, left = false, fluid = true, told = true; // told: the figure knows of it
    int gun = kHalyard;
    float look = 0.0f;           // degrees off
};

const char* const kJoints[] = {"pelvis", "chest", "head", "shin_L", "shin_R", "foot_L", "foot_R", "arm_L", "arm_R", "fore_L", "fore_R", "hand_L", "hand_R", "grip1_L", "grip1_R"};

struct Opening {
    Feel f;
    LootData data = shippedLoot();
    Art looks; // only so that the lid is there; nobody draws it
    std::unique_ptr<Loot> loot;
    std::vector<Seen> seen;
    std::vector<std::pair<float, LootEvent>> events;

    Opening() {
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
        loot->start(3, {{"yard", vec3(0.0f)}});
        int one = 0;
        vec3 half(0.6f, 0.4f, 0.4f);
        const Spot lane{{-46.0f, 0.0f, 8.0f}, 0.5f * math::kPi};
        if (s.what == "bag") one = loot->leaveBag("Your lost pack", lane, {{"medicine", 2}}), half = {0.275f, 0.18f, 0.19f};
        else if (s.what != "case") {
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
            x.at = searchView(f.world, *loot, looking, alpha);
            if (s.told) p.search = x.at;
            f.figure.pose(p, dt);
            if (now < -0.3f) continue;
            x.time = now, x.feet = p.feet, x.sealed = loot->cases()[static_cast<size_t>(one)].sealed;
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
float up(const SearchView& v) { return std::asin(math::clamp(-v.lid[2].y, -1.0f, 1.0f)); }
// From the middle of a hand to the free edge of the lid: its front and both its ends.
float toEdge(const Seen& s, const char* side) {
    const vec3 palm = 0.5f * (s.joints.at(std::string("hand") + side).position + s.joints.at(std::string("grip1") + side).position);
    const auto on = [&](const vec3& p) { return vec3(s.at.lid * vec4(p, 1.0f)); };
    const vec3 a = on({-0.6f, 0, -0.79f}), b = on({0.6f, 0, -0.79f}), c = on({-0.6f, 0, 0}), d = on({0.6f, 0, 0});
    return std::min({toLine(palm, a, b), toLine(palm, a, c), toLine(palm, b, d)});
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

} // namespace

TEST_CASE("chest: both hands are on the lid's edge while it goes up") {
    Opening o;
    for (const Script& s : kPlaces) {
        o.run(s);
        CAPTURE(s.from.x); CAPTURE(s.from.y); CAPTURE(s.hz);
        float worst = 0.0f, when = 0.0f;
        int n = 0;
        for (const Seen& x : o.seen) {
            if (!x.at.opening || up(x.at) < math::radians(1.0f) || up(x.at) > math::radians(50.0f)) continue;
            ++n;
            for (const char* side : {"_L", "_R"})
                if (const float d = toEdge(x, side); d > worst) worst = d, when = x.time;
        }
        CAPTURE(when);
        CHECK(n > 10);
        CHECK(worst < (s.from.y < -1.0f ? 0.10f : 0.06f));
    }
}

TEST_CASE("chest: the lid passes neither through the head nor through the chest") {
    Opening o;
    for (const Script& s : kPlaces) {
        o.run(s);
        float least = 9.0f, when = 0.0f, chest = 9.0f;
        for (const Seen& x : o.seen) {
            if (x.at.id < 0) continue;
            const mat4 in = glm::inverse(x.at.lid);
            const auto off = [&](const vec3& p) {
                const vec3 q(in * vec4(p, 1.0f)), d = glm::max(glm::abs(q - vec3(0.0f, 0.11f, -0.395f)) - vec3(0.60f, 0.11f, 0.40f), vec3(0.0f));
                return glm::length(d);
            };
            const Transform& head = x.joints.at("head");
            if (const float d = off(head.position + head.rotation * vec3(0, 0.12f, 0)); d < least) least = d, when = x.time;
            chest = std::min(chest, off(x.joints.at("chest").position));
        }
        CAPTURE(s.from.x); CAPTURE(s.from.y); CAPTURE(when);
        CHECK(least > 0.14f);
        CHECK(chest > 0.12f);
    }
}

TEST_CASE("chest: knees and feet stay out of the case") {
    Opening o;
    for (const Script& s : kPlaces) {
        o.run(s);
        float least = 9.0f, when = 0.0f;
        std::string who;
        for (const Seen& x : o.seen) {
            if (x.at.id < 0) continue;
            const quat back = glm::inverse(glm::angleAxis(x.at.yaw, math::kUp));
            for (const char* name : {"shin_L", "shin_R", "foot_L", "foot_R", "pelvis"}) {
                const vec3 q = back * (x.joints.at(name).position - x.at.at), d = glm::abs(q - vec3(0, 0.29f, 0)) - vec3(0.6f, 0.29f, 0.4f);
                const float out = std::max({d.x, d.y, d.z});
                if (out < least) least = out, who = name, when = x.time;
            }
        }
        CAPTURE(who); CAPTURE(when);
        CHECK(least > (s.from.y < -1.0f ? 0.0f : 0.04f)); // from behind a knee brushes past the corner
    }
}

TEST_CASE("chest: nothing jumps, whenever it is broken off") {
    Opening o;
    for (const char* what : {"case", "drover", "lark", "bag"})
        for (const bool walk : {true, false})
            for (float leave = 0.05f; leave < 2.6f; leave += what == std::string("case") ? 0.15f : 0.4f) {
                o.run({.what = what, .seconds = leave + 0.8f, .leave = leave, .walk = walk});
                const Hardest h = hardest(o.seen, -0.1f, 9.0f);
                CAPTURE(what); CAPTURE(walk); CAPTURE(leave); CAPTURE(h.who); CAPTURE(h.when); CAPTURE(h.whoJolt); CAPTURE(h.whenJolt);
                CHECK(h.speed < 12.0f);
                CHECK(h.jolt < 450.0f); // 7.5 m/s from one picture to the next at 60 Hz; test_feel.cpp allows 9
            }
}

TEST_CASE("chest: it lets go at once") {
    Opening o;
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
    Opening o;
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
    Opening with, without; // one each: a second run in the same one starts from other steps of the feet
    Script s{.seconds = 2.5f, .leave = 1.7f, .fluid = false};
    with.run(s);
    s.told = false;
    without.run(s);
    REQUIRE(with.seen.size() == without.seen.size());
    for (size_t i = 0; i < with.seen.size(); ++i)
        for (const auto& [name, t] : with.seen[i].joints) REQUIRE(t.position == without.seen[i].joints[name].position);
}

} // namespace wl
