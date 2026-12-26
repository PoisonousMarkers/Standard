#include "Feel.h"
#include <cstdio>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f}; // the strip between the pen and the course, 65 m long
const float kEast = -0.5f * math::kPi;
// Onto the 1 m hurdle from in front of it.
void climb(Feel& f, float) {
    const float x = f.sim->motor().feet().x;
    f.in.move = {0, 1};
    f.in.jumpHeld = true;
    f.in.jumpPressed = x > -42.2f && x < -41.6f && f.sim->motor().state() == MoveState::Ground;
}
// Every move there is, one after the other.
struct Move {
    std::string name;
    vec3 at;
    float seconds;
    std::function<void(Feel&, float)> play;
};
bool once(float t, float at) { return std::abs(t - at) < 0.001f; }
const std::vector<Move> kMoves{
    {"jog and stop", kOpen, 2.5f, [](Feel& f, float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; }},
    {"backwards and stop", {0, 0, 8}, 2.5f, [](Feel& f, float t) { f.in.move = {0, t < 1.5f ? -1.0f : 0.0f}; }},
    {"sideways and stop", kOpen, 2.0f, [](Feel& f, float t) { f.in.move = {t < 1.0f ? 1.0f : 0.0f, 0}; }},
    {"crouched", kOpen, 2.5f, [](Feel& f, float t) { f.in.crouchPressed |= once(t, 0.0f); f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; }},
    {"aimed walk", kOpen, 2.5f, [](Feel& f, float t) { f.in.aim = true; f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; }},
    {"sprint and stop", kOpen, 2.5f, [](Feel& f, float t) { f.in.sprint = t < 1.5f; f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; }},
    {"forward, then back", {-30, 0, 8}, 2.5f, [](Feel& f, float t) { f.in.move = {0, t < 1.2f ? 1.0f : -1.0f}; }},
    {"zigzag", kOpen, 3.0f, [](Feel& f, float t) { f.in.move = {std::fmod(t, 0.8f) < 0.4f ? 0.7f : -0.7f, 0.7f}; }},
    {"a stick barely pushed", kOpen, 3.0f, [](Feel& f, float) { f.in.move = {0, 0.12f}; }},
    {"taps", kOpen, 2.0f, [](Feel& f, float t) { f.in.move = {0, std::fmod(t, 0.3f) < 0.1f ? 1.0f : 0.0f}; }},
    {"a flick right round", kOpen, 1.5f, [](Feel& f, float t) { f.turnRate = t < 0.3f ? 600.0f : 0.0f; }},
    {"turning on the spot", kOpen, 2.0f, [](Feel& f, float t) { f.turnRate = t < 0.5f ? 300.0f : t < 1.3f ? -120.0f : 0.0f; }},
};
// These leave the ground or go over the floor on something else than the feet.
const std::vector<Move> kLeaps{
    {"jump on the spot", kOpen, 1.8f, [](Feel& f, float t) { f.in.jumpPressed |= once(t, 0.0f); }},
    {"jog and jump", kOpen, 2.5f, [](Feel& f, float t) { f.in.move = {0, 1}; f.in.jumpPressed |= once(t, 1.0f); }},
    {"slide", kOpen, 2.8f, [](Feel& f, float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= once(t, 1.0f); }},
    {"slide off a ramp", {-5.5f, 3, 29}, 3.0f, [](Feel& f, float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= once(t, 0.6f); }},
    {"roll", kOpen, 2.2f, [](Feel& f, float t) { f.in.move = {0, 1}; f.in.rollPressed |= once(t, 1.0f); }},
    {"climb 1 m", {-45, 0, 17}, 2.0f, climb},
    {"up a ramp", {19, 0, 29}, 2.5f, [](Feel& f, float) { f.in.move = {0, 1}; }},
};
float facing(const Move& m) { return m.name.find("ramp") == std::string::npos ? kEast : -kEast; }
constexpr float kRates[] = {30.0f, 60.0f, 144.0f};
}

TEST_CASE("a front kick plants the left boot and drives the right sole through the hit point") {
    Feel f;
    const auto& frames = f.run(kOpen, kEast, 60.0f, 0.85f, [&](float t) { f.in.melee = once(t, 0.0f); });
    bool connects = false;
    for (const FeelFrame& frame : frames) {
        if (frame.time > 0.20f && frame.time < 0.30f) {
            const vec3 sole = frame.ball[1] - frame.feet;
            if (glm::length(sole - vec3(1.10f, 0.65f, 0.0f)) < 0.10f) connects = true;
        }
        CHECK(std::abs(frame.sole[0]) < 0.025f);
        CHECK(glm::length(frame.ball[0] - frames.front().ball[0]) < 0.035f);
    }
    CHECK(connects);
    CHECK(std::abs(frames.back().sole[1]) < 0.025f);
    CHECK(glm::length(frames.back().ball[1] - frames.front().ball[1]) < 0.035f);
}

TEST_CASE("feet that bear weight stay where they are, at any frame rate") {
    Feel f;
    for (const float hz : kRates) {
        for (const Move& m : kMoves) {
            const Slip s = slip(f.run(m.at, kEast, hz, m.seconds, [&](float t) { m.play(f, t); }), 0.0f, m.seconds);
            CAPTURE(m.name);
            CAPTURE(hz);
            CHECK(s.mean < 0.25f); // m/s, a foot; the old way: 0.2 at a steady run, over 1 in every start and turn
            // And they don't stay behind either.
            for (const FeelFrame& x : f.frames) {
                for (const size_t k : {size_t{0}, size_t{1}}) REQUIRE(glm::length(vec2(x.ankle[k].x - x.feet.x, x.ankle[k].z - x.feet.z)) < 0.72f);
                REQUIRE(std::min(x.sole[0], x.sole[1]) < 0.22f);
            }
            f.in = {};
        }
    }
}

TEST_CASE("nothing on the figure jumps, at any frame rate") {
    Feel f;
    for (const float hz : {60.0f, 144.0f}) {
        for (const Move& m : kMoves) {
            const auto j = jolt(f.run(m.at, kEast, hz, m.seconds, [&](float t) { m.play(f, t); }), 0.0f, m.seconds);
            CAPTURE(m.name);
            CAPTURE(hz);
            CAPTURE(j.second);
            CHECK(j.first / hz < (std::string(m.name) == "a flick right round" ? 14.0f : 12.5f)); // m/s from one picture to the next
            f.in = {};
        }
        for (const Move& m : kLeaps) { // quicker ones: no part of the body is further away in the next picture than a quick limb gets
            const auto& frames = f.run(m.at, facing(m), hz, m.seconds, [&](float t) { m.play(f, t); });
            float most = 0.0f;
            for (size_t i = 1; i < frames.size(); ++i)
                for (const auto& [name, at] : frames[i].joints) most = std::max(most, glm::length(at - frames[i - 1].joints.at(name)));
            CAPTURE(m.name);
            CAPTURE(hz);
            CHECK(most * hz < (m.name == "roll" ? 22.0f : 15.5f)); // m/s; in a roll a hand goes to the ground and stays there while the body goes over it at 7.8
            f.in = {};
        }
    }
}

TEST_CASE("feet come along when the player is put somewhere else") {
    Feel f;
    for (const bool running : {false, true}) {
        const auto& frames = f.run(kOpen, kEast, 60.0f, 2.0f, [&](float t) {
            f.in.move = {0, running && t < 1.0f ? 1.0f : 0.0f};
            if (once(t, 1.0f)) f.sim->restart();
        });
        for (const FeelFrame& x : frames)
            if (x.time > 1.0f)
                for (const size_t k : {size_t{0}, size_t{1}}) CHECK(glm::length(vec2(x.ankle[k].x - x.feet.x, x.ankle[k].z - x.feet.z)) < 0.6f);
        f.in = {};
    }
}

TEST_CASE("with empty hands the arms swing opposite the boots and the pack stays level") {
    Feel f;
    for (const float speed : {2.6f, 4.4f, 6.6f, -3.6f}) {
        CAPTURE(speed);
        f.tuning.move.jogSpeed = speed > 0.0f ? std::min(speed, 4.4f) : 4.4f;
        const auto& frames = f.run({-30, 0, 8}, kEast, 60.0f, 2.0f, [&](float t) {
            if (t == 0.0f) {
                Sim::Supplies supplies = f.sim->supplies();
                supplies.guns.guns.fill(false);
                f.sim->supply(supplies);
            }
            f.in.move = {0, speed > 0.0f ? 1.0f : -1.0f};
            f.in.sprint = speed > 5.0f;
        });
        REQUIRE(f.sim->guns().bare());
        float together = 0.0f, hands = 0.0f, boots = 0.0f, tip = 0.0f;
        for (const FeelFrame& x : frames) {
            if (x.time < 0.7f) continue;
            const float arm = x.joints.at("hand_R").z - x.joints.at("hand_L").z;
            const float leg = x.joints.at("foot_L").z - x.joints.at("foot_R").z;
            together += arm * leg;
            hands += arm * arm;
            boots += leg * leg;
            tip = std::max(tip, std::abs(x.lean.x));
        }
        CHECK(hands > 0.5f);
        CHECK(boots > 0.5f);
        CHECK(together > 0.35f * std::sqrt(hands * boots));
        CHECK(tip < 0.10f);
    }
}

TEST_CASE("the hips ease up a step the body takes at once") {
    Feel f;
    float body = 0.0f, hips = 0.0f; // most in a picture, metres
    const auto& frames = f.run({-52, 0, 17}, kEast, 60.0f, 1.2f, [&](float) { f.in.move = {0, 1}; f.in.sprint = true; }); // over the 0.5 m hurdle
    for (size_t i = 1; i < frames.size(); ++i) {
        const float up = frames[i].feet.y - frames[i - 1].feet.y;
        body = std::max(body, up);
        hips = std::max(hips, up + frames[i].joints.at("pelvis").y - frames[i - 1].joints.at("pelvis").y);
    }
    CHECK(body > 0.3f); // or there was no step to test
    CHECK(hips < 0.15f);
}

TEST_CASE("the last step of a stop comes down, it doesn't skim") {
    Feel f;
    for (const float hz : kRates) {
        for (const size_t i : {size_t{0}, size_t{1}, size_t{4}, size_t{5}}) { // jog, backwards, aimed walk, sprint: they stop at 1.5 s
            const Move& m = kMoves[i];
            const Slip s = slip(f.run(m.at, kEast, hz, m.seconds, [&](float t) { m.play(f, t); }), 1.5f, 2.2f);
            CAPTURE(m.name);
            CAPTURE(hz);
            CHECK(s.mean < 0.3f);
            f.in = {};
        }
    }
}

TEST_CASE("changing between the old and the new way to move is no jump") {
    Feel f;
    const auto& frames = f.run(kOpen, kEast, 60.0f, 2.0f, [&](float t) {
        f.in.move = {0, 1};
        f.in.sprint = true;
        f.tuning.motion.fluid = t < 1.0f || t > 1.5f;
    });
    for (size_t i = 1; i < frames.size(); ++i)
        for (const auto& [name, at] : frames[i].joints) CHECK(glm::length(at - frames[i - 1].joints.at(name)) < 0.25f);
}

TEST_CASE("turning on the spot takes steps, a small look round doesn't") {
    Feel f;
    const auto lifted = [](const std::vector<FeelFrame>& frames) {
        float most = 0.0f;
        for (const FeelFrame& x : frames) most = std::max({most, x.sole[0], x.sole[1]});
        return most;
    };
    const auto& turn = f.run(kOpen, kEast, 60.0f, 1.5f, [&](float t) { f.turnRate = t < 0.3f ? 300.0f : 0.0f; });
    CHECK(lifted(turn) > 0.03f);
    CHECK(slip(turn, 0.0f, 1.5f).distance < 0.2f); // metres, both feet; the old way: 0.6
    for (const float heading : turn.back().heading) CHECK(std::abs(std::remainder(heading - turn.back().yaw, math::kTau)) < math::radians(50.0f));
    const auto& look = f.run(kOpen, kEast, 60.0f, 2.0f, [&](float t) { f.turnRate = std::fmod(t, 1.0f) < 0.5f ? 40.0f : -40.0f; });
    CHECK(lifted(look) < 0.005f);
    CHECK(slip(look, 0.0f, 2.0f).distance < 0.02f);
}

TEST_CASE("soles lie on slopes") {
    Feel f;
    const vec2 up = footing(f.run({19, 0, 29}, -kEast, 60.0f, 2.5f, [&](float) { f.in.move = {0, 1}; }), 1.0f, 2.5f);
    CHECK(up.x > -0.03f); // the old way: 0.10 m in the ramp
    f.in = {};
    const auto& frames = f.run({25, 1.5f, 36}, kEast, 60.0f, 1.0f, [&](float) {});
    const vec2 still = footing(frames, 0.5f, 1.0f);
    for (const FeelFrame& x : frames)
        if (still.x <= -0.01f && between(x, 0.5f, 1.0f) && x.state == MoveState::Ground && std::min(x.sole[0], x.sole[1]) == still.x) {
            const size_t side = x.sole[1] < x.sole[0] ? 1 : 0;
            MESSAGE("time ", x.time, " speed ", x.speed, " foot ", side, " ankle ", x.ankle[side].y, " ball ", x.ball[side].y, " ground ", x.ground[side], " heel angle ", x.heel[side]);
            break;
        }
    CHECK(still.x > -0.01f);
    CHECK(still.y < 0.01f);
}

TEST_CASE("the body leans the same at any frame rate") {
    Feel f;
    vec2 first(0.0f);
    for (const float hz : kRates) {
        vec2 lean(0.0f); // most forward in a start and in a stop, radians
        for (const FeelFrame& x : f.run(kOpen, kEast, hz, 2.5f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; })) {
            if (x.time < 0.4f) lean.x = std::max(lean.x, -x.lean.z);
            if (x.time > 1.5f) lean.y = std::max(lean.y, -x.lean.z);
        }
        if (hz == kRates[0]) first = lean;
        CAPTURE(hz);
        CHECK(lean.x > 0.2f);
        CHECK(lean.y > 0.25f); // the back carries on a moment, then comes up straight against the foot that brakes; it was 0.30 when it folded over it
        CHECK(glm::length(lean - first) < 0.03f);
        f.in = {};
    }
}

TEST_CASE("the old and the new way to move take the body to the same place") {
    Feel f;
    for (const auto* moves : {&kMoves, &kLeaps}) {
        for (const Move& m : *moves) {
            vec3 end[2];
            for (const bool fluid : {false, true}) {
                f.tuning.motion.fluid = fluid;
                end[fluid] = f.run(m.at, facing(m), 60.0f, m.seconds, [&](float t) { m.play(f, t); }).back().feet;
                f.in = {};
            }
            CAPTURE(m.name);
            CHECK(glm::length(end[0] - end[1]) < 1e-4f);
        }
    }
}

// What the numbers above come from, for every move: wrackline_tests -tc="feel table" --no-skip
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
        row("climb 1 m", f.run({-45, 0, 17}, kEast, hz, 2.5f, [&](float t) { climb(f, t); }), 0.5f, 2.0f);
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
        edge("climb", f.run({-45, 0, 17}, kEast, hz, 2.5f, [&](float t) { climb(f, t); }), 0.5f, 2.0f);
        edge("land from a jump", f.run(kOpen, kEast, hz, 2.0f, [&](float t) { f.in.jumpPressed |= t == 0.0f; }), 0.0f, 2.0f);
    }
}

TEST_CASE("the Halyard and Vest75 stay smooth through a ramp slide") {
    for (const float hz : {60.0f, 144.0f}) {
        CAPTURE(hz);
        Feel f;
        bool pressed = false;
        const auto& frames = f.run({-5.5f, 3, 29}, -kEast, hz, 3.0f, [&](float t) {
            if (t == 0.0f) f.sim->wearVest(75.0f, 75.0f);
            f.in.move = {0, 1};
            f.in.sprint = true;
            // At 144 Hz no frame lands exactly on 0.6 seconds.
            if (!pressed && t >= 0.6f) {
                f.in.crouchPressed = true;
                pressed = true;
            }
        });
        REQUIRE(f.sim->vestMost() == 75.0f);
        REQUIRE(std::any_of(frames.begin(), frames.end(), [](const FeelFrame& x) { return x.state == MoveState::Slide; }));
        REQUIRE(std::all_of(frames.begin(), frames.end(), [](const FeelFrame& x) { return x.weapon == kHalyard; }));

        float fastest = 0.0f, time = 0.0f;
        std::string joint;
        for (size_t i = 1; i < frames.size(); ++i) {
            for (const auto& [name, at] : frames[i].joints) {
                const float speed = glm::length(at - frames[i - 1].joints.at(name)) * hz;
                if (speed > fastest) {
                    fastest = speed;
                    joint = name;
                    time = frames[i].time;
                }
            }
        }
        CAPTURE(joint);
        CAPTURE(time);
        CHECK(fastest < 15.5f);
    }
}
