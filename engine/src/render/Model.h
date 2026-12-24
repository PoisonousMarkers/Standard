#pragma once
// A model is a set of mesh parts, each with a material and a transform relative
// to the model origin. Load glTF 2.0 files (.glb or .gltf, e.g. Blender exports)
// with Renderer::loadModel("models/lantern.glb").
//
// A model with glTF skins also carries a Skeleton and its animation clips; give the
// entity an Animator (animation/Animator.h) next to its ModelRenderer to play them.
#include "animation/Skeleton.h"
#include "core/Types.h"
#include "math/Geometry.h"
#include "render/Mesh.h"
#include "render/Renderer.h"
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct ModelPart {
    std::string name;     // glTF node / mesh name
    MeshRef mesh;
    Material material;
    mat4 transform{1.0f}; // node world transform within the model (identity for skinned parts)
};

struct Model {
    std::string name;
    std::vector<ModelPart> parts;
    AABB bounds;          // in model space, all parts included (skinned parts in their bind pose)
    Skeleton skeleton;    // empty unless the file has skins
    std::vector<AnimationClip> animations;
    // The rest pose, for drawing a skinned model that has no Animator.
    std::vector<mat4> restJointMatrices; // joint -> model space
    std::vector<mat4> restSkinMatrices;  // restJointMatrices * inverseBind
    u32 revision = 0;     // goes up when hot reload replaces the contents
    bool loading = false; // Renderer::loadModelAsync: true until the parts are uploaded

    bool skinned() const { return !skeleton.empty(); }
    // Clip by name, or nullptr. The pointer is good until the model is hot-reloaded.
    const AnimationClip* findAnimation(std::string_view clipName) const {
        for (const AnimationClip& clip : animations)
            if (clip.name == clipName) return &clip;
        return nullptr;
    }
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
    // With gltf::Images::Shared, as long as images: the full path of a picture that lies in a file of its own and has
    // not been decoded (its Image is empty), or "".
    std::vector<std::string> imageFiles;
    Skeleton skeleton;              // joints of every skin in the file; empty without skins
    std::vector<AnimationClip> animations; // only loaded when there is a skeleton
};

// What to change in a model between reading and uploading it (Renderer::loadModel). `apply` runs on a worker thread
// when the load is asynchronous, and again on every hot reload; `name` tells the edits of one file apart.
struct ModelEdit {
    std::string name;
    std::function<void(ModelData&)> apply;
    bool shapesOnly = false; // it drops the pictures anyway: don't read them
};

namespace gltf {
// Parse a .glb/.gltf file. `directory` resolves external .bin/.png files for .gltf.
// Returns nullopt and logs a warning on failure.
// Images: decode every picture into the result, or leave those in files of their own to the caller, who can then load
// a file once for all the models that use it (the Renderer does). Shared also takes cooked pictures (Image::cooked)
// for those inside the model. None: only the shapes are wanted; the pictures keep their numbers and stay empty.
enum class Images { Decode, Shared, None };
std::optional<ModelData> parse(const std::vector<u8>& bytes, const std::string& directory, Images images = Images::Decode);
std::optional<ModelData> parseFile(const std::string& fullPath, Images images = Images::Decode);
} // namespace gltf

} // namespace sd
