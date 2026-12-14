#pragma once
// Component reflection: describe a component's fields once and the editor can
// show it in the inspector, offer it in "Add Component", and save / load it in
// scene files. Games register their own structs the same way the engine does:
//
//   struct Item {
//       std::string id;
//       float weight = 1.0f;
//       ItemKind kind = ItemKind::Key;      // enum class
//       sd::Entity owner = sd::kNullEntity; // remapped when a scene is loaded or pasted
//   };
//
//   sd::reflect<Item>("Item")
//       .category("Gameplay")
//       .field("Id", &Item::id)
//       .field("Weight", &Item::weight, {.min = 0, .max = 10})
//       .field("Kind", &Item::kind, sd::enumNames({"Key", "Note", "Tool"}))
//       .field("Owner", &Item::owner, {.tooltip = "Who carries it"});
//
// Call it once at startup (before loading scenes). The component must be
// default-constructible. Field types: bool, int, float, std::string, vec2, vec3,
// vec4, quat, Entity, MeshRef, any enum, std::vector<std::string>.
//
// A nested member is reached with a lambda that returns a reference:
//   .field("Color", [](MeshRenderer& m) -> vec4& { return m.material.color; }, {.hint = Hint::Color})
//
// A component whose data doesn't fit fields can save itself (include <nlohmann/json.hpp>):
//   .json([](const Path& p, Json& j, const SerializeContext&) { j["points"] = ...; },
//         [](Path& p, const Json& j, const SerializeContext& ctx) { ... ctx.resolve(savedEntity) ... })
//
// The editor side walks the registry:
//   for (const ComponentInfo& c : components()) {
//       if (void* data = c.get(world, entity))
//           for (const Field& f : c.fields) { switch (f.type) { case FieldType::Float: drag(f.as<float>(data)); ... } }
//   }
#include "math/Math.h"
#include "render/Mesh.h"
#include "scene/World.h"
#include <cassert>
#include <deque>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace sd {

class MeshLibrary;

// Ordered, so files keep fields in registration order.
using Json = nlohmann::ordered_json;

// What Field::ptr points at:
//   Bool bool, Int int, Float float, String std::string, Vec2/3/4 vec2/3/4,
//   Quat quat, Entity sd::Entity, Mesh MeshRef, StringList std::vector<std::string>.
//   Enum: an int or a C++ enum of any size; use enumValue / setEnumValue instead.
enum class FieldType { Bool, Int, Float, String, Vec2, Vec3, Vec4, Quat, Entity, Mesh, Enum, StringList };

enum class Hint {
    None,
    Color,     // vec3 / vec4: colour picker
    Angle,     // float / vec3 in radians, or a quat: edited as degrees
    Multiline, // string: multi-line text box
};

// Optional per-field settings; use designated initializers: {.min = 0, .max = 1}.
struct FieldOptions {
    float min = 0.0f; // the value is limited to [min, max] when min < max
    float max = 0.0f;
    float speed = 0.0f; // drag speed; 0 = the editor's default
    Hint hint = Hint::None;
    // (The "= {}" keep -Wextra quiet when a designated initializer leaves these out.)
    std::string tooltip = {};
    std::vector<std::string> enumNames = {}; // int / enum fields: shown as a list, saved by name
};

// Shorthand for {.enumNames = {...}}; value i is shown (and saved) as names[i].
inline FieldOptions enumNames(std::vector<std::string> names) {
    FieldOptions o;
    o.enumNames = std::move(names);
    return o;
}

namespace detail {
template <typename V>
inline constexpr bool kIsFieldType =
    std::is_same_v<V, bool> || std::is_same_v<V, int> || std::is_same_v<V, float> || std::is_same_v<V, std::string> ||
    std::is_same_v<V, vec2> || std::is_same_v<V, vec3> || std::is_same_v<V, vec4> || std::is_same_v<V, quat> ||
    std::is_same_v<V, MeshRef> || std::is_same_v<V, std::vector<std::string>> || std::is_enum_v<V>;

template <typename V> constexpr FieldType fieldTypeOf() {
    static_assert(kIsFieldType<V>,
                  "sd::reflect: unsupported field type. Supported: bool, int, float, std::string, vec2, vec3, vec4, "
                  "quat, sd::Entity, sd::MeshRef, enums, std::vector<std::string>. "
                  "For anything else give the component custom .json() functions.");
    if constexpr (std::is_same_v<V, bool>) return FieldType::Bool;
    else if constexpr (std::is_same_v<V, int>) return FieldType::Int;
    else if constexpr (std::is_same_v<V, float>) return FieldType::Float;
    else if constexpr (std::is_same_v<V, std::string>) return FieldType::String;
    else if constexpr (std::is_same_v<V, vec2>) return FieldType::Vec2;
    else if constexpr (std::is_same_v<V, vec3>) return FieldType::Vec3;
    else if constexpr (std::is_same_v<V, vec4>) return FieldType::Vec4;
    else if constexpr (std::is_same_v<V, quat>) return FieldType::Quat;
    else if constexpr (std::is_same_v<V, Entity>) return FieldType::Entity; // before is_enum: entt::entity is an enum
    else if constexpr (std::is_same_v<V, MeshRef>) return FieldType::Mesh;
    else if constexpr (std::is_same_v<V, std::vector<std::string>>) return FieldType::StringList;
    else return FieldType::Enum;
}
} // namespace detail

// One reflected member of a component.
struct Field {
    std::string name; // shown in the inspector and used as the JSON key
    FieldType type = FieldType::Float;
    float min = 0.0f;
    float max = 0.0f;
    float speed = 0.0f;
    Hint hint = Hint::None;
    std::string tooltip;
    std::vector<std::string> enumNames;

    bool hasRange() const { return min < max; }

    // Address of the field inside a component instance (see FieldType for the type).
    void* ptr(void* component) const { return access(component); }
    const void* ptr(const void* component) const { return access(const_cast<void*>(component)); }

    // Typed access: float& v = field.as<float>(component);
    template <typename V> V& as(void* component) const {
        assert(type == detail::fieldTypeOf<V>() || (type == FieldType::Enum && std::is_same_v<V, int>));
        return *static_cast<V*>(access(component));
    }

    // Enum fields (FieldType::Enum), whatever the underlying C++ type is.
    int enumValue(const void* component) const { return getEnum(component); }
    void setEnumValue(void* component, int value) const { setEnum(component, value); }

    // Filled in by reflect(); you don't call these directly.
    std::function<void*(void*)> access;
    std::function<int(const void*)> getEnum;
    std::function<void(void*, int)> setEnum;
};

// Passed to every toJson / fromJson.
struct SerializeContext {
    // MeshRef fields are saved as their name in this library and looked up in it on load.
    MeshLibrary* meshes = nullptr;
    // Loads a model by asset path for ModelRenderer (e.g. Renderer::loadModel).
    // Without it models are saved by path but not loaded.
    std::function<Ref<struct Model>(const std::string&)> loadModel = {};
    // Loads a texture by asset path for material maps (e.g. Renderer::loadTexture).
    // Without it texture maps are saved by path but not loaded.
    std::function<Ref<class Texture>(const std::string&, bool srgb)> loadTexture = {};

    // Set by the scene loader: turns an entity id from the file into the entity
    // that was created for it. Custom fromJson functions call resolve().
    std::function<Entity(Entity)> mapEntity = {};
    Entity resolve(Entity saved) const { return mapEntity ? mapEntity(saved) : saved; }
};

// Everything the editor and the scene file need to know about one component type.
struct ComponentInfo {
    std::string name;     // unique; also the key in scene files
    std::string category; // "Add Component" submenu; empty = top level
    entt::id_type typeId = 0; // entt::type_hash<T>::value()
    bool inAddMenu = true;
    bool removable = true;
    bool saved = true;
    std::vector<Field> fields;

    std::function<bool(const World&, Entity)> has;
    std::function<void*(World&, Entity)> get;    // nullptr if the entity doesn't have it
    std::function<void*(World&, Entity)> add;    // default-constructed; returns the existing one if present
    std::function<void(World&, Entity)> remove;
    std::function<void(World&, Entity from, Entity to)> copy; // no-op if `from` doesn't have it

    // Default: every field under its name. Replace with ComponentBuilder::json().
    std::function<void(const void* component, Json& out, const SerializeContext&)> toJson;
    std::function<void(void* component, const Json& in, const SerializeContext&)> fromJson;

    const Field* findField(std::string_view fieldName) const;
};

// All reflected components, in registration order (built-ins first).
//   for (const ComponentInfo& c : components()) ...
//   const ComponentInfo* c = components().find("Item");
class ComponentRegistry {
public:
    const std::deque<ComponentInfo>& all() const { return m_infos; }
    auto begin() const { return m_infos.begin(); }
    auto end() const { return m_infos.end(); }
    size_t size() const { return m_infos.size(); }

    const ComponentInfo* find(std::string_view name) const;
    const ComponentInfo* find(entt::id_type typeId) const;
    template <typename T> const ComponentInfo* find() const { return find(entt::type_hash<T>::value()); }

    // Used by reflect(). Registering a type again replaces its description.
    ComponentInfo& add(std::string name, entt::id_type typeId);

private:
    friend ComponentRegistry& components();
    std::deque<ComponentInfo> m_infos; // deque: references stay valid as it grows
    bool m_builtinsRegistered = false;
};

// The global registry. The built-in components are registered on first use.
ComponentRegistry& components();

// Name, Transform, Parent, MeshRenderer, ModelRenderer, Animator, PointLight, ParticleEmitter,
// Collider, RigidBody, CollisionShape, Script. Safe to call more than once.
void registerBuiltinComponents();

// Building blocks for custom json() functions (the built-in field types use them
// too). Floats are written in their shortest exact form (0.1, not 0.10000000149);
// vectors as [x, y, z]; quats as [x, y, z, w]. fromJson returns false and leaves
// `out` alone if the JSON has the wrong shape.
Json toJson(float v);
Json toJson(const vec2& v);
Json toJson(const vec3& v);
Json toJson(const vec4& v);
Json toJson(const quat& v);
bool fromJson(const Json& j, float& out);
bool fromJson(const Json& j, vec2& out);
bool fromJson(const Json& j, vec3& out);
bool fromJson(const Json& j, vec4& out);
bool fromJson(const Json& j, quat& out);

// Field-based save / load of any struct described by `info` (the default for
// components; also used for settings structs, see SettingsReflection.h).
void fieldsToJson(const ComponentInfo& info, const void* object, Json& out, const SerializeContext& ctx);
void fieldsFromJson(const ComponentInfo& info, void* object, const Json& in, const SerializeContext& ctx);

namespace detail {
// Generic copy for components that can't be copy-constructed.
void copyViaJson(const ComponentInfo& info, World& world, Entity from, Entity to);

template <typename T> void bindOps(ComponentInfo& info) {
    info.has = [](const World& w, Entity e) { return w.valid(e) && w.registry().all_of<T>(e); };
    info.remove = [](World& w, Entity e) { w.registry().remove<T>(e); };
    if constexpr (std::is_empty_v<T>) {
        // EnTT stores no instance for empty (tag) types; hand out a shared dummy.
        info.get = [](World& w, Entity e) -> void* {
            static T dummy{};
            return w.registry().all_of<T>(e) ? &dummy : nullptr;
        };
        info.add = [get = info.get](World& w, Entity e) -> void* {
            if (!w.registry().all_of<T>(e)) w.registry().emplace<T>(e);
            return get(w, e);
        };
        info.copy = [](World& w, Entity from, Entity to) {
            if (w.registry().all_of<T>(from) && !w.registry().all_of<T>(to)) w.registry().emplace<T>(to);
        };
    } else {
        info.get = [](World& w, Entity e) -> void* { return w.registry().try_get<T>(e); };
        info.add = [](World& w, Entity e) -> void* { return &w.registry().get_or_emplace<T>(e); };
        if constexpr (std::is_copy_constructible_v<T>) {
            info.copy = [](World& w, Entity from, Entity to) {
                if (const T* src = w.registry().try_get<T>(from)) {
                    T value(*src); // copy first: emplacing may move the storage `src` points into
                    w.registry().emplace_or_replace<T>(to, std::move(value));
                }
            };
        } else {
            const ComponentInfo* self = &info;
            info.copy = [self](World& w, Entity from, Entity to) { copyViaJson(*self, w, from, to); };
        }
    }
}
} // namespace detail

// Returned by reflect<T>(); every call returns the builder so they chain.
template <typename T> class ComponentBuilder {
public:
    explicit ComponentBuilder(ComponentInfo& info) : m_info(&info) {}

    // A plain member: .field("Weight", &Item::weight)
    template <typename M, typename C> ComponentBuilder& field(std::string name, M C::* member, FieldOptions options = {}) {
        static_assert(std::is_base_of_v<C, T>, "sd::reflect: the member pointer belongs to a different struct");
        return addField<M>(
            std::move(name), [member](void* c) -> void* { return &(static_cast<T*>(c)->*member); }, std::move(options));
    }

    // Anything reachable from the component: .field("Color", [](MeshRenderer& m) -> vec4& { return m.material.color; })
    template <typename F>
        requires(std::is_invocable_v<F&, T&> && !std::is_member_pointer_v<F>)
    ComponentBuilder& field(std::string name, F accessor, FieldOptions options = {}) {
        using R = std::invoke_result_t<F&, T&>;
        static_assert(std::is_lvalue_reference_v<R> && !std::is_const_v<std::remove_reference_t<R>>,
                      "sd::reflect: a field accessor must return a non-const reference, "
                      "e.g. [](MeshRenderer& m) -> vec4& { return m.material.color; }");
        return addField<std::remove_reference_t<R>>(
            std::move(name), [accessor](void* c) -> void* { return &accessor(*static_cast<T*>(c)); }, std::move(options));
    }

    // Same, with the field type spelled out: .field<vec4>("Color", [](MeshRenderer& m) -> vec4& { ... })
    template <typename M, typename F>
        requires std::is_invocable_v<F&, T&>
    ComponentBuilder& field(std::string name, F accessor, FieldOptions options = {}) {
        static_assert(std::is_same_v<std::invoke_result_t<F&, T&>, M&>,
                      "sd::reflect: field<M>(name, accessor): the accessor must return M&");
        return field(std::move(name), std::move(accessor), std::move(options));
    }

    // Submenu in "Add Component".
    ComponentBuilder& category(std::string name) {
        m_info->category = std::move(name);
        return *this;
    }
    // Not offered in "Add Component" (still shown in the inspector).
    ComponentBuilder& hidden() {
        m_info->inAddMenu = false;
        return *this;
    }
    // The inspector won't offer to remove it.
    ComponentBuilder& notRemovable() {
        m_info->removable = false;
        return *this;
    }
    // Runtime-only: inspected, but never written to or read from scene files.
    ComponentBuilder& notSaved() {
        m_info->saved = false;
        return *this;
    }

    // Replace the field-based save / load:
    //   save(const T&, Json& out, const SerializeContext&), load(T&, const Json& in, const SerializeContext&)
    template <typename Save, typename Load> ComponentBuilder& json(Save save, Load load) {
        m_info->toJson = [save](const void* c, Json& out, const SerializeContext& ctx) {
            save(*static_cast<const T*>(c), out, ctx);
        };
        m_info->fromJson = [load](void* c, const Json& in, const SerializeContext& ctx) {
            load(*static_cast<T*>(c), in, ctx);
        };
        return *this;
    }

    ComponentInfo& info() { return *m_info; }

private:
    template <typename M> ComponentBuilder& addField(std::string name, std::function<void*(void*)> access, FieldOptions o) {
        Field f;
        f.name = std::move(name);
        f.type = detail::fieldTypeOf<M>();
        f.min = o.min;
        f.max = o.max;
        f.speed = o.speed;
        f.hint = o.hint;
        f.tooltip = std::move(o.tooltip);
        if constexpr (std::is_same_v<M, int> || (std::is_enum_v<M> && !std::is_same_v<M, Entity>)) {
            // An int becomes an Enum field only if it has names.
            if (std::is_enum_v<M> || !o.enumNames.empty()) {
                f.type = FieldType::Enum;
                f.enumNames = std::move(o.enumNames);
                f.getEnum = [access](const void* c) { return static_cast<int>(*static_cast<const M*>(access(const_cast<void*>(c)))); };
                f.setEnum = [access](void* c, int v) { *static_cast<M*>(access(c)) = static_cast<M>(v); };
            }
        }
        f.access = std::move(access);
        m_info->fields.push_back(std::move(f));
        return *this;
    }

    ComponentInfo* m_info;
};

// Register (or re-register) a component type under a unique name.
template <typename T> ComponentBuilder<T> reflect(std::string name) {
    static_assert(std::is_default_constructible_v<T>, "sd::reflect: the component must be default-constructible");
    static_assert(std::is_same_v<T, std::remove_cvref_t<T>>, "sd::reflect: use the plain struct type");
    ComponentInfo& info = components().add(std::move(name), entt::type_hash<T>::value());
    detail::bindOps<T>(info);
    return ComponentBuilder<T>(info);
}

} // namespace sd
