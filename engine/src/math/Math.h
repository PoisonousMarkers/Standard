#pragma once
// Engine math: GLM configured for our conventions plus small helpers.
//
// Conventions:
//   - Right-handed, +Y up, cameras look down -Z.
//   - Clip-space depth is 0..1 (D3D12 / Vulkan / Metal via SDL GPU).
//   - Matrices are column-major; transform a point with M * v.
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif
#ifndef GLM_FORCE_RADIANS
#define GLM_FORCE_RADIANS
#endif
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/quaternion.hpp>

namespace sd {

using vec2 = glm::vec2;
using vec3 = glm::vec3;
using vec4 = glm::vec4;
using ivec2 = glm::ivec2;
using ivec3 = glm::ivec3;
using mat3 = glm::mat3;
using mat4 = glm::mat4;
using quat = glm::quat;

namespace math {
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTau = 2.0f * kPi;
inline constexpr vec3 kUp{0.0f, 1.0f, 0.0f};
inline constexpr vec3 kRight{1.0f, 0.0f, 0.0f};
inline constexpr vec3 kForward{0.0f, 0.0f, -1.0f};

inline float radians(float deg) { return deg * (kPi / 180.0f); }
inline float degrees(float rad) { return rad * (180.0f / kPi); }

template <typename T> T lerp(const T& a, const T& b, float t) { return a + (b - a) * t; }
inline quat slerp(const quat& a, const quat& b, float t) { return glm::slerp(a, b, t); }

inline float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clamp(v, 0.0f, 1.0f); }

// Frame-rate independent exponential smoothing: move `current` toward `target`.
// `sharpness` ~ how quickly it converges (higher is snappier).
template <typename T> T damp(const T& current, const T& target, float sharpness, float dt) {
    return lerp(current, target, 1.0f - std::exp(-sharpness * dt));
}

// Rotation from yaw (around +Y) and pitch (around local +X), in radians.
inline quat fromYawPitch(float yaw, float pitch) {
    return glm::angleAxis(yaw, kUp) * glm::angleAxis(pitch, kRight);
}

inline quat fromEuler(const vec3& radiansXYZ) { return quat(radiansXYZ); }

// Rotation that makes -Z face `direction`.
// When `direction` is (anti)parallel to `up`, a fallback up axis is used so the
// result is always a valid unit rotation (e.g. looking straight up or down).
inline quat lookRotation(const vec3& direction, const vec3& up = kUp) {
    vec3 dir = glm::normalize(direction);
    vec3 u = glm::normalize(up);
    if (std::abs(glm::dot(dir, u)) > 0.9999f) {
        // Match what pitching a default camera (facing -Z) would give: looking up, the
        // top of the view points +Z; looking down, it points -Z.
        u = std::abs(dir.z) < 0.9f ? vec3(0.0f, 0.0f, dir.y > 0.0f ? 1.0f : -1.0f) : vec3(1.0f, 0.0f, 0.0f);
    }
    return glm::normalize(glm::quatLookAtRH(dir, u));
}

inline mat4 perspective(float fovYRadians, float aspect, float zNear, float zFar) {
    return glm::perspectiveRH_ZO(fovYRadians, aspect, zNear, zFar);
}

// Pixel-space ortho with (0,0) at the top-left and +Y down.
inline mat4 orthoPixels(float width, float height) {
    return glm::orthoRH_ZO(0.0f, width, height, 0.0f, -1.0f, 1.0f);
}

inline mat4 lookAt(const vec3& eye, const vec3& target, const vec3& up = kUp) {
    return glm::lookAtRH(eye, target, up);
}
} // namespace math
} // namespace sd
