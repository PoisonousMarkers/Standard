#pragma once
// Low mist that lies over the wet ground in a few places along the water's edge and moves with it: wide, thin and slow.
// For the eye only. Nothing is kept: where it lies comes from the place and the clock alone.
#include "Sim.h"

namespace wl {

class GroundMist {
public:
    void setDetail(float share) { m_detail = share; } // GraphicsSettings::effects
    // Between beginFrame and endFrame, after the scene. `thick`: 0 to 1, of the weather.
    void draw(Renderer& renderer, const Sim& sim, double seconds, float thick);

private:
    TextureRef m_picture;
    float m_detail = 1.0f;
    std::vector<ParticleInstance> m_all;
};

} // namespace wl
