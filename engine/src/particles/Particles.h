#pragma once
// Particle effects: fire, smoke, sparks, dust, rain, magic.
//
//   Entity torch = world().create(Transform{{0, 1, 0}}, "Torch");
//   world().add<ParticleEmitter>(torch, ParticleEmitter::preset("fire"));
//   ...
//   auto& fx = world().get<ParticleEmitter>(torch);
//   fx.rate = 80.0f;       // tweak any field, also in the editor inspector
//   fx.emit(30);           // one-off burst at the next update
//   fx.stop();             // stop emitting; living particles fade out
//
// The Application advances every ParticleEmitter once per rendered frame (after the
// fixed steps, next to the Animators), and World::render draws them: camera-facing
// (or velocity-stretched) quads, one instanced draw per emitter, in the HDR pass after
// the opaque and transparent meshes. Simulation runs on the CPU in structure-of-arrays
// buffers; an emitter whose bounds are off screen is still simulated but not drawn.
//
// Colours are sRGB with an HDR `intensity` multiplier (additive fire at 4-10 blooms).
// Every emitter has a deterministic random sequence (`seed`, or one derived from the
// entity when 0), so the same scene with the same frame times looks the same.
#include "core/Types.h"
#include "math/Geometry.h"
#include "math/Math.h"
#include "render/Renderer.h"
#include "scene/World.h"
#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

class PhysicsWorld;

// Colour over a particle's life: up to kMaxKeys (time, sRGB colour + alpha) keys,
// linearly interpolated. Times are 0..1 of the lifetime and should ascend.
struct ColorGradient {
    static constexpr int kMaxKeys = 4;
    int count = 2;
    std::array<float, kMaxKeys> times{0.0f, 1.0f, 1.0f, 1.0f};
    std::array<vec4, kMaxKeys> colors{vec4(1.0f), vec4(1.0f, 1.0f, 1.0f, 0.0f), vec4(1.0f), vec4(1.0f)};

    ColorGradient() = default;
    // ColorGradient({{0, white}, {0.5f, orange}, {1, transparent}}): at most kMaxKeys keys.
    ColorGradient(std::initializer_list<std::pair<float, vec4>> keys);
    // sRGB colour and alpha at t (clamped to 0..1).
    vec4 evaluate(float t) const;
};

// A value over a particle's life (e.g. size multiplier): up to kMaxKeys (time, value)
// keys, linearly interpolated; constant before the first and after the last key.
struct FloatCurve {
    static constexpr int kMaxKeys = 4;
    int count = 1;
    std::array<vec2, kMaxKeys> keys{vec2(0.0f, 1.0f), vec2(1.0f), vec2(1.0f), vec2(1.0f)};

    FloatCurve() = default;
    FloatCurve(std::initializer_list<vec2> points); // (time, value) pairs, at most kMaxKeys
    float evaluate(float t) const;
};

enum class EmitterShape { Point, Sphere, Box, Cone };
enum class ParticleSpace { World, Local };
enum class ParticleCollision { None, Ground, Physics };

// One burst: `count` particles when the emitter's cycle reaches `time` seconds.
struct ParticleBurst {
    float time = 0.0f;
    int count = 0;
};

// A burst somewhere else than where the entity is: one emitter can then serve a whole scene, and everything of
// one kind is one draw. World space only. The factors multiply what the emitter says.
struct ParticleSpray {
    vec3 from{0.0f}, to{0.0f};    // spread along this line, evenly
    vec3 up{0.0f, 1.0f, 0.0f};    // where the emitter's own +Y points there
    int count = 1;
    float size = 1.0f, speed = 1.0f, life = 1.0f, radius = 1.0f;
    vec3 velocity{0.0f};          // m/s, added to every one
    vec4 tint{1.0f};              // linear rgb and alpha, times the colour over life
    float ground = 0.0f;          // the height of the ground there, for ParticleCollision::Ground
    int firstFrame = 0, frames = 0; // with randomFrame: only these of the grid; 0 frames: all of them.
                                    // With blendFrames the pictures begin at firstFrame
};

struct ParticleEmitter {
    // --- Playback ---
    bool autoPlay = true;    // starts emitting on its first update
    bool looping = true;     // repeat the cycle (bursts fire again every cycle)
    float duration = 5.0f;   // seconds per cycle; a non-looping emitter stops after one
    bool prewarm = false;    // looping only: start as if it had already run a whole cycle
    int seed = 0;            // random sequence; 0 = derived from the entity id

    // --- Emission ---
    float rate = 20.0f;      // particles per second while playing
    static constexpr int kMaxBursts = 4;
    int burstCount = 0;
    std::array<ParticleBurst, kMaxBursts> bursts{};
    int maxParticles = 1000; // hard cap; extra particles are not emitted
    bool recycle = false;    // when full, the ones nearest their end make room instead
    vec2 lifetime{1.0f, 2.0f}; // seconds, random in [x, y]

    // --- Shape: where particles start and which way they go ---
    // Point: from the origin, within `angle` degrees of `direction` (180 = everywhere).
    // Sphere: inside a sphere of `radius`, moving outwards. Box: inside `boxSize`
    // (full extents), along `direction` within `angle`. Cone: on a disc of `radius`,
    // spreading up to `angle` degrees from `direction`.
    EmitterShape shape = EmitterShape::Cone;
    float radius = 0.2f;
    float angle = 20.0f;     // degrees
    vec3 boxSize{1.0f};
    vec3 direction{0.0f, 1.0f, 0.0f}; // in the entity's space

    // --- Motion ---
    vec2 speed{1.0f, 2.0f};  // initial speed in m/s, random in [x, y]
    float gravity = 0.0f;    // multiple of 9.81 m/s^2 downwards (negative rises)
    float drag = 0.0f;       // fraction of velocity lost per second (roughly)
    vec3 wind{0.0f};         // m/s in the world: what drag slows them towards
    float inheritVelocity = 0.0f; // share of the entity's velocity given to new particles
    vec2 rotation{0.0f, 360.0f};  // initial rotation in degrees, random in [x, y]
    vec2 angularVelocity{0.0f, 0.0f}; // degrees per second, random in [x, y]
    ParticleSpace space = ParticleSpace::World; // Local: particles move with the entity

    // --- Appearance ---
    vec2 size{0.2f, 0.3f};   // start size in metres, random in [x, y]
    FloatCurve sizeOverLife; // multiplier
    ColorGradient colorOverLife; // sRGB + alpha
    float intensity = 1.0f;  // HDR multiplier of the colour (additive glow: 2-10)
    std::string texture;     // optional PNG from the assets folder; empty = soft round dot
    int flipbookColumns = 1; // texture is a grid of animation frames, left to right, top to bottom
    int flipbookRows = 1;
    float flipbookFps = 0.0f; // 0 = play the frames once over each particle's life
    float flipbookEase = 1.0f; // once over the life: the frame is life^ease, so under 1 the first pictures go by faster
    bool blendFrames = false; // fade each frame into the next instead of jumping to it
    bool randomFrame = false; // the grid holds versions of one picture: every particle picks one and keeps it
    bool mirror = false;      // every other particle, by chance, is flipped left to right
    ParticleBlend blend = ParticleBlend::Additive;
    ParticleRenderMode renderMode = ParticleRenderMode::Billboard;
    float stretch = 0.05f;   // Stretched: seconds of motion the quad covers
    vec2 pivot{0.0f, 0.0f};  // the point of the quad that sits on the particle, -1..1 from its middle: (0, -1) stands on its bottom edge
    float softness = 0.25f;  // metres over which particles fade into geometry behind them (0 = hard)
    float lit = 0.0f;        // 0 = unlit (emissive) .. 1 = tinted by ambient, sun and lights
    // Particles further apart in depth than this are drawn separately (at most kMaxSplits draws), so that an emitter that
    // serves a whole scene still sorts with what is between them. 0 = always one draw.
    float splitDepth = 0.0f;
    static constexpr int kMaxSplits = 4;
    // The texture is not a colour but smoke as it was simulated, to be lit here: r = light from the right minus light from
    // the left (0.5 = as much), g = light from above, b = heat, a = how thick. colorOverLife is the colour of the smoke.
    bool gas = false;
    float glow = 0.0f;       // gas only: how bright the heat shines, dull orange to cream (HDR)
    float roundness = 0.0f;  // lit only: 0 = flat .. 1 = shaded like a ball by the sun and the sky (thick smoke)

    // --- Collision (off by default; world space only) ---
    ParticleCollision collision = ParticleCollision::None; // Ground: the plane y = 0 (or ParticleSpray::ground); Physics: raycasts
    float bounce = 0.3f;     // share of the normal speed kept on impact
    float friction = 0.2f;   // share of the tangential speed lost on impact

    // --- Control ---
    void play();                   // (re)start the cycle and emit
    void stop(bool clearParticles = false); // stop emitting; true also removes living particles
    void emit(int count);          // add `count` particles at the next update
    void emit(const ParticleSpray& spray); // a burst at another place, at the next update
    bool pending() const { return m_pendingEmit > 0 || !m_sprays.empty(); }
    void clear();                  // remove every particle (keeps playing)
    void restart() { clear(); play(); }
    bool playing() const { return m_playing; }
    // Playing, or particles still alive.
    bool alive() const { return m_playing || m_count > 0 || pending(); }
    size_t particleCount() const { return m_count; }
    float cycleTime() const { return m_time; } // seconds into the current cycle
    // Save games: jump within the current cycle (clamped to [0, duration]).
    void setCycleTime(float seconds);
    // The first update has run (autoPlay has been applied).
    bool started() const { return m_started; }

    // A built-in look: "fire", "smoke", "sparks", "dust", "rain", "magic". An unknown name
    // logs a warning and returns the default emitter.
    static ParticleEmitter preset(std::string_view name);
    static std::span<const char* const> presetNames();

    // Advance by dt seconds with the entity at `emitterWorld` this frame. updateParticles
    // calls it for every emitter in a World; call it yourself for one outside a World.
    // world / physics are used for ParticleCollision::Physics (World::raycast on Colliders
    // when there is no PhysicsWorld). `entitySeed` replaces seed 0.
    void update(const mat4& emitterWorld, float dt, const World* world = nullptr, PhysicsWorld* physics = nullptr,
                u32 entitySeed = 1);

    // Simulated particles (positions in world space, or entity space with Local).
    struct Particles {
        std::vector<vec3> position;
        std::vector<vec3> velocity;
        std::vector<float> age;
        std::vector<float> lifetime;
        std::vector<float> size;
        std::vector<float> rotation;     // radians
        std::vector<float> spin;         // radians per second
        std::vector<u32> picture;        // random bits: which version, flipped or not (randomFrame, mirror)
        std::vector<vec4> tint;
        std::vector<float> ground;       // ParticleCollision::Ground
    };
    const Particles& particles() const { return m_particles; }
    // Bounds of the living particles in simulation space (sizes included); empty when none.
    const AABB& bounds() const { return m_bounds; }

    // Runtime: the texture loaded for `texture` (World::render loads it through the renderer).
    TextureRef loadedTexture;
    std::string loadedTexturePath;
    std::string askedTexturePath; // on its way in the background, from the first frame of the scene

private:
    void start(u32 entitySeed, const mat4& emitterWorld);
    void spawn(int n, const mat4& from, const mat4& to, const vec3& emitterVelocity, float dt, const ParticleSpray* spray = nullptr);
    void makeRoom(size_t n);
    void simulate(float dt, const mat4& emitterWorld, const World* world, PhysicsWorld* physics);
    void kill(size_t i);
    u32 nextRandom();
    float random01();
    float randomRange(vec2 r) { return r.x + (r.y - r.x) * random01(); }

    Particles m_particles;
    size_t m_count = 0;
    AABB m_bounds{};
    u32 m_rng = 0;
    bool m_started = false;      // first update done (seeded, autoplay applied)
    bool m_playing = false;
    bool m_playRequested = false; // play() before the first update
    bool m_stopRequested = false;
    int m_pendingEmit = 0;
    std::vector<ParticleSpray> m_sprays; // for the next update
    float m_time = 0.0f;         // in the current cycle
    float m_resumeTime = -1.0f;  // setCycleTime before the first update (save games)
    double m_emitAccumulator = 0.0;
    mat4 m_lastWorld{1.0f};
    bool m_haveLastWorld = false;
};

// Advance every ParticleEmitter in the world by dt (profiled as "Particles"). alpha
// places the emitters where rendering will (between the last two fixed steps).
void updateParticles(World& world, float dt, float alpha = 1.0f, PhysicsWorld* physics = nullptr);

// Fill `out` with the GPU instances of one emitter, in world space, sorted back to front
// along cameraForward for the Alpha and Premultiplied blend modes, and for all with splitDepth.
// World::render uses it.
void buildParticleInstances(const ParticleEmitter& emitter, const mat4& emitterWorld, const vec3& cameraPosition,
                            const vec3& cameraForward, std::vector<ParticleInstance>& out);

// Cuts instances that are sorted back to front wherever there is more than `gap` metres of depth between two, at the
// widest gaps first and into at most `most` pieces. Returns where each piece ends.
std::vector<size_t> splitParticleInstances(std::span<const ParticleInstance> sorted, const vec3& cameraPosition,
                                           const vec3& cameraForward, float gap, int most);

// Draw every ParticleEmitter of the world (World::render calls this).
void drawParticles(World& world, Renderer& renderer, float alpha);

} // namespace sd
