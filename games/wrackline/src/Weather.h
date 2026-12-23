#pragma once
// The sky over the Flats and what comes out of it: light, clouds, fog, rain, wet ground. The only place that
// writes a scene's `environment` while the game runs (ScreenFx.h then changes the picture for a moment).
// For the eye only: machines see and hear the same in any weather.
#include "Sim.h"

namespace wl {

struct SkyClock {
    double seconds = 0.0, length = 0.0; // of the raid; length 0: no raid, the sky stands still
    float water = -1000.0f;             // height of the sea; far down: none
    u32 seed = 1;                       // which weather this raid gets
};

class Weather {
public:
    void build(Scene& scene, const Art& art); // after the ground
    void setDetail(float share, bool rain);   // GraphicsSettings::effects and ::weather
    void update(Scene& scene, const SkyClock& clock, float dt); // each frame, before anything else touches the environment
    void clear();                             // a new raid or area: no rain of before in the air

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
