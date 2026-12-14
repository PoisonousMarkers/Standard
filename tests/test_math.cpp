#include <doctest/doctest.h>
#include "math/Math.h"
#include "math/Transform.h"
#include "render/Camera.h"

using namespace sd;

static bool near(vec3 a, vec3 b, float eps = 1e-4f) { return glm::length(a - b) < eps; }

TEST_CASE("transform matrix applies scale, then rotation, then translation") {
    Transform t;
    t.position = {1, 2, 3};
    t.rotation = glm::angleAxis(math::radians(90.0f), math::kUp);
    t.scale = {2, 2, 2};
    vec3 p = vec3(t.matrix() * vec4(1, 0, 0, 1));
    // (1,0,0) scaled -> (2,0,0), rotated 90deg about +Y -> (0,0,-2), translated -> (1,2,1)
    CHECK(near(p, {1, 2, 1}));
}

TEST_CASE("transform lerp blends position and rotation") {
    Transform a, b;
    b.position = {10, 0, 0};
    b.rotation = glm::angleAxis(math::radians(90.0f), math::kUp);
    Transform m = Transform::lerp(a, b, 0.5f);
    CHECK(near(m.position, {5, 0, 0}));
    CHECK(glm::angle(m.rotation) == doctest::Approx(math::radians(45.0f)).epsilon(1e-3));
}

TEST_CASE("camera looks down -Z by default and lookAt points at the target") {
    Camera cam;
    cam.position = {0, 0, 0};
    CHECK(near(cam.forward(), {0, 0, -1}));
    cam.position = {0, 5, 5};
    cam.lookAt({0, 0, 0});
    CHECK(near(cam.forward(), glm::normalize(vec3(0, -5, -5))));
}

TEST_CASE("view-projection maps a point in front of the camera into clip space 0..1 depth") {
    Camera cam;
    cam.position = {0, 0, 0};
    cam.nearPlane = 0.1f;
    cam.farPlane = 100.0f;
    mat4 vp = cam.viewProjection(16.0f / 9.0f);
    vec4 nearClip = vp * vec4(0, 0, -0.1f, 1);
    vec4 farClip = vp * vec4(0, 0, -100.0f, 1);
    vec4 mid = vp * vec4(0, 0, -10.0f, 1);
    CHECK(nearClip.z / nearClip.w == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(farClip.z / farClip.w == doctest::Approx(1.0f).epsilon(1e-4));
    CHECK(mid.z / mid.w > 0.0f);
    CHECK(mid.z / mid.w < 1.0f);
    // A point above the center projects to +Y in NDC (Y up).
    vec4 up = vp * vec4(0, 1, -10.0f, 1);
    CHECK(up.y / up.w > 0.0f);
}

TEST_CASE("orthoPixels puts the origin at the top-left") {
    mat4 o = math::orthoPixels(800, 600);
    vec4 tl = o * vec4(0, 0, 0, 1);
    vec4 br = o * vec4(800, 600, 0, 1);
    CHECK(tl.x == doctest::Approx(-1.0f));
    CHECK(tl.y == doctest::Approx(1.0f));
    CHECK(br.x == doctest::Approx(1.0f));
    CHECK(br.y == doctest::Approx(-1.0f));
}

TEST_CASE("damp converges toward the target and is frame-rate independent") {
    float a = 0.0f, b = 0.0f;
    a = math::damp(a, 10.0f, 4.0f, 0.5f);
    for (int i = 0; i < 10; ++i) b = math::damp(b, 10.0f, 4.0f, 0.05f);
    CHECK(a == doctest::Approx(b).epsilon(1e-4));
    CHECK(a > 0.0f);
    CHECK(a < 10.0f);
}

TEST_CASE("lookAt straight up or down still gives a unit rotation facing the target") {
    Camera cam;
    cam.position = {0, 0, 0};
    for (vec3 target : {vec3(0, 5, 0), vec3(0, -5, 0)}) {
        cam.lookAt(target);
        CHECK(glm::length(cam.rotation) == doctest::Approx(1.0f).epsilon(1e-4));
        CHECK(near(cam.forward(), glm::normalize(target)));
    }
}
