#pragma once
// What the robots leave on the ground: the tracks of their tyres, and the scorched place under a wreck.
// Flat strips that bend with the ground, laid a finger's breadth over it. A strip is one mesh for every
// robot of a kind; each of its rows is a bone, so it takes any shape without a new mesh.
// For the eye only.
#include <Standard.h>
#include <array>
#include <functional>
#include <vector>

namespace wl {
using namespace sd;

// One axle on the ground: where its two tyres touch.
struct Axle {
    vec3 left{0.0f}, right{0.0f};
    vec3 up{0.0f, 1.0f, 0.0f};
    float gauge = 1.0f, tyre = 0.14f; // metres: between the middles of the tyres, and across one
};

class RobotTraces {
public:
    static constexpr size_t kMostStrips = 72, kMostScorches = 10;
    static constexpr int kRows = 25; // across one strip, a tyre's breadth apart
    static constexpr float kTrackStays = 16.0f, kTrackFades = 10.0f, kScorchStays = 60.0f, kScorchFades = 15.0f; // s

    void build(Renderer& r); // without it nothing is drawn, everything else works
    // Its trailing axle, once a frame while it drives. Jumps of more than 3 m start a new track.
    void rolls(int robot, const Axle& axle);
    void lifts(int robot); // off the ground, in the water, dead: the next track starts afresh
    // `height`: of the ground there, for a scorch that bends with it.
    void scorch(int robot, const vec3& at, float radius, float turn, const std::function<float(const vec3&)>& height);
    void update(float dt);
    void draw(Renderer& r) const;
    void clear();

    size_t strips() const { return m_strips.size(); }
    size_t scorches() const { return m_scorches.size(); }
    float trackLength() const; // m, of all that can be seen

    static MeshData stripMesh(float gauge, float tyre);
    static MeshData scorchMesh(); // 5 by 5 bones

private:
    static constexpr int kGrid = 5;
    struct Strip {
        int robot = 0;
        float gauge = 1.0f, tyre = 0.14f;
        std::array<mat4, kRows> rows{};
        int used = 0;
        float age = 0.0f, shown = 1.0f; // since its last row; shown goes down when there are too many
        bool open = true;               // still growing
        vec3 middle{0.0f};
    };
    struct Scorch {
        int robot = 0;
        std::array<mat4, kGrid * kGrid> bones{};
        vec3 middle{0.0f};
        float age = 0.0f;
    };
    struct Look {
        float gauge, tyre;
        MeshRef mesh;
    };
    Strip& fresh(int robot, const Axle& axle);
    const MeshRef& meshFor(Renderer& r, float gauge, float tyre) const;

    mutable std::vector<Look> m_looks; // one for each size of tyre
    MeshRef m_scorchMesh;
    Material m_track, m_burn;
    std::vector<Strip> m_strips; // the oldest first
    std::vector<Scorch> m_scorches;
    struct Last { int robot; Axle axle; };
    std::vector<Last> m_last;
};

} // namespace wl
