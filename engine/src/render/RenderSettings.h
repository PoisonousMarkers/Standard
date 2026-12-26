#pragma once
// Rendering quality settings (per machine / per player) and post-processing
// parameters (per scene, artistic).
//
//   RenderSettings  -> renderer.settings(); what the GPU can afford. Graphics menu.
//   PostProcess     -> scene.environment.post; how the image is graded. Art direction.
#include "core/Types.h"
#include "math/Math.h"
#include <algorithm>

namespace sd {

enum class Quality : u8 { Low, Medium, High, Ultra };

enum class Tonemapper : u8 {
    AgX,      // filmic, graceful highlight desaturation (default)
    ACES,     // ACES fitted (Hill), punchier, more saturated highlights
    Reinhard, // simple luminance Reinhard
    None,     // clamp; for debugging
};

enum class AntiAliasing : u8 {
    None,
    TAA,
    DLSS, // NVIDIA DLSS: anti-aliasing and upscaling. TAA where it is not available (Renderer::dlssSupported)
};

// How far DLSS upscales: the resolution rendered at, per axis.
enum class DlssMode : u8 {
    DLAA,             // 100%: anti-aliasing only, best image
    Quality,          // 67%
    Balanced,         // 58%
    Performance,      // 50%
    UltraPerformance, // 33%
};

// Another way to show the finished picture (PostProcess::style): drawn, printed, or seen through some machine.
// shaders/stylize.frag.hlsl; one more pass after the tonemapping, and nothing while it is None. The HUD stays as it is.
enum class PictureStyle : u8 {
    None,
    OldFilm,     // coarse grain, dust, scratches, light that breathes
    Comic,       // flat colours in steps, dots in the shade, black lines
    Cartoon,     // flat colours in soft steps, thin dark lines
    Pencil,      // hatching on paper: styleInk on stylePaper
    Engraving,   // lines that swell with the shade, as on a banknote: styleInk on stylePaper
    Pixels,      // large pixels of a few dozen colours
    OneBit,      // styleInk and stylePaper, nothing between
    Tape,        // a video tape: smeared colours, noise, a band that wanders
    Tube,        // a television tube: lines, coloured dots, glow
    NightVision, // brightened, in shades of stylePaper
    Heat,        // from cold blue to white; metal is the warmest
    Survey,      // lines of equal height and outlines: stylePaper on styleInk
    Letters,     // written in characters: stylePaper on styleInk
    Miniature,   // sharp in a band across the middle, soft above and below
    WarmOnly,    // everything grey but what is red, orange or yellow
    TwoTone,     // dark parts in styleInk, light ones in stylePaper
    Count,
};

struct RenderSettings {
    Quality quality = Quality::High;

    // Fraction of the window resolution the 3D scene is rendered at (0.5 - 1.0).
    // TAA reconstructs a sharper image when this is below 1.
    float renderScale = 1.0f;
    AntiAliasing antiAliasing = AntiAliasing::TAA;
    // Bicubic instead of linear filters where TAA reads its history and where a picture smaller than the
    // window is enlarged, and sharpening that can't ring: clearer in motion and below full size, for 8
    // more samples a pixel. Off, the picture is as it always was.
    bool crisp = false;
    DlssMode dlssMode = DlssMode::Quality; // with AntiAliasing::DLSS, replaces renderScale

    // Hardware ray tracing (Direct3D 12, a DXR 1.1 GPU; ignored elsewhere, see
    // Renderer::rayTracingSupported). Shadows of every light, bounce light and reflections are
    // traced, in place of the shadow maps, SSAO, SSR, the reflection probes and the baked light.
    bool rayTracing = false;
    u32 rtSamples = 1;             // light paths per pixel
    u32 rtBounces = 2;             // surfaces each path visits after the first
    // Denoise with DLSS Ray Reconstruction (needs AntiAliasing::DLSS) instead of the built-in filter.
    bool rayReconstruction = true;

    // Shadows from point and spot lights (cube shadow maps).
    bool shadows = true;
    u32 shadowResolution = 512;    // per cube face
    u32 maxShadowedLights = 4;     // the most important shadow-casting lights each frame
    float shadowSoftness = 1.0f;   // PCF filter radius multiplier
    // Sun (directional light) shadows: cascaded shadow maps along the view.
    bool sunShadows = true;
    u32 cascadeCount = 3;          // 1..4; more = sharper far shadows
    u32 cascadeResolution = 1024;  // per cascade
    float shadowDistance = 50.0f;  // metres from the camera that get sun shadows

    // Contact shadows: a short screen-space ray towards each light catches the small
    // shadows (creases, objects resting on the floor) the shadow maps are too coarse for.
    bool contactShadows = true;
    u32 contactShadowSteps = 8;
    // Volumetric fog: lights scatter through the fog (halos, light shafts through gaps).
    bool volumetricFog = true;
    u32 volumetricSteps = 32;      // ray-march samples per pixel (half resolution)
    bool volumetricShadows = true; // shafts: fog samples the shadow maps

    // Screen-space ambient occlusion (contact darkening in corners and under objects).
    bool ssao = true;
    bool undersideShade = true; // include moving hulls in ambient occlusion
    u32 ssaoSamples = 12;

    // Screen-space reflections on smooth and metallic surfaces.
    bool ssr = true;
    u32 ssrSteps = 32;
    u32 skyMapSize = 1024;         // texels a side of the picture of a cloudy sky: 512 is soft, 1024 is as fine as 1080 lines need
    // Reflection probe: the scene captured into a cube map around the camera (one face per
    // frame), blurred by roughness. Reflections where SSR has no data, and bounce light.
    bool reflectionProbe = true;
    u32 probeResolution = 128;     // per cube face

    bool bloom = true;
    bool autoExposure = true;
    bool motionBlur = false;
    bool depthOfField = false;
    bool filmGrain = true;
    bool vignette = true;
    bool chromaticAberration = true;
    bool colorGrading = true;
    // The painted storybook look (PostProcess::painterly). Off: the scene's own render, as if
    // its Painterly were 0 (editor buffer views, slow machines).
    bool painterly = true;

    // Debug view of an intermediate buffer. Lighting: the lighting on grey clay (no
    // textures), tonemapped as usual. Depth: distance from the camera (white = near, black at 100 m).
    // LightComplexity: how many lights reach each pixel (blue 0 .. red 8+). ProbeInfluence: each
    // baked reflection probe's colour where it is used (fading with its blend), cyan tint inside
    // the light probe volume, grey elsewhere.
    enum class Debug : u8 { None, Albedo, Normals, Roughness, Metallic, AO, Shadows, Reflections, Lighting, Depth,
                            LightComplexity, ProbeInfluence };
    Debug debugView = Debug::None;
    // Draw meshes as see-through triangle edges (editor wireframe view). Needs the GPU's
    // line fill mode; ignored where the device has none.
    bool wireframe = false;

    static RenderSettings forQuality(Quality q) {
        RenderSettings s;
        s.quality = q;
        switch (q) {
        case Quality::Low:
            s.shadowResolution = 256;
            s.maxShadowedLights = 1;
            s.shadowSoftness = 0.75f;
            s.cascadeCount = 2;
            s.contactShadows = false;
            s.cascadeResolution = 512;
            s.shadowDistance = 30.0f;
            s.volumetricSteps = 12;
            s.volumetricShadows = false;
            s.ssaoSamples = 6;
            s.skyMapSize = 512;
            s.ssr = false;
            s.probeResolution = 64;
            s.chromaticAberration = false;
            s.renderScale = 0.75f;
            break;
        case Quality::Medium:
            s.shadowResolution = 384;
            s.cascadeResolution = 768;
            s.maxShadowedLights = 2;
            s.volumetricSteps = 20;
            s.ssaoSamples = 8;
            s.ssrSteps = 20;
            s.skyMapSize = 512;
            break;
        case Quality::High:
            break;
        case Quality::Ultra:
            s.shadowResolution = 1024;
            s.maxShadowedLights = 6;
            s.shadowSoftness = 1.25f;
            s.cascadeCount = 4;
            s.contactShadowSteps = 12;
            s.cascadeResolution = 2048;
            s.shadowDistance = 80.0f;
            s.volumetricSteps = 48;
            s.ssaoSamples = 16;
            s.ssrSteps = 48;
            s.probeResolution = 256;
            break;
        }
        return s;
    }
};

// Which side of the focus plane may blur. A third-person camera can keep the whole
// character sharp without having to segment their equipment or transparent details.
enum class FocusRange { Both, Near, Far };

// Per-scene look. All defaults give a neutral, physically plausible image.
struct PostProcess {
    // --- Exposure ---
    float exposure = 0.0f;          // EV offset. +1 doubles the brightness.
    bool autoExposure = true;       // also needs RenderSettings::autoExposure
    float minExposure = -4.0f;      // auto exposure clamp, EV (darkest scene adapts up to this)
    float maxExposure = 3.0f;       // EV (brightest scene adapts down to this)
    float adaptationSpeed = 1.5f;   // how fast the eye adjusts (1/s); dark-adaptation is slower
    float exposureTarget = 0.14f;   // average scene luminance the eye aims for; lower = moodier

    Tonemapper tonemapper = Tonemapper::AgX;

    // --- Bloom (energy-conserving, no threshold: every bright pixel glows a little) ---
    float bloomIntensity = 0.06f;
    float bloomRadius = 0.85f;      // 0..1: how far the glow spreads
    // What a lens does with a light much brighter than the rest (the sun, a flash), and nothing else:
    float lensDirt = 0.0f;          // 0 off .. 1: smudges and specks on the glass show up in its glow
    float lensHalo = 0.0f;          // 0 off .. 1: a soft, wide streak across it
    float lensThreshold = 1.5f;     // brightness, after exposure (white is about 1), from which both begin

    // --- Colour grading (applied in linear light before tonemapping) ---
    float contrast = 1.0f;
    float saturation = 1.0f;
    float temperature = 0.0f;       // -1 cool .. +1 warm
    float tint = 0.0f;              // -1 green .. +1 magenta
    vec3 lift{0.0f};                // shadows offset
    vec3 gamma{1.0f};               // midtones power
    vec3 gain{1.0f};                // highlights multiplier
    vec3 shadowTint{0.0f};          // colour pushed into shadows (split toning), e.g. cool blue
    vec3 highlightTint{0.0f};       // colour pushed into highlights, e.g. warm orange

    // --- Lens / film ---
    float vignette = 0.3f;          // 0 off .. 1 heavy
    float filmGrain = 0.02f;        // 0 off; luminance-weighted, animated
    float chromaticAberration = 0.25f; // 0 off; pixels at the screen edge
    float sharpen = 0.25f;          // post-TAA sharpening

    // --- Camera ---
    float motionBlur = 0.5f;        // shutter fraction (0.5 = 180 degree shutter)
    float motionBlurTurn = 1.0f;    // of what only the camera moves: 0 leaves it sharp, and only what moves by itself smears
    float focusDistance = 3.0f;     // metres (depth of field)
    bool autoFocus = false;         // focus on what is in the middle of the picture instead
    float aperture = 2.8f;          // f-stop; smaller = blurrier background
    float focalLength = 35.0f;      // mm, for the DoF circle of confusion
    float focusBlur = 1.0f;         // 0 none (its passes are left out) .. 1 as the lens above has it
    FocusRange focusRange = FocusRange::Both;
    // Optional distance band in Far mode. Protects the character as well as a separate target.
    struct FocusBand {
        float start = 0.0f;        // m, sharp from here through focusDistance
        float protect = 0.0f;      // m, always sharp closer than this
        float radius = 0.0f;       // max pixels at 1080p, 0 keeps the thin lens
        friend bool operator==(const FocusBand&, const FocusBand&) = default;
    } focusBand;

    // --- For a moment ---
    // For games to move while something happens. All 0 by default, and nothing is sampled for them then.
    float edgeShade = 0.0f;         // 0 .. 1: darkens the edges; the middle half of the picture never changes
    vec2 edgeShadeFrom{0.0f};       // the side it comes from: x -1 left .. 1 right, y -1 top .. 1 bottom; 0: all round
    float lensWater = 0.0f;         // 0 dry .. 1: drops run down the glass
    float lensWobble = 0.0f;        // 0 .. 1: the whole picture sways, as through water
    float shock = 0.0f;             // 0 .. 1: a ring that bends the picture, round `shockAt`
    vec3 shockAt{0.0f};             // world position
    float shockRadius = 0.0f;       // of the ring, in picture heights
    float radialBlur = 0.0f;        // 0 .. 1: the edges smear away from `shockAt`

    // --- Painted storybook look ---
    // The picture as if painted: flat brush strokes that follow the shapes (an anisotropic
    // Kuwahara filter), soft ink lines on silhouettes and creases, pigment pooling at colour
    // edges, paper grain and a slight hand-drawn wobble. Surfaces whose paint has flaked off
    // (the PaintLayer component) are left out: they show crisp, clean geometry.
    float painterly = 0.0f;         // 0 off .. 1 fully painted
    float brushSize = 8.0f;         // stroke radius in pixels at 1080p (scales with the resolution)
    float brushTexture = 0.5f;      // bristle streaks along the strokes
    float detail = 0.6f;            // 0 every stroke the brush's size .. 1 small strokes wherever the picture is busy
    float inkLines = 0.8f;          // 0 none .. 1 strong outlines
    float inkWidth = 1.8f;          // pixels at 1080p
    vec3 inkColor{0.23f, 0.16f, 0.12f}; // sRGB; the line is this colour times the paint under it
    float pigmentEdges = 0.4f;      // darker rims where colours meet (pigment pooling, as in watercolour)
    float paperGrain = 0.3f;        // paper texture showing through the paint
    float wobble = 1.5f;            // hand-drawn wobble of every edge, in pixels at 1080p
    float boil = 0.0f;              // times a second the wobble is redrawn (0 = still)

    // --- Another way to show it all ---
    PictureStyle style = PictureStyle::None;
    float styleAmount = 1.0f;       // 0 the picture as it was .. 1 all of the style
    vec3 styleInk{0.08f, 0.08f, 0.10f};  // sRGB: the dark one of the styles with two colours
    vec3 stylePaper{0.93f, 0.90f, 0.82f}; // sRGB: the light one
};

// How much of the light `edgeShade` takes at a point of the picture (0..1 across and down): what
// shaders/composite.frag.hlsl does, for games and tests that have to know that something stays visible.
inline float edgeShadeAt(const PostProcess& p, vec2 uv) {
    const vec2 d = (uv - 0.5f) * 2.0f;
    const float round = glm::smoothstep(0.5f, 1.45f, glm::length(d));
    const float side = std::min(glm::clamp(glm::dot(d, p.edgeShadeFrom), 0.0f, 1.0f) * round * 1.6f, 1.0f);
    return glm::clamp(p.edgeShade * glm::mix(round, side, glm::clamp(glm::length(p.edgeShadeFrom), 0.0f, 1.0f)), 0.0f, 1.0f);
}

} // namespace sd
