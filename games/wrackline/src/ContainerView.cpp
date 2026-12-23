#include "ContainerView.h"
#include "ItemModel.h"
#include "Props.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

constexpr float kLampShine = 3.0f; // steady: a white light that pulses is a calm machine
constexpr u32 kIron = 0x23272a, kPale = 0xe9e6da;

Material plain(u32 colour, float roughness, float metallic = 0.0f) {
    Material m;
    m.color = vec4(color::hex(colour), 1.0f);
    m.roughness = roughness;
    m.metallic = metallic;
    return m;
}

// What a stand-in is painted like, by what it is made of.
Material madeOf(const std::string& sound) {
    if (sound == "wood") return plain(0x8b7658, 0.85f);
    if (sound == "steel") return plain(0x5f6f6a, 0.55f, 0.2f);
    if (sound == "drum") return plain(0x3f5c74, 0.5f, 0.2f);
    if (sound == "drawer") return plain(0x7a4a3c, 0.5f, 0.2f);
    if (sound == "heavy") return plain(0x4b5248, 0.45f, 0.3f);
    if (sound == "case") return plain(0xa9a99d, 0.6f);
    return plain(0x9aa39c, 0.5f, 0.1f); // sheet
}

std::string upToDot(const std::string& name) { return name.substr(0, name.find('.')); }

Transform placed(const mat4& m) {
    Transform t = Transform::fromMatrix(m);
    t.scale = vec3(1.0f); // it only turns and slides
    return t;
}

} // namespace

void ContainerView::add(World& world, Entity on, const MeshRef& mesh, const Material& material, const Transform& where, const std::string& name) {
    const Entity e = world.create(where);
    world.add<MeshRenderer>(e, mesh, material);
    world.setParent(e, on, false);
    if (name.starts_with("seal")) m_tag.push_back(e);
    if (name == "lamp") m_lamp.push_back(e);
}

void ContainerView::build(World& world, const Art& art, const Container& kind, Entity root) {
    *this = {};
    m_root = root;
    // One for each moving part, at the model's zero: Opening::pose() is where it goes from there.
    for (size_t i = 0; i < kind.opening.parts.size(); ++i) {
        m_parts.push_back(world.create(Transform{}));
        world.setParent(m_parts.back(), root, false);
    }
    if (!art.cube) return;
    const Prop* model = art.props ? art.props->find(kind.id) : nullptr;
    if (model && !model->parts.empty()) fromModel(world, kind, *model);
    else standIn(world, art, kind);
    if (!m_lamp.empty()) {
        PointLightComponent light; // no more than a touch of it on the ground, and well off the case or it burns a spot there
        light.color = vec3(1.0f);
        light.intensity = 0.08f;
        light.radius = 1.5f;
        light.offset = vec3(0.0f);
        light.castShadows = false;
        m_glow = world.create(Transform{{m_lampAt.x, m_lampAt.y, -kind.half().z - 0.45f}});
        world.setParent(m_glow, root, false);
        world.add<PointLightComponent>(m_glow, light);
    }
}

void ContainerView::fromModel(World& world, const Container& kind, const Prop& model) {
    const auto& parts = kind.opening.parts;
    for (const PropPart& p : model.parts) {
        const std::string name = upToDot(p.name);
        const std::string on = name.starts_with("seal_on_") ? name.substr(8) : name; // a tag that goes along with a part
        const auto part = std::find_if(parts.begin(), parts.end(), [&](const Opening::Part& o) { return o.node == on; });
        Material m = p.material;
        if (name.starts_with("seal")) {
            m.emissiveMap = m.albedo; // the print on it stays dark, and so does its wire
            m_tagAt = vec3(p.rest * vec4(p.mesh->bounds().center(), 1.0f));
        }
        if (name == "lamp") m_lampAt = vec3(p.rest * vec4(p.mesh->bounds().center(), 1.0f));
        add(world, part == parts.end() ? m_root : m_parts[static_cast<size_t>(part - parts.begin())], p.mesh, m, Transform::fromMatrix(p.rest), name);
    }
}

// Plain boxes, hollow, with the parts that move the way they do. So a kind can be used before it has a model.
void ContainerView::standIn(World& world, const Art& art, const Container& kind) {
    const Opening& o = kind.opening;
    const vec3 h = kind.half();
    const float foot = kind.mount, top = foot + kind.size.y, t = 0.03f;
    const Material skin = madeOf(kind.sound), dark = plain(kIron, 0.6f, 0.5f);
    const auto box = [&](Entity on, const vec3& lo, const vec3& hi, const Material& m, const char* name = "") {
        if (glm::any(glm::lessThan(hi - lo, vec3(0.001f)))) return;
        add(world, on, art.cube, m, Transform{0.5f * (lo + hi), quat(1, 0, 0, 0), hi - lo}, name);
    };
    const size_t main = static_cast<size_t>(std::find_if(o.parts.begin(), o.parts.end(), [](const Opening::Part& p) { return !p.fastening(); }) - o.parts.begin());
    if (main == o.parts.size()) return box(m_root, {-h.x, foot, -h.z}, {h.x, top, h.z}, skin);
    const Opening::Part& p = o.parts[main];
    const Entity moves = m_parts[main];
    const vec3 lo = o.inside - o.insideHalf, hi = o.inside + o.insideHalf;
    vec3 tag(0.0f);
    Entity tagOn = moves;
    if (kind.round) {
        constexpr int kStaves = 14;
        const float r = h.x - 0.5f * t, wide = 2.0f * r * std::tan(math::kPi / kStaves) + 0.01f;
        for (int i = 0; i < kStaves; ++i) {
            const float a = (static_cast<float>(i) + 0.5f) * math::kTau / kStaves;
            add(world, m_root, art.cube, skin, Transform{{r * std::sin(a), foot + 0.5f * p.hinge.y, r * std::cos(a)}, glm::angleAxis(a, math::kUp), {wide, p.hinge.y - 0.02f, t}}, "");
        }
        add(world, m_root, art.cylinder ? art.cylinder : art.cube, dark, Transform{{0.0f, foot + 0.04f, 0.0f}, quat(1, 0, 0, 0), {kind.size.x - t, 0.03f, kind.size.z - t}}, "");
        add(world, moves, art.cylinder ? art.cylinder : art.cube, skin, Transform{{0.0f, top - 0.01f, 0.0f}, quat(1, 0, 0, 0), {kind.size.x, 0.03f, kind.size.z}}, "");
        tag = {-0.12f, top - 0.16f, -h.z - 0.004f};
        tagOn = m_root;
    } else if (p.angle == 0.0f) { // a drawer, with others above and below it that stay shut
        const float under = std::max(lo.y - 0.03f, foot), over = std::min(hi.y + 0.03f, top);
        box(m_root, {-h.x, foot, -h.z + 0.02f}, {h.x, under - 0.01f, h.z}, skin);
        box(m_root, {-h.x, over + 0.01f, -h.z + 0.02f}, {h.x, top, h.z}, skin);
        for (const float s : {-1.0f, 1.0f}) box(m_root, {std::min(s * h.x, s * (h.x - t)), under - 0.01f, -h.z + 0.02f}, {std::max(s * h.x, s * (h.x - t)), over + 0.01f, h.z}, skin);
        const float each = over - under + 0.02f;
        for (float y = under - each; y > foot; y -= each) box(m_root, {-h.x + 0.02f, y + 0.01f, -h.z}, {h.x - 0.02f, y + each - 0.01f, -h.z + 0.025f}, skin);
        box(moves, {-h.x + 0.02f, under, -h.z}, {h.x - 0.02f, over, -h.z + 0.025f}, skin);
        const vec3 a = lo - p.slide, b = hi - p.slide; // where its tray is while it is shut
        box(moves, {a.x - 0.01f, a.y - 0.01f, -h.z + 0.02f}, {b.x + 0.01f, a.y, b.z}, dark);
        for (const float s : {-1.0f, 1.0f}) box(moves, {(s < 0.0f ? a.x : b.x) - 0.006f, a.y, -h.z + 0.02f}, {(s < 0.0f ? a.x : b.x) + 0.006f, b.y, b.z}, dark);
        box(moves, {a.x, a.y, b.z - 0.006f}, {b.x, b.y, b.z + 0.006f}, dark);
        tag = {0.35f * h.x, 0.5f * (under + over), -h.z - 0.004f};
    } else if (std::abs(p.axis.y) > 0.7f) { // a door
        const float free = o.rim.x, left = std::min(free, p.hinge.x), right = std::max(free, p.hinge.x);
        box(m_root, {-h.x, foot, h.z - t}, {h.x, top, h.z}, skin);
        box(m_root, {-h.x, foot, -h.z}, {h.x, foot + t, h.z}, skin);
        box(m_root, {-h.x, top - t, -h.z}, {h.x, top, h.z}, skin);
        box(m_root, {-h.x, foot, -h.z}, {-h.x + t, top, h.z}, skin);
        box(m_root, {h.x - t, foot, -h.z}, {h.x, top, h.z}, skin);
        box(m_root, {-h.x + t, foot + t, -h.z}, {left - 0.004f, top - t, -h.z + t}, skin); // what the door leaves
        box(m_root, {right + 0.004f, foot + t, -h.z}, {h.x - t, top - t, -h.z + t}, skin);
        if (lo.y > foot + 0.1f) box(m_root, {-h.x + t, lo.y - 0.015f, -h.z + t}, {h.x - t, lo.y, h.z - t}, skin); // the shelf things lie on
        box(moves, {left, foot + 0.035f, -h.z - 0.012f}, {right, top - 0.035f, -h.z + 0.012f}, skin);
        tag = {free + (p.hinge.x > free ? 0.07f : -0.07f), o.grips.front().at.y - 0.17f, -h.z - 0.016f};
    } else { // a lid
        const float rim = p.hinge.y;
        box(m_root, {-h.x, foot + 0.04f, -h.z}, {h.x, foot + 0.07f, h.z}, skin);
        for (const float s : {-0.7f, 0.7f}) box(m_root, {s * h.x - 0.06f, foot, -h.z + 0.02f}, {s * h.x + 0.06f, foot + 0.04f, h.z - 0.02f}, dark);
        for (const float s : {-1.0f, 1.0f}) {
            box(m_root, {-h.x, foot + 0.07f, s < 0.0f ? -h.z : h.z - t}, {h.x, rim, s < 0.0f ? -h.z + t : h.z}, skin);
            box(m_root, {s < 0.0f ? -h.x : h.x - t, foot + 0.07f, -h.z}, {s < 0.0f ? -h.x + t : h.x, rim, h.z}, skin);
        }
        box(moves, {-h.x, top - t, -h.z}, {h.x, top, h.z}, skin);
        for (const float s : {-1.0f, 1.0f}) { // its own edge, all round
            box(moves, {-h.x, rim + 0.004f, s < 0.0f ? -h.z : h.z - t}, {h.x, top - t, s < 0.0f ? -h.z + t : h.z}, skin);
            box(moves, {s < 0.0f ? -h.x : h.x - t, rim + 0.004f, -h.z}, {s < 0.0f ? -h.x + t : h.x, top - t, h.z}, skin);
        }
        tag = {0.12f, rim - 0.07f, -h.z - 0.004f};
        tagOn = m_root;
    }
    // Latches and levers: a bar from where it turns to where it is held. And a handle where a hand goes.
    for (size_t i = 0; i < o.parts.size(); ++i) {
        const Opening::Part& f = o.parts[i];
        if (!f.fastening()) continue;
        const auto g = std::find_if(o.grips.begin(), o.grips.end(), [&](const Opening::Grip& x) { return x.on == static_cast<int>(i); });
        const vec3 end = g == o.grips.end() ? f.hinge - vec3(0.0f, 0.10f, 0.0f) : vec3(g->at.x, g->at.y, std::min(f.hinge.z, g->at.z + 0.03f));
        box(m_parts[i], glm::min(f.hinge, end) - vec3(0.018f, 0.018f, 0.012f), glm::max(f.hinge, end) + vec3(0.018f, 0.018f, 0.004f), dark);
    }
    for (const Opening::Grip& g : o.grips) {
        if (g.on >= 0 && o.parts[static_cast<size_t>(g.on)].fastening()) continue;
        const vec3 along = 0.07f * glm::abs(g.along) + vec3(0.011f);
        box(g.on < 0 ? m_root : m_parts[static_cast<size_t>(g.on)], g.at - 0.02f * g.off - along, g.at - 0.02f * g.off + along, dark);
    }
    m_tagAt = tag;
    const Material pale = plain(kPale, 0.7f);
    box(tagOn, tag - vec3(0.022f, 0.035f, 0.0015f), tag + vec3(0.022f, 0.035f, 0.0015f), pale, "seal");
    box(tagOn, tag + vec3(-0.002f, 0.035f, -0.001f), tag + vec3(0.002f, 0.09f, 0.001f), plain(kIron, 0.4f, 0.8f), "seal_wire");
    if (!kind.lamp) return;
    m_lampAt = {0.0f, foot + 0.28f, -h.z - 0.003f};
    box(m_root, m_lampAt - vec3(0.035f, 0.008f, 0.003f), m_lampAt + vec3(0.035f, 0.008f, 0.003f), plain(0x8d9092, 0.3f), "lamp");
}

void ContainerView::dress(World& world, const Container& kind, float lift, bool sealed) {
    const size_t n = std::min(m_parts.size(), kind.opening.parts.size()); // the file can change while you play
    for (size_t i = 0; i < n; ++i) world.get<Transform>(m_parts[i]) = placed(kind.opening.pose(static_cast<int>(i), lift));
    m_tagged = sealed && lift <= kTagGone;
    for (const Entity e : m_tag) world.get<MeshRenderer>(e).visible = m_tagged;
    for (const Entity e : m_lamp) {
        Material& m = world.get<MeshRenderer>(e).material;
        m.emissive = vec3(1.0f);
        m.emissiveIntensity = sealed ? kLampShine : 0.0f;
    }
    if (!sealed) light(world, false);
}

void ContainerView::light(World& world, bool on) {
    if (m_glow != kNullEntity) world.get<PointLightComponent>(m_glow).enabled = on;
}

void ContainerView::glint(World& world, const vec3& eye, const vec3& way) {
    if (m_tag.empty() || !m_tagged) return;
    const float shine = tagGlint(vec3(world.worldMatrix(m_root) * vec4(m_tagAt, 1.0f)), eye, way);
    for (const Entity e : m_tag) {
        Material& m = world.get<MeshRenderer>(e).material;
        m.emissive = vec3(m.color); // white on the tag, next to nothing on its wire
        m.emissiveIntensity = shine;
    }
}

void ContainerView::fill(World& world, const Art& art, const LootData& data, const Container& kind, const Store& holds, int searched) {
    const Opening& o = kind.opening;
    const auto there = [&](const Thing& t) {
        const auto slot = static_cast<size_t>(t.slot);
        return slot < holds.slots.size() && t.slot < searched && !holds.slots[slot].empty() && holds.slots[slot].item == t.item && holds.slots[slot].mods == t.mods;
    };
    bool taken = false;
    for (size_t i = m_things.size(); i-- > 0;) {
        if (there(m_things[i])) continue;
        world.destroyWithChildren(m_things[i].entity);
        m_things.erase(m_things.begin() + static_cast<ptrdiff_t>(i));
        m_lying.erase(m_lying.begin() + static_cast<ptrdiff_t>(i));
        taken = true;
    }
    if (taken) {
        settle(m_lying, o.inside.y - o.insideHalf.y);
        for (size_t i = 0; i < m_things.size(); ++i) world.get<Transform>(m_things[i].entity).position = m_lying[i].at;
    }
    // A drawer is open to the top: what is in it may stick out a little.
    const bool tray = std::any_of(o.parts.begin(), o.parts.end(), [](const Opening::Part& p) { return !p.fastening() && p.angle == 0.0f; });
    const float more = tray ? 0.5f * o.insideHalf.y : 0.0f;
    for (int slot = 0; slot < std::min(searched, static_cast<int>(holds.slots.size())) && static_cast<int>(m_things.size()) < kMost; ++slot) {
        const Stack& s = holds.slots[static_cast<size_t>(slot)];
        if (s.empty() || std::any_of(m_things.begin(), m_things.end(), [&](const Thing& t) { return t.slot == slot; })) continue;
        vec3 half;
        const Entity e = drawItem(world, art, data, s, Transform{}, half);
        const Lying l = layInside(o.inside + vec3(0.0f, more, 0.0f), o.insideHalf + vec3(0.0f, more, 0.0f), half, m_lying, Dice(static_cast<u64>(slot), s.item).next());
        world.get<Transform>(e) = Transform{l.at, l.turn, vec3(l.scale)};
        world.setParent(e, m_root, false);
        m_things.push_back({slot, s.item, s.mods, e});
        m_lying.push_back(l);
    }
}

} // namespace wl
