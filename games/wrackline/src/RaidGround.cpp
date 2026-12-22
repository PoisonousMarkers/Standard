#include "RaidGround.h"
#include <algorithm>

namespace wl {

namespace {
// The way down, shore to Barrage: z and height, straight in between.
constexpr vec2 kSlope[] = {{14, 8},   {8, 8},     {0, 5},     {-24, 5},   {-32, 3},   {-50, 3},   {-62, 0},   {-80, 0},   {-88, -2},
                           {-104, -2}, {-112, -4}, {-130, -4}, {-138, -6}, {-156, -6}, {-164, -8}, {-182, -8}};
constexpr float kWallTop = 11.0f;

vec3 on(float x, float z) { return {x, RaidGround::height(z), z}; }
} // namespace

const std::vector<RaidSite>& RaidGround::sites() {
    static const std::vector<RaidSite> all{{"Causeway", 0, -24, 5},       {"Marigold lightship", -32, -50, 3}, {"Pumphouse Nine", -62, -80, 0}, {"Settling Ponds", -88, -104, -2},
                                           {"Cable Halls", -112, -130, -4}, {"Keelyard", -138, -156, -6},        {"Outfall", -164, -182, -8}};
    return all;
}

float RaidGround::height(float z) {
    if (z >= kSlope[0].x) return kSlope[0].y;
    for (size_t i = 1; i < std::size(kSlope); ++i)
        if (z >= kSlope[i].x) return math::lerp(kSlope[i].y, kSlope[i - 1].y, (z - kSlope[i].x) / (kSlope[i - 1].x - kSlope[i].x));
    return kSlope[std::size(kSlope) - 1].y;
}

const char* RaidGround::siteAt(float z) {
    for (const RaidSite& s : sites())
        if (z <= s.from && z >= s.to) return s.name;
    return z > 0.0f ? "Shore" : "";
}

RaidMap RaidGround::map() const {
    RaidMap m;
    m.exits.push_back({ExitKind::Gate, "Causeway gate", on(-17.5f, -6.0f), on(-17.5f, -6.0f), {1.5f, 2.0f}});
    using Places = std::array<std::pair<const char*, float>, 3>; // name, z
    for (const auto& [name, z] : Places{{{"Skip, lightship", -41.0f}, {"Skip, Pumphouse Nine", -71.0f}, {"Skip, Keelyard", -147.0f}}})
        m.exits.push_back({ExitKind::Skip, name, on(13.0f, z), on(13.0f, z + 5.0f), {}});
    for (const auto& [name, z] : Places{{{"Boat, Pumphouse Nine", -71.0f}, {"Boat, Cable Halls", -121.0f}, {"Boat, Keelyard", -147.0f}}})
        m.exits.push_back({ExitKind::Boat, name, on(-13.0f, z), on(-13.0f, z + 5.0f), {}});
    m.exits.push_back({ExitKind::Hatch, "Service hatch", on(12.0f, -96.0f), on(12.0f, -96.0f), {}});
    // Straight up the shore from where you fell, to where the ground is as high as the wrack line.
    m.wrack = [](const vec3& fell, float line) {
        const float x = math::clamp(fell.x, -kHalfWidth + 1.5f, kHalfWidth - 1.5f);
        float z = kBarrage + 1.0f;
        while (z < kShore - 1.5f && height(z) < line) z += 0.05f;
        return on(x, z);
    };
    return m;
}

std::vector<RaidLoot> RaidGround::loot() const {
    return {{on(6, -45), "radio_valve", 1, true},  {on(-8, -74), kHatchKey, 1, false},     {on(4, -66), "wheel_motor", 1, false}, {on(-10, -99), "medicine", 2, false},
            {on(9, -126), "copper_cable", 3, false}, {on(-5, -143), "power_cell", 1, false}, {on(3, -176), "weapon_plan", 1, true}, {on(-9, -178), "gun_coil", 2, false}};
}

std::vector<std::vector<vec3>> RaidGround::rounds() const {
    return {{on(-4, -64), on(8, -76), on(-6, -92), on(6, -78)}, {on(-8, -140), on(7, -152), on(5, -168), on(-9, -154)}};
}

Entity RaidGround::box(const vec3& lo, const vec3& hi, const vec3& colour, bool solid) {
    const vec3 size = hi - lo;
    const Entity e = m_world->create(Transform{(lo + hi) * 0.5f});
    if (solid) {
        m_world->add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
        m_world->add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
    }
    if (m_art->make) {
        Material mat;
        mat.color = vec4(colour, 1.0f);
        mat.roughness = 0.85f;
        mat.albedo = m_art->grid;
        m_world->add<MeshRenderer>(e, m_art->make(Art::gridBox(size)), mat);
    }
    return e;
}

void RaidGround::build(World& world, const Art& art) {
    m_world = &world;
    m_art = &art;
    const vec3 flat = color::hex(0x8b8d88), slope = color::hex(0x9fa89f), wall = color::hex(0xa9aaa4), block = color::hex(0x8f9aa0);
    constexpr float w = kHalfWidth;
    for (size_t i = 1; i < std::size(kSlope); ++i) {
        const vec2 a = kSlope[i - 1], b = kSlope[i]; // a is nearer the shore
        if (a.y == b.y) {
            box({-w, a.y - 1.0f, b.x}, {w, a.y, a.x}, flat);
            continue;
        }
        // A slab whose top runs exactly from one height to the other.
        const float run = a.x - b.x, rise = a.y - b.y, length = std::sqrt(run * run + rise * rise);
        const quat turn = glm::angleAxis(-std::atan2(rise, run), vec3(1, 0, 0));
        const Entity e = box({-w, -0.5f, -0.5f * length}, {w, 0.5f, 0.5f * length}, slope);
        Transform& t = world.get<Transform>(e);
        t.rotation = turn;
        t.position = vec3(0.0f, 0.5f * (a.y + b.y), 0.5f * (a.x + b.x)) - turn * vec3(0.0f, 0.5f, 0.0f);
        world.setTransformImmediate(e, t);
    }
    box({-w - 1.0f, -10.0f, kBarrage}, {-w, kWallTop, kShore}, wall);
    box({w, -10.0f, kBarrage}, {w + 1.0f, kWallTop, kShore}, wall);
    box({-w - 1.0f, -10.0f, kBarrage - 1.0f}, {w + 1.0f, kWallTop, kBarrage}, wall);
    box({-w - 1.0f, -10.0f, kShore}, {w + 1.0f, kWallTop, kShore + 1.0f}, wall);
    // Something to hide behind on every step.
    for (const vec2& at : {vec2(2, -40), vec2(-6, -69), vec2(5, -72), vec2(1, -97), vec2(-3, -118), vec2(6, -123), vec2(-4, -146), vec2(4, -149), vec2(-2, -172)}) {
        const vec3 p = on(at.x, at.y);
        box(p + vec3(-1.5f, 0.0f, -0.5f), p + vec3(1.5f, 1.3f, 0.5f), block);
    }
}

} // namespace wl
