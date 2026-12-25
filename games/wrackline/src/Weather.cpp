#include "Weather.h"
#include "RoomDaylight.h"
#include "Tide.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

// --- Numbers to turn --------------------------------------------------------------------------

constexpr float kYardSunHeight = 19.0f;             // degrees
constexpr float kSunFirst = 18.0f, kSunLast = 9.0f;  // it sinks through a raid
constexpr float kSunOver = 163.0f, kSunRound = 24.0f; // degrees: over the Barrage and the sea, give or take half of this. Raids go that way, into the light
constexpr float kSunStep = 0.05f;                   // it moves in steps this small, or its shadows would crawl all the time
constexpr float kDryRate = 0.010f;                  // m/s the wet line sinks where the sea has gone (in a raid of 25 minutes)
constexpr float kWetLineSoft = 0.45f;               // m
constexpr int kDaylightRays = 1500;                  // a frame, while a room that has come near is not worked out yet (RoomDaylight.h)
constexpr float kRoomEdge = 2.5f;                   // m into a room until its mood is all there

constexpr int kMostDrops = 2400, kMostSplashes = 220, kMostVeils = 64; // at full detail in the heaviest rain
const vec3 kRainBox(22.0f, 13.0f, 22.0f);           // m, round a point ahead of the camera
constexpr float kFallSpeed = 9.5f, kLean = 0.35f;   // m/s; share of the clouds' wind that drops lean with
constexpr float kRoofCell = 2.0f;                   // m: what is over the ground is looked up once per cell
constexpr int kRoofCells = 13;                      // cells per side; more than the box is wide
constexpr int kRoofRays = 4, kSplashRays = 10;      // a frame at most
constexpr float kVeilsRound = 150.0f;                // m: the square that the sheets of heavy rain fill
constexpr float kSplashArea = 20.0f, kSplashTime = 0.30f; // m a side; s

// What a kind is like at low water, and when the sea is back.
struct Kind {
    SkyLook calm, rough;
};

Kind kindOf(WeatherKind k) {
    Kind w;
    SkyLook& a = w.calm;
    SkyLook& b = w.rough;
    switch (k) {
    case WeatherKind::Overcast: // dark cloud with weight in it, and the sun low over the sea in a gap; it closes with the sea
        b = a;
        b.sun = 2.9f, b.sunSize = 2.2f, b.sunColor = {1.0f, 0.88f, 0.74f}, b.cover = 0.93f, b.cloud = {0.29f, 0.345f, 0.45f}, b.fog = {0.29f, 0.335f, 0.40f}, b.fogSun = {0.52f, 0.475f, 0.43f};
        b.fogDensity = 0.0028f, b.fogNarrow = 4.0f, b.cloudShadow = 0.75f;
        b.wet = 0.6f, b.puddles = 0.45f, b.wind = {11.0f, 4.0f}, b.exposure = -0.35f, b.contrast = 1.14f;
        break;
    case WeatherKind::ClearHaze: // thin torn cloud, the most sun, blue between; gold when the sea is back
        a.sun = 6.0f, a.sunSize = 1.0f, a.sunColor = {1.0f, 0.93f, 0.82f}, a.cover = 0.55f, a.heavy = 0.6f, a.cloudShadow = 0.6f, a.haze = 1.8f;
        a.cloud = {0.50f, 0.56f, 0.66f}, a.fog = {0.46f, 0.53f, 0.62f}, a.fogSun = {0.72f, 0.67f, 0.60f}, a.fogDensity = 0.0014f;
        a.opens = 8.0f, a.open = 0.45f, a.wet = 0.32f, a.puddles = 0.24f, a.exposure = -0.15f, a.bounce = 2.0f;
        b = a;
        b.sun = 5.0f, b.sunColor = {1.0f, 0.82f, 0.62f}, b.cover = 0.66f, b.heavy = 0.8f, b.cloud = {0.40f, 0.43f, 0.51f}, b.fog = {0.39f, 0.43f, 0.50f}, b.fogSun = {0.74f, 0.60f, 0.46f};
        b.fogDensity = 0.0020f, b.wet = 0.4f, b.wind = {10.0f, 4.0f}, b.exposure = -0.30f;
        break;
    case WeatherKind::Drizzle: // low, soft and green-grey, hardly a horizon; the sun only a paler place in it
        a.sun = 1.8f, a.sunSize = 5.0f, a.sunColor = {1.0f, 0.98f, 0.94f}, a.cover = 0.94f, a.heavy = 0.7f, a.cloud = {0.42f, 0.46f, 0.495f}, a.fog = {0.40f, 0.44f, 0.465f}, a.fogSun = {0.53f, 0.54f, 0.525f};
        a.horizon = 9.0f, a.fogDensity = 0.0040f, a.fogTop = 0.05f, a.rain = 0.22f, a.wet = 0.62f, a.puddles = 0.45f, a.shafts = 0.4f, a.saturation = 0.94f;
        b = a;
        b.sun = 1.1f, b.cover = 1.0f, b.heavy = 0.85f, b.cloud = {0.33f, 0.36f, 0.39f}, b.fog = {0.32f, 0.35f, 0.375f}, b.fogSun = {0.41f, 0.42f, 0.41f}, b.fogDensity = 0.0062f;
        b.rain = 0.65f, b.wet = 0.74f, b.puddles = 0.55f, b.wind = {12.0f, 4.0f}, b.exposure = -0.40f, b.contrast = 1.14f;
        break;
    case WeatherKind::Squall: // fair until the sea turns, then the worst there is: near black, with a last cold line of light under it
        a.sun = 5.4f, a.sunSize = 1.4f, a.cover = 0.66f, a.cloudShadow = 0.7f, a.cloud = {0.42f, 0.48f, 0.58f}, a.wet = 0.42f, a.puddles = 0.30f, a.wind = {9.0f, 5.0f};
        b = a;
        b.sun = 0.6f, b.sunSize = 7.0f, b.cover = 1.0f, b.cloud = {0.24f, 0.275f, 0.325f}, b.fog = {0.22f, 0.255f, 0.30f}, b.fogSun = {0.45f, 0.465f, 0.46f}, b.fogNarrow = 5.0f;
        b.opens = 4.0f, b.open = 0.9f, b.fogDensity = 0.0078f, b.fogTop = 0.01f, b.fogBase = 3.0f, b.fogWisps = 0.3f;
        b.rain = 1.0f, b.wet = kMostWet, b.puddles = 0.6f, b.wind = {18.0f, 9.0f}, b.shafts = 0.1f, b.exposure = -0.60f, b.contrast = 1.16f;
        break;
    case WeatherKind::SeaMist: // the sun a pale coin, things come out of white one by one
        a.sun = 3.6f, a.sunSize = 4.0f, a.cover = 0.62f, a.heavy = 0.5f, a.cloudShadow = 0.3f, a.cloud = {0.52f, 0.56f, 0.61f}, a.fog = {0.50f, 0.54f, 0.58f}, a.fogSun = {0.74f, 0.70f, 0.63f};
        a.opens = 10.0f, a.open = 0.5f, a.horizon = 3.6f, a.fogDensity = 0.0100f, a.fogFrom = 24.0f, a.fogTop = 0.06f, a.fogBase = 1.0f, a.fogWisps = 0.4f, a.shafts = 0.6f;
        a.wet = 0.5f, a.puddles = 0.32f, a.wind = {3.0f, 1.0f}, a.exposure = -0.10f, a.saturation = 0.94f;
        b = a;
        b.sun = 2.2f, b.cloud = {0.42f, 0.45f, 0.49f}, b.fog = {0.40f, 0.435f, 0.47f}, b.fogSun = {0.60f, 0.56f, 0.50f}, b.fogDensity = 0.0145f, b.fogTop = 0.04f;
        b.wet = 0.6f, b.puddles = 0.4f, b.exposure = -0.30f, b.contrast = 1.13f;
        break;
    }
    return w;
}

// ---------------------------------------------------------------------------------------------

SkyLook mix(const SkyLook& a, const SkyLook& b, float t) {
    SkyLook r;
    const auto of = [&](auto SkyLook::* f) { r.*f = glm::mix(a.*f, b.*f, t); };
    for (const auto f : {&SkyLook::sunHeight, &SkyLook::sunSide, &SkyLook::sun, &SkyLook::sunSize, &SkyLook::cover, &SkyLook::heavy, &SkyLook::cloudShadow, &SkyLook::bounce,
                         &SkyLook::haze, &SkyLook::fogDensity, &SkyLook::fogFrom, &SkyLook::fogTop, &SkyLook::fogWisps, &SkyLook::shafts, &SkyLook::rain, &SkyLook::wet,
                         &SkyLook::puddles, &SkyLook::wetLine, &SkyLook::wetLineStrength, &SkyLook::exposure, &SkyLook::contrast, &SkyLook::saturation, &SkyLook::fogNarrow, &SkyLook::opens, &SkyLook::open, &SkyLook::fogBase, &SkyLook::horizon})
        of(f);
    for (const auto f : {&SkyLook::sunColor, &SkyLook::cloud, &SkyLook::fog, &SkyLook::fogSun}) of(f);
    of(&SkyLook::wind);
    return r;
}

u32 scramble(u32 h) {
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}
float random01(u32 a, u32 b) { return static_cast<float>(scramble(a * 0x9e3779b9u + scramble(b)) >> 8) / 16777216.0f; }

// Smooth steps through (share of the raid, value) points.
template <size_t N>
float through(const vec2 (&points)[N], float x) {
    for (size_t i = 1; i < N; ++i)
        if (x < points[i].x) return glm::mix(points[i - 1].y, points[i].y, glm::smoothstep(points[i - 1].x, points[i].x, x));
    return points[N - 1].y;
}

// How far the weather has turned. Slack water is from 0.16 to 0.52 of a raid, last water from 0.8 on.
float roughness(float share) {
    static constexpr vec2 kTurn[] = {{0.0f, 0.35f}, {0.20f, 0.05f}, {0.50f, 0.10f}, {0.80f, 0.75f}, {0.97f, 1.0f}};
    return through(kTurn, share);
}

// It rains in showers, and the squall has its own time: it comes in with the flood.
float rainAt(const Kind& w, WeatherKind k, float share, u32 seed) {
    if (share < 0.0f) share = 0.0f;
    if (k == WeatherKind::Squall) {
        static constexpr vec2 kSquall[] = {{0.54f, 0.0f}, {0.66f, 0.8f}, {0.74f, 1.0f}, {0.84f, 0.6f}, {0.92f, 0.9f}, {1.0f, 0.75f}};
        return w.rough.rain * (share < 0.54f ? 0.0f : through(kSquall, share));
    }
    const float base = glm::mix(w.calm.rain, w.rough.rain, roughness(share));
    const float shower = 0.5f + 0.5f * std::sin(share * 43.0f + math::kTau * random01(seed, 7u));
    return base * glm::mix(0.55f, 1.0f, shower);
}

} // namespace

const char* weatherName(WeatherKind k) {
    static constexpr const char* names[] = {"Overcast", "Clear haze", "Drizzle", "Squall", "Sea mist"};
    return names[static_cast<size_t>(k)];
}

WeatherKind weatherOf(u32 seed) {
    const u32 n = seed > 0 ? seed - 1 : 0, five = n / kWeatherKinds;
    std::array<int, kWeatherKinds> order{0, 1, 2, 3, 4};
    for (int i = kWeatherKinds - 1; i > 0; --i) // the first five begin with Overcast
        std::swap(order[static_cast<size_t>(i)], order[scramble(five * 8u + static_cast<u32>(i) + 77u) % static_cast<u32>(i + 1)]);
    if (five == 0) std::swap(order[0], *std::find(order.begin(), order.end(), 0));
    return static_cast<WeatherKind>(order[n % kWeatherKinds]);
}

SkyLook skyLook(const SkyClock& clock) { return skyLook(clock, weatherOf(clock.seed)); }

SkyLook skyLook(const SkyClock& clock, WeatherKind kind) {
    const Kind w = kindOf(kind);
    if (clock.length <= 0.0) {
        SkyLook still = w.calm;
        still.sunHeight = kYardSunHeight;
        return still;
    }
    const float share = static_cast<float>(math::clamp(clock.seconds / clock.length, 0.0, 1.0));
    // The squall brings its own sky with it, and does not wait for the end of the raid.
    const float turned = kind == WeatherKind::Squall ? std::max(roughness(share), 0.95f * rainAt(w, kind, share, clock.seed)) : roughness(share);
    SkyLook s = mix(w.calm, w.rough, turned);
    const float height = glm::mix(kSunFirst, kSunLast, share);
    s.sunHeight = std::round(height / kSunStep) * kSunStep;
    s.sunSide = kSunOver + kSunRound * (random01(clock.seed, 1u) - 0.5f);
    // Slow swells of the cloud, a few minutes each, so that it never stands still.
    const float swell = std::sin(share * 23.0f + math::kTau * random01(clock.seed, 2u)) * 0.6f + std::sin(share * 51.0f + math::kTau * random01(clock.seed, 3u)) * 0.4f;
    s.cover = math::saturate(s.cover + 0.07f * swell);
    s.sun *= 1.0f - 0.10f * swell;

    // Rain wets the ground at once, and it stays wet for minutes.
    const auto rain = [&](float minutesAgo) { return rainAt(w, kind, share - minutesAgo / 25.0f, clock.seed); };
    s.rain = rain(0.0f);
    const float fell = std::max({s.rain, 0.9f * rain(0.7f), 0.75f * rain(1.5f), 0.5f * rain(3.0f)});
    const float dry = std::min(w.calm.wet, 0.4f);
    s.wet = std::min(std::max(glm::mix(dry, s.wet, kind == WeatherKind::Squall ? math::saturate(fell * 2.0f) : 1.0f), 0.8f * math::saturate(fell * 1.6f)), kMostWet);
    if (kind == WeatherKind::Squall) s.puddles = glm::mix(w.calm.puddles, w.rough.puddles, math::saturate(fell * 1.3f));

    if (clock.water > -500.0f) {
        const float ago = share * 1500.0f; // the raid's seconds, in one of 25 minutes
        s.wetLine = std::max(clock.water, TideChart::kStart - kDryRate * ago) + 0.25f; // + what the waves reach
        s.wetLineStrength = kMostWet;
    }
    // What comes over a raid takes the sky of its kind at its worst, whatever the day was like. The sun stays where it is.
    const auto over = [&](WeatherKind k, float strength, float SkyLook::* const* keep, size_t count) {
        if (strength <= 0.0f) return;
        const SkyLook was = s;
        s = mix(s, kindOf(k).rough, strength);
        for (size_t i = 0; i < count; ++i) s.*keep[i] = was.*keep[i];
    };
    static constexpr float SkyLook::* kStays[] = {&SkyLook::sunHeight, &SkyLook::sunSide, &SkyLook::wetLine, &SkyLook::wetLineStrength, &SkyLook::wet, &SkyLook::puddles};
    over(WeatherKind::SeaMist, clock.bank, kStays, std::size(kStays));
    if (clock.bank > 0.0f) { // thicker than a day of mist, and over your head too: white all round, and nothing beyond 70 m
        const float k = clock.bank;
        s.fogDensity = glm::mix(s.fogDensity, 0.052f, k), s.fogTop = glm::mix(s.fogTop, 0.008f, k), s.fogBase = glm::mix(s.fogBase, 3.0f, k), s.fogFrom = glm::mix(s.fogFrom, 14.0f, k);
        s.cover = glm::mix(s.cover, 1.0f, k), s.heavy = glm::mix(s.heavy, 0.15f, k), s.open = glm::mix(s.open, 0.0f, k), s.horizon = glm::mix(s.horizon, 1.2f, k);
        s.sun = glm::mix(s.sun, 0.8f, k), s.shafts = glm::mix(s.shafts, 0.15f, k);
        s.fog = glm::mix(s.fog, vec3(0.585f, 0.615f, 0.635f), k), s.fogSun = glm::mix(s.fogSun, vec3(0.68f, 0.68f, 0.655f), k), s.cloud = glm::mix(s.cloud, vec3(0.60f, 0.63f, 0.65f), k);
    }
    over(WeatherKind::Squall, clock.squall, kStays, std::size(kStays));
    s.wet = std::min(std::max(s.wet, kMostWet * math::saturate(1.4f * clock.soaked)), kMostWet);
    s.puddles = std::max(s.puddles, 0.6f * math::saturate(1.2f * clock.soaked));
    return s;
}

void applySky(const SkyLook& s, Environment& e) {
    e.sky = e.sun = e.sunShadows = true;
    const float up = math::radians(s.sunHeight), side = math::radians(s.sunSide);
    e.sunDirection = -vec3(std::sin(side) * std::cos(up), std::sin(up), -std::cos(side) * std::cos(up));
    e.sunColor = s.sunColor;
    e.sunIntensity = s.sun;
    e.sunAngle = s.sunSize;
    e.ambient = s.cloud * 0.72f; // for what does not see the sky map: particles, the picture of a page
    e.ambientIntensity = 1.0f;
    e.bounceLight = s.bounce;
    e.whitest = 0.24f; // the sky is bright and the ground wet: white armour would only be a white patch
    e.reflectionIntensity = 1.0f;
    e.skyHaze = s.haze;
    e.skyIntensity = 1.0f;
    e.groundColor = vec3(0.34f, 0.31f, 0.28f);
    e.cloudCover = s.cover;
    e.cloudDensity = s.heavy;
    e.cloudColor = s.cloud;
    e.cloudScale = 1300.0f;
    e.cloudHorizon = s.horizon;
    e.cloudBreak = s.opens;
    e.cloudBreakOpen = s.open;
    e.skyLight = 1.0f;
    e.fogOfSky = true;
    e.fogSunColor = s.fogSun;
    e.fogSunNarrow = s.fogNarrow;
    e.cloudShadows = s.cloudShadow;
    e.cloudWind = s.wind;
    e.cloudOffset = vec2(0.0f);
    e.fog = true;
    e.fogColor = s.fog;
    e.fogStart = s.fogFrom;
    e.fogEnd = 1800.0f;
    e.fogDensity = s.fogDensity;
    e.fogHeight = s.fogBase;
    e.fogHeightFalloff = s.fogTop;
    e.fogNoise = s.fogWisps;
    e.fogNoiseScale = 0.09f;
    e.fogWind = vec3(s.wind.x, 0.0f, s.wind.y) * 0.15f;
    e.sunVolumetric = s.shafts;
    e.shadowDistance = 70.0f;
    e.wetness = std::min(s.wet, kMostWet);
    e.puddles = s.puddles;
    e.puddleScale = 0.28f;
    e.rain = s.rain;
    e.wetLine = s.wetLine;
    e.wetLineSoft = kWetLineSoft;
    e.wetLineStrength = std::min(s.wetLineStrength, kMostWet);
    e.wetLinePuddles = s.wetLineStrength > 0.0f ? 0.42f : 0.0f;

    // Every field, every time: ScreenFx changes them for a frame.
    PostProcess p;
    p.tonemapper = Tonemapper::AgX;
    p.exposure = s.exposure;
    p.autoExposure = true;
    p.minExposure = -1.6f; // the eye adjusts a little: rooms.hlsli keeps a dark hall readable, this keeps it dark
    p.maxExposure = 3.1f;
    p.exposureTarget = 0.14f;
    p.bloomIntensity = 0.07f;
    p.contrast = s.contrast;
    p.saturation = s.saturation;
    p.shadowTint = vec3(-0.006f, 0.0f, 0.012f);
    p.highlightTint = vec3(0.004f, 0.002f, 0.0f);
    // Nothing that softens the picture or hides a target.
    p.vignette = 0.0f;
    p.filmGrain = 0.0f;
    p.chromaticAberration = 0.0f;
    e.post = p;
}

float clearness(const Environment& e, float metres) {
    if (!e.fog) return 1.0f;
    const float density = e.fogDensity > 0.0f ? e.fogDensity : 3.912f / std::max(e.fogEnd - e.fogStart, 0.01f);
    const float thick = std::max(metres - e.fogStart * 0.75f, 0.0f);  // as hazeMetres() in shaders/haze.hlsli has it, looking level
    const float wisps = 1.0f + 0.4f * std::max(e.fogNoise, 0.0f); // the thickest of them
    return std::exp(-density * wisps * thick);
}

// --- Rain and rooms -----------------------------------------------------------------------------

struct Weather::Impl {
    std::vector<SkyRoom> rooms;
    std::vector<RoomDaylight> daylight; // one for each room
    vec3 wasAt{1.0e9f};
    float detail = 1.0f;
    bool wetWeather = true;
    int kind = -1;
    float share = -1.0f;

    // Rain. Drops are laid out by number and time alone; only what lies under them is remembered.
    double time = 0.0;
    vec3 fall{0.0f}, eye{0.0f}, middle{0.0f};
    float rain = 0.0f;
    struct Roof {
        glm::ivec2 cell{INT32_MIN};
        float top = 0.0f; // the highest thing there; nothing falls below it
    };
    std::array<Roof, kRoofCells * kRoofCells> roofs;
    size_t nextRoof = 0;
    struct Splash {
        u32 beat = 0;
        vec3 at{0.0f};
        bool on = false;
    };
    std::array<Splash, kMostSplashes> splashes;
    std::vector<ParticleInstance> drops, rings, veils;
    vec2 blown{0.0f};   // m that the wind has carried them
    float under = 0.0f; // how much of the sky is missing where the eye is

    void rainOver(PhysicsWorld& physics, const SkyClock& clock);
    void lookUp(PhysicsWorld& physics);
    const Roof* roofOver(float x, float z) const;
    static size_t slot(const glm::ivec2& c) {
        const auto wrap = [](int v) { return ((v % kRoofCells) + kRoofCells) % kRoofCells; };
        return static_cast<size_t>(wrap(c.y) * kRoofCells + wrap(c.x));
    }
};

namespace {
glm::ivec2 roofCell(float x, float z) { return {static_cast<int>(std::floor(x / kRoofCell)), static_cast<int>(std::floor(z / kRoofCell))}; }
RayHit below(PhysicsWorld& physics, float x, float z, float from) { return physics.raycast(Ray{vec3(x, from, z), vec3(0, -1, 0)}, 80.0f, kLayerWorld); }
} // namespace

const Weather::Impl::Roof* Weather::Impl::roofOver(float x, float z) const {
    const glm::ivec2 c = roofCell(x, z);
    const Roof& r = roofs[slot(c)];
    return r.cell == c ? &r : nullptr;
}

// A few cells a frame that have come into the box; all of them after a jump.
void Weather::Impl::lookUp(PhysicsWorld& physics) {
    const glm::ivec2 first = roofCell(middle.x - 0.5f * kRainBox.x, middle.z - 0.5f * kRainBox.z);
    int stale = 0;
    for (int i = 0; i < kRoofCells * kRoofCells; ++i) {
        const glm::ivec2 c = first + glm::ivec2(i % kRoofCells, i / kRoofCells);
        stale += roofs[slot(c)].cell != c;
    }
    int rays = stale > kRoofCells * kRoofCells / 2 ? stale : kRoofRays;
    for (int i = 0; i < kRoofCells * kRoofCells && rays > 0 && stale > 0; ++i, nextRoof = (nextRoof + 1) % roofs.size()) {
        const auto n = static_cast<int>(nextRoof);
        const glm::ivec2 c = first + glm::ivec2(n % kRoofCells, n / kRoofCells);
        Roof& r = roofs[slot(c)];
        if (r.cell == c) continue;
        const RayHit hit = below(physics, (static_cast<float>(c.x) + 0.5f) * kRoofCell, (static_cast<float>(c.y) + 0.5f) * kRoofCell, eye.y + 45.0f);
        r = {c, hit ? hit.point.y : -1.0e9f};
        --rays;
    }
}

void Weather::Impl::rainOver(PhysicsWorld& physics, const SkyClock& clock) {
    drops.clear();
    rings.clear();
    veils.clear();
    if (rain <= 0.01f) return;
    lookUp(physics);
    const vec3 half = 0.5f * kRainBox;
    const auto wrapped = [](float v, float size) { return v - size * std::floor(v / size); };

    const int count = static_cast<int>(static_cast<float>(kMostDrops) * detail * rain * (0.45f + 0.55f * rain));
    // The box is filled with drops that all fall alike and come in again at the top. In double: hours of falling.
    const vec3 moved(static_cast<float>(std::fmod(fall.x * time, static_cast<double>(kRainBox.x))), static_cast<float>(std::fmod(fall.y * time, static_cast<double>(kRainBox.y))),
                     static_cast<float>(std::fmod(fall.z * time, static_cast<double>(kRainBox.z))));
    for (int i = 0; i < count; ++i) {
        const auto n = static_cast<u32>(i);
        vec3 p = vec3(random01(n, 11u), random01(n, 12u), random01(n, 13u)) * kRainBox + moved;
        p = middle - half + vec3(wrapped(p.x - middle.x + half.x, kRainBox.x), wrapped(p.y - middle.y + half.y, kRainBox.y), wrapped(p.z - middle.z + half.z, kRainBox.z));
        const vec3 d = p - eye;
        const float far2 = glm::dot(d, d);
        if (far2 < 1.2f) continue; // a streak across the whole picture
        const Roof* roof = roofOver(p.x, p.z);
        if (!roof || p.y < std::max(roof->top, clock.water)) continue;
        const float size = glm::mix(0.006f, 0.011f, random01(n, 14u)) * (1.0f + 0.05f * std::sqrt(far2)); // thinner than a pixel further off would only flicker
        drops.push_back({vec4(p, size), vec4(vec3(0.95f), 0.19f + 0.09f * rain), vec4(fall, 0.0f), vec4(0.0f)});
    }

    // Further off no drop shows, but heavy rain comes down in sheets that the wind drives past, paler than the cloud
    // behind them and dark before a bright horizon. Each hangs in its place round the eye, sinks and drifts through it.
    if (const float heavy = math::saturate(1.4f * rain - 0.4f) * (1.0f - under); heavy > 0.01f) {
        constexpr float kRound = kVeilsRound, kTall = 34.0f; // m
        const int sheets = static_cast<int>(static_cast<float>(kMostVeils) * std::max(detail, 0.5f));
        for (int i = 0; i < sheets; ++i) {
            const auto n = static_cast<u32>(i);
            const float x = wrapped(random01(n, 31u) * kRound + blown.x - eye.x, kRound) - 0.5f * kRound;
            const float z = wrapped(random01(n, 32u) * kRound + blown.y - eye.z, kRound) - 0.5f * kRound;
            const float away = std::sqrt(x * x + z * z), sunk = glm::fract(static_cast<float>(std::fmod(time * 0.30 + static_cast<double>(random01(n, 33u)), 1.0)));
            const float shows = glm::smoothstep(16.0f, 30.0f, away) * (1.0f - glm::smoothstep(56.0f, 74.0f, away)) * std::sin(math::kPi * sunk);
            if (shows < 0.02f) continue;
            const float wide = glm::mix(1.6f, 4.2f, random01(n, 34u));
            veils.push_back({vec4(eye.x + x, eye.y + 13.0f - kTall * (sunk - 0.35f), eye.z + z, wide), vec4(vec3(0.80f, 0.84f, 0.88f), 0.11f * heavy * shows * glm::mix(0.5f, 1.0f, random01(n, 35u))), vec4(fall, 0.0f), vec4(0.0f)});
        }
    }

    // Where drops land: a short white tick on whatever is under the sky there.
    const int splashCount = static_cast<int>(static_cast<float>(kMostSplashes) * detail * rain);
    int rays = kSplashRays;
    for (int i = 0; i < splashCount; ++i) {
        const auto n = static_cast<u32>(i);
        Splash& s = splashes[static_cast<size_t>(i)];
        const double beats = time / kSplashTime + random01(n, 21u);
        const u32 beat = static_cast<u32>(beats) + 1u;
        if (s.beat != beat) {
            s.beat = beat;
            s.on = false;
            if (rays-- <= 0) continue;
            const float x = eye.x + (random01(n * 7919u + beat, 22u) - 0.5f) * kSplashArea, z = eye.z + (random01(n * 7919u + beat, 23u) - 0.5f) * kSplashArea;
            const RayHit hit = below(physics, x, z, eye.y + 45.0f);
            s.on = hit && hit.normal.y > 0.6f && hit.point.y < eye.y + 1.0f;
            s.at = vec3(x, std::max(hit.point.y, clock.water), z);
        }
        if (!s.on) continue;
        const auto age = static_cast<float>(beats - std::floor(beats));
        rings.push_back({vec4(s.at + vec3(0.0f, 0.015f + 0.05f * age, 0.0f), 0.018f + 0.045f * age), vec4(vec3(0.95f), 0.30f * (1.0f - age)), vec4(0.0f), vec4(0.0f)});
    }
}

void Weather::build(Scene& scene, const Art&) {
    m = std::make_shared<Impl>();
    m->drops.reserve(kMostDrops);
    m->rings.reserve(kMostSplashes);
    applySky(skyLook({}), scene.environment);
}

void Weather::setDetail(float share, bool rain) {
    if (!m) return;
    m->detail = math::clamp(share, 0.0f, 1.0f);
    m->wetWeather = rain;
}

void Weather::setRooms(std::vector<SkyRoom> rooms) {
    if (!m) return;
    m->rooms = std::move(rooms);
    m->daylight.clear();
    for (const SkyRoom& r : m->rooms) m->daylight.emplace_back(r.box);
}

void Weather::hold(int kind, float share) {
    if (!m) return;
    m->kind = kind < kWeatherKinds ? kind : -1;
    m->share = share;
}

void Weather::update(Scene& scene, const SkyClock& now, float dt) {
    if (!m) return;
    SkyClock clock = now;
    if (m->share >= 0.0f) {
        if (clock.length <= 0.0) clock.length = 1500.0;
        clock.seconds = clock.length * static_cast<double>(std::min(m->share, 1.0f));
    }
    SkyLook s = m->kind >= 0 ? skyLook(clock, static_cast<WeatherKind>(m->kind)) : skyLook(clock);
    if (!m->wetWeather) {
        s.wet = std::min(s.wet, 0.3f);
        s.rain = s.puddles = 0.0f;
    }

    // In a room there is no sun in the air, more haze, and less for the eye to adjust to.
    const vec3 eye = scene.camera.position;
    float dark = 0.0f, thick = 0.0f;
    for (const SkyRoom& r : m->rooms) {
        const vec3 in = glm::min(eye - r.box.min, r.box.max - eye), half = r.box.halfExtents();
        const float edge = std::max(std::min(kRoomEdge, 0.8f * std::min(half.x, half.z)), 0.1f);
        const float deep = in.y > -0.5f ? glm::smoothstep(0.0f, edge, std::min(in.x, in.z)) : 0.0f;
        dark = std::max(dark, deep * r.dark);
        thick = std::max(thick, deep * r.fog);
    }
    s.shafts *= 1.0f + 1.5f * thick; // where the light does come in it shows

    Environment& e = scene.environment;
    applySky(s, e);
    const double seconds = clock.seconds;
    if (clock.length > 0.0) { // by the raid's clock, so that a saved raid goes on under the same clouds
        e.cloudOffset = vec2(7.0f, 3.0f) * static_cast<float>(seconds) + vec2(static_cast<float>(clock.seed % 97u) * 1310.0f, 0.0f);
        e.cloudWind = vec2(0.0f);
    }

    // The nearest rooms, each surface in them by itself (weather.hlsli, rooms.hlsli): a hall is dark from outside too.
    std::array<std::pair<float, int>, Environment::kMaxDarkRooms> near;
    int count = 0;
    for (int n = 0; n < static_cast<int>(m->rooms.size()); ++n) {
        const float d = glm::length(m->rooms[static_cast<size_t>(n)].box.closestPoint(eye) - eye);
        int at = count;
        while (at > 0 && near[static_cast<size_t>(at - 1)].first > d) --at;
        if (at >= Environment::kMaxDarkRooms) continue;
        count = std::min(count + 1, Environment::kMaxDarkRooms);
        for (int i = count - 1; i > at; --i) near[static_cast<size_t>(i)] = near[static_cast<size_t>(i - 1)];
        near[static_cast<size_t>(at)] = {d, n};
    }
    // After a cut everything that can be seen is worked out at once, else a little each frame, the nearest first.
    const bool cut = glm::length(eye - m->wasAt) > 12.0f;
    m->wasAt = eye;
    bool worked = false;
    e.darkRoomCount = count;
    for (int i = 0; i < count; ++i) {
        const auto [d, n] = near[static_cast<size_t>(i)];
        const SkyRoom& r = m->rooms[static_cast<size_t>(n)];
        RoomDaylight& day = m->daylight[static_cast<size_t>(n)];
        if (!day.light && ((cut && d < 60.0f) || !worked)) {
            day.work(scene.physics(), cut && d < 60.0f ? 0 : kDaylightRays);
            worked = true;
        }
        e.darkRooms[static_cast<size_t>(i)] = {r.box, day.light, r.dark, r.pits};
    }

    m->time += static_cast<double>(dt);
    m->rain = s.rain;
    m->under = std::min(dark * 1.3f, 1.0f);
    m->fall = vec3(s.wind.x * kLean, -kFallSpeed, s.wind.y * kLean);
    m->blown = glm::mod(m->blown + 2.4f * dt * vec2(m->fall.x, m->fall.z), vec2(kVeilsRound));
    m->eye = eye;
    vec3 ahead = scene.camera.forward();
    ahead.y = 0.0f;
    m->middle = eye + (glm::length(ahead) > 1.0e-3f ? glm::normalize(ahead) * 7.0f : vec3(0.0f)) + vec3(0.0f, 1.5f, 0.0f);
    m->rainOver(scene.physics(), clock);
}

void Weather::draw(Renderer& renderer) {
    if (!m || (m->drops.empty() && m->rings.empty() && m->veils.empty())) return;
    ParticleDrawParams p;
    p.blend = ParticleBlend::Alpha;
    p.softness = 0.0f;
    p.lit = 1.0f;
    p.bounds = AABB::fromCenterHalf(m->middle, 0.5f * kRainBox);
    p.mode = ParticleRenderMode::Billboard;
    renderer.drawParticles(m->rings, p);
    p.mode = ParticleRenderMode::Stretched;
    p.stretch = 0.032f;
    renderer.drawParticles(m->drops, p);
    if (m->veils.empty()) return;
    p.stretch = 1.9f;
    p.softness = 6.0f;
    p.bounds = AABB::fromCenterHalf(m->eye, vec3(95.0f, 60.0f, 95.0f));
    renderer.drawParticles(m->veils, p);
}

void Weather::clear() {
    if (!m) return;
    for (Impl::Roof& r : m->roofs) r.cell = glm::ivec2(INT32_MIN);
    for (Impl::Splash& s : m->splashes) s = {};
    m->drops.clear();
    m->rings.clear();
    m->veils.clear();
}

} // namespace wl
