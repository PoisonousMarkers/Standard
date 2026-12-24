#include "Effects.h"
#include "Machine.h"
#include "Gantry.h"
#include "SiteFile.h"
#include "SiteMesh.h"
#include "ThreatFx.h"
#include <algorithm>

namespace wl {

namespace {

// --- Colours ----------------------------------------------------------------------------------
// Light is near white; amber is only for a weak point that was hit and cold white for what machines fire.
const vec3 kAmberGlow = color::hex(0xffa326), kColdGlow = color::hex(0xcfe2ff), kFlash = color::hex(0xffd9a0); // of tracers
vec4 tint(unsigned rgb, float alpha = 1.0f) { return vec4(color::toLinear(color::hex(rgb)), alpha); }
const vec4 kWhiteHot = tint(0xfff4e4), kWhite = tint(0xffffff), kCold = tint(0xcfe2ff), kAmber = tint(0xffa01c);
const vec4 kSearing = tint(0xff9a78); // of a Gantry's beam: hot, on the red side
const vec3 kMuzzleLight = color::hex(0xffe8cc), kBlastLight = color::hex(0xffdcb4), kFireLight = color::hex(0xffa660), kWhiteLight = color::hex(0xfff3e2);
// What is thrown up is as pale or dark as what it comes off; the scene lights it.
const vec4 kConcrete = tint(0xb9b8b3), kDampConcrete = tint(0x6f6d68), kConcreteChip = tint(0xc2bfb6), kSilt = tint(0x5d5344), kMud = tint(0x4a4136), kShellChip = tint(0xe4e1d6);
const vec4 kRust = tint(0x5a4030), kSplinter = tint(0x9a8262), kWoodDust = tint(0x7d6e5a);
const vec4 kPaleSmoke = tint(0xb4b5b6), kGreySmoke = tint(0x7f8082), kDarkSmoke = tint(0x3a3a3c), kFoam = tint(0xd6dcdc), kBrass = tint(0xb8ae96);

quat forwardTo(const vec3& direction) {
    return math::fromYawPitch(std::atan2(-direction.x, -direction.z), std::asin(math::clamp(direction.y, -1.0f, 1.0f)));
}

// --- What flies about -------------------------------------------------------------------------
// One emitter for each kind, wherever it flies: a kind is one draw, or up to four when things far apart have to sort
// with what is between them (ParticleEmitter::splitDepth).
enum Kind { kSparks, kChips, kSplinters, kJets, kDust, kSmoke, kBlast, kThrow, kCrown, kColumn, kDrops, kRings, kFlashes, kTongues, kCases, kKindCount };
// The most of each that are alive at full detail, 1190 in all; RocketView has 280 more. The oldest make room.
constexpr std::array<int, kKindCount> kMost{260, 150, 40, 50, 170, 260, 8, 28, 30, 6, 100, 30, 28, 10, 20};
const vec3 kWind(0.55f, 0.0f, 0.22f); // m/s, as RobotMotes has it for the smoke of wrecks

// Smoke, dust, mud and water were simulated (tools/fx_sim.cpp, tools/fx_gas.py): their sheets hold light and heat and
// the game lights them, so a tint is the colour of the stuff itself. The others are versions of one picture.
void gas(ParticleEmitter& e, const char* file, int rows) {
    e.texture = file;
    e.gas = true;
    e.flipbookColumns = 8;
    e.flipbookRows = rows;
    e.blendFrames = true;
    e.mirror = true;
}
// A whole event in one picture, seen from the side. It stands on its ground line, `low` of its height up, and points
// along its own very slow way: up from the ground, or out of a wall.
void event(ParticleEmitter& e, const char* file, int rows, float low) {
    gas(e, file, rows);
    e.renderMode = ParticleRenderMode::Stretched;
    e.stretch = 0.0f;
    e.pivot = {0.0f, -1.0f + 2.0f * low};
    e.shape = EmitterShape::Point;
    e.angle = 0.0f;
    e.speed = {0.004f, 0.004f};
    e.rotation = {0.0f, 0.0f};
}
void versions(ParticleEmitter& e, const char* file, int across) {
    e.texture = file;
    e.flipbookColumns = e.flipbookRows = across;
    e.randomFrame = true;
}
ColorGradient fades(float alpha, float in, float hold, float last = 0.0f) { // white: the spray says which colour
    return ColorGradient{{0.0f, vec4(1.0f, 1.0f, 1.0f, in > 0.0f ? 0.0f : alpha)}, {in, vec4(1.0f, 1.0f, 1.0f, alpha)}, {hold, vec4(1.0f, 1.0f, 1.0f, 0.75f * alpha)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, last)}};
}

// Full for the first frame, a third for the second.
const ColorGradient kPops{{0.0f, vec4(1.0f)}, {0.35f, vec4(1.0f)}, {0.55f, vec4(1.0f, 1.0f, 1.0f, 0.28f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.0f)}};
constexpr float kBlastSeconds = 3.0f, kThrowSeconds = 1.4f, kCrownSeconds = 0.70f, kColumnSeconds = 2.4f; // as long as they were simulated
ParticleEmitter makeKind(Kind kind) {
    ParticleEmitter e;
    e.autoPlay = e.looping = false; // emit() only
    e.rate = 0.0f;
    e.recycle = true;
    e.blend = ParticleBlend::Alpha;
    e.lit = 1.0f;
    e.softness = 0.0f;
    e.splitDepth = 4.0f;
    e.maxParticles = kMost[static_cast<size_t>(kind)];
    switch (kind) {
    case kSparks: // streaks that fall and bounce
        versions(e, "fx/fx_sparks.png", 2);
        e.blend = ParticleBlend::Additive;
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 0.030f;
        e.shape = EmitterShape::Point;
        e.angle = 65.0f;
        e.lifetime = {0.14f, 0.55f};
        e.speed = {2.5f, 11.0f};
        e.gravity = 1.0f;
        e.drag = 1.6f;
        e.size = {0.011f, 0.028f};
        e.sizeOverLife = FloatCurve{{0.0f, 1.0f}, {1.0f, 0.4f}};
        e.rotation = {0.0f, 0.0f};
        e.lit = 0.0f;
        e.intensity = 7.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.5f, vec4(0.80f, 0.76f, 0.72f, 1.0f)}, {1.0f, vec4(0.45f, 0.40f, 0.36f, 0.0f)}};
        e.collision = ParticleCollision::Ground;
        e.bounce = 0.35f;
        e.friction = 0.3f;
        break;
    case kChips: // bits of wall, shell and mud
        versions(e, "fx/fx_chips.png", 2);
        e.intensity = 1.0f / 0.5f;
        e.shape = EmitterShape::Point;
        e.angle = 50.0f;
        e.lifetime = {0.5f, 1.2f};
        e.speed = {1.5f, 4.5f};
        e.gravity = 1.0f;
        e.drag = 0.2f;
        e.size = {0.018f, 0.055f};
        e.angularVelocity = {-700.0f, 700.0f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.8f, vec4(1.0f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.0f)}};
        e.collision = ParticleCollision::Ground;
        e.bounce = 0.25f;
        e.friction = 0.5f;
        break;
    case kSplinters: // long and thin, drawn out along their way
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 0.012f;
        e.shape = EmitterShape::Point;
        e.angle = 40.0f;
        e.lifetime = {0.4f, 0.9f};
        e.speed = {1.5f, 6.0f};
        e.gravity = 1.0f;
        e.drag = 1.4f;
        e.size = {0.010f, 0.022f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.8f, vec4(1.0f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.0f)}};
        e.collision = ParticleCollision::Ground;
        e.bounce = 0.2f;
        e.friction = 0.6f;
        break;
    case kJets: // dust shot out along the normal, drawn out along its way
        gas(e, "fx/fx_gas_dust.png", 4);
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 0.10f;
        e.shape = EmitterShape::Point;
        e.angle = 14.0f;
        e.lifetime = {0.22f, 0.45f};
        e.speed = {2.0f, 6.0f};
        e.gravity = 0.15f;
        e.drag = 6.0f;
        e.size = {0.16f, 0.32f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.5f}, {1.0f, 1.6f}};
        e.colorOverLife = fades(0.9f, 0.0f, 0.4f);
        e.softness = 0.05f;
        break;
    case kDust: // hangs about for a second
        gas(e, "fx/fx_gas_dust.png", 4);
        e.wind = 0.5f * kWind;
        e.shape = EmitterShape::Cone;
        e.radius = 0.05f;
        e.angle = 45.0f;
        e.lifetime = {0.9f, 1.8f};
        e.speed = {0.2f, 0.9f};
        e.gravity = -0.004f;
        e.drag = 2.5f;
        e.size = {0.6f, 1.1f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.55f}, {0.25f, 1.1f}, {1.0f, 2.2f}};
        e.angularVelocity = {-22.0f, 22.0f};
        e.colorOverLife = fades(0.80f, 0.05f, 0.35f);
        e.softness = 0.35f;
        break;
    case kSmoke:
        gas(e, "fx/fx_gas_smoke.png", 8);
        e.wind = kWind;
        e.shape = EmitterShape::Cone;
        e.radius = 0.08f;
        e.angle = 30.0f;
        e.lifetime = {1.8f, 3.4f};
        e.speed = {0.3f, 0.9f};
        e.gravity = -0.015f;
        e.drag = 0.8f;
        e.size = {1.0f, 1.7f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.5f}, {0.3f, 1.0f}, {1.0f, 2.2f}};
        e.angularVelocity = {-14.0f, 14.0f};
        e.colorOverLife = fades(0.95f, 0.08f, 0.4f);
        e.softness = 0.5f;
        break;
    case kBlast: // fire that is torn at once and dark after a sixth of a second, and the cloud it leaves
        event(e, "fx/fx_gas_blast.png", 6, 0.08f);
        e.flipbookEase = 0.5f; // the simulation has most of its pictures early
        e.lifetime = {kBlastSeconds, kBlastSeconds};
        e.size = {1.0f, 1.0f};
        e.glow = 34.0f;
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.18f, vec4(1.0f)}, {0.5f, vec4(1.0f, 1.0f, 1.0f, 0.62f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.0f)}};
        e.softness = 0.35f;
        break;
    case kThrow: // what is torn out of the ground and falls back
        event(e, "fx/fx_gas_mud.png", 4, 0.10f);
        e.flipbookEase = 0.8f;
        e.lifetime = {kThrowSeconds, kThrowSeconds};
        e.size = {0.9f, 1.1f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.7f, vec4(1.0f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.5f)}};
        e.softness = 0.02f;
        break;
    case kCrown: // something falls into water, or steps into it
        event(e, "fx/fx_gas_crown.png", 4, 0.10f);
        e.flipbookEase = 0.8f;
        e.lifetime = {kCrownSeconds, kCrownSeconds};
        e.size = {0.85f, 1.15f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.6f, vec4(1.0f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.4f)}};
        break;
    case kColumn: // a charge in water
        event(e, "fx/fx_gas_column.png", 4, 0.10f);
        e.flipbookEase = 0.8f;
        e.lifetime = {kColumnSeconds, kColumnSeconds};
        e.size = {0.95f, 1.05f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.6f, vec4(1.0f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.4f)}};
        e.softness = 0.10f;
        break;
    case kDrops: // single drops, drawn out as they fall
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 0.016f;
        e.shape = EmitterShape::Point;
        e.angle = 38.0f;
        e.lifetime = {0.35f, 0.75f};
        e.speed = {0.9f, 3.0f};
        e.gravity = 1.0f;
        e.drag = 0.5f;
        e.size = {0.010f, 0.030f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f, 1.0f, 1.0f, 0.75f)}, {0.7f, vec4(1.0f, 1.0f, 1.0f, 0.6f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.0f)}};
        break;
    case kRings: // spreads on the water, broken and never the same
        versions(e, "fx/fx_rings.png", 2);
        e.renderMode = ParticleRenderMode::Level;
        e.shape = EmitterShape::Point;
        e.speed = {0.0f, 0.0f};
        e.lifetime = {0.9f, 1.4f};
        e.size = {0.9f, 1.1f};
        e.sizeOverLife = FloatCurve{{0.0f, 0.15f}, {0.3f, 0.65f}, {1.0f, 1.3f}};
        e.colorOverLife = fades(0.38f, 0.1f, 0.4f);
        break;
    case kFlashes: // faces you: one full picture of sixty, then an ember of it
        versions(e, "fx/fx_flashes.png", 4);
        e.blend = ParticleBlend::Additive;
        e.shape = EmitterShape::Point;
        e.speed = {0.0f, 0.0f};
        e.lifetime = {0.030f, 0.030f};
        e.size = {0.74f, 1.26f};
        e.lit = 0.0f;
        e.intensity = 5.5f;
        e.colorOverLife = kPops;
        break;
    case kTongues: // the flash along the barrel. It hardly moves: its speed is what makes it long
        versions(e, "fx/fx_tongues.png", 2);
        e.blend = ParticleBlend::Additive;
        e.renderMode = ParticleRenderMode::Stretched;
        e.stretch = 1.0f;
        e.pivot = {0.0f, -0.94f};
        e.shape = EmitterShape::Point;
        e.angle = 0.0f;
        e.speed = {0.60f, 1.15f};
        e.lifetime = {0.030f, 0.030f};
        e.size = {0.75f, 1.15f};
        e.rotation = {0.0f, 0.0f};
        e.mirror = true;
        e.lit = 0.0f;
        e.intensity = 5.0f;
        e.colorOverLife = kPops;
        break;
    case kCases:
        e.texture = "fx/fx_case.png";
        e.shape = EmitterShape::Point;
        e.angle = 12.0f;
        e.speed = {1.7f, 2.6f};
        e.gravity = 1.0f;
        e.lifetime = {1.1f, 1.6f};
        e.size = {0.034f, 0.04f};
        e.angularVelocity = {-1500.0f, 1500.0f};
        e.colorOverLife = ColorGradient{{0.0f, vec4(1.0f)}, {0.85f, vec4(1.0f)}, {1.0f, vec4(1.0f, 1.0f, 1.0f, 0.0f)}};
        e.collision = ParticleCollision::Ground;
        e.bounce = 0.35f;
        e.friction = 0.5f;
        break;
    default: break;
    }
    return e;
}

// Rows of fx_flashes.png, four versions in each.
enum Flash { kStar = 0, kRagged = 4, kSmall = 8, kBurst = 12 };
struct GunFlash {
    Flash picture;
    float across, along, wide; // m: seen from the front; the one along the barrel, long and thick
    float light, smoke;        // smoke: the size of its puff, m
    int puffs;
    float heat;                // of a dozen shots or so that make the barrel smoke
    float slot, brass;         // m from the muzzle back to where the case comes out; its size, a rifle's is 1
    bool shot = false;         // pale cases, and many small hits
};
// In the order of WeaponId.
constexpr std::array<GunFlash, kWeaponCount> kGunFlashes{{
    {kStar, 0.60f, 0.46f, 0.16f, 12.0f, 0.22f, 1, 0.09f, 0.45f, 1.0f},          // Halyard
    {kRagged, 0.90f, 0.55f, 0.28f, 20.0f, 0.36f, 5, 0.35f, 0.45f, 1.6f, true},  // Scupper
    {kSmall, 0.42f, 0.24f, 0.11f, 7.0f, 0.15f, 1, 0.09f, 0.14f, 0.7f},          // Bodkin
    {kStar, 0.54f, 0.38f, 0.15f, 11.0f, 0.20f, 1, 0.08f, 0.36f, 0.9f},          // Gaff
    {kSmall, 0.36f, 0.20f, 0.10f, 6.0f, 0.13f, 1, 0.05f, 0.22f, 0.7f},          // Sprat
    {kRagged, 0.62f, 0.34f, 0.17f, 14.0f, 0.24f, 2, 0.20f, 0.18f, 1.1f},        // Fid
    {kStar, 0.80f, 0.70f, 0.19f, 17.0f, 0.30f, 3, 0.30f, 0.62f, 1.4f},          // Longshore
    {kRagged, 0.82f, 0.50f, 0.26f, 18.0f, 0.32f, 3, 0.22f, 0.45f, 1.6f, true},  // Windlass
    {kStar, 0.66f, 0.50f, 0.18f, 14.0f, 0.22f, 1, 0.06f, 0.48f, 1.1f},          // Donkey
    {kStar, 0.70f, 0.58f, 0.17f, 15.0f, 0.26f, 2, 0.16f, 0.52f, 1.2f},          // Keelson
    {kRagged, 1.05f, 0.62f, 0.34f, 26.0f, 0.46f, 7, 0.45f, 0.42f, 2.2f, true},  // Bollard
    {kSmall, 0.10f, 0.05f, 0.05f, 0.8f, 0.14f, 1, 0.05f, 0.30f, 0.7f},          // Kedge: its tube swallows it
}};
const GunFlash& flashOf(int gun) { return kGunFlashes[static_cast<size_t>(std::clamp<int>(gun, 0, kWeaponCount - 1))]; }
constexpr float kAimedFlash = 0.45f;       // down the sight a flash is this much smaller: it must not cover the target
constexpr float kLightReach = 9.0f;       // m that a flash lights up; a blast three times as far
constexpr float kFarSmoke = 75.0f;        // m from the player: nothing goes on further off than this
constexpr float kWaterJump = 0.012f;      // rings lie this far above the water

float height(RobotKind k) { // where it smokes, over where it stands
    switch (k) {
    case RobotKind::Drover: return 1.0f;
    case RobotKind::Picker: return 0.4f;
    case RobotKind::Bulwark: return 1.5f;
    case RobotKind::Locker: return 1.7f;
    default: return 0.0f;
    }
}
bool machine(RobotKind k) { return k == RobotKind::Drover || k == RobotKind::Lark || k == RobotKind::Picker || k == RobotKind::Bulwark || k == RobotKind::Locker || Automaton::is(k); }

// What a thing that stands about is made of, by what its model is called. The rest is concrete.
Ground madeOf(const std::string& model) {
    static constexpr const char* kStone[] = {"slab", "sinker", "wave_breaker", "cairn", "barrier", "landmark"};
    static constexpr const char* kWood[] = {"skiff", "post_a", "post_b", "wreck_ribs", "wreck_keel", "wreck_bow", "stakes", "splice_bench", "test_desk", "workbench", "pots", "shores", "tide_board"};
    static constexpr const char* kSoft[] = {"net_heap", "tyres", "waders", "oilskins", "meal", "cable"};
    const auto named = [&](const auto& names) { return std::any_of(std::begin(names), std::end(names), [&](const char* n) { return model.find(n) != std::string::npos; }); };
    if (named(kStone) || named(kSoft)) return Ground::Concrete;
    return named(kWood) ? Ground::Wood : Ground::Steel;
}

// Thin at the tail and thickest just behind the head, along Z with the head in front: 1 m long and wide.
MeshData tracerMesh() {
    MeshData m;
    constexpr int kSides = 6;
    constexpr std::array<vec2, 4> kRings{{{-0.5f, 0.0f}, {-0.42f, 0.5f}, {-0.1f, 0.34f}, {0.5f, 0.0f}}}; // z, half as wide
    for (const vec2& r : kRings)
        for (int i = 0; i < kSides; ++i) {
            const float a = math::kTau * static_cast<float>(i) / kSides;
            const vec3 out(std::cos(a), std::sin(a), 0.0f);
            m.vertices.push_back({out * r.y + vec3(0, 0, r.x), out, {0, 0}});
        }
    for (u32 k = 0; k + 1 < kRings.size(); ++k)
        for (u32 i = 0; i < kSides; ++i) {
            const u32 a = k * kSides + i, b = k * kSides + (i + 1) % kSides, c = a + kSides, d = b + kSides;
            for (const u32 v : {a, b, d, a, d, c}) m.indices.push_back(v);
        }
    return m;
}

} // namespace

MeshData ringMesh(int sides, float inside) {
    MeshData m;
    for (int i = 0; i <= sides; ++i) {
        const float a = math::kTau * static_cast<float>(i) / static_cast<float>(sides);
        const vec3 d(std::cos(a), 0.0f, std::sin(a));
        m.vertices.push_back({d * inside, math::kUp, {0, 0}});
        m.vertices.push_back({d, math::kUp, {1, 0}});
    }
    for (u32 i = 0; i < static_cast<u32>(sides); ++i)
        for (const u32 k : {0u, 1u, 3u, 0u, 3u, 2u, 0u, 3u, 1u, 0u, 2u, 3u}) m.indices.push_back(i * 2 + k);
    return m;
}

struct Effects::Impl {
    struct Light {
        Entity entity = kNullEntity;
        float left = 0.0f, length = 0.05f, power = 0.0f;
    };
    World* world = nullptr;
    std::array<Entity, kKindCount> kinds{};
    std::array<Light, 5> lights;
    std::vector<Entity> tracers, lines;
    struct Landing { Entity ring = kNullEntity, closing = kNullEntity, shell = kNullEntity; };
    std::vector<Landing> landings;
    Entity beam = kNullEntity;
    float beamLeft = 0.0f;
    size_t nextLight = 0;
    float detail = 1.0f;
    u32 seed = 7;

    // What follow() saw last, for the bursts of the next frame.
    PhysicsWorld* physics = nullptr;
    std::vector<std::pair<vec3, Ground>> things; // where each that stands about has its origin
    const Sim* sim = nullptr;
    FluidSystem* sea = nullptr; // whose surface dents
    float water = -1.0e9f, aim = 0.0f; // where the player is
    // Going on.
    vec3 muzzle{0.0f}, eye{0.0f};
    float heat = 0.0f, sinceShot = 10.0f; // of the gun: 1 after a dozen shots
    Marks* marks = nullptr;
    float seared = 0.0f; // s the beam has been burning
    float walked = 0.0f, wet = 0.0f;      // m waded since the last ring; s it goes on dripping

    // Real rings: the surface dents here, and the waves run out from it. `dent`: metres.
    void dent(const vec3& at, float deep, float wide) {
        if (sea) sea->splash(at, deep, wide);
    }
    // What was thrown up falls back in the middle, twice, each time less: that is where the rings behind the first come from.
    struct Dent {
        vec3 at;
        float in, deep, wide; // s from now
    };
    std::vector<Dent> dents;
    struct Mist {
        vec3 at;
        float in, size; // s from now
    };
    std::vector<Mist> mists;
    void plunge(const vec3& at, float deep, float wide) {
        dent(at, deep, wide);
        const float beat = 0.22f + 0.32f * std::sqrt(wide);
        dents.push_back({at, beat, -0.6f * deep, 0.7f * wide});
        dents.push_back({at, 1.7f * beat, 0.5f * deep, 0.6f * wide});
        dents.push_back({at, 2.5f * beat, -0.25f * deep, 0.55f * wide});
        for (int i = static_cast<int>(3.0f + 9.0f * wide); i > 0; --i) { // and the drops, all round it
            const float w = random(0.0f, math::kTau), out = wide * random(0.8f, 2.6f);
            dents.push_back({at + vec3(std::sin(w) * out, 0.0f, std::cos(w) * out), random(0.6f, 2.2f) * beat, random(0.10f, 0.22f) * deep, 0.12f});
        }
    }
    void fallBack(float dt) {
        for (Dent& d : dents)
            if ((d.in -= dt) <= 0.0f) dent(d.at, d.deep, d.wide);
        std::erase_if(dents, [](const Dent& d) { return d.in <= 0.0f; });
        for (Mist& m : mists) { // off the column where it breaks up: the wind takes it along
            if ((m.in -= dt) > 0.0f) continue;
            ParticleSpray mist = from(m.at + vec3(0, 0.6f * m.size, 0), math::kUp, vec4(vec3(kFoam), 0.16f), 1.0f + 1.8f * m.size);
            mist.to = m.at + vec3(0, 3.4f * m.size, 0);
            mist.radius = 8.0f * m.size;
            mist.life = 1.6f;
            spray(kDust, 4 + static_cast<int>(5.0f * m.size), mist);
        }
        std::erase_if(mists, [](const Mist& m) { return m.in <= 0.0f; });
    }

    float random() { // 0..1
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    }
    float random(float lo, float hi) { return lo + (hi - lo) * random(); }
    // How many to make now of what comes `rate` times a second.
    int due(float rate, float dt) {
        const float n = rate * detail * dt;
        return static_cast<int>(n) + (random() < n - std::floor(n) ? 1 : 0);
    }

    Entity thing(const MeshRef& mesh, const Material& look) {
        const Entity e = world->create(Transform{});
        world->add<NoInterpolation>(e);
        if (mesh) world->add<MeshRenderer>(e, mesh, look).visible = false;
        return e;
    }
    void show(Entity e, bool on) {
        if (auto* mr = world->tryGet<MeshRenderer>(e)) mr->visible = on;
    }

    // `count` at full detail; there is always at least one.
    void spray(Kind kind, int count, ParticleSpray s) {
        s.count = std::max(static_cast<int>(std::lround(static_cast<float>(count) * detail)), 1);
        emit(kind, s);
    }
    void emit(Kind kind, const ParticleSpray& s) { world->get<ParticleEmitter>(kinds[kind]).emit(s); }
    static ParticleSpray from(const vec3& at, const vec3& up, const vec4& tint = vec4(1.0f), float size = 1.0f) {
        ParticleSpray s;
        s.from = s.to = at;
        s.up = up;
        s.tint = tint;
        s.size = size;
        return s;
    }
    // Drawn in this same frame, not in the next: a flash lasts for two.
    void now() {
        for (const Entity e : kinds)
            if (auto& p = world->get<ParticleEmitter>(e); p.pending()) p.update(mat4(1.0f), 0.0f);
    }

    void light(const vec3& at, float power, const vec3& colour, float seconds, float reach = kLightReach) {
        Light& f = lights[nextLight];
        nextLight = (nextLight + 1) % lights.size();
        f.left = f.length = seconds;
        f.power = power;
        world->setTransformImmediate(f.entity, Transform{at});
        auto& l = world->get<PointLightComponent>(f.entity);
        l.color = colour;
        l.intensity = power;
        l.radius = reach;
        l.enabled = true;
    }
    void flash(const vec3& at, Flash picture, float across, const vec4& tint, float life = 1.0f) {
        ParticleSpray s = from(at, math::kUp, tint, across);
        s.life = life;
        s.firstFrame = picture;
        s.frames = 4;
        emit(kFlashes, s);
    }

    float groundUnder(const vec3& at) const { // for what falls and bounces
        if (!physics) return at.y - 1.5f;
        const RayHit hit = physics->raycast(Ray{at + vec3(0, 0.05f, 0), -math::kUp}, 8.0f, kLayerWorld);
        return hit ? hit.point.y + 0.01f : at.y - 8.0f;
    }
    Ground groundAt(const vec3& at, const vec3& n) const {
        return sim && (n.y > 0.7f || sim->field()) ? wl::groundAt(*sim, at) : Ground::Concrete;
    }
    // What a bullet went into: the ground, or the smallest thing that is drawn round that place.
    Ground hitGround(const vec3& at, const vec3& n) const {
        const Ground ground = groundAt(at, n);
        if (ground == Ground::Silt) return ground;
        const Field* field = sim ? sim->field() : nullptr;
        if (field && field->steel && field->steel(at)) return Ground::Steel;
        if (things.empty()) return ground;
        float least = 1.0e9f;
        Entity found = kNullEntity;
        for (auto [e, t, mr] : world->view<Transform, MeshRenderer>().each()) {
            if (!mr.visible || !mr.mesh) continue;
            const AABB& box = mr.mesh->bounds();
            const vec3 in = glm::inverse(t.rotation) * (at - t.position) / t.scale, room(0.08f);
            if (glm::any(glm::lessThan(in, box.min - room)) || glm::any(glm::greaterThan(in, box.max + room))) continue;
            if (const float size = glm::length(box.max - box.min); size < least) least = size, found = e;
        }
        if (found == kNullEntity) return ground;
        const vec3 origin = world->get<Transform>(found).position;
        for (const auto& [where, of] : things)
            if (glm::length(where - origin) < 0.02f) return of;
        const auto* name = world->tryGet<Name>(found);
        const std::string of = name ? SiteMesh::materialOf(name->value) : std::string();
        return of == "hull" || of == "wreck" || of == "frame" || of == "steel" ? Ground::Steel : ground;
    }
    // What is stirred up from the floor: silt, or the dust of concrete. Out on the Flats the sea has only
    // just left, so that dust is dark and there is less of it.
    vec4 floorDust(const vec3& at, float alpha) const {
        if (groundAt(at, math::kUp) == Ground::Silt) return vec4(vec3(kSilt), alpha);
        return sim && sim->field() ? vec4(vec3(kDampConcrete), 0.55f * alpha) : vec4(vec3(kConcrete), alpha);
    }

    void shot(const vec3& at, const vec3& way, int gun) {
        const GunFlash& g = flashOf(gun);
        const float size = math::lerp(1.0f, kAimedFlash, aim);
        const Flash picture = g.picture == kStar && random() < 0.7f ? kRagged : g.picture; // a star now and then
        flash(at + way * 0.045f, picture, 0.8f * g.across * size, kWhiteHot);
        ParticleSpray t = from(at - way * 0.01f, way, kWhiteHot, g.wide * size);
        t.speed = g.along; // see kTongues
        emit(kTongues, t);
        light(at + way * 0.30f + math::kUp * 0.32f, 0.30f * g.light, kMuzzleLight, 0.05f); // away from whoever holds it, and from its own smoke

        ParticleSpray puff = from(at + way * 0.05f, way, vec4(vec3(kPaleSmoke), 0.26f), g.smoke / 0.8f);
        puff.velocity = way * 1.6f;
        puff.life = 0.22f;
        puff.radius = 0.2f;
        spray(kSmoke, g.puffs, puff);

        const vec3 side = glm::cross(way, math::kUp), right = glm::length(side) > 1.0e-3f ? glm::normalize(side) : math::kRight;
        ParticleSpray c = from(at - way * g.slot + right * 0.03f, right + 0.55f * math::kUp - 0.25f * way, g.shot ? tint(0xb9b4aa) : kBrass, g.brass);
        c.ground = groundUnder(c.from);
        emit(kCases, c);
        heat = std::min(heat + g.heat, 1.3f);
        sinceShot = 0.0f;
    }

    // An event is seen from the side. When it comes straight at you there is no side: three of them lean out all round.
    void burst(Kind kind, ParticleSpray s) {
        const vec3 toEye = eye - s.from;
        const float reach = glm::length(toEye);
        if (reach < 0.1f || glm::dot(s.up, toEye) < 0.80f * reach) return emit(kind, s);
        const vec3 a = glm::normalize(std::abs(s.up.y) < 0.9f ? glm::cross(s.up, math::kUp) : glm::cross(s.up, math::kRight)), c = glm::cross(s.up, a), n = s.up;
        const float turn = random() * math::kTau, size = 0.62f * s.size;
        for (int i = 0; i < 3; ++i) {
            const float w = turn + math::kTau * (static_cast<float>(i) + random(-0.2f, 0.2f)) / 3.0f;
            s.up = glm::normalize(a * std::cos(w) + c * std::sin(w) + 0.35f * n);
            s.size = size * random(0.85f, 1.2f);
            emit(kind, s);
        }
    }

    // A bullet in a wall or in the ground. `share`: less for each of a shell's pellets.
    Ground struck(const vec3& at, const vec3& n, float share) {
        const Ground ground = hitGround(at, n);
        const auto some = [share](int count) { return std::max(static_cast<int>(std::lround(share * static_cast<float>(count))), 1); };
        // From afar a true one is a pixel or two, and you could not see where you shoot: it grows with the distance.
        const float far = math::saturate((glm::length(at - eye) - 8.0f) / 32.0f);
        const float size = (0.6f + 0.4f * share) * (1.0f + 1.3f * far);
        if (ground == Ground::Silt) { // wet: a dark spike that falls back, and no haze
            emit(kThrow, from(at - n * 0.02f, n, vec4(vec3(kMud), 1.0f), random(0.65f, 1.05f) * size));
            ParticleSpray clods = from(at + n * 0.03f, n, 0.8f * kMud, 0.75f);
            clods.speed = 0.75f;
            clods.ground = at.y;
            spray(kChips, some(5), clods);
        } else if (ground == Ground::Steel) { // a crack of sparks, flakes of rust and a breath of smoke
            flash(at + n * 0.02f, kSmall, 0.30f * size, kWhiteHot, 1.4f);
            sparks(at + n * 0.02f, n, some(14), kWhiteHot, 0.8f + 1.2f * far, 0.9f + 0.4f * far);
            ParticleSpray flakes = from(at + n * 0.03f, n, kRust, 0.55f);
            flakes.ground = groundUnder(at + n * 0.05f);
            spray(kChips, some(4), flakes);
            ParticleSpray d = from(at + n * 0.04f, n, vec4(0.8f * vec3(kGreySmoke), 0.30f), 0.32f * size);
            d.life = 0.7f;
            emit(kDust, d);
        } else if (ground == Ground::Wood) { // splinters, and a little brown dust along the way they fly
            ParticleSpray bits = from(at + n * 0.02f, n, kSplinter, 0.9f);
            bits.ground = groundUnder(at + n * 0.05f);
            spray(kSplinters, some(9), bits);
            spray(kJets, some(2), from(at + n * 0.01f, n, vec4(vec3(kWoodDust), 0.6f), 0.7f * size));
        } else {
            const vec3 dust = sim && sim->field() ? 1.25f * vec3(kDampConcrete) : vec3(kConcrete); // the sea has just left it
            // Grit that is torn out, darker than the haze behind it: one of the two shows on any wall.
            ParticleSpray grit = from(at - n * 0.02f, n, vec4(0.62f * dust, 1.0f), random(0.45f, 0.70f) * size);
            grit.life = 0.6f;
            burst(kThrow, grit);
            spray(kJets, some(3), from(at + n * 0.01f, n, vec4(1.25f * dust, 0.85f), 1.15f * size));
            if (share >= 1.0f) { // a stone in it, now and then, and the bullet's own jacket
                flash(at + n * 0.015f, kSmall, 0.12f * size, kWhiteHot);
                sparks(at + n * 0.02f, n, 3, kWhiteHot, 0.6f + far, 0.7f);
            }
            ParticleSpray chips = from(at + n * 0.03f, n, kConcreteChip, 0.8f);
            chips.ground = n.y > 0.7f ? at.y : groundUnder(at + n * 0.05f);
            spray(kChips, some(5), chips);
            ParticleSpray d = from(at + n * 0.08f, n, vec4(1.3f * dust, 0.50f), 0.75f * size);
            spray(kDust, some(2), d);
        }
        return ground;
    }

    void sparks(const vec3& at, const vec3& n, int count, const vec4& tint, float size = 1.0f, float speed = 1.0f) {
        ParticleSpray s = from(at, n, tint, size);
        s.speed = speed;
        s.ground = groundUnder(at);
        spray(kSparks, count, s);
    }

    // `size` 1: a shell, which hurts within 3 m. A white flash of two frames that lights up everything round it, fire
    // that is torn and dark within a sixth of a second, what it tears out of the ground, and smoke that the wind takes.
    void blast(const vec3& at, const vec3& n, float size, bool lasting, const vec4& of) {
        const vec3 middle = at + n * (0.45f * size);
        flash(middle, kBurst, 3.4f * size, kWhiteHot, 1.3f);
        light(at + n * (0.5f + 0.6f * size) + math::kUp * 0.3f, 30.0f + 130.0f * size, kBlastLight, 0.09f + 0.05f * size, kLightReach * (1.0f + 1.8f * size));
        light(at + n * (0.8f * size) + math::kUp * 0.5f, 9.0f + 34.0f * size, kFireLight, 0.34f + 0.20f * size, kLightReach * (1.0f + 1.4f * size)); // of the fire, which goes on after the flash
        sparks(at + n * (0.15f * size), n, 8 + static_cast<int>(26.0f * size), kWhiteHot, 1.1f + 0.5f * size, 1.1f + 1.0f * size);

        const bool floor = n.y > 0.7f, soft = floor && groundAt(at, n) == Ground::Silt;
        const vec3 dust(of), burnt = math::lerp(vec3(kDarkSmoke), 0.45f * dust, floor ? 0.45f : 0.2f);
        ParticleSpray fire = from(at - n * (0.05f * size), n, vec4(burnt, 1.0f), (lasting ? 7.8f : 6.0f) * size);
        fire.life = lasting ? 0.8f + 0.4f * size : 0.55f;
        burst(kBlast, fire);
        if (lasting && size > 0.6f) { // a second one beside it, or every blast would have the same outline
            const float w = random() * math::kTau;
            fire.from = fire.to = fire.from + vec3(std::sin(w), -0.15f, std::cos(w)) * (0.9f * size);
            fire.size *= 0.72f;
            emit(kBlast, fire);
        }
        // Dark spikes of wet silt; off concrete only grit, lower.
        ParticleSpray torn = from(at - n * 0.03f, n, vec4(soft ? 0.8f * vec3(kMud) : 0.5f * dust, 1.0f), (soft ? 7.4f : 4.8f) * size);
        torn.life = 0.75f + 0.45f * size;
        burst(kThrow, torn);
        if (soft && lasting) torn.size *= 0.7f, torn.from = torn.to = torn.from + vec3(0.5f, 0.0f, 0.35f) * size, emit(kThrow, torn);
        ParticleSpray clods = from(at + n * 0.1f, n, vec4((soft ? 0.7f * vec3(kMud) : 0.8f * dust), 1.0f), (soft ? 1.3f : 0.9f) + 1.1f * size);
        clods.speed = 1.1f + 1.4f * size;
        clods.life = 1.0f + 0.7f * size;
        clods.ground = floor ? at.y : groundUnder(at + n * 0.1f);
        spray(kChips, 8 + static_cast<int>(26.0f * size), clods);

        // Along the ground, or the wall, on every side: fast, low, and soon stopped by the air.
        const vec3 a = glm::normalize(std::abs(n.y) < 0.9f ? glm::cross(n, math::kUp) : glm::cross(n, math::kRight)), b = glm::cross(n, a);
        const int ways = std::max(static_cast<int>(std::lround((4.0f + 9.0f * size) * detail)), 4);
        const float turn = random() * math::kTau;
        for (int i = 0; i < ways; ++i) {
            const float w = turn + math::kTau * (static_cast<float>(i) + random(-0.35f, 0.35f)) / static_cast<float>(ways);
            const vec3 out = a * std::cos(w) + b * std::sin(w);
            ParticleSpray d = from(at + n * (0.10f * size + 0.05f) + out * (0.6f * size), n, vec4((soft ? 0.8f : 0.95f) * dust, soft ? 0.45f : 0.75f), (0.7f + 1.2f * size) * random(0.75f, 1.2f));
            d.velocity = out * (random(5.0f, 9.5f) * (0.35f + 0.65f * size));
            d.speed = 0.3f;
            d.life = 0.8f + 0.8f * size;
            emit(kDust, d);
        }
        // What is left when the fire has gone out: it climbs, leans with the wind and thins.
        // The upper it starts the faster it goes, so it is drawn out into a leaning stem and never lifts off as a ball.
        const int puffs = std::max(static_cast<int>(std::lround((lasting ? 4.0f + 10.0f * size : 2.0f) * detail)), 1);
        for (int i = 0; i < puffs; ++i) {
            const float h = (static_cast<float>(i) + random()) / static_cast<float>(puffs), w = random() * math::kTau;
            const vec3 side = vec3(std::sin(w), 0.0f, std::cos(w)) * ((0.75f - 0.45f * h) * size * random());
            ParticleSpray smoke = from(at + n * (0.45f * size) + side + math::kUp * (1.9f * h * size), n, vec4(math::lerp(1.35f * burnt + 0.10f * dust, burnt, h), (lasting ? 0.80f : 0.55f) * random(0.7f, 1.0f)), (0.5f + 1.25f * size) * random(0.75f, 1.2f));
            smoke.velocity = (0.3f * n + math::kUp * (0.15f + 2.0f * h * h) + 0.5f * side) * size;
            smoke.speed = 0.5f;
            smoke.life = (lasting ? 1.0f + 0.7f * size : 0.7f) * random(0.75f, 1.1f);
            emit(kSmoke, smoke);
        }
    }

    // The same in water: hardly any fire, a white column that stands for a moment and comes down as spray.
    void waterBlast(const vec3& at, float size) {
        flash(at + vec3(0, 0.25f * size, 0), kBurst, 1.3f * size, 0.6f * kWhiteHot, 1.0f);
        light(at + vec3(0, 0.6f, 0), 8.0f + 18.0f * size, kBlastLight, 0.07f, kLightReach * (1.0f + 0.5f * size));
        emit(kColumn, from(at, math::kUp, kFoam, 5.6f * size));
        for (int i = 0; i < 3; ++i) { // the skirt, on every side
            const float w = math::kTau * (static_cast<float>(i) + random()) / 3.0f;
            ParticleSpray c = from(at + vec3(std::sin(w), 0.0f, std::cos(w)) * (0.8f * size), math::kUp, kFoam, random(2.2f, 3.2f) * size);
            c.life = 1.0f + 0.6f * size;
            emit(kCrown, c);
        }
        ParticleSpray drops = from(at + vec3(0, 0.3f * size, 0), math::kUp, kFoam, 1.2f + 0.8f * size);
        drops.speed = 1.4f + 1.6f * size;
        drops.life = 1.4f + 0.6f * size;
        spray(kDrops, 14 + static_cast<int>(26.0f * size), drops);
        mists.push_back({at, 0.55f, size});
        if (sea) sea->froth(at, 2.4f * size, 5.0f + 5.0f * size);
        emit(kRings, from(at + vec3(0, kWaterJump, 0), math::kUp, kFoam, 4.0f * size));
        plunge(at, 0.16f + 0.14f * size, 0.6f + 0.7f * size);
    }
    // Is there water over the ground where it burst?
    bool inWater(const vec3& at, vec3& surface) const {
        const float sea = sim ? sim->waterAt(at) : -1.0e9f;
        surface = vec3(at.x, sea, at.z);
        return sea > at.y + 0.12f && sea < at.y + 4.0f;
    }

    void splash(const vec3& at, float s) {
        emit(kCrown, from(at, math::kUp, kFoam, 0.45f + 1.7f * s));
        if (s > 0.5f) emit(kCrown, from(at + vec3(0.12f, 0.0f, 0.08f), math::kUp, kFoam, 0.4f + 1.1f * s));
        ParticleSpray d = from(at + vec3(0, 0.05f, 0), math::kUp, kFoam, 0.7f + 0.5f * s);
        d.speed = 0.6f + 0.8f * s;
        spray(kDrops, 2 + static_cast<int>(12.0f * s), d);
        emit(kRings, from(at + vec3(0, kWaterJump, 0), math::kUp, vec4(vec3(kFoam), 0.35f + 0.5f * s), 0.7f + 1.6f * s));
        plunge(at, 0.02f + 0.16f * s, 0.20f + 0.45f * s);
        if (sea && s > 0.35f) sea->froth(at, 0.5f + 0.7f * s, 1.5f + 2.5f * s);
    }
    // Something heavy or fast on the ground: a low ring of dust, or of mud.
    void thump(const vec3& at, float size, int ways) {
        const bool soft = groundAt(at, math::kUp) == Ground::Silt;
        const float turn = random() * math::kTau;
        for (int i = 0; i < std::max(static_cast<int>(std::lround(static_cast<float>(ways) * detail)), 2); ++i) {
            const float w = turn + math::kTau * static_cast<float>(i) / static_cast<float>(ways);
            const vec3 out(std::sin(w), 0.0f, std::cos(w));
            ParticleSpray d = from(at + out * (0.25f * size) + vec3(0, 0.08f, 0), math::kUp, floorDust(at, 0.95f), size);
            d.velocity = out * (random(0.8f, 1.7f) * size);
            d.life = soft ? 0.5f : 0.9f;
            emit(kDust, d);
        }
        if (soft) {
            ParticleSpray clods = from(at + vec3(0, 0.05f, 0), math::kUp, kMud, 0.8f);
            clods.speed = 0.45f;
            clods.ground = at.y;
            spray(kChips, ways, clods);
        }
    }

    // A case onto wet sand: what lay under it goes out on all sides and up, and it is seen past the case.
    void loadFell(const vec3& at) {
        constexpr float kRound = 1.15f; // m from its middle to just outside it
        const float turn = random() * math::kTau;
        const auto ring = [&](int most, auto&& each) {
            const int ways = std::max(static_cast<int>(std::lround(static_cast<float>(most) * detail)), 4);
            for (int i = 0; i < ways; ++i) {
                const float w = turn + math::kTau * (static_cast<float>(i) + random(-0.3f, 0.3f)) / static_cast<float>(ways);
                each(at + vec3(std::sin(w), 0.0f, std::cos(w)) * kRound, vec3(std::sin(w), 0.0f, std::cos(w)));
            }
        };
        ring(6, [&](const vec3& on, const vec3& out) { // sheets of wet sand, as high as the case
            ParticleSpray mud = from(on, glm::normalize(0.35f * out + math::kUp), vec4(0.9f * vec3(kMud), 1.0f), random(3.2f, 5.0f));
            mud.life = random(0.65f, 0.85f);
            emit(kThrow, mud);
        });
        ring(7, [&](const vec3& on, const vec3&) { emit(kCrown, from(on, math::kUp, kFoam, random(2.8f, 4.4f))); });
        ring(9, [&](const vec3& on, const vec3& out) {
            const vec3 up = glm::normalize(0.8f * out + math::kUp);
            ParticleSpray d = from(on + vec3(0, 0.1f, 0), up, kFoam, random(1.6f, 2.4f));
            d.speed = random(1.5f, 2.2f);
            spray(kDrops, 5, d);
            ParticleSpray clods = from(on + vec3(0, 0.1f, 0), up, kMud, random(1.4f, 2.2f));
            clods.speed = random(0.9f, 1.4f);
            clods.ground = at.y;
            spray(kChips, 4, clods);
            ParticleSpray low = from(on + vec3(0, 0.2f, 0), math::kUp, vec4(vec3(kFoam), 0.30f), random(1.2f, 1.7f)); // fine spray along the ground
            low.velocity = out * random(2.5f, 4.5f);
            low.life = 0.9f;
            emit(kDust, low);
        });
        emit(kRings, from(at + vec3(0, kWaterJump, 0), math::kUp, vec4(vec3(kFoam), 0.8f), 4.0f));
    }

    // --- Going on ---
    void gun(float dt) {
        sinceShot += dt;
        heat = std::max(heat - (sinceShot < 0.3f ? 0.25f : 0.75f) * dt, 0.0f);
        // Once it has been fired for a while it smokes as soon as it rests.
        if (heat < 0.45f || sinceShot < 0.12f) return;
        ParticleSpray s = from(muzzle, math::kUp, vec4(vec3(kPaleSmoke), 0.30f), 0.13f);
        s.radius = 0.1f;
        s.speed = 0.6f;
        s.life = 0.55f;
        s.count = due(26.0f, dt);
        emit(kSmoke, s);
    }

    void body(const Sim& sim, float dt) {
        const PlayerMotor& motor = sim.motor();
        const vec3 feet = motor.feet();
        const float deep = water - feet.y, speed = motor.horizontalSpeed();
        if (deep > 0.03f && deep < 3.0f) {
            wet = std::min(wet + 2.0f * dt, deep > 0.25f ? 4.0f : 1.0f);
            const vec3 at(feet.x, water + kWaterJump, feet.z);
            walked += speed * dt;
            // The legs push the water up in front and leave a hollow behind: that makes the bow wave and the wake.
            const float push = math::saturate(speed / 5.0f);
            if (push > 0.05f) {
                const vec3 way = motor.velocity() / std::max(speed, 0.01f);
                dent(at + 0.28f * vec3(way.x, 0.0f, way.z), -0.42f * push * dt, 0.30f);
                dent(at - 0.22f * vec3(way.x, 0.0f, way.z), 0.42f * push * dt, 0.30f);
            }
            if (walked > 0.45f) { // the foam on it
                walked = 0.0f;
                const float s = push;
                dent(at + vec3(random(-0.14f, 0.14f), 0.0f, random(-0.14f, 0.14f)), 0.012f + 0.03f * s, 0.20f); // a leg goes in
                emit(kRings, from(at, math::kUp, vec4(vec3(kFoam), 0.2f + 0.45f * s), 0.8f + 1.1f * s));
                if (speed > 1.5f) {
                    const vec3 way = motor.velocity() / speed;
                    emit(kCrown, from(at + way * 0.25f + vec3(random(-0.15f, 0.15f), 0, random(-0.15f, 0.15f)), math::kUp, vec4(vec3(kFoam), 0.55f), 0.35f + 0.55f * s));
                }
            }
        } else if (wet > 0.0f) {
            wet -= dt;
            ParticleSpray d = from(feet + vec3(random(-0.2f, 0.2f), random(0.3f, 0.9f), random(-0.2f, 0.2f)), -math::kUp, vec4(vec3(kFoam), 0.9f), 0.8f);
            d.speed = 0.2f;
            d.life = 0.9f;
            d.count = due(9.0f * math::saturate(0.5f * wet), dt);
            emit(kDrops, d);
        }
        if (motor.state() == MoveState::Slide && deep < 0.03f) {
            const bool soft = groundAt(feet, math::kUp) == Ground::Silt;
            ParticleSpray d = from(feet + vec3(0, 0.07f, 0), math::kUp, floorDust(feet, 0.8f), 0.9f);
            d.velocity = 0.25f * motor.velocity();
            d.count = due(28.0f, dt);
            emit(kDust, d);
            ParticleSpray c = from(d.from, 0.5f * math::kUp - glm::normalize(motor.velocity() + vec3(0, 0, 1.0e-3f)), soft ? kMud : kConcreteChip, 0.6f);
            c.speed = 0.6f;
            c.ground = feet.y;
            c.count = due(soft ? 30.0f : 12.0f, dt);
            emit(kChips, c);
        }
    }

    void wheels(const Sim& sim, const Chassis& on, float share, float dt) {
        const float speed = std::abs(on.speed());
        if (speed < 0.7f || on.hull() == kNullEntity) return;
        const vec3 behind = vec3(world->worldMatrix(on.hull())[2]) * (on.speed() < 0.0f ? -1.0f : 1.0f);
        const vec3 back = glm::length(behind) > 1.0e-4f ? glm::normalize(behind) : math::kUp;
        for (const Chassis::Leg& leg : on.legs()) {
            if (leg.lost || leg.buckle > 0.5f || leg.hub == kNullEntity) continue;
            const mat4 hub = world->worldMatrix(leg.hub);
            const vec3 middle(hub[3]), under = middle - vec3(0, on.radius(), 0);
            const float sea = sim.waterAt(middle);
            if (sea > under.y + 0.04f) {
                if (sea > middle.y + 2.0f * on.radius()) continue; // far under
                const vec3 at(middle.x, sea + kWaterJump, middle.z);
                const float push = math::saturate(speed / 6.0f) * dt;
                dent(at - 0.8f * on.radius() * back, -0.5f * push, 0.8f * on.radius());
                dent(at + 0.8f * on.radius() * back, 0.5f * push, 0.8f * on.radius());
                if (due(1.6f * speed * share, dt) > 0) emit(kRings, from(at, math::kUp, vec4(vec3(kFoam), 0.8f), 1.2f + 2.0f * on.radius()));
                if (due(1.3f * speed * share, dt) > 0) emit(kCrown, from(at, math::kUp, vec4(vec3(kFoam), 0.8f), 0.45f + 1.1f * on.radius()));
                continue;
            }
            const bool soft = groundAt(under + vec3(0, 0.02f, 0), math::kUp) == Ground::Silt;
            const float big = 0.5f + 1.6f * on.radius();
            ParticleSpray d = from(under + back * (0.6f * on.radius()) + vec3(0, 0.08f, 0), math::kUp, floorDust(under + vec3(0, 0.02f, 0), soft ? 0.55f : 0.7f), big * (soft ? 0.8f : 1.1f));
            d.velocity = back * (0.18f * speed);
            d.count = due(1.7f * speed * share, dt);
            emit(kDust, d);
            if (soft && speed > 2.0f) { // it throws mud
                ParticleSpray c = from(d.from, back + 0.9f * math::kUp, kMud, 0.6f + on.radius());
                c.speed = 0.25f * speed;
                c.ground = under.y;
                c.count = due(3.0f * speed * share, dt);
                emit(kChips, c);
            }
        }
    }

    // Where the beam of a Gantry meets the ground: a restless glare, what boils off, and a burn that stays.
    void searing(const Sim& sim, float dt) {
        const Gantry* g = nullptr;
        for (const auto& r : sim.robots())
            if (r->gantry() && !r->dead() && r->gantry()->burns()) g = r->gantry();
        if (!g) {
            seared = 0.0f;
            return;
        }
        const vec3 at = g->beamEnd() + vec3(0, 0.06f, 0);
        const bool first = seared <= 0.0f;
        if (first || (seared < 0.35f && seared + dt >= 0.35f)) marks->scorch(at, math::kUp, first ? 3.4f : 5.6f);
        seared += dt;
        if (due(26.0f, dt) > 0) flash(at + vec3(random(-0.35f, 0.35f), random(0.1f, 0.5f), random(-0.35f, 0.35f)), random() < 0.5f ? kRagged : kBurst, random(1.1f, 2.6f), kSearing, random(1.0f, 2.2f));
        ParticleSpray s = from(at, math::kUp, kSearing, 1.5f);
        s.speed = 1.3f;
        s.ground = at.y;
        s.count = due(90.0f, dt);
        if (s.count > 0) emit(kSparks, s);
        ParticleSpray d = from(at, math::kUp, floorDust(at, 0.8f), 1.5f);
        d.radius = 14.0f;
        d.velocity = vec3(0, 0.8f, 0);
        d.count = due(14.0f, dt);
        if (d.count > 0) emit(kDust, d);
    }

    void machines(const Sim& sim, float dt) {
        const vec3 you = sim.motor().feet();
        for (const auto& r : sim.robots()) {
            if (!machine(r->kind())) continue;
            const float off = glm::length(r->position() - you);
            if (off > kFarSmoke) continue;
            const float share = 1.0f - 0.7f * math::saturate(off / kFarSmoke); // fewer and further between when it is far
            const vec3 top = r->position() + vec3(random(-0.2f, 0.2f), height(r->kind()), random(-0.2f, 0.2f));
            const float big = r->kind() == RobotKind::Picker || r->kind() == RobotKind::Lark ? 0.6f : 1.0f;
            if (r->dead()) continue; // a wreck smokes in RobotSigns
            const Body& body = r->body();
            float hurt = 1.0f - body.core / std::max(body.maxCore, 1.0f);
            for (const BodyPart& p : body.parts)
                if (p.broken && p.kind != PartKind::Plate) hurt += 0.2f;
            if (hurt > 0.35f) {
                const float bad = math::saturate((hurt - 0.35f) / 0.5f); // thin and pale at first, then dark
                ParticleSpray s = from(top, math::kUp, vec4(math::lerp(vec3(kGreySmoke), vec3(kDarkSmoke), bad), math::lerp(0.35f, 0.75f, bad)), (0.45f + 0.35f * bad) * big);
                s.velocity = vec3(0, 0.5f, 0);
                s.count = due((3.0f + 8.0f * bad) * share, dt);
                emit(kSmoke, s);
            }
            if (const Chassis* c = r->chassis()) wheels(sim, *c, share, dt);
        }
    }
};

void Effects::build(World& world, const Art& art) {
    m = std::make_shared<Impl>();
    Impl& b = *m;
    b.world = &world;
    for (int k = 0; k < kKindCount; ++k) {
        const Entity e = world.create(Transform{});
        world.add<NoInterpolation>(e);
        world.add<ParticleEmitter>(e, makeKind(static_cast<Kind>(k)));
        b.kinds[static_cast<size_t>(k)] = e;
    }
    for (Impl::Light& f : b.lights) {
        f.entity = world.create(Transform{});
        world.add<NoInterpolation>(f.entity);
        PointLightComponent light;
        light.radius = kLightReach;
        light.castShadows = false;
        light.enabled = false;
        light.sourceRadius = 0.08f;
        world.add<PointLightComponent>(f.entity, light);
    }
    Material dark;
    dark.color = vec4(0.055f, 0.055f, 0.06f, 1.0f);
    dark.roughness = 0.95f;
    dark.castShadows = false;
    Material glow;
    glow.color = vec4(0.0f, 0.0f, 0.0f, 1.0f);
    glow.unlit = true;
    glow.castShadows = false;
    glow.emissive = kFlash;
    glow.emissiveIntensity = 7.0f;
    const MeshRef streak = art.make ? art.make(tracerMesh()) : art.cube;
    for (int i = 0; i < 64; ++i) b.tracers.push_back(b.thing(streak, glow));
    glow.emissive = kThreat;
    const MeshRef flat = art.make ? art.make(threatDecal()) : nullptr;
    for (int i = 0; i < 2; ++i) b.lines.push_back(b.thing(art.cube, glow));
    for (int i = 0; i < 6; ++i) b.landings.push_back({b.thing(flat, threatPaint(art.warnRing, kThreat, 2.6f)), b.thing(flat, threatPaint(art.warnClose, kThreat, 3.0f)), b.thing(art.sphere, dark)});
    glow.emissive = kColdGlow;
    glow.emissiveIntensity = 30.0f;
    b.beam = b.thing(art.cube, glow);
}

void Effects::play(const FxEvent& e, const vec3& muzzle) {
    if (!m) return;
    Impl& b = *m;
    b.muzzle = muzzle;
    b.eye = m_eye.value_or(muzzle);
    if (e.type == Fx::PlateHit || e.type == Fx::CoreHit || e.type == Fx::WeakHit) // it finds the part itself
        m_marks.machine(e.position, e.normal, e.type == Fx::PlateHit, 0.05f);
    const vec3 n = glm::length(e.normal) > 1e-4f ? glm::normalize(e.normal) : math::kUp;
    const vec3 at = e.position, up = math::kUp;
    const auto puff = [&](Kind kind, const vec3& where, const vec3& way, int count, const vec4& tint, float size) { b.spray(kind, count, Impl::from(where, way, tint, size)); };
    switch (e.type) {
    case Fx::MuzzleFlash: b.shot(muzzle, n, e.value); break; // normal: the way the gun points
    case Fx::RobotMuzzle: {
        b.flash(at + n * 0.03f, kSmall, 0.45f, kCold);
        ParticleSpray t = Impl::from(at, n, kCold, 0.13f);
        t.speed = 0.4f;
        b.emit(kTongues, t);
        b.light(at + n * 0.1f, 14.0f * e.strength, // less for the pale ones, whose own plates it lights up
                kColdGlow, 0.05f);
        break;
    }
    case Fx::Rail: {
        const float length = std::max(e.strength, 0.01f);
        b.world->get<Transform>(b.beam) = Transform{at + n * (0.5f * length), forwardTo(n), vec3(0.16f, 0.16f, length)};
        b.show(b.beam, true);
        b.beamLeft = 0.18f;
        b.flash(at, kBurst, 1.8f, kCold, 2.5f);
        b.light(at + n * 0.1f, 40.0f, kColdGlow, 0.12f);
        puff(kSmoke, at, n, 5, vec4(vec3(kPaleSmoke), 0.5f), 0.6f);
        break;
    }
    case Fx::Lob:
        b.flash(at, kBurst, 1.0f, kWhiteHot, 1.5f);
        b.light(at, 14.0f, kWhiteLight, 0.08f);
        puff(kSmoke, at, up, 5, vec4(vec3(kPaleSmoke), 0.6f), 0.7f);
        break;
    case Fx::Shell:
        if (vec3 on; b.inWater(at, on)) {
            b.waterBlast(on, 1.0f);
            break;
        }
        b.blast(at, up, 1.0f, true, b.floorDust(at, 1.0f));
        m_marks.scorch(at, up, 2.6f);
        break;
    case Fx::PodUp: // the dust of the yard off its hinge
        puff(kDust, at, up, 4, vec4(vec3(kConcrete), 0.6f), 0.6f);
        break;
    case Fx::Rocket: // normal: the way it leaves the tube
        b.flash(at + n * 0.05f, kBurst, 0.9f, kWhiteHot, 1.3f);
        b.light(at + n * 0.1f, 14.0f, kWhiteLight, 0.06f);
        puff(kSmoke, at + n * 0.05f, -n, 3, vec4(vec3(kPaleSmoke), 0.6f), 0.55f);
        break;
    case Fx::RocketBurst: { // strength: its radius, m
        const bool heavy = e.strength > 1.35f; // a Gantry's missile, not a Locker's rocket
        const float size = heavy ? 0.65f : 0.34f;
        if (vec3 on; n.y > 0.7f && b.inWater(at, on)) {
            b.waterBlast(on, size);
            break;
        }
        b.blast(at, n, size, heavy, n.y > 0.7f ? b.floorDust(at, 1.0f) : kConcrete);
        // 1: it burst on you. On a wall lower and smaller: rockets come in just under the edge of low cover.
        if (e.value != 1) n.y > 0.7f ? m_marks.scorch(at, n, 3.0f * size) : m_marks.scorch(at - up * 0.2f, n, 1.9f * size);
        break;
    }
    case Fx::RobotPulse:
        if (e.value == static_cast<int>(RobotKind::Picker)) { // six of them in half a second: no storm of light
            b.flash(at + n * 0.05f, kBurst, 0.34f, kCold, 1.5f);
            b.light(at + n * 0.1f, 4.0f, kColdGlow, 0.05f);
            break;
        }
        b.flash(at + n * 0.05f, kBurst, 0.7f, kCold, 1.6f);
        b.light(at + n * 0.1f, 16.0f, kColdGlow, 0.07f);
        break;
    case Fx::WallHit: m_marks.bullet(at, n, b.struck(at, n, flashOf(e.value).shot ? 0.35f : 1.0f), 0.075f); break;
    case Fx::PlateHit:
        b.sparks(at + n * 0.02f, n, 11, kWhite);
        b.flash(at + n * 0.02f, kSmall, 0.24f, kWhite);
        break;
    case Fx::PlateBreak:
        b.sparks(at + n * 0.03f, n, 34, kWhite, 1.3f, 1.1f);
        b.flash(at + n * 0.04f, kRagged, 0.8f, kWhite, 1.4f);
        b.light(at + n * 0.35f, 5.0f, kWhiteLight, 0.09f);
        {
            ParticleSpray c = Impl::from(at + n * 0.03f, n, kShellChip, 1.3f);
            c.ground = b.groundUnder(at);
            b.spray(kChips, 12, c);
        }
        puff(kDust, at, n, 4, vec4(vec3(kShellChip) * 0.7f, 0.7f), 0.8f);
        break;
    case Fx::CoreHit:
        b.sparks(at + n * 0.02f, n, 6, kWhite, 0.8f);
        puff(kSmoke, at + n * 0.03f, n, 1, vec4(vec3(kGreySmoke), 0.4f), 0.22f);
        break;
    case Fx::WeakHit: // the one amber there is
        b.sparks(at + n * 0.02f, n, 20, kAmber, 1.5f);
        b.flash(at + n * 0.03f, kStar, 0.42f, kAmber, 1.3f);
        b.light(at + n * 0.3f, 2.5f, kAmberGlow, 0.06f);
        break;
    case Fx::PartBreak:
        b.sparks(at + n * 0.02f, n, 36, kAmber, 1.6f, 1.15f);
        b.sparks(at + n * 0.02f, n, 12, kWhite);
        b.flash(at + n * 0.05f, kRagged, 0.9f, kAmber, 1.8f);
        b.light(at + n * 0.35f, 6.0f, kAmberGlow, 0.10f);
        puff(kSmoke, at, n, 4, vec4(vec3(kDarkSmoke), 0.7f), 0.7f);
        break;
    case Fx::Tear:
        b.sparks(at, n, 6 + static_cast<int>(12.0f * e.strength), kWhiteHot);
        break;
    case Fx::RobotDown:
        b.sparks(at, up, 14, kWhiteHot);
        puff(kSmoke, at, up, 2, vec4(vec3(kDarkSmoke), 0.6f), 0.6f);
        break;
    case Fx::RobotFall:
        b.thump(at, 1.5f, 11);
        if (e.value == FxEvent::kLoadFell) b.loadFell(at);
        else {
            ParticleSpray s = Impl::from(at + vec3(0, 0.4f, 0), up, vec4(vec3(kDarkSmoke), 0.6f)); // as dark as the column RobotSigns starts from it
            s.radius = 8.0f;
            b.spray(kSmoke, 6, s);
        }
        break;
    case Fx::PlayerHit: puff(kDust, at, n, 1, vec4(vec3(kConcrete), 0.4f), 0.5f); break;
    case Fx::Melee: puff(kDust, vec3(at.x, at.y - 0.4f, at.z), n, 3, vec4(vec3(kConcrete), 0.6f), 0.7f); break;
    case Fx::RobotStep: // strength: how heavy it treads
        if (vec3 on; b.inWater(at, on)) b.splash(on, 0.35f + 0.5f * math::saturate(e.strength));
        else if (e.strength > 0.3f) puff(kDust, at + vec3(0, 0.05f, 0), up, e.strength > 0.7f ? 5 : 2, b.floorDust(at, 0.25f + 0.35f * math::saturate(e.strength)), 0.35f + 0.65f * e.strength);
        break;
    case Fx::PileDriver: // the pile into the ground: a ring of dust, and stones
        b.thump(at, 2.2f, 16);
        b.sparks(at + vec3(0, 0.1f, 0), up, 12, kWhite);
        m_marks.scorch(at, up, 0.9f);
        break;
    case Fx::Unfolds:
        puff(kDust, at, up, 6, b.floorDust(at, 0.5f), 0.7f);
        break;
    case Fx::Splash: b.splash(at, math::saturate(e.strength)); break;
    case Fx::Stroke:
        b.emit(kCrown, Impl::from(at, up, kFoam, 0.7f));
        b.emit(kRings, Impl::from(at + vec3(0, kWaterJump, 0), up, vec4(vec3(kFoam), 0.6f), 1.4f));
        b.dent(at, 0.05f, 0.35f);
        break;
    case Fx::Footstep: // value: 1 in water, 2 on silt
        if (e.value == 1) {
            const vec3 on(at.x, std::max(b.water, at.y), at.z);
            b.emit(kCrown, Impl::from(on, up, kFoam, 0.35f + 0.45f * e.strength));
            b.spray(kDrops, 3, Impl::from(on + vec3(0, 0.04f, 0), up, kFoam, 0.6f));
            b.emit(kRings, Impl::from(on + vec3(0, kWaterJump, 0), up, vec4(vec3(kFoam), 0.4f), 0.6f + 0.5f * e.strength));
            b.dent(on, 0.02f + 0.035f * e.strength, 0.22f);
        } else if (e.value == 2 || b.groundAt(at, up) == Ground::Silt) {
            if (e.strength < 0.35f) break;
            ParticleSpray c = Impl::from(at + vec3(0, 0.03f, 0), up, kMud, 0.55f);
            c.speed = 0.35f;
            c.ground = at.y;
            b.spray(kChips, 3, c);
        } else if (e.strength > 0.45f) puff(kDust, at + vec3(0, 0.05f, 0), up, 1, b.floorDust(at, 0.45f), 0.6f);
        break;
    case Fx::Land:
        if (e.strength > 0.25f) b.thump(at, 0.35f + 0.7f * math::saturate(e.strength), 4 + static_cast<int>(6.0f * math::saturate(e.strength)));
        break;
    case Fx::Slide: break; // follow() has it, for as long as it lasts
    case Fx::Roll: b.thump(at, 0.7f, 5); break;
    case Fx::BoardDown: puff(kDust, vec3(at.x, at.y * 0.5f, at.z), up, 4, b.floorDust(at, 0.6f), 0.8f); break;
    case Fx::GadgetLand: puff(kDust, at + n * 0.03f, n, 3, vec4(vec3(kConcrete), 0.6f), 0.5f); break;
    case Fx::BellStroke: b.light(at + vec3(0, 0.3f, 0), 1.5f, kAmberGlow, 0.08f); break; // its own lamp
    case Fx::FogBurst: // the cloud itself is GadgetView's
        puff(kSmoke, at + vec3(0, 0.15f, 0), up, 14, vec4(vec3(kPaleSmoke) * 1.3f, 0.8f), 0.9f);
        break;
    case Fx::LimpetPlace: b.sparks(at + n * 0.03f, n, 5, kWhite, 0.8f, 0.7f); break;
    case Fx::LimpetTick: b.light(at + n * 0.06f, 2.0f, kAmberGlow, 0.05f); break;
    case Fx::LimpetBlast: // all of it goes into what it sat on
        b.blast(at, n, 0.45f, true, kGreySmoke);
        b.sparks(at + n * 0.05f, n, 30, kWhite, 1.6f, 1.4f);
        break;
    case Fx::CableCut:
        b.sparks(at + vec3(0, 1.65f, 0), up, 34, kCold, 1.2f); // where it hangs
        b.flash(at + vec3(0, 1.65f, 0), kRagged, 0.7f, kCold, 2.0f);
        b.light(at + vec3(0, 1.65f, 0), 9.0f, kColdGlow, 0.08f);
        break;
    case Fx::CrateTip:
        for (int i = 0; i < 3; ++i) { // from under it, on every side: inside it nobody would see any
            const float a = math::kTau * static_cast<float>(i) / 3.0f + 0.5f;
            const vec3 out(std::sin(a), 0.0f, std::cos(a));
            ParticleSpray d = Impl::from(at + out * 0.6f + vec3(0, 0.1f, 0), up, b.floorDust(at, 1.0f), 1.7f);
            d.velocity = out * 1.4f;
            d.radius = 6.0f;
            d.life = 1.4f;
            b.spray(kDust, 9, d);
        }
        {
            ParticleSpray c = Impl::from(at + vec3(0, 1.6f, 0), up, tint(0xa58c68), 1.4f); // off its lid
            c.ground = at.y;
            b.spray(kChips, 18, c);
        }
        break;
    case Fx::LineFire: // air under pressure and no powder: a pale jet that is gone at once, and no flash
        for (int i = 0; i < 2; ++i) {
            ParticleSpray jet = Impl::from(at + n * (0.10f + 0.16f * static_cast<float>(i)), n, vec4(vec3(0.80f, 0.84f, 0.86f), 0.24f - 0.09f * static_cast<float>(i)), 0.16f + 0.10f * static_cast<float>(i));
            jet.life = 0.25f;
            b.spray(kSmoke, 1, jet);
        }
        break;
    case Fx::LineHit: // the points of the hook go in
        b.sparks(at + n * 0.02f, n, 9, kWhite, 0.9f);
        puff(kDust, at + n * 0.03f, n, 2, b.floorDust(at, 0.5f), 0.35f);
        break;
    case Fx::LineTear: // the bolts of a plate give, all at once
        b.sparks(at + n * 0.04f, n, 26, kWhite, 1.2f, 1.2f);
        b.flash(at + n * 0.03f, kSmall, 0.30f, kWhite);
        {
            ParticleSpray c = Impl::from(at + n * 0.03f, n, kShellChip, 1.1f);
            c.ground = b.groundUnder(at);
            b.spray(kChips, 10, c);
        }
        break;
    case Fx::LineLoose: b.sparks(at + n * 0.02f, n, 3, kWhite, 0.7f, 0.6f); break;
    default: break; // sounds and screen marks only
    }
    b.now();
}

void Effects::drawBullets(const std::vector<Bullet>& bullets, float alpha, const vec3& muzzle) {
    if (!m) return;
    Impl& b = *m;
    b.muzzle = muzzle;
    size_t used = 0;
    for (const Bullet& bullet : bullets) {
        if (used >= b.tracers.size()) break;
        const vec3 head = math::lerp(bullet.previous, bullet.position, alpha);
        const vec3 direction = glm::length(bullet.velocity) > 1e-3f ? glm::normalize(bullet.velocity) : math::kForward;
        const float flown = glm::dot(head - bullet.origin, direction);
        const float full = bullet.pulse ? 1.0f : bullet.robot ? 1.3f : math::clamp(glm::length(bullet.velocity) * 0.012f, 1.2f, 5.0f);
        const float back = std::min(full, flown);
        if (back < 0.05f) continue;
        // Your own bullets start at the drawn barrel and join their true path within 12 metres.
        auto shown = [&](const vec3& p, float metres) {
            const float t = math::saturate(1.0f - metres / 12.0f);
            return bullet.robot ? p : p + (muzzle - bullet.origin) * (t * t);
        };
        const vec3 a = shown(head, flown), z = shown(head - direction * back, flown - back);
        const vec3 d = a - z;
        const float length = glm::length(d);
        if (length < 1e-3f) continue;
        const Entity e = b.tracers[used++];
        Transform& t = b.world->get<Transform>(e);
        t.position = (a + z) * 0.5f;
        t.rotation = forwardTo(d / length);
        // Never thinner than about a pixel, or it would come and go on its way.
        const float thin = bullet.robot ? 0.060f : flashOf(bullet.weapon).shot ? 0.020f : 0.028f, wide = std::max(thin, 0.0011f * glm::length(a - muzzle));
        t.scale = vec3(wide, wide, length);
        if (auto* mr = b.world->tryGet<MeshRenderer>(e)) {
            mr->visible = true;
            mr->material.emissive = bullet.robot ? kColdGlow : kFlash;
            mr->material.emissiveIntensity = bullet.robot ? 14.0f : 9.0f;
        }
    }
    for (size_t i = used; i < b.tracers.size(); ++i) b.show(b.tracers[i], false);
}

void Effects::drawThreats(const std::vector<RailLine>& lines, const std::vector<Shell>& shells) {
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    for (size_t i = 0; i < b.lines.size(); ++i) {
        const bool on = i < lines.size();
        b.show(b.lines[i], on);
        if (!on) continue;
        const vec3 d = lines[i].to - lines[i].from;
        const float length = std::max(glm::length(d), 0.01f), wide = lines[i].frozen ? 0.035f : 0.014f;
        world.get<Transform>(b.lines[i]) = Transform{0.5f * (lines[i].from + lines[i].to), forwardTo(d / length), vec3(wide, wide, length)};
        if (auto* mr = world.tryGet<MeshRenderer>(b.lines[i])) mr->material.emissiveIntensity = lines[i].frozen ? 16.0f : 6.0f;
    }
    for (size_t i = 0; i < b.landings.size(); ++i) {
        const Impl::Landing& l = b.landings[i];
        const bool on = i < shells.size();
        for (const Entity e : {l.ring, l.closing, l.shell}) b.show(e, on);
        if (!on) continue;
        const Shell& s = shells[i];
        const vec3 ground = s.to + vec3(0, 0.03f, 0);
        const float left = 1.0f - math::saturate(s.time / s.flight);
        world.get<Transform>(l.ring) = Transform{ground, quat(1, 0, 0, 0), vec3(s.radius, 1.0f, s.radius)};
        world.get<Transform>(l.closing) = Transform{ground, quat(1, 0, 0, 0), vec3(std::max(s.radius * left, 0.02f), 1.0f, std::max(s.radius * left, 0.02f))};
        world.get<Transform>(l.shell) = Transform{s.at(), forwardTo(glm::normalize(s.way() + vec3(0, 0, 1.0e-4f))), vec3(0.13f, 0.13f, 0.27f)};
    }
}

void Effects::water(FluidSystem& sea) {
    if (m) m->sea = &sea;
}

void Effects::standing(const std::vector<SiteFile>& sites) {
    if (!m) return;
    m->things.clear();
    for (const SiteFile& s : sites)
        for (const SiteFile::Prop& p : s.props) m->things.push_back({p.at.position, madeOf(p.model)});
}

void Effects::on(const Sim& sim) {
    if (!m) return;
    m->physics = &sim.physics();
    m->sim = &sim;
    m->water = sim.waterAt(sim.motor().feet());
}

void Effects::follow(const Sim& sim, float water, float dt) {
    m_marks.follow(sim, water, dt);
    if (!m) return;
    Impl& b = *m;
    on(sim);
    b.aim = sim.aimBlend(1.0f);
    if (dt <= 0.0f) return; // everything stands still
    b.gun(dt);
    b.fallBack(dt);
    b.body(sim, dt);
    b.machines(sim, dt);
    b.marks = &m_marks;
    b.searing(sim, dt);
}

void Effects::setDetail(float share) {
    m_marks.setDetail(share);
    if (!m) return;
    Impl& b = *m;
    b.detail = math::clamp(share, 0.1f, 1.0f);
    for (size_t k = 0; k < b.kinds.size(); ++k)
        b.world->get<ParticleEmitter>(b.kinds[k]).maxParticles = std::max(static_cast<int>(std::lround(static_cast<float>(kMost[k]) * b.detail)), 4);
}

void Effects::update(float dt) {
    m_marks.update(dt);
    if (!m) return;
    Impl& b = *m;
    World& world = *b.world;
    for (Impl::Light& f : b.lights) {
        if (f.left <= 0.0f) continue;
        f.left -= dt;
        auto& light = world.get<PointLightComponent>(f.entity);
        light.intensity = f.power * math::saturate(f.left / f.length);
        light.enabled = f.left > 0.0f;
    }
    if (b.beamLeft > 0.0f) {
        b.beamLeft -= dt;
        Transform& t = world.get<Transform>(b.beam);
        t.scale.x = t.scale.y = 0.16f * math::saturate(b.beamLeft / 0.18f);
        b.show(b.beam, b.beamLeft > 0.0f);
    }
    // Loose parts lie there for a while, then shrink away. By then they are at rest, so the
    // body goes first: a changing scale would rebuild its collision shape every frame.
    for (auto [e, debris, t] : world.view<Debris, Transform>().each()) {
        if (world.pendingDestroy(e)) continue;
        debris.life -= dt;
        if (debris.life <= 0.0f) {
            world.destroy(e);
        } else if (debris.life < 0.5f) {
            if (world.has<RigidBody>(e)) world.remove<RigidBody>(e);
            t.scale *= std::exp(-7.0f * dt);
        }
    }
}

void Effects::clear() {
    m_marks.clear();
    if (!m) return;
    Impl& b = *m;
    b.dents.clear();
    b.mists.clear();
    for (const Entity e : b.kinds) b.world->get<ParticleEmitter>(e).clear();
    for (Impl::Light& f : b.lights) {
        f.left = 0.0f;
        b.world->get<PointLightComponent>(f.entity).enabled = false;
    }
    b.heat = b.wet = b.walked = b.seared = 0.0f;
    b.physics = nullptr;
    b.sim = nullptr;
    for (const Entity e : b.tracers) b.show(e, false);
    for (const Entity e : b.lines) b.show(e, false);
    for (const Impl::Landing& l : b.landings)
        for (const Entity e : {l.ring, l.closing, l.shell}) b.show(e, false);
    b.beamLeft = 0.0f;
    b.show(b.beam, false);
    for (const Entity e : b.world->view<Debris>())
        if (!b.world->pendingDestroy(e)) b.world->destroy(e);
}

} // namespace wl
