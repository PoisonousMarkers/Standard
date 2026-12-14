#include "scene/Reflection.h"
#include "animation/Animator.h"
#include "render/Model.h"
#include "core/Log.h"
#include "physics/PhysicsComponents.h"
#include "render/MeshLibrary.h"
#include "scene/Components.h"
#include "scripting/Script.h"
#include <charconv>
#include <cmath>
#include <nlohmann/json.hpp>

namespace sd {

// --- JSON building blocks -----------------------------------------------------------

Json toJson(float v) {
    if (!std::isfinite(v)) return 0; // JSON has no NaN / infinity
    // Going through double directly would print 0.1f as 0.10000000149011612.
    // The shortest text that reads back as the same float keeps files tidy.
    char buf[32];
    auto res = std::to_chars(buf, buf + sizeof(buf), v);
    return Json::parse(buf, res.ptr, nullptr, false);
}

namespace {
template <typename V> Json floatsToJson(const V& v, int count) {
    Json j = Json::array();
    for (int i = 0; i < count; ++i) j.push_back(toJson(v[i]));
    return j;
}

template <typename V> bool floatsFromJson(const Json& j, V& out, int count) {
    if (!j.is_array() || j.size() != static_cast<size_t>(count)) return false;
    for (const Json& e : j)
        if (!e.is_number()) return false;
    for (int i = 0; i < count; ++i) out[i] = j[static_cast<size_t>(i)].get<float>();
    return true;
}
} // namespace

Json toJson(const vec2& v) { return floatsToJson(v, 2); }
Json toJson(const vec3& v) { return floatsToJson(v, 3); }
Json toJson(const vec4& v) { return floatsToJson(v, 4); }
Json toJson(const quat& v) { return floatsToJson(vec4(v.x, v.y, v.z, v.w), 4); }

bool fromJson(const Json& j, float& out) {
    if (!j.is_number()) return false;
    out = j.get<float>();
    return true;
}
bool fromJson(const Json& j, vec2& out) { return floatsFromJson(j, out, 2); }
bool fromJson(const Json& j, vec3& out) { return floatsFromJson(j, out, 3); }
bool fromJson(const Json& j, vec4& out) { return floatsFromJson(j, out, 4); }
bool fromJson(const Json& j, quat& out) {
    vec4 v;
    if (!floatsFromJson(j, v, 4)) return false;
    out = quat(v.w, v.x, v.y, v.z); // glm's constructor takes w first
    return true;
}

// --- Fields <-> JSON ------------------------------------------------------------------

namespace {

Json meshToJson(const MeshRef& mesh, const SerializeContext& ctx) {
    if (!mesh) return "";
    static bool warnedNoLibrary = false;
    static bool warnedUnnamed = false;
    if (!ctx.meshes) {
        if (!warnedNoLibrary) SD_WARN("Scene save: no MeshLibrary given, mesh references are saved empty");
        warnedNoLibrary = true;
        return "";
    }
    std::string name = ctx.meshes->nameOf(mesh.get());
    if (name.empty() && !warnedUnnamed) {
        SD_WARN("Scene save: a mesh isn't in the MeshLibrary and is saved empty (MeshLibrary::add gives it a name)");
        warnedUnnamed = true;
    }
    return name;
}

Json fieldToJson(const Field& f, const void* c, const SerializeContext& ctx) {
    const void* p = f.ptr(c);
    switch (f.type) {
    case FieldType::Bool: return *static_cast<const bool*>(p);
    case FieldType::Int: return *static_cast<const int*>(p);
    case FieldType::Float: return toJson(*static_cast<const float*>(p));
    case FieldType::String: return *static_cast<const std::string*>(p);
    case FieldType::Vec2: return toJson(*static_cast<const vec2*>(p));
    case FieldType::Vec3: return toJson(*static_cast<const vec3*>(p));
    case FieldType::Vec4: return toJson(*static_cast<const vec4*>(p));
    case FieldType::Quat: return toJson(*static_cast<const quat*>(p));
    case FieldType::Entity: {
        Entity e = *static_cast<const Entity*>(p);
        if (e == kNullEntity) return nullptr;
        return entt::to_integral(e);
    }
    case FieldType::Mesh: return meshToJson(*static_cast<const MeshRef*>(p), ctx);
    case FieldType::Enum: {
        // By name when there is one, so reordering the enum doesn't break files.
        int v = f.enumValue(c);
        if (v >= 0 && static_cast<size_t>(v) < f.enumNames.size()) return f.enumNames[static_cast<size_t>(v)];
        return v;
    }
    case FieldType::StringList: return *static_cast<const std::vector<std::string>*>(p);
    }
    return nullptr;
}

// Returns false (leaving the field at its current value) if the JSON doesn't fit.
bool fieldFromJson(const Field& f, void* c, const Json& j, const SerializeContext& ctx) {
    void* p = f.ptr(c);
    switch (f.type) {
    case FieldType::Bool:
        if (!j.is_boolean()) return false;
        *static_cast<bool*>(p) = j.get<bool>();
        return true;
    case FieldType::Int:
        if (!j.is_number_integer()) return false;
        *static_cast<int*>(p) = j.get<int>();
        return true;
    case FieldType::Float: return fromJson(j, *static_cast<float*>(p));
    case FieldType::String:
        if (!j.is_string()) return false;
        *static_cast<std::string*>(p) = j.get<std::string>();
        return true;
    case FieldType::Vec2: return fromJson(j, *static_cast<vec2*>(p));
    case FieldType::Vec3: return fromJson(j, *static_cast<vec3*>(p));
    case FieldType::Vec4: return fromJson(j, *static_cast<vec4*>(p));
    case FieldType::Quat: return fromJson(j, *static_cast<quat*>(p));
    case FieldType::Entity:
        if (j.is_null()) {
            *static_cast<Entity*>(p) = kNullEntity;
            return true;
        }
        if (!j.is_number_unsigned()) return false;
        *static_cast<Entity*>(p) = ctx.resolve(static_cast<Entity>(j.get<std::underlying_type_t<Entity>>()));
        return true;
    case FieldType::Mesh: {
        if (!j.is_string()) return false;
        std::string name = j.get<std::string>();
        MeshRef mesh;
        if (!name.empty()) {
            if (ctx.meshes) mesh = ctx.meshes->get(name);
            if (!mesh) SD_WARN("Scene load: unknown mesh '{}'", name);
        }
        *static_cast<MeshRef*>(p) = std::move(mesh);
        return true;
    }
    case FieldType::Enum:
        if (j.is_string()) {
            std::string name = j.get<std::string>();
            for (size_t i = 0; i < f.enumNames.size(); ++i) {
                if (f.enumNames[i] == name) {
                    f.setEnumValue(c, static_cast<int>(i));
                    return true;
                }
            }
            return false;
        }
        if (!j.is_number_integer()) return false;
        f.setEnumValue(c, j.get<int>());
        return true;
    case FieldType::StringList: {
        if (!j.is_array()) return false;
        std::vector<std::string> list;
        for (const Json& e : j) {
            if (!e.is_string()) return false;
            list.push_back(e.get<std::string>());
        }
        *static_cast<std::vector<std::string>*>(p) = std::move(list);
        return true;
    }
    }
    return false;
}

} // namespace

void fieldsToJson(const ComponentInfo& info, const void* c, Json& out, const SerializeContext& ctx) {
    out = Json::object();
    for (const Field& f : info.fields) out[f.name] = fieldToJson(f, c, ctx);
}

// Missing keys keep the default value, so adding a field doesn't break old files.
void fieldsFromJson(const ComponentInfo& info, void* c, const Json& in, const SerializeContext& ctx) {
    if (!in.is_object()) {
        SD_WARN("Scene load: component '{}' should be a JSON object", info.name);
        return;
    }
    for (const Field& f : info.fields) {
        auto it = in.find(f.name);
        if (it == in.end()) continue;
        if (!fieldFromJson(f, c, *it, ctx))
            SD_WARN("Scene load: {}.{} has an unexpected value {}, keeping the default", info.name, f.name,
                    it->dump(-1, ' ', false, Json::error_handler_t::replace));
    }
}


void detail::copyViaJson(const ComponentInfo& info, World& world, Entity from, Entity to) {
    const void* src = info.get(world, from);
    if (!src) return;
    SerializeContext ctx; // entity references are kept as they are
    Json j;
    info.toJson(src, j, ctx);
    info.remove(world, to); // start from a default-constructed component
    info.fromJson(info.add(world, to), j, ctx);
}

// --- Registry -----------------------------------------------------------------------

const Field* ComponentInfo::findField(std::string_view fieldName) const {
    for (const Field& f : fields)
        if (f.name == fieldName) return &f;
    return nullptr;
}

const ComponentInfo* ComponentRegistry::find(std::string_view name) const {
    for (const ComponentInfo& c : m_infos)
        if (c.name == name) return &c;
    return nullptr;
}

const ComponentInfo* ComponentRegistry::find(entt::id_type typeId) const {
    for (const ComponentInfo& c : m_infos)
        if (c.typeId == typeId) return &c;
    return nullptr;
}

ComponentInfo& ComponentRegistry::add(std::string name, entt::id_type typeId) {
    if (const ComponentInfo* other = find(name); other && other->typeId != typeId)
        SD_WARN("sd::reflect: two different components are both named '{}'; the first one wins in scene files", name);

    ComponentInfo* info = nullptr;
    for (ComponentInfo& c : m_infos)
        if (c.typeId == typeId) info = &c;
    if (!info) info = &m_infos.emplace_back();

    *info = ComponentInfo{}; // registering again starts from scratch, in the same place
    info->name = std::move(name);
    info->typeId = typeId;
    info->toJson = [info](const void* c, Json& out, const SerializeContext& ctx) { fieldsToJson(*info, c, out, ctx); };
    info->fromJson = [info](void* c, const Json& in, const SerializeContext& ctx) { fieldsFromJson(*info, c, in, ctx); };
    return *info;
}

ComponentRegistry& components() {
    static ComponentRegistry registry;
    if (!registry.m_builtinsRegistered) {
        registry.m_builtinsRegistered = true; // first: registering calls components() again
        registerBuiltinComponents();
    }
    return registry;
}

void registerBuiltinComponents() {
    static bool done = false;
    if (done) return;
    done = true;

    reflect<Name>("Name").field("Value", &Name::value);

    // Every entity has one, so it is neither offered nor removable.
    reflect<Transform>("Transform")
        .hidden()
        .notRemovable()
        .field("Position", &Transform::position, {.speed = 0.05f})
        .field("Rotation", &Transform::rotation, {.hint = Hint::Angle})
        .field("Scale", &Transform::scale, {.speed = 0.05f});

    // Set by dragging in the hierarchy panel (World::setParent refuses cycles).
    reflect<Parent>("Parent").hidden().field("Entity", &Parent::value);

    // Set by reordering in the hierarchy panel (World::setSiblingIndex).
    reflect<SiblingIndex>("SiblingIndex").hidden().field("Value", &SiblingIndex::value);

    // Set by the editor's prefab commands; shown as the prefab header in the inspector.
    // Parts and overrides are saved as lists; their entity ids are fixed up like any other.
    reflect<PrefabInstance>("PrefabInstance")
        .hidden()
        .field("Source", &PrefabInstance::source)
        .json(
            [](const PrefabInstance& p, Json& out, const SerializeContext&) {
                out["Source"] = p.source;
                if (!p.parts.empty()) {
                    Json parts = Json::array();
                    for (const PrefabPart& part : p.parts)
                        parts.push_back(Json{{"Path", part.path},
                                             {"Entity", part.entity == entt::null ? Json(nullptr) : Json(entt::to_integral(part.entity))}});
                    out["Parts"] = std::move(parts);
                }
                if (!p.overrides.empty()) {
                    Json list = Json::array();
                    for (const PrefabOverride& o : p.overrides) {
                        Json value = Json::parse(o.value, nullptr, false);
                        if (value.is_discarded()) value = o.value;
                        list.push_back(Json{{"Target", o.target}, {"Component", o.component}, {"Key", o.key}, {"Value", std::move(value)}});
                    }
                    out["Overrides"] = std::move(list);
                }
            },
            [](PrefabInstance& p, const Json& in, const SerializeContext& ctx) {
                if (!in.is_object()) return;
                if (auto it = in.find("Source"); it != in.end() && it->is_string()) p.source = it->get<std::string>();
                p.parts.clear();
                if (auto it = in.find("Parts"); it != in.end() && it->is_array())
                    for (const Json& j : *it) {
                        if (!j.is_object()) continue;
                        PrefabPart part;
                        part.path = j.value("Path", std::string());
                        if (auto e = j.find("Entity"); e != j.end() && e->is_number_unsigned())
                            part.entity = ctx.resolve(static_cast<Entity>(e->get<std::underlying_type_t<Entity>>()));
                        if (part.entity != entt::null) p.parts.push_back(std::move(part));
                    }
                p.overrides.clear();
                if (auto it = in.find("Overrides"); it != in.end() && it->is_array())
                    for (const Json& j : *it) {
                        if (!j.is_object()) continue;
                        PrefabOverride o;
                        o.target = j.value("Target", std::string());
                        o.component = j.value("Component", std::string());
                        o.key = j.value("Key", std::string());
                        Json value = j.contains("Value") ? j["Value"] : Json(nullptr);
                        // A reference to an entity outside the instance follows the scene's ids.
                        if (value.is_object() && value.contains("$entity") && value["$entity"].is_number_unsigned()) {
                            const Entity mapped = ctx.resolve(static_cast<Entity>(value["$entity"].get<std::underlying_type_t<Entity>>()));
                            value = mapped == entt::null ? Json(nullptr) : Json{{"$entity", entt::to_integral(mapped)}};
                        }
                        o.value = value.dump();
                        if (!o.component.empty()) p.overrides.push_back(std::move(o));
                    }
            });

    reflect<MeshRenderer>("MeshRenderer")
        .category("Rendering")
        .field("Mesh", &MeshRenderer::mesh)
        .field("Color", [](MeshRenderer& m) -> vec4& { return m.material.color; }, {.hint = Hint::Color})
        .field("Emissive", [](MeshRenderer& m) -> vec3& { return m.material.emissive; }, {.hint = Hint::Color})
        .field("Emissive Intensity", [](MeshRenderer& m) -> float& { return m.material.emissiveIntensity; },
               {.min = 0, .max = 100, .speed = 0.05f, .tooltip = "HDR multiplier (flames: 4-20)"})
        .field("Metallic", [](MeshRenderer& m) -> float& { return m.material.metallic; }, {.min = 0, .max = 1, .speed = 0.005f})
        .field("Roughness", [](MeshRenderer& m) -> float& { return m.material.roughness; },
               {.min = 0, .max = 1, .speed = 0.005f, .tooltip = "0 mirror .. 1 matte"})
        .field("Cast Shadows", [](MeshRenderer& m) -> bool& { return m.material.castShadows; })
        .field("Unlit", [](MeshRenderer& m) -> bool& { return m.material.unlit; })
        .field("Visible", &MeshRenderer::visible);

    reflect<PointLightComponent>("PointLight")
        .category("Rendering")
        .field("Color", &PointLightComponent::color, {.hint = Hint::Color})
        .field("Intensity", &PointLightComponent::intensity, {.min = 0, .max = 100, .speed = 0.05f})
        .field("Radius", &PointLightComponent::radius, {.min = 0, .max = 1000, .speed = 0.1f})
        .field("Offset", &PointLightComponent::offset, {.speed = 0.05f, .tooltip = "Relative to the entity"})
        .field("Enabled", &PointLightComponent::enabled)
        .field("Cast Shadows", &PointLightComponent::castShadows)
        .field("Volumetric", &PointLightComponent::volumetric, {.min = 0, .max = 10, .speed = 0.01f, .tooltip = "Glow in volumetric fog (0 = none)"})
        .field("Source Radius", &PointLightComponent::sourceRadius, {.min = 0, .max = 5, .speed = 0.002f, .tooltip = "Emitter size in metres"})
        .field("Spot Angle", &PointLightComponent::spotAngle,
               {.min = 0, .max = 179, .speed = 0.2f, .tooltip = "Full cone angle in degrees; 0 = point light. Shines along the entity's -Z"})
        .field("Spot Softness", &PointLightComponent::spotSoftness, {.min = 0, .max = 1, .speed = 0.005f});

    // The model is saved by its asset path and loaded through ctx.loadModel.
    reflect<ModelRenderer>("ModelRenderer")
        .category("Rendering")
        .field("Tint", &ModelRenderer::tint, {.hint = Hint::Color})
        .field("Visible", &ModelRenderer::visible)
        .json(
            [](const ModelRenderer& m, Json& out, const SerializeContext&) {
                out["Model"] = m.model ? m.model->name : std::string();
                out["Tint"] = toJson(m.tint);
                out["Visible"] = m.visible;
            },
            [](ModelRenderer& m, const Json& in, const SerializeContext& ctx) {
                if (auto it = in.find("Model"); it != in.end() && it->is_string() && !it->get<std::string>().empty()) {
                    std::string path = it->get<std::string>();
                    if (ctx.loadModel) m.model = ctx.loadModel(path);
                    if (!m.model) SD_WARN("ModelRenderer: could not load model '{}'", path);
                }
                if (auto it = in.find("Tint"); it != in.end()) fromJson(*it, m.tint);
                if (auto it = in.find("Visible"); it != in.end() && it->is_boolean()) m.visible = it->get<bool>();
            });

    // Plays clips of the entity's ModelRenderer model (taken on the first update).
    reflect<Animator>("Animator")
        .category("Rendering")
        .field("Speed", &Animator::speed, {.min = -4, .max = 4, .speed = 0.01f, .tooltip = "Playback rate; negative plays backwards"})
        .field("Paused", &Animator::paused)
        .json(
            [](const Animator& a, Json& out, const SerializeContext&) {
                out["Clip"] = a.clip();
                out["Loop"] = a.looping();
                out["Speed"] = toJson(a.speed);
                out["Paused"] = a.paused;
            },
            [](Animator& a, const Json& in, const SerializeContext&) {
                if (auto it = in.find("Speed"); it != in.end()) fromJson(*it, a.speed);
                if (auto it = in.find("Paused"); it != in.end() && it->is_boolean()) a.paused = it->get<bool>();
                bool loop = true;
                if (auto it = in.find("Loop"); it != in.end() && it->is_boolean()) loop = it->get<bool>();
                if (auto it = in.find("Clip"); it != in.end() && it->is_string()) {
                    const std::string clip = it->get<std::string>();
                    if (clip.empty()) a.stop(0.0f);
                    else if (!a.play(clip, 0.0f, loop)) SD_WARN("Animator: the model has no clip '{}'", clip);
                }
            });

    reflect<Collider>("Collider")
        .category("Physics")
        .field("Shape", &Collider::shape, enumNames({"Box", "Sphere"}))
        .field("Half Extents", &Collider::halfExtents, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Box only; multiplied by the entity scale"})
        .field("Radius", &Collider::radius, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Sphere only"})
        .field("Offset", &Collider::offset, {.speed = 0.01f})
        // Layer bits (u32) edited as an int: same bits, and int/unsigned may alias.
        .field("Layer", [](Collider& c) -> int& { return reinterpret_cast<int&>(c.layer); },
               {.tooltip = "Bit flags: 1 default, 2 wall, 4 interactable, 8 trigger"})
        .field("Enabled", &Collider::enabled)
        .field("Is Trigger", &Collider::isTrigger);

    // Rigid-body physics (physics/PhysicsComponents.h). Hull and mesh geometry is
    // built in code and not saved: a loaded ConvexHull / Mesh shape needs it set again.
    reflect<RigidBody>("RigidBody")
        .category("Physics")
        .field("Type", &RigidBody::type, enumNames({"Static", "Dynamic", "Kinematic"}))
        .field("Mass", &RigidBody::mass, {.min = 0, .max = 100000, .speed = 0.05f, .tooltip = "kg; 0 = from the shape volume"})
        .field("Friction", &RigidBody::friction, {.min = 0, .max = 2, .speed = 0.01f})
        .field("Restitution", &RigidBody::restitution, {.min = 0, .max = 1, .speed = 0.01f, .tooltip = "Bounciness"})
        .field("Linear Damping", &RigidBody::linearDamping, {.min = 0, .max = 10, .speed = 0.01f})
        .field("Angular Damping", &RigidBody::angularDamping, {.min = 0, .max = 10, .speed = 0.01f})
        .field("Gravity Scale", &RigidBody::gravityScale, {.speed = 0.01f})
        .field("Is Sensor", &RigidBody::isSensor, {.tooltip = "Reports contacts but collides with nothing"})
        .field("Layer", [](RigidBody& b) -> int& { return reinterpret_cast<int&>(b.layer); },
               {.tooltip = "Bit flags: 1 default, 2 wall, 4 interactable, 8 trigger"})
        .field("Collides With", [](RigidBody& b) -> int& { return reinterpret_cast<int&>(b.collidesWith); },
               {.tooltip = "Mask of layer bits; -1 = everything"})
        .field("Continuous", &RigidBody::continuous, {.tooltip = "Swept collision for small fast bodies"})
        .field("Allow Sleep", &RigidBody::allowSleep)
        .field("Lock Rotation", &RigidBody::lockRotation);

    reflect<CollisionShape>("CollisionShape")
        .category("Physics")
        .field("Type", &CollisionShape::type, enumNames({"Box", "Sphere", "Capsule", "ConvexHull", "Mesh"}))
        .field("Half Extents", &CollisionShape::halfExtents, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Box only; multiplied by the entity scale"})
        .field("Radius", &CollisionShape::radius, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Sphere and capsule"})
        .field("Half Height", &CollisionShape::halfHeight, {.min = 0, .max = 1000, .speed = 0.01f, .tooltip = "Capsule: half the cylinder part"})
        .field("Offset", &CollisionShape::offset, {.speed = 0.01f});

    // Luau script run on the entity (scripting/ScriptEngine.h).
    reflect<Script>("Script").category("Gameplay").field(
        "Path", &Script::path, {.tooltip = "Luau file relative to the assets folder, e.g. scripts/door.luau"});
}

} // namespace sd
