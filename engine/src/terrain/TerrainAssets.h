#pragma once
// Built-in content for terrains, generated in code so a terrain looks right without any
// asset files: tileable material textures ("builtin:grass", ...) and foliage meshes
// ("builtin:grass", "builtin:tree", ...). CPU only.
#include "render/Mesh.h"
#include "render/Texture.h"
#include <string>
#include <vector>

namespace sd::terrain {

// Kinds accepted by builtinLayerImages: grass, dirt, rock, sand, snow, forest.
const std::vector<std::string>& builtinLayerKinds();
// Tileable textures of a kind, size x size: `albedo` is sRGB colour with the surface
// height in alpha (for height blending), `normal` a tangent-space normal map (+Y up) with
// roughness in alpha. False for an unknown kind.
bool builtinLayerImages(const std::string& kind, u32 size, Image& albedo, Image& normal);
// Bilinear resize (box filter when shrinking by more than half).
Image resizeImage(const Image& image, u32 width, u32 height);
// The next smaller mip (2 x 2 box filter).
Image halveImage(const Image& image);

// One tuft of grass blades, root at the origin, about half a metre tall. uv.y runs from 0
// at the root to 1 at the tips (the wind shader bends by it).
MeshData grassTuftMesh(u32 seed = 1);

struct FoliagePartData {
    MeshData mesh;
    vec3 color{1.0f}; // sRGB
    float roughness = 0.9f;
};
// Kinds: tree (a pine, about 4.5 m), bush, rock. Standing on the origin.
const std::vector<std::string>& builtinFoliageKinds();
bool builtinFoliageMesh(const std::string& kind, std::vector<FoliagePartData>& parts);

} // namespace sd::terrain
