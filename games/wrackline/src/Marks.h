#pragma once
// What stays on a surface for a while: bullet marks, scorches, footprints and tyre tracks. For the eye only.
// Every mark is a decal of the engine (Renderer::drawDecals): a flat box round a place on a surface, whose
// picture falls on whatever lies in it. All of them are one draw, from one texture made at the start.
#include "Sim.h"

namespace wl {

class Footwork;

enum class Ground { Concrete, Steel, Shell, Silt, Wood }; // Wood shows the marks of concrete

// What the ground is made of there. The one place that decides it: the grey test ground has no materials,
// so in a raid the bare ground is silt and what stands on it concrete. A real site can be asked here.
Ground groundAt(const Sim& sim, const vec3& at);

class Marks {
public:
    void build(World& world, Renderer& renderer);
    void begin(World& world);                   // the same without pictures, for tests
    void setDetail(float share);                 // GraphicsSettings::effects: how many are kept
    // `size`: the hole across, in metres; its cracks and dust go about three times as far.
    void bullet(const vec3& at, const vec3& normal, Ground ground, float size);
    void scorch(const vec3& at, const vec3& normal, float size); // `size`: all of it across
    // On a robot, for PlateHit, CoreHit and WeakHit: sticks to the part that was hit, moves with it and goes
    // with it. `normal` is what these events have, the way back to the gun. Finds the part itself: the nearest one.
    void machine(const vec3& at, const vec3& normal, bool plate, float size);
    void machine(Entity part, const vec3& at, const vec3& normal, bool plate, float size);
    // The machines' wheels; `water`: height of the sea, which washes tracks away.
    void follow(const Sim& sim, float water, float dt);
    // The drawn feet; null when they are not on the ground's business. After the figure was posed.
    void feet(const Sim& sim, const Footwork* steps, float water);
    void update(float dt);
    void draw(Renderer& renderer, float alpha = 1.0f); // after the world
    void clear();

    // --- The parts of follow() and feet(), for tests ---
    void step(const vec3& ankle, float heading, const vec3& up, bool left);
    // A wheel stands at `at` on the ground (or `down` is false: it stands on nothing that takes a track).
    struct WheelAt { int robot = 0, wheel = 0; vec3 at{0.0f}; float width = 0.13f; bool right = false, down = true; };
    void roll(const WheelAt& w);
    void wash(float water);
    struct Count { size_t surfaces = 0, machines = 0, feet = 0, tracks = 0; };
    Count count() const;       // kept, without those that are going
    // What is drawn from there, most of all for draw(); looking along `ahead`, or all round without it.
    const std::vector<DecalInstance>& seen(const vec3& eye, const vec3& ahead, float cone, float alpha = 1.0f);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
