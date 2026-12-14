#pragma once
// Built-in components. Gameplay code can attach any of its own structs too:
//   world.add<MyComponent>(entity, ...);
#include "math/Transform.h"
#include "render/Mesh.h"
#include "render/Renderer.h"
#include <entt/entity/entity.hpp>
#include <string>

namespace sd {

// Transform is defined in math/Transform.h and used directly as a component.

// The transform from the previous fixed step, for smooth rendering between steps.
// World::snapshotTransforms() fills it; you don't touch it yourself.
struct PreviousTransform {
    Transform value;
};

struct Name {
    std::string value;
};

// Makes this entity a child of another: its Transform is then relative to the
// parent's. Set it with World::setParent so cycles are refused. (Entity is
// entt::entity; this header can't include World.h, so the type is spelled out.)
struct Parent {
    entt::entity value = entt::null;
};

struct MeshRenderer {
    MeshRef mesh;
    Material material;
    bool visible = true;
};

struct PointLightComponent {
    vec3 color{1.0f};
    float intensity = 1.0f;
    float radius = 10.0f;
    vec3 offset{0.0f}; // relative to the entity position
    bool enabled = true;
};

} // namespace sd
