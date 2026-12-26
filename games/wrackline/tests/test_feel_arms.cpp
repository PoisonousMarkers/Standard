// Arms, hands and the guns on the back, as they are drawn.
#include "Arms.h"
#include "Feel.h"
#include <cstdio>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;
bool once(float t, float at) { return std::abs(t - at) < 0.001f; }

// All joints of the figure that is drawn, in the world, frame by frame.
struct Drawn : Feel {
    std::map<std::string, Transform> at(const std::string& = "") {
        std::map<std::string, Transform> out;
        const RobotModel* last = nullptr;
        for (auto [e, m] : world.registry().view<RobotModel>().each())
            if (m.model == art.player && m.opacity > 0.0f && !m.joints.empty() && !last) last = &m; // the newest comes first
        REQUIRE(last);
        for (size_t i = 0; i < last->joints.size(); ++i)
            if (last->joints[i] != kNullEntity) out[last->model->skeleton.joints[i].name] = world.get<Transform>(last->joints[i]);
        return out;
    }
    mat4 gun(int g) const { return figure.gunFrame(g).body; }
};
float degrees(const vec3& a, const vec3& b) { return glm::degrees(std::acos(math::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f))); }

struct Arm {
    float bend = 0.0f, wrist = 0.0f, roll = 0.0f, wring = 0.0f, off = 0.0f; // degrees, metres
    vec3 elbow{0.0f};
};
struct Rest { // of the file
    std::map<std::string, vec3> at;
    explicit Rest(const Feel& f) {
        const auto& s = f.art.player->skeleton;
        for (size_t i = 0; i < s.joints.size(); ++i) at[s.joints[i].name] = vec3(f.art.player->restJointMatrices[i][3]);
    }
};
Arm arm(const Rest& rest, const std::map<std::string, Transform>& j, int s, const vec3& palmAt) {
    const std::string side = s ? "_R" : "_L";
    const Transform &a = j.at("arm" + side), &f = j.at("fore" + side), &h = j.at("hand" + side), &c = j.at("chest");
    Arm r;
    r.bend = degrees(f.position - a.position, h.position - f.position);
    const vec3 lower = glm::normalize(rest.at.at("hand" + side) - rest.at.at("fore" + side)), upper = glm::normalize(rest.at.at("fore" + side) - rest.at.at("arm" + side));
    const quat q = glm::inverse(f.rotation) * h.rotation, t = twistAbout(q, lower);
    r.wrist = glm::degrees(glm::angle(glm::normalize(q * glm::inverse(t))));
    r.roll = glm::degrees(std::remainder(glm::angle(t), math::kTau));
    r.wring = glm::degrees(std::abs(std::remainder(glm::angle(twistAbout(glm::inverse(a.rotation) * f.rotation, upper)), math::kTau)));
    const float out = s ? 1.0f : -1.0f;
    const vec3 along = lower, palm = glm::normalize(glm::cross(vec3(0, 0, -1), along)) * out; // out of the palm, in the file's axes
    r.off = glm::length(h.position + h.rotation * (along * 0.070f + palm * 0.026f) - palmAt);
    r.elbow = glm::inverse(c.rotation) * (f.position - c.position);
    return r;
}
vec3 graspAt(const Drawn& f, int gun, int s, bool trigger) {
    const float out = s ? 1.0f : -1.0f;
    const Grasp g = trigger ? mirrored(gunGrasps(gun).grip, out) : mirrored(gunGrasps(gun).front, -out);
    return vec3(f.gun(gun) * vec4(g.at, 1.0f));
}
}

TEST_CASE("arms are bent, elbows are hinges and wrists turn no further than wrists do") {
    Drawn f;
    const Rest rest(f);
    struct Row { std::string name; std::function<void(Feel&, float)> play; };
    const std::vector<Row> rows{{"standing", [](Feel&, float) {}}, {"jog", [](Feel& f, float) { f.in.move = {0, 1}; }}, {"sprint", [](Feel& f, float) { f.in.move = {0, 1}; f.in.sprint = true; }},
                                {"aimed walk", [](Feel& f, float) { f.in.aim = true; f.in.move = {0, 1}; }}, {"crouched", [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0); f.in.move = {0, 1}; }}};
    for (int gun = 0; gun < kWeaponCount; ++gun)
        for (const Row& r : rows) {
            CAPTURE(gun);
            CAPTURE(r.name);
            f.run(kOpen, kEast, 60.0f, 2.2f, [&](float t) {
                if (once(t, 0)) {
                    Sim::Supplies all = f.sim->supplies();
                    all.guns.guns.fill(false); // what a player can have: this one, another long one and a pistol
                    for (const int g : {gun, gun == kHalyard ? static_cast<int>(kScupper) : static_cast<int>(kHalyard), static_cast<int>(kBodkin)}) all.guns.guns[static_cast<size_t>(g)] = true;
                    f.sim->supply(all);
                    f.in.selectWeapon = gun;
                }
                r.play(f, t);
                if (t < 1.2f) return;
                const auto j = f.at();
                for (const int s : {0, 1}) {
                    CAPTURE(s);
                    const Arm a = arm(rest, j, s, graspAt(f, gun, s, s == 1));
                    CHECK(a.bend > 11.0f); // degrees from straight; the old carry: 7
                    CHECK(a.bend < 137.0f);
                    CHECK(a.wrist < 52.0f);
                    CHECK(std::abs(a.roll) < 82.0f);
                    CHECK(a.wring < 3.0f); // the old way: 70 to 111
                    if (isPistol(gun) && r.name == "sprint" && s == 0) { // one hand carries it, the other swings
                        CHECK(a.elbow.y < 0.03f);
                        continue;
                    }
                    CHECK(a.off < 0.013f);  // the palm is on the gun
                    CHECK(a.elbow.y < 0.170f); // about the height of the shoulder at most, over the armour of the chest: that is 9 cm over its joint
                }
            });
            f.in = {};
        }
}

TEST_CASE("a drawn gun goes with the body a little, and stays on the line of the shot") {
    Drawn f;
    const auto& frames = f.run(kOpen, kEast, 60.0f, 3.0f, [&](float) { f.in.aim = true; f.in.move = {0, 1}; });
    float low = 9.0f, high = -9.0f;
    for (const FeelFrame& x : frames) {
        if (x.time < 1.5f) continue;
        low = std::min(low, x.gun.at.y), high = std::max(high, x.gun.at.y);
        CHECK(degrees(x.gun.turn * vec3(0, 0, -1), {0, 0, -1}) < 1.5f);
    }
    CHECK(high - low > 0.004f); // metres; it hung in the air: 0.001
    CHECK(high - low < 0.030f);
}

TEST_CASE("every shot pushes the gun a little differently, and it settles, at any frame rate") {
    Drawn f;
    float first = 0.0f;
    for (const float hz : {30.0f, 60.0f, 144.0f}) {
        std::vector<float> ups;
        const auto& frames = f.run(kOpen, kEast, hz, 4.0f, [&](float t) {
            if (once(t, 0)) f.in.selectWeapon = kBodkin;
            f.in.aim = true;
            for (const float at : {1.5f, 2.0f, 2.5f}) f.in.firePressed |= std::abs(t - at) < 0.5f / hz;
        });
        const auto up = [&](const FeelFrame& x) { return glm::degrees(std::asin(math::clamp((x.gun.turn * vec3(0, 0, -1)).y, -1.0f, 1.0f))); };
        for (const float at : {1.5f, 2.0f, 2.5f}) {
            float most = 0.0f;
            for (const FeelFrame& x : frames) if (between(x, at, at + 0.4f)) most = std::max(most, up(x));
            ups.push_back(most);
        }
        CAPTURE(hz);
        for (const float u : ups) { CHECK(u > 2.0f); CHECK(u < 9.0f); }
        CHECK(std::abs(ups[0] - ups[1]) + std::abs(ups[1] - ups[2]) > 0.2f);
        CHECK(std::abs(up(frames.back())) < 0.5f);
        if (first == 0.0f) first = ups[0];
        CHECK(std::abs(ups[0] - first) < 1.2f);
    }
}

TEST_CASE("guns on the back lie close to the pack: not through it, not through each other") {
    Drawn f;
    // Along the middle of a gun, seen from the pack; its joint is at the front of it, high up.
    const auto seen = [&](const Transform& pack, int g, float z) { return glm::inverse(pack.rotation) * (vec3(f.gun(g) * vec4(0.0f, 0.03f, z, 1.0f)) - pack.position); };
    for (const bool pistol : {false, true})
        for (const int way : {0, 1, 2, 3}) { // standing, jogging, sprinting, sliding
            CAPTURE(pistol);
            CAPTURE(way);
            f.run(kOpen, kEast, 60.0f, 3.0f, [&](float t) {
                if (once(t, 0)) f.in.selectWeapon = pistol ? kBodkin : kHalyard;
                f.in.move = {0, way ? 1.0f : 0.0f}, f.in.sprint = way > 1;
                f.in.crouchPressed |= way == 3 && once(t, 2.0f);
                if (t < 1.2f) return;
                const Transform pack = f.at().at("pack");
                const float floor = f.sim->motor().feet().y;
                for (const float z : {0.45f, 0.25f, 0.0f, -0.25f}) {
                    const vec3 on = seen(pack, pistol ? kHalyard : kScupper, z); // with two, the last put away is at the side
                    CAPTURE(on.x);
                    CAPTURE(on.y);
                    CAPTURE(on.z);
                    if (!pistol) { // alone: flat across the back of it
                        CHECK(on.z > 0.17f);
                        CHECK(on.z < (way == 3 ? 0.33f : 0.30f)); // it stood 0.2 m behind it; in a slide it swings out over the ground
                    } else if (z > 0.0f) { // at the left side; the other across the back
                        CHECK(on.x < -0.19f);
                        CHECK(on.x > -0.34f);
                        CHECK(seen(pack, kScupper, z).z > (way == 3 ? 0.02f : 0.12f)); // that it isn't in the pack, test_contact.cpp says
                    }
                    CHECK((pack.position + pack.rotation * on).y > floor + 0.05f);
                }
                if (pistol)
                    for (const float z : {0.4f, 0.1f, -0.2f})
                        for (const float w : {0.4f, 0.1f, -0.2f}) CHECK(glm::length(seen(pack, kScupper, z) - seen(pack, kHalyard, w)) > 0.14f);
            });
            f.in = {};
        }
}

// wrackline_tests -tc="arms table" --no-skip
TEST_CASE("arms table" * doctest::skip()) {
    Drawn f;
    const Rest rest(f);
    struct Row { std::string name; std::function<void(Feel&, float)> play; };
    const std::vector<Row> rows{{"idle", [](Feel&, float) {}}, {"jog", [](Feel& f, float) { f.in.move = {0, 1}; }}, {"sprint", [](Feel& f, float) { f.in.move = {0, 1}; f.in.sprint = true; }},
        {"aim", [](Feel& f, float) { f.in.aim = true; }}, {"aim walk", [](Feel& f, float) { f.in.aim = true; f.in.move = {0, 1}; }}, {"crouch", [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0); }},
        {"crouch walk", [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0); f.in.move = {0, 1}; }}, {"reload", [](Feel& f, float t) { f.in.fireHeld = t < 0.3f; f.in.firePressed |= once(t, 0); f.in.reloadPressed |= once(t, 0.4f); }}};
    for (const int gun : {kHalyard, kScupper, kBodkin})
        for (const bool left : {false, true})
            for (const Row& r : rows) {
                if (left && (gun != kHalyard)) continue;
                Arm lo[2], hi[2];
                bool any = false;
                f.run(kOpen, kEast, 60.0f, 2.8f, [&](float t) {
                    if (once(t, 0)) { f.in.selectWeapon = gun; if (left) f.sim->swapShoulder(); }
                    r.play(f, std::max(t - 0.0f, 0.0f));
                    if (t < 1.2f) return;
                    const auto j = f.at();
                    for (const int s : {0, 1}) {
                        const bool trigger = (s == 1) != left;
                        const Arm a = arm(rest, j, s, graspAt(f, gun, s, trigger));
                        Arm &l = lo[trigger], &h = hi[trigger];
                        if (!any) l = h = a;
                        const auto both = [&](float Arm::*m) { l.*m = std::min(l.*m, a.*m), h.*m = std::max(h.*m, a.*m); };
                        both(&Arm::bend), both(&Arm::wrist), both(&Arm::roll), both(&Arm::wring), both(&Arm::off);
                        l.elbow = glm::min(l.elbow, a.elbow), h.elbow = glm::max(h.elbow, a.elbow);
                    }
                    any = true;
                });
                f.in = {};
                for (const int t : {0, 1})
                    std::printf("%d%s %-12s %-6s bend %4.0f..%4.0f  wrist %3.0f..%3.0f  roll %4.0f..%4.0f  wring %3.0f  off gun %4.1f cm  elbow %.2f %.2f %.2f .. %.2f %.2f %.2f\n", gun, left ? "L" : " ", r.name.c_str(), t ? "rear" : "front", lo[t].bend, hi[t].bend,
                                lo[t].wrist, hi[t].wrist, lo[t].roll, hi[t].roll, hi[t].wring, 100 * hi[t].off, lo[t].elbow.x, lo[t].elbow.y, lo[t].elbow.z, hi[t].elbow.x, hi[t].elbow.y, hi[t].elbow.z);
            }
}


TEST_CASE("arm: rifle contact cannot pull either shoulder out of its socket across a stride") {
    for (const float out : {-1.0f, 1.0f}) {
        for (const float hz : {30.0f, 60.0f, 144.0f}) {
            vec3 at(0.0f);
            for (int step = 0; step < 90; ++step) {
                const vec3 before = at;
                at = shoulderOffset(at, {step < 35 ? out * 0.06f : -out * 0.06f, 0.02f, 0.0f}, 1.0f / hz);
                CHECK(glm::length(at - before) <= 0.651f / hz);
                CHECK(std::abs(at.x) <= 0.00801f);
                CHECK(glm::length(at) < 0.06501f);
            }
            CHECK(glm::length(shoulderOffset(at, vec3(0.0f), 1.0f / hz) - at) < 1e-6f);
        }
    }
}

TEST_CASE("arms: empty hands settle beside the thighs before and after walking") {
    Drawn f;
    std::array<vec3, 2> first{};
    f.run(kOpen, kEast, 60.0f, 5.0f, [&](float t) {
        if (once(t, 0)) {
            Sim::Supplies supplies = f.sim->supplies();
            supplies.guns.guns.fill(false);
            f.sim->supply(supplies);
        }
        f.in.move = {0, t >= 1.5f && t < 3.0f ? 1.0f : 0.0f};
        if (t < 1.0f || (t >= 1.5f && t < 4.0f)) return;
        REQUIRE(f.sim->guns().bare());
        const auto j = f.at();
        const Transform& chest = j.at("chest");
        for (size_t i = 0; i < 2; ++i) {
            const std::string side = i ? "_R" : "_L";
            CAPTURE(t);
            CAPTURE(side);
            const Transform& hand = j.at("hand" + side);
            const vec3 elbow = glm::inverse(chest.rotation) * (j.at("fore" + side).position - chest.position);
            if (once(t, 1)) first[i] = elbow;
            CHECK(std::abs(elbow.x) < 0.315f);
            CHECK(glm::length(elbow - first[i]) < 0.035f);
            CHECK(glm::length(hand.position - j.at("arm" + side).position) > 0.55f);
            // The first knuckle is slightly curled, well short of the weapon grip.
            const quat curl = glm::inverse(hand.rotation) * j.at("grip1" + side).rotation;
            CHECK(glm::degrees(glm::angle(curl.w < 0.0f ? -curl : curl)) < 18.0f);
        }
    });
}
