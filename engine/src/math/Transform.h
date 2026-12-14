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

    // Inverse of matrix() for matrices without shear.
    static Transform fromMatrix(const mat4& m) {
        Transform t;
        t.position = vec3(m[3]);
        vec3 c0(m[0]), c1(m[1]), c2(m[2]);
        t.scale = {glm::length(c0), glm::length(c1), glm::length(c2)};
        if (glm::dot(glm::cross(c0, c1), c2) < 0.0f) t.scale.x = -t.scale.x; // mirrored
        mat3 r(c0 / (t.scale.x != 0.0f ? t.scale.x : 1.0f), c1 / (t.scale.y != 0.0f ? t.scale.y : 1.0f),
               c2 / (t.scale.z != 0.0f ? t.scale.z : 1.0f));
        t.rotation = glm::normalize(glm::quat_cast(r));
        return t;
    }

    static Transform lerp(const Transform& a, const Transform& b, float t) {
        Transform r;
        r.position = math::lerp(a.position, b.position, t);
        r.rotation = math::slerp(a.rotation, b.rotation, t);
        r.scale = math::lerp(a.scale, b.scale, t);
        return r;
    }
};

} // namespace sd
