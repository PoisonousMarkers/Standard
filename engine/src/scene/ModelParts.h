#pragma once
// Machines and guns built from many separate parts, moved, lit and taken apart by name.
//
//   Entity e = world().create("Rover");
//   world().add<ModelRenderer>(e, ModelRenderer{rover});
//   auto& parts = world().add<ModelParts>(e, rover);
//   parts.move("turret", Transform{{}, turnedLeft});        // a node of the file: bone, object or empty
//   parts.follow("wheel_FL", wheelEntity);                  // or let an entity carry it
//   parts.glow("eye_lamp", red, 4.0f);                      // its glowing material, and its real light with it
//   parts.fit("barrel", longBarrel);                        // another model, on the node "slot_barrel"
//   Loose plate = breakOff(world(), e, "plate_front");      // an entity of its own, to throw with physics
//   vec3 at = vec3(nodeWorldMatrix(world(), e, "muzzle")[3]); // from the fitted barrel, if that has one
//
// Pieces go by the first word of their names (PartName in render/Model.h): "plate_front.bolts"
// goes wherever "plate_front" goes. World::render draws the entity's ModelRenderer this way.
// Solid pieces are drawn instanced, so ten machines of one kind cost the draw calls of one.
#include "render/Model.h"
#include "scene/World.h"
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct Animator;

// When a model is drawn in a simpler way, by how tall it is on the screen (1 = the full
// height). That takes its size and a zoomed-in view into account, unlike a distance.
struct DetailSteps {
    // Below the first: ".lod1" parts, and no ".detail" parts. Below the second ".lod2", and so on.
    std::vector<float> steps{0.22f, 0.08f, 0.03f};
    // Its real lights fade out from `lightsFrom` down to `lightsTo`; what glows keeps glowing.
    float lightsFrom = 0.08f, lightsTo = 0.05f;
};
// The step for a size on the screen: 0 = everything. `current` is the last one: it is kept
// until the size is 10% past the limit, so nothing flickers between two.
int detailStep(const DetailSteps& detail, float screenSize, int current);

class ModelParts {
public:
    // The model; left empty, the entity's ModelRenderer model. Loading, or reloaded from disk,
    // it can change under this: everything below is kept by name.
    ModelRef model;
    DetailSteps detail;

    ModelParts();
    explicit ModelParts(ModelRef m);
    ~ModelParts();
    ModelParts(const ModelParts&);
    ModelParts(ModelParts&&) noexcept;
    ModelParts& operator=(const ModelParts&);
    ModelParts& operator=(ModelParts&&) noexcept;

    // --- Nodes. They carry what hangs on them in the file, and start where the file (or the
    // entity's Animator) has them.
    // Moves a node from there, in its own axes. Set it every frame for smooth motion.
    void move(std::string_view node, const Transform& change);
    // The node goes exactly where an entity is, drawn between steps like the entity. An entity
    // that no longer exists lets go of it. kNullEntity: back to the file.
    void follow(std::string_view node, Entity e);

    // --- Pieces.
    void hide(std::string_view piece) { look(piece).hidden = true; }
    void show(std::string_view piece) { look(piece).hidden = false; }
    // "scar_<piece>" and "wreck_<piece>" start hidden: what is left once a piece has gone.
    bool hidden(std::string_view piece) const;
    // Colour and strength of whatever glows on the piece in the file (Material::emissive), and
    // of the lights named after it ("eye_lamp.light"): those are as bright as in the file when
    // `power` is the strength the material has there, and follow it from there. 0 = off.
    void glow(std::string_view piece, const vec3& colour, float power);
    void clearGlow(std::string_view piece);
    void tint(std::string_view piece, const vec3& colour) { look(piece).tint = colour; } // multiplied

    // --- Slots. A node called "slot_barrel" takes another model in the slot "barrel", with its
    // origin (or its node "mount", if it has one) on that node. While something is fitted, the
    // model's own piece "barrel" is not drawn; hiding the piece "barrel" hides whatever is
    // there. A fitted model can have slots of its own, found by name like the others.
    // False if there is no such slot (or the model hasn't loaded yet).
    bool fit(std::string_view slot, ModelRef part);
    void empty(std::string_view slot); // back to the model's own piece
    ModelParts* fitted(std::string_view slot);
    const ModelParts* fitted(std::string_view slot) const;
    std::vector<std::string> slots() const; // of the model and everything fitted to it

    std::vector<std::string> pieces() const; // names, in the order of the file
    int step() const { return m_step; }      // DetailSteps, as last drawn

    // --- What World::render and the functions below use.
    struct Draw {
        const ModelPart* part = nullptr;
        mat4 at{1.0f};
        Material material;
        int skin = -1; // into Frame::skins, for a part that bends
    };
    struct Frame {
        std::vector<Draw> draws;
        std::vector<std::vector<mat4>> skins;
        std::vector<PointLight> lights;
    };
    struct View {
        vec3 camera{0.0f};
        float fovY = 1.0f;
        vec4 tint{1.0f};
    };
    // Everything to draw this frame, with the model's origin at `at`.
    void collect(const World& world, Entity root, const mat4& at, float alpha, const View& view, Frame& out);
    // Every node relative to the model's origin. `at` is where that is in the world.
    std::vector<mat4> pose(const World& world, Entity root, const mat4& at, float alpha) const;
    // World matrix of a node of the model or of something fitted to it (that comes first).
    // False if nothing has that node.
    bool nodeMatrix(const World& world, Entity root, const mat4& at, float alpha, std::string_view node, mat4& out) const;

private:
    friend struct ModelPartsBreak;
    struct Look {
        bool hidden = false, glows = false;
        vec3 colour{1.0f}, tint{1.0f};
        float power = 0.0f;
    };
    struct Joint { // what the game does to one node
        Transform change;
        Entity follows = kNullEntity;
    };
    struct Fitted;

    Look& look(std::string_view piece);
    Joint& joint(std::string_view node);
    void checkName(std::string_view name, bool node) const;
    const Look* findLook(std::string_view piece) const;
    void resolve() const;
    void collectAt(const World& world, Entity root, const mat4& at, float alpha, const View& view, int step, float lights,
                   u32& lightId, Frame& out);
    mat4 mountMatrix() const;

    std::map<std::string, Look, std::less<>> m_looks;
    std::map<std::string, Joint, std::less<>> m_joints;
    std::vector<Fitted> m_fitted;
    std::vector<std::string> m_only;  // a loose piece: draws just these
    std::vector<mat4> m_frozen;       // a loose piece: the pose it came off in
    int m_step = 0;

    // Per part of the model, rebuilt when the model changes.
    struct Piece {
        std::string name;
        float power = 0.0f;         // of its glowing material in the file
        std::vector<int> steps;     // the distance steps it has parts for, ascending
    };
    struct Resolved {
        const Model* model = nullptr;
        u32 revision = 0;
        size_t parts = 0;
        std::vector<Piece> pieces;
        std::vector<int> pieceOf;   // part -> pieces
        std::vector<PartName> names; // part
        std::vector<int> lightPiece; // light -> pieces, or -1
    };
    mutable Resolved m_resolved;
};

// A piece that has come off.
struct Loose {
    Entity entity = kNullEntity; // null: there was nothing (left) to take off
    vec3 size{0.0f};             // of the box around it; the entity is in the middle, in line with the box
    explicit operator bool() const { return entity != kNullEntity; }
};
// Takes pieces off a machine as one new entity, exactly where and as they are now, and hides
// them on the machine. The first piece gives the box. If the model has a piece "scar_<name>" it
// shows on the machine from then on. The new entity stays put until you move it (RigidBody),
// doesn't glow, and is yours to destroy. Things in slots are not taken along.
Loose breakOff(World& world, Entity machine, std::span<const std::string> pieces);
Loose breakOff(World& world, Entity machine, std::string_view piece);

// World transform of a node ("muzzle", "slot_sight") of an entity with ModelParts, or with only a
// ModelRenderer (the rest pose, or its Animator's); what is fitted comes first. alpha < 1:
// between the last two steps, as drawn. Without such a node, the entity's own matrix.
mat4 nodeWorldMatrix(const World& world, Entity e, std::string_view node, float alpha = 1.0f);

} // namespace sd
