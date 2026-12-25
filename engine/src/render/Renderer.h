#pragma once
// Physically based HDR renderer.
//
// Per frame:
//   renderer.beginFrame(camera, environment);
//   renderer.drawMesh(mesh, transform, material);   // any number
//   renderer.addPointLight(light);                   // any number; the kMaxPointLights most important are drawn
//   renderer.drawParticles(instances, params);       // one emitter (World::render does this)
//   renderer.overlay().text(...);                    // HUD, drawn after post-processing
//   renderer.endFrame();                             // shadows, prepass, lighting, fog, post, present
//
// Frame: shadow cube maps -> depth/normal prepass -> SSAO -> forward PBR lighting
// (HDR, with screen-space reflections; then transparent meshes and particles) -> volumetric fog -> TAA -> motion blur / DoF
// -> bloom -> auto exposure -> tonemap + grade + lens effects -> overlay -> present.
// Quality knobs live in renderer.settings(); the look lives in environment.post.
#include "core/Jobs.h"
#include "core/Types.h"
#include "math/Math.h"
#include "render/BakedLighting.h"
#include "render/Camera.h"
#include "render/DebugLine.h"
#include "render/Liquid.h"
#include "render/GpuTimer.h"
#include "render/Mesh.h"
#include "render/MeshLibrary.h"
#include "render/Overlay2D.h"
#include "ui/UiDraw.h"
#include "render/RenderSettings.h"
#include "render/Texture.h"
#include <SDL3/SDL_gpu.h>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

class GpuDevice;
struct Model;
class AssetWatcher;
class RenderPipeline;
class AsyncLoader;
struct ModelData;
struct ModelEdit;
struct Terrain;
class TerrainRenderer;
class FluidRenderer;
class RayTracer;
class Dlss;
struct RtInstance;
struct RtFrame;

// Who is in the shadow maps for a mesh that casts shadows. Where many meshes stand still together, one plain mesh of the
// same shape can stand in for them there: they are Proxied, it is a Proxy, and nobody sees it. (Ray tracing leaves
// proxies out and traces the shadows of what they stand for.)
enum class ShadowMaps : u8 { Self, Proxied, Proxy };

// Metal/roughness PBR material (glTF 2.0 model). Colours are sRGB.
// Alpha < 1 draws the mesh as transparent (sorted, no depth write).
struct Material {
    // The first four fields keep their order so Material{color, emissive, unlit} still works.
    vec4 color{1.0f};               // base colour (albedo for dielectrics, F0 for metals)
    vec3 emissive{0.0f};            // sRGB emitted colour
    bool unlit = false;             // colour + emissive only, no lighting
    TextureRef albedo = {};              // optional; multiplied with color (sRGB)

    float emissiveIntensity = 1.0f; // HDR multiplier for emissive (flames: 4-20)
    float metallic = 0.0f;          // 0 dielectric .. 1 metal
    float roughness = 0.6f;         // 0 mirror .. 1 matte
    float normalScale = 1.0f;       // strength of the normal map
    float occlusionStrength = 1.0f; // strength of the baked AO map
    bool castShadows = true;
    ShadowMaps shadowMaps = ShadowMaps::Self;

    TextureRef normalMap = {};           // optional; tangent-space, OpenGL (+Y) convention (linear)
    TextureRef metallicRoughness = {};   // optional; glTF packing: G = roughness, B = metallic (linear)
    TextureRef occlusion = {};           // optional; R = ambient occlusion (linear)
    TextureRef emissiveMap = {};         // optional; multiplied with emissive (sRGB)

    // Breaking up repetition on tiled surfaces (floors, walls, terrain):
    float antiTiling = 0.0f;        // 0 off .. 1: textures shift randomly between tiles, so no grid shows
    float macroVariation = 0.0f;    // 0 off .. 1: large-scale world-space blotches in colour and roughness
    float detailScale = 0.0f;       // > 0: the normal map again at this many times the frequency, for close-up grain
    float detailStrength = 0.5f;

    // Wet surfaces: darker and glossier (porous materials soak water up), with optional
    // puddles in world space on upward-facing parts, which are nearly mirror-flat.
    float wetness = 0.0f;           // 0 dry .. 1 soaked
    float puddles = 0.0f;           // 0 none .. 1: how much of the upward surface pools water
    float puddleScale = 0.6f;       // puddles per metre (smaller = larger puddles)

    // Clear glass and liquids. Ray tracing bends light through the mesh, which has to be closed;
    // without it the mesh is blended over what is behind it with the alpha of `color`.
    bool glass = false;
    float ior = 1.5f;               // index of refraction: water 1.33, glass 1.5, crystal 1.55
    float tintDistance = 0.05f;     // metres of it that tint light with the base colour once

    // Painted storybook: paint flaking off the surface (the PaintLayer component sets these).
    // Where it is gone the surface is what lies under the paint: flat, smooth and too perfect,
    // and the painterly post-process (PostProcess::painterly) leaves it crisp.
    float paintLoss = 0.0f;         // 0 all painted .. 1 none left
    float flakeSize = 0.12f;        // metres across a typical flake
    float paintSeed = 0.0f;         // where the flakes fall
    vec3 underColor{0.91f, 0.89f, 0.85f}; // sRGB colour under the paint
    float underRoughness = 0.22f;
    float underGrid = 0.5f;         // 0 .. 1: a fine, perfectly regular grid on the bare surface
    vec3 seamColor{0.72f, 0.45f, 0.20f}; // sRGB glow along the edges of the flakes
    float seamGlow = 0.0f;          // HDR intensity of that glow (0 = none)
    // The mesh moves: brush strokes are laid out on it instead of on the world it moves through.
    // World::render sets it for entities that have moved; skinned meshes always count as moving.
    bool paintMoves = false;
    float silts = 0.0f; // m up from a terrain that its sand and wet cling to the surface, for what stands on it and never moves
};

// The texture maps of a Material as scene files save them (MeshRenderer): JSON key, member, and
// whether the image is colour (sRGB) or data (linear).
struct MaterialMap {
    const char* key;              // "Albedo Map"
    TextureRef Material::*member; // &Material::albedo
    bool srgb;
};
const std::vector<MaterialMap>& materialMaps();

enum class LightFalloff : u8 {
    Physical, // inverse-square, faded to zero at the radius (default)
    Smooth,   // the old engine curve: (1 - (d/r)^2)^2, brighter far from the light
};

// A point light, or a spot light when spotAngle is set.
struct PointLight {
    vec3 position{0.0f};
    vec3 color{1.0f};           // sRGB
    float intensity = 1.0f;     // brightness at 1 m (physical falloff)
    float radius = 10.0f;       // light fades smoothly to zero at this distance
    bool castShadows = true;    // considered for a shadow map (the most important ones get one)
    float volumetric = 1.0f;    // how strongly it lights the fog (halo / shafts); 0 = not at all
    float sourceRadius = 0.03f; // size of the emitter, softens highlights (metres)
    // Spot light: cone around `direction`. spotAngle is the full outer angle in degrees;
    // 0 means an omni point light. spotSoftness is the fraction of the cone that fades.
    vec3 direction{0.0f, -1.0f, 0.0f};
    float spotAngle = 0.0f;
    float spotSoftness = 0.25f;
    // Who this light is from frame to frame (World::render: the entity id + 1); 0 = no
    // identity. Lets keepImportantLights favour the lights it kept last frame.
    u32 id = 0;
};

// A local reflection probe in this frame (World::render submits ReflectionProbe
// components). It is used only while the baked lighting (Renderer::setBakedLighting) has
// a cube map with its key. Each mesh takes the probe whose box holds its bounds centre
// (the smallest such box); the probe fades into the camera probe over blendDistance.
// The box is oriented (the entity's rotation): influence, fade and box projection all
// happen in the box's own frame.
struct LocalReflectionProbe {
    u32 key = 0;              // BakedReflectionProbe::key (the entity id)
    OrientedBox box;          // influence box, world space
    float blendDistance = 1.0f;
    float intensity = 1.0f;
    bool boxProjection = true;
};

// A light probe volume in this frame (World::render submits every LightProbeVolume): used
// while the baked lighting has a volume with this key. Its box is the baked one. Up to
// Renderer::kMaxLightVolumes are used per frame (the nearest to the camera); each mesh
// reads the ones its bounds touch, blended per pixel by their fade at the edges.
struct LocalLightVolume {
    u32 key = 0;
    float intensity = 1.0f;
    float blendDistance = 1.0f;
};

// One offline capture of the scene into a prefiltered cube map (the editor's bake).
struct ProbeCaptureRequest {
    vec3 position{0.0f};
    u32 size = 128;           // texels per face edge (power of two, 16..512)
    u64 id = 0;               // echoed in the result: tells a tool which request it answers
};
struct ProbeCaptureResult {
    u64 id = 0;               // ProbeCaptureRequest::id
    vec3 position{0.0f};
    u32 size = 0, mips = 0;
    std::vector<u16> texels;  // as BakedReflectionProbe::texels (RGBA16F, mip-major, then face)
};

struct Environment {
    vec3 clearColor{0.05f, 0.05f, 0.08f}; // sRGB; background where nothing is drawn
    vec3 ambient{0.08f, 0.08f, 0.1f};     // sRGB; light from everywhere (sky / bounce)
    float ambientIntensity = 1.0f;
    LightFalloff falloff = LightFalloff::Physical;

    // Fog. fogColor is what the fog looks like lit only by the ambient light; lights add
    // their own glow on top when volumetric fog is on. fogStart..fogEnd sets the density
    // (2% visibility left at fogEnd) unless fogDensity is set.
    bool fog = false;
    vec3 fogColor{0.05f, 0.05f, 0.08f};
    float fogStart = 10.0f;
    float fogEnd = 60.0f;
    float fogDensity = 0.0f;         // extinction per metre; 0 = derive from start/end
    float fogAnisotropy = 0.55f;     // 0 even scattering .. 0.9 strong forward glow around lights
    float fogHeightFalloff = 0.0f;   // > 0: fog thins with height above fogHeight
    float fogHeight = 0.0f;
    float fogNoise = 0.35f;          // 0 uniform .. 1 thick drifting wisps
    float fogNoiseScale = 0.35f;     // wisps per metre
    vec3 fogWind{0.25f, 0.02f, 0.1f}; // m/s drift of the wisps
    float fogLightScattering = 0.4f; // multiplier for light glow in the fog

    // Sun (or moon): one directional light, with cascaded shadows and light shafts in the fog.
    bool sun = false;
    vec3 sunDirection{-0.4f, -0.8f, -0.3f}; // the direction the light travels
    vec3 sunColor{1.0f, 0.95f, 0.85f};       // sRGB
    float sunIntensity = 3.0f;               // 1 lights a white surface facing the sun to white
    float sunAngle = 0.53f;                  // apparent diameter in degrees: softer shadows, wider highlights
    bool sunShadows = true;
    float sunVolumetric = 1.0f;              // light shafts in the fog (0 = none)
    // Sky: an atmosphere lit by the sun (Rayleigh + Mie single scattering) instead of
    // clearColor. Needs the sun; also what reflections and bounce light see outdoors.
    bool sky = false;
    float skyIntensity = 1.0f;
    float skyHaze = 1.0f;                    // aerosols: 0 crisp blue .. 4 hazy, bright horizon
    vec3 groundColor{0.25f, 0.22f, 0.2f};    // sRGB albedo below the horizon

    // Clouds: one drifting layer on the sky, also in reflections (needs `sky`). cloudCover 0: none,
    // the sky is exactly the atmosphere above. Towards the horizon the layer ends in the fog's colour.
    float cloudCover = 0.0f;                 // 0 none .. 0.5 broken .. 1 closed
    float cloudDensity = 0.6f;               // 0 a thin bright veil .. 1 heavy, dark underneath
    float cloudScale = 700.0f;               // metres across the big clumps
    vec3 cloudColor{0.62f, 0.65f, 0.68f};    // sRGB; the underside where it is thin
    vec2 cloudWind{5.0f, 2.0f};              // m/s over the ground, along x and z
    vec2 cloudOffset{0.0f};                  // metres it has drifted besides: for games that move it by their own clock
    float cloudHorizon = 14.0f;              // how low the haze at the horizon stays: 4 half the sky .. 30 a thin band
    float cloudShadows = 0.0f;               // share of the sunlight that thick cloud keeps from the ground
    float cloudBreak = 0.0f;                 // > 0: far out the layer opens and light comes in under it, up to about this many degrees
    float cloudBreakOpen = 0.8f;             // how open it is there: 0 as overhead .. 1 hardly a cloud left
    // Light from the sky as it is (clouds, sun side, horizon) instead of `ambient` and the probe's: 0 .. 1.
    // For outdoors; what is wet or smooth then mirrors the sky wherever it stands.
    float skyLight = 0.0f;
    // Fog has the colour of the sky behind it instead of fogColor, so that nothing far ends in a step against
    // the sky. fogColor and fogSunColor are then the horizon itself, away from the sun and towards it.
    bool fogOfSky = false;
    vec3 fogSunColor{0.0f};                  // sRGB; black: the same all round
    float fogSunNarrow = 3.0f;               // 1 half the horizon .. 8 only round the sun

    // Wet weather, on every mesh and terrain, on top of what each Material has itself. Rough things
    // (concrete, sand, cloth) get darker, smooth ones only glossier. Meshes that move hold no puddles.
    float wetness = 0.0f;                    // 0 dry .. 1 soaked
    float puddles = 0.0f;                    // 0 none .. 1: how much of the level ground stands in water
    float puddleScale = 0.3f;                // puddles per metre
    float rain = 0.0f;                       // 0 .. 1: rings on puddles and on water volumes (the drops are the game's)
    // What a falling sea has left wet: everything below a world height.
    float wetLine = 0.0f;                    // m
    float wetLineSoft = 0.4f;                // m to either side, ragged
    float wetLineStrength = 0.0f;            // wetness below it; 0 = off
    float wetLinePuddles = 0.0f;             // puddles below it

    // Rooms the sky does not reach: ambient light, probe reflections and rain stay out of them.
    // How much daylight gets to each place in a room, through its doors and holes, and from where: shaders/rooms.hlsli.
    struct RoomDaylight {
        ivec3 counts{0};                     // points along each side, the first and last on the walls; at most kMaxRoomPoints
        std::vector<u8> points;              // 4 bytes each, x fastest, then y: rgb the side it comes from (0.5: from everywhere), a its root
    };
    static constexpr ivec3 kMaxRoomPoints{24, 10, 40};
    struct DarkRoom {
        AABB box;
        std::shared_ptr<const RoomDaylight> daylight; // null: `dark` alone, the same all over the room
        float dark = 1.0f;                   // 0 as outside .. 1 no light but the lamps
        float pits = 3.0f;                   // m below its floor that are still in it: trenches. 0 for a room that stands clear of the ground
    };
    static constexpr int kMaxDarkRooms = 6;
    std::array<DarkRoom, kMaxDarkRooms> darkRooms{};
    int darkRoomCount = 0;

    // Reflection probe (also needs RenderSettings::reflectionProbe). The scene is captured
    // around probePosition, or around the camera when probeFollowsCamera is set. For a room,
    // set the box to its walls: reflections then line up with the room (parallax correction).
    bool reflections = true;
    bool probeFollowsCamera = true;
    vec3 probePosition{0.0f};
    vec3 probeBoxMin{0.0f};          // box used when max > min on every axis
    vec3 probeBoxMax{0.0f};
    float reflectionIntensity = 1.0f;
    float bounceLight = 1.0f;        // diffuse light bounced off the surroundings (0 = off)
    float whitest = 0.0f;            // no surface throws back more light than this: white paint under a bright sky keeps its detail (0 = off)
    // Off: once baked reflection probes are in use (Renderer::setBakedLighting), the camera
    // probe stops capturing the scene every frame; outside every probe's box surfaces then
    // reflect the flat ambient light. Saves the capture's cost in baked levels.
    bool realtimeProbe = true;

    // Per-scene shadow quality on top of the machine's RenderSettings.
    float shadowDistance = 0.0f;     // > 0: metres of sun shadows from the camera (overrides RenderSettings::shadowDistance)
    float shadowSoftness = 1.0f;     // multiplies RenderSettings::shadowSoftness

    PostProcess post;
};

// How particles combine with what is behind them.
enum class ParticleBlend : u8 {
    Additive,      // adds light (fire, sparks, magic); order doesn't matter
    Alpha,         // covers what is behind by alpha (smoke, dust); sorted back to front
    Premultiplied, // texture colour already multiplied by alpha: one texture can both cover and glow
};

enum class ParticleRenderMode : u8 {
    Billboard, // square facing the camera, rotated by the particle's rotation
    Stretched, // long along the particle's velocity (sparks, rain)
    Upright,   // standing on end and turning to the camera only sideways (splashes)
    Level,     // lying flat, turned by the particle's rotation (rings on water)
};

// One particle as the GPU draws it (shaders/particle.vert.hlsl).
struct ParticleInstance {
    vec4 positionSize;     // world-space centre, size in metres
    vec4 color;            // linear rgb (HDR), alpha
    vec4 velocityRotation; // world velocity (m/s), rotation (radians)
    vec4 frame;            // x = flipbook frame, y = the one it fades into, z = how far (0..1), w = 1: flipped left to right
};
static_assert(sizeof(ParticleInstance) == 64);

// How one emitter's particles are drawn (see particles/Particles.h).
struct ParticleDrawParams {
    ParticleBlend blend = ParticleBlend::Additive;
    ParticleRenderMode mode = ParticleRenderMode::Billboard;
    float stretch = 0.05f;   // Stretched: seconds of motion the quad covers
    TextureRef texture = {}; // nullptr: a soft round dot
    int flipbookColumns = 1;
    int flipbookRows = 1;
    float softness = 0.25f;  // depth fade distance in metres (soft particles); 0 = hard
    float lit = 0.0f;        // 0 unlit .. 1 lit by ambient, sun and point lights
    vec2 pivot{0.0f};        // the point of the quad that sits on the particle, -1..1 from its middle
    bool blendFrames = false; // use the instances' second frame, and never sample a neighbouring frame
    float roundness = 0.0f;  // lit: 0 flat, 1 shaded like a ball by the sun and the sky
    bool gas = false;        // the texture holds light and heat, not colour (ParticleEmitter::gas)
    float glow = 0.0f;       // gas: how bright its heat shines
    AABB bounds{};           // world bounds, for sorting between emitters
};

// A mark on a surface (bullet hole, footprint, tyre track): a flat box that holds the surface; what
// lies in it takes the picture (render/RendererDecals.cpp, shaders/decal.*.hlsl). The box may
// stand off the surface or hang over an edge: nothing shows there.
struct DecalInstance {
    vec4 centerStrength;  // world middle; strength at the start (v0): 0 nothing, 1 as in the atlas
    vec4 acrossHalfWidth; // unit axis along u; half width in metres
    vec4 alongHalfLength; // unit axis along v, square to the other; the surface's normal is cross(across, along)
    vec4 uv{0.0f, 0.0f, 1.0f, 1.0f}; // in the atlas: u0, v0 (at the start), u1, v1. v may run on past 1: it repeats
    vec4 shape{0.05f, 0.0f, 0.0f, 1.0f}; // half depth in metres; metres that the start and the end run along per metre across; strength at the end
};
static_assert(sizeof(DecalInstance) == 80);

struct RenderStats {
    u32 drawCalls = 0;
    u32 instances = 0;
    u32 triangles = 0;
    u32 skinnedDraws = 0;     // skinned meshes submitted
    u32 joints = 0;           // joint matrices uploaded
    u32 lights = 0;         // drawn (at most Renderer::kMaxPointLights)
    u32 droppedLights = 0;  // submitted but left out this frame (least important first)
    u32 shadowedLights = 0;
    u32 shadowDraws = 0;      // into shadow maps, of the sun and of lamps
    u32 sunShadowDraws = 0;   // those of them for the sun
    u32 shadowCubes = 0;      // point light cubes drawn; the other shadowed lights reused last frame's
    u32 probeDraws = 0;
    u32 particles = 0;        // particle instances drawn
    u32 particleDraws = 0;    // one per emitter
    u32 decals = 0;           // decal boxes drawn
    u32 localProbes = 0;      // baked reflection probes in use this frame
    u32 probeInstances = 0;   // meshes lit by one of them
    bool lightVolume = false; // a baked light probe volume is in use
    u32 lightVolumes = 0;     // baked light probe volumes in use this frame
    u32 volumeInstances = 0;  // meshes inside (touching) one of them
    u32 probeCaptures = 0;    // offline probe captures rendered this frame (bake)
    ivec2 renderSize{0};      // internal 3D resolution
    bool rayTracing = false;  // what was really on, after falling back from the settings
    bool dlss = false;
    bool rayReconstruction = false;
};

// One mesh of a preview scene (Renderer::renderPreview).
struct PreviewDraw {
    const Mesh* mesh = nullptr;
    mat4 model{1.0f};
    Material material;
};

// A small scene of its own for asset thumbnails: nothing in it comes from, or leaks
// into, the frame being drawn. Lit by `ambient`, the sun fields of `environment`
// (direction, colour, intensity; no shadows) and `lights`. Fog, sky, shadows,
// reflections and all post-processing are off.
struct PreviewScene {
    std::vector<PreviewDraw> draws;
    Camera camera;
    Environment environment;
    std::vector<PointLight> lights; // at most Renderer::kMaxPointLights
    float exposure = 1.0f;          // linear multiplier before tonemapping
};

// Offscreen colour target for Renderer::renderUi (tools: the editor's UI canvas). Owns its
// texture (the renderer's LDR format, sampleable) and a vertex buffer; both are released
// with it. Reused across frames; resized on demand.
class UiRenderTarget {
public:
    UiRenderTarget() = default;
    ~UiRenderTarget() { release(); }
    UiRenderTarget(const UiRenderTarget&) = delete;
    UiRenderTarget& operator=(const UiRenderTarget&) = delete;
    SDL_GPUTexture* texture() const { return m_texture; }
    ivec2 size() const { return m_size; }
    void release();

private:
    friend class Renderer;
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUTexture* m_texture = nullptr;
    SDL_GPUBuffer* m_vertices = nullptr;
    u32 m_capacity = 0;
    ivec2 m_size{0};
};

// How much a light matters to a view from `cameraPos`: its brightness (intensity times
// colour luminance) times its reach, falling off with the distance from the camera to
// the edge of its range (0 inside it). Disabled-looking lights (intensity or radius 0)
// score 0.
float lightImportance(const PointLight& light, const vec3& cameraPos);
// Keeps the `max` most important lights (lightImportance; a NaN score counts as 0), in
// their submission order; returns how many were dropped. `kept`, if given, holds the ids
// (PointLight::id) kept last frame and is updated to this frame's: those lights score
// kKeptLightBonus times more, so lights near the cut-off don't swap in and out as the
// camera moves.
inline constexpr float kKeptLightBonus = 1.25f;
size_t keepImportantLights(std::vector<PointLight>& lights, const vec3& cameraPos, size_t max,
                           std::vector<u32>* kept = nullptr);

class Renderer {
public:
    // Point and spot lights drawn per frame (the shaders' MAX_POINT_LIGHTS). More can be
    // submitted: each frame the most important ones are kept (keepImportantLights) and a
    // warning is logged once.
    static constexpr u32 kMaxPointLights = 32;
    static constexpr u32 kMaxShadowedLights = 8;

    explicit Renderer(GpuDevice& device, JobSystem* jobs = nullptr); // jobs: asyncLoader()'s, and what it makes for itself
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    MeshRef createMesh(const MeshData& data);
    // Named meshes ("cube", "sphere", "plane" built in) for scene files and the editor.
    MeshLibrary& meshes() { return m_meshes; }
    TextureRef createTexture(const Image& image, bool srgb = true, bool mipmaps = true);
    // Load a PNG/JPG from the assets folder. Cached by path; nullptr on failure.
    // srgb = true for colour maps (albedo, emissive), false for data maps (normal, roughness, AO).
    TextureRef loadTexture(const std::string& assetPath, bool srgb = true);
    const TextureRef& whiteTexture() const { return m_white; }
    // Load a glTF 2.0 model (.glb / .gltf, e.g. exported from Blender) from the assets folder.
    // PBR materials (base colour, metallic-roughness, normal, occlusion, emissive) come along.
    // Cached by path; nullptr on failure. Pictures in files of their own go through loadTexture(),
    // so models that share them share the texture.
    Ref<Model> loadModel(const std::string& assetPath);
    // Asynchronous loads: return at once, read and decode on a JobSystem worker and
    // upload to the GPU on the main thread within the asyncLoader() budget. Until then
    // a model has no parts (draws nothing, Model::loading is true) and a texture is a
    // 1x1 placeholder (white, or a flat normal for linear maps). Same cache as the
    // synchronous calls: an asset loads once, and loadModel / loadTexture of an asset
    // that is still loading finishes it on the spot. Without a JobSystem
    // (asyncLoader().setJobSystem, done by the Application) they load synchronously.
    Ref<Model> loadModelAsync(const std::string& assetPath);
    // The same with a change to what was read before it goes to the GPU (ModelEdit, render/Model.h), such as merging
    // parts. Each edit of a file is a model of its own in the cache.
    Ref<Model> loadModel(const std::string& assetPath, const ModelEdit& edit);
    Ref<Model> loadModelAsync(const std::string& assetPath, const ModelEdit& edit);
    TextureRef loadTextureAsync(const std::string& assetPath, bool srgb = true);
    // Budget, stats and the per-frame upload step (the Application calls update()).
    AsyncLoader& asyncLoader() { return *m_async; }

    // Quality settings. Change any time; render targets are rebuilt as needed.
    RenderSettings& settings() { return m_settings; }
    const RenderSettings& settings() const { return m_settings; }
    // The frame being drawn is painted (PostProcess::painterly); between beginFrame and endFrame.
    bool soaks() const { return m_env.wetness > 0.0f || m_env.wetLineStrength > 0.0f; } // the ground is wet from rain or tide
    bool painterly() const { return m_settings.painterly && m_env.post.painterly > 0.0f; }
    void setSettings(const RenderSettings& s) { m_settings = s; }
    // Changes the settings for the duration of every endFrame, whatever the game sets them to
    // (command line options). settings() keeps returning the game's.
    void setSettingsOverride(std::function<void(RenderSettings&)> change) { m_settingsOverride = std::move(change); }
    // Whether RenderSettings::rayTracing / AntiAliasing::DLSS do anything on this machine. The
    // first call sets them up (a moment's work).
    bool rayTracingSupported();
    bool dlssSupported();

    void beginFrame(const Camera& camera, const Environment& env = {});
    void drawMesh(const Mesh& mesh, const mat4& model, const Material& material);
    // Draw a skinned mesh (Mesh::skinned()) in a pose: skinMatrices holds one matrix per
    // skeleton joint (Animator::skinMatrices() or Model::restSkinMatrices) and deforms the
    // mesh before `model` places it. Skinned meshes are never instanced. With an unskinned
    // mesh or no matrices this is drawMesh.
    void drawSkinnedMesh(const Mesh& mesh, const mat4& model, const Material& material,
                         std::span<const mat4> skinMatrices);
    // Draw a terrain (terrain/Terrain.h) with its corner at `origin`: chunked level of
    // detail, layered materials, grass and mesh foliage, in every pass (World::render does
    // this for Terrain components). The terrain's data must stay alive until endFrame().
    void drawTerrain(const Terrain& terrain, const vec3& origin);
    // Liquids (render/Liquid.h): a water volume's surface, and a particle liquid drawn as
    // one smooth surface. Both are lit, refract and tint the scene behind them, and go on
    // screen after the opaque geometry and before the transparent meshes and particles
    // (FluidSystem::render does this for a Scene's WaterVolume and Fluid components).
    void drawWater(const WaterDraw& water);
    void drawFluid(const FluidDraw& fluid);
    const FluidRenderStats& fluidStats() const;
    // Any number per frame; endFrame keeps the kMaxPointLights most important.
    void addPointLight(const PointLight& light);
    // The underside of something that moves: it keeps the sky off the ground below it. The screen shows no
    // undersides, so screen-space occlusion alone leaves a vehicle floating. A rectangle by its middle and two
    // half sides; any number per frame, the kMaxUndersides nearest to the camera count.
    struct Underside {
        vec3 middle, across, along;
    };
    void addUnderside(const Underside& u) { m_undersides.push_back(u); }
    static constexpr u32 kMaxUndersides = 16; // as in ssao.frag.hlsl
    // Baked lighting (render/BakedLighting.h): cube maps of the local reflection probes
    // and the light probe volume. Kept until replaced (nullptr = none); uploaded to the
    // GPU when the pointer changes. The Application passes Scene::bakedLighting each frame.
    void setBakedLighting(std::shared_ptr<const BakedLighting> baked);
    const std::shared_ptr<const BakedLighting>& bakedLighting() const { return m_baked; }
    // This frame's local reflection probes and light probe volume (World::render adds
    // them from ReflectionProbe / LightProbeVolume components). At most kMaxLocalProbes
    // probes are used per frame (the nearest to the camera).
    void addReflectionProbe(const LocalReflectionProbe& probe);
    void addLightProbeVolume(const LocalLightVolume& volume);
    static constexpr u32 kMaxLocalProbes = 8;
    static constexpr u32 kMaxLightVolumes = 8;

    // Offline probe capture (lighting bakes): the next endFrame renders the frame's opaque
    // meshes around request.position into a cube map (sky, sun, lights, shadows, the camera
    // probe as bounce light; no screen-space effects), prefilters it by roughness like the
    // camera probe and reads it back (waiting for the GPU). False if one is already pending.
    // takeProbeCapture() returns the result once (after that endFrame).
    bool requestProbeCapture(const ProbeCaptureRequest& request);
    bool probeCapturePending() const { return m_captureRequest.has_value(); }
    void cancelProbeCapture() { m_captureRequest.reset(); }
    std::optional<ProbeCaptureResult> takeProbeCapture();
    // World-space lines (debug drawing): unlit, 1 pixel wide, hidden behind scene
    // geometry, drawn over the finished image (after post-processing, before the
    // overlay) so they stay crisp. Colours are sRGB; alpha blends. Cleared each frame.
    void drawLine(const vec3& a, const vec3& b, const vec4& color);
    void drawLines(std::span<const DebugLine> lines);
    // Draw one emitter's particles (one instanced draw, after the transparent meshes,
    // blended, depth-tested without depth writes). The data is copied.
    void drawParticles(std::span<const ParticleInstance> particles, const ParticleDrawParams& params);
    // Marks on the opaque surfaces, one instanced draw per call, under liquids, glass and particles.
    // They multiply the lit picture, so they need no lighting. `atlas` is not a colour texture: red
    // is the factor (0.5 changes nothing, 0 is black, 1 twice as bright), green and blue the slope of the dent
    // across and along (0.5 flat); `relief` is how much its walls catch of the sun. The data is copied.
    void drawDecals(std::span<const DecalInstance> decals, const TextureRef& atlas, float relief = 0.0f);
    // The camera of the frame being recorded (beginFrame).
    const Camera& camera() const { return m_camera; }
    // Whether world-space bounds touch the view frustum of the frame being recorded.
    bool inView(const AABB& bounds) const;
    Overlay2D& overlay() { return m_overlay; }
    // Game UI shapes, images and TrueType text (ui/UiDraw.h), drawn after the overlay's
    // shapes and before its fades. Scene::ui() fills it; cleared each frame.
    UiDrawList& uiDrawList() { return m_ui; }
    void endFrame();

    // Seconds since the previous frame, for animated effects and eye adaptation. The
    // Application sets it every frame (fixed under --frames, so captures repeat exactly);
    // if nobody does, the renderer measures wall-clock time itself.
    // Changes how every frame is graded, on top of what its scene says, without the scene knowing: a switch of
    // looks that works in all scenes of a game. nullptr: nothing.
    void setPostFilter(std::function<void(PostProcess&)> filter) { m_postFilter = std::move(filter); }
    void setFrameTime(float seconds) { m_externalDt = seconds; }

    // Forget temporal history (TAA, exposure) after a camera cut or teleport.
    void resetHistory() { m_resetHistory = true; }

    // Save the next frame to a PNG file (path relative to the working directory).
    // Several requests in one frame each get a copy of that frame. maxWidth > 0
    // scales the image down (box filter) to at most that width (thumbnails).
    void requestCapture(std::string path, u32 maxWidth = 0) { m_capturePaths.push_back({std::move(path), maxWidth}); }

    // --- Tools (editor) ---
    // Render the scene into an offscreen texture of this size instead of the
    // window. {0, 0} (the default) follows the window. While a size is set the
    // scene is not copied to the window; a UI pass is expected to show it.
    void setViewportSize(ivec2 size) { m_viewportSize = size; }
    ivec2 viewportSize() const { return m_viewportSize; }
    // The final image (tonemapped, overlay included), sampleable. It can change
    // when the size changes; old ones stay alive for a few frames.
    SDL_GPUTexture* sceneTexture() const { return m_ldr.texture; }

    // Called every frame after the scene has been drawn (and copied to the
    // window unless a viewport size is set), before the frame is submitted.
    // The callback records its own passes onto the swapchain texture.
    using UiPass = std::function<void(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32 width, u32 height)>;
    void setUiPass(UiPass pass) { m_uiPass = std::move(pass); }

    // Renders a preview scene into a size x size RGBA8 image (sRGB, alpha = coverage, so
    // the background is transparent) and returns it. For asset thumbnails in tools.
    //
    // It is a separate, self-contained pass: its own command buffer, colour / depth
    // targets and instance buffer, drawn with the reflection probe's forward pipeline
    // (lit PBR without screen-space effects) at twice the size, read back, then
    // tonemapped and downsampled on the CPU. It doesn't touch the frame graph, the
    // temporal history or the draw lists, so it can be called at any time on the
    // render thread, also between beginFrame() and endFrame(). It waits for the GPU
    // (a few milliseconds for a small image), so do a few per frame at most.
    // Returns an empty image (width 0) if the scene has nothing to draw or on failure.
    Image renderPreview(const PreviewScene& scene, u32 size = 128);

    // Draws a UI draw list (ui/UiDraw.h, coordinates in pixels of `size`) into an offscreen
    // target, cleared to `clearColor` (sRGB), with the game UI pipeline: the same shading
    // the game gets. Own command buffer, submitted at once (it doesn't touch the frame), so
    // the texture can be shown by a UI pass later in the frame. For tools (the editor's UI
    // canvas). False on failure.
    bool renderUi(const UiDrawList& list, UiRenderTarget& target, ivec2 size, vec4 clearColor);
    // Same, read back into an RGBA8 image (sRGB). Waits for the GPU: thumbnails, tests.
    Image renderUiImage(const UiDrawList& list, ivec2 size, vec4 clearColor);

    const RenderStats& stats() const { return m_stats; } // from the last finished frame

    // GPU time per render pass (render/GpuTimer.h: fence-based, as SDL3 GPU has no timestamp
    // queries). Off by default: on, each pass is submitted on its own with a fence. Results
    // come a frame or two late: gpuFrameTiming() is the newest measured frame (frame == 0:
    // none yet), and the passes are attached to ProfileRecorder's frames while it records.
    void setGpuTiming(bool on);
    bool gpuTiming() const { return m_gpuTiming; }
    const GpuFrameTiming& gpuFrameTiming() const { return m_gpuFrame; }
    bool supportsWireframe() const { return m_wireframePipeline && m_skinnedWireframePipeline; }
    ivec2 frameSize() const { return {static_cast<int>(m_width), static_cast<int>(m_height)}; }
    GpuDevice& device() const { return m_device; }
    // Hot reload: loadTexture / loadModel register their files here (the Application sets it).
    void setAssetWatcher(AssetWatcher* watcher) { m_assetWatcher = watcher; }

private:
    friend struct RendererHotReload; // render/AssetReload.cpp
    friend class TerrainRenderer;    // render/TerrainRenderer.cpp
    friend class FluidRenderer;      // render/FluidRenderer.cpp
    // GPU part of loadModel: meshes and textures of `data` into `model` (which has no parts yet).
    void buildModel(const std::string& assetPath, ModelData& data, Model& model, bool async);
    struct InstanceData {
        mat4 model;
        mat4 normalMatrix;
        vec4 color;     // linear rgb, alpha
        vec4 emissive;  // linear rgb * intensity, w = 1 unlit
        vec4 surface;   // metallic, roughness, normalScale, occlusionStrength
        vec4 flags;     // x = has normal map, y = has metal/rough map, z = has AO map, w = has emissive map
        vec4 variation; // anti-tiling, macro variation, detail scale, detail strength
        vec4 wet;       // wetness, puddles, puddle scale, local probe and volumes (resolveLocalLighting)
        vec4 paint;     // paint loss, flakes per metre, seed, grid on the bare surface
        vec4 under;     // linear colour under the paint, its roughness
        vec4 seam;      // linear glow along the flake edges * intensity, 1 = the mesh moves (Material::paintMoves), below 0: metres that it silts up
    };
    static_assert(sizeof(InstanceData) == 272);

    // Textures bound for a draw: albedo, normal, metallicRoughness, occlusion, emissive.
    using TextureSet = std::array<const Texture*, 5>;

    static constexpr u32 kNotSkinned = ~0u;

    struct DrawItem {
        const Mesh* mesh;
        TextureSet textures;
        u32 instance;     // index into m_instances (submission order)
        float sortKey;    // view distance, for transparent sorting
        bool castShadows;
        u32 firstJoint = kNotSkinned; // index into m_joints of this draw's first skin matrix
        float ior = 0.0f;             // > 0: glass
        float tintDistance = 0.0f;
        ShadowMaps shadowMaps = ShadowMaps::Self;
    };

    struct Batch {
        const Mesh* mesh;
        TextureSet textures;
        u32 firstInstance;
        u32 count;
        AABB worldBounds; // union of instance bounds, for shadow culling
        bool castShadows;
        u32 firstJoint = kNotSkinned; // skinned batches hold exactly one instance
        bool paint = false;           // an instance has lost paint (the paint mask pass draws it)
        bool moves = false;           // an instance carries its brush strokes along (so does that pass)
        ShadowMaps shadowMaps = ShadowMaps::Self;
    };

    // The static and the skinned variant of one mesh pipeline (same state, other vertex shader).
    struct MeshPipelines {
        SDL_GPUGraphicsPipeline* base = nullptr;
        SDL_GPUGraphicsPipeline* skinned = nullptr;
        bool motion = false; // they also read last frame's transforms (G-buffer)
    };

    struct Target {
        SDL_GPUTexture* texture = nullptr;
        u32 width = 0, height = 0;
        SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    };

    // One cube of m_shadowMaps. A light keeps its cube while it stays where it is, and the cube
    // is only drawn again when the light or a caster it reaches has changed.
    struct ShadowSlot {
        int light = -1;   // index into m_lights this frame; -1: not used by any
        vec3 position{0.0f};
        float range = 1.0f;
        vec3 direction{0.0f, -1.0f, 0.0f};
        float angle = 0.0f;    // of a spot light, degrees; 0: all around
        bool drawn = false;    // the cube holds shadows for all of the above and casters
        u64 casters = 0;       // what was drawn into it (shadowCasters)
        u64 lastUsed = 0;      // frame index
    };

    void createPipelines();
    void releasePipelines();
    SDL_GPUGraphicsPipeline* makeFullscreenPipeline(const char* fragName, u32 samplers, SDL_GPUTextureFormat format,
                                                    const SDL_GPUColorTargetBlendState& blend = {}, u32 uniforms = 1);
    void ensureTargets(u32 width, u32 height);
    void ensureEffectTargets();
    void releaseTargets();
    void ensureShadowMaps();
    void ensureProbe();
    Target makeTarget(u32 w, u32 h, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage, u32 levels = 1);
    void releaseTarget(Target& t);
    void ensureBuffer(SDL_GPUBuffer*& buffer, u32& capacity, u32 needed, SDL_GPUBufferUsageFlags usage);
    void groupByPlace(std::vector<DrawItem>& items) const;           // heavy runs of one mesh, in order of place
    bool splitsHere(const Batch& batch, const AABB& next) const; // too far from the batch to be culled with it
    void buildBatches(std::vector<DrawItem>& items, bool sortByDistance, std::vector<InstanceData>& out,
                      std::vector<Batch>& batches);
    void collectGpuTimings();
    void bindMaterialTextures(SDL_GPURenderPass* pass, const TextureSet& textures, u32 firstSlot);
    void bindMeshBuffers(SDL_GPURenderPass* pass, bool skinned, bool motion);
    SDL_GPUTextureSamplerBinding standHeight() const; // heights of the terrain that things stand on, or plain white
    // Draws with pipelines.base, which the caller has bound together with the instance
    // buffer; switches to pipelines.skinned (and back) for skinned batches.
    void drawBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const std::vector<const Batch*>& batches,
                     const mat4& viewProj, bool bindMaterials, u32 materialSlot, const MeshPipelines& pipelines);
    void drawBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& batches,
                     const mat4& viewProj, bool bindMaterials, u32 materialSlot, const MeshPipelines& pipelines);
    void selectShadowLights();
    u64 shadowCasters(const std::vector<const Batch*>& casters, const vec3& position, float range) const;
    void updateFrameConstants();

    // Passes (RendererPasses.cpp)
    void passShadows(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& all);
    void setupCascades(const std::vector<Batch>& casters);
    void passSunShadows(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& casters);
    void ensureCascades();
    bool skyVisible() const {
        return m_env.sky && m_env.sun && glm::length(m_env.sunDirection) > 1e-5f &&
               (m_settings.debugView == RenderSettings::Debug::None || m_settings.debugView == RenderSettings::Debug::Lighting);
    }
    void drawSky(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd, const void* frameConstants, u32 size);
    void passPrepass(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque);
    void passMotion(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque);
    void passSSAO(SDL_GPUCommandBuffer* cmd);
    // part: 0 the whole pass; 1 sky and opaque meshes only; 2 transparent meshes
    // only (loading what part 1 stored); 3 the sky only (ray tracing lights the meshes). GPU
    // timing splits it in two.
    void passLighting(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque, const std::vector<Batch>& transparent, int part = 0);
    void passParticles(SDL_GPUCommandBuffer* cmd);
    // Marks on surfaces (RendererDecals.cpp).
    void createDecalPipeline();
    void releaseDecals();
    void uploadDecals(SDL_GPUCommandBuffer* cmd);
    void drawDecalBatches(SDL_GPURenderPass* pass, SDL_GPUCommandBuffer* cmd);
    void passDecals(SDL_GPUCommandBuffer* cmd); // on the traced scene
    void passProbe(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque);
    void passSkyMap(SDL_GPUCommandBuffer* cmd);
    void createCloudNoise();
    AheadJob m_cloudNoiseJob;
    std::shared_ptr<std::vector<u8>> m_cloudNoiseTexels;
    void ensureRoomLight();
    void uploadRoomLight(SDL_GPUCommandBuffer* cmd);
    // Baked lighting (RendererBake.cpp).
    void renderProbeFace(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque, SDL_GPUTexture* cube,
                         SDL_GPUTexture* depth, int face, const vec3& position, u32 size);
    void prefilterProbe(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* raw, SDL_GPUTexture* filtered, u32 size, u32 mips);
    void ensureBakedLighting();
    void resolveLocalLighting(); // picks this frame's probes, writes m_localData and each instance's probe
    bool passProbeCapture(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque); // true: a download was recorded
    void finishProbeCapture();
    void releaseBakedLighting();
    void writeProbeConstants(void* frameConstants) const;
    void passFog(SDL_GPUCommandBuffer* cmd);
    // Ray tracing and DLSS (RendererRt.cpp).
    void renderFrame(); // endFrame, with the final settings
    void ensureNative(bool dlss);
    void resolveFeatures();
    ivec2 internalSize(u32 width, u32 height);
    void updateMaterialSampler();
    void trackMotion();
    void uploadMotion(SDL_GPUCommandBuffer* cmd);
    void gatherRtInstances();
    RtFrame makeRtFrame() const;
    void passUpscale(SDL_GPUCommandBuffer* cmd);
    // What passTemporal does: the TAA, only a copy (FogToPost: into
    // m_post), or only TAA on m_resolved (the painterly pass goes in between).
    enum class Temporal { Full, FogOnly, FogToPost, Resolve };
    void passTemporal(SDL_GPUCommandBuffer* cmd, Temporal part);
    void passCameraEffects(SDL_GPUCommandBuffer* cmd);
    bool painterlyActive() const;
    void passPaintMask(SDL_GPUCommandBuffer* cmd, const std::vector<Batch>& opaque);
    void passPainterly(SDL_GPUCommandBuffer* cmd, const vec2& jitter);
    void passBloom(SDL_GPUCommandBuffer* cmd);
    void passExposure(SDL_GPUCommandBuffer* cmd);
    void passComposite(SDL_GPUCommandBuffer* cmd);
    bool styled() const;
    void passStylize(SDL_GPUCommandBuffer* cmd);
    void passOverlay(SDL_GPUCommandBuffer* cmd, u32 overlayVertexCount, u32 fadeStart);
    void uploadUiFonts(const UiDrawList& list);
    // World-space debug lines (RendererLines.cpp).
    void createLinePipeline();
    void releaseLines();
    void passLines(SDL_GPUCommandBuffer* cmd);
    void fullscreen(SDL_GPUCommandBuffer* cmd, SDL_GPUGraphicsPipeline* pipeline, const Target& dst,
                    std::initializer_list<SDL_GPUTexture*> textures, const void* uniforms, u32 uniformSize,
                    u32 dstLevel = 0, bool load = false, std::initializer_list<SDL_GPUSampler*> samplers = {},
                    std::initializer_list<SDL_Rect> only = {}); // only: these parts of the target (none: all of it)
    void writeCapture(SDL_GPUTransferBuffer* download, u32 width, u32 height);
    static InstanceData makeInstance(const mat4& model, const Material& material);

    GpuDevice& m_device;
    RenderSettings m_settings;
    std::function<void(RenderSettings&)> m_settingsOverride;

    // Pipelines
    SDL_GPUGraphicsPipeline* m_opaquePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_wireframePipeline = nullptr; // optional (line fill mode)
    SDL_GPUGraphicsPipeline* m_skinnedWireframePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_transparentPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_prepassPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_shadowPipeline = nullptr;
    // Skinned variants of the six mesh pipelines above (mesh_skinned.vert).
    SDL_GPUGraphicsPipeline* m_skinnedOpaquePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skinnedTransparentPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skinnedPrepassPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skinnedShadowPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skinnedSunShadowPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skinnedProbePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_overlayPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_uiPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_particleAddPipeline = nullptr;  // additive
    SDL_GPUGraphicsPipeline* m_particleOverPipeline = nullptr; // alpha / premultiplied
    SDL_GPUGraphicsPipeline* m_decalPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_ssaoPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_ssaoBlurPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_fogPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_fogBlurPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_fogOverPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_probePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_sunShadowPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skyPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skyMapPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skyLightPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_probeFilterPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_taaPipeline = nullptr;
    SDL_GPUGraphicsPipeline *m_motionPipeline = nullptr, *m_skinnedMotionPipeline = nullptr, *m_motionTilesPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_cameraFxPipeline = nullptr;
    // Painted storybook (PostProcess::painterly): the paint mask of meshes that lost paint,
    // the structure tensor, the stroke directions, the flattened picture, the dabs and the repaint.
    SDL_GPUGraphicsPipeline* m_paintMaskPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_skinnedPaintMaskPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_paintTensorPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_paintGuidePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_paintFlatPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_paintDabsPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_painterlyPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_dofCocPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_dofPrefilterPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_dofGatherPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_bloomDownPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_bloomUpPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_lumPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_lumDownPipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_exposurePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_compositePipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_stylizePipeline = nullptr;

    SDL_GPUSampler* m_sampler = nullptr;      // trilinear, anisotropic, repeat (materials)
    float m_samplerBias = 0.0f;
    SDL_GPUSampler* m_linearClamp = nullptr;  // post-processing
    SDL_GPUSampler* m_pointClamp = nullptr;   // depth, exact texel reads
    SDL_GPUSampler* m_trilinearClamp = nullptr; // blends mips (reflection probe roughness)
    SDL_GPUSampler* m_uiSampler = nullptr;      // the same, sharper: pictures of the UI drawn smaller than they are
    TextureRef m_white;
    TextureRef m_lensDirt; // made when a scene first asks for it
    TextureRef m_flatNormal;
    std::unordered_map<std::string, std::weak_ptr<Texture>> m_textureCache;
    std::unordered_map<std::string, std::weak_ptr<Model>> m_modelCache;
    std::unique_ptr<AsyncLoader> m_async;
    AssetWatcher* m_assetWatcher = nullptr;

    // Render targets
    SDL_GPUTextureFormat m_ldrFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUTextureFormat m_hdrFormat = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    SDL_GPUTextureFormat m_shadowFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    u32 m_width = 0, m_height = 0;   // window
    u32 m_rw = 0, m_rh = 0;          // internal render resolution
    Target m_depth;                  // depth attachment (render res)
    Target m_sceneDepth;             // R32F copy of depth written by the prepass, for sampling
    Target m_normals;                // RGBA16F: oct normal xy, roughness, metallic
    Target m_motion;                 // RG16F: last frame's uv - this frame's, of what moves by itself
    Target m_motionTiles;            // the longest smear of motion blur in and around every 16 pixels
    Target m_ssao, m_ssaoBlur;       // half res AO
    Target m_hdr;                    // lit scene (render res)
    Target m_fog;                    // half res: rgb in-scatter, a transmittance
    Target m_fogBlur;                // half res: m_fog after the depth-aware denoise
    Target m_history[2];             // TAA output / history (render res, HDR)
    Target m_dofCoc[2];              // depth of field: how far out of focus, this frame and the last
    u32 m_dofCocIndex = 0;
    bool m_dofCocReady = false;      // the last frame wrote m_dofCoc
    Target m_dof[2];                 // depth of field: prefiltered, blurred (half size, HDR)
    Target m_post;                   // after motion blur / DoF (render res, HDR)
    Target m_paintMask;              // render res: 1 where a mesh's paint has flaked off (cleared each painterly frame)
    Target m_paintTensor;            // half of m_post: structure tensor for the brush strokes
    Target m_paintAnchor;            // render res: where on the mesh a pixel is, on moving meshes (w = 1)
    Target m_paintGuide, m_paintFlat; // half of m_post: stroke directions; the flattened picture
    Target m_paintDabs;              // half of m_post: which dab lies on top
    Target m_painted;                // m_post's size: the repainted picture
    bool m_paintBare = false;        // m_paintMask has something in it this frame
    bool m_paintMoving = false;      // so has m_paintAnchor
    std::vector<Target> m_bloom;     // mip chain, half res and down
    std::vector<Target> m_lumChain;  // 64x64 -> 16 -> 4 -> 1 log luminance
    Target m_exposure[2];            // 1x1 adapted exposure, ping-pong
    Target m_plain;                  // m_ldr's size: the tonemapped picture that passStylize changes; made when first wanted
    Target m_ldr;                    // final image (window res), overlay drawn here
    Target m_shadowMaps;             // cube array, 6 * maxShadowedLights layers
    // Sun shadows: one depth layer per cascade.
    static constexpr u32 kMaxCascades = 4;
    Target m_cascades;
    u32 m_cascadeRes = 0, m_cascadeLayers = 0;
    u32 m_activeCascades = 0;        // cascades rendered this frame (0 = no sun shadows)
    mat4 m_cascadeMatrices[kMaxCascades]{};
    vec4 m_cascadeSplits{0.0f}, m_cascadeTexel{0.0f}, m_cascadeDepth{0.0f};
    u32 m_shadowRes = 0, m_shadowCount = 0;
    // Reflection probe: the scene is rendered into m_probeRaw one face per frame; when all six
    // are done it is prefiltered by roughness into m_probe, which the lighting reads.
    Target m_probeRaw;               // cube, full mip chain
    Target m_probe;                  // cube, mip i = GGX roughness i / (mips - 1)
    Target m_probeDepth;
    // The sky alone in all directions, clouds as they are now, for what mirrors it anywhere on the map (the
    // probe stands in one place): shaders/skymap.hlsli. The next one is drawn a share each frame while this one is
    // read, and what is seen moves on with the clouds in between. Without a sky: one black texel.
    static constexpr u32 kSkyMapShares = 16, kSkyLightSize = 8, kCloudNoiseSize = 64;
    Target m_skyMap, m_skyMapNext, m_skyLight;
    Target m_cloudNoise;             // CloudNoise.h
    Target m_roomLight;              // Environment::RoomDaylight of each dark room, one behind the other along z
    std::array<std::shared_ptr<const Environment::RoomDaylight>, Environment::kMaxDarkRooms> m_roomLit;
    u32 m_skyMapShare = 0;           // of the next one
    std::vector<u8> m_skyMapFrame, m_skyMapNextFrame; // the frame's constants when each was begun
    u32 m_probeRes = 0, m_probeMips = 0;
    int m_probeFace = 0;             // next face to capture
    bool m_probeReady = false;       // m_probe holds a complete capture
    vec3 m_probeCapturePos{0.0f};    // where the faces in flight are captured from
    vec3 m_probePos{0.0f};           // where the faces in m_probe were captured from
    // Baked lighting (RendererBake.cpp).
    std::shared_ptr<const BakedLighting> m_baked;
    const BakedLighting* m_bakedUploaded = nullptr; // what m_bakedProbes / m_lightVolume hold
    bool m_bakedDirty = true;
    Target m_bakedProbes;            // cube array: 6 layers per baked probe (a black 4x4 cube when none)
    u32 m_bakedProbeMips = 1;
    Target m_lightVolume;            // 3D atlas of every volume: max counts.x * max counts.y * sum(counts.z * 7) RGBA16F (SH9 in 7 slabs each)
    u32 m_lightVolumeDepth = 1;      // the atlas's depth in texels
    std::vector<u32> m_volumeSlots;  // per baked volume (BakedLighting::volumes order): its first z in the atlas, ~0u = not uploaded
    std::vector<LocalReflectionProbe> m_localProbes; // this frame's
    std::vector<LocalLightVolume> m_localVolumes;
    alignas(16) u8 m_localData[1056]{}; // packed LocalLightingFS constants (shaders/mesh.frag.hlsl)
    std::optional<ProbeCaptureRequest> m_captureRequest;
    std::optional<ProbeCaptureResult> m_captureResult;
    Target m_captureRaw, m_captureFiltered, m_captureDepth;
    u32 m_captureRes = 0, m_captureMips = 0;
    SDL_GPUTransferBuffer* m_captureDownload = nullptr;
    vec3 m_capturePosition{0.0f};
    u64 m_captureId = 0;

    SDL_GPUBuffer* m_instanceBuffer = nullptr;
    u32 m_instanceCapacity = 0;
    SDL_GPUBuffer* m_jointBuffer = nullptr; // skin matrices of every skinned draw this frame
    u32 m_jointCapacity = 0;
    SDL_GPUBuffer* m_overlayBuffer = nullptr;
    u32 m_overlayCapacity = 0;
    SDL_GPUBuffer* m_uiBuffer = nullptr;
    u32 m_uiCapacity = 0;
    SDL_GPUBuffer* m_particleBuffer = nullptr;
    u32 m_particleCapacity = 0;
    SDL_GPUTransferBuffer* m_uploadBuffer = nullptr;
    u32 m_uploadCapacity = 0;
    // renderPreview's own resources (created on first use).
    Target m_previewColor, m_previewDepth;
    SDL_GPUBuffer* m_previewInstances = nullptr;
    u32 m_previewInstanceCapacity = 0;

    // Frame state
    Camera m_camera;
    Environment m_env;
    std::vector<InstanceData> m_instances;
    std::vector<InstanceData> m_orderedInstances; // in draw order, as uploaded
    std::vector<AABB> m_instanceBounds;
    std::vector<mat4> m_joints;
    size_t m_lastJointCount = 0; // where the previous drawSkinnedMesh put its matrices, to share
    u32 m_lastJointOffset = 0;   // one copy between the parts of a model
    std::vector<DrawItem> m_opaque;
    std::vector<DrawItem> m_transparent;
    std::vector<PointLight> m_lights;
    std::vector<Underside> m_undersides;
    std::vector<u32> m_keptLightIds; // keepImportantLights: the ids kept last frame (sorted)
    std::vector<ShadowSlot> m_shadowSlots; // one per cube: m_shadowCount
    struct DecalBatch {
        TextureRef atlas;
        float relief = 0.0f;
        u32 first = 0, count = 0;
    };
    std::vector<DecalInstance> m_decals;
    std::vector<DecalBatch> m_decalBatches;
    SDL_GPUBuffer* m_decalBuffer = nullptr;
    SDL_GPUTransferBuffer* m_decalUpload = nullptr;
    u32 m_decalCapacity = 0, m_decalUploadCapacity = 0;
    struct ParticleBatch {
        ParticleDrawParams params;
        u32 first = 0;
        u32 count = 0;
        float sortKey = 0.0f; // squared view distance of the bounds centre
    };
    std::vector<ParticleInstance> m_particles;
    std::vector<ParticleBatch> m_particleBatches;
    Overlay2D m_overlay;
    UiDrawList m_ui;
    bool m_inFrame = false;
    bool m_shaderGamma = false;
    std::function<void(PostProcess&)> m_postFilter;

    // Temporal state
    u64 m_frameIndex = 0;
    u32 m_historyIndex = 0;
    u32 m_exposureIndex = 0;
    bool m_resetHistory = true;
    u32 m_sinceReset = 0; // frames that the history holds
    mat4 m_viewProj{1.0f}, m_viewProjNoJitter{1.0f}, m_prevViewProj{1.0f}, m_invViewProj{1.0f};
    mat4 m_view{1.0f}, m_proj{1.0f};
    vec2 m_jitter{0.0f};
    double m_time = 0.0;
    float m_deltaTime = 1.0f / 60.0f;
    float m_externalDt = -1.0f;
    u64 m_lastTicks = 0;

    // Packed FrameFS constants (shaders/frame.hlsli), rebuilt each frame.
    alignas(16) u8 m_frameData[4096]{};
    u32 m_frameDataSize = 0;
    // Ray tracing and DLSS (RendererRt.cpp). The prepass writes a full G-buffer for them.
    std::unique_ptr<RayTracer> m_rayTracer; // also makes DLSS's motion vectors
    std::unique_ptr<Dlss> m_dlss;
    bool m_rayTracerTried = false, m_dlssTried = false, m_dlssFailed = false;
    bool m_rtOn = false, m_dlssOn = false, m_rrOn = false, m_gbufferOn = false; // this frame
    bool m_moversOn = false; // m_motion is drawn: without the G-buffer, which has the motion of everything
    bool m_builtGbuffer = false, m_builtDlss = false, m_builtRt = false, m_builtRr = false; // what the targets were made for
    // Normals, depth, albedo, emissive, motion (GBUFFER in shaders/mesh.frag.hlsl).
    static constexpr SDL_GPUTextureFormat kGbufferFormats[5] = {
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB,
        SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT};
    SDL_GPUGraphicsPipeline* m_gbufferPipeline = nullptr; // optional
    SDL_GPUGraphicsPipeline* m_skinnedGbufferPipeline = nullptr;
    Target m_gAlbedo;                // surface colour, a = occlusion
    Target m_gEmissive;              // emitted light, a = 1 unlit
    Target m_gMotion;                // motion in uv, oct geometric normal
    Target m_upscaled;               // DLSS output (window res, HDR)
    struct PrevInstance { // shaders/mesh.vert.hlsl
        mat4 model{1.0f};
        glm::uvec4 joints{0};
    };
    static_assert(sizeof(PrevInstance) == 80);
    struct MeshHistory {
        mat4 model;
        u32 firstJoint;
        u32 instance;
    };
    std::unordered_map<u64, std::vector<MeshHistory>> m_meshHistory; // by Mesh::id, last frame's
    std::vector<PrevInstance> m_prevInstances; // like m_instances
    std::vector<mat4> m_prevJoints;            // last frame's m_joints
    SDL_GPUBuffer* m_prevInstanceBuffer = nullptr;
    u32 m_prevInstanceCapacity = 0;
    SDL_GPUBuffer* m_prevJointBuffer = nullptr;
    u32 m_prevJointCapacity = 0;
    // Auto focus: the depth of a small patch in the middle of the picture, read back a few frames later.
    static constexpr u32 kFocusPatch = 17, kFocusFrames = 4;
    void passFocusReadback(SDL_GPUCommandBuffer* cmd);
    float autoFocusDistance(); // smoothed; call once per frame
    SDL_GPUTransferBuffer* m_focusDownload[kFocusFrames] = {};
    u32 m_focusReads = 0;      // how many patches were copied in a row
    float m_focus = 0.0f;      // dioptres (1 / metres), which is how a lens moves; < 0 = none yet

    SDL_GPUTransferBuffer* m_motionUpload = nullptr;
    u32 m_motionUploadCapacity = 0;
    std::vector<RtInstance> m_rtInstances;

    const Target* m_resolved = nullptr; // final HDR image fed to bloom / exposure / composite

    struct CaptureRequest {
        std::string path;
        u32 maxWidth = 0;
    };
    std::vector<CaptureRequest> m_capturePaths;
    RenderStats m_stats;
    bool m_gpuTiming = false;
    std::unique_ptr<GpuTimer> m_gpuTimer; // while timing is (or was) on
    GpuFrameTiming m_gpuFrame;

    MeshLibrary m_meshes;
    std::unique_ptr<TerrainRenderer> m_terrain; // terrains submitted this frame and their GPU data
    std::unique_ptr<FluidRenderer> m_fluid;     // liquids submitted this frame and their GPU data
    ivec2 m_viewportSize{0, 0};
    UiPass m_uiPass;
    struct Retired {
        SDL_GPUTexture* texture;
        u64 frame;
    };
    std::vector<Retired> m_retired; // resized targets, released a few frames later

    struct LineVertex {
        vec3 position;
        vec4 color; // linear
    };
    std::vector<LineVertex> m_lineVertices;
    SDL_GPUGraphicsPipeline* m_linePipeline = nullptr;
    SDL_GPUBuffer* m_lineBuffer = nullptr;
    u32 m_lineCapacity = 0;
    SDL_GPUTransferBuffer* m_lineUpload = nullptr;
    u32 m_lineUploadCapacity = 0;
};

} // namespace sd
