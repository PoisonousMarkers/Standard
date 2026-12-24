#pragma once
// High Staithe for tests: the file that ships, and a body that goes about in it.
#include "Staithe.h"
#include <doctest/doctest.h>
#include <fstream>
#include <memory>
#include <sstream>

namespace wl {

inline constexpr float kDt = 1.0f / 60.0f;
inline const std::string kAssets = std::string(WL_DATA_DIR) + "/..";

inline std::string shipped() {
    std::ifstream in(kAssets + "/town/staithe.json");
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
inline StaitheNow grown(int level, int morale, int act = 1) {
    return {[level](const std::string&) { return level; }, morale, act};
}

struct Walk {
    StaitheFile file;
    World world;
    PhysicsWorld physics{world};
    Tuning tuning;
    std::unique_ptr<StaitheWalk> walk;

    explicit Walk(const StaitheNow& now) {
        std::string why;
        auto read = readStaithe(shipped(), &why);
        REQUIRE_MESSAGE(read, why);
        file = std::move(*read);
        walk = std::make_unique<StaitheWalk>(world, physics, file, now, tuning);
        run({}, false, 20);
    }
    vec3 feet() const { return walk->motor().feet(); }
    void run(vec2 move, bool fast, int steps) {
        for (int i = 0; i < steps; ++i) {
            walk->step(move, fast, kDt);
            physics.step(kDt);
        }
    }
    void turn(const vec3& to) {
        const vec3 way = to - feet();
        walk->look({-math::degrees(std::remainder(std::atan2(-way.x, -way.z) - walk->yaw(), math::kTau)), 0.0f});
    }
    // Straight there on foot, in at most that many seconds.
    bool go(const vec3& to, float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) {
            const vec3 left = (to - feet()) * vec3(1, 0, 1);
            if (glm::length(left) < 0.35f) return true;
            turn(to);
            run({0.0f, 1.0f}, true, 1);
        }
        return false;
    }
};

} // namespace wl
