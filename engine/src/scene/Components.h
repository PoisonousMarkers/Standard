#pragma once
// Built-in components. Gameplay code can attach any of its own structs too:
//   world.add<MyComponent>(entity, ...);
#include "math/Transform.h"
#include "render/Mesh.h"
#include "render/Model.h"
#include "render/Renderer.h"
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

struct MeshRenderer {
    MeshRef mesh;
    Material material;
    bool visible = true;
};

// Draws every part of a loaded model at the entity's transform.
struct ModelRenderer {
    ModelRef model;
    vec4 tint{1.0f};   // multiplied with each part's color (sRGB)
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
