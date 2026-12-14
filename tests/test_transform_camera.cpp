#include <doctest/doctest.h>
#include "math/Math.h"
#include "math/Transform.h"
#include "render/Camera.h"
#include <cmath>

using namespace sd;

namespace {

bool closeVec(const vec3& a, const vec3& b, float eps = 1e-4f) { return glm::length(a - b) < eps; }

bool closeMat(const mat4& a, const mat4& b, float eps = 1e-4f) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::abs(a[c][r] - b[c][r]) > eps) return false;
    return true;
}

bool finiteVec(const vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

vec3 project(const mat4& m, const vec3& p) {
    vec4 c = m * vec4(p, 1.0f);
    return vec3(c) / c.w;
}

void checkOrthonormal(const vec3& f, const vec3& r, const vec3& u) {
    CHECK(glm::length(f) == doctest::Approx(1.0f));
    CHECK(glm::length(r) == doctest::Approx(1.0f));
    CHECK(glm::length(u) == doctest::Approx(1.0f));
    CHECK(glm::dot(f, r) == doctest::Approx(0.0f));
    CHECK(glm::dot(f, u) == doctest::Approx(0.0f));
    CHECK(glm::dot(r, u) == doctest::Approx(0.0f));
    // Right-handed: right x up = backward (-forward).
    CHECK(closeVec(glm::cross(r, u), -f));
}

quat someRotation() { return glm::normalize(math::fromYawPitch(math::radians(37.0f), math::radians(-21.0f)) *
                                            glm::angleAxis(math::radians(13.0f), math::kForward)); }

} // namespace

TEST_SUITE("transform_camera") {

TEST_CASE("default Transform has an identity matrix and canonical axes") {
    Transform t;
    CHECK(closeMat(t.matrix(), mat4(1.0f)));
    CHECK(closeVec(t.forward(), {0, 0, -1}));
    CHECK(closeVec(t.right(), {1, 0, 0}));
    CHECK(closeVec(t.up(), {0, 1, 0}));
}

TEST_CASE("Transform matrix equals translate times rotate times scale") {
    Transform t;
    t.position = {3, -2, 5};
    t.rotation = someRotation();
    t.scale = {2, 0.5f, 3};
    mat4 expected = glm::translate(mat4(1.0f), t.position) * glm::mat4_cast(t.rotation) *
                    glm::scale(mat4(1.0f), t.scale);
    CHECK(closeMat(t.matrix(), expected));
    // The translation column is the position.
    CHECK(closeVec(vec3(t.matrix()[3]), t.position));
}

TEST_CASE("Transform non-uniform scale is applied before rotation") {
    Transform t;
    t.rotation = glm::angleAxis(math::radians(90.0f), vec3(0, 0, 1)); // +X -> +Y
    t.scale = {3, 1, 1};
    // (1,0,0) -> scaled (3,0,0) -> rotated (0,3,0). If rotation came first it would stay length 1.
    CHECK(closeVec(vec3(t.matrix() * vec4(1, 0, 0, 1)), {0, 3, 0}));
    CHECK(closeVec(vec3(t.matrix() * vec4(0, 1, 0, 1)), {-1, 0, 0}));
}

TEST_CASE("Transform matrix leaves directions untranslated (w = 0)") {
    Transform t;
    t.position = {10, 20, 30};
    t.rotation = someRotation();
    vec3 dir = vec3(t.matrix() * vec4(math::kForward, 0.0f));
    CHECK(closeVec(dir, t.forward()));
}

TEST_CASE("Transform matrix times its inverse is the identity") {
    Transform t;
    t.position = {1, 2, 3};
    t.rotation = someRotation();
    t.scale = {2, 3, 4};
    mat4 m = t.matrix();
    CHECK(closeMat(m * glm::inverse(m), mat4(1.0f)));
}

TEST_CASE("Transform forward right and up stay orthonormal for an arbitrary rotation") {
    Transform t;
    t.rotation = someRotation();
    checkOrthonormal(t.forward(), t.right(), t.up());
}

TEST_CASE("Transform axes match the rotated matrix columns") {
    Transform t;
    t.rotation = someRotation();
    mat4 m = t.matrix();
    CHECK(closeVec(vec3(m[0]), t.right()));
    CHECK(closeVec(vec3(m[1]), t.up()));
    CHECK(closeVec(vec3(m[2]), -t.forward()));
}

TEST_CASE("Transform::lerp returns the endpoints at t = 0 and t = 1 and blends scale") {
    Transform a, b;
    a.position = {1, 1, 1};
    a.scale = {1, 1, 1};
    b.position = {5, -3, 9};
    b.rotation = glm::angleAxis(math::radians(60.0f), math::kRight);
    b.scale = {3, 5, 7};
    Transform s = Transform::lerp(a, b, 0.0f);
    Transform e = Transform::lerp(a, b, 1.0f);
    CHECK(closeVec(s.position, a.position));
    CHECK(closeVec(e.position, b.position));
    CHECK(closeVec(e.forward(), b.forward()));
    CHECK(closeVec(Transform::lerp(a, b, 0.5f).scale, {2, 3, 4}));
}

TEST_CASE("Camera forward right and up are orthonormal after lookAt") {
    Camera cam;
    cam.position = {4, 3, -7};
    cam.lookAt({-2, 0.5f, 1});
    checkOrthonormal(cam.forward(), cam.right(), cam.up());
    CHECK(closeVec(cam.forward(), glm::normalize(vec3(-2, 0.5f, 1) - cam.position)));
    // Default world up keeps the camera level: right has no vertical component.
    CHECK(cam.right().y == doctest::Approx(0.0f));
}

TEST_CASE("Camera lookAt at its own position leaves the rotation unchanged") {
    Camera cam;
    cam.position = {1, 2, 3};
    cam.rotation = someRotation();
    quat before = cam.rotation;
    cam.lookAt(cam.position);
    CHECK(cam.rotation.w == doctest::Approx(before.w));
    CHECK(cam.rotation.x == doctest::Approx(before.x));
    CHECK(cam.rotation.y == doctest::Approx(before.y));
    CHECK(cam.rotation.z == doctest::Approx(before.z));
}

TEST_CASE("Camera lookAt straight up along world up gives a finite rotation") {
    // Regression: a direction parallel to worldUp used to give a degenerate basis
    // (non-unit quaternion, forward = (0, 0.5, -0.5)). Fixed in math::lookRotation.
    Camera cam;
    cam.position = {0, 0, 0};
    cam.lookAt({0, 10, 0});
    CHECK(finiteVec(cam.forward()));
    CHECK(glm::length(cam.rotation) == doctest::Approx(1.0f));
    CHECK(closeVec(cam.forward(), {0, 1, 0}));
}

TEST_CASE("Camera view times the camera world matrix is the identity") {
    Camera cam;
    cam.position = {3, 4, -5};
    cam.rotation = someRotation();
    mat4 world = glm::translate(mat4(1.0f), cam.position) * glm::mat4_cast(cam.rotation);
    CHECK(closeMat(cam.view() * world, mat4(1.0f)));
    CHECK(closeMat(cam.view() * glm::inverse(cam.view()), mat4(1.0f)));
}

TEST_CASE("Camera view puts the camera at the origin looking down -Z") {
    Camera cam;
    cam.position = {3, 4, -5};
    cam.rotation = someRotation();
    mat4 v = cam.view();
    CHECK(closeVec(vec3(v * vec4(cam.position, 1)), {0, 0, 0}));
    vec3 ahead = cam.position + cam.forward() * 2.0f;
    CHECK(closeVec(vec3(v * vec4(ahead, 1)), {0, 0, -2}));
    vec3 right = cam.position + cam.right();
    CHECK(closeVec(vec3(v * vec4(right, 1)), {1, 0, 0}));
    vec3 up = cam.position + cam.up();
    CHECK(closeVec(vec3(v * vec4(up, 1)), {0, 1, 0}));
}

TEST_CASE("Camera projection maps the near plane to depth 0 and the far plane to depth 1") {
    Camera cam;
    cam.nearPlane = 0.5f;
    cam.farPlane = 200.0f;
    mat4 p = cam.projection(1.0f);
    CHECK(project(p, {0, 0, -0.5f}).z == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(project(p, {0, 0, -200.0f}).z == doctest::Approx(1.0f).epsilon(1e-4));
    // Depth increases monotonically with distance.
    float prev = -1.0f;
    for (float d : {0.5f, 1.0f, 5.0f, 50.0f, 199.0f}) {
        float z = project(p, {0, 0, -d}).z;
        CHECK(z > prev);
        prev = z;
    }
}

TEST_CASE("Camera projection maps the vertical fov edge to NDC y = 1") {
    Camera cam;
    cam.fovY = math::radians(90.0f);
    mat4 p = cam.projection(1.0f);
    // At distance 1 the half-height of a 90 degree frustum is tan(45) = 1.
    vec3 top = project(p, {0, 1, -1});
    CHECK(top.y == doctest::Approx(1.0f));
    vec3 side = project(p, {1, 0, -1});
    CHECK(side.x == doctest::Approx(1.0f));
}

TEST_CASE("Camera projection divides horizontal scale by the aspect ratio") {
    Camera cam;
    mat4 square = cam.projection(1.0f);
    mat4 wide = cam.projection(2.0f);
    CHECK(wide[1][1] == doctest::Approx(square[1][1]));        // vertical fov fixed
    CHECK(wide[0][0] == doctest::Approx(square[0][0] / 2.0f)); // horizontal squeezed
    CHECK(wide[1][1] / wide[0][0] == doctest::Approx(2.0f));
    // A point at the horizontal fov edge for aspect 2 lands on NDC x = 1.
    float halfH = std::tan(cam.fovY * 0.5f);
    CHECK(project(wide, {2.0f * halfH, 0, -1}).x == doctest::Approx(1.0f));
}

TEST_CASE("Camera viewProjection equals projection times view") {
    Camera cam;
    cam.position = {1, 2, 3};
    cam.rotation = someRotation();
    CHECK(closeMat(cam.viewProjection(1.5f), cam.projection(1.5f) * cam.view()));
}

TEST_CASE("Orthographic camera keeps sizes independent of distance") {
    Camera cam;
    cam.orthographic = true;
    cam.orthoSize = 5.0f;
    cam.nearPlane = 0.1f;
    cam.farPlane = 100.0f;
    mat4 p = cam.projection(2.0f);
    // orthoSize metres above the centre is the top edge, at any depth; aspect widens x.
    CHECK(project(p, {0, 5, -1}).y == doctest::Approx(1.0f));
    CHECK(project(p, {0, 5, -80}).y == doctest::Approx(1.0f));
    CHECK(project(p, {10, 0, -30}).x == doctest::Approx(1.0f));
    CHECK(project(p, {-10, -5, -3}).x == doctest::Approx(-1.0f));
    // Depth is linear and zero-to-one between the planes; w stays 1.
    CHECK(project(p, {0, 0, -0.1f}).z == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(project(p, {0, 0, -100.0f}).z == doctest::Approx(1.0f));
    CHECK(project(p, {0, 0, -50.05f}).z == doctest::Approx(0.5f));
    vec4 c = p * vec4(3, 2, -40, 1);
    CHECK(c.w == doctest::Approx(1.0f));
    // Switching back gives the perspective matrix again.
    cam.orthographic = false;
    CHECK(closeMat(cam.projection(2.0f), math::perspective(cam.fovY, 2.0f, cam.nearPlane, cam.farPlane)));
}

} // TEST_SUITE
