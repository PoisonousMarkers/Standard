// How a gun is carried, worked on and aimed: what the body does with it, as it is drawn.
#include "Feel.h"

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;
bool once(float t, float at) { return std::abs(t - at) < 0.001f; }
vec3 barrel(const FeelFrame& f) { return f.gun.turn * vec3(0, 0, -1); }
float degrees(const vec3& a, const vec3& b) { return glm::degrees(std::acos(math::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f))); }
// Of all frames between two times.
template <class T> std::pair<float, float> range(const Feel& f, float from, float to, T value) {
    std::pair<float, float> r{1e9f, -1e9f};
    for (const FeelFrame& x : f.frames)
        if (x.time >= from && x.time <= to) r = {std::min(r.first, value(x)), std::max(r.second, value(x))};
    return r;
}
}

TEST_CASE("a gun is worked on close to the chest, never quite still, and never held up to the sky") {
    Feel f;
    for (const int gun : {kHalyard, kScupper, kBodkin})
        for (const bool empty : {false, true}) {
            CAPTURE(gun);
            CAPTURE(empty);
            const WeaponTuning& w = f.tuning.weapons[static_cast<size_t>(gun)];
            f.run(kOpen, kEast, 60.0f, 9.0f, [&](float t) {
                if (once(t, 0)) f.in.selectWeapon = gun;
                const int left = f.sim->guns().ammo();
                const bool fire = t >= 0.8f && t < 5.5f && f.sim->guns().current() == gun && !f.sim->guns().reloading() && (empty ? left > 0 : t < 0.9f && left == w.magazine);
                f.in.firePressed = fire && (w.automatic ? !f.in.fireHeld : true);
                f.in.fireHeld = fire;
                if (!empty && once(t, 1.3f)) f.in.reloadPressed = true;
            });
            f.in = {};
            std::vector<FeelFrame> at; // the middle of it
            for (const FeelFrame& x : f.frames)
                if (x.reload > 0.2f && x.reload < 0.8f) at.push_back(x);
            REQUIRE(at.size() > 20);
            float up = -90.0f, still = 1e9f;
            const size_t window = 15; // a quarter of a second
            for (size_t i = 0; i < at.size(); ++i) {
                up = std::max(up, glm::degrees(std::asin(math::clamp(barrel(at[i]).y, -1.0f, 1.0f))));
                if (i + window >= at.size()) continue;
                float moved = 0.0f;
                for (size_t k = i; k < i + window; ++k) moved = std::max(moved, glm::length(at[k].gun.at - at[i].gun.at) + 0.3f * glm::radians(degrees(barrel(at[k]), barrel(at[i]))));
                still = std::min(still, moved);
            }
            CHECK(up < 31.0f);
            CHECK(still > 0.003f);
        }
}

TEST_CASE("aimed, the elbow at the grip hangs under the gun") {
    Feel f;
    for (const int gun : {kHalyard, kScupper}) {
        CAPTURE(gun);
        f.run(kOpen, kEast, 60.0f, 2.0f, [&](float t) {
            if (once(t, 0)) f.in.selectWeapon = gun;
            f.in.aim = true;
        });
        const FeelFrame& x = f.frames.back();
        const vec3 down = x.joints.at("hand_R") - x.joints.at("fore_R");
        CAPTURE(down.x);
        CAPTURE(down.y);
        CHECK(down.y > -0.05f); // the forearm level at most: the breast plate holds the elbow up
        CHECK(std::abs(down.x) < 0.13f); // metres of the 0.31 of a forearm: not out to the side
    }
}

TEST_CASE("in a sprint a long gun is carried across the chest; in a jog it hangs low") {
    Feel f;
    for (const int gun : {kHalyard, kScupper}) {
        CAPTURE(gun);
        for (const bool sprint : {false, true}) {
            f.run(kOpen, kEast, 60.0f, 3.0f, [&](float t) {
                if (once(t, 0)) f.in.selectWeapon = gun;
                f.in.move = {0, 1}, f.in.sprint = sprint;
            });
            const auto up = range(f, 1.8f, 3.0f, [](const FeelFrame& x) { return barrel(x).y; });
            const auto left = range(f, 1.8f, 3.0f, [](const FeelFrame& x) { return -barrel(x).x; });
            const auto height = range(f, 1.8f, 3.0f, [](const FeelFrame& x) { return x.gun.at.y; });
            CAPTURE(sprint);
            CAPTURE(up.first);
            CAPTURE(up.second);
            CHECK(left.first > (sprint ? 0.18f : 0.05f));
            CHECK(up.second < (sprint ? 0.36f : -0.2f)); // the muzzle never goes up past the shoulder
            CHECK(height.second - height.first > 0.02f); // every step is in it
        }
    }
}

TEST_CASE("in a jump the gun floats up, and sinks when the boots are down again") {
    Feel f;
    f.run(kOpen, kEast, 60.0f, 3.0f, [&](float t) { f.in.jumpPressed |= once(t, 1.0f); });
    float before = 0.0f, stood = 0.0f, high = -1.0f, low = 1.0f;
    const auto over = [](const FeelFrame& x) { return x.gun.at.y - x.joints.at("chest").y; };
    bool flew = false;
    for (const FeelFrame& x : f.frames) {
        if (x.time < 1.0f) before = over(x), stood = x.gun.at.y - x.feet.y;
        else if (x.state == MoveState::Air) flew = true, high = std::max(high, over(x) - before);
        else if (flew) low = std::min(low, x.gun.at.y - x.feet.y - stood);
    }
    CHECK(flew);
    CHECK(high > 0.03f);
    CHECK(low < -0.04f); // with the whole of the body, down to the bent legs and no further
}
