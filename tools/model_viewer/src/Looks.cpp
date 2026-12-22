#include "Looks.h"
#include <render/Color.h>
#include <algorithm>
#include <cmath>

using namespace sd;

namespace viewer {

namespace {

Environment painted(Season season, float h) {
    Environment env;
    env.sky = true;
    env.sun = true;
    env.fog = true;
    env.fogNoise = 0.0f;
    env.sunVolumetric = 0.3f;
    env.shadowDistance = 60.0f;
    PostProcess& pp = env.post;
    pp.contrast = 1.04f;
    pp.saturation = 1.06f;
    pp.temperature = 0.14f;
    pp.highlightTint = vec3(0.05f, 0.025f, 0.0f);
    pp.shadowTint = vec3(0.0f, 0.012f, 0.03f);
    pp.inkLines = 0.45f;
    pp.pigmentEdges = 0.3f;
    pp.bloomIntensity = 0.1f;
    pp.vignette = 0.12f;
    pp.filmGrain = 0.0f;
    pp.chromaticAberration = 0.0f;
    pp.sharpen = 0.0f;
    pp.painterly = 1.0f;
    pp.brushSize = 7.0f;
    pp.paperGrain = 0.35f;

    const float dayT = std::clamp((h - 5.5f) / 15.0f, 0.0f, 1.0f);
    const float elev = std::sin(dayT * math::kPi) * (season == Season::Winter ? 0.42f : season == Season::Summer ? 0.75f : 0.62f);
    const float az = glm::mix(-1.2f, 1.2f, dayT);
    const vec3 toSun = glm::normalize(vec3(std::cos(az) * -1.0f, std::max(elev, 0.02f) * 1.2f, 0.55f + 0.3f * std::sin(az)));
    const float night = std::clamp((h - 20.0f) / 1.5f, 0.0f, 1.0f) + std::clamp((5.7f - h) / 0.7f, 0.0f, 1.0f);
    const float low = 1.0f - std::clamp(elev / 0.5f, 0.0f, 1.0f);
    vec3 sunColor = glm::mix(vec3(1.0f, 0.9f, 0.74f), vec3(1.0f, 0.62f, 0.32f), low);
    float sunIntensity = glm::mix(3.4f, 3.0f, low);
    vec3 fog{1.0f}, ambient{1.0f};
    switch (season) {
    case Season::Spring: fog = color::hex(0xf0dcc4); ambient = color::hex(0xc4bca4); env.fogDensity = 0.0016f; env.skyHaze = 0.8f; break;
    case Season::Summer: fog = color::hex(0xe6e2cc); ambient = color::hex(0xb5bea2); env.fogDensity = 0.0014f; env.skyHaze = 0.7f; break;
    case Season::Autumn:
        fog = color::hex(0xe9d3a8); ambient = color::hex(0xbca88a); env.fogDensity = 0.0045f; env.skyHaze = 2.0f;
        sunColor = glm::mix(sunColor, vec3(1.0f, 0.75f, 0.45f), 0.35f);
        break;
    case Season::Winter:
        fog = color::hex(0xc9d0d6); ambient = color::hex(0xa8b0b8); env.fogDensity = 0.011f; env.skyHaze = 3.0f;
        sunIntensity *= 0.6f;
        break;
    }
    env.sunDirection = night > 0.0f ? glm::normalize(glm::mix(-toSun, vec3(0.3f, -0.8f, 0.4f), night)) : -toSun;
    env.sunColor = glm::mix(sunColor, vec3(0.55f, 0.65f, 0.9f), night);
    env.sunIntensity = glm::mix(sunIntensity, 0.35f, night);
    env.ambient = glm::mix(ambient, vec3(0.16f, 0.2f, 0.32f), night);
    env.ambientIntensity = glm::mix(1.0f, 0.5f, night);
    env.fogColor = glm::mix(fog, vec3(0.08f, 0.1f, 0.16f), night);
    env.skyIntensity = glm::mix(1.0f, 0.15f, night);
    env.groundColor = glm::mix(fog, color::hex(0x8a9a6a), 0.35f);
    pp.exposure = glm::mix(1.3f, 1.0f, night);
    return env;
}

Environment studio() {
    Environment env;
    env.clearColor = color::hex(0x55595f);
    env.ambient = color::hex(0x9aa0a8);
    env.sun = true;
    env.sunDirection = glm::normalize(vec3(-0.45f, -0.8f, -0.5f));
    env.sunColor = vec3(1.0f, 0.97f, 0.92f);
    env.sunIntensity = 1.9f;
    env.ambientIntensity = 0.55f;
    env.post.autoExposure = false; // the same brightness for every model
    env.post.vignette = 0.0f;
    env.post.filmGrain = 0.0f;
    env.post.chromaticAberration = 0.0f;
    env.post.bloomIntensity = 0.02f;
    return env;
}

} // namespace

Environment makeLook(Look look, Season season, float hour) {
    Environment env = look == Look::Painted ? painted(season, hour) : studio();
    // One reflection of the surroundings, from above the model: following the camera would
    // draw everything again on each orbit.
    env.probeFollowsCamera = false;
    env.probePosition = vec3(0.0f, 5.0f, 0.0f);
    return env;
}

} // namespace viewer
