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
    };
    std::vector<Look> looks; // one per part of the model

    void set(ModelRef m);
    void bind(std::string_view bone, Entity node);
    void hide(std::string_view piece);
    // Only the materials of the piece that glow in the file.
    void glow(std::string_view piece, const vec3& colour, float power);
    std::vector<int> partsOf(std::string_view piece) const;
};

// On a loose object: some pieces of a model, as they sit in the file, moved along with it.
struct ModelPiece {
    ModelRef model;
    std::vector<int> parts;
    mat4 fit{1.0f}; // from the model's space to the object's, without its scale
};

mat4 withoutScale(const mat4& m);
void drawRobotModels(const World& world, Renderer& renderer, float alpha);

} // namespace wl
