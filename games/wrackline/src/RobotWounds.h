#pragma once
// What damage looks like on a robot: scorched and burnt surfaces, and the torn places where a part came
// off. All of it is worked out from what the robot is already hiding or has lost, so it is right for one
// that comes out of a save too. For the eye only.
#include "RobotModel.h"

namespace wl {

// Soot and chipped ceramic. scorch 0 .. 1, heat 0 .. 1: glowing edges of what burnt away. The seed is
// one number for a whole robot, so that the burnt patches run on from part to part.
void scorched(Material& m, float scorch, float heat, float seed, float tone);

// How far a dead robot is burnt and how hot it still is, `since` seconds after it died.
float burntBy(float since);
float heatAt(float since);

// A place where a part was, on the bone that is left.
struct Torn {
    Entity node = kNullEntity;
    vec3 at{0.0f}, out{0.0f, 1.0f, 0.0f}; // on that node, without its scale
    vec2 size{0.2f};                      // of the hole, metres, across `out`
    int part = -1;                        // the first one of the model that was there
    mat4 on(const World& world, float alpha) const; // out is +Y there; no scale
};
inline constexpr size_t kMostTorn = 10; // of one robot

// The torn places of a robot as it is now. `found`: those from the last time, in the same order, stay.
void findTorn(const World& world, const RobotModel& robot, std::vector<Torn>& found);
int hiddenParts(const RobotModel& robot);

// A ring of bent metal with a few ends of cable, one metre across, open to +Y.
MeshData tornMesh(u32 seed);
MeshData sootMesh(); // one metre square, facing +Y: the black round it

} // namespace wl
