#pragma once
// The sky over the Flats and what comes out of it: light, clouds, fog, rain, wet ground. The only place that
// writes a scene's `environment` while the game runs (ScreenFx.h then changes the picture for a moment).
// For the eye only: machines see and hear the same in any weather of a raid. What comes over it, a squall or a fog bank,
// they do feel, and Happenings.h sees to that.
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
    float squall = 0.0f, soaked = 0.0f, bank = 0.0f; // 0 to 1: one that comes over it (Happenings.h), what its rain has left, and a fog bank
};

// Each is calm while the sea is out and gets darker and rougher as it comes back.
enum class WeatherKind { Overcast, ClearHaze, Drizzle, Squall, SeaMist };
inline constexpr int kWeatherKinds = 5;
const char* weatherName(WeatherKind k);
// Any five raids in a row from 1, 6, 11 .. have one of each. The first raid is overcast.
WeatherKind weatherOf(u32 seed);

// Everything the sky is at one moment. Colours are sRGB.
struct SkyLook {
    float sunHeight = 20.0f, sunSide = 60.0f; // degrees: over the horizon; from the land behind the Flats (-z) towards +x
    float sun = 3.4f, sunSize = 1.6f;          // strength; degrees across, which makes shadows soft
    vec3 sunColor{1.0f, 0.985f, 0.97f};
    float cover = 0.84f, heavy = 1.0f, cloudShadow = 0.72f;
    vec3 cloud{0.37f, 0.425f, 0.52f};
    vec2 wind{6.0f, 2.5f}; // m/s, of the clouds; rain leans with it
    float bounce = 2.5f, haze = 2.2f;                    // bounce: how much of the sky's light walls and ground throw to and fro
    vec3 fog{0.36f, 0.41f, 0.48f}, fogSun{0.50f, 0.52f, 0.54f}; // the horizon away from the sun, and under it
    float fogNarrow = 2.6f;                             // how narrow that is, 1 .. 8
    float opens = 3.0f, open = 0.40f;                   // far out the clouds end about this many degrees over the horizon; how open, 0..1
    float horizon = 16.0f;                              // how low the haze keeps: 4 half the sky .. 30 a thin band
    float fogDensity = 0.0018f, fogFrom = 60.0f, fogTop = 0.08f, fogWisps = 0.0f; // per metre; metres; how fast it thins upwards; 0..1
    float fogBase = -5.0f;                              // the height it thins out from: it lies on the low ground, and towers stand out of it
    float shafts = 0.5f;
    float rain = 0.0f, wet = 0.5f, puddles = 0.38f;     // 0..1
    float wetLine = 0.0f, wetLineStrength = 0.0f;      // everything below this height has just come out of the sea
    float exposure = -0.2f, contrast = 1.10f, saturation = 1.0f;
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
    float pits = 3.0f; // m that trenches in its floor go down; 0 where it stands clear of the ground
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
