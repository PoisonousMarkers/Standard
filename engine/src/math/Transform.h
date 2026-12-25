#pragma once
#include "math/Math.h"

namespace sd {

// Position / rotation / scale. Also used as the ECS transform component.
// a * b for matrices whose last row is 0 0 0 1, as every Transform's is: a third less work than for any others.
inline mat4 affineMul(const mat4& a, const mat4& b) {
    mat4 m;
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 3; ++r) m[c][r] = a[0][r] * b[c][0] + a[1][r] * b[c][1] + a[2][r] * b[c][2];
        m[c][3] = 0.0f;
    }
    for (int r = 0; r < 3; ++r) m[3][r] += a[3][r];
    m[3][3] = 1.0f;
    return m;
}

struct Transform {
    vec3 position{0.0f};
    quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 scale{1.0f};

    mat4 matrix() const {
        const mat3 r = glm::mat3_cast(rotation);
        return {vec4(r[0] * scale.x, 0.0f), vec4(r[1] * scale.y, 0.0f), vec4(r[2] * scale.z, 0.0f), vec4(position, 1.0f)};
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
