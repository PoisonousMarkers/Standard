// How the legs go: how often they step, how high knees and heels come, and that they stay clear of each other.
#include "Feel.h"
#include <cstdio>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;

// The nearest two lines come to each other.
float apart(const vec3& a, const vec3& b, const vec3& c, const vec3& d) {
    float least = 1e9f;
    for (int i = 0; i <= 12; ++i) {
        const vec3 p = math::lerp(a, b, static_cast<float>(i) / 12.0f);
        const float u = math::saturate(glm::dot(p - c, d - c) / std::max(glm::dot(d - c, d - c), 1e-6f));
        least = std::min(least, glm::length(p - math::lerp(c, d, u)));
    }
    return least;
}

struct Legs {
    float steps = 0.0f;               // a minute
    float up = -9.0f, back = 9.0f;    // radians: how far a thigh gets ahead of straight down, and the furthest behind
    float bend = 0.0f, straight = 9.0f; // of the knee
    float strike = 9.0f, off = -9.0f; // heel up as a foot comes down (least), and as it leaves (most)
    vec2 ankleBend{9.0f, -9.0f};      // the foot against the shin: 0 square, more: pointed
    float toe = 0.0f;                 // most the front of the boot bends
    float ankle = 0.0f;               // how high it comes
    float shins = 9.0f, boots = 9.0f; // metres between the two middles, at the nearest
    float reach = -9.0f;              // metres a foot comes down ahead of the hips along the way
    vec2 pelvis{9.0f, 0.0f};          // lowest and highest
};

// `way`: where the body goes, seen from the look.
Legs legs(const std::vector<FeelFrame>& frames, float from, float to, const vec3& way) {
    Legs r;
    std::array<bool, 2> down{};
    int landings = 0;
    float first = 0.0f, last = 0.0f;
    bool started = false;
    for (const FeelFrame& f : frames) {
        if (!between(f, from, to)) continue;
        std::array<vec3, 2> knee, ankle, ball;
        const quat back = glm::inverse(glm::angleAxis(f.yaw, math::kUp));
        for (const int s : {0, 1}) {
            const size_t i = static_cast<size_t>(s);
            const vec3 hip = f.joints.at(s ? "thigh_R" : "thigh_L");
            knee[i] = f.joints.at(s ? "shin_R" : "shin_L"), ankle[i] = f.joints.at(s ? "foot_R" : "foot_L"), ball[i] = back * (f.ball[i] - f.feet);
            const vec3 thigh = knee[i] - hip, shin = ankle[i] - knee[i];
            const float lifted = std::atan2(glm::dot(thigh, way), -thigh.y), bent = std::acos(math::clamp(glm::dot(glm::normalize(thigh), glm::normalize(shin)), -1.0f, 1.0f));
            r.up = std::max(r.up, lifted), r.back = std::min(r.back, lifted);
            r.bend = std::max(r.bend, bent), r.straight = std::min(r.straight, bent);
            r.toe = std::max(r.toe, f.toe[i]);
            r.ankle = std::max(r.ankle, f.ankle[i].y - f.ground[i]);
            const vec3 along = glm::normalize(back * (f.ball[i] - f.ankle[i]));
            const float point = std::acos(math::clamp(glm::dot(along, glm::normalize(shin)), -1.0f, 1.0f));
            r.ankleBend = {std::min(r.ankleBend.x, 0.927f - point), std::max(r.ankleBend.y, 0.927f - point)};
            const bool now = f.sole[i] < 0.012f;
            if (started && now && !down[i]) {
                r.strike = std::min(r.strike, f.heel[i]);
                r.reach = std::max(r.reach, glm::dot(ankle[i] - f.joints.at("pelvis"), way));
                if (landings++ == 0) first = f.time;
                last = f.time;
            }
            if (now) r.off = std::max(r.off, f.heel[i]);
            down[i] = now;
        }
        started = true;
        r.shins = std::min(r.shins, apart(knee[0], ankle[0], knee[1], ankle[1]));
        const auto heel = [&](size_t i) { return ankle[i] + (ankle[i] - ball[i]) * 0.3f; };
        r.boots = std::min(r.boots, apart(heel(0), ball[0], heel(1), ball[1]));
        r.pelvis = {std::min(r.pelvis.x, f.joints.at("pelvis").y), std::max(r.pelvis.y, f.joints.at("pelvis").y)};
    }
    if (landings > 1) r.steps = 60.0f * static_cast<float>(landings - 1) / (last - first);
    return r;
}

struct Way {
    const char* name;
    vec2 move;
    bool sprint, aim, crouch;
};
const std::vector<Way> kWays{{"jog", {0, 1}, false, false, false},          {"sprint", {0, 1}, true, false, false},    {"aimed walk", {0, 1}, false, true, false},
                             {"crouched", {0, 1}, false, false, true},      {"backwards", {0, -1}, false, false, false}, {"backwards, aimed", {0, -1}, false, true, false},
                             {"right", {1, 0}, false, false, false},        {"left", {-1, 0}, false, false, false},    {"right, aimed", {1, 0}, false, true, false},
                             {"left, aimed", {-1, 0}, false, true, false},  {"ahead right", {0.7f, 0.7f}, false, false, false}, {"ahead left", {-0.7f, 0.7f}, false, false, false},
                             {"back right", {0.7f, -0.7f}, false, false, false}, {"back left", {-0.7f, -0.7f}, false, false, false}, {"back left, aimed", {-0.7f, -0.7f}, false, true, false}};

const std::vector<FeelFrame>& go(Feel& f, const Way& w, float hz, float seconds) {
    // Somewhere with 15 m of open floor that way.
    const float yaw = kEast - std::atan2(-w.move.x, w.move.y);
    f.in = {};
    const auto& r = f.run(kOpen, yaw, hz, seconds, [&](float t) {
        if (t == 0.0f) f.in.crouchPressed = w.crouch;
        f.in.aim = w.aim, f.in.sprint = w.sprint, f.in.move = w.move;
    });
    f.in = {};
    return r;
}
vec3 wayOf(const Way& w) { return glm::normalize(vec3(w.move.x, 0.0f, -w.move.y)); }
} // namespace

TEST_CASE("a run has the steps and the knees of a run, not of a march") {
    Feel f;
    const Legs jog = legs(go(f, kWays[0], 60.0f, 4.0f), 1.2f, 4.0f, wayOf(kWays[0])), sprint = legs(go(f, kWays[1], 60.0f, 4.0f), 1.2f, 4.0f, wayOf(kWays[1]));
    CHECK(jog.steps > 170.0f); // a minute; before: 197
    CHECK(jog.steps < 194.0f);
    CHECK(sprint.steps > 195.0f); // before: 235
    CHECK(sprint.steps < 220.0f);
    CHECK(math::degrees(jog.up) < 62.0f); // before: 68 and 96
    CHECK(math::degrees(sprint.up) < 78.0f);
    CHECK(math::degrees(jog.bend) > 88.0f); // before: 120 and 147
    CHECK(math::degrees(jog.bend) < 112.0f);
    CHECK(math::degrees(sprint.bend) < 132.0f);
    CHECK(sprint.bend > jog.bend + 0.1f);
    for (const Legs& l : {jog, sprint}) CHECK(l.toe > 0.35f); // it leaves over a bent toe; before: a stiff boot
}

TEST_CASE("backwards the toes come down first and the feet stay low") {
    Feel f;
    for (const Way& w : {kWays[4], kWays[5]}) {
        const Legs l = legs(go(f, w, 60.0f, 4.0f), 1.2f, 4.0f, wayOf(w));
        CAPTURE(w.name);
        CHECK(l.strike > 0.15f);  // radians; before: on the heel
        CHECK(l.ankle < 0.28f);   // metres; before: 0.37
        CHECK(math::degrees(l.ankleBend.y) < 45.0f);
    }
}

TEST_CASE("the legs never go through each other") {
    Feel f;
    for (const Way& w : kWays) {
        const Legs l = legs(go(f, w, 60.0f, 3.0f), 0.0f, 3.0f, wayOf(w));
        CAPTURE(w.name);
        CHECK(l.shins > 0.085f); // metres between the middles; before, sideways: 0.03
        CHECK(l.boots > 0.095f);
    }
}

TEST_CASE("the foot that is behind pushes a jump off, and the knees take the landing") {
    Feel f;
    std::array<int, 2> led{};
    for (int i = 0; i < 6; ++i) {
        const float at = 1.0f + 0.1f * static_cast<float>(i);
        const auto& fr = f.run(kOpen, kEast, 60.0f, 3.2f, [&](float t) { f.in.move = {0, 1}; f.in.jumpPressed |= std::abs(t - at) < 0.004f; });
        f.in = {};
        float least = 9.0f, before = 0.0f;
        for (const FeelFrame& x : fr) {
            if (std::abs(x.time - at - 0.5f) < 0.005f) ++led[x.joints.at("foot_R").z < x.joints.at("foot_L").z ? 1 : 0];
            if (x.state == MoveState::Air) before = x.joints.at("pelvis").y;
            else if (x.time > at + 0.5f) least = std::min(least, x.joints.at("pelvis").y);
        }
        CHECK(before - least > 0.15f);
        CHECK(before - least < 0.33f);
    }
    CHECK(led[0] > 0); // before: always the right one
    CHECK(led[1] > 0);
    // From a stand, both.
    float least = 9.0f;
    for (const FeelFrame& x : f.run(kOpen, kEast, 60.0f, 2.5f, [&](float t) { f.in.jumpPressed |= t == 0.0f; }))
        if (x.time > 0.9f) least = std::min(least, x.joints.at("pelvis").y);
    CHECK(least < 0.86f);
    CHECK(least > 0.70f);
}

TEST_CASE("the end of a run stands on a foot out ahead") {
    Feel f;
    for (const bool sprint : {false, true}) {
        const auto& fr = f.run(kOpen, kEast, 60.0f, 3.5f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; f.in.sprint = sprint && t < 1.5f; });
        f.in = {};
        float ahead = 0.0f, low = 9.0f;
        for (const FeelFrame& x : fr)
            if (between(x, 1.65f, 2.0f)) {
                low = std::min(low, x.joints.at("pelvis").y);
                for (const int s : {0, 1})
                    if (x.sole[static_cast<size_t>(s)] < 0.015f) ahead = std::max(ahead, -x.joints.at(s ? "foot_R" : "foot_L").z);
            }
        CAPTURE(sprint);
        CHECK(ahead > 0.18f);
        CHECK(low < fr.back().joints.at("pelvis").y - 0.05f);
        for (const int s : {0, 1}) CHECK(std::abs(fr.back().joints.at(s ? "foot_R" : "foot_L").z) < 0.16f); // and they come in again
    }
}

// wrackline_tests -tc="legs table" --no-skip
TEST_CASE("legs table" * doctest::skip()) {
    Feel f;
    std::printf("%-18s %5s | %6s %6s | %5s %5s | %6s %6s %5s | %5s %5s %5s %5s | pelvis | slip mean p95 flight speed\n", "", "steps", "thigh", "back", "knee", "least", "strike", "off", "toe", "ankle", "ahead", "shins", "boots");
    for (const Way& w : kWays) {
        const auto& fr = go(f, w, 120.0f, 4.0f);
        const Legs l = legs(fr, 1.2f, 4.0f, wayOf(w));
        const Slip s = slip(fr, 1.2f, 4.0f);
        std::printf("%-18s %5.0f | %6.0f %6.0f | %5.0f %5.0f | %6.0f %6.0f %5.0f | %5.2f %5.2f %5.3f %5.3f | %4.0f %4.0f | %.3f %.3f | %.2f %.2f %2.0f%% %.1f\n", w.name, l.steps, math::degrees(l.up), math::degrees(l.back), math::degrees(l.bend), math::degrees(l.straight),
                    math::degrees(l.strike), math::degrees(l.off), math::degrees(l.toe), l.ankle, l.reach, l.shins, l.boots, math::degrees(l.ankleBend.x), math::degrees(l.ankleBend.y), l.pelvis.x, l.pelvis.y, s.mean, s.worst, 100.0f * flight(fr, 1.2f, 4.0f), fr.back().speed);
    }
    // A jump, standing and running: the hips over the floor, and the two feet, every 1/30 s.
    for (const bool runs : {false, true}) {
        f.in = {};
        const auto& fr = f.run(kOpen, kEast, 60.0f, 2.6f, [&](float t) { f.in.move = {0, runs ? 1.0f : 0.0f}; f.in.jumpPressed |= std::abs(t - 1.0f) < 0.001f; });
        std::printf("%s jump: time, feet, hips, soles\n", runs ? "running" : "standing");
        for (size_t i = 56; i < 140; i += i < 118 ? 4 : 1) std::printf("%.2f %s %.2f %.3f  %.2f %.2f\n", fr[i].time, fr[i].state == MoveState::Air ? "air" : "   ", fr[i].feet.y, fr[i].joints.at("pelvis").y, fr[i].sole[0], fr[i].sole[1]);
    }
}
