#pragma once
#include "math/Math.h"

namespace sd {

struct Camera {
    vec3 position{0.0f, 2.0f, 6.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // identity looks down -Z
    float fovY = math::radians(60.0f);
    float nearPlane = 0.1f;
    float farPlane = 500.0f;
    // Orthographic projection (editor top / front / side views): no perspective, the
    // view shows orthoSize metres above and below its centre. fovY is then unused.
    bool orthographic = false;
    float orthoSize = 10.0f; // half the view height, metres

    vec3 forward() const { return rotation * math::kForward; }
    vec3 right() const { return rotation * math::kRight; }
    vec3 up() const { return rotation * math::kUp; }

    void lookAt(const vec3& target, const vec3& worldUp = math::kUp) {
        vec3 dir = target - position;
        if (glm::dot(dir, dir) > 1e-8f) rotation = math::lookRotation(dir, worldUp);
    }

    mat4 view() const { return glm::mat4_cast(glm::conjugate(rotation)) * glm::translate(mat4(1.0f), -position); }
    mat4 projection(float aspect) const {
        if (orthographic) {
            const float h = orthoSize > 1e-4f ? orthoSize : 1e-4f, w = h * aspect;
            return glm::orthoRH_ZO(-w, w, -h, h, nearPlane, farPlane);
        }
        return math::perspective(fovY, aspect, nearPlane, farPlane);
    }
    mat4 viewProjection(float aspect) const { return projection(aspect) * view(); }
};

} // namespace sd
