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
    // What shows once something is off it: "<model>_damage.glb", on the same bones. It has a torn mount for each
    // piece (scar_part_gun), and what is left of a hull and of the turret that was thrown off it (wreck_hull,
    // wreck_turret). Loaded when the robot is first hit. Not every robot has one.
    struct Ruin {
        enum class Is { Mount, Hull, Turret } is = Is::Mount;
        std::vector<int> of;   // the parts of the model it was under, or that the wreck of the hull stands in for
        std::vector<int> body; // what is left on its bone
        bool onHull = false;   // or on a turret, not on a leg
    };
    mutable ModelRef damage;
    mutable std::vector<Ruin> ruins; // one per part of it
    mutable bool askedForDamage = false;
    mutable int hullBone = -1; // the bone its largest part hangs on, -1: not looked for yet, -2: none
    mutable AABB hull{};       // that part, before any bone moves it

    void set(ModelRef m);
    void bind(std::string_view bone, Entity node);
    void hide(std::string_view piece, bool hidden = true);
    // Only the materials of the piece that glow in the file.
    void glow(std::string_view piece, const vec3& colour, float power);
    std::vector<int> partsOf(std::string_view piece) const;
    bool gone(const std::vector<int>& parts) const; // all of them are hidden
    bool blown() const; // its turret, battery or core is off: only the end does that
    // The parts of `damage` that show now: its mounts, and the wreck of the hull once it is blown. `thrown`: those
    // on the turret that has come off.
    std::vector<int> ruined(bool thrown) const;
    bool scarred(int part) const; // `damage` shows what it looks like where that part was
    // One matrix a bone for drawSkinnedMesh, seen from `root`, the entity this is on.
    std::vector<mat4> pose(const World& world, Entity root, float alpha) const; // alpha below zero: right now
    std::vector<mat4> pose(const World& world, Entity root, WorldMatrices& now) const;
};

// On a loose object: some pieces of a model, in the pose they came off in, moved along with it.
struct ModelPiece {
    ModelRef model;
    std::vector<int> parts;
    ModelRef damage;              // of its RobotModel, if any of `ruins` shows
    std::vector<int> ruins;
    std::vector<mat4> skin; // as RobotModel::pose()
    mat4 fit{1.0f};         // from the model's space to the object's, without its scale
    Entity from = kNullEntity; // the robot it was on
    float scorch = 0.0f, tone = 1.0f, seed = 1.0f; // RobotWounds.h
};

// What each part of a `damage` file belongs to. `on`: the bone that moves each part of the robot's model, `names` and
// `damageOn`: the parts of the file and their bones.
std::vector<RobotModel::Ruin> ruinsOf(const RobotModel& robot, const std::vector<int>& on, const std::vector<std::string>& names, const std::vector<int>& damageOn);

mat4 withoutScale(const mat4& m);
void drawRobotModels(const World& world, Renderer& renderer, float alpha);

} // namespace wl
