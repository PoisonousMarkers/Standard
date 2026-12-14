#pragma once
#include "math/Math.h"

namespace sd {

// Position / rotation / scale. Also used as the ECS transform component.
struct Transform {
    vec3 position{0.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 scale{1.0f};

    mat4 matrix() const {
        mat4 m = glm::translate(mat4(1.0f), position);
        m *= glm::mat4_cast(rotation);
        m = glm::scale(m, scale);
        return m;
    }

    vec3 forward() const { return rotation * math::kForward; }
    vec3 right() const { return rotation * math::kRight; }
    vec3 up() const { return rotation * math::kUp; }

    static Transform lerp(const Transform& a, const Transform& b, float t) {
        Transform r;
        r.position = math::lerp(a.position, b.position, t);
        r.rotation = math::slerp(a.rotation, b.rotation, t);
        r.scale = math::lerp(a.scale, b.scale, t);
        return r;
    }
};

} // namespace sd
