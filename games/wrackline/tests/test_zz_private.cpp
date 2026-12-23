// private
#include "Feel.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <functional>
#include <algorithm>
using namespace wl;
TEST_CASE("private dump" * doctest::skip()) {
    Feel f; const char* parts = std::getenv("REEL_PARTS"); const char* to = std::getenv("DUMP"); REQUIRE(parts); REQUIRE(to);
    struct P { float s; vec2 m; std::string k; float turn; std::string n; };
    std::ifstream in(parts); std::string line; std::vector<std::pair<std::array<float,4>, std::vector<P>>> runs;
    while (std::getline(in, line)) { if (line.empty() || line[0]=='#') continue; std::istringstream s(line);
        if (line[0]=='@') { char c; std::array<float,4> a; s >> c >> a[0] >> a[1] >> a[2] >> a[3]; runs.push_back({a,{}}); continue; }
        P p; s >> p.s >> p.m.x >> p.m.y >> p.k >> p.turn; std::getline(s, p.n); runs.back().second.push_back(p); }
    std::ofstream out(to);
    for (auto& [a, ps] : runs) {
        float all = 0; for (auto& p : ps) all += p.s;
        size_t now = 999; f.in = {};
        const auto dump = [&](float t) {
            Entity body = kNullEntity;
            for (auto [e, m] : f.world.registry().view<RobotModel>().each()) if (m.model == f.art.player && (body == kNullEntity || e > body)) body = e;
            const RobotModel& d = f.world.get<RobotModel>(body); const FeelFrame& x = f.frames.back();
            const quat back = glm::inverse(glm::angleAxis(math::radians(a[3]), math::kUp));
            out << "F " << t << " " << ps[std::min(now, ps.size()-1)].n << "|" << moveStateName(x.state) << " " << x.speed << " " << x.feet.y << "\n";
            for (size_t i = 0; i < d.joints.size(); ++i) { if (d.joints[i] == kNullEntity) continue; const Transform& w = f.world.get<Transform>(d.joints[i]); const vec3 q = back * (w.position - x.feet); const quat r = glm::normalize(back * w.rotation);
                out << d.model->skeleton.joints[i].name << " " << q.x << " " << q.y << " " << q.z << " " << r.w << " " << r.x << " " << r.y << " " << r.z << "\n"; }
            for (int g = 0; g < 3; ++g) for (auto [e, m] : f.world.registry().view<RobotModel>().each()) if (m.model == f.art.guns[static_cast<size_t>(g)] && f.world.has<Transform>(e)) { static std::map<int, Entity> last; last[g] = std::max(last.count(g) ? last[g] : e, e); if (e != last[g]) continue; const Transform& w = f.world.get<Transform>(e); const vec3 q = back * (w.position - x.feet); const quat r = glm::normalize(back * w.rotation); out << "gun" << g << " " << q.x << " " << q.y << " " << q.z << " " << r.w << " " << r.x << " " << r.y << " " << r.z << "\n"; }
            for (int s : {0, 1}) out << (s ? "ground_R " : "ground_L ") << x.ground[static_cast<size_t>(s)] - x.feet.y << " " << x.sole[static_cast<size_t>(s)] << " 0 1 0 0 0\n";
        };
        f.run({a[0], a[1], a[2]}, math::radians(a[3]), 60.0f, all, [&](float t) {
            if (!f.frames.empty()) dump(f.frames.back().time);
            float at = 0; size_t i = 0; while (i + 1 < ps.size() && t >= at + ps[i].s - 1e-4f) at += ps[i].s, ++i;
            const P& p = ps[i]; const auto has = [&](char c) { return p.k.find(c) != std::string::npos; };
            f.in.move = glm::length(p.m) > 1.0f ? glm::normalize(p.m) : p.m; f.in.sprint = has('s'), f.in.aim = has('a'), f.in.jumpHeld = has('j'); f.turnRate = p.turn / p.s;
            if (i != now) { f.in.jumpPressed = has('j'), f.in.rollPressed = has('r'), f.in.crouchPressed = has('c'); if (has('o')) f.sim->swapShoulder(); }
            now = i;
        });
        dump(f.frames.back().time);
    }
}
TEST_CASE("private jumps" * doctest::skip()) {
    struct M { const char* name; vec3 at; float yaw, sec; std::function<void(Feel&, float)> play; };
    const auto once = [](float t, float at) { return std::abs(t - at) < 0.001f; };
    const vec3 o{-50, 0, 8}; const float e = -1.5707963f;
    const std::vector<M> all{
        {"climb", {-45, 0, 17}, e, 2.0f, [&](Feel& f, float) { f.in.move = {0, 1}; const float x = f.sim->motor().feet().x; f.in.jumpPressed = x > -42.2f && x < -41.6f && f.sim->motor().state() == MoveState::Ground; }},
        {"jump", o, e, 1.8f, [&](Feel& f, float t) { f.in.jumpPressed |= once(t, 0.0f); }},
        {"jog and jump", o, e, 2.5f, [&](Feel& f, float t) { f.in.move = {0, 1}; f.in.jumpPressed |= once(t, 1.0f); }},
        {"slide off a ramp", {-5.5f, 3, 29}, -e, 3.0f, [&](Feel& f, float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= once(t, 0.6f); }},
        {"roll", o, e, 2.2f, [&](Feel& f, float t) { f.in.move = {0, 1}; f.in.rollPressed |= once(t, 1.0f); }},
        {"roll sprint", o, e, 2.2f, [&](Feel& f, float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.rollPressed |= once(t, 1.0f); }},
        {"roll still", o, e, 2.2f, [&](Feel& f, float t) { f.in.rollPressed |= once(t, 1.0f); }},
        {"slide", o, e, 2.8f, [&](Feel& f, float t) { f.in.move = {0, 1}; f.in.sprint = true; f.in.crouchPressed |= once(t, 1.0f); }},
        {"sprint stop", o, e, 2.8f, [&](Feel& f, float t) { f.in.move = {0, t < 1.5f ? 1.f : 0.f}; f.in.sprint = true; }},
        {"zigzag", o, e, 3.0f, [&](Feel& f, float t) { f.in.move = {std::fmod(t, 0.8f) < 0.4f ? 0.7f : -0.7f, 0.7f}; }},
        {"turn round", {-30,0,8}, e, 2.5f, [&](Feel& f, float t) { f.in.move = {0, t < 1.2f ? 1.0f : -1.0f}; }},
    };
    Feel f;
    for (const float hz : {60.0f, 144.0f}) for (const M& m : all) {
        const auto& fr = f.run(m.at, m.yaw, hz, m.sec, [&](float t) { m.play(f, t); });
        std::vector<std::tuple<float, float, std::string>> v, w;
        for (size_t i = 2; i < fr.size(); ++i) for (const auto& [n, at] : fr[i].joints) {
            const vec3 a = (at - fr[i - 1].joints.at(n)) * hz, b = (fr[i - 1].joints.at(n) - fr[i - 2].joints.at(n)) * hz;
            v.push_back({glm::length(a), fr[i].time, n}), w.push_back({glm::length(a - b), fr[i].time, n});
        }
        std::sort(v.rbegin(), v.rend()), std::sort(w.rbegin(), w.rend());
        std::printf("%-16s %3.0f Hz | speed", m.name, hz);
        for (int i = 0; i < 4; ++i) std::printf("  %.1f %.3f %s", std::get<0>(v[i]), std::get<1>(v[i]), std::get<2>(v[i]).c_str());
        std::printf(" | jolt");
        for (int i = 0; i < 4; ++i) std::printf("  %.1f %.3f %s", std::get<0>(w[i]), std::get<1>(w[i]), std::get<2>(w[i]).c_str());
        std::printf("\n"); f.in = {};
    }
}
TEST_CASE("private stops" * doctest::skip()) {
    Feel f;
    for (const bool sprint : {false, true}) for (const float hz : {60.0f, 120.0f, 144.0f}) {
        const auto& fr = f.run({-50, 0, 8}, -1.5707963f, hz, 2.6f, [&](float t) { f.in.move = {0, t > 0.99f && t < 0.99f + 0.65f ? 0.0f : 1.0f}; f.in.sprint = sprint; });
        std::printf("STOP %d %.0f:", sprint, hz); float next = 0.95f;
        for (auto& x : fr) if (x.time >= next) { next += 0.05f; std::printf(" %.2f/%.2f%s%s", -x.joints.at("foot_L").z, -x.joints.at("foot_R").z, x.sole[0] < 0.012f ? "L" : "", x.sole[1] < 0.012f ? "R" : ""); if (next > 1.95f) break; }
        std::printf("\n"); f.in = {};
    }
}
TEST_CASE("private gun" * doctest::skip()) {
    Feel f; float n = 0;
    for (const FeelFrame& x : f.run({-50, 0, 8}, -1.5707963f, 60.0f, 3.0f, [&](float t) { f.in.jumpPressed |= std::abs(t - 1.0f) < 0.001f; }))
        if (x.time >= n) { n = x.time < 1.0f ? 0.95f + 0.0f * n : x.time + 0.06f; std::printf("GUN %.2f %.3f chest %.3f pel %.3f %d\n", x.time, x.gun.at.y - x.joints.at("chest").y, x.joints.at("chest").y - x.feet.y, x.joints.at("pelvis").y - x.feet.y, int(x.state == MoveState::Air)); }
}
TEST_CASE("private climb" * doctest::skip()) {
    Feel f;
    for (const FeelFrame& x : f.run({-45, 0, 17}, -1.5707963f, 144.0f, 2.0f, [&](float) { f.in.move = {0, 1}; f.in.jumpHeld = true; const float q = f.sim->motor().feet().x; f.in.jumpPressed = q > -42.2f && q < -41.6f && f.sim->motor().state() == MoveState::Ground; }))
        if (x.time > 0.8f) std::printf("CL %.3f %s y %.3f v %.2f | L %.3f %.3f R %.3f %.3f pel %.3f\n", x.time, moveStateName(x.state), x.feet.y, x.speed, x.joints.at("foot_L").y, x.joints.at("foot_L").z, x.joints.at("foot_R").y, x.joints.at("foot_R").z, x.joints.at("pelvis").y);
}
