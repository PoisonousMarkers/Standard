// What hips, chest and head do in the fluid way to move, measured from the joints as drawn.
#include "Feel.h"
#include "Trunk.h"
#include <cstdio>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;

struct Look { // of one frame, seen from the feet and the look
    float time = 0.0f;
    std::map<std::string, Transform> at;
    float yaw(const char* j) const { const vec3 f = at.at(j).rotation * vec3(0, 0, -1); return std::atan2(-f.x, -f.z); }
    float forward(const char* j) const { const vec3 u = at.at(j).rotation * vec3(0, 1, 0); return std::atan2(-u.z, u.y); }
    float aside(const char* j) const { const vec3 u = at.at(j).rotation * vec3(0, 1, 0); return std::atan2(u.x, u.y); }
    vec3 place(const char* j) const { return at.at(j).position; }
    float trunk() const { const vec3 u = place("neck") - place("pelvis"); return std::atan2(-u.z, u.y); } // the line of the back
};

std::vector<Look> film(Feel& f, float hz, float seconds, const std::function<void(float)>& each, const vec3& at = kOpen) {
    std::vector<Look> all;
    const auto take = [&](float t) {
        Entity body = kNullEntity;
        for (auto [e, m] : f.world.registry().view<RobotModel>().each())
            if (m.model == f.art.player && (body == kNullEntity || e > body)) body = e;
        const RobotModel& drawn = f.world.get<RobotModel>(body);
        const FeelFrame& now = f.frames.back();
        const quat back = glm::inverse(glm::angleAxis(now.yaw, math::kUp));
        Look l;
        l.time = t;
        for (const char* n : {"pelvis", "chest", "head", "neck", "thigh_L", "shin_L", "foot_L", "thigh_R", "shin_R", "foot_R", "pack", "pouch_L"}) {
            const Transform& w = f.world.get<Transform>(drawn.joints[static_cast<size_t>(drawn.model->skeleton.find(n))]);
            l.at[n] = Transform{back * (w.position - now.feet), glm::normalize(back * w.rotation), vec3(1.0f)};
        }
        all.push_back(std::move(l));
    };
    f.run(at, kEast, hz, seconds, [&](float t) {
        if (!f.frames.empty()) take(f.frames.back().time);
        each(t);
    });
    take(f.frames.back().time);
    f.in = {};
    f.turnRate = 0.0f;
    return all;
}
template <class Get> std::vector<float> read(const std::vector<Look>& v, float from, float to, Get get) {
    std::vector<float> r;
    for (const Look& l : v)
        if (l.time >= from && l.time < to) r.push_back(get(l));
    return r;
}
float mean(const std::vector<float>& v) { float s = 0; for (const float x : v) s += x; return s / static_cast<float>(v.size()); }
float range(const std::vector<float>& v) { return *std::max_element(v.begin(), v.end()) - *std::min_element(v.begin(), v.end()); }
// How much later b comes than a, in degrees of a stride of `length` seconds.
float later(const std::vector<float>& a, const std::vector<float>& b, float hz, float length) {
    const float ma = mean(a), mb = mean(b);
    vec2 pa(0.0f), pb(0.0f);
    for (size_t i = 0; i < a.size(); ++i) {
        const float w = math::kTau * static_cast<float>(i) / hz / length;
        pa += (a[i] - ma) * vec2(std::cos(w), std::sin(w)), pb += (b[i] - mb) * vec2(std::cos(w), std::sin(w));
    }
    return math::degrees(std::remainder(std::atan2(pb.y, pb.x) - std::atan2(pa.y, pa.x), math::kTau));
}
float strideTime(float speed) { return 2.0f * (0.55f + 0.18f * speed) / speed; }
float deg(float r) { return math::degrees(r); }
}

TEST_CASE("roll table" * doctest::skip()) {
    Feel f;
    for (const bool back : {false, true}) {
        const auto v = film(f, 144.0f, 2.0f, [&](float t) { f.in.move = {0, back ? 0.0f : 1.0f}; f.in.rollPressed |= std::abs(t - 1.0f) < 0.001f; }, back ? vec3(-30, 0, 8) : kOpen);
        for (const auto& [name, x] : v[0].at) {
            vec2 most(0.0f);
            for (size_t i = 1; i < v.size(); ++i)
                if (const float s = 144.0f * glm::length(v[i].at.at(name).position - v[i - 1].at.at(name).position); s > most.x) most = {s, v[i].time};
            std::printf("%s %-8s %.1f m/s at %.2f s\n", back ? "back" : "ahead", name.c_str(), most.x, most.y);
        }
    }
}

TEST_CASE("body table" * doctest::skip()) {
    Feel f;
    const float hz = 60.0f;
    struct Way { const char* name; float speed; bool sprint, aim; float z; };
    for (const Way& w : {Way{"jog", 4.4f, false, false, 1}, Way{"sprint", 6.6f, true, false, 1}, Way{"aimed walk", 2.4f, false, true, 1}, Way{"back", 3.4f, false, false, -1}}) {
        const auto v = film(f, hz, 4.5f, [&](float) { f.in.move = {0, w.z}; f.in.sprint = w.sprint; f.in.aim = w.aim; }, w.z < 0 ? vec3(0, 0, 8) : kOpen);
        const float a = 1.5f, b = a + std::floor(2.8f / strideTime(w.speed)) * strideTime(w.speed);
        const auto get = [&](auto g) { return read(v, a, b, g); };
        const auto pelvis = get([](const Look& l) { return l.yaw("pelvis"); }), chest = get([](const Look& l) { return l.yaw("chest"); });
        std::printf("%-11s trunk %5.1f | forward: pelvis %5.1f chest %5.1f head %5.1f | yaw range: pelvis %4.1f chest %4.1f head %4.1f, chest later by %4.0f | roll range: %4.1f %4.1f %4.1f | head: up-down %.1f cm, across %.1f cm, pitch range %.1f | hips up-down %.1f cm\n", w.name,
                    deg(mean(get([](const Look& l) { return l.trunk(); }))), deg(mean(get([](const Look& l) { return l.forward("pelvis"); }))), deg(mean(get([](const Look& l) { return l.forward("chest"); }))), deg(mean(get([](const Look& l) { return l.forward("head"); }))),
                    deg(range(pelvis)), deg(range(chest)), deg(range(get([](const Look& l) { return l.yaw("head"); }))), later(pelvis, chest, hz, strideTime(w.speed)),
                    deg(range(get([](const Look& l) { return l.aside("pelvis"); }))), deg(range(get([](const Look& l) { return l.aside("chest"); }))), deg(range(get([](const Look& l) { return l.aside("head"); }))),
                    100 * range(get([](const Look& l) { return l.place("head").y; })), 100 * range(get([](const Look& l) { return l.place("head").x; })), deg(range(get([](const Look& l) { return l.forward("head"); }))),
                    100 * range(get([](const Look& l) { return l.place("pelvis").y; })));
    }
    const auto line = [&](const char* name, const std::vector<Look>& v, float from, float to, int every) {
        std::printf("%s\n", name);
        for (size_t i = 0; i < v.size(); i += static_cast<size_t>(every)) {
            const Look& l = v[i];
            if (l.time < from || l.time > to) continue;
            const auto knee = [&](const char* a, const char* b, const char* c) { return deg(std::acos(math::clamp(glm::dot(glm::normalize(l.place(b) - l.place(a)), glm::normalize(l.place(c) - l.place(b))), -1.0f, 1.0f))); };
            std::printf("  %.2f s: pelvis at %5.1f %5.1f %5.1f forward %5.1f | trunk %5.1f chest %5.1f head %5.1f | aside %5.1f %5.1f %5.1f | knees %3.0f %3.0f\n", l.time, 100 * l.place("pelvis").x, 100 * l.place("pelvis").y, 100 * l.place("pelvis").z, deg(l.forward("pelvis")),
                        deg(l.trunk()), deg(l.forward("chest")), deg(l.forward("head")), deg(l.aside("pelvis")), deg(l.aside("chest")), deg(l.aside("head")), knee("thigh_L", "shin_L", "foot_L"), knee("thigh_R", "shin_R", "foot_R"));
        }
    };
    const auto go = film(f, hz, 2.6f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; });
    line("start", go, 0.0f, 0.5f, 3), line("stop", go, 1.45f, 2.3f, 3);
    line("standing", film(f, hz, 60.0f, [&](float) {}), 0.0f, 60.0f, 120);
    line("jump", film(f, hz, 2.0f, [&](float t) { f.in.move = {0, 1}; f.in.jumpPressed |= std::abs(t - 0.7f) < 0.001f; }), 0.65f, 1.9f, 3);
}

TEST_CASE("running, the back leans, hips and shoulders turn one after the other") {
    Feel f;
    for (const float hz : {60.0f, 144.0f}) {
        for (const bool sprint : {false, true}) {
            const auto v = film(f, hz, 4.0f, [&](float) { f.in.move = {0, 1}; f.in.sprint = sprint; });
            const float stride = strideTime(sprint ? 6.6f : 4.4f), a = 1.5f, b = a + std::floor(2.4f / stride) * stride;
            const float lean = deg(mean(read(v, a, b, [](const Look& l) { return l.trunk(); })));
            const auto hips = read(v, a, b, [](const Look& l) { return l.yaw("pelvis"); }), chest = read(v, a, b, [](const Look& l) { return l.yaw("chest"); });
            CAPTURE(hz);
            CAPTURE(sprint);
            CHECK(lean > (sprint ? 15.0f : 7.0f)); // the old one: 11 and 3 degrees
            CHECK(lean < (sprint ? 22.0f : 12.0f));
            const float after = later(hips, chest, hz, stride); // the old one: 180, a mirror
            CHECK(after > 45.0f);
            CHECK(after < 90.0f);
            // The head stays quieter than what carries it.
            CHECK(range(read(v, a, b, [](const Look& l) { return l.yaw("head"); })) < 0.4f * range(chest));
        }
    }
}

TEST_CASE("no two steps are the same, and every frame rate has the same ones") {
    Feel f;
    const auto peaks = [&](float hz) { // how far the chest turns in each stride of a jog
        const auto v = film(f, hz, 6.0f, [&](float) { f.in.move = {0, 1}; });
        std::vector<float> r;
        const float stride = strideTime(4.4f);
        for (float t = 1.5f; t + stride < 6.0f; t += stride) r.push_back(deg(range(read(v, t, t + stride, [](const Look& l) { return l.yaw("chest"); }))));
        return r;
    };
    const auto a = peaks(60.0f), b = peaks(144.0f);
    CHECK(range(a) > 0.3f); // degrees; the old one: 0.002
    CHECK(range(a) < 4.0f);
    CHECK(std::abs(mean(a) - mean(b)) < 1.0f);
}

TEST_CASE("standing, the weight is on one leg, and later on the other") {
    Feel f;
    const auto v = film(f, 30.0f, 60.0f, [&](float) {});
    const auto across = read(v, 3.0f, 60.0f, [](const Look& l) { return l.place("pelvis").x; });
    CHECK(*std::max_element(across.begin(), across.end()) > 0.025f); // metres; the old one: 0
    CHECK(*std::min_element(across.begin(), across.end()) < -0.025f);
    CHECK(range(read(v, 5.0f, 9.0f, [](const Look& l) { return l.place("neck").y; })) > 0.006f); // it breathes
}

TEST_CASE("in a stop the chest carries on while the hips already hold back") {
    Feel f;
    const auto v = film(f, 60.0f, 2.8f, [&](float t) { f.in.move = {0, t < 1.5f ? 1.0f : 0.0f}; });
    const auto at = [&](float from, float to, const char* j) { return mean(read(v, from, to, [&](const Look& l) { return l.forward(j); })); };
    CHECK(at(1.57f, 1.65f, "chest") - at(1.57f, 1.65f, "pelvis") > at(1.0f, 1.5f, "chest") - at(1.0f, 1.5f, "pelvis") + 0.05f);
}

TEST_CASE("a shot goes through the chest and then the head") {
    Feel f;
    const auto v = film(f, 120.0f, 2.0f, [&](float t) { f.in.aim = true; f.in.fireHeld = t > 1.0f && t < 1.05f; f.in.firePressed = std::abs(t - 1.0f) < 0.005f; });
    const auto most = [&](const char* j) { // when it is halfway there, and how far it goes. The top itself is flat: rounding moves it
        const float was = mean(read(v, 0.8f, 1.0f, [&](const Look& l) { return l.forward(j); }));
        vec2 r(0.0f);
        for (const Look& l : v)
            if (l.time > 1.0f && l.time < 1.3f) r.y = std::max(r.y, was - l.forward(j));
        for (const Look& l : v)
            if (r.x == 0.0f && l.time > 1.0f && was - l.forward(j) >= 0.5f * r.y) r.x = l.time;
        return r;
    };
    const vec2 chest = most("chest"), head = most("head");
    CHECK(deg(chest.y) > 0.5f); // the old one: 0.1
    CHECK(deg(head.y) > 0.2f);
    CAPTURE(chest.x);
    CAPTURE(head.x);
    CHECK(head.x > chest.x - 0.001f);
}

TEST_CASE("a roll goes over the shoulder and always lies on the ground") {
    Feel f;
    for (const float hz : {60.0f, 144.0f}) {
        const auto v = film(f, hz, 2.0f, [&](float t) { f.in.move = {0, 1}; f.in.rollPressed |= std::abs(t - 1.0f) < 0.001f; });
        float over = 0.0f, helmet = 0.0f, was = 0.0f, most = 0.0f;
        for (const Look& l : v) {
            if (l.time < 1.0f || l.time > 1.62f) continue;
            const vec3 up = l.at.at("pelvis").rotation * vec3(0, 1, 0);
            if (up.y < 0.0f) over = std::max(over, std::abs(up.x));
            helmet = std::max(helmet, -(l.at.at("head").rotation * vec3(0, 1, 0)).y);
            const float turn = std::atan2(-up.z, up.y);
            if (l.time > 1.03f) most = std::max(most, std::abs(std::remainder(turn - was, math::kTau)) * hz);
            was = turn;
            for (const char* j : {"pelvis", "chest", "head", "pack", "shin_L", "shin_R", "foot_L", "foot_R"}) CHECK(l.place(j).y > 0.0f);
        }
        CAPTURE(hz);
        CHECK(deg(std::asin(std::min(over, 1.0f))) > 28.0f); // across the back, not over the head; the old one: 0
        CHECK(helmet < 0.93f);                               // never upside down on the helmet
        CHECK(most < 26.0f);                                 // radians a second: no part of it whips round
    }
}
