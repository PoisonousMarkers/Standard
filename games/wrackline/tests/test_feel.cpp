#include "Feel.h"
#include <cstdio>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f}; // the strip between the pen and the course, 65 m long
const float kEast = -0.5f * math::kPi;
}

TEST_CASE("feel table" * doctest::skip()) {
    Feel f;
    const auto row = [&](const char* name, const std::vector<FeelFrame>& fr, float a, float b) {
        const Slip s = slip(fr, a, b);
        const auto j = jolt(fr, a, b);
        const vec2 g = footing(fr, a, b);
        std::printf("%-34s slip mean %.2f p95 %.2f total %.2f m | flight %2.0f%% | jolt %6.0f %-8s | sole %.3f..%.3f\n", name, s.mean, s.worst, s.distance, 100 * flight(fr, a, b), j.first, j.second.c_str(), g.x, g.y);
    };
    for (const float hz : {60.0f, 144.0f}) {
        std::printf("--- %.0f Hz\n", hz);
        struct Gait { const char* name; vec2 move; bool sprint, aim, crouch; };
        for (const Gait& g : {Gait{"jog", {0, 1}, false, false, false}, Gait{"sprint", {0, 1}, true, false, false}, Gait{"aimed walk", {0, 1}, false, true, false},
                              Gait{"crouched", {0, 1}, false, false, true}, Gait{"backwards", {0, -1}, false, false, false}, Gait{"sideways", {1, 0}, false, false, false}, Gait{"diagonal", {0.7f, 0.7f}, false, false, false}}) {
            const vec3 at = g.move.y < 0 ? vec3(0, 0, 8) : g.move.x == 1.0f ? vec3(-20, 0, 4) : kOpen;
            const float yaw = g.move.x == 1.0f ? 0.0f : kEast;
            auto& fr = f.run(at, yaw, hz, 4.0f, [&](float t) {
                if (t == 0.0f) f.in.crouchPressed = g.crouch;
                f.in.aim = g.aim;
                f.in.move = t < 2.5f ? g.move : vec2(0.0f);
                f.in.sprint = g.sprint && t < 2.5f;
            });
            char n[64];
            std::snprintf(n, sizeof n, "%s: start", g.name);
            row(n, fr, 0.0f, 0.5f);
            std::snprintf(n, sizeof n, "%s: steady", g.name);
            row(n, fr, 1.2f, 2.5f);
            std::snprintf(n, sizeof n, "%s: stop", g.name);
            row(n, fr, 2.5f, 3.3f);
        }
        row("turn 90 on the spot", f.run(kOpen, kEast, hz, 1.5f, [&](float t) { f.turnRate = t < 0.3f ? 300.0f : 0.0f; }), 0.0f, 1.5f);
        row("turn 180 slowly on the spot", f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.turnRate = t < 1.8f ? 100.0f : 0.0f; }), 0.0f, 2.5f);
        row("small looks round, +-20", f.run(kOpen, kEast, hz, 3.0f, [&](float t) { f.turnRate = std::fmod(t, 1.0f) < 0.5f ? 40.0f : -40.0f; }), 0.0f, 3.0f);
        row("forward then back", f.run({-30, 0, 8}, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, t < 1.2f ? 1.0f : -1.0f}; }), 1.2f, 2.0f);
        row("jog, view swings 180", f.run({-30, 0, 8}, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, 1}; f.turnRate = t > 1.2f && t < 1.6f ? 450.0f : 0.0f; }), 1.2f, 2.0f);
        row("zigzag", f.run(kOpen, kEast, hz, 4.0f, [&](float t) { f.in.move = {std::fmod(t, 0.8f) < 0.4f ? 0.7f : -0.7f, 0.7f}; }), 0.5f, 4.0f);
        row("jog, jump, land", f.run(kOpen, kEast, hz, 3.0f, [&](float t) { f.in.move = {0, 1}; f.in.jumpPressed |= std::abs(t - 1.0f) < 0.001f; }), 0.9f, 3.0f);
        row("sprint, slide, up", f.run(kOpen, kEast, hz, 3.5f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= std::abs(t - 1.0f) < 0.001f; }), 0.9f, 2.6f);
        row("jog, roll, jog", f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, 1}; f.in.rollPressed |= std::abs(t - 1.0f) < 0.001f; }), 0.9f, 2.2f);
        row("climb 1 m", f.run({-46, 0, 17}, kEast, hz, 2.5f, [&](float) { f.in.move = {0, 1}; f.in.jumpHeld = true; }), 0.5f, 2.0f);
        row("crouch, stand", f.run(kOpen, kEast, hz, 2.0f, [&](float t) { f.in.crouchPressed |= std::abs(t - 0.5f) < 0.001f || std::abs(t - 1.25f) < 0.001f; }), 0.4f, 2.0f);
        row("jog, shoulder swap", f.run(kOpen, kEast, hz, 2.0f, [&](float t) { f.in.move = {0, 1}; if (t == 1.0f) f.sim->swapShoulder(); }), 0.9f, 1.8f);
        row("15 degrees up", f.run({19, 0, 29}, -kEast, hz, 3.0f, [&](float) { f.in.move = {0, 1}; }), 1.0f, 2.5f);
        row("8 degrees down", f.run({-20, 3, 29}, -kEast, hz, 3.0f, [&](float) { f.in.move = {0, 1}; }), 1.2f, 3.0f);
        row("standing on 25 degrees", f.run({25, 1.5f, 36}, kEast, hz, 1.0f, [&](float) {}), 0.5f, 1.0f);
        f.in = {};
        // The lean of a start and a stop at this frame rate.
        const auto& fr = f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; });
        float go = 0, stop = 0;
        for (const FeelFrame& x : fr) (x.time < 0.4f ? go : x.time > 1.5f ? stop : go) = x.time < 0.4f ? std::max(go, -x.lean.z) : x.time > 1.5f ? std::min(stop, -x.lean.z) : go;
        std::printf("lean of the chest: start %.3f, stop %.3f\n", go, stop);
        // Camera edges: acceleration of the eye across, m/s^2
        const auto edge = [&](const char* name, const std::vector<FeelFrame>& c, float a, float b) {
            float most = 0, fov = 0;
            for (size_t i = 2; i < c.size(); ++i) {
                if (!between(c[i], a, b)) continue;
                const float h = c[i].time - c[i - 1].time;
                most = std::max(most, glm::length(c[i].eye - 2.0f * c[i - 1].eye + c[i - 2].eye) / (h * h));
                fov = std::max(fov, std::abs(c[i].fov - 2.0f * c[i - 1].fov + c[i - 2].fov) / (h * h));
            }
            std::printf("camera %-24s eye %.0f m/s2, view angle %.0f deg/s2\n", name, most, fov);
        };
        edge("start", fr, 0.0f, 0.6f);
        edge("stop", fr, 1.5f, 2.2f);
        edge("shoulder swap", f.run(kOpen, kEast, hz, 1.0f, [&](float t) { if (t == 0.0f) f.sim->swapShoulder(); }), 0.0f, 1.0f);
        edge("aim in and out", f.run(kOpen, kEast, hz, 2.0f, [&](float t) { f.in.aim = t < 1.0f; }), 0.0f, 2.0f);
        edge("sprint on and off", f.run(kOpen, kEast, hz, 3.0f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = t > 1.0f && t < 2.0f; }), 0.9f, 3.0f);
        edge("crouch", f.run(kOpen, kEast, hz, 1.0f, [&](float t) { f.in.crouchPressed |= t == 0.0f; }), 0.0f, 1.0f);
        edge("slide", f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= std::abs(t - 1.0f) < 0.001f; }), 0.9f, 2.5f);
        edge("roll", f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, 1}; f.in.rollPressed |= std::abs(t - 1.0f) < 0.001f; }), 0.9f, 2.5f);
        edge("climb", f.run({-46, 0, 17}, kEast, hz, 2.5f, [&](float) { f.in.move = {0, 1}; f.in.jumpHeld = true; }), 0.5f, 2.0f);
        edge("land from a jump", f.run(kOpen, kEast, hz, 2.0f, [&](float t) { f.in.jumpPressed |= t == 0.0f; }), 0.0f, 2.0f);
    }
}
