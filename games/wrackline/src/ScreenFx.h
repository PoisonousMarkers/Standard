#pragma once
// What happens to the picture itself for a moment: being hit, close to death, under water, a blast nearby,
// looking down the sight. For the eye only. It must never hide a target.
#include "Sim.h"

namespace wl {

struct ScreenState {
    float health = 1.0f;     // 0..1
    bool alive = true;
    float underWater = 0.0f; // metres the camera is below the surface; 0: above it
    float aim = 0.0f;        // 0 from the hip .. 1 down the sight
    float aimDistance = 30.0f; // metres to what the aim is on
};

class ScreenFx {
public:
    void build(Scene& scene);
    void setOn(bool on);                            // GraphicsSettings::screenEffects
    void play(const FxEvent& e, const vec3& eye);   // hits and blasts
    void update(Scene& scene, const ScreenState& s, float dt); // each frame, after Weather::update
    void clear();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
