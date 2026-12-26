// Distance meshes are built on the CPU when the site loads.
#include "SiteMesh.h"
#include <doctest/doctest.h>

using namespace sd;

TEST_CASE("a long narrow rail survives the distance mesh while a small tab disappears") {
    MeshData mesh;
    for (const vec3 p : {vec3(0, 0, 0), vec3(8, 0, 0), vec3(8, 0.09f, 0), vec3(0, 0.09f, 0),
                         vec3(1, 0, 0), vec3(1.02f, 0, 0), vec3(1, 0.02f, 0)})
        mesh.vertices.push_back({p, vec3(0, 0, 1), vec2(0.0f)});
    mesh.indices = {0, 1, 2, 0, 2, 3, 4, 5, 6};
    for (const float cell : {0.12f, 0.25f}) {
        CAPTURE(cell);
        const auto far = wl::SiteMesh::coarse(mesh, cell);
        REQUIRE(far.indices.size() == 6);
        for (size_t i = 0; i < 6; ++i)
            CHECK(far.vertices[far.indices[i]].position == mesh.vertices[mesh.indices[i]].position);
        CHECK(wl::SiteMesh::coarse(mesh, cell, false).indices.empty());
    }
}
