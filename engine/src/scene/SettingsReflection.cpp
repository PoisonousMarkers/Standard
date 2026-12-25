#include "scene/SettingsReflection.h"
#include "render/RenderSettings.h"
#include "render/Renderer.h"

namespace sd {

namespace {
// u32 settings edited as int: same bits, and int / unsigned may alias.
template <typename T> auto asInt(u32 T::* member) {
    return [member](T& s) -> int& { return reinterpret_cast<int&>(s.*member); };
}
} // namespace

const ComponentInfo& environmentInfo() {
    static ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "Environment";
        ComponentBuilder<Environment>(i)
            .field("Clear Color", &Environment::clearColor, {.hint = Hint::Color, .tooltip = "Background where nothing is drawn"})
            .field("Ambient", &Environment::ambient, {.hint = Hint::Color, .tooltip = "Light from everywhere (sky / bounce)"})
            .field("Ambient Intensity", &Environment::ambientIntensity, {.min = 0, .max = 20, .speed = 0.01f})
            .field("Light Falloff", &Environment::falloff, enumNames({"Physical", "Smooth"}))
            .field("Fog", &Environment::fog)
            .field("Fog Color", &Environment::fogColor, {.hint = Hint::Color, .tooltip = "Fog lit only by the ambient light"})
            .field("Fog Start", &Environment::fogStart, {.min = 0, .max = 10000, .speed = 0.1f})
            .field("Fog End", &Environment::fogEnd, {.min = 0, .max = 10000, .speed = 0.1f, .tooltip = "2% visibility left here (unless Fog Density is set)"})
            .field("Fog Density", &Environment::fogDensity, {.min = 0, .max = 10, .speed = 0.001f, .tooltip = "Extinction per metre; 0 = derive from start/end"})
            .field("Fog Anisotropy", &Environment::fogAnisotropy, {.min = 0, .max = 0.95f, .speed = 0.005f, .tooltip = "0 even scattering .. 0.9 strong glow around lights"})
            .field("Fog Height Falloff", &Environment::fogHeightFalloff, {.min = 0, .max = 10, .speed = 0.005f, .tooltip = "> 0: fog thins above Fog Height"})
            .field("Fog Height", &Environment::fogHeight, {.speed = 0.05f})
            .field("Fog Noise", &Environment::fogNoise, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "0 uniform .. 1 thick drifting wisps"})
            .field("Fog Noise Scale", &Environment::fogNoiseScale, {.min = 0, .max = 10, .speed = 0.005f, .tooltip = "Wisps per metre"})
            .field("Fog Wind", &Environment::fogWind, {.speed = 0.01f, .tooltip = "Drift of the wisps, m/s"})
            .field("Fog Light Scattering", &Environment::fogLightScattering, {.min = 0, .max = 10, .speed = 0.01f, .tooltip = "Light glow in the fog"})
            .field("Sun", &Environment::sun, {.tooltip = "One directional light (sun or moon)"})
            .field("Sun Direction", &Environment::sunDirection, {.speed = 0.01f, .tooltip = "The direction the light travels"})
            .field("Sun Color", &Environment::sunColor, {.hint = Hint::Color})
            .field("Sun Intensity", &Environment::sunIntensity, {.min = 0, .max = 100, .speed = 0.01f})
            .field("Sun Angle", &Environment::sunAngle, {.min = 0, .max = 10, .speed = 0.01f, .tooltip = "Apparent diameter in degrees; softens shadows"})
            .field("Sun Shadows", &Environment::sunShadows)
            .field("Sun Volumetric", &Environment::sunVolumetric, {.min = 0, .max = 10, .speed = 0.01f, .tooltip = "Light shafts in the fog"})
            .field("Sky", &Environment::sky, {.tooltip = "Atmosphere lit by the sun instead of the clear colour"})
            .field("Sky Intensity", &Environment::skyIntensity, {.min = 0, .max = 20, .speed = 0.01f})
            .field("Sky Haze", &Environment::skyHaze, {.min = 0, .max = 10, .speed = 0.01f, .tooltip = "0 crisp blue .. 4 hazy horizon"})
            .field("Ground Color", &Environment::groundColor, {.hint = Hint::Color, .tooltip = "Below the horizon"})
            .field("Cloud Cover", &Environment::cloudCover, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "0 no clouds .. 1 a closed layer (needs Sky)"})
            .field("Cloud Density", &Environment::cloudDensity, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "0 a thin bright veil .. 1 heavy, dark underneath"})
            .field("Cloud Scale", &Environment::cloudScale, {.min = 50, .max = 5000, .speed = 1.0f, .tooltip = "Metres across the big clumps"})
            .field("Cloud Color", &Environment::cloudColor, {.hint = Hint::Color, .tooltip = "The underside where it is thin"})
            .field("Cloud Wind", &Environment::cloudWind, {.speed = 0.05f, .tooltip = "Drift over the ground along X and Z, m/s"})
            .field("Cloud Horizon", &Environment::cloudHorizon, {.min = 1, .max = 60, .speed = 0.1f, .tooltip = "How low the haze at the horizon stays: 4 half the sky .. 30 a thin band"})
            .field("Cloud Shadows", &Environment::cloudShadows, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Share of the sunlight that thick cloud keeps from the ground"})
            .field("Cloud Break", &Environment::cloudBreak, {.min = 0, .max = 30, .speed = 0.05f, .tooltip = "Far out the layer opens: light under it up to about this many degrees (0 off)"})
            .field("Cloud Break Open", &Environment::cloudBreakOpen, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "How open it is there"})
            .field("Sky Light", &Environment::skyLight, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Ambient light and reflections from the live sky instead of the ambient colour and the probe"})
            .field("Fog Of Sky", &Environment::fogOfSky, {.tooltip = "Fog has the colour of the sky behind it; Fog Color is then the horizon"})
            .field("Fog Sun Color", &Environment::fogSunColor, {.hint = Hint::Color, .tooltip = "The horizon towards the sun (black: the same all round)"})
            .field("Fog Sun Narrow", &Environment::fogSunNarrow, {.min = 0.5f, .max = 16, .speed = 0.02f})
            .field("Wetness", &Environment::wetness, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Rain-wet surfaces, on top of each material's own"})
            .field("Puddles", &Environment::puddles, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Standing water on level ground"})
            .field("Puddle Scale", &Environment::puddleScale, {.min = 0.01f, .max = 5, .speed = 0.005f, .tooltip = "Puddles per metre"})
            .field("Rain", &Environment::rain, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Rings of drops on puddles and water"})
            .field("Reflections", &Environment::reflections, {.tooltip = "Reflection probe captured around the camera"})
            .field("Probe Follows Camera", &Environment::probeFollowsCamera)
            .field("Probe Position", &Environment::probePosition, {.speed = 0.05f, .tooltip = "Used when the probe does not follow the camera"})
            .field("Probe Box Min", &Environment::probeBoxMin, {.speed = 0.05f, .tooltip = "Room bounds for parallax-correct reflections (off when max <= min)"})
            .field("Probe Box Max", &Environment::probeBoxMax, {.speed = 0.05f})
            .field("Reflection Intensity", &Environment::reflectionIntensity, {.min = 0, .max = 4, .speed = 0.01f})
            .field("Bounce Light", &Environment::bounceLight, {.min = 0, .max = 4, .speed = 0.01f, .tooltip = "Diffuse light bounced off the surroundings"})
            .field("Whitest Surface", &Environment::whitest, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "No surface throws back more light than this, so white paint keeps its detail; 0 = no limit"})
            .field("Realtime Probe", &Environment::realtimeProbe, {.tooltip = "Off: with baked reflection probes the camera probe stops capturing the scene"})
            .field("Shadow Distance", &Environment::shadowDistance, {.min = 0, .max = 1000, .speed = 0.1f, .tooltip = "Metres of sun shadows; 0 = the machine's setting"})
            .field("Shadow Softness", &Environment::shadowSoftness, {.min = 0, .max = 4, .speed = 0.01f, .tooltip = "Multiplies the machine's shadow softness"});
        return i;
    }();
    return info;
}

const ComponentInfo& postProcessInfo() {
    static ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "PostProcess";
        ComponentBuilder<PostProcess>(i)
            .field("Exposure", &PostProcess::exposure, {.min = -10, .max = 10, .speed = 0.01f, .tooltip = "EV offset; +1 doubles the brightness"})
            .field("Auto Exposure", &PostProcess::autoExposure)
            .field("Min Exposure", &PostProcess::minExposure, {.min = -16, .max = 16, .speed = 0.01f})
            .field("Max Exposure", &PostProcess::maxExposure, {.min = -16, .max = 16, .speed = 0.01f})
            .field("Adaptation Speed", &PostProcess::adaptationSpeed, {.min = 0, .max = 20, .speed = 0.01f})
            .field("Exposure Target", &PostProcess::exposureTarget, {.min = 0.001f, .max = 1, .speed = 0.001f, .tooltip = "Average luminance the eye aims for; lower = moodier"})
            .field("Tonemapper", &PostProcess::tonemapper, enumNames({"AgX", "ACES", "Reinhard", "None"}))
            .field("Bloom Intensity", &PostProcess::bloomIntensity, {.min = 0, .max = 2, .speed = 0.001f})
            .field("Bloom Radius", &PostProcess::bloomRadius, {.min = 0, .max = 1, .speed = 0.005f})
            .field("Lens Dirt", &PostProcess::lensDirt, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Smudges on the glass that show in the glow of the sun or a flash"})
            .field("Lens Halo", &PostProcess::lensHalo, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "A soft, wide streak across them"})
            .field("Contrast", &PostProcess::contrast, {.min = 0, .max = 3, .speed = 0.005f})
            .field("Saturation", &PostProcess::saturation, {.min = 0, .max = 3, .speed = 0.005f})
            .field("Temperature", &PostProcess::temperature, {.min = -1, .max = 1, .speed = 0.005f, .tooltip = "-1 cool .. +1 warm"})
            .field("Tint", &PostProcess::tint, {.min = -1, .max = 1, .speed = 0.005f, .tooltip = "-1 green .. +1 magenta"})
            .field("Lift", &PostProcess::lift, {.speed = 0.002f, .tooltip = "Shadows offset"})
            .field("Gamma", &PostProcess::gamma, {.speed = 0.005f, .tooltip = "Midtones power"})
            .field("Gain", &PostProcess::gain, {.speed = 0.005f, .tooltip = "Highlights multiplier"})
            .field("Shadow Tint", &PostProcess::shadowTint, {.hint = Hint::Color, .tooltip = "Colour pushed into shadows"})
            .field("Highlight Tint", &PostProcess::highlightTint, {.hint = Hint::Color, .tooltip = "Colour pushed into highlights"})
            .field("Vignette", &PostProcess::vignette, {.min = 0, .max = 1, .speed = 0.005f})
            .field("Film Grain", &PostProcess::filmGrain, {.min = 0, .max = 1, .speed = 0.001f})
            .field("Chromatic Aberration", &PostProcess::chromaticAberration, {.min = 0, .max = 2, .speed = 0.005f})
            .field("Sharpen", &PostProcess::sharpen, {.min = 0, .max = 2, .speed = 0.005f})
            .field("Motion Blur Turn", &PostProcess::motionBlurTurn, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Share of it for what only the camera moves"})
            .field("Motion Blur", &PostProcess::motionBlur, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Shutter fraction (0.5 = 180 degrees)"})
            .field("Focus Distance", &PostProcess::focusDistance, {.min = 0.01f, .max = 1000, .speed = 0.02f, .tooltip = "Metres (depth of field)"})
            .field("Auto Focus", &PostProcess::autoFocus, {.tooltip = "Focus on what is in the middle of the picture instead of at Focus Distance"})
            .field("Aperture", &PostProcess::aperture, {.min = 0.5f, .max = 32, .speed = 0.02f, .tooltip = "f-stop; smaller = blurrier background"})
            .field("Focal Length", &PostProcess::focalLength, {.min = 8, .max = 300, .speed = 0.1f, .tooltip = "mm"})
            .field("Painterly", &PostProcess::painterly, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Painted storybook look: 0 off .. 1 fully painted"})
            .field("Brush Size", &PostProcess::brushSize, {.min = 1, .max = 24, .speed = 0.05f, .tooltip = "Stroke radius in pixels at 1080p"})
            .field("Brush Texture", &PostProcess::brushTexture, {.min = 0, .max = 2, .speed = 0.005f, .tooltip = "Bristle streaks along the strokes"})
            .field("Detail", &PostProcess::detail, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "Smaller, more varied strokes where the picture is busy; broad ones stay in the calm areas"})
            .field("Ink Lines", &PostProcess::inkLines, {.min = 0, .max = 2, .speed = 0.005f, .tooltip = "Outlines on silhouettes and creases"})
            .field("Ink Width", &PostProcess::inkWidth, {.min = 0.25f, .max = 6, .speed = 0.01f, .tooltip = "Pixels at 1080p"})
            .field("Ink Color", &PostProcess::inkColor, {.hint = Hint::Color, .tooltip = "Lines are this colour, tinted by the paint under them"})
            .field("Pigment Edges", &PostProcess::pigmentEdges, {.min = 0, .max = 2, .speed = 0.005f, .tooltip = "Darker rims where colours meet"})
            .field("Paper Grain", &PostProcess::paperGrain, {.min = 0, .max = 2, .speed = 0.005f, .tooltip = "Paper texture showing through the paint"})
            .field("Wobble", &PostProcess::wobble, {.min = 0, .max = 4, .speed = 0.01f, .tooltip = "Hand-drawn wobble of the edges, pixels at 1080p"})
            .field("Boil", &PostProcess::boil, {.min = 0, .max = 24, .speed = 0.05f, .tooltip = "Times a second the wobble is redrawn (0 = still)"})
            .field("Style", &PostProcess::style,
                   enumNames({"None", "Old Film", "Comic", "Cartoon", "Pencil", "Engraving", "Pixels", "One Bit", "Tape", "Tube", "Night Vision", "Heat", "Survey", "Letters",
                              "Miniature", "Warm Only", "Two Tone"}))
            .field("Style Amount", &PostProcess::styleAmount, {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "0 the picture as it was .. 1 all of the style"})
            .field("Style Ink", &PostProcess::styleInk, {.hint = Hint::Color, .tooltip = "The dark one of the styles with two colours"})
            .field("Style Paper", &PostProcess::stylePaper, {.hint = Hint::Color, .tooltip = "The light one"});
        return i;
    }();
    return info;
}

const ComponentInfo& renderSettingsInfo() {
    static ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "RenderSettings";
        ComponentBuilder<RenderSettings>(i)
            .field("Render Scale", &RenderSettings::renderScale, {.min = 0.5f, .max = 1, .speed = 0.005f})
            .field("Anti-Aliasing", &RenderSettings::antiAliasing, enumNames({"None", "TAA", "DLSS"}))
            .field("Crisp Filters", &RenderSettings::crisp, {.tooltip = "Bicubic history and enlarging: clearer in motion and below full size"})
            .field("DLSS Mode", &RenderSettings::dlssMode, enumNames({"DLAA", "Quality", "Balanced", "Performance", "Ultra Performance"}))
            .field("Ray Tracing", &RenderSettings::rayTracing)
            .field("RT Samples", asInt(&RenderSettings::rtSamples), {.min = 1, .max = 16, .speed = 0.05f, .tooltip = "Light paths per pixel"})
            .field("RT Bounces", asInt(&RenderSettings::rtBounces), {.min = 1, .max = 8, .speed = 0.05f})
            .field("Ray Reconstruction", &RenderSettings::rayReconstruction, {.tooltip = "Denoise ray tracing with DLSS"})
            .field("Shadows", &RenderSettings::shadows)
            .field("Shadow Resolution", asInt(&RenderSettings::shadowResolution), {.min = 64, .max = 4096, .speed = 4, .tooltip = "Per cube face"})
            .field("Max Shadowed Lights", asInt(&RenderSettings::maxShadowedLights), {.min = 0, .max = 16, .speed = 0.05f})
            .field("Shadow Softness", &RenderSettings::shadowSoftness, {.min = 0, .max = 4, .speed = 0.01f})
            .field("Sun Shadows", &RenderSettings::sunShadows)
            .field("Cascades", asInt(&RenderSettings::cascadeCount), {.min = 1, .max = 4, .speed = 0.05f})
            .field("Cascade Resolution", asInt(&RenderSettings::cascadeResolution), {.min = 128, .max = 4096, .speed = 4})
            .field("Shadow Distance", &RenderSettings::shadowDistance, {.min = 1, .max = 1000, .speed = 0.1f, .tooltip = "Metres of sun shadows from the camera"})
            .field("Contact Shadows", &RenderSettings::contactShadows)
            .field("Contact Shadow Steps", asInt(&RenderSettings::contactShadowSteps), {.min = 2, .max = 32, .speed = 0.1f})
            .field("Volumetric Fog", &RenderSettings::volumetricFog)
            .field("Volumetric Steps", asInt(&RenderSettings::volumetricSteps), {.min = 4, .max = 128, .speed = 0.2f})
            .field("Volumetric Shadows", &RenderSettings::volumetricShadows)
            .field("SSAO", &RenderSettings::ssao)
            .field("SSAO Samples", asInt(&RenderSettings::ssaoSamples), {.min = 2, .max = 64, .speed = 0.1f})
            .field("SSR", &RenderSettings::ssr)
            .field("SSR Steps", asInt(&RenderSettings::ssrSteps), {.min = 4, .max = 128, .speed = 0.2f})
            .field("Reflection Probe", &RenderSettings::reflectionProbe)
            .field("Probe Resolution", asInt(&RenderSettings::probeResolution), {.min = 16, .max = 512, .speed = 1, .tooltip = "Per cube face"})
            .field("Bloom", &RenderSettings::bloom)
            .field("Auto Exposure", &RenderSettings::autoExposure)
            .field("Motion Blur", &RenderSettings::motionBlur)
            .field("Depth of Field", &RenderSettings::depthOfField)
            .field("Film Grain", &RenderSettings::filmGrain)
            .field("Vignette", &RenderSettings::vignette)
            .field("Chromatic Aberration", &RenderSettings::chromaticAberration)
            .field("Color Grading", &RenderSettings::colorGrading)
            .field("Painterly", &RenderSettings::painterly, {.tooltip = "The painted storybook look of scenes that use it"})
            .field("Debug View", &RenderSettings::debugView,
                   enumNames({"None", "Albedo", "Normals", "Roughness", "Metallic", "AO", "Shadows", "Reflections", "Lighting", "Depth", "Light Complexity", "Probe Influence"}))
            .field("Wireframe", &RenderSettings::wireframe);
        return i;
    }();
    return info;
}

} // namespace sd
