#pragma once
#include "math/Math.h"
#include <cmath>

namespace sd::color {

// Colors in the engine API are authored in sRGB (what you see in a color picker).
// Lighting runs in linear space, so the renderer converts with these.
inline float toLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
inline vec3 toLinear(vec3 c) { return {toLinear(c.r), toLinear(c.g), toLinear(c.b)}; }
inline vec4 toLinear(vec4 c) { return {toLinear(c.r), toLinear(c.g), toLinear(c.b), c.a}; }

// 0xRRGGBB to sRGB float color.
inline vec3 hex(unsigned rgb) {
    return {((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f};
}
inline vec4 hex(unsigned rgb, float alpha) { return vec4(hex(rgb), alpha); }

// The colour of a black body at `kelvin` (1000 K candle .. 40000 K blue sky), as an sRGB
// colour with its largest channel at 1: 1900 K candle, 2700 K tungsten bulb, 4000 K cool
// white, 5500 K noon sun, 6500 K overcast, 10000 K blue shade. (Tanner Helland's fit.)
inline vec3 fromKelvin(float kelvin) {
    const float t = std::fmin(std::fmax(kelvin, 1000.0f), 40000.0f) / 100.0f;
    float r, g, b;
    if (t <= 66.0f) {
        r = 255.0f;
        g = 99.4708025861f * std::log(t) - 161.1195681661f;
        b = t <= 19.0f ? 0.0f : 138.5177312231f * std::log(t - 10.0f) - 305.0447927307f;
    } else {
        r = 329.698727446f * std::pow(t - 60.0f, -0.1332047592f);
        g = 288.1221695283f * std::pow(t - 60.0f, -0.0755148492f);
        b = 255.0f;
    }
    vec3 c = glm::clamp(vec3(r, g, b) / 255.0f, vec3(0.0f), vec3(1.0f));
    const float m = std::fmax(c.r, std::fmax(c.g, c.b));
    return m > 0.0f ? c / m : vec3(1.0f);
}

} // namespace sd::color
