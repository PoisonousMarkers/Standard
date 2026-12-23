#include "Loot.h"
#include "Props.h"
#include "Yard.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {

constexpr int kCaseSlots = 8, kSaveVersion = 3; // 1 had no kit, and no marks for what is your own; 2 had no wrecks
constexpr float kCoreShine = 9.0f; // of the light in a core that lies in its wreck
constexpr const char* kStillSearching = "Nothing goes in until you have looked through it";
constexpr float kLost = -30.0f; // m: fell out of the world
constexpr float kGlows = 60.0f;  // m, how far the light of a sealed case is drawn

// Things to open and search, with the sizes of the environment brief. Only the supply case has a white lamp.
struct PieceKind {
    const char *piece, *name;
    vec3 half;
    int stacksMin, stacksMax; // PLACEHOLDERS; the supply case's are in loot.json
};
constexpr PieceKind kPieces[] = {{"loot_case", "Supply case", {0.6f, 0.4f, 0.4f}, 0, 0},
                                 {"loot_cabinet", "Cabinet", {0.4f, 0.9f, 0.25f}, 1, 2},
                                 {"loot_crate", "Crate", {1.0f, 0.6f, 0.6f}, 2, 3},
                                 {"loot_drawer", "Drawer", {0.3f, 0.1f, 0.3f}, 1, 1}};
const PieceKind& pieceKind(const std::string& piece) {
    const auto k = std::find_if(std::begin(kPieces), std::end(kPieces), [&](const PieceKind& p) { return p.piece == piece; });
    return k == std::end(kPieces) ? kPieces[0] : *k;
}

Json write(const vec3& v) { return {v.x, v.y, v.z}; }
Json write(const quat& q) { return {q.w, q.x, q.y, q.z}; }
float readNumber(const Json& j) {
    const float v = j.get<float>();
    if (!std::isfinite(v) || std::abs(v) > 1.0e5f) throw std::runtime_error("a number is out of range");
    return v;
}
vec3 readVec(const Json& j) { return {readNumber(j.at(0)), readNumber(j.at(1)), readNumber(j.at(2))}; }
quat readQuat(const Json& j) {
    const quat q(readNumber(j.at(0)), readNumber(j.at(1)), readNumber(j.at(2)), readNumber(j.at(3)));
    if (glm::length(q) < 0.1f) throw std::runtime_error("a rotation is zero");
    return glm::normalize(q);
}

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

Loot::Loot(World& world, PhysicsWorld& physics, const Art& art, const LootData& data, Navigation* nav)
    : m_world(world), m_physics(physics), m_art(art), m_data(data), m_nav(nav) {
    pack.fit(data);
}

void Loot::clearWorld() {
    // At once, so that no old case is in the way of the new ones for a frame.
    const auto remove = [this](auto& self, Entity e) -> void {
        if (!m_world.valid(e)) return;
        for (const Entity child : m_world.children(e)) self(self, child);
        m_world.destroyImmediate(e);
    };
    for (const Item& i : m_ground) remove(remove, i.entity);
    for (const Case& c : m_cases) {
        remove(remove, c.root);
        if (c.obstacle && m_nav) m_nav->removeObstacle(c.obstacle);
    }
    m_ground.clear();
    m_cases.clear();
    m_broken.clear();
    m_target = {};
    m_opening = -1;
}

// --- A raid's cases ---------------------------------------------------------------------------

void Loot::start(u64 seed, const std::vector<Site>& sites) {
    clearWorld();
    m_seed = seed;
    const LootRules& r = m_data.rules;
    for (const Site& s : sites) {
        const auto found = m_data.sites.find(s.id);
        if (found == m_data.sites.end()) {
            SD_WARN("loot: there is no site \"{}\" in loot.json", s.id);
            continue;
        }
        const LootSite& site = found->second;
        if (!s.places.empty()) {
            furnish(s, site);
            continue;
        }
        // Each site and each place has its own stream, so changing one leaves the others alone.
        Dice dice(seed, s.id);
        std::vector<int> order(site.places.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
        const int want = std::min(site.casesMax < 0 ? dice.between(r.casesMin, r.casesMax) : dice.between(site.casesMin, site.casesMax), static_cast<int>(order.size()));
        for (int i = 0; i < want; ++i) std::swap(order[static_cast<size_t>(i)], order[static_cast<size_t>(dice.between(i, static_cast<int>(order.size()) - 1))]);
        for (int i = 0; i < want; ++i) {
            const int place = order[static_cast<size_t>(i)];
            Case c;
            c.site = s.id;
            c.name = "Supply case";
            c.spot = site.places[static_cast<size_t>(place)];
            c.spot.position += s.origin;
            fill(c, site, Dice(seed, s.id + "/" + std::to_string(place)));
            build(c);
            m_cases.push_back(std::move(c));
        }
    }
    m_physics.sync();
}

void Loot::put(Case& c, const std::vector<const ItemDef*>& pool, Dice& dice) const {
    if (pool.empty()) return;
    const ItemDef& d = *pool[static_cast<size_t>(dice.between(0, static_cast<int>(pool.size()) - 1))];
    // Rounds have no "found": they never turn up one at a time.
    const bool rounds = d.kind == ItemKind::Ammo && d.foundMax <= 1;
    c.holds.add(m_data, d.id, rounds ? dice.between(d.stack / 4, d.stack / 2) : dice.between(d.foundMin, d.foundMax));
}

// First the tier, then any part of it.
void Loot::putMod(Case& c, const std::array<float, 4>& shares, Dice& dice) const {
    std::array<std::vector<const ItemDef*>, 4> tiers;
    for (const ItemDef& d : m_data.items)
        if (d.inCases && d.kind == ItemKind::Mod) tiers[static_cast<size_t>(d.tier - 1)].push_back(&d);
    float all = 0.0f;
    for (size_t i = 0; i < tiers.size(); ++i) all += tiers[i].empty() ? 0.0f : shares[i];
    float at = dice.share() * all;
    const std::vector<const ItemDef*>* pool = nullptr;
    for (size_t i = 0; i < tiers.size(); ++i) {
        if (tiers[i].empty() || shares[i] <= 0.0f) continue;
        pool = &tiers[i]; // the last one too, should the shares not quite add up
        if (at < shares[i]) break;
        at -= shares[i];
    }
    if (pool) c.holds.add(m_data, (*pool)[static_cast<size_t>(dice.between(0, static_cast<int>(pool->size()) - 1))]->id, 1);
}

namespace {
ItemKind draw(const std::map<ItemKind, float>& kinds, float all, Dice& dice) {
    float at = dice.share() * all;
    for (const auto& [kind, share] : kinds) {
        if (at < share) return kind;
        at -= share;
    }
    return kinds.rbegin()->first;
}
float sum(const std::map<ItemKind, float>& kinds) {
    float all = 0.0f;
    for (const auto& [kind, share] : kinds) all += share;
    return all;
}
std::vector<const ItemDef*> ofKind(const LootData& data, ItemKind kind) {
    std::vector<const ItemDef*> pool;
    for (const ItemDef& d : data.items)
        if (d.inCases && d.kind == kind) pool.push_back(&d);
    return pool;
}
} // namespace

void Loot::fill(Case& c, const LootSite& site, Dice dice) const {
    const LootRules& r = m_data.rules;
    c.holds.slots.assign(kCaseSlots, {});
    if (dice.share() < r.modChance) putMod(c, r.modTiers, dice);
    const float all = sum(site.kinds);
    if (all <= 0.0f) return;
    for (int n = dice.between(r.stacksMin, r.stacksMax); n > 0; --n) put(c, ofKind(m_data, draw(site.kinds, all, dice)), dice);
}

// --- Real layouts -----------------------------------------------------------------------------

vec3 Loot::pieceSize(const std::string& piece) { return 2.0f * pieceKind(piece).half; }

void Loot::furnish(const Site& s, const LootSite& site) {
    const LootRules& r = m_data.rules;
    Dice dice(m_seed, s.id);
    std::vector<size_t> there, maybe;
    for (size_t i = 0; i < s.places.size(); ++i) (s.places[i].piece == "loot_case" ? maybe : there).push_back(i);
    for (int want = dice.between(r.casesMin, r.casesMax); want > 0 && !maybe.empty(); --want) {
        float all = 0.0f;
        for (const size_t i : maybe) all += static_cast<float>(s.places[i].tier);
        float at = dice.share() * all;
        size_t pick = 0;
        while (pick + 1 < maybe.size() && at >= static_cast<float>(s.places[maybe[pick]].tier)) at -= static_cast<float>(s.places[maybe[pick++]].tier);
        there.push_back(maybe[pick]);
        maybe.erase(maybe.begin() + static_cast<ptrdiff_t>(pick));
    }
    std::sort(there.begin(), there.end());
    for (const size_t i : there) {
        const Site::Place& p = s.places[i];
        Case c;
        c.site = s.id;
        c.piece = pieceKind(p.piece).piece;
        c.name = pieceKind(p.piece).name;
        c.spot = p.spot;
        fillPlace(c, p, site, Dice(m_seed, s.id + "/" + std::to_string(i)));
        build(c);
        m_cases.push_back(std::move(c));
    }
}

// Two of three stacks are what the label says, the others what the site has. The tier: more in it, and better mods.
void Loot::fillPlace(Case& c, const Site::Place& p, const LootSite& site, Dice dice) const {
    const LootRules& r = m_data.rules;
    const PieceKind& k = pieceKind(p.piece);
    const bool sealed = c.piece == "loot_case";
    const int over = std::clamp(p.tier, 1, 4) - 1;
    c.holds.slots.assign(kCaseSlots, {});
    if (sealed && dice.share() < r.modChance * (0.7f + 0.4f * static_cast<float>(over))) {
        std::array<float, 4> shares = r.modTiers;
        for (int i = 0; i < 4; ++i) shares[static_cast<size_t>(i)] *= i < over ? 0.4f : 1.0f;
        putMod(c, shares, dice);
    }
    const std::vector<const ItemDef*> own = labelled(p.label);
    const float all = sum(site.kinds);
    const int least = sealed ? r.stacksMin : k.stacksMin, most = sealed ? r.stacksMax : k.stacksMax;
    for (int n = dice.between(least, most) + over / 2; n > 0; --n) {
        const bool label = dice.share() < 0.67f;
        if (!own.empty() && (label || all <= 0.0f)) put(c, own, dice);
        else if (all > 0.0f) put(c, ofKind(m_data, draw(site.kinds, all, dice)), dice);
    }
}

std::vector<const ItemDef*> Loot::labelled(const std::string& label) const {
    std::vector<const ItemDef*> pool;
    for (size_t at = 0; at < label.size();) {
        const size_t end = std::min(label.find(',', at), label.size());
        size_t a = at, b = end;
        while (a < b && label[a] == ' ') ++a;
        while (b > a && label[b - 1] == ' ') --b;
        at = end + 1;
        const std::string word = label.substr(a, b - a);
        const auto found = m_data.labels.find(word);
        if (found == m_data.labels.end()) continue; // "any", or a word nobody has explained: what the site has
        for (const std::string& id : found->second) {
            if (!id.starts_with("mods")) {
                pool.push_back(m_data.find(id)); // parseLoot has seen that it is there
                continue;
            }
            const std::string part = id.size() > 5 ? id.substr(5) : "";
            for (const ItemDef& d : m_data.items)
                if (d.inCases && d.kind == ItemKind::Mod && d.tier == 1 && (part.empty() || d.part == part)) pool.push_back(&d);
        }
    }
    return pool;
}

int Loot::leaveBag(const std::string& name, const Spot& where, const std::vector<Stack>& things) {
    Case c;
    c.name = name;
    c.spot = where;
    c.bag = true;
    c.sealed = false;
    c.holds.slots.assign(std::max<size_t>(things.size(), kCaseSlots), {});
    c.searched = static_cast<int>(c.holds.slots.size()); // you know what is in it
    std::copy(things.begin(), things.end(), c.holds.slots.begin());
    build(c);
    m_cases.push_back(std::move(c));
    m_physics.sync();
    return static_cast<int>(m_cases.size()) - 1;
}

int Loot::putCase(const std::string& site, const Site::Place& where, const std::vector<Stack>& things) {
    auto at = std::find_if(m_cases.begin(), m_cases.end(), [&](const Case& c) { return !c.bag && c.sealed && glm::length(c.spot.position - where.spot.position) < 0.5f; });
    const bool there = at != m_cases.end();
    if (!there) {
        Case c;
        c.site = site;
        c.piece = pieceKind(where.piece).piece;
        c.name = pieceKind(where.piece).name;
        c.spot = where.spot;
        build(c);
        m_cases.push_back(std::move(c));
        at = m_cases.end() - 1;
        m_physics.sync();
    }
    at->holds.slots.assign(kCaseSlots, {});
    for (Stack s : things) at->holds.add(m_data, s);
    return static_cast<int>(at - m_cases.begin());
}

void Loot::build(Case& c) {
    const quat turn = glm::angleAxis(c.spot.yaw, math::kUp);
    c.root = m_world.create(Transform{c.spot.position, turn, vec3(1.0f)}, c.name);
    c.lift = c.sealed ? 0.0f : 1.0f;
    if (!c.machine.empty()) return buildWreck(c);
    const vec3 half = pieceKind(c.piece).half;
    if (!c.bag) { // solid: cover, and something to climb
        m_world.add<RigidBody>(c.root, RigidBody::fixed(kLayerWorld));
        CollisionShape shape = CollisionShape::box(half);
        shape.offset = vec3(0.0f, half.y, 0.0f);
        m_world.add<CollisionShape>(c.root, shape);
        if (m_nav && m_nav->hasNavMesh()) c.obstacle = m_nav->addBoxObstacle(c.spot.position + vec3(0, half.y, 0), half, c.spot.yaw);
    }
    if (!m_art.cube) return;
    if (const Prop* model = c.bag || !m_art.props ? nullptr : m_art.props->find(c.piece); model && fromModel(c, *model)) return dress(c);
    const auto box = [&](Entity parent, const vec3& at, const vec3& size, const vec3& colour, float roughness, float metallic) {
        const Entity e = m_world.create(Transform{at, quat(1, 0, 0, 0), size});
        Material m;
        m.color = vec4(colour, 1.0f);
        m.roughness = roughness;
        m.metallic = metallic;
        m_world.add<MeshRenderer>(e, m_art.cube, m);
        m_world.setParent(e, parent, false);
        return e;
    };
    const vec3 shell = color::hex(0xcfcdc4), seal = color::hex(0x23272a), cloth = color::hex(0x4a5358);
    if (c.bag) {
        box(c.root, {0, 0.17f, 0}, {0.55f, 0.34f, 0.38f}, cloth, 0.95f, 0.0f);
        box(c.root, {0, 0.35f, 0}, {0.42f, 0.04f, 0.26f}, seal, 0.9f, 0.0f);
        return;
    }
    if (c.piece != "loot_case") {
        // Plain stand-ins, front -Z: a body, its doors or lid by a dark gap, and handles.
        const vec3 size = 2.0f * half;
        box(c.root, {0, half.y, 0.01f}, size - vec3(0.0f, 0.0f, 0.02f), color::hex(0xa9a8a0), 0.6f, 0.0f);
        if (c.piece == "loot_cabinet") {
            box(c.root, {0, half.y, -half.z}, {0.02f, size.y - 0.12f, 0.02f}, seal, 0.8f, 0.0f);
            for (const float x : {-0.07f, 0.07f}) box(c.root, {x, half.y + 0.1f, -half.z - 0.015f}, {0.03f, 0.22f, 0.03f}, seal, 0.5f, 0.4f);
        } else {
            box(c.root, {0, size.y * 0.72f, 0}, {size.x + 0.01f, 0.03f, size.z + 0.01f}, seal, 0.8f, 0.0f);
            box(c.root, {0, size.y * 0.45f, -half.z - 0.015f}, {0.16f, 0.035f, 0.03f}, seal, 0.5f, 0.4f);
        }
        return;
    }
    // Front is -Z. A tub with a dark seal round its rim, runners under it, and the lid hinged at the back.
    box(c.root, {0, 0.30f, 0}, {1.20f, 0.48f, 0.80f}, shell, 0.55f, 0.0f);
    box(c.root, {0, 0.56f, 0}, {1.16f, 0.06f, 0.76f}, seal, 0.8f, 0.0f);
    for (const float x : {-0.42f, 0.42f}) box(c.root, {x, 0.04f, 0}, {0.14f, 0.08f, 0.74f}, seal, 0.8f, 0.0f);
    c.lid = m_world.create(Transform{{0, 0.58f, 0.39f}, quat(1, 0, 0, 0), vec3(1.0f)});
    m_world.setParent(c.lid, c.root, false);
    box(c.lid, {0, 0.11f, -0.39f}, {1.20f, 0.22f, 0.80f}, shell, 0.55f, 0.0f);
    for (const float x : {-0.42f, 0.42f}) box(c.lid, {x, 0.0f, -0.80f}, {0.10f, 0.20f, 0.03f}, seal, 0.5f, 0.4f); // latches
    // The lamp stays on the tub, so it is still in view under a raised lid.
    box(c.root, {0, 0.40f, -0.405f}, {0.30f, 0.10f, 0.02f}, seal, 0.6f, 0.0f);
    c.lamp = box(c.root, {0, 0.40f, -0.42f}, {0.20f, 0.045f, 0.02f}, color::hex(0x8d9092), 0.3f, 0.0f);
    shine(c);
    dress(c);
}

// The robot lies there itself and is what you see. This is only the light of a core, and a body where nothing is left.
// A part of a wreck: a box, or a model if there is one.
Entity Loot::addBox(const Case& c, const vec3& at, const vec3& size, const quat& turn, u32 colour) {
    Material m;
    m.color = vec4(color::hex(colour), 1.0f);
    m.roughness = 0.5f;
    m.metallic = 0.5f;
    const Entity e = m_world.create(Transform{at, turn, size});
    m_world.add<MeshRenderer>(e, m_art.cube, m);
    m_world.setParent(e, c.root, false);
    return e;
}

Entity Loot::addModel(const Case& c, const std::string& name, const Transform& where) {
    const Prop* prop = m_art.props ? m_art.props->find(name) : nullptr;
    if (!prop) return kNullEntity;
    const Entity root = m_world.create(where);
    for (const PropPart& p : prop->parts) {
        const Entity e = m_world.create(Transform::fromMatrix(p.rest));
        Material m = p.material;
        if (p.name.starts_with("glow")) m.emissiveIntensity = kCoreShine;
        m_world.add<MeshRenderer>(e, p.mesh, m);
        m_world.setParent(e, root, false);
    }
    m_world.setParent(root, c.root, false);
    return root;
}

void Loot::buildWreck(Case& c) {
    if (!m_art.cube) return;
    const vec3 half = halfOf(c);
    // On its side, with a skid and the torn duct on the ground.
    if (c.body && addModel(c, "wreck_" + c.machine, Transform{{0.0f, 0.07f, 0.0f}, glm::angleAxis(0.4f, vec3(0, 0, 1)) * glm::angleAxis(-0.07f, math::kRight)}) == kNullEntity) {
        const quat tilt = glm::angleAxis(0.35f, math::kForward); // STAND-IN: a hull and a torn plate
        addBox(c, {0.0f, half.y * 0.55f, 0.0f}, {half.x * 1.1f, half.y * 1.0f, half.z * 1.3f}, tilt, 0x30363a);
        addBox(c, {half.x * 0.7f, half.y * 0.2f, -half.z * 0.2f}, {half.x * 0.7f, 0.04f, half.z * 0.7f}, glm::angleAxis(0.25f, math::kRight), 0xcfcdc4);
    }
    dress(c);
}

// The core lies on top of its wreck, larger than it is.
void Loot::showCore(Case& c) {
    if (!m_art.cube) return;
    const vec3 half = halfOf(c);
    const Transform on{{0.0f, half.y * 1.1f, 0.0f}, glm::angleAxis(0.35f, glm::normalize(vec3(1, 0, 1))), vec3(1.5f)};
    c.lamp = addModel(c, "item_" + machineOf(c)->core, on);
    if (c.lamp == kNullEntity) c.lamp = addBox(c, on.position, vec3(0.1f + 0.25f * half.y), on.rotation, 0x2a2438);
    PointLightComponent light;
    light.color = color::hex(kCoreGlow);
    light.intensity = 2.5f;
    light.radius = 6.0f;
    light.offset = vec3(0.0f);
    light.castShadows = false;
    const Entity glow = m_world.create(Transform{{0.0f, half.y * 2.0f + 0.4f, 0.0f}, quat(1, 0, 0, 0), vec3(1.0f)});
    m_world.setParent(glow, c.root, false);
    m_world.add<PointLightComponent>(glow, light);
    c.glow = glow;
}

const Machine* Loot::machineOf(const Case& c) const {
    const auto found = m_data.machines.find(c.machine);
    return found == m_data.machines.end() ? nullptr : &found->second;
}
vec3 Loot::halfOf(const Case& c) const {
    const Machine* m = machineOf(c);
    return m ? m->half : pieceKind(c.piece).half;
}
float Loot::timeFor(const Case& c) const {
    const Machine* m = machineOf(c);
    return m ? m->openTime : m_data.rules.openTime;
}
bool Loot::holdsCore(const Case& c) const {
    return !c.machine.empty() && std::any_of(c.holds.slots.begin(), c.holds.slots.end(), [&](const Stack& s) {
        const ItemDef* d = s.empty() ? nullptr : m_data.find(s.item);
        return d && d->kind == ItemKind::Core;
    });
}

// The lid and its latches turn together about the hinge, each door about its own; the lamp stays on the tub, so it is
// still in view under a raised lid.
bool Loot::fromModel(Case& c, const Prop& model) {
    if (model.parts.empty()) return false;
    const auto hinge = [&](const char* name) -> Entity {
        const auto p = std::find_if(model.parts.begin(), model.parts.end(), [&](const PropPart& part) { return part.name == name; });
        if (p == model.parts.end()) return kNullEntity;
        const Entity e = m_world.create(Transform{vec3(p->rest[3])});
        m_world.setParent(e, c.root, false);
        return e;
    };
    c.lid = hinge("lid");
    c.doors = {hinge("door_L"), hinge("door_R")};
    for (const PropPart& p : model.parts) {
        const Entity on = p.name == "door_L" ? c.doors[0] : p.name == "door_R" ? c.doors[1] : p.name == "lid" || p.name.starts_with("latch") ? c.lid : kNullEntity;
        const bool turns = on != kNullEntity;
        const Entity e = m_world.create(Transform::fromMatrix(turns ? glm::translate(mat4(1.0f), -m_world.get<Transform>(on).position) * p.rest : p.rest));
        m_world.add<MeshRenderer>(e, p.mesh, p.material);
        m_world.setParent(e, turns ? on : c.root, false);
        if (p.name == "lamp") c.lamp = e;
    }
    if (c.lamp != kNullEntity) shine(c);
    return true;
}

void Loot::shine(Case& c) {
    PointLightComponent light;
    light.color = vec3(1.0f);
    light.intensity = 0.9f;
    light.radius = 4.0f;
    light.offset = vec3(0.0f);
    light.castShadows = false;
    const Entity glow = c.glow = m_world.create(Transform{{0, 0.45f, -0.62f}, quat(1, 0, 0, 0), vec3(1.0f)});
    m_world.setParent(glow, c.root, false);
    m_world.add<PointLightComponent>(glow, light);
}

void Loot::show(const vec3& eye, float zoom) {
    constexpr float kFurniture = 110.0f, kItem = 60.0f; // m, PLACEHOLDER
    const auto see = [&](auto&& self, Entity e, bool visible) -> void {
        if (auto* r = m_world.tryGet<MeshRenderer>(e)) r->visible = visible;
        for (const Entity child : m_world.children(e)) self(self, child, visible);
    };
    const auto near = [&](const vec3& at, float far) { return glm::length(at - eye) * zoom < far; };
    for (Case& c : m_cases)
        if (c.root != kNullEntity && c.shown != near(c.spot.position, kFurniture)) see(see, c.root, c.shown = !c.shown);
    for (Item& i : m_ground)
        if (i.entity != kNullEntity && i.shown != near(position(i), kItem)) see(see, i.entity, i.shown = !i.shown);
}

void Loot::dress(Case& c) {
    // The lid: the seal lets go with a jolt, it sticks a moment, and then it swings up.
    const float give = math::saturate(c.lift / 0.12f), swing = math::saturate((c.lift - 0.28f) / 0.72f);
    if (c.lid != kNullEntity) m_world.get<Transform>(c.lid).rotation = glm::angleAxis(math::radians(4.0f * give + 74.0f * swing * swing * (3.0f - 2.0f * swing)), math::kRight);
    for (size_t i = 0; i < c.doors.size(); ++i)
        if (c.doors[i] != kNullEntity) m_world.get<Transform>(c.doors[i]).rotation = glm::angleAxis((i == 0 ? 1.0f : -1.0f) * math::radians(3.0f * give + 97.0f * swing * swing * (3.0f - 2.0f * swing)), math::kUp);
    if (!c.machine.empty()) { // the core shows in it until it is taken out
        const bool core = holdsCore(c);
        if (core && c.lamp == kNullEntity) showCore(c);
        if (c.lamp == kNullEntity) return;
        if (core) m_world.get<PointLightComponent>(c.glow).intensity = 2.5f + 3.0f * c.lift; // its light swells as you get into it
        else for (Entity* e : {&c.lamp, &c.glow}) m_world.destroyWithChildren(std::exchange(*e, kNullEntity));
        return;
    }
    if (c.lamp == kNullEntity) return;
    Material& m = m_world.get<MeshRenderer>(c.lamp).material;
    m.emissive = vec3(1.0f);
    m.emissiveIntensity = c.sealed ? 6.0f : 0.0f; // steady: a white light that pulses is a calm machine
    m_world.get<PointLightComponent>(c.glow).enabled = c.sealed;
}

// --- Things on the ground ---------------------------------------------------------------------

vec3 Loot::position(const Item& i) const { return m_world.get<Transform>(i.entity).position; }

void Loot::spawn(Item& i, const Transform& where, const vec3& velocity) {
    const ItemDef* d = m_data.find(i.stack.item);
    const Look look = lookOf(d ? d->kind : ItemKind::Scrap);
    const float kg = std::max(kgOf(m_data, i.stack), 0.05f);
    Transform t = where;
    const std::optional<Prop> model = propOf(m_art, i.stack.item, i.stack.mods);
    vec3 half(0.5f);
    if (model) half = glm::max(model->bounds.halfExtents(), vec3(0.025f));
    else t.scale = glm::max(look.size * std::cbrt(kg), vec3(0.05f));
    i.entity = m_world.create(t, d ? d->name : i.stack.item);
    if (model) { // about its middle, as the box it falls as
        for (const PropPart& p : model->parts) {
            const Entity e = m_world.create(Transform::fromMatrix(glm::translate(mat4(1.0f), -model->bounds.center()) * p.rest));
            m_world.add<MeshRenderer>(e, p.mesh, p.material);
            m_world.setParent(e, i.entity, false);
        }
    } else if (m_art.cube) {
        Material m;
        m.color = vec4(look.colour, 1.0f);
        m.metallic = look.metallic;
        m.roughness = look.roughness;
        m.emissive = color::hex(kCoreGlow);
        m.emissiveIntensity = look.glow;
        m_world.add<MeshRenderer>(i.entity, m_art.cube, m);
    }
    RigidBody rb = RigidBody::dynamic(kg);
    rb.layer = kLayerDebris;
    rb.collidesWith = kLayerWorld | kLayerDebris;
    rb.friction = 0.8f;
    rb.restitution = 0.05f;
    rb.angularDamping = 0.6f;
    rb.continuous = true; // small ones don't slip through a floor
    m_world.add<RigidBody>(i.entity, rb);
    m_world.add<CollisionShape>(i.entity, CollisionShape::box(half));
    m_physics.sync();
    if (velocity != vec3(0.0f)) m_physics.setLinearVelocity(i.entity, velocity);
}

void Loot::place(const Stack& s, const vec3& at, const vec3& velocity) {
    if (s.empty()) return;
    Item i{s, kNullEntity, at};
    spawn(i, Transform{at}, velocity);
    m_ground.push_back(std::move(i));
}

int Loot::machineBroke(const BrokenMachine& b) {
    const auto found = m_data.machines.find(b.kind);
    if (found == m_data.machines.end() || std::find(m_broken.begin(), m_broken.end(), b.id) != m_broken.end()) return 0;
    m_broken.push_back(b.id);
    Dice dice(m_seed, "machine/" + b.id);
    int n = 0;
    Case c;
    c.name = found->second.name + " wreck";
    c.machine = b.kind;
    c.body = b.gone;
    c.spot = {b.at, b.yaw};
    // A Lark can come apart against a wall or on the water: its wreck lies on the floor below.
    if (const RayHit floor = m_physics.raycast(Ray{b.at + vec3(0, 0.3f, 0), vec3(0, -1, 0)}, 60.0f, kLayerWorld); floor && floor.distance > 0.3f) c.spot.position.y -= floor.distance - 0.3f;
    c.holds.slots.assign(std::max(found->second.parts.size() + 1, static_cast<size_t>(kCaseSlots)), {});
    const auto put = [&](const std::string& item, float chance) {
        const float roll = dice.share();
        const ItemDef* d = m_data.find(item);
        const int count = d ? dice.between(d->foundMin, d->foundMax) : 0; // drawn either way, so one chance doesn't shift the next
        if (d && roll < chance) c.holds.slots[static_cast<size_t>(n++)] = {item, count};
    };
    put(found->second.core, found->second.coreChance); // the first thing you see
    for (const Salvage& s : found->second.parts) put(s.item, s.chance);
    if (n == 0 && !found->second.parts.empty()) put(found->second.parts.front().item, 2.0f); // nobody searches one for nothing
    build(c);
    m_cases.push_back(std::move(c));
    return n;
}

void Loot::pickUp(int index) {
    Item& i = m_ground[static_cast<size_t>(index)];
    const ItemDef* d = m_data.find(i.stack.item);
    const int before = i.stack.count, n = pack.bag.add(m_data, i.stack);
    const std::string name = d ? d->name : i.stack.item;
    const vec3 at = position(i);
    if (n == 0) {
        const bool slot = std::any_of(pack.bag.slots.begin(), pack.bag.slots.end(), [](const Stack& s) { return s.empty(); });
        notice = slot ? "Too heavy for the pack: " + name : "No free slot for: " + name;
        events.push_back({LootEvent::Type::NoRoom, at});
        return;
    }
    events.push_back({LootEvent::Type::PickedUp, at});
    notice = n < before ? "Took " + std::to_string(n) + " of " + std::to_string(before) + ": " + name : name + (n > 1 ? " x" + std::to_string(n) : "");
    if (!i.stack.empty()) return;
    m_world.destroyWithChildren(i.entity);
    m_ground.erase(m_ground.begin() + index);
}

// --- Reaching for things ----------------------------------------------------------------------

bool Loot::clear(const vec3& from, const vec3& to, Entity except) const {
    const vec3 d = to - from;
    const float length = glm::length(d);
    if (length < 0.05f) return true;
    const RayHit hit = m_physics.raycast(Ray{from, d / length}, length - 0.03f, kLayerWorld);
    return !hit || hit.entity == except;
}

bool Loot::nearCase(int index) const {
    if (index < 0 || index >= static_cast<int>(m_cases.size())) return false;
    const Case& c = m_cases[static_cast<size_t>(index)];
    // From its nearest side, not its middle.
    const vec3 local = glm::inverse(glm::angleAxis(c.spot.yaw, math::kUp)) * (m_in.feet - c.spot.position);
    const vec3 out = glm::max(glm::abs(local) - halfOf(c), vec3(0.0f));
    return glm::length(vec2(out.x, out.z)) <= m_data.rules.reach && std::abs(local.y) < 1.5f;
}

Loot::Target Loot::find(const LootInput& in) const {
    Target best;
    float least = 1.0e9f;
    const vec3 chest = in.feet + vec3(0, 1.1f, 0);
    // What you look at most directly, with a little for being close.
    const auto weigh = [&](const vec3& at, Target::Type type, int index, Entity body, float more = 0.0f) {
        const vec3 d = at - in.eye;
        const float angle = std::acos(math::clamp(glm::dot(glm::normalize(d + vec3(0, 1.0e-5f, 0)), in.forward), -1.0f, 1.0f));
        const float score = angle + 0.15f * glm::length(vec2(at.x - in.feet.x, at.z - in.feet.z)) + more;
        if (angle > math::radians(55.0f) || score >= least || !clear(chest, at, body)) return;
        least = score;
        best = {type, index};
    };
    for (size_t i = 0; i < m_ground.size(); ++i) {
        const vec3 at = position(m_ground[i]), d = at - in.feet;
        if (glm::length(vec2(d.x, d.z)) <= m_data.rules.reach && d.y > -0.8f && d.y < 2.0f) weigh(at + vec3(0, 0.05f, 0), Target::Type::Item, static_cast<int>(i), m_ground[i].entity);
    }
    for (size_t i = 0; i < m_cases.size() && !in.afloat; ++i)
        if (nearCase(static_cast<int>(i)))
            weigh(m_cases[i].spot.position + vec3(0, m_cases[i].bag ? 0.3f : halfOf(m_cases[i]).y, 0), Target::Type::Case, static_cast<int>(i), m_cases[i].root,
                  m_cases[i].sealed ? 0.0f : 0.25f); // once open it stands back for what lies at its foot
    return best;
}

float Loot::openProgress() const {
    if (m_opening < 0) return 0.0f;
    const Case& c = m_cases[static_cast<size_t>(m_opening)];
    return math::saturate(c.progress / std::max(timeFor(c), 0.01f));
}

void Loot::stopOpening() {
    if (m_opening < 0) return;
    Case& c = m_cases[static_cast<size_t>(m_opening)];
    if (!m_data.rules.keepProgress) c.progress = 0.0f;
    events.push_back({LootEvent::Type::CaseStopped, c.spot.position, m_opening});
    m_opening = -1;
}

void Loot::step(const LootInput& in, float dt) {
    m_in = in;
    pack.fit(m_data); // the numbers can change while you play
    // Nothing is lost for good to a gap in the floor.
    for (Item& i : m_ground)
        if (position(i).y < std::min(i.from.y, 0.0f) + kLost) {
            Transform t = m_world.get<Transform>(i.entity);
            t.position = i.from;
            m_physics.teleport(i.entity, t);
            m_physics.setLinearVelocity(i.entity, vec3(0.0f));
        }
    for (Case& c : m_cases) {
        const bool now = m_opening >= 0 && &c == &m_cases[static_cast<size_t>(m_opening)];
        const bool falls = c.sealed && !now && c.lift > 0.0f;
        if (falls) c.lift = std::max(c.lift - dt / 0.25f, 0.0f); // it falls shut
        if (falls || !c.machine.empty()) dress(c); // the light of a wreck goes out with its core
        // The engine draws 32 lights at a time, and the Flats have more cases than that.
        if (c.glow != kNullEntity) m_world.get<PointLightComponent>(c.glow).enabled = (c.sealed || !c.machine.empty()) && glm::distance(c.spot.position, in.eye) < kGlows;
    }

    if (m_opening >= 0) {
        if (!in.able || in.afloat || !nearCase(m_opening)) stopOpening();
    }
    search(dt);
    m_target = in.able ? find(in) : Target{};
    if (m_opening >= 0) m_target = {Target::Type::Case, m_opening};

    if (m_opening < 0 && in.use && m_target.type == Target::Type::Item) {
        pickUp(m_target.index);
        m_target = {};
        return;
    }
    if (m_opening < 0 && in.use && m_target.type == Target::Type::Case) {
        const Case& c = m_cases[static_cast<size_t>(m_target.index)];
        if (!c.sealed) {
            events.push_back({LootEvent::Type::CaseLooked, c.spot.position, m_target.index});
        } else {
            m_opening = m_target.index;
            events.push_back({LootEvent::Type::CaseStarted, c.spot.position, m_opening});
        }
    }
    if (m_opening < 0) return;
    Case& c = m_cases[static_cast<size_t>(m_opening)];
    c.progress += dt;
    noises.push_back({c.spot.position + vec3(0, 0.5f, 0), c.machine.empty() ? m_data.rules.openNoise : m_data.rules.searchNoise, false, Sound::SupplyCase});
    c.lift = std::max(c.lift, std::min(c.lift + dt / 0.2f, openProgress()));
    dress(c);
    if (c.progress < timeFor(c) - 0.5f * dt) return;
    c.progress = 0.0f;
    c.lift = 1.0f;
    c.sealed = false;
    skipEmpty(c);
    dress(c);
    events.push_back({LootEvent::Type::CaseOpened, c.spot.position, m_opening});
    m_opening = -1;
}

// --- Searching --------------------------------------------------------------------------------

bool Loot::hidden(const Slot& s, int openCase) const {
    if (s.where != Where::Case || openCase < 0 || openCase >= static_cast<int>(m_cases.size())) return false;
    const Case& c = m_cases[static_cast<size_t>(openCase)];
    return s.index >= c.searched && c.holds.valid(s.index) && !c.holds.slots[static_cast<size_t>(s.index)].empty();
}

float Loot::searchProgress(const Case& c) const { return searching(c) ? math::saturate(c.progress / std::max(m_data.rules.itemTime, 0.01f)) : 0.0f; }

void Loot::skipEmpty(Case& c) const {
    while (searching(c) && c.holds.slots[static_cast<size_t>(c.searched)].empty()) ++c.searched;
}

void Loot::search(float dt) {
    if (m_in.looking < 0 || m_in.afloat || !nearCase(m_in.looking)) return;
    Case& c = m_cases[static_cast<size_t>(m_in.looking)];
    if (!searching(c)) return;
    c.progress += dt;
    noises.push_back({c.spot.position + vec3(0, 0.5f, 0), c.machine.empty() ? m_data.rules.openNoise : m_data.rules.searchNoise, false, Sound::SupplyCase});
    if (c.progress < m_data.rules.itemTime - 0.5f * dt) return;
    c.progress = 0.0f;
    events.push_back({LootEvent::Type::ItemFound, c.spot.position, m_in.looking, c.holds.slots[static_cast<size_t>(c.searched)].item});
    ++c.searched;
    skipEmpty(c);
}

// --- Sorting ----------------------------------------------------------------------------------

Store* Loot::store(Where w, int openCase) {
    if (w != Where::Case) return pack.store(w);
    if (!nearCase(openCase) || m_cases[static_cast<size_t>(openCase)].sealed) return nullptr;
    return &m_cases[static_cast<size_t>(openCase)].holds;
}

Stack Loot::at(const Slot& s, int openCase) {
    const Store* from = store(s.where, openCase);
    return from && from->valid(s.index) && !hidden(s, openCase) ? from->slots[static_cast<size_t>(s.index)] : Stack{};
}

int Loot::move(const Slot& from, const Slot& to, int count, int openCase) {
    Store *a = store(from.where, openCase), *b = store(to.where, openCase);
    if (!a || !b || hidden(from, openCase)) return 0;
    if (to.where == Where::Case && searching(m_cases[static_cast<size_t>(openCase)])) return notice = kStillSearching, 0;
    const Stack s = at(from, openCase);
    const int n = wl::move(m_data, *a, from.index, *b, to.index, count);
    if (n > 0 || s.empty()) return n;
    notice = whyNot(m_data, *a, from.index, *b, to.index, count);
    return 0;
}

int Loot::moveAny(const Slot& from, Where to, int count, int openCase) {
    Store *a = store(from.where, openCase), *b = store(to, openCase);
    if (!a || !b || hidden(from, openCase)) return 0;
    if (to == Where::Case && searching(m_cases[static_cast<size_t>(openCase)])) return notice = kStillSearching, 0;
    const Stack s = at(from, openCase);
    const int n = wl::moveAny(m_data, *a, from.index, *b, count);
    if (n == 0 && !s.empty()) {
        const ItemDef* d = m_data.find(s.item);
        notice = std::string(to == Where::Kit ? "No free place for: " : to == Where::Pouch ? "Does not fit the dry pouch: " : to == Where::Pack ? "No room in the pack: " : "No room in there: ") + (d ? d->name : s.item);
    }
    return n;
}

int Loot::drop(const Slot& from, int count, int openCase) {
    Store* a = store(from.where, openCase);
    if (!a || hidden(from, openCase)) return 0;
    const Stack s = a->take(from.index, count);
    if (s.empty()) return 0;
    vec3 way(m_in.forward.x, 0.0f, m_in.forward.z);
    way = glm::length(way) > 0.01f ? glm::normalize(way) : vec3(0, 0, -1);
    const vec3 chest = m_in.feet + vec3(0, 0.9f, 0);
    const RayHit wall = m_physics.raycast(Ray{chest, way}, 1.0f, kLayerWorld);
    const vec3 at = chest + way * (wall ? std::max(wall.distance - 0.3f, 0.0f) : 0.7f);
    place(s, at, wall ? vec3(0.0f) : way * 1.0f);
    events.push_back({LootEvent::Type::Dropped, at});
    return s.count;
}

// --- Saving -----------------------------------------------------------------------------------

Json Loot::save() const {
    Json j;
    j["version"] = kSaveVersion;
    j["seed"] = m_seed;
    j["pack"] = pack.bag.save();
    j["pouch"] = pack.pouch.save();
    j["kit"] = pack.kit.save();
    j["worn"] = pack.worn;
    j["machines"] = m_broken;
    Json& ground = j["ground"] = Json::array();
    for (const Item& i : m_ground) {
        const Transform& t = m_world.get<Transform>(i.entity);
        Json g = toJson(i.stack);
        g["at"] = write(t.position);
        g["turn"] = write(t.rotation);
        g["from"] = write(i.from);
        ground.push_back(std::move(g));
    }
    Json& cases = j["cases"] = Json::array();
    for (const Case& c : m_cases) {
        cases.push_back({{"site", c.site}, {"name", c.name}, {"at", write(c.spot.position)}, {"yaw", c.spot.yaw}, {"sealed", c.sealed},
                         {"bag", c.bag}, {"machine", c.machine}, {"body", c.body}, {"searched", c.searched}, {"size", c.holds.slots.size()}, {"holds", c.holds.save()}});
        if (c.piece != "loot_case") cases.back()["piece"] = c.piece;
    }
    return j;
}

bool Loot::load(const Json& j, std::string* error) {
    struct Lying {
        Item item;
        Transform where;
    };
    Pack read;
    std::vector<Case> cases;
    std::vector<Lying> ground;
    std::vector<std::string> broken;
    u64 seed = 0;
    int lost = 0;
    try {
        const int version = j.at("version").get<int>();
        if (version < 1 || version > kSaveVersion) throw std::runtime_error("it is from another version");
        seed = j.at("seed").get<u64>();
        broken = j.at("machines").get<std::vector<std::string>>();
        read.moreSlots = pack.moreSlots;
        read.moreKg = pack.moreKg;
        if (version > 1) {
            read.worn = j.at("worn").get<bool>();
            read.kit.load(j.at("kit"), m_data, lost);
            if (read.kit.slots.size() != Pack::kKitSlots) throw std::runtime_error("the kit has an odd size");
        }
        read.fit(m_data);
        read.bag.load(j.at("pack"), m_data, lost);
        read.pouch.load(j.at("pouch"), m_data, lost);
        for (const Json& g : j.at("ground")) {
            Lying l;
            l.item.stack = stackFrom(g, m_data, lost);
            l.item.from = readVec(g.at("from"));
            l.where = Transform{readVec(g.at("at")), readQuat(g.at("turn"))};
            if (!l.item.stack.empty()) ground.push_back(std::move(l));
        }
        for (const Json& s : j.at("cases")) {
            Case c;
            c.site = s.at("site").get<std::string>();
            c.name = s.at("name").get<std::string>();
            c.spot = {readVec(s.at("at")), readNumber(s.at("yaw"))};
            c.sealed = s.at("sealed").get<bool>();
            c.bag = s.at("bag").get<bool>();
            if (version > 2) {
                c.machine = s.at("machine").get<std::string>();
                c.body = s.at("body").get<bool>();
                if (!c.machine.empty() && !machineOf(c)) throw std::runtime_error("there is no machine \"" + c.machine + "\"");
            }
            c.piece = pieceKind(s.value("piece", c.piece)).piece;
            const int size = s.at("size").get<int>();
            if (size < 0 || size > 999) throw std::runtime_error("a case has an odd size");
            c.searched = version > 2 ? s.at("searched").get<int>() : c.sealed ? 0 : size;
            if (c.searched < 0 || c.searched > size) throw std::runtime_error("more of a case has been searched than there is");
            c.holds.slots.assign(static_cast<size_t>(size), {});
            c.holds.load(s.at("holds"), m_data, lost);
            if (!c.sealed) skipEmpty(c);
            cases.push_back(std::move(c));
        }
    } catch (const std::exception& e) {
        if (error) *error = std::string("the loot could not be read: ") + e.what();
        return false;
    }
    if (lost > 0) SD_WARN("loot: {} saved stacks are of items that no longer exist, and were left out", lost);
    clearWorld();
    m_seed = seed;
    m_broken = std::move(broken);
    pack = std::move(read);
    for (Case& c : cases) {
        build(c);
        m_cases.push_back(std::move(c));
    }
    for (Lying& l : ground) {
        spawn(l.item, l.where, vec3(0.0f));
        m_ground.push_back(std::move(l.item));
    }
    m_physics.sync();
    return true;
}

} // namespace wl
