#include "scene/ModelParts.h"
#include "animation/Animator.h"
#include "core/Log.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {
constexpr std::string_view kSlot = "slot_", kScar = "scar_", kWreck = "wreck_";

bool glowsAtAll(const Material& m) { return glm::length(m.emissive) > 1.0e-3f && m.emissiveIntensity > 0.0f; }

mat4 worldAt(const World& world, Entity e, float alpha) {
    return alpha < 1.0f ? world.interpolatedWorldMatrix(e, alpha) : world.worldMatrix(e);
}

// The matrix without its scale.
mat4 solid(const mat4& m) {
    mat4 r = m;
    for (int c = 0; c < 3; ++c) {
        const float length = glm::length(vec3(m[c]));
        r[c] = vec4(length > 1.0e-12f ? vec3(m[c]) / length : vec3(mat4(1.0f)[c]), 0.0f);
    }
    if (glm::determinant(mat3(r)) < 0.0f) r[0] = -r[0];
    return r;
}
} // namespace

int detailStep(const DetailSteps& detail, float screenSize, int current) {
    int step = 0;
    for (size_t i = 0; i < detail.steps.size(); ++i) {
        const int next = static_cast<int>(i) + 1;
        const float limit = detail.steps[i] * (current >= next ? 1.1f : 1.0f);
        if (screenSize < limit) step = next;
    }
    return step;
}

struct ModelParts::Fitted {
    std::string slot; // without "slot_"
    ModelParts part;
};

ModelParts::ModelParts() = default;
ModelParts::ModelParts(ModelRef m) : model(std::move(m)) {}
ModelParts::~ModelParts() = default;
ModelParts::ModelParts(const ModelParts& o)
    : model(o.model), detail(o.detail), m_looks(o.m_looks), m_joints(o.m_joints), m_fitted(o.m_fitted), m_only(o.m_only),
      m_frozen(o.m_frozen), m_step(o.m_step) {} // m_resolved points into the model's names: found again when needed
ModelParts::ModelParts(ModelParts&&) noexcept = default;
ModelParts& ModelParts::operator=(const ModelParts& o) {
    if (this != &o) *this = ModelParts(o);
    return *this;
}
ModelParts& ModelParts::operator=(ModelParts&&) noexcept = default;

// --- By name ---------------------------------------------------------------------------

ModelParts::Look& ModelParts::look(std::string_view piece) {
    if (auto it = m_looks.find(piece); it != m_looks.end()) return it->second;
    checkName(piece, false);
    Look fresh;
    fresh.hidden = hidden(piece);
    return m_looks.emplace(std::string(piece), fresh).first->second;
}

const ModelParts::Look* ModelParts::findLook(std::string_view piece) const {
    const auto it = m_looks.find(piece);
    return it == m_looks.end() ? nullptr : &it->second;
}

bool ModelParts::hidden(std::string_view piece) const {
    if (!m_only.empty()) return std::find(m_only.begin(), m_only.end(), piece) == m_only.end();
    if (const Look* l = findLook(piece)) return l->hidden;
    return piece.starts_with(kScar) || piece.starts_with(kWreck);
}

void ModelParts::glow(std::string_view piece, const vec3& colour, float power) {
    Look& l = look(piece);
    l.glows = true;
    l.colour = colour;
    l.power = std::max(power, 0.0f);
}

void ModelParts::clearGlow(std::string_view piece) { look(piece).glows = false; }

ModelParts::Joint& ModelParts::joint(std::string_view node) {
    if (auto it = m_joints.find(node); it != m_joints.end()) return it->second;
    checkName(node, true);
    return m_joints.emplace(std::string(node), Joint{}).first->second;
}

void ModelParts::move(std::string_view node, const Transform& change) { joint(node).change = change; }
void ModelParts::follow(std::string_view node, Entity e) { joint(node).follows = e; }

// Says so once when the model has nothing by that name.
void ModelParts::checkName(std::string_view name, bool node) const {
    if (!model || model->loading || model->parts.empty()) return;
    if (node) {
        if (model->findNode(name) < 0) SD_WARN("ModelParts: '{}' has no node '{}'", model->name, name);
        return;
    }
    const bool found = std::any_of(model->parts.begin(), model->parts.end(), [&](const ModelPart& p) { return parsePartName(p.name).piece == name; }) ||
                       std::any_of(model->lights.begin(), model->lights.end(), [&](const ModelLight& l) { return parsePartName(l.name).piece == name; }) ||
                       model->findNode(std::string(kSlot) + std::string(name)) >= 0;
    if (!found) SD_WARN("ModelParts: '{}' has no piece '{}'", model->name, name);
}

std::vector<std::string> ModelParts::pieces() const {
    resolve();
    std::vector<std::string> out;
    for (const Piece& p : m_resolved.pieces) out.push_back(p.name);
    return out;
}

void ModelParts::resolve() const {
    Resolved& r = m_resolved;
    if (r.model == model.get() && (!model || (r.revision == model->revision && r.parts == model->parts.size()))) return;
    r = {};
    r.model = model.get();
    if (!model) return;
    r.revision = model->revision;
    r.parts = model->parts.size();
    const auto pieceNamed = [&](std::string_view name) {
        for (size_t i = 0; i < r.pieces.size(); ++i)
            if (r.pieces[i].name == name) return static_cast<int>(i);
        return -1;
    };
    for (const ModelPart& part : model->parts) {
        const PartName name = parsePartName(part.name);
        int p = pieceNamed(name.piece);
        if (p < 0) {
            p = static_cast<int>(r.pieces.size());
            r.pieces.push_back({std::string(name.piece), 0.0f, {}});
        }
        Piece& piece = r.pieces[static_cast<size_t>(p)];
        if (glowsAtAll(part.material)) piece.power = std::max(piece.power, part.material.emissiveIntensity);
        if (std::find(piece.steps.begin(), piece.steps.end(), name.lod) == piece.steps.end()) piece.steps.push_back(name.lod);
        r.pieceOf.push_back(p);
        r.names.push_back(name);
    }
    for (Piece& piece : r.pieces) std::sort(piece.steps.begin(), piece.steps.end());
    for (const ModelLight& light : model->lights) r.lightPiece.push_back(pieceNamed(parsePartName(light.name).piece));
    for (const auto& [name, unused] : m_joints) checkName(name, true);
    for (const auto& [name, unused] : m_looks) checkName(name, false);
}

// --- Slots -----------------------------------------------------------------------------

bool ModelParts::fit(std::string_view slot, ModelRef part) {
    if (!part) {
        empty(slot);
        return true;
    }
    if (model && model->findNode(std::string(kSlot) + std::string(slot)) >= 0) {
        for (Fitted& f : m_fitted)
            if (f.slot == slot) {
                f.part = ModelParts(std::move(part));
                return true;
            }
        m_fitted.push_back({std::string(slot), ModelParts(std::move(part))});
        return true;
    }
    for (Fitted& f : m_fitted)
        if (f.part.fit(slot, part)) return true;
    return false;
}

void ModelParts::empty(std::string_view slot) {
    std::erase_if(m_fitted, [&](const Fitted& f) { return f.slot == slot; });
    for (Fitted& f : m_fitted) f.part.empty(slot);
}

const ModelParts* ModelParts::fitted(std::string_view slot) const {
    for (const Fitted& f : m_fitted) {
        if (f.slot == slot) return &f.part;
        if (const ModelParts* inside = f.part.fitted(slot)) return inside;
    }
    return nullptr;
}
ModelParts* ModelParts::fitted(std::string_view slot) { return const_cast<ModelParts*>(std::as_const(*this).fitted(slot)); }

std::vector<std::string> ModelParts::slots() const {
    std::vector<std::string> out;
    if (model)
        for (const ModelNode& n : model->nodes)
            if (n.name.starts_with(kSlot)) out.push_back(n.name.substr(kSlot.size()));
    for (const Fitted& f : m_fitted)
        for (std::string& s : f.part.slots()) out.push_back(std::move(s));
    return out;
}

// From the slot to the origin of the model that is fitted there.
mat4 ModelParts::mountMatrix() const {
    int n = model ? model->findNode("mount") : -1;
    mat4 m(1.0f);
    for (; n >= 0; n = model->nodes[static_cast<size_t>(n)].parent) m = model->nodes[static_cast<size_t>(n)].local * m;
    return glm::inverse(m);
}

// --- Drawing ---------------------------------------------------------------------------

std::vector<mat4> ModelParts::pose(const World& world, Entity root, const mat4& at, float alpha) const {
    if (!model) return {};
    if (m_frozen.size() == model->nodes.size() && !m_frozen.empty()) return m_frozen;
    std::vector<mat4> out(model->nodes.size());
    const Animator* animator = world.valid(root) ? world.registry().try_get<Animator>(root) : nullptr;
    if (animator && (animator->model != model || animator->pose().joints.size() != model->skeleton.joints.size())) animator = nullptr;
    const mat4 back = glm::inverse(at);
    for (size_t i = 0; i < out.size(); ++i) {
        const ModelNode& node = model->nodes[i];
        const auto it = node.name.empty() || m_joints.empty() ? m_joints.end() : m_joints.find(node.name);
        if (it != m_joints.end() && it->second.follows != kNullEntity && world.valid(it->second.follows)) {
            out[i] = back * worldAt(world, it->second.follows, alpha);
            continue;
        }
        mat4 local = animator && node.joint >= 0 ? animator->pose().joints[static_cast<size_t>(node.joint)].matrix() : node.local;
        if (it != m_joints.end()) local = local * it->second.change.matrix();
        out[i] = node.parent >= 0 ? out[static_cast<size_t>(node.parent)] * local : local;
    }
    return out;
}

void ModelParts::collect(const World& world, Entity root, const mat4& at, float alpha, const View& view, Frame& out) {
    if (!model || model->loading) return;
    // How tall a ball around the model is on the screen.
    const vec3 half = model->bounds.halfExtents();
    const float scale = std::max({glm::length(vec3(at[0])), glm::length(vec3(at[1])), glm::length(vec3(at[2]))});
    const float radius = std::max(glm::length(half) * scale, 1.0e-4f);
    const vec3 middle = m_frozen.empty() ? vec3(at * vec4(model->bounds.center(), 1.0f)) : vec3(at[3]);
    const float distance = std::max(glm::distance(middle, view.camera), 1.0e-3f);
    const float size = radius / (distance * std::tan(std::clamp(view.fovY, 0.01f, 3.0f) * 0.5f));
    m_step = detailStep(detail, size, m_step);
    const float range = std::max(detail.lightsFrom - detail.lightsTo, 1.0e-6f);
    const float lights = std::clamp((size - detail.lightsTo) / range, 0.0f, 1.0f);
    // Lights keep who they are from frame to frame; the top bit keeps them apart from entities' own.
    u32 lightId = 0x80000000u | ((static_cast<u32>(entt::to_integral(root)) * 64u) & 0x7fffffffu);
    collectAt(world, root, at, alpha, view, m_step, lights, lightId, out);
}

void ModelParts::collectAt(const World& world, Entity root, const mat4& at, float alpha, const View& view, int step, float lights,
                           u32& lightId, Frame& out) {
    if (!model || model->loading) return;
    m_step = step;
    resolve();
    const std::vector<mat4> nodes = pose(world, root, at, alpha);
    const bool loose = !m_only.empty();
    std::vector<char> gone(m_resolved.pieces.size());
    std::vector<const Look*> looks(m_resolved.pieces.size());
    for (size_t i = 0; i < gone.size(); ++i) {
        const std::string& name = m_resolved.pieces[i].name;
        gone[i] = hidden(name) || (!loose && std::any_of(m_fitted.begin(), m_fitted.end(), [&](const Fitted& f) { return f.slot == name; }));
        looks[i] = findLook(name);
    }

    int skin = -1;
    for (size_t i = 0; i < model->parts.size(); ++i) {
        const auto p = static_cast<size_t>(m_resolved.pieceOf[i]);
        if (gone[p]) continue;
        const Piece& piece = m_resolved.pieces[p];
        const PartName& name = m_resolved.names[i];
        int wanted = piece.steps.front(); // the simplest version it has that is not simpler than asked for
        for (const int s : piece.steps)
            if (s <= step) wanted = s;
        if (name.lod != wanted || name.lod > step || (name.detail && step > 0)) continue;

        const ModelPart& part = model->parts[i];
        Draw draw{&part, at * part.transform, part.material, -1};
        Material& m = draw.material;
        m.color *= view.tint;
        if (name.detail) m.castShadows = false;
        const Look* l = looks[p];
        if (l) m.color *= vec4(l->tint, 1.0f);
        if (glowsAtAll(part.material) && (loose || (l && l->glows))) {
            const vec3 colour = loose ? part.material.emissive : l->colour;
            const float power = loose ? 0.0f : l->power;
            m.emissive = colour;
            m.emissiveIntensity = power;
            // The lens too: an amber lamp turned red must not look amber, and one that is off is dark.
            m.color = vec4(colour * std::clamp(0.12f + 0.2f * power, 0.0f, 1.0f), m.color.a);
        }
        if (part.bends) {
            if (skin < 0) {
                skin = static_cast<int>(out.skins.size());
                std::vector<mat4>& matrices = out.skins.emplace_back(model->skeleton.joints.size(), mat4(1.0f));
                for (size_t j = 0; j < matrices.size(); ++j)
                    if (model->jointNodes[j] >= 0) matrices[j] = nodes[static_cast<size_t>(model->jointNodes[j])] * model->skeleton.joints[j].inverseBind;
            }
            draw.at = at;
            draw.skin = skin;
        } else if (part.node >= 0) {
            draw.at = at * nodes[static_cast<size_t>(part.node)] * part.offset;
        }
        out.draws.push_back(std::move(draw));
    }

    for (size_t i = 0; i < model->lights.size(); ++i) {
        const ModelLight& light = model->lights[i];
        const u32 id = lightId++;
        const int p = m_resolved.lightPiece[i];
        if (loose || lights <= 0.0f || (p >= 0 && gone[static_cast<size_t>(p)])) continue;
        PointLight l = light.light;
        if (p >= 0) {
            const Look* look = looks[static_cast<size_t>(p)];
            const float power = m_resolved.pieces[static_cast<size_t>(p)].power;
            if (look && look->glows) {
                l.color = look->colour;
                l.intensity *= look->power / (power > 0.0f ? power : 1.0f);
            }
        }
        l.intensity *= lights;
        if (l.intensity <= 0.0f) continue;
        const mat4 where = at * nodes[static_cast<size_t>(light.node)];
        l.position = vec3(where[3]);
        l.direction = glm::normalize(-vec3(solid(where)[2]));
        l.id = id;
        out.lights.push_back(l);
    }

    if (loose) return;
    for (Fitted& f : m_fitted) {
        const int slot = model->findNode(std::string(kSlot) + f.slot);
        if (slot < 0 || hidden(f.slot) || !f.part.model || f.part.model->loading) continue;
        f.part.collectAt(world, kNullEntity, at * nodes[static_cast<size_t>(slot)] * f.part.mountMatrix(), alpha, view, step, lights, lightId, out);
    }
}

bool ModelParts::nodeMatrix(const World& world, Entity root, const mat4& at, float alpha, std::string_view node, mat4& out) const {
    if (!model || model->loading) return false;
    const std::vector<mat4> nodes = pose(world, root, at, alpha);
    for (const Fitted& f : m_fitted) {
        const int slot = model->findNode(std::string(kSlot) + f.slot);
        if (slot < 0) continue;
        if (f.part.nodeMatrix(world, kNullEntity, at * nodes[static_cast<size_t>(slot)] * f.part.mountMatrix(), alpha, node, out)) return true;
    }
    const int n = model->findNode(node);
    if (n < 0) return false;
    out = at * nodes[static_cast<size_t>(n)];
    return true;
}

mat4 nodeWorldMatrix(const World& world, Entity e, std::string_view node, float alpha) {
    if (!world.valid(e)) return mat4(1.0f);
    const mat4 at = worldAt(world, e, alpha);
    mat4 out = at;
    const ModelRenderer* renderer = world.registry().try_get<ModelRenderer>(e);
    if (const ModelParts* parts = world.registry().try_get<ModelParts>(e); parts && parts->model) parts->nodeMatrix(world, e, at, alpha, node, out);
    else if (renderer && renderer->model) ModelParts(renderer->model).nodeMatrix(world, e, at, alpha, node, out);
    return out;
}

// --- Coming apart ----------------------------------------------------------------------

struct ModelPartsBreak {
    static Loose run(World& world, Entity machine, std::span<const std::string> names) {
        if (!world.valid(machine)) return {};
        ModelParts* parts = world.tryGet<ModelParts>(machine);
        const ModelRenderer* renderer = world.tryGet<ModelRenderer>(machine);
        if (!parts) return {};
        if (!parts->model && renderer) parts->model = renderer->model;
        if (!parts->model || parts->model->loading) return {};
        const Model& model = *parts->model;
        parts->resolve();

        ModelParts loose(parts->model);
        if (parts->m_only.empty()) {
            for (const std::string& name : names)
                if (!parts->hidden(name) && std::any_of(parts->m_resolved.pieces.begin(), parts->m_resolved.pieces.end(),
                                                        [&](const ModelParts::Piece& p) { return p.name == name; }))
                    loose.m_only.push_back(name);
        }
        if (loose.m_only.empty()) return {};

        // The box of the first piece, in the axes of the node its first part hangs on.
        std::vector<mat4> rest(model.nodes.size());
        for (size_t i = 0; i < rest.size(); ++i)
            rest[i] = model.nodes[i].parent >= 0 ? rest[static_cast<size_t>(model.nodes[i].parent)] * model.nodes[i].local : model.nodes[i].local;
        int carrier = -1;
        AABB box;
        for (size_t i = 0; i < model.parts.size(); ++i) {
            const ModelPart& part = model.parts[i];
            const PartName& name = parts->m_resolved.names[i];
            if (name.piece != loose.m_only.front() || name.lod != 0 || part.node < 0) continue;
            const bool first = carrier < 0;
            if (first) carrier = part.node;
            const mat4 toCarrier = glm::inverse(rest[static_cast<size_t>(carrier)]) * rest[static_cast<size_t>(part.node)] * part.offset;
            const AABB b = geom::transformBounds(part.bounds, toCarrier);
            box = first ? b : AABB{glm::min(box.min, b.min), glm::max(box.max, b.max)};
        }
        if (carrier < 0) return {};

        const mat4 at = world.worldMatrix(machine);
        const std::vector<mat4> nodes = parts->pose(world, machine, at, 1.0f);
        const mat4 node = at * nodes[static_cast<size_t>(carrier)];
        mat4 middle = solid(node);
        middle[3] = node * vec4(box.center(), 1.0f);
        const Transform where = Transform::fromMatrix(middle);
        const mat4 fromWorld = glm::inverse(where.matrix()) * at;
        loose.m_frozen = nodes;
        for (mat4& m : loose.m_frozen) m = fromWorld * m;
        loose.detail = parts->detail;
        for (const std::string& name : loose.m_only)
            if (const auto* l = parts->findLook(name)) loose.m_looks[name].tint = l->tint;

        Loose out;
        out.size = (box.max - box.min) * vec3(glm::length(vec3(node[0])), glm::length(vec3(node[1])), glm::length(vec3(node[2])));
        const vec4 tint = renderer ? renderer->tint : vec4(1.0f);
        for (const std::string& name : loose.m_only) {
            parts->hide(name);
            const std::string scar = std::string(kScar) + name;
            for (const ModelParts::Piece& p : parts->m_resolved.pieces)
                if (p.name == scar) {
                    parts->show(scar);
                    break;
                }
        }
        // Adding components can move `parts` and `renderer`: not used from here on.
        out.entity = world.create(where, loose.m_only.front());
        const ModelRef shared = loose.model;
        world.add<ModelRenderer>(out.entity, ModelRenderer{shared, tint});
        world.add<ModelParts>(out.entity, std::move(loose));
        return out;
    }
};

Loose breakOff(World& world, Entity machine, std::span<const std::string> pieces) { return ModelPartsBreak::run(world, machine, pieces); }
Loose breakOff(World& world, Entity machine, std::string_view piece) {
    const std::string name(piece);
    return ModelPartsBreak::run(world, machine, std::span(&name, 1));
}

} // namespace sd
