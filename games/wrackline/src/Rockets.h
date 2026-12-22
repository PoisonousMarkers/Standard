#pragma once
// Rockets that fly flat: up out of a raised tube, level at the height of your chest and down onto a
// mark on the ground. Rules only; RocketView draws them. A mark lies where its rocket will really
// come down, so one behind solid cover is at the foot of that cover.
#include <Standard.h>
#include <algorithm>
#include <vector>

namespace wl {
using namespace sd;

struct RobotContext;

struct Rocket {
    enum class State { Marked, Flying }; // it is gone once it has burst
    int salvo = 0, number = 0;           // number: 0 to 8, in the order they fire
    State state = State::Marked;
    vec3 from{0.0f}, to{0.0f};           // the mouth of its tube, and where it is aimed
    float floor = 0.0f;                  // height of the ground under the robot
    vec3 lands{0.0f};                    // where it will burst: on `to`, or on what is in the way
    bool stopped = false;                // something is in the way
    vec3 position{0.0f}, previous{0.0f}, way{0.0f, 0.0f, -1.0f};
    float flown = 0.0f;                  // m over the ground
    float age = 0.0f, due = 1.0f;        // s since it was marked; s from then until it bursts
    float left() const { return math::saturate(1.0f - age / std::max(due, 0.01f)); } // 1 when marked, 0 as it bursts
    vec3 at(float alpha) const { return math::lerp(previous, position, alpha); }
    vec3 mark() const { return ground; } // the middle of its mark
    vec3 ground{0.0f};
};

class Rockets {
public:
    int salvo() { return ++m_salvos; } // a number for the next nine
    void taken(int salvo) { m_salvos = std::max(m_salvos, salvo); } // by a Locker that was loaded
    // Marks where one will land. `due`: seconds until it leaves its tube.
    void mark(RobotContext& c, int salvo, int number, const vec3& from, const vec3& to, float floor, float due);
    void launch(RobotContext& c, int salvo, int number, const vec3& from);
    void drop(int salvo); // the ones that have not left yet never will
    void step(RobotContext& c, float dt);
    void clear();
    const std::vector<Rocket>& all() const { return m_all; }

private:
    struct Tally { int salvo = 0, hits = 0; };
    // Where it is after `s` metres: level at `cruise`, then down onto its mark.
    static vec3 along(const Rocket& r, float s, float cruise);
    void foresee(RobotContext& c, Rocket& r) const;
    void burst(RobotContext& c, Rocket& r, const vec3& at, const vec3& normal, bool onYou);
    std::vector<Rocket> m_all;
    std::vector<Tally> m_hits;
    int m_salvos = 0;
};

} // namespace wl
