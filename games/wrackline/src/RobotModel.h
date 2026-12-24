#pragma once
// Draws a robot from its model file: every bone follows a node of the robot, so the code that
// moves the nodes (and the hit shapes on them) moves the model. Pieces can be hidden, can glow,
// and can come off as loose objects.
#include <Standard.h>

namespace wl {
using namespace sd;

// On a robot's root. The model's root bone is that entity.
struct RobotModel {
    ModelRef model;
    std::vector<Entity> joints; // one per bone; kNullEntity: stays as it is on its parent bone
    struct Look {
        bool hidden = false;
        float glow = -1.0f; // emissive intensity; -1 leaves the material alone
        vec3 colour{1.0f};
        float scorch = 0.0f, tone = 1.0f; // RobotWounds.h
    };
    std::vector<Look> looks; // one per part of the model
    float opacity = 1.0f;    // of all of it; 0 is not drawn
    float seed = 1.0f;       // where the scorched patches are
    // The same with fewer parts and corners, for the distance: loaded when first seen there (SiteMesh::machine).
    mutable ModelRef far, farther;

    void set(ModelRef m);
    void bind(std::string_view bone, Entity node);
    void hide(std::string_view piece);
    // Only the materials of the piece that glow in the file.
    void glow(std::string_view piece, const vec3& colour, float power);
    std::vector<int> partsOf(std::string_view piece) const;
    // One matrix a bone for drawSkinnedMesh, seen from `root`, the entity this is on.
    std::vector<mat4> pose(const World& world, Entity root, float alpha) const; // alpha below zero: right now
    std::vector<mat4> pose(const World& world, Entity root, WorldMatrices& now) const;
};

// On a loose object: some pieces of a model, in the pose they came off in, moved along with it.
struct ModelPiece {
    ModelRef model;
    std::vector<int> parts;
    std::vector<mat4> skin; // as RobotModel::pose()
    mat4 fit{1.0f};         // from the model's space to the object's, without its scale
    Entity from = kNullEntity; // the robot it was on
    float scorch = 0.0f, tone = 1.0f, seed = 1.0f; // RobotWounds.h
};

mat4 withoutScale(const mat4& m);
void drawRobotModels(const World& world, Renderer& renderer, float alpha);

} // namespace wl
