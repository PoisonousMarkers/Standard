#include "Distractions.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kWood = color::hex(0x7a5d38), kDarkWood = color::hex(0x4e3a22), kPost = color::hex(0x6b7074), kCable = color::hex(0x23272a), kAmber = color::hex(0xe0902a);
const vec3 kTins[] = {color::hex(0xb9b6ab), color::hex(0xb8452f), color::hex(0x6f8587)};
const vec3 kCrate{0.8f, 1.5f, 0.8f};
constexpr float kFalls = 2.4f; // radians a second it starts with: enough to go over its edge
constexpr int kTinsIn = 5;
constexpr float kPostHeight = 2.2f, kPostFrom = 0.8f, kThick = 0.08f; // posts: from the middle
constexpr float kHangsAt = 1.95f, kSag = 0.3f, kCableFrom = 0.74f;    // the cable's ends, and its middle
constexpr int kSegments = 6;
} // namespace

void Distractions::build(World& world, PhysicsWorld& physics, const Art& art, const std::vector<Spot>& spots) {
    m_world = &world;
    m_physics = &physics;
    for (const Thing& t : m_things)
        for (const Piece& p : t.pieces) world.destroyWithChildren(p.entity);
    m_things.clear();
    for (const Spot& spot : spots) {
        Thing& t = m_things.emplace_back();
        t.spot = spot;
        if (spot.kind == BreakKind::Crate) buildCrate(t, art);
        else buildCable(t, art);
        for (const Piece& p : t.pieces) stand(p);
    }
}

// `at` as seen from the thing: -Z is its yaw. slope: turned about its own Z.
void Distractions::add(Thing& t, const Art& art, Piece::Kind kind, const vec3& at, const vec3& size, const vec3& colour, float slope, bool drawn) {
    const quat turn = glm::angleAxis(t.spot.yaw, math::kUp);
    Piece p;
    p.kind = kind;
    p.rest = Transform{t.spot.at + turn * at, turn * glm::angleAxis(slope, vec3(0, 0, 1)), size};
    p.entity = m_world->create(p.rest, t.spot.kind == BreakKind::Crate ? "Crate" : "Cable");
    if (art.cube && drawn) {
        Material m;
        m.color = vec4(colour, 1.0f);
        m.roughness = 0.8f;
        m_world->add<MeshRenderer>(p.entity, art.cube, m);
    }
    t.pieces.push_back(p);
}

void Distractions::addTo(const Piece& on, const Art& art, const vec3& at, const vec3& size, const vec3& colour, float glow) {
    if (!art.cube) return;
    const Entity e = m_world->create(Transform{at / on.rest.scale, quat(1, 0, 0, 0), size / on.rest.scale});
    m_world->setParent(e, on.entity, false);
    Material m;
    m.color = vec4(colour, 1.0f);
    m.roughness = 0.8f;
    m.emissive = colour;
    m.emissiveIntensity = glow;
    m_world->add<MeshRenderer>(e, art.cube, m);
}

// Upright, open once its lid is off, with tins in it.
void Distractions::buildCrate(Thing& t, const Art& art) {
    const vec3 half = 0.5f * kCrate;
    constexpr float kBoard = 0.03f;
    add(t, art, Piece::Solid, {0, half.y, 0}, kCrate, kWood, 0.0f, false);
    const Piece body = t.pieces.back();
    addTo(body, art, {0, -half.y + 0.5f * kBoard, 0}, {kCrate.x - 0.02f, kBoard, kCrate.z - 0.02f}, kDarkWood);
    for (const float side : {-1.0f, 1.0f}) {
        addTo(body, art, {(half.x - 0.5f * kBoard - 0.01f) * side, 0, 0}, {kBoard, kCrate.y - 0.02f, kCrate.z - 0.02f}, kWood);
        addTo(body, art, {0, 0, (half.z - 0.5f * kBoard - 0.01f) * side}, {kCrate.x - 0.02f, kCrate.y - 0.02f, kBoard}, kWood);
        // Battens round it, and an amber one to see it by.
        for (const float y : {-0.62f, 0.0f, 0.62f}) {
            const vec3 colour = y == 0.0f ? kAmber : kDarkWood;
            addTo(body, art, {(half.x - 0.005f) * side, y, 0}, {0.015f, 0.10f, kCrate.z}, colour, y == 0.0f ? 0.3f : 0.0f);
            addTo(body, art, {0, y, (half.z - 0.005f) * side}, {kCrate.x, 0.10f, 0.015f}, colour, y == 0.0f ? 0.3f : 0.0f);
        }
    }
    add(t, art, Piece::Lid, {0, kCrate.y + 0.015f, 0}, {kCrate.x + 0.04f, 0.03f, kCrate.z + 0.04f}, kDarkWood);
    for (int i = 0; i < kTinsIn; ++i) { // above it, where they come out
        const float x = -0.26f + 0.13f * static_cast<float>(i), size = 0.15f + 0.03f * static_cast<float>(i % 3);
        add(t, art, Piece::Inside, {x, kCrate.y + 0.2f + 0.22f * static_cast<float>(i % 2), i % 2 ? 0.12f : -0.12f}, {size * 0.8f, size, size * 0.8f}, kTins[i % 3]);
    }
}

// Two posts and a bundle that hangs through between them, with an amber clip on every other piece.
void Distractions::buildCable(Thing& t, const Art& art) {
    for (const float side : {-1.0f, 1.0f}) add(t, art, Piece::Post, {kPostFrom * side, 0.5f * kPostHeight, 0}, {0.08f, kPostHeight, 0.08f}, kPost);
    const auto point = [](int i) {
        const float u = 2.0f * static_cast<float>(i) / static_cast<float>(kSegments) - 1.0f;
        return vec3(kCableFrom * u, kHangsAt - kSag * (1.0f - u * u), 0.0f);
    };
    for (int i = 0; i < kSegments; ++i) {
        const vec3 a = point(i), b = point(i + 1);
        add(t, art, Piece::Solid, 0.5f * (a + b), {glm::length(b - a) + 0.02f, kThick, kThick}, kCable, std::atan2(b.y - a.y, b.x - a.x));
        if (i % 2) addTo(t.pieces.back(), art, vec3(0.0f), {0.05f, kThick + 0.02f, kThick + 0.02f}, kAmber, 0.6f);
    }
}

void Distractions::stand(const Piece& p) {
    m_world->remove<PhysicsJoint>(p.entity);
    m_world->remove<RigidBody>(p.entity);
    m_world->remove<CollisionShape>(p.entity);
    m_world->setTransformImmediate(p.entity, p.rest);
    if (auto* mr = m_world->tryGet<MeshRenderer>(p.entity)) mr->visible = p.kind != Piece::Inside;
    if (p.kind == Piece::Lid || p.kind == Piece::Inside) return;
    m_world->add<RigidBody>(p.entity, RigidBody::fixed(kLayerWorld));
    m_world->add<CollisionShape>(p.entity, CollisionShape::box(vec3(0.5f)));
}

// Falls, and is in nobody's way from now on: not yours, not a bullet's, not an eye's.
void Distractions::loosen(const Piece& p, float weight, u32 meets) {
    m_world->remove<RigidBody>(p.entity);
    m_world->remove<CollisionShape>(p.entity);
    RigidBody rb = RigidBody::dynamic(weight);
    rb.layer = kLayerDebris;
    rb.collidesWith = meets;
    rb.friction = 0.8f;
    rb.restitution = 0.05f;
    rb.angularDamping = 0.4f;
    m_world->add<RigidBody>(p.entity, rb);
    m_world->add<CollisionShape>(p.entity, CollisionShape::box(vec3(0.5f)));
    if (auto* mr = m_world->tryGet<MeshRenderer>(p.entity)) mr->visible = true;
}

std::vector<bool> Distractions::broken() const {
    std::vector<bool> b;
    for (const Thing& t : m_things) b.push_back(t.broken);
    return b;
}

void Distractions::breakAgain(const std::vector<bool>& broken) {
    reset();
    for (size_t i = 0; i < m_things.size() && i < broken.size(); ++i)
        if (broken[i]) breaks(m_things[i], vec3(0.0f));
}

void Distractions::reset() {
    for (Thing& t : m_things) {
        if (!t.broken) continue;
        t.broken = false;
        for (const Piece& p : t.pieces)
            if (p.kind != Piece::Post) stand(p);
    }
}

Distractions::Broken Distractions::breaks(Thing& t, const vec3& push) {
    t.broken = true;
    const vec3 ahead = yawForward(t.spot.yaw);
    if (t.spot.kind == BreakKind::Crate) {
        // Over the edge it stands on, always the same way: there is room for it there.
        const vec3 spin = glm::cross(math::kUp, ahead) * kFalls, edge = t.spot.at + ahead * (0.5f * kCrate.z);
        for (const Piece& p : t.pieces) loosen(p, p.kind == Piece::Solid ? 30.0f : 1.5f, kLayerWorld | kLayerDebris);
        m_physics->sync();
        float side = -0.8f;
        for (const Piece& p : t.pieces) {
            vec3 v = glm::cross(spin, p.rest.position - edge);
            if (p.kind == Piece::Lid) v += ahead * 0.8f + vec3(0, 0.6f, 0);
            if (p.kind == Piece::Inside) {
                v += ahead * 0.5f + yawRight(t.spot.yaw) * side;
                side += 0.4f;
            }
            m_physics->setLinearVelocity(p.entity, v);
            m_physics->setAngularVelocity(p.entity, spin);
        }
    } else {
        // Each half is a chain that hangs from its post; it touches nothing, so that it comes to rest.
        std::vector<const Piece*> chain;
        for (const Piece& p : t.pieces)
            if (p.kind == Piece::Solid) chain.push_back(&p);
        const size_t half = chain.size() / 2;
        for (size_t i = 0; i < chain.size(); ++i) {
            loosen(*chain[i], 1.0f, 0);
            RigidBody& rb = m_world->get<RigidBody>(chain[i]->entity);
            rb.linearDamping = 1.0f;
            rb.angularDamping = 3.0f;
        }
        for (size_t i = 0; i < chain.size(); ++i) {
            const bool left = i < half;
            const bool end = i == 0 || i + 1 == chain.size();
            const Entity holds = end ? kNullEntity : chain[left ? i - 1 : i + 1]->entity;
            m_world->add<PhysicsJoint>(chain[i]->entity, PhysicsJoint::point(holds, vec3(left ? -0.5f : 0.5f, 0, 0)));
        }
        m_physics->sync();
        const vec3 along = glm::length(push) > 1.0e-3f ? glm::normalize(push) : ahead;
        for (const size_t i : {half - 1, half}) m_physics->setLinearVelocity(chain[i]->entity, along * 1.5f);
    }
    return {t.spot.kind, t.spot.at};
}

std::optional<Distractions::Broken> Distractions::shot(Entity e, const vec3& direction) {
    for (Thing& t : m_things) {
        if (t.broken) continue;
        for (const Piece& p : t.pieces)
            if (p.entity == e && p.kind == Piece::Solid) return breaks(t, direction);
    }
    return {};
}

// Something solid between you and it, other than itself.
bool Distractions::walled(const Thing& t, const vec3& feet) const {
    const vec3 from = feet + vec3(0, 1.2f, 0), to = vec3(t.spot.at.x, from.y, t.spot.at.z);
    const float length = glm::length(to - from);
    if (length < 0.01f) return false;
    for (const RayHit& hit : m_physics->raycastAll(Ray{from, (to - from) / length}, length, kLayerWorld))
        if (std::none_of(t.pieces.begin(), t.pieces.end(), [&](const Piece& p) { return p.entity == hit.entity; })) return true;
    return false;
}

int Distractions::nearest(const vec3& feet, const vec3& forward) const {
    int found = -1;
    float least = kReach;
    const vec2 way(forward.x, forward.z);
    for (size_t i = 0; i < m_things.size(); ++i) {
        const Thing& t = m_things[i];
        const vec2 to(t.spot.at.x - feet.x, t.spot.at.z - feet.z);
        const float d = glm::length(to);
        if (t.broken || d > least || std::abs(t.spot.at.y - feet.y) > 1.5f) continue; // not from a roof
        if (d > 0.2f && glm::dot(to, way) < 0.5f * d * glm::length(way)) continue; // 60 degrees to either side
        if (walled(t, feet)) continue;
        least = d;
        found = static_cast<int>(i);
    }
    return found;
}

std::optional<Distractions::Broken> Distractions::use(const vec3& feet, const vec3& forward) {
    const int i = nearest(feet, forward);
    if (i < 0) return {};
    return breaks(m_things[static_cast<size_t>(i)], forward);
}

std::vector<Distractions::Spot> Distractions::spots() const {
    std::vector<Spot> all;
    for (const Thing& t : m_things) all.push_back(t.spot);
    return all;
}

std::optional<Distractions::Broken> Distractions::ahead(const vec3& feet, const vec3& forward) const {
    const int i = nearest(feet, forward);
    if (i < 0) return {};
    const Spot& s = m_things[static_cast<size_t>(i)].spot;
    return Broken{s.kind, s.at + vec3(0.0f, s.kind == BreakKind::Crate ? kCrate.y : kHangsAt - kSag, 0.0f)}; // on the crate, or where the cable hangs lowest
}

std::optional<BreakKind> Distractions::inReach(const vec3& feet, const vec3& forward) const {
    const int i = nearest(feet, forward);
    if (i < 0) return {};
    return m_things[static_cast<size_t>(i)].spot.kind;
}

} // namespace wl
