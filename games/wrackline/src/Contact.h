#pragma once
// The real shapes of the figure, of what it wears and of the guns, taken from their model files, and how
// deep one is in another. So a new body or a new gun brings its own shape along: nothing here knows one.
#include "render/Model.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace wl {
using namespace sd;

// A model as something solid: how far every place about it is from its outer skin, and which bone that place goes with.
class Shape {
public:
    static constexpr int kNoBone = 255;
    // Parts whose names are in `without` are no part of it. `cell`: metres between the places that are kept.
    static std::shared_ptr<const Shape> of(const ModelData& model, float cell, const std::vector<std::string>& without = {});

    // Metres outside its skin, below zero inside, for a place in the space of the file at rest.
    float distance(const vec3& at) const;
    vec3 outward(const vec3& at) const; // the shortest way out
    int bone(const vec3& at) const;     // kNoBone far away from it

    struct Point {
        vec3 at{0.0f};
        int bone = 0;
    };
    std::vector<Point> skin;     // spread over the outer skin
    struct Clump { // of `few`: those from..to lie within this ball and go with this bone
        vec3 centre{0.0f};
        float radius = 0.0f;
        int bone = 0;
        size_t from = 0, to = 0;
    };
    std::vector<vec3> few;       // the same, fewer of them, for every frame
    std::vector<Clump> clumps;
    std::vector<AABB> about;     // of what goes with each bone; min above max where nothing does
    std::vector<mat4> unposed;   // from a bone at rest to the file's space, inverted: Joint::inverseBind
    std::vector<std::string> names; // of the bones
    std::vector<int> parents;
    AABB bounds;

private:
    size_t index(const ivec3& c) const { return static_cast<size_t>((c.z * m_size.y + c.y) * m_size.x + c.x); }
    vec3 m_low{0.0f};
    float m_cell = 0.01f;
    ivec3 m_size{0};
    std::vector<int16_t> m_distance; // tenths of a millimetre
    std::vector<uint8_t> m_bone;
};

// Every shape the player's figure needs.
struct FigureShapes {
    enum Wear { SmallPack, StandardPack, BigPack, Vest50, Vest75, QuietBoots, LookHelmet, LookArms, LookLegs, kWears };
    std::shared_ptr<const Shape> body, holster;
    std::array<std::shared_ptr<const Shape>, kWears> worn;
    std::vector<std::shared_ptr<const Shape>> guns; // by WeaponId
    // `read` gives a model of the folder models/stage-03, models/props or models/looks by its name, or nothing. Reads
    // several at a time. `looks`: what the suit has instead of its own helmet, arms and legs, by name; empty: nothing.
    static std::shared_ptr<const FigureShapes> load(const std::function<std::optional<ModelData>(const std::string&)>& read, const std::vector<std::string>& guns, const std::array<std::string, 3>& looks = {});
};

// The same with its bones somewhere in the world.
class Solid {
public:
    void set(std::shared_ptr<const Shape> shape);
    const Shape* shape() const { return m_shape.get(); }
    // A bone's own frame in the world. Bones that are never put are not there.
    void put(int bone, const mat4& world);
    void moveAll(const mat4& world); // of something stiff: from the file's space
    void leave(int bone);
    void rest(); // bones that were never put go with their parents
    vec3 world(const Shape::Point& p) const { return vec3(m_to[static_cast<size_t>(p.bone)] * vec4(p.at, 1.0f)); }
    const mat4& of(int bone) const { return m_to[static_cast<size_t>(bone)]; } // from the file's space at rest to the world
    const mat4& from(int bone) const { return m_from[static_cast<size_t>(bone)]; } // and back
    bool there(int bone) const { return m_there[static_cast<size_t>(bone)] != 0; }

    struct Touch {
        float distance = 1.0f; // metres to its skin; below zero: inside
        vec3 out{0.0f, 1.0f, 0.0f};
        int bone = Shape::kNoBone;
    };
    // Those of its bones that come within `radius` of a place, for many questions about it.
    // `counts`: only of these (by index, 1 for yes; empty: all).
    using Bones = std::vector<uint8_t>;
    void among(const vec3& at, float radius, const std::vector<uint8_t>& counts, Bones& found) const;
    // The nearest skin within `near`, of those bones, or of all.
    Touch touch(const vec3& at, float near, const Bones& bones) const;
    Touch touch(const vec3& at, const std::vector<mat4>& ways, float near, const Bones& bones) const; // `ways`: from the space of `at` to that of the file, by those bones
    Touch touch(const vec3& at, float near) const;
    float distance(const vec3& at, float near, const Bones& bones) const; // only how far, `near` at most
    bool close(const vec3& at, float near, const Bones& bones) const; // is there any skin so near

private:
    std::shared_ptr<const Shape> m_shape;
    std::vector<mat4> m_to, m_from; // between the file's space at rest and the world
    std::vector<vec4> m_ball; // round what goes with each bone, in the world
    std::vector<uint8_t> m_there;
    void placed(size_t bone);
};

// What something stiff must stay out of.
struct Obstacle {
    const Solid* solid = nullptr;
    std::vector<uint8_t> counts; // its bones that do; empty: all
    float room = 0.003f;         // metres that stay between them; below zero: it gives that much, as cloth does
};

// How something stiff gives way: metres and radians off the place it was meant for, seen from there.
// It is kept from one picture to the next, so that it stays on the side it went to, and goes back softly.
struct Yield {
    vec3 move{0.0f}, turn{0.0f};
    void ease(float quick, float dt) { move *= std::exp(-quick * dt), turn *= std::exp(-quick * dt); }
};
struct Willing {
    vec3 move{1.0f}, turn{1.0f}; // along and about its own axes: 1 easily .. 0 not at all
    float mostMove = 0.35f, mostTurn = 1.0f;
};
// An arm that holds it: a place on it that stays so near to a shoulder, and not nearer than an arm folds.
struct Reach {
    vec3 shoulder{0.0f}; // in the world
    vec3 at{0.0f};       // in the space of its frame
    float most = 1.0f, least = 0.0f; // metres
};
// Pushes `thing` (its bones are put as if nothing were in its way) out of what is in its way, and puts them where
// they end up. `about`: what it turns about, in its file's space at `frame`. Returns how deep it still is.
float yield(Solid& thing, const std::vector<uint8_t>& counts, const mat4& frame, const vec3& about, const std::vector<Obstacle>& obstacles, const Willing& willing, Yield& kept, int rounds = 5, const std::vector<Reach>& arms = {});
mat4 yielded(const mat4& frame, const vec3& about, const Yield& y); // where `frame` ends up

} // namespace wl
