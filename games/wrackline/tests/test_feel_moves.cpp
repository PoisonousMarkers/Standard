// Slides, jumps, stops, the way out of a roll and the aimed walk in the fluid way to move, measured from the joints as drawn.
#include "Feel.h"
#include <cstdio>
#include <cstdlib>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;

float deg(float r) { return math::degrees(r); }
bool at(float t, float when) { return std::abs(t - when) < 0.001f; }
vec3 joint(const FeelFrame& f, const char* name) { return f.joints.at(name); }
// Radians the line of the back leans forward.
float trunk(const FeelFrame& f) { const vec3 d = joint(f, "chest") - joint(f, "pelvis"); return std::atan2(-d.z, d.y); }
float knee(const FeelFrame& f, int s) {
    const vec3 hip = joint(f, s ? "thigh_R" : "thigh_L"), k = joint(f, s ? "shin_R" : "shin_L"), a = joint(f, s ? "foot_R" : "foot_L");
    return std::acos(math::clamp(glm::dot(glm::normalize(k - hip), glm::normalize(a - k)), -1.0f, 1.0f));
}
// Metres the hips are ahead of the middle between the two boots.
float over(const FeelFrame& f) { return 0.5f * (joint(f, "foot_L").z + joint(f, "foot_R").z) - 0.03f - joint(f, "pelvis").z; }
} // namespace

TEST_CASE("a slide goes on one hip with the back leaning away and comes up running") {
    Feel f;
    const auto& frames = f.run(kOpen, kEast, 60.0f, 2.6f, [&](float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= at(t, 1.0f); });
    int slid = 0;
    for (const FeelFrame& x : frames) {
        for (const char* name : {"pelvis", "chest", "head", "thigh_L", "thigh_R", "shin_L", "shin_R", "foot_L", "foot_R"}) CHECK_MESSAGE(joint(x, name).y > 0.03f, x.time, " ", name);
        if (!between(x, 1.3f, 1.6f)) continue;
        REQUIRE(x.state == MoveState::Slide);
        ++slid;
        CHECK(joint(x, "pelvis").y > 0.18f);
        CHECK(joint(x, "pelvis").y < 0.35f);
        CHECK(deg(trunk(x)) < -26.0f);
        CHECK(std::abs(knee(x, 0) - knee(x, 1)) > math::radians(45.0f)); // one leg folded, the other one out
    }
    CHECK(slid > 10);
    CHECK(joint(frames.back(), "pelvis").y > 0.75f);
}

TEST_CASE("a stop ends over the feet and never leans back") {
    Feel f;
    for (const bool sprint : {false, true}) {
        CAPTURE(sprint);
        const auto& frames = f.run(kOpen, kEast, 60.0f, 2.8f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; f.in.sprint = sprint && t < 1.5f; });
        float most = 0.0f, least = 1.0f;
        for (const FeelFrame& x : frames) {
            const float lean = std::atan2(-x.lean.z, x.lean.y);
            if (x.time > 1.5f) most = std::max(most, lean), least = std::min(least, lean);
            if (x.time > 2.2f) CHECK_MESSAGE(std::abs(over(x)) < 0.04f, x.time);
        }
        MESSAGE("most forward ", deg(most), ", most back ", deg(least));
        CHECK(deg(most) > 15.0f);
        CHECK(deg(least) > -3.0f);
    }
}

TEST_CASE("the head stays quieter than the hips in a run") {
    Feel f;
    for (const bool sprint : {false, true}) {
        CAPTURE(sprint);
        vec2 head(9.0f, 0.0f), hips = head;
        const auto wider = [](vec2& r, float y) { r = {std::min(r.x, y), std::max(r.y, y)}; };
        for (const FeelFrame& x : f.run(kOpen, kEast, 60.0f, 3.0f, [&](float) { f.in.move = {0, 1}; f.in.sprint = sprint; }))
            if (x.time > 1.5f) wider(head, joint(x, "head").y), wider(hips, joint(x, "pelvis").y);
        MESSAGE("head ", head.y - head.x, " m, hips ", hips.y - hips.x, " m");
        CHECK(head.y - head.x < 0.056f);
        CHECK(hips.y - hips.x < 0.062f);
        CHECK(hips.y - hips.x > 0.04f);
    }
}

TEST_CASE("an aimed walk leans in on soft knees with a foot always down") {
    Feel f;
    const auto& frames = f.run(kOpen, kEast, 60.0f, 3.0f, [&](float) { f.in.aim = true; f.in.move = {0, 1}; });
    float lean = 0.0f, bent = 0.0f;
    int n = 0;
    for (const FeelFrame& x : frames)
        if (x.time > 1.5f) ++n, lean += trunk(x), bent += std::min(knee(x, 0), knee(x, 1));
    MESSAGE("lean ", deg(lean / static_cast<float>(n)), ", the straighter knee ", deg(bent / static_cast<float>(n)));
    CHECK(deg(lean / static_cast<float>(n)) > 4.0f);
    CHECK(deg(lean / static_cast<float>(n)) < 12.0f);
    CHECK(deg(bent / static_cast<float>(n)) > 12.0f);
    CHECK(flight(frames, 1.5f, 3.0f) < 0.03f);
}

TEST_CASE("the same foot goes first at any frame rate") {
    Feel f;
    // Off, a stop of some length, and on again: how far the left foot is ahead of the right one.
    const auto lead = [&](float hz, bool sprint, float stop) {
        std::vector<float> r;
        const auto& frames = f.run(kOpen, kEast, hz, 2.6f, [&](float t) { f.in.move = {0, t > 0.99f && t < 0.99f + stop ? 0.0f : 1.0f}; f.in.sprint = sprint; });
        for (float t = 1.0f + stop; t < 2.55f; t += 0.05f) {
            const FeelFrame& x = frames[static_cast<size_t>(std::lround(t * hz))];
            r.push_back(joint(x, "foot_R").z - joint(x, "foot_L").z);
        }
        return r;
    };
    for (const bool sprint : {false, true}) {
        for (const float stop : {0.0f, 0.15f, 0.25f, 0.35f, 0.45f, 0.65f, 0.85f}) {
            const std::vector<float> one = lead(60.0f, sprint, stop);
            for (const float hz : {120.0f, 144.0f}) {
                const std::vector<float> two = lead(hz, sprint, stop);
                float both = 0.0f, a = 0.0f, b = 0.0f;
                for (size_t i = 0; i < one.size(); ++i) both += one[i] * two[i], a += one[i] * one[i], b += two[i] * two[i];
                CHECK_MESSAGE(both / std::sqrt(a * b) > 0.50f, "sprint ", sprint, ", stopped for ", stop, " s, ", hz, " Hz"); // 1: the same steps, -1: the other foot; some start up to 0.07 s apart
            }
        }
    }
}

TEST_CASE("the legs change shape through a jump") {
    Feel f;
    const auto& frames = f.run(kOpen, kEast, 60.0f, 2.6f, [&](float t) { f.in.move = {0, 1}; f.in.jumpPressed |= at(t, 1.0f); });
    std::vector<const FeelFrame*> air;
    for (const FeelFrame& x : frames)
        if (x.state == MoveState::Air) air.push_back(&x);
    REQUIRE(air.size() > 20);
    const auto apart = [](const FeelFrame& a, const FeelFrame& b) { // of the feet, seen from the hips
        float most = 0.0f;
        for (const char* foot : {"foot_L", "foot_R"}) most = std::max(most, glm::length((joint(a, foot) - joint(a, "pelvis")) - (joint(b, foot) - joint(b, "pelvis"))));
        return most;
    };
    const FeelFrame &off = *air[4], &top = *air[air.size() / 2], &down = *air[air.size() - 2];
    MESSAGE("push-off to top ", apart(off, top), " m, top to landing ", apart(top, down), " m; back ", deg(trunk(off)), " ", deg(trunk(top)), " ", deg(trunk(down)));
    CHECK(apart(off, top) > 0.20f);
    CHECK(apart(top, down) > 0.20f);
    CHECK(trunk(off) - trunk(top) > math::radians(8.0f)); // forward as it leaves, then it opens
}

// wrackline_tests -tc="moves table" --no-skip
TEST_CASE("moves table" * doctest::skip()) {
    Feel f;
    const char* only = std::getenv("MOVE");
    const auto show = [&](const char* name, float a, float b, float hz, int every, const std::function<void(float)>& play) {
        if (only && std::string(name).find(only) == std::string::npos) return;
        const auto& fr = f.run(kOpen, kEast, hz, b, play);
        std::printf("%s\n", name);
        for (size_t i = 0; i < fr.size(); i += static_cast<size_t>(every)) {
            const FeelFrame& x = fr[i];
            if (x.time < a) continue;
            std::printf(" %.3f %-6s v %.1f y %.2f | hips up %.3f, over the feet %6.3f, trunk %5.1f chest %5.1f side %5.1f | knees %3.0f %3.0f | L ahead %.2f up %.2f R ahead %.2f up %.2f | soles %.2f %.2f | head %.2f %.2f\n", x.time, moveStateName(x.state), x.speed, x.feet.y,
                        joint(x, "pelvis").y, over(x), deg(trunk(x)), deg(std::atan2(-x.lean.z, x.lean.y)), deg(std::atan2(x.lean.x, x.lean.y)), deg(knee(x, 0)), deg(knee(x, 1)), -joint(x, "foot_L").z, joint(x, "foot_L").y,
                        -joint(x, "foot_R").z, joint(x, "foot_R").y, x.sole[0], x.sole[1], joint(x, "head").y, -joint(x, "head").z);
        }
        f.in = {};
    };
    show("stop", 1.45f, 2.7f, 60, 3, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; });
    show("sprint stop", 1.45f, 2.7f, 60, 3, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; f.in.sprint = t < 1.5f; });
    show("aim stop", 1.45f, 2.7f, 60, 3, [&](float t) { f.in.aim = true; f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; });
    show("slide", 0.95f, 2.6f, 60, 3, [&](float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= at(t, 1.0f); });
    show("jump", 0.95f, 2.6f, 60, 3, [&](float t) { f.in.move = {0, 1}; f.in.jumpPressed |= at(t, 1.0f); });
    show("roll", 1.3f, 2.2f, 60, 2, [&](float t) { f.in.move = {0, 1}; f.in.rollPressed |= at(t, 1.0f); });
    show("reverse", 1.15f, 2.2f, 60, 3, [&](float t) { f.in.move = {0, t < 1.2f ? 1.0f : -1.0f}; });
    if (only && std::string("rates").find(only) == std::string::npos) return;
    struct Way { const char* name; vec2 move; bool sprint, aim; };
    for (const Way& w : {Way{"jog", {0, 1}, false, false}, Way{"sprint", {0, 1}, true, false}, Way{"aimed", {0, 1}, false, true}, Way{"right", {1, 0}, false, false}, Way{"ahead left", {-0.7f, 0.7f}, false, false}, Way{"stop and go", {0, 1}, false, false}}) {
        std::vector<std::vector<float>> all;
        for (const float hz : {60.0f, 30.0f, 120.0f, 144.0f, 90.0f}) {
            const auto& fr = f.run(kOpen, kEast, hz, 3.2f, [&](float t) { f.in.move = std::string_view(w.name) == "stop and go" && t > 1.0f && t < 1.35f ? vec2(0.0f) : w.move; f.in.sprint = w.sprint, f.in.aim = w.aim; });
            std::vector<float> r;
            for (float t = 0.0f; t < 3.1f; t += 0.1f) {
                const FeelFrame& x = fr[static_cast<size_t>(std::lround(t * hz))];
                r.push_back(glm::dot(joint(x, "foot_L") - joint(x, "foot_R"), vec3(w.move.x, 0, -w.move.y)));
            }
            all.push_back(r);
        }
        std::printf("%s: left foot ahead of the right one, cm, every 0.1 s, at 60 30 120 144 90 Hz\n", w.name);
        for (const auto& r : all) { for (const float x : r) std::printf("%4.0f", 100 * x); std::printf("\n"); }
    }
}
