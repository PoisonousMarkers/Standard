#pragma once
// Clouds that machines can't see through. RobotContext::smoked asks this for every line of sight.
#include "Tuning.h"

namespace wl {

struct Cloud {
    vec3 at{0.0f};       // on the ground: the middle of the ball
    float full = 3.0f;   // radius once it has grown, m
    float grow = 0.8f, life = 15.0f, age = 0.0f; // s
    float radius() const;
};

class Smoke {
public:
    void add(const vec3& at, float width, float grow, float seconds);
    void step(float dt);
    void clear() { m_clouds.clear(); }
    const std::vector<Cloud>& clouds() const { return m_clouds; }
    // Metres of smoke on the way from one point to the other; where clouds overlap it counts once.
    float through(const vec3& from, const vec3& to) const;
    // What stands in a cloud can't be seen from further than `seesThrough`, whichever side you look from;
    // what is behind one is seen as long as no more smoke than that is in between.
    bool blocks(const vec3& from, const vec3& to, float seesThrough) const;

private:
    std::vector<Cloud> m_clouds;
};

} // namespace wl
