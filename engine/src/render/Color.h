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

} // namespace sd::color
