#pragma once
// What the picture may cost on this machine: chosen in the menu, kept in settings.json under "Graphics".
// The look itself (light, weather, grading) is not here, but in Weather.h and ScreenFx.h.
#include <Standard.h>

namespace wl {

struct GraphicsSettings {
    Quality quality = Quality::High;
    float renderScale = 1.0f;  // 0.5..1 of the window's resolution
    float effects = 1.0f;      // 0.25..1: how many particles, marks and drops
    bool bloom = true, motionBlur = false, focusBlur = false, grain = false;
    bool lightShafts = true;   // volumetric fog
    bool weather = true;       // rain and what it does to the ground; the sky changes either way
    bool screenEffects = true; // what being hurt, low, or under water does to the picture
};

void applyGraphics(const GraphicsSettings& g, Renderer& renderer);

} // namespace wl
