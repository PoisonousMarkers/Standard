#pragma once
// Procedural PBR materials and bevelled meshes for the reading room (ReadingRoomScene.cpp).
#include <Standard.h>
#include <vector>

namespace sd::sandbox::room {

struct MaterialImages {
    Image albedo, normal, mr; // sRGB colour, tangent-space normal, glTF occlusion/roughness/metal
};

// Each tiles. The comment gives the size in metres that one copy is meant to cover.
MaterialImages herringboneOak(int size);  // 2.16: lacquered oak, 9 x 54 cm blocks
MaterialImages walnut(int size);          // 1.2: straight grain along V
MaterialImages marble(int size);          // 2.0: white with grey veins, polished
MaterialImages plaster(int size);         // 2.0: painted wall, faint roller marks
MaterialImages wool(int size);            // 0.25: herringbone weave (tint with Material::color)
MaterialImages leather(int size);         // 0.4: pebbled hide (tint with Material::color)
MaterialImages grass(int size);           // 3.0

// Box with rounded edges, centred; UVs in metres / tile, V along the `grain` axis (0 x, 1 y, 2 z).
MeshData bevelBox(vec3 size, float bevel, float tile = 1.0f, int grain = 1);
// A soft upholstered block: the faces bulge by `puff` metres.
MeshData cushion(vec3 size, float bevel, float puff, float tile);
// Turned shape: (radius, height) points from bottom to top, smooth except at sharp corners.
MeshData lathe(const std::vector<vec2>& profile, int segments = 48);
// A profile of (distance from the wall, height) points, listed top to bottom, swept from a to b. `out` points away from the wall.
MeshData moulding(const std::vector<vec2>& profile, vec3 a, vec3 b, vec3 out);

// A crown of leaves filling an ellipsoid.
MeshData foliage(vec3 radius, int leaves, float leafSize, int seed);

} // namespace sd::sandbox::room
