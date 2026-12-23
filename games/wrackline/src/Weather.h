#pragma once
// The sky over the Flats and what comes out of it: light, clouds, fog, rain, wet ground. The only place that
// writes a scene's `environment` while the game runs (ScreenFx.h then changes the picture for a moment).
// For the eye only: machines see and hear the same in any weather.
//
//   weather.build(scene, art);                  // once the ground is there
//   weather.setRooms({{hallBox, 0.8f, 0.3f}});  // where the sky does not reach
//   weather.update(scene, clock, dt);           // every frame, and draw(renderer) after the scene is drawn
//
// What the weather is comes from skyLook() alone: the same clock gives the same sky, so a saved raid goes on
// in the weather it was left in. Only the drops of the rain remember anything.
#include "Sim.h"

namespace wl {

struct SkyClock {
    double seconds = 0.0, length = 0.0; // of the raid; length 0: no raid, the sky stands still
    float water = -1000.0f;             // height of the sea; far down: none
    u32 seed = 1;                       // which weather this raid gets
};

// Each is calm while the sea is out and gets darker and rougher as it comes back.
enum class WeatherKind { Overcast, ClearHaze, Drizzle, Squall, SeaMist };
inline constexpr int kWeatherKinds = 5;
const char* weatherName(WeatherKind k);
// Any five raids in a row from 1, 6, 11 .. have one of each. The first raid is overcast.
WeatherKind weatherOf(u32 seed);

// Everything the sky is at one moment. Colours are sRGB.
struct SkyLook {
    float sunHeight = 20.0f, sunSide = 60.0f; // degrees: over the horizon; from straight out to sea (-z) towards +x
    float sun = 2.6f, sunSize = 3.0f;         // strength; degrees across, which makes shadows soft
    vec3 sunColor{1.0f, 0.97f, 0.925f};
    float cover = 0.8f, heavy = 0.6f, cloudShadow = 0.35f;
    vec3 cloud{0.66f, 0.675f, 0.685f};
    vec2 wind{6.0f, 2.5f}; // m/s, of the clouds; rain leans with it
    vec3 ambient{0.36f, 0.40f, 0.45f};
    float bounce = 0.55f, haze = 2.2f;
    vec3 fog{0.60f, 0.615f, 0.625f};
    float fogDensity = 0.004f, fogFrom = 30.0f, fogTop = 0.03f, fogWisps = 0.0f; // per metre; metres; how fast it thins upwards; 0..1
    float shafts = 0.25f;
    float rain = 0.0f, wet = 0.5f, puddles = 0.38f;     // 0..1
    float wetLine = 0.0f, wetLineStrength = 0.0f;      // everything below this height has just come out of the sea
    float exposure = 0.25f, contrast = 1.12f, saturation = 0.95f;
};
inline constexpr float kMostWet = 0.75f; // wetter concrete would shine brighter than the machines' shells

SkyLook skyLook(const SkyClock& clock);
SkyLook skyLook(const SkyClock& clock, WeatherKind kind);
// Writes every field of the environment and its post process that has to do with the look, each time.
void applySky(const SkyLook& look, Environment& e);
// Share of a thing's contrast that is left after this many metres of fog.
float clearness(const Environment& e, float metres);

// A place without sky: a hall, a tunnel. dark: how much of the light from outside is missing in there;
// fog: how much more haze hangs in it.
struct SkyRoom {
    AABB box;
    float dark = 0.0f, fog = 0.0f;
};

class Weather {
public:
    void build(Scene& scene, const Art& art); // after the ground
    void setDetail(float share, bool rain);   // GraphicsSettings::effects and ::weather
    void setRooms(std::vector<SkyRoom> rooms);
    void hold(int kind, float share = -1.0f); // for pictures: this weather (-1: the raid's own), at this share of a raid
    void update(Scene& scene, const SkyClock& clock, float dt); // each frame, before anything else touches the environment
    void draw(Renderer& renderer);            // the rain; between beginFrame and endFrame
    void clear();                             // a new raid or area: no rain of before in the air

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
