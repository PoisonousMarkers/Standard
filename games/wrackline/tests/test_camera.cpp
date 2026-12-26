// The camera over the shoulder, measured without a window: what each drawn frame shows, at 60 and at 144 a second.
#include "Sim.h"
#include "PlayerGravity.h"
#include <cstdio>
#include <doctest/doctest.h>
#include <functional>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f}; // the strip between the pen and the course, 65 m long
constexpr float kEast = -0.5f * math::kPi;

struct Shot {
    float time = 0.0f;
    CameraPose view;
    vec3 feet{0.0f};
    float side = 0.0f, dip = 0.0f, aim = 0.0f;
    MoveState state = MoveState::Ground;
};

struct Film {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    PlayerInput in;
    float turnRate = 0.0f; // degrees a second, clockwise
    std::vector<Shot> shots;

    // From standing still: a script at a frame rate. `each` is called before every frame.
    std::vector<Shot>& run(const vec3& at, float yaw, float hz, float seconds, const std::function<void(float)>& each) {
        if (sim.cameraRig().leftShoulder()) sim.swapShoulder();
        sim.start(wl::Area::Course);
        sim.motor().teleport(at);
        sim.setLook(yaw, 0.0f);
        in = {};
        turnRate = m_left = 0.0f;
        shots.clear();
        for (int i = 0; i < static_cast<int>(1.5f * hz); ++i) frame(1.0f / hz); // settle
        shots.clear();
        const int count = static_cast<int>(std::lround(seconds * hz));
        for (int i = 0; i < count; ++i) {
            const float t = static_cast<float>(i) / hz;
            each(t);
            frame(1.0f / hz);
            shots.back().time = t;
        }
        return shots;
    }

private:
    void frame(float dt) {
        constexpr float kStep = 1.0f / 60.0f;
        sim.look({turnRate * dt, 0.0f}, in.fireHeld, dt);
        m_left += dt;
        while (m_left >= kStep - 1.0e-6f) {
            sim.step(in, kStep);
            nav.step(kStep);
            physics.step(kStep);
            world.flushDestroyed();
            sim.fx.clear();
            sim.marks.clear();
            in.jumpPressed = in.crouchPressed = in.rollPressed = false;
            m_left = std::max(m_left - kStep, 0.0f);
        }
        const float alpha = math::saturate(m_left / kStep);
        shots.push_back({0.0f, sim.camera(alpha), sim.motor().feet(alpha), sim.cameraRig().side(alpha), sim.cameraRig().dip(alpha), sim.aimBlend(alpha), sim.motor().state()});
    }
    float m_left = 0.0f;
};

// The hardest edges between two times: of the eye, m/s^2, and of the view angle, degrees/s^2.
vec2 edges(const std::vector<Shot>& s, float from = 0.0f, float to = 1.0e9f) {
    vec2 most(0.0f);
    for (size_t i = 2; i < s.size(); ++i) {
        if (s[i].time < from || s[i].time >= to) continue;
        const float h = s[i].time - s[i - 1].time;
        most.x = std::max(most.x, glm::length(s[i].view.eye - 2.0f * s[i - 1].view.eye + s[i - 2].view.eye) / (h * h));
        most.y = std::max(most.y, std::abs(s[i].view.fov - 2.0f * s[i - 1].view.fov + s[i - 2].view.fov) / (h * h));
    }
    return most;
}

bool at(float t, float when) { return std::abs(t - when) < 0.001f; }

// A bit of everything: sprint, a turn, a jump, the other shoulder, a slide, aiming. Changes fall on whole steps, so
// they come in the same step at any frame rate.
void medley(Film& f, float t) {
    t += 1.0e-4f;
    f.in.move = {t >= 0.5f && t < 1.0f ? 0.5f : 0.0f, t < 3.5f ? 0.8f : 0.0f};
    f.in.sprint = t < 3.0f;
    f.in.aim = t >= 3.0f;
    f.turnRate = t >= 1.0f && t < 1.5f ? 60.0f : t >= 2.5f && t < 3.0f ? -60.0f : 0.0f;
    f.in.jumpPressed |= at(t, 1.25f);
    f.in.crouchPressed |= at(t, 2.25f);
    if (at(t, 0.75f) || at(t, 3.25f)) f.sim.swapShoulder();
}

float height(const Shot& s) { return s.view.pivot.y - s.feet.y; }
} // namespace

TEST_CASE("camera table" * doctest::skip()) {
    Film f;
    for (const float hz : {60.0f, 144.0f}) {
        std::printf("--- %.0f Hz: hardest edge of the eye and of the view angle, as in version 3 -> fluid\n", hz);
        const auto row = [&](const char* name, const vec3& from, float yaw, float a, float b, const std::function<void(float)>& each) {
            vec2 e[2];
            for (const int i : {0, 1}) {
                f.tuning.motion.fluid = i == 1;
                e[i] = edges(f.run(from, yaw, hz, b, each), a);
            }
            std::printf("%-28s %6.0f -> %4.0f m/s2   %5.0f -> %4.0f deg/s2\n", name, e[0].x, e[1].x, e[0].y, e[1].y);
        };
        row("start and stop", kOpen, kEast, 0, 2.5f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; });
        row("jog, then back", kOpen, kEast, 1.2f, 2.5f, [&](float t) { f.in.move = {0, t < 1.2f ? 1.0f : -1.0f}; });
        row("sprint and stop", kOpen, kEast, 0, 3.5f, [&](float t) { f.in.move = {0, t < 2.0f ? 1.0f : 0.0f}; f.in.sprint = t < 2.0f; });
        row("shoulder swap", kOpen, kEast, 0, 1.0f, [&](float t) { if (t == 0.0f) f.sim.swapShoulder(); });
        row("aim in and out", kOpen, kEast, 0, 2.0f, [&](float t) { f.in.aim = t < 1.0f; });
        row("crouch", kOpen, kEast, 0, 1.0f, [&](float t) { f.in.crouchPressed |= t == 0.0f; });
        row("jump off", kOpen, kEast, 0, 0.5f, [&](float t) { f.in.jumpPressed |= t == 0.0f; });
        row("land", kOpen, kEast, 0.5f, 2.0f, [&](float t) { f.in.jumpPressed |= t == 0.0f; });
        row("sprint, slide, sprint", kOpen, kEast, 0.9f, 3.5f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= at(t, 1.0f); });
        row("roll in a jog", kOpen, kEast, 0.9f, 2.5f, [&](float t) { f.in.move = {0, 1}; f.in.rollPressed |= at(t, 1.0f); });
        row("climb 1 m", {-45, 0, 17}, kEast, 0, 2.5f, [&](float t) { f.in.move = {0, 1}; f.in.jumpHeld = true; f.in.jumpPressed |= at(t, 0.75f); });
        row("climb 2 m", {-31, 0, 17}, kEast, 0, 2.5f, [&](float t) { f.in.move = {0, 1}; f.in.jumpHeld = true; f.in.jumpPressed |= at(t, 0.5f); });
        row("run away from a wall", {-28.6f, 0, 17}, -kEast, 0, 2.0f, [&](float t) { f.in.move = {0, t > 0.2f ? 1.0f : 0.0f}; });
        row("off a 3 m platform", {30, 3, 35}, 0, 0, 2.5f, [&](float) { f.in.move = {0, 1}; });
    }
}

TEST_CASE("camera: version 3 is still there, to the millimetre") {
    // Written down from the camera before MotionTuning::fluid did anything to it.
    struct Was { int frame; vec3 eye; float fov, side, dip; };
    Film f;
    f.tuning.motion.fluid = false;
    // Replay the recorded motor path too. Cancel the faster player gravity and its half-tick takeoff correction.
    constexpr float scale = kPlayerGravityScale;
    f.physics.setGravity({0.0f, -9.81f / scale, 0.0f});
    f.tuning.move.jumpSpeed = 5.0f + 0.5f * 9.81f * (1.0f - scale) / 60.0f;
    const auto& s = f.run(kOpen, kEast, 60.0f, 4.5f, [&](float t) { medley(f, t); });
    for (const Was& w : std::initializer_list<Was>{
             {20, {-51.5295f, 1.5500f, 8.4500f}, 59.408f, 1.0000f, 0.0000f},
             {50, {-48.7567f, 1.5500f, 8.7258f}, 59.989f, 0.0741f, 0.0000f},
             {72, {-46.6219f, 1.5500f, 8.7052f}, 59.999f, -1.0000f, 0.0000f},
             {84, {-45.2987f, 2.1896f, 8.4043f}, 60.000f, -1.0000f, 0.0000f},
             {100, {-43.8259f, 2.7818f, 8.6192f}, 60.000f, -1.0000f, 0.0000f},
             {136, {-41.0205f, 1.5635f, 10.0438f}, 60.000f, -1.0000f, 0.0000f},
             {142, {-40.5010f, 1.4095f, 10.3409f}, 57.567f, -1.0000f, -0.0476f},
             {160, {-38.9608f, 0.9568f, 11.7556f}, 55.233f, -1.0000f, -0.0031f},
             {185, {-36.8518f, 0.9500f, 12.9249f}, 50.182f, -1.0000f, 0.0000f},
             {200, {-35.3463f, 0.9500f, 13.2518f}, 40.001f, -0.0741f, 0.0000f},
             {215, {-34.9654f, 0.9500f, 13.6591f}, 40.000f, 1.0000f, 0.0000f},
             {260, {-34.9159f, 0.9500f, 13.6591f}, 40.000f, 1.0000f, 0.0000f},
         }) {
        CAPTURE(w.frame);
        const Shot& now = s[static_cast<size_t>(w.frame)];
        CHECK(glm::length(now.view.eye - w.eye) < 0.001f);
        CHECK(now.view.fov == doctest::Approx(w.fov).epsilon(0.0001));
        CHECK(std::abs(now.side - w.side) < 0.0005f);
        CHECK(std::abs(now.dip - w.dip) < 0.0005f);
    }
    for (const Shot& x : s) REQUIRE(x.view.roll == 0.0f);
}

TEST_CASE("camera: the same at 60 and at 144 frames a second") {
    Film f;
    const auto a = f.run(kOpen, kEast, 60.0f, 4.5f, [&](float t) { medley(f, t); });
    const auto b = f.run(kOpen, kEast, 144.0f, 4.5f, [&](float t) { medley(f, t); });
    float eye = 0.0f, angle = 0.0f, roll = 0.0f;
    for (size_t k = 1; k <= 54; ++k) { // twelve times a second they show the same moment
        const CameraPose &x = a[5 * k - 1].view, &y = b[12 * k - 1].view;
        eye = std::max(eye, glm::length(x.eye - y.eye));
        angle = std::max(angle, std::abs(x.fov - y.fov));
        roll = std::max(roll, std::abs(math::degrees(x.roll - y.roll)));
    }
    MESSAGE("eye " << eye << " m, angle " << angle << " degrees, roll " << roll << " degrees");
    CHECK(eye < 0.03f);
    CHECK(angle < 0.1f);
    CHECK(roll < 0.03f);
}

TEST_CASE("camera: over to the other shoulder without an edge") {
    Film f;
    for (const float hz : {60.0f, 144.0f}) {
        CAPTURE(hz);
        const auto s = f.run(kOpen, kEast, hz, 1.0f, [&](float t) { if (t == 0.0f) f.sim.swapShoulder(); });
        CHECK(edges(s).x < (hz > 100.0f ? 200.0f : 100.0f)); // was 461 and 240
        for (size_t i = 1; i < s.size(); ++i) {
            REQUIRE(s[i].side <= s[i - 1].side); // never back, never past it
            REQUIRE(s[i].side >= -1.0f);
            if (s[i].time > 0.09f + 1.0f / hz) CHECK(s[i].side < 0.35f); // well on the way in half the old time
            if (s[i].time > 1.4f * 0.18f + 2.0f / 60.0f) REQUIRE(s[i].side == -1.0f);
        }
        // Pressed again on the way, at any moment: back without a jolt, and never outside.
        for (int k = 1; k < 16; ++k) {
            CAPTURE(k);
            const float again = static_cast<float>(k) / 60.0f;
            bool done = false;
            const auto r = f.run(kOpen, kEast, hz, 1.0f, [&](float t) {
                if (t == 0.0f) f.sim.swapShoulder();
                if (!done && t >= again - 0.001f) f.sim.swapShoulder(), done = true;
            });
            CHECK(edges(r).x < (hz > 100.0f ? 330.0f : 160.0f));
            for (const Shot& x : r) REQUIRE(std::abs(x.side) <= 1.0f);
            CHECK(r.back().side == 1.0f);
        }
    }
}

TEST_CASE("camera: a sprint opens the view and draws it back, softly") {
    Film f;
    for (const float hz : {60.0f, 144.0f}) {
        CAPTURE(hz);
        const auto s = f.run(kOpen, kEast, hz, 4.5f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = t < 3.5f; f.in.crouchPressed |= at(t, 1.5f); });
        CHECK(edges(s).y < (hz > 100.0f ? 600.0f : 300.0f)); // was 5393 and 2247
        for (const Shot& x : s) {
            REQUIRE(x.view.fov < 60.001f);
            REQUIRE(x.view.distance < 2.8501f);
            if (x.time > 1.3f && x.time < 3.5f) REQUIRE(x.view.fov > 59.5f); // it doesn't pump in and out through a slide
        }
        CHECK(s.back().view.distance == doctest::Approx(2.6f).epsilon(0.002));
        CHECK(s.back().view.fov == doctest::Approx(55.0f).epsilon(0.002));
        const auto aimed = f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.in.move = {0.3f, 0.9f}; f.in.sprint = true; f.in.aim = t > 1.5f; f.turnRate = 90.0f; });
        for (const Shot& x : aimed) {
            if (x.aim < 1.0f) continue;
            REQUIRE(x.view.distance <= 1.3001f);
            REQUIRE(x.view.fov == doctest::Approx(40.0f));
            REQUIRE(x.view.roll == 0.0f);
        }
        CHECK(aimed.back().aim == 1.0f);
    }
}

TEST_CASE("camera: a landing is a hit, not a jolt") {
    Film f;
    for (const float hz : {60.0f, 144.0f}) {
        CAPTURE(hz);
        const auto s = f.run(kOpen, kEast, hz, 2.0f, [&](float t) { f.in.jumpPressed |= t == 0.0f; });
        CHECK(edges(s).x < (hz > 100.0f ? 200.0f : 100.0f)); // was 542 and 282
        size_t down = 1;
        while (s[down].time < 0.5f || s[down].feet.y > 0.001f) ++down; // as drawn
        size_t lowest = down, deepest = down;
        for (size_t i = down; i < s.size(); ++i) {
            if (height(s[i]) < height(s[lowest])) lowest = i;
            if (s[i].dip < s[deepest].dip) deepest = i;
        }
        CHECK(s[deepest].time - s[down].time < 0.125f);
        CHECK(s[lowest].time - s[down].time < 0.125f);
        CHECK(s[deepest].dip == doctest::Approx(-0.06f).epsilon(0.05)); // CameraTuning::landDip, from the same 1.27 m drop
        CHECK(height(s[lowest]) == doctest::Approx(1.55f - 0.06f).epsilon(0.005));
        for (const Shot& x : s) REQUIRE(std::abs(height(x) - 1.55f) < 0.2f);
        CHECK(height(s.back()) == doctest::Approx(1.55f).epsilon(0.001));
    }
}

TEST_CASE("camera: the view tips into a turn of the body and nothing else") {
    Film f;
    const auto most = [](const std::vector<Shot>& s, float a, float b) {
        vec2 r(0.0f);
        for (const Shot& x : s)
            if (x.time >= a && x.time < b) r = {std::min(r.x, math::degrees(x.view.roll)), std::max(r.y, math::degrees(x.view.roll))};
        return r;
    };
    // A sprint round to the right, then to the left.
    const auto s = f.run({-50, 0, 6}, kEast, 60.0f, 3.0f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = true; f.turnRate = t < 1.0f ? 0.0f : t < 1.5f ? 180.0f : t < 2.5f ? -180.0f : 0.0f; });
    CHECK(most(s, 0.0f, 1.0f).y < 0.01f);
    CHECK(most(s, 1.0f, 1.5f).y > 0.5f);
    CHECK(most(s, 1.0f, 1.5f).x > -0.01f);
    CHECK(most(s, 1.8f, 2.5f).x < -0.6f);
    CHECK(most(s, 0.0f, 3.0f).x > -1.0f);
    CHECK(most(s, 0.0f, 3.0f).y < 1.0f);
    for (const Shot& x : s) { // the middle of the screen stays where the look is; the right side goes down in a turn to the right
        REQUIRE(glm::length(x.view.rotation() * math::kForward - x.view.forward()) < 1.0e-5f);
        const float side = (x.view.rotation() * math::kRight).y;
        if (std::abs(x.view.roll) > 1.0e-3f) REQUIRE(side * x.view.roll < 0.0f);
    }
    // Looking round on the spot, however wildly.
    const auto still = f.run(kOpen, kEast, 60.0f, 2.0f, [&](float t) { f.turnRate = 600.0f * std::sin(9.0f * t); });
    for (const Shot& x : still) REQUIRE(x.view.roll == 0.0f);
    // Steering a slide: a little, the way it is steered.
    const auto slide = f.run(kOpen, kEast, 60.0f, 1.8f, [&](float t) { f.in.move = {t > 1.0f ? 0.7f : 0.0f, 0.7f}; f.in.sprint = true; f.in.crouchPressed |= at(t, 1.0f); });
    CHECK(slide.back().state == MoveState::Slide);
    CHECK(most(slide, 1.0f, 1.8f).y > 0.05f);
    CHECK(most(slide, 1.0f, 1.8f).y < 0.5f);
    CHECK(most(slide, 1.0f, 1.8f).x > -0.01f);
}

TEST_CASE("camera: away from a wall in one move") {
    Film f;
    for (const float hz : {60.0f, 144.0f}) {
        CAPTURE(hz);
        const auto s = f.run({-28.6f, 0, 17}, -kEast, hz, 2.0f, [&](float t) { f.in.move = {0, t > 0.2f ? 1.0f : 0.0f}; });
        CHECK(s.front().view.distance < 0.5f);
        CHECK(s.back().view.distance == doctest::Approx(2.6f).epsilon(0.002));
        CHECK(edges(s).x < (hz > 100.0f ? 150.0f : 70.0f)); // was 1618 and 578: 8 cm to and fro, every step
        for (size_t i = 1; i < s.size(); ++i) REQUIRE(s[i].view.distance > s[i - 1].view.distance - 0.002f);
    }
    // Between the steps, too, the eye is never inside anything.
    for (const vec3& p : {vec3(-59.4f, 0, -39.4f), vec3(-52.1f, 0, -37), vec3(-9.65f, 0, 17), vec3(39, 0, -14), vec3(-3.5f, 0, 21)}) {
        int inside = 0, i = 0;
        f.run(p, 0.0f, 144.0f, 3.0f, [&](float t) {
            f.turnRate = 400.0f;
            f.in.move = {0.6f * std::sin(5.0f * t), 0.6f * std::cos(3.0f * t)};
            if (++i % 60 == 0) f.sim.swapShoulder();
            if (f.shots.empty()) return;
            inside += !f.physics.overlapSphere(f.shots.back().view.eye, 0.1f, kLayerWorld, false).empty();
        });
        CHECK(inside == 0);
    }
}

TEST_CASE("camera: F4 in the middle of a move doesn't throw the view") {
    Film f;
    for (const bool to : {true, false}) {
        CAPTURE(to);
        for (const float when : {0.8f, 1.1f, 1.4f, 2.3f}) {
            CAPTURE(when);
            f.tuning.motion.fluid = !to;
            const auto s = f.run(kOpen, kEast, 60.0f, 4.0f, [&](float t) {
                if (t >= when) f.tuning.motion.fluid = to;
                f.in.move = {0, 1};
                f.in.sprint = true;
                f.in.jumpPressed |= at(t, 0.5f) || at(t, 2.25f);
                if (at(t, 1.0f) || at(t, 1.35f)) f.sim.swapShoulder();
            });
            for (size_t i = 1; i < s.size(); ++i) REQUIRE(glm::length((s[i].view.eye - s[i].feet) - (s[i - 1].view.eye - s[i - 1].feet)) < 0.3f);
            CHECK(s.back().side == 1.0f);
            CHECK(s.back().view.distance == doctest::Approx(to ? 2.85f : 2.6f).epsilon(0.002));
            CHECK(s.back().view.fov == doctest::Approx(60.0f).epsilon(0.002));
        }
    }
}
