#pragma once
// Built-in components. Gameplay code can attach any of its own structs too:
//   world.add<MyComponent>(entity, ...);
#include "core/Types.h"
#include "math/Transform.h"
#include "render/Mesh.h"
#include "render/Model.h"
#include "render/Renderer.h"
#include <entt/entity/entity.hpp>
#include <string>
#include <vector>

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

// A free-text label for gameplay lookups ("Player", "Enemy"): World::findAllByTag. The
// project's tag list (ProjectSettings::tags) is what the editor offers; any text works.
// Saved as the "Tag" component.
struct EntityTag {
    std::string value;
};

// The entity's layer: one of the project's eight named physics layers
// (ProjectSettings::layerNames, 0 = Default). A RigidBody left on the Default layer bit
// is put on this layer instead (PhysicsWorld). Saved as the "Layer" component.
struct EntityLayer {
    int index = 0;
    u32 bit() const { return index >= 0 && index < 32 ? 1u << index : 1u; }
};

// Makes this entity a child of another: its Transform is then relative to the
// parent's. Set it with World::setParent so cycles are refused. (Entity is
// entt::entity; this header can't include World.h, so the type is spelled out.)
struct Parent {
    entt::entity value = entt::null;
};

// Position among the entities that share a parent (or among the roots). Entities
// without one come after those that have one, in id order. Written by
// World::setSiblingIndex (the editor's hierarchy panel); saved with the scene.
struct SiblingIndex {
    int value = 0;
};

// One entity of a prefab instance that comes from the prefab file, and where it is in
// the file: `path` is its child-index path below the prefab's root ("0" = the root's
// first child, "1/0" = the first child of the second child; the root itself is "").
// Children of an instance that aren't parts were added to the instance.
struct PrefabPart {
    std::string path;
    entt::entity entity = entt::null;
};

// A value of an instance that differs from the prefab file. `target` is the part's
// path (see PrefabPart), `component` the reflected component name, `key` the key in the
// component's JSON (a field name, or a custom key such as "Rules"). `value` is that
// key's JSON text. An empty key covers the whole component: added to the instance
// (`value` is its JSON) or removed from it (`value` is "null"). Entity references are
// written as {"$part": "<path>"} (inside the instance) or {"$entity": <id>}.
struct PrefabOverride {
    std::string target;
    std::string component;
    std::string key;
    std::string value;
    bool operator==(const PrefabOverride&) const = default;
};

// Marks the root of a prefab instance: an entity subtree that was created from a
// prefab file (<name>.prefab.json, an entitiesToJson subtree; path relative to the
// assets folder). The editor uses it to refresh instances when the prefab changes
// (Apply / Revert / opening a scene) and keeps the instance's own changes in
// `overrides`. Games can ignore it.
struct PrefabInstance {
    std::string source;
    std::vector<PrefabPart> parts = {};         // the instance's entities from the file, the root ("") first
    std::vector<PrefabOverride> overrides = {}; // as of the last save / undo step
};

struct MeshRenderer {
    MeshRef mesh;
    Material material;
    bool visible = true;
};

// Painted storybook: paint flaking off this entity's meshes and model, and its children's
// (those without a PaintLayer of their own). Where the paint is gone the surface is what is
// under it, flat, smooth and too perfect, and the painterly post-process
// (PostProcess::painterly) leaves it crisp. Fakes give themselves away by raising `loss`.
struct PaintLayer {
    float loss = 0.0f;                    // 0 all painted .. 1 none left
    float flakeSize = 0.12f;              // metres across a typical flake
    float seed = 0.0f;                    // where the flakes fall
    vec3 underColor{0.91f, 0.89f, 0.85f}; // sRGB: what is under the paint
    float underRoughness = 0.22f;
    float underGrid = 0.5f;               // a fine, perfectly regular grid on the bare surface
    vec3 seamColor{0.72f, 0.45f, 0.20f};  // sRGB glow along the flake edges
    float seamGlow = 0.0f;                // HDR intensity of it (0 = none)
    // Copies the paint into a material that is about to be drawn.
    void apply(Material& m) const {
        m.paintLoss = loss;
        m.flakeSize = flakeSize;
        m.paintSeed = seed;
        m.underColor = underColor;
        m.underRoughness = underRoughness;
        m.underGrid = underGrid;
        m.seamColor = seamColor;
        m.seamGlow = seamGlow;
    }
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
    bool castShadows = true;   // eligible for a shadow map
    float volumetric = 1.0f;   // glow in volumetric fog (0 = none)
    float sourceRadius = 0.03f; // emitter size in metres (softer highlights)
    // Spot light when spotAngle > 0 (full cone angle, degrees): shines along the
    // entity's forward (-Z) direction, or along `direction` when it is set.
    float spotAngle = 0.0f;
    float spotSoftness = 0.25f;
    vec3 direction{0.0f}; // relative to the entity, like offset; zero = the entity's forward
};

// A local reflection probe: the scene captured into a cube map at the entity's position
// (plus captureOffset) by the editor's Bake Lighting (render/BakedLighting.h). Surfaces
// whose bounds centre is inside the box use it, box-projected onto the box's walls (so a
// room's reflections line up with the room), and fade to the camera probe over
// blendDistance at the box's edges. The box is centred on the entity, size * |scale|, and
// turned by the entity's rotation (influence, fade and box projection all work in the box's
// frame); captureOffset turns with it. Unbaked probes do nothing.
struct ReflectionProbe {
    vec3 size{8.0f, 4.0f, 8.0f};  // influence box (metres)
    float blendDistance = 1.0f;   // fade at the box's edges (metres)
    float intensity = 1.0f;
    vec3 captureOffset{0.0f};     // capture point relative to the entity (keep it inside the box)
    bool boxProjection = true;    // off: plain infinite-distance lookup (outdoors)
};

// A grid of light probes (irradiance, spherical harmonics) over a box, baked by the
// editor's Bake Lighting. Inside the box the baked light replaces the flat ambient light
// and the camera probe's bounce light, so corners and rooms get the light they really
// receive (sky through a window, a red wall's bounce). Any number per scene: each mesh reads
// the volumes its bounds touch, blended where they overlap by their blend distances.
struct LightProbeVolume {
    vec3 size{10.0f, 4.0f, 10.0f};  // box centred on the entity, size * |scale|, turned by its rotation (the grid too)
    int countX = 4, countY = 2, countZ = 4; // probes per axis (1..16)
    float intensity = 1.0f;
    float blendDistance = 1.0f;     // fade to the flat ambient at the box's edges (metres)
};

// The oriented box of a ReflectionProbe or LightProbeVolume (`size`) on an entity with this
// world matrix: centred on it, size * |scale|, turned by its rotation.
inline OrientedBox probeBox(const mat4& world, const vec3& size) {
    const Transform wt = Transform::fromMatrix(world);
    return {wt.position, glm::abs(size * wt.scale) * 0.5f, glm::normalize(wt.rotation)};
}
// Where a ReflectionProbe captures from: the entity's position plus captureOffset turned by its rotation.
inline vec3 probeCapturePoint(const mat4& world, const ReflectionProbe& probe) {
    const Transform wt = Transform::fromMatrix(world);
    return wt.position + glm::normalize(wt.rotation) * probe.captureOffset;
}

// Collision layers are bit flags; queries take a mask of the layers they care about.
inline constexpr u32 kLayerDefault = 1u << 0;
inline constexpr u32 kLayerWall = 1u << 1;
inline constexpr u32 kLayerInteractable = 1u << 2;
inline constexpr u32 kLayerTrigger = 1u << 3;
inline constexpr u32 kLayerAll = ~0u;

// Static collision shape for World::raycast / overlapSphere and the walking controller.
// Boxes are axis-aligned in world space: centre = entity position + offset, half
// extents = halfExtents * |entity scale|. The entity's rotation is ignored, so
// rotate the visual mesh only in 90 degree steps (and swap the extents yourself).
// Sphere radius is multiplied by the largest scale component.
struct Collider {
    enum class Shape { Box, Sphere };
    Shape shape = Shape::Box;
    vec3 halfExtents{0.5f}; // Box only (0.5 matches primitives::cube() at scale 1)
    float radius = 0.5f;    // Sphere only
    vec3 offset{0.0f};      // world-space offset from the entity position (not scaled or rotated)
    u32 layer = kLayerDefault;
    bool enabled = true;
    bool isTrigger = false; // triggers never block movement; queries skip them unless asked

    static Collider box(const vec3& halfExtents, u32 layer = kLayerDefault) {
        Collider c;
        c.shape = Shape::Box;
        c.halfExtents = halfExtents;
        c.layer = layer;
        return c;
    }
    static Collider sphere(float r, u32 layer = kLayerDefault) {
        Collider c;
        c.shape = Shape::Sphere;
        c.radius = r;
        c.layer = layer;
        return c;
    }
};

// More collision shapes on the same entity, for when one Collider isn't enough
// (e.g. a blocker box plus a larger interactable box). Queries treat each shape
// like a Collider on this entity; RayHit::layer tells which layer was hit.
struct ExtraColliders {
    std::vector<Collider> shapes;
};

// Tag: render this entity at its current transform instead of interpolating
// between fixed steps. Use it for objects moved every frame in Scene::update
// (held items, things attached to the camera) so they don't lag or smear.
struct NoInterpolation {};

// Tag for Static bodies: a promise that this entity's Transform, RigidBody and CollisionShape stay as they are for as long as it has the
// tag. Physics makes the body of a Fixed entity and then never looks at it again, so that the thousands of walls of a
// large level cost nothing in each step. Take the tag off to move or change one. Destroying it is fine at any time.
struct FixedInPlace {};

} // namespace sd
