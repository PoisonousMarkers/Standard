#include <doctest/doctest.h>
#include "render/Mesh.h"

using namespace sd;

// Every triangle must wind counter-clockwise when seen from outside, i.e. its
// geometric normal points the same way as the vertex normals.
static void checkWinding(const MeshData& m) {
    REQUIRE(m.indices.size() % 3 == 0);
    int bad = 0;
    for (size_t i = 0; i < m.indices.size(); i += 3) {
        const Vertex& a = m.vertices[m.indices[i]];
        const Vertex& b = m.vertices[m.indices[i + 1]];
        const Vertex& c = m.vertices[m.indices[i + 2]];
        vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::length(n) < 1e-9f) continue;
        if (glm::dot(n, a.normal + b.normal + c.normal) <= 0.0f) ++bad;
    }
    CHECK(bad == 0);
}

TEST_CASE("primitives have outward counter-clockwise triangles") {
    checkWinding(primitives::cube());
    checkWinding(primitives::box({1, 2, 3}));
    checkWinding(primitives::sphere(0.5f, 16, 8));
    checkWinding(primitives::plane(2, 2, 3));
}

TEST_CASE("primitive sizes and bounds") {
    MeshData cube = primitives::cube(2.0f);
    CHECK(cube.vertices.size() == 24);
    CHECK(cube.indices.size() == 36);
    AABB b = cube.bounds();
    CHECK(b.min.x == doctest::Approx(-1.0f));
    CHECK(b.max.y == doctest::Approx(1.0f));

    AABB s = primitives::sphere(0.5f).bounds();
    CHECK(s.max.y == doctest::Approx(0.5f));

    MeshData merged;
    merged.append(cube, glm::translate(mat4(1.0f), vec3(10, 0, 0)));
    CHECK(merged.bounds().min.x == doctest::Approx(9.0f));
}
