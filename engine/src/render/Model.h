#pragma once
// A model is a set of mesh parts, each with a material and a transform relative
// to the model origin. Load glTF 2.0 files (.glb or .gltf, e.g. Blender exports)
// with Renderer::loadModel("models/lantern.glb").
#include "core/Types.h"
#include "math/Geometry.h"
#include "render/Mesh.h"
#include "render/Renderer.h"
#include <string>
#include <vector>

namespace sd {

struct ModelPart {
    std::string name;     // glTF node / mesh name
    MeshRef mesh;
    Material material;
    mat4 transform{1.0f}; // node world transform within the model
};

struct Model {
    std::string name;
    std::vector<ModelPart> parts;
    AABB bounds;          // in model space, all parts included
};

using ModelRef = Ref<Model>;

// CPU-side result of parsing a glTF file, before anything touches the GPU.
// Kept separate so it can be unit-tested without a GPU.
struct ModelData {
    struct Part {
        std::string name;
        MeshData mesh;
        Material material;          // textures left empty; see the *Image indices
        int albedoImage = -1;       // index into images, or -1 (sRGB)
        int normalImage = -1;       // tangent-space normal map (linear)
        int metallicRoughnessImage = -1; // G = roughness, B = metallic (linear)
        int occlusionImage = -1;    // R = occlusion (linear)
        int emissiveImage = -1;     // sRGB
        mat4 transform{1.0f};
    };
    std::vector<Part> parts;
    std::vector<Image> images;      // decoded textures; colour space depends on use
};

namespace gltf {
// Parse a .glb/.gltf file. `directory` resolves external .bin/.png files for .gltf.
// Returns nullopt and logs a warning on failure.
std::optional<ModelData> parse(const std::vector<u8>& bytes, const std::string& directory);
std::optional<ModelData> parseFile(const std::string& fullPath);
} // namespace gltf

} // namespace sd
