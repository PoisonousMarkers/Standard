#pragma once
// Meshes for a simulated tree: the branch structure as tapered cylinders, and leaf or
// blossom clumps at the tips. Rebuilt whenever the tree changes (a cut, a season step).
// Placeholder geometry until the models thread's trunk and leaf-card assets arrive.
#include "TreeSim.h"
#include "render/Mesh.h"

namespace ho {

// Every limb, or only `limbs` if given. `origin` is subtracted from every vertex (a cut
// limb's mesh is built around its cut point so it can fall and turn about it).
sd::MeshData branchMesh(const Tree& tree, const std::vector<int>* limbs = nullptr, const vec3& origin = vec3(0.0f));

// Clumps at the tips. `amount` 0..1 scales them (bud burst, autumn fall); `droop` 0..1
// sags them (a thirsty tree). `size` is a clump's radius in metres at amount 1.
// `limbs` (optional) keeps only the clumps on those limbs; `origin` as for branchMesh.
sd::MeshData clumpMesh(const Tree& tree, float amount, float droop, float size, uint32_t salt,
                       const std::vector<int>* limbs = nullptr, const vec3& origin = vec3(0.0f));

// Five-petal flowers on the outside of the leaf lobes (matching clumpMesh's lobes for
// `leafSize`); `amount` 0..1 is how far the bloom has come.
sd::MeshData blossomMesh(const Tree& tree, float amount, float leafSize, uint32_t salt);

} // namespace ho
