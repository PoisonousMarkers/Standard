// Reloads as a job for the whole body, and guns that keep clear of legs, ground and each other's way.
#include "Feel.h"
#include "ReloadBody.h"
#include "Trunk.h"

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;
bool once(float t, float at) { return std::abs(t - at) < 0.001f; }
float degrees(const vec3& a, const vec3& b) { return glm::degrees(std::acos(math::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f))); }
// How far two stretches come together.
float apart(const vec3& a, const vec3& b, const vec3& c, const vec3& d) {
    float least = 1e9f;
    for (int i = 0; i <= 40; ++i) {
        const vec3 p = math::lerp(a, b, static_cast<float>(i) / 40.0f), l = d - c;
        least = std::min(least, glm::length(p - c - l * math::saturate(glm::dot(p - c, l) / glm::dot(l, l))));
    }
    return least;
}
void give(Feel& f, int gun, int other = -1) {
    Sim::Supplies all = f.sim->supplies();
    all.guns.guns.fill(false);
    all.guns.rounds.fill(999);
    for (const int g : {gun, other}) if (g >= 0) all.guns.guns[static_cast<size_t>(g)] = true;
    f.sim->supply(all);
    f.in.selectWeapon = gun;
}
}

TEST_CASE("the key poses of a reload run into each other") {
    for (int gun = 0; gun < kWeaponCount; ++gun)
        for (const bool dry : {false, true}) {
            ReloadView v;
            v.fresh = v.active = true, v.dry = dry, v.at = 0.0f;
            CAPTURE(gun);
            CAPTURE(dry);
            ReloadBody last = reloadBody(v, gun);
            for (int i = 1; i <= 264; ++i) { // 120 a second
                v.at = static_cast<float>(i) / 264.0f;
                const ReloadBody now = reloadBody(v, gun);
                for (const auto part : {&ReloadBody::at, &ReloadBody::hips}) CHECK(glm::length(now.*part - last.*part) * 120.0f < 1.2f); // m/s
                for (const auto part : {&ReloadBody::turn, &ReloadBody::chest, &ReloadBody::head}) CHECK(glm::length(now.*part - last.*part) * 120.0f < 6.0f); // radians/s
                last = now;
            }
        }
}

TEST_CASE("in a reload the shoulders turn to the gun, the weight shifts, and the free elbow stays low") {
    Feel f;
    for (const int gun : {static_cast<int>(kHalyard), static_cast<int>(kScupper), static_cast<int>(kBollard), static_cast<int>(kLongshore)}) {
        CAPTURE(gun);
        f.run(kOpen, kEast, 60.0f, 6.0f, [&](float t) {
            if (once(t, 0)) give(f, gun);
            f.in.fireHeld = f.in.firePressed = t > 1.0f && t < 1.02f;
            f.in.reloadPressed |= once(t, 1.3f);
        });
        vec2 turned(9.0f, -9.0f), over(9.0f, -9.0f);
        float elbow = -9.0f;
        for (const FeelFrame& x : f.frames) {
            if (x.reload <= 0.15f || x.reload >= 0.85f) continue;
            const float way = x.joints.at("pelvis").x;
            over = {std::min(over.x, way), std::max(over.y, way)};
            const float chest = std::atan2(-x.lean.z, x.lean.y);
            turned = {std::min(turned.x, chest), std::max(turned.y, chest)};
            elbow = std::max(elbow, x.joints.at("fore_L").y - std::max(x.joints.at("hand_L").y, x.joints.at("chest").y - 0.20f));
        }
        CHECK(over.y - over.x > 0.05f);     // metres the hips go; before: 0.01
        CHECK(turned.y - turned.x > 0.09f); // radians the chest bows and comes up again
        CHECK(elbow < 0.28f);               // the hand on the pouch, the elbow behind it: it hangs from the shoulder, and goes no higher than the work asks for
    }
}

TEST_CASE("in a jump the barrel passes over the knees") {
    Feel f;
    for (const int gun : {static_cast<int>(kHalyard), static_cast<int>(kScupper), static_cast<int>(kLongshore), static_cast<int>(kDonkey)}) {
        CAPTURE(gun);
        f.run(kOpen, kEast, 60.0f, 3.2f, [&](float t) {
            if (once(t, 0)) give(f, gun);
            f.in.move = {0, 1};
            f.in.jumpPressed |= once(t, 1.8f);
        });
        float least = 9.0f;
        for (const FeelFrame& x : f.frames) {
            if (x.time < 1.0f) continue;
            const vec3 along = x.gun.turn * vec3(0, 0, -1);
            for (const char* s : {"L", "R"}) least = std::min(least, apart(x.gun.at + along * 0.05f, x.gun.at + along * (0.9f * gunLength(gun) - 0.45f), x.joints.at(std::string("thigh_") + s) * 0.3f + x.joints.at(std::string("shin_") + s) * 0.7f, x.joints.at(std::string("shin_") + s)));
        }
        CHECK(least > 0.085f); // metres from the middle of the leg; it went right through
    }
}

TEST_CASE("in a slide the gun on the back stays with the back") {
    Feel f;
    f.run(kOpen, kEast, 60.0f, 3.2f, [&](float t) {
        if (once(t, 0)) give(f, kHalyard, kScupper);
        f.in.move = {0, 1}, f.in.sprint = true;
        f.in.crouchPressed |= once(t, 1.8f);
        if (t < 1.0f) return;
        const mat4 body = f.figure.gunFrame(kScupper).body;
        const vec3 up = f.frames.empty() ? math::kUp : f.frames.back().lean; // of the picture before
        const vec3 along = glm::inverse(glm::angleAxis(kEast, math::kUp)) * -vec3(body[2]);
        CHECK(degrees(-along, up) < 45.0f); // it stood across the back, 72 degrees round
        for (const float z : {0.4f, -0.4f}) CHECK((body * vec4(0.0f, 0.0f, z, 1.0f)).y > f.sim->motor().feet().y - 0.03f);
    });
}

TEST_CASE("in a roll no gun goes into the ground") {
    Feel f;
    for (const int held : {kHalyard, kScupper}) {
        float least = 9.0f, when = 0.0f;
        int which = -1;
        f.run(kOpen, kEast, 60.0f, 2.4f, [&](float t) {
            if (once(t, 0)) give(f, kHalyard, kScupper), f.in.selectWeapon = held;
            f.in.move = {0, 1};
            f.in.rollPressed |= once(t, 1.2f);
            if (t < 1.2f) return;
            for (const int g : {kHalyard, kScupper})
                for (const float z : {0.3f, -0.45f}) {
                    const float high = (f.figure.gunFrame(g).body * vec4(0.0f, 0.0f, z, 1.0f)).y - f.sim->motor().feet().y;
                    if (high < least) least = high, when = t, which = g;
                }
        });
        CAPTURE(held);
        CAPTURE(which);
        CAPTURE(when);
        CHECK(least > 0.0f);
    }
}

TEST_CASE("from one shoulder to the other the gun takes a quarter of a second, aimed it is there at once") {
    Feel f;
    for (const bool aim : {false, true}) {
        CAPTURE(aim);
        f.run(kOpen, kEast, 120.0f, 3.0f, [&](float t) {
            f.in.aim = aim;
            if (once(t, 1.5f)) f.sim->swapShoulder();
        });
        // The middle of the gun: the grip itself hardly leaves the middle of the body when it is carried low.
        const auto across = [&](const FeelFrame& x) { return x.gun.at.x + 0.3f * (x.gun.turn * vec3(0, 0, -1)).x - x.joints.at("pelvis").x; };
        const float from = across(f.frames[170]), to = across(f.frames.back());
        float off = 0.0f, on = 0.0f;
        bool there = false;
        for (const FeelFrame& x : f.frames) {
            const float u = (across(x) - from) / (to - from);
            if (x.time < 1.5f) continue;
            if (u < 0.1f) off = x.time;
            there |= u >= 0.8f; // the rest is the body settling on that side
            if (!there) on = x.time;
        }
        CAPTURE(from);
        CAPTURE(to);
        CAPTURE(on - off);
        CHECK(on - off < (aim ? 0.24f : 0.42f));
        if (!aim) CHECK(on - off > 0.11f);
    }
}

TEST_CASE("what follows a value stiffly comes to rest on it") {
    // The neck in a held aim did not: it swung up by itself, 40 degrees in half a second.
    for (const float quick : {20.0f, 60.0f, 110.0f, 160.0f})
        for (const float hz : {30.0f, 60.0f, 144.0f}) {
            CAPTURE(quick);
            CAPTURE(hz);
            Weight w;
            w.put(0.02f);
            for (int i = 0; i < static_cast<int>(4.0f * hz); ++i) w.to(0.0f, quick, 0.9f, 1.0f / hz);
            CHECK(std::abs(w.at) < 1e-3f);
        }
}
