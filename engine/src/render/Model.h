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

    // For machines whose nodes the game moves (scene/ModelParts.h):
    int node = -1;        // the node that carries it (Model::nodes): a bone for a skinned part
    mat4 offset{1.0f};    // from the mesh's space to that node's
    bool bends = false;   // skinned to several bones; otherwise it moves with `node` as one solid piece
    AABB bounds;          // of the mesh, in the mesh's own space
};

// A node of the file: a bone, an object, or an empty that only marks a place.
struct ModelNode {
    std::string name;
    int parent = -1;      // index into Model::nodes, always smaller than the node's own; -1 = root
    mat4 local{1.0f};     // rest transform relative to the parent
    int joint = -1;       // index into Model::skeleton, if it is a bone
};

// A point or spot light placed in the file (KHR_lights_punctual). It sits at its node and
// shines along the node's -Z; `light.position` and `light.direction` are not used.
struct ModelLight {
    std::string name;
    int node = -1;
    PointLight light;
};

// What a part's name says about it. Names are split at dots:
//
//   plate_front               the piece itself
//   plate_front.bolts         more of the same piece: it moves, hides and breaks off with it
//                             (put on another bone than the piece, it moves with that one)
//   plate_front.detail_wires  the same, but only drawn up close, and casts no shadow
//   plate_front.lod1          drawn instead of the piece (all of it) from the first step of distance on
//
// A side letter stays in the name of the piece ("arm.L.bolts" is part of "arm.L"), and the
// numbers Blender adds to copies (".001") mean nothing.
struct PartName {
    std::string_view piece;
    int lod = 0;
    bool detail = false;
    bool sub = false; // has something after the piece other than a number
};
PartName parsePartName(std::string_view name);

struct Model {
    std::string name;
    std::vector<ModelPart> parts;
    std::vector<ModelNode> nodes;      // every node of the file, parents before children
    std::vector<int> jointNodes;       // skeleton joint -> index into nodes
    std::vector<ModelLight> lights;
    AABB bounds;          // in model space, all parts included (skinned parts in their bind pose)
    Skeleton skeleton;    // empty unless the file has skins
    std::vector<AnimationClip> animations;
    // The rest pose, for drawing a skinned model that has no Animator.
    std::vector<mat4> restJointMatrices; // joint -> model space
    std::vector<mat4> restSkinMatrices;  // restJointMatrices * inverseBind
    u32 revision = 0;     // goes up when hot reload replaces the contents
    bool loading = false; // Renderer::loadModelAsync: true until the parts are uploaded

    bool skinned() const { return !skeleton.empty(); }
    // -1 if there is none. A bone comes before an object of the same name: a mesh skinned to it
    // is often called the same, and moving that object does nothing.
    int findNode(std::string_view nodeName) const;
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
        int node = -1;              // as in ModelPart
        mat4 offset{1.0f};
        bool bends = false;
        int materialIndex = -1;     // the file's material
        int sharedMesh = -1;        // parts with the same number (0 and up) have the same mesh data
    };
    std::vector<Part> parts;
    std::vector<ModelNode> nodes;   // as in Model
    std::vector<int> jointNodes;
    std::vector<ModelLight> lights;
    std::vector<Image> images;      // decoded textures; colour space depends on use
    Skeleton skeleton;              // joints of every skin in the file; empty without skins
    std::vector<AnimationClip> animations; // only loaded when there is a skeleton
};

namespace gltf {
// Parse a .glb/.gltf file. `directory` resolves external .bin/.png files for .gltf.
// Returns nullopt and logs a warning on failure.
std::optional<ModelData> parse(const std::vector<u8>& bytes, const std::string& directory);
std::optional<ModelData> parseFile(const std::string& fullPath);
// Hangs the sub-parts of each piece (PartName::sub) on the piece, and joins those that share a
// material and move together into one mesh, so a hundred bolts and panels cost one draw.
// parse() does this.
void joinSubParts(ModelData& data);
// The model without its meshes and textures: everything but drawing works (tools, tests).
Model withoutGpu(const ModelData& data);
} // namespace gltf

} // namespace sd
