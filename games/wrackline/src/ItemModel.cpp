#include "ItemModel.h"
#include "Props.h"
#include <cmath>

namespace wl {

namespace {
// How big a kind of thing is, for a kilogram of it, and its colour. No amber: that is a weak point.
struct Look {
    vec3 size, colour;
    float metallic, roughness;
    float glow = 0.0f; // of kCoreGlow
};
Look lookOf(ItemKind k) {
    switch (k) {
    case ItemKind::Scrap: return {{0.24f, 0.09f, 0.19f}, color::hex(0x6f6a63), 0.6f, 0.6f};
    case ItemKind::Part: return {{0.18f, 0.16f, 0.18f}, color::hex(0x3c4347), 0.7f, 0.45f};
    case ItemKind::Core: return {{0.17f, 0.17f, 0.17f}, color::hex(0x2a2438), 0.4f, 0.3f, 2.5f};
    case ItemKind::Mod: return {{0.34f, 0.10f, 0.12f}, color::hex(0x24282b), 0.5f, 0.4f};
    case ItemKind::Power: return {{0.13f, 0.20f, 0.13f}, color::hex(0x4d6a7c), 0.3f, 0.4f};
    case ItemKind::Goods: return {{0.22f, 0.17f, 0.16f}, color::hex(0x8a4b3e), 0.0f, 0.8f};
    default: return {{0.62f, 0.07f, 0.46f}, color::hex(0xe6e0cf), 0.0f, 0.9f}; // paper
    }
}
} // namespace

Entity drawItem(World& world, const Art& art, const LootData& data, const Stack& s, const Transform& at, vec3& half) {
    const ItemDef* d = data.find(s.item);
    const Entity root = world.create(at, d ? d->name : s.item);
    const auto add = [&](const MeshRef& mesh, const Material& material, const Transform& where) {
        const Entity e = world.create(where);
        world.add<MeshRenderer>(e, mesh, material);
        world.setParent(e, root, false);
    };
    if (const std::optional<Prop> model = propOf(art, s.item, s.mods)) {
        half = glm::max(model->bounds.halfExtents(), vec3(0.025f));
        for (const PropPart& p : model->parts) add(p.mesh, p.material, Transform::fromMatrix(glm::translate(mat4(1.0f), -model->bounds.center()) * p.rest));
        return root;
    }
    const Look look = lookOf(d ? d->kind : ItemKind::Scrap);
    half = 0.5f * glm::max(look.size * std::cbrt(std::max(kgOf(data, s), 0.05f)), vec3(0.05f));
    if (!art.cube) return root;
    Material m;
    m.color = vec4(look.colour, 1.0f);
    m.metallic = look.metallic;
    m.roughness = look.roughness;
    m.emissive = color::hex(kCoreGlow);
    m.emissiveIntensity = look.glow;
    add(art.cube, m, Transform{vec3(0.0f), quat(1, 0, 0, 0), 2.0f * half});
    return root;
}

} // namespace wl
