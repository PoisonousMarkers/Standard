#pragma once
// What the picture may cost on this machine: chosen in the menu, kept in settings.json under "Graphics".
// The look itself (light, weather, grading) is not here, but in Weather.h and ScreenFx.h.
#include "Tuning.h"
#include <optional>

namespace wl {

struct GraphicsSettings {
    Quality quality = Quality::High;
    float renderScale = 1.0f;  // 0.5..1 of the window's resolution
    float effects = 1.0f;      // 0.25..1: how many particles, marks and drops
    float focusBlur = 0.0f;    // 0 disables depth of field, 1 uses the full lens radius
    bool bloom = true, motionBlur = false, grain = false;
    bool lightShafts = true;   // volumetric fog
    bool weather = true;       // rain and what it does to the ground; the sky changes either way
    bool screenEffects = true; // what being hurt, low, or under water does to the picture
    bool dlss = false, rayTracing = false; // only where the graphics card has them
    bool fullscreen = false;
    friend bool operator==(const GraphicsSettings&, const GraphicsSettings&) = default;
};

struct GraphicsSupport {
    bool dlss = false, rayTracing = false;
};

inline constexpr int kQualities = 4;
const char* qualityName(Quality q);                      // "Medium"
std::optional<Quality> qualityOf(const std::string& name); // "medium" or "Medium"

// What goes with a quality: the picture's size and the amount of effects. The switches stay as they are in `with`.
GraphicsSettings withQuality(GraphicsSettings with, Quality q);

RenderSettings renderSettings(const GraphicsSettings& g, const GraphicsSupport& there);
void applyGraphics(const GraphicsSettings& g, Renderer& renderer);

// The part of settings.json. Something missing keeps its default without a word (an older file); something that
// can't be right does too, and `problem` says what it was.
GraphicsSettings readGraphics(const std::string& settingsJson, std::string* problem = nullptr);
Json writeGraphics(const GraphicsSettings& g);

} // namespace wl
