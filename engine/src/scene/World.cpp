#include "scene/World.h"
#include "core/Profile.h"
#include "animation/Animator.h"
#include "fluid/FluidSystem.h"
#include "particles/Particles.h"
#include "render/Renderer.h"
#include "terrain/Terrain.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace sd {

namespace {
// Where an entity was first drawn, and whether it has moved since (World::render).
struct PaintRest {
    mat4 at{1.0f};
    bool moved = false;
};


vec3 colliderCenter(const Transform& t, const Collider& c) { return t.position + c.offset; }

AABB colliderBox(const Transform& t, const Collider& c) {
    return AABB::fromCenterHalf(colliderCenter(t, c), c.halfExtents * glm::abs(t.scale));
}

Sphere colliderSphere(const Transform& t, const Collider& c) {
    vec3 s = glm::abs(t.scale);
    return Sphere{colliderCenter(t, c), c.radius * std::max(s.x, std::max(s.y, s.z))};
}

// Slab test that also reports the face of entry. Starting inside gives t = 0.
bool rayBox(const Ray& ray, const AABB& box, float& tOut, vec3& normalOut) {
    float tmin = 0.0f;
    float tmax = std::numeric_limits<float>::max();
    int axis = -1;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < 1e-8f) {
            if (ray.origin[i] < box.min[i] || ray.origin[i] > box.max[i]) return false;
            continue;
        }
        float inv = 1.0f / ray.direction[i];
        float t1 = (box.min[i] - ray.origin[i]) * inv;
        float t2 = (box.max[i] - ray.origin[i]) * inv;
        if (t1 > t2) std::swap(t1, t2);
        if (t1 > tmin) {
            tmin = t1;
            axis = i;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    tOut = tmin;
    if (axis < 0) {
        normalOut = -ray.direction; // origin inside the box
    } else {
        normalOut = vec3(0.0f);
        normalOut[axis] = ray.direction[axis] > 0.0f ? -1.0f : 1.0f;
    }
    return true;
}

// Most of a scene stands still: nothing to blend then.
bool moved(const Transform& a, const Transform& b) {
    return a.position != b.position || a.rotation != b.rotation || a.scale != b.scale;
}

// Sibling order: SiblingIndex where set, then entities without one, ties by id.
void sortSiblings(const entt::registry& reg, std::vector<Entity>& list) {
    auto key = [&](Entity e) {
        const SiblingIndex* s = reg.try_get<SiblingIndex>(e);
        return std::pair<int, u32>(s ? s->value : std::numeric_limits<int>::max(), static_cast<u32>(entt::to_integral(e)));
    };
    std::sort(list.begin(), list.end(), [&](Entity a, Entity b) { return key(a) < key(b); });
}

} // namespace

Entity World::create(const std::string& name) { return create(Transform{}, name); }

Entity World::create(const Transform& transform, const std::string& name) {
    Entity e = m_registry.create();
    m_registry.emplace<Transform>(e, transform);
    m_registry.emplace<PreviousTransform>(e, PreviousTransform{transform});
    if (!name.empty()) m_registry.emplace<Name>(e, Name{name});
    return e;
}

void World::destroy(Entity e) {
    if (!valid(e) || pendingDestroy(e)) return;
    const size_t i = static_cast<size_t>(entt::to_entity(e));
    if (i >= m_pendingMarks.size()) m_pendingMarks.resize(std::max(i + 1, m_pendingMarks.size() * 2), kNullEntity);
    m_pendingMarks[i] = e;
    m_pendingDestroy.push_back(e);
}

void World::destroyImmediate(Entity e) {
    if (valid(e)) m_registry.destroy(e);
}

void World::flushDestroyed() {
    // By index: an on_destroy hook may call destroy(), which grows the list.
    for (size_t i = 0; i < m_pendingDestroy.size(); ++i) {
        const Entity e = m_pendingDestroy[i];
        if (m_registry.valid(e)) m_registry.destroy(e);
        m_pendingMarks[static_cast<size_t>(entt::to_entity(e))] = kNullEntity;
    }
    m_pendingDestroy.clear();
}

void World::clear() {
    m_registry.clear();
    m_pendingDestroy.clear();
    m_pendingMarks.clear();
}

size_t World::size() const {
    size_t n = 0;
    for (auto e : m_registry.view<Transform>()) {
        (void)e;
        ++n;
    }
    return n;
}

Entity World::findByName(const std::string& name) {
    for (auto [e, n] : m_registry.view<Name>().each()) {
        if (n.value == name) return e;
    }
    return kNullEntity;
}

std::vector<Entity> World::findAllByTag(const std::string& tag) {
    std::vector<Entity> out;
    for (auto [e, t] : m_registry.view<EntityTag>().each())
        if (t.value == tag && !pendingDestroy(e)) out.push_back(e);
    return out;
}

Entity World::parent(Entity e) const {
    if (const auto* p = m_registry.try_get<Parent>(e)) {
        if (m_registry.valid(p->value)) return p->value;
    }
    return kNullEntity;
}

bool World::isAncestor(Entity ancestor, Entity e) const {
    // Bounded walk, so a corrupt file with a cycle can't hang us.
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        e = parent(e);
        if (e == ancestor) return true;
    }
    return false;
}

bool World::setParent(Entity child, Entity newParent, bool keepWorldTransform) {
    if (!valid(child)) return false;
    if (newParent != kNullEntity && (!valid(newParent) || newParent == child || isAncestor(child, newParent))) return false;
    if (keepWorldTransform && m_registry.all_of<Transform>(child)) {
        mat4 world = worldMatrix(child);
        mat4 parentWorld = newParent != kNullEntity ? worldMatrix(newParent) : mat4(1.0f);
        Transform local = Transform::fromMatrix(glm::inverse(parentWorld) * world);
        setTransformImmediate(child, local);
    }
    if (newParent == kNullEntity) m_registry.remove<Parent>(child);
    else m_registry.emplace_or_replace<Parent>(child, Parent{newParent});
    return true;
}

std::vector<Entity> World::children(Entity e) {
    std::vector<Entity> out;
    for (auto [c, p] : m_registry.view<Parent>().each()) {
        if (p.value == e) out.push_back(c);
    }
    sortSiblings(m_registry, out);
    return out;
}

std::vector<Entity> World::roots() {
    std::vector<Entity> out;
    for (Entity e : m_registry.view<Transform>())
        if (parent(e) == kNullEntity) out.push_back(e);
    sortSiblings(m_registry, out);
    return out;
}

int World::siblingIndex(Entity e) {
    if (!valid(e)) return -1;
    Entity p = parent(e);
    std::vector<Entity> siblings = p != kNullEntity ? children(p) : roots();
    auto it = std::find(siblings.begin(), siblings.end(), e);
    return it == siblings.end() ? -1 : static_cast<int>(it - siblings.begin());
}

void World::setSiblingIndex(Entity e, int index) {
    if (!valid(e)) return;
    Entity p = parent(e);
    std::vector<Entity> siblings = p != kNullEntity ? children(p) : roots();
    siblings.erase(std::remove(siblings.begin(), siblings.end(), e), siblings.end());
    index = std::clamp(index, 0, static_cast<int>(siblings.size()));
    siblings.insert(siblings.begin() + index, e);
    for (size_t i = 0; i < siblings.size(); ++i)
        m_registry.emplace_or_replace<SiblingIndex>(siblings[i], SiblingIndex{static_cast<int>(i)});
}

mat4 World::worldMatrix(Entity e) const {
    mat4 m(1.0f);
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        if (const auto* t = m_registry.try_get<Transform>(e)) m = affineMul(t->matrix(), m);
        e = parent(e);
    }
    return m;
}

void World::destroyWithChildren(Entity e) { destroyWithChildren(std::span<const Entity>(&e, 1)); }

void World::destroyWithChildren(std::span<const Entity> entities) {
    // Finding one entity's children goes through every Parent in the world. That is the
    // cheapest way for a prop with a few parts; past that, one pass lists everyone's.
    constexpr int kScans = 8;
    int scans = 0;
    std::vector<Entity> firstChild, nextSibling; // by entity index; empty until needed
    auto takeChildren = [&](Entity e) {
        if (firstChild.empty() && scans++ < kScans) return children(e);
        if (firstChild.empty()) {
            size_t count = entt::to_entity(e) + size_t{1};
            for (auto [c, p] : m_registry.view<Parent>().each())
                if (valid(p.value)) count = std::max({count, entt::to_entity(c) + size_t{1}, entt::to_entity(p.value) + size_t{1}});
            firstChild.assign(count, kNullEntity);
            nextSibling.assign(count, kNullEntity);
            for (auto [c, p] : m_registry.view<Parent>().each()) {
                if (!valid(p.value)) continue;
                nextSibling[entt::to_entity(c)] = firstChild[entt::to_entity(p.value)];
                firstChild[entt::to_entity(p.value)] = c;
            }
        }
        std::vector<Entity> out;
        if (entt::to_entity(e) >= firstChild.size()) return out; // no parent of anything
        for (Entity c = std::exchange(firstChild[entt::to_entity(e)], kNullEntity); c != kNullEntity; c = nextSibling[entt::to_entity(c)])
            out.push_back(c);
        sortSiblings(m_registry, out);
        return out;
    };
    // Depth first, children before their parent. An explicit stack, and lists that can be taken
    // only once, keep a deep hierarchy or a cycle in a corrupt file from overflowing the call stack.
    struct Level {
        Entity entity;
        std::vector<Entity> children;
        size_t next = 0;
    };
    std::vector<Level> stack;
    for (Entity root : entities) {
        if (!valid(root)) continue;
        stack.push_back({root, takeChildren(root), 0});
        while (!stack.empty()) {
            Level& top = stack.back();
            if (top.next < top.children.size()) {
                const Entity child = top.children[top.next++];
                stack.push_back({child, takeChildren(child), 0}); // invalidates top
            } else {
                destroy(top.entity);
                stack.pop_back();
            }
        }
    }
}

void World::snapshotTransforms() {
    for (auto [e, t, prev] : m_registry.view<Transform, PreviousTransform>().each()) {
        prev.value = t;
    }
}

void World::setTransformImmediate(Entity e, const Transform& t) {
    m_registry.get<Transform>(e) = t;
    if (auto* prev = m_registry.try_get<PreviousTransform>(e)) prev->value = t;
}

namespace {
// On its parent; nothing for an entity without a Transform.
std::optional<mat4> localMatrix(const entt::registry& registry, Entity e, float alpha) {
    const auto* t = registry.try_get<Transform>(e);
    if (!t) return {};
    const auto* prev = alpha < 0.0f || registry.all_of<NoInterpolation>(e) ? nullptr : registry.try_get<PreviousTransform>(e);
    return (prev && moved(prev->value, *t) ? Transform::lerp(prev->value, *t, alpha) : *t).matrix();
}
} // namespace

mat4 World::interpolatedWorldMatrix(Entity e, float alpha) const {
    mat4 m(1.0f);
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        if (const auto local = localMatrix(m_registry, e, std::max(alpha, 0.0f))) m = affineMul(*local, m);
        e = parent(e);
    }
    return m;
}

void WorldMatrices::begin(const World& world, float alpha) {
    m_world = &world;
    m_alpha = alpha;
    if (++m_round == 0) m_slots.clear(), m_round = 1;
    const auto* transforms = world.registry().storage<Transform>();
    if (transforms && m_slots.size() < transforms->size()) m_slots.resize(transforms->size() + transforms->size() / 2);
}

const mat4& WorldMatrices::world(Entity e, int depth) {
    if (e == kNullEntity || depth >= 1024) return m_none;
    const size_t index = entt::to_entity(e);
    // Growing would move what the callers further up hold on to; they take it again below.
    if (index >= m_slots.size()) m_slots.resize(index + index / 2 + 64);
    if (m_slots[index].round == m_round) return m_slots[index].at;
    const Entity up = m_world->parent(e);
    mat4 m = up == kNullEntity ? mat4(1.0f) : world(up, depth + 1);
    if (const auto local = localMatrix(m_world->registry(), e, m_alpha)) m = up == kNullEntity ? *local : affineMul(m, *local);
    Slot& slot = m_slots[index];
    slot = {m, m_round};
    return slot.at;
}

void World::render(Renderer& renderer, float alpha) {
    SD_PROFILE_SCOPE("World::render");
    // Interpolate each local transform, then apply the parent chain.
    static thread_local WorldMatrices at;
    at.begin(*this, alpha);
    for (auto [e, t, light] : m_registry.view<Transform, PointLightComponent>().each()) {
        if (!light.enabled || pendingDestroy(e)) continue;
        // The offset is rotated but not scaled by the entity, as before hierarchies.
        Transform wt = Transform::fromMatrix(at(e));
        PointLight pl;
        pl.position = wt.position + wt.rotation * light.offset;
        pl.color = light.color;
        pl.intensity = light.intensity;
        pl.radius = light.radius;
        pl.castShadows = light.castShadows;
        pl.volumetric = light.volumetric;
        pl.sourceRadius = light.sourceRadius;
        pl.direction = wt.rotation * (glm::dot(light.direction, light.direction) > 1e-12f ? glm::normalize(light.direction)
                                                                                          : math::kForward);
        pl.spotAngle = light.spotAngle;
        pl.spotSoftness = light.spotSoftness;
        pl.id = static_cast<u32>(entt::to_integral(e)) + 1u;
        renderer.addPointLight(pl);
    }

    // Local reflection probes and light probe volumes: oriented boxes centred on the entity,
    // scaled and rotated with it. The renderer uses them where it has baked data for them.
    for (auto [e, t, probe] : m_registry.view<Transform, ReflectionProbe>().each()) {
        if (pendingDestroy(e)) continue;
        LocalReflectionProbe lp;
        lp.key = static_cast<u32>(entt::to_integral(e));
        lp.box = probeBox(at(e), probe.size);
        lp.blendDistance = probe.blendDistance;
        lp.intensity = probe.intensity;
        lp.boxProjection = probe.boxProjection;
        renderer.addReflectionProbe(lp);
    }
    for (auto [e, t, volume] : m_registry.view<Transform, LightProbeVolume>().each()) {
        if (pendingDestroy(e)) continue;
        renderer.addLightProbeVolume({static_cast<u32>(entt::to_integral(e)), volume.intensity, volume.blendDistance});
    }

    // Paint flaking (PaintLayer) comes from the entity or its nearest ancestor that has one.
    const bool anyPaint = !m_registry.view<PaintLayer>().empty();
    auto paintOf = [&](Entity e) -> const PaintLayer* {
        if (!anyPaint) return nullptr;
        for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
            if (const auto* p = m_registry.try_get<PaintLayer>(e)) return p;
            e = parent(e);
        }
        return nullptr;
    };

    // Brush strokes are laid out on the world, but on the mesh itself for whatever has moved
    // since it was first drawn (and from then on, so its paint doesn't jump when it stops).
    // Water lies in pools on what stands still, and the tide wets it, but not what has walked in since.
    const bool painted = renderer.painterly(), wet = renderer.soaks();
    auto carriesPaint = [&](Entity e, const mat4& now) {
        if (!painted && !wet) return false;
        PaintRest& rest = m_registry.get_or_emplace<PaintRest>(e, now, false);
        for (int c = 0; c < 4 && !rest.moved; ++c) rest.moved = glm::any(glm::greaterThan(glm::abs(now[c] - rest.at[c]), vec4(1e-3f)));
        return rest.moved;
    };

    for (auto [e, t, mr] : m_registry.view<Transform, MeshRenderer>().each()) {
        if (!mr.visible || !mr.mesh || pendingDestroy(e)) continue;
        const mat4 world = at(e);
        const PaintLayer* paint = paintOf(e);
        if (paint && paint->loss <= 0.0f) paint = nullptr;
        const bool moves = carriesPaint(e, world);
        if (paint || moves) {
            Material m = mr.material;
            if (paint) paint->apply(m);
            m.paintMoves = moves;
            renderer.drawMesh(*mr.mesh, world, m);
            continue;
        }
        renderer.drawMesh(*mr.mesh, world, mr.material);
    }

    for (auto [e, t, mr] : m_registry.view<Transform, ModelRenderer>().each()) {
        if (!mr.visible || !mr.model || pendingDestroy(e)) continue;
        const mat4 world = at(e);
        // Skinned parts take the pose of the entity's Animator, or the rest pose without one
        // (also until its first update, or if it plays another model).
        std::span<const mat4> skin;
        if (mr.model->skinned()) {
            skin = mr.model->restSkinMatrices;
            const Animator* animator = m_registry.try_get<Animator>(e);
            if (animator && animator->model == mr.model && animator->skinMatrices().size() == skin.size())
                skin = animator->skinMatrices();
        }
        const PaintLayer* paint = paintOf(e);
        if (paint && paint->loss <= 0.0f) paint = nullptr;
        const bool moves = carriesPaint(e, world);
        for (const ModelPart& part : mr.model->parts) {
            Material m = part.material;
            m.color *= mr.tint;
            if (paint) paint->apply(m);
            m.paintMoves = moves;
            if (part.mesh->skinned()) renderer.drawSkinnedMesh(*part.mesh, world * part.transform, m, skin);
            else renderer.drawMesh(*part.mesh, world * part.transform, m);
        }
    }

    for (auto [e, t, terrain] : m_registry.view<Transform, Terrain>().each()) {
        if (!terrain.visible || pendingDestroy(e)) continue;
        terrain.ensureData();
        renderer.drawTerrain(terrain, vec3(worldMatrix(e)[3]));
    }

    drawParticles(*this, renderer, alpha);

    // Liquids: the scene's FluidSystem registers itself with the world it simulates.
    if (FluidSystem* const* fluids = m_registry.ctx().find<FluidSystem*>(); fluids && *fluids) (*fluids)->render(renderer, alpha);
}

void World::setActive(Entity e, bool active) {
    if (!valid(e)) return;
    if (auto* mr = m_registry.try_get<MeshRenderer>(e)) mr->visible = active;
    if (auto* model = m_registry.try_get<ModelRenderer>(e)) model->visible = active;
    if (auto* light = m_registry.try_get<PointLightComponent>(e)) light->enabled = active;
    if (auto* col = m_registry.try_get<Collider>(e)) col->enabled = active;
    if (auto* extra = m_registry.try_get<ExtraColliders>(e))
        for (Collider& c : extra->shapes) c.enabled = active;
}

RayHit World::raycast(const Ray& ray, float maxDistance, u32 layerMask, Entity ignore, bool includeTriggers) const {
    SD_PROFILE_SCOPE("Raycast");
    RayHit best;
    float bestDistance = maxDistance;
    forEachCollider([&](Entity e, const Collider& c) {
        if (!c.enabled || (c.layer & layerMask) == 0 || e == ignore) return;
        if (c.isTrigger && !includeTriggers) return;
        if (pendingDestroy(e)) return;
        const Transform t = colliderTransform(e, m_registry.get<Transform>(e));

        float distance = 0.0f;
        vec3 normal{0.0f};
        if (c.shape == Collider::Shape::Box) {
            if (!rayBox(ray, colliderBox(t, c), distance, normal)) return;
        } else {
            Sphere s = colliderSphere(t, c);
            auto hit = geom::raycast(ray, s);
            if (!hit) return;
            distance = *hit;
            normal = distance > 0.0f ? (ray.origin + ray.direction * distance - s.center) / s.radius : -ray.direction;
        }
        if (distance > bestDistance || (best && distance >= bestDistance)) return;
        bestDistance = distance;
        best.entity = e;
        best.distance = distance;
        best.point = ray.origin + ray.direction * distance;
        best.normal = normal;
        best.layer = c.layer;
    });
    return best;
}

std::vector<Entity> World::overlapSphere(const Sphere& s, u32 layerMask, bool includeTriggers) const {
    SD_PROFILE_SCOPE("Overlap sphere");
    std::vector<Entity> result;
    forEachCollider([&](Entity e, const Collider& c) {
        if (!c.enabled || (c.layer & layerMask) == 0) return;
        if (c.isTrigger && !includeTriggers) return;
        if (pendingDestroy(e)) return;
        const Transform t = colliderTransform(e, m_registry.get<Transform>(e));
        bool hit = c.shape == Collider::Shape::Box ? geom::overlaps(s, colliderBox(t, c))
                                                   : geom::overlaps(s, colliderSphere(t, c));
        // An entity with several overlapping shapes is listed once.
        if (hit && (result.empty() || result.back() != e) &&
            std::find(result.begin(), result.end(), e) == result.end())
            result.push_back(e);
    });
    return result;
}

Transform World::colliderTransform(Entity e, const Transform& local) const {
    // Children of other entities collide where they are in the world.
    return parent(e) == kNullEntity ? local : Transform::fromMatrix(worldMatrix(e));
}

AABB World::colliderBounds(Entity e) const {
    if (!valid(e)) return {};
    const Collider* c = m_registry.try_get<Collider>(e);
    if (!c) return {};
    return colliderBounds(e, *c);
}

AABB World::colliderBounds(Entity e, const Collider& c) const {
    if (!valid(e)) return {};
    const Transform t = colliderTransform(e, m_registry.get<Transform>(e));
    if (c.shape == Collider::Shape::Box) return colliderBox(t, c);
    Sphere s = colliderSphere(t, c);
    return AABB::fromCenterHalf(s.center, vec3(s.radius));
}

} // namespace sd
