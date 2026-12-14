// Inspector and Scene settings panels: generic component editing driven by the
// reflection registry (scene/Reflection.h), with undo recorded before each change.
#include "Editor.h"
#include "Theme.h"
#include "render/RenderSettings.h"
#include "scene/SettingsReflection.h"
#include <nlohmann/json.hpp>
#include <imgui.h>
#include <imgui_internal.h> // FindWindowByName, DockId
#include <imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd::editor {

namespace {

// Drag-drop payload types, shared with Panels.cpp (hierarchy, assets).
constexpr const char* kEntityPayload = "SD_ENTITY"; // u32 entity id
constexpr const char* kMeshPayload = "SD_MESH";     // mesh name, NUL-terminated

u32 entityId(Entity e) { return static_cast<u32>(entt::to_integral(e)); }

// --- Undo helpers ----------------------------------------------------------------
// The widget edits a copy, so the real value is still the old one when
// recordUndo() takes its snapshot; then the new value is applied.
//   editValue(ed, t.position, "Edit Transform.Position", key, [](vec3& v) { return ImGui::DragFloat3("##p", &v.x); });
// Set while drawing settings that aren't part of the scene (render settings):
// no undo step and the scene isn't marked unsaved.
bool g_untracked = false;

template <typename T, typename Widget, typename Apply>
bool editWith(Editor& ed, const T& current, const std::string& label, const std::string& mergeKey, Widget&& widget,
              Apply&& apply) {
    T value = current;
    bool changed = widget(value);
    if (changed) {
        if (!g_untracked) ed.recordUndo(label, mergeKey);
        apply(value);
        if (!g_untracked) ed.markDirty();
    }
    if (ImGui::IsItemDeactivated()) ed.endUndoMerge();
    return changed;
}

template <typename T, typename Widget>
bool editValue(Editor& ed, T& target, const std::string& label, const std::string& mergeKey, Widget&& widget) {
    return editWith(ed, target, label, mergeKey, std::forward<Widget>(widget), [&](const T& v) { target = v; });
}

void tooltip(const std::string& text) {
    if (!text.empty()) ImGui::SetItemTooltip("%s", text.c_str());
}

bool containsNoCase(const std::string& text, const std::string& needle) {
    if (needle.empty()) return true;
    auto it = std::search(text.begin(), text.end(), needle.begin(), needle.end(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
    return it != text.end();
}

// --- Quaternions as Euler degrees ---------------------------------------------------
// Converting quat -> euler every frame flips between equivalent angle sets while
// dragging, so the last euler shown is cached per widget and only recomputed when
// the quat changes from elsewhere (gizmo, undo, game code).
struct EulerCache {
    quat q{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 degrees{0.0f};
};
std::unordered_map<std::string, EulerCache>& eulerCaches() {
    static std::unordered_map<std::string, EulerCache> caches;
    return caches;
}

bool sameRotation(const quat& a, const quat& b) { return std::abs(glm::dot(a, b)) > 1.0f - 1e-6f; }

vec3 toDegrees(const vec3& r) { return {math::degrees(r.x), math::degrees(r.y), math::degrees(r.z)}; }
vec3 toRadians(const vec3& d) { return {math::radians(d.x), math::radians(d.y), math::radians(d.z)}; }

bool editQuat(Editor& ed, quat& target, const std::string& label, const std::string& key) {
    EulerCache& cache = eulerCaches()[key];
    if (!sameRotation(cache.q, target)) {
        cache.q = target;
        cache.degrees = toDegrees(glm::eulerAngles(target));
    }
    vec3 deg = cache.degrees;
    bool changed = editWith(
        ed, deg, label, key, [](vec3& v) { return ImGui::DragFloat3("##quat", &v.x, 0.5f, 0.0f, 0.0f, "%.1f\xc2\xb0"); },
        [&](const vec3& v) {
            target = glm::normalize(math::fromEuler(toRadians(v)));
            cache.q = target;
            cache.degrees = v;
        });
    return changed;
}

// --- Two-column property rows -------------------------------------------------------
bool beginProps(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 10.0f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

// Returns the top of the row (screen y), for markers drawn after the value.
float propLabel(const std::string& name, const std::string& tip = {}, bool bold = false) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    const float top = ImGui::GetCursorScreenPos().y;
    ImGui::AlignTextToFramePadding();
    if (bold) ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    ImGui::TextUnformatted(name.c_str());
    if (bold) ImGui::PopFont();
    tooltip(tip);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    return top;
}

// --- Prefab overrides -------------------------------------------------------------------
// The selected entity's place in a prefab instance and its overrides, gathered once per
// frame by drawInspector for drawComponent's markers and menus.
struct PrefabMarks {
    Entity root = kNullEntity;
    bool part = false;                   // the entity comes from the prefab file
    std::vector<PrefabOverride> mine;    // overrides on this entity
    bool has(const std::string& component, const std::string& key) const {
        for (const PrefabOverride& o : mine)
            if (o.component == component && o.key == key) return true;
        return false;
    }
    bool any(const std::string& component) const {
        for (const PrefabOverride& o : mine)
            if (o.component == component) return true;
        return false;
    }
    const PrefabOverride* find(const std::string& component, const std::string& key) const {
        for (const PrefabOverride& o : mine)
            if (o.component == component && o.key == key) return &o;
        return nullptr;
    }
};
PrefabMarks g_marks;
// Revert / Apply picked in a menu: run after the inspector is drawn (it changes components).
struct PrefabAction {
    bool apply = false;
    bool pending = false;
    PrefabOverride target;
};
PrefabAction g_prefabAction;
std::vector<PrefabAction> g_prefabActions; // several at once (a field group's Revert All / Apply All)

ImVec4 overrideColor() { return theme::mix(theme::palette().accent, ImVec4(0.45f, 0.7f, 1.0f, 1.0f), 0.6f); }

// The blue bar at the inspector's left edge beside an overridden row (Unity style).
void overrideBar(float y0, float y1) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const float x = window->InnerRect.Min.x + 1.0f * s;
    dl->PushClipRect(window->InnerRect.Min, window->InnerRect.Max, false);
    dl->AddRectFilled(ImVec2(x, y0 + 1.0f * s), ImVec2(x + 3.0f * s, y1 - 1.0f * s), theme::u32(overrideColor()), 1.5f * s);
    dl->PopClipRect();
}

// Right-click menu for an overridden value.
void overrideMenuItems(const PrefabOverride& o) {
    const bool icons = theme::fonts().icons;
    ImGui::TextDisabled("Prefab override");
    if (ImGui::MenuItem(icons ? ICON_FA_ROTATE_LEFT "  Revert to Prefab" : "Revert to Prefab")) g_prefabAction = {false, true, o};
    if (ImGui::MenuItem(icons ? ICON_FA_FILE_EXPORT "  Apply to Prefab" : "Apply to Prefab")) g_prefabAction = {true, true, o};
}

// --- Entity references ------------------------------------------------------------
std::vector<Entity> sortedEntities(World& world) {
    std::vector<Entity> out;
    for (Entity e : world.view<Transform>())
        if (!world.pendingDestroy(e)) out.push_back(e);
    std::sort(out.begin(), out.end(), [](Entity a, Entity b) { return entityId(a) < entityId(b); });
    return out;
}

// Combo + drop target. Returns true and sets `out` when the user picks one.
bool entityPicker(Editor& ed, Entity current, Entity self, Entity& out) {
    World& world = ed.world();
    bool valid = current != kNullEntity && world.valid(current);
    std::string preview = valid ? ed.entityLabel(current) : std::string("(none)");
    bool picked = false;
    if (ImGui::BeginCombo("##entity", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable("(none)", !valid)) {
            out = kNullEntity;
            picked = true;
        }
        for (Entity e : sortedEntities(world)) {
            if (e == self) continue;
            ImGui::PushID(static_cast<int>(entityId(e)));
            if (ImGui::Selectable(ed.entityLabel(e).c_str(), e == current)) {
                out = e;
                picked = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kEntityPayload)) {
            u32 id = 0;
            std::memcpy(&id, p->Data, sizeof(id));
            Entity e = static_cast<Entity>(id);
            if (world.valid(e) && e != self) {
                out = e;
                picked = true;
            }
        }
        ImGui::EndDragDropTarget();
    }
    return picked;
}

// --- One reflected field ------------------------------------------------------------
void drawField(Editor& ed, Entity entity, const ComponentInfo& info, const Field& f, void* data) {
    const std::string key = std::to_string(entityId(entity)) + "/" + info.name + "/" + f.name;
    const std::string label = "Edit " + info.name + "." + f.name;
    const bool range = f.hasRange();
    const bool angle = f.hint == Hint::Angle;
    const ImGuiSliderFlags clamp = range ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None;

    switch (f.type) {
    case FieldType::Bool:
        editValue(ed, f.as<bool>(data), label, {}, [](bool& v) { return ImGui::Checkbox("##v", &v); });
        break;
    case FieldType::Int: {
        float speed = f.speed > 0.0f ? f.speed : 0.2f;
        int lo = range ? static_cast<int>(f.min) : 0, hi = range ? static_cast<int>(f.max) : 0;
        editValue(ed, f.as<int>(data), label, key,
                  [&](int& v) { return ImGui::DragInt("##v", &v, speed, lo, hi, "%d", clamp); });
        break;
    }
    case FieldType::Float: {
        float& target = f.as<float>(data);
        if (angle) {
            float speed = f.speed > 0.0f ? math::degrees(f.speed) : 0.5f;
            float lo = range ? math::degrees(f.min) : 0.0f, hi = range ? math::degrees(f.max) : 0.0f;
            editWith(
                ed, math::degrees(target), label, key,
                [&](float& v) { return ImGui::DragFloat("##v", &v, speed, lo, hi, "%.1f\xc2\xb0", clamp); },
                [&](float v) { target = math::radians(v); });
        } else {
            float speed = f.speed > 0.0f ? f.speed : 0.02f;
            editValue(ed, target, label, key,
                      [&](float& v) { return ImGui::DragFloat("##v", &v, speed, f.min, f.max, "%.3f", clamp); });
        }
        break;
    }
    case FieldType::String:
        if (f.hint == Hint::Multiline)
            editValue(ed, f.as<std::string>(data), label, key, [](std::string& v) {
                return ImGui::InputTextMultiline("##v", &v, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 5.0f));
            });
        else
            editValue(ed, f.as<std::string>(data), label, key,
                      [](std::string& v) { return ImGui::InputText("##v", &v); });
        // A project file dropped from the asset browser sets its path (sounds, scenes, data...).
        if (f.hint != Hint::Multiline && !ed.playing() && ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload)) {
                const std::string path(static_cast<const char*>(p->Data));
                if (path != f.as<std::string>(data)) {
                    ed.recordUndo(label);
                    f.as<std::string>(data) = path;
                    ed.markDirty();
                }
            }
            ImGui::EndDragDropTarget();
        }
        break;
    case FieldType::Vec2: {
        float speed = f.speed > 0.0f ? f.speed : 0.02f;
        editValue(ed, f.as<vec2>(data), label, key,
                  [&](vec2& v) { return ImGui::DragFloat2("##v", &v.x, speed, f.min, f.max, "%.3f", clamp); });
        break;
    }
    case FieldType::Vec3: {
        vec3& target = f.as<vec3>(data);
        if (f.hint == Hint::Color) {
            editValue(ed, target, label, key, [](vec3& v) { return ImGui::ColorEdit3("##v", &v.x, ImGuiColorEditFlags_Float); });
        } else if (angle) {
            editWith(
                ed, toDegrees(target), label, key,
                [](vec3& v) { return ImGui::DragFloat3("##v", &v.x, 0.5f, 0.0f, 0.0f, "%.1f\xc2\xb0"); },
                [&](const vec3& v) { target = toRadians(v); });
        } else {
            float speed = f.speed > 0.0f ? f.speed : 0.02f;
            editValue(ed, target, label, key,
                      [&](vec3& v) { return ImGui::DragFloat3("##v", &v.x, speed, f.min, f.max, "%.3f", clamp); });
        }
        break;
    }
    case FieldType::Vec4:
        if (f.hint == Hint::Color) {
            editValue(ed, f.as<vec4>(data), label, key,
                      [](vec4& v) { return ImGui::ColorEdit4("##v", &v.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_AlphaBar); });
        } else {
            float speed = f.speed > 0.0f ? f.speed : 0.02f;
            editValue(ed, f.as<vec4>(data), label, key,
                      [&](vec4& v) { return ImGui::DragFloat4("##v", &v.x, speed, f.min, f.max, "%.3f", clamp); });
        }
        break;
    case FieldType::Quat:
        editQuat(ed, f.as<quat>(data), label, key);
        break;
    case FieldType::Entity: {
        Entity& target = f.as<Entity>(data);
        Entity picked = kNullEntity;
        if (entityPicker(ed, target, entity, picked)) {
            if (info.typeId == entt::type_hash<Parent>::value()) {
                ed.reparent(entity, picked); // refuses cycles, keeps the world position, records undo
            } else {
                ed.recordUndo(label);
                target = picked;
                ed.markDirty();
            }
        }
        break;
    }
    case FieldType::Mesh: {
        MeshRef& target = f.as<MeshRef>(data);
        std::string name = target ? ed.meshes().nameOf(target.get()) : std::string();
        std::string preview = !target ? std::string("(none)") : name.empty() ? std::string("(unnamed mesh)") : name;
        auto setMesh = [&](MeshRef mesh) {
            ed.recordUndo(label);
            target = std::move(mesh);
            ed.markDirty();
        };
        if (ImGui::BeginCombo("##mesh", preview.c_str())) {
            if (ImGui::Selectable("(none)", !target)) setMesh(nullptr);
            for (const std::string& n : ed.meshes().names())
                if (ImGui::Selectable(n.c_str(), n == name)) setMesh(ed.meshes().get(n));
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kMeshPayload)) {
                std::string n(static_cast<const char*>(p->Data), static_cast<size_t>(p->DataSize));
                n.resize(std::strlen(n.c_str()));
                if (MeshRef mesh = ed.meshes().get(n)) setMesh(std::move(mesh));
            }
            ImGui::EndDragDropTarget();
        }
        break;
    }
    case FieldType::Enum: {
        int current = f.enumValue(data);
        auto apply = [&](int v) { f.setEnumValue(data, v); };
        if (f.enumNames.empty()) {
            editWith(ed, current, label, key, [](int& v) { return ImGui::DragInt("##v", &v, 0.1f); }, apply);
        } else {
            const int count = static_cast<int>(f.enumNames.size());
            std::string preview = current >= 0 && current < count ? f.enumNames[static_cast<size_t>(current)]
                                                                  : std::to_string(current);
            editWith(
                ed, current, label, {},
                [&](int& v) {
                    bool changed = false;
                    if (ImGui::BeginCombo("##v", preview.c_str())) {
                        for (int i = 0; i < count; ++i)
                            if (ImGui::Selectable(f.enumNames[static_cast<size_t>(i)].c_str(), i == v) && i != v) {
                                v = i;
                                changed = true;
                            }
                        ImGui::EndCombo();
                    }
                    return changed;
                },
                apply);
        }
        break;
    }
    case FieldType::StringList: {
        auto& list = f.as<std::vector<std::string>>(data);
        int removeAt = -1;
        for (size_t i = 0; i < list.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            float buttonW = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - buttonW - ImGui::GetStyle().ItemSpacing.x);
            editWith(
                ed, list[i], label, key + "/" + std::to_string(i),
                [](std::string& v) { return ImGui::InputText("##item", &v); },
                [&](const std::string& v) { list[i] = v; });
            ImGui::SameLine();
            if (ImGui::Button("x", ImVec2(buttonW, 0))) removeAt = static_cast<int>(i);
            ImGui::SetItemTooltip("Remove");
            ImGui::PopID();
        }
        if (removeAt >= 0) {
            ed.recordUndo(label);
            list.erase(list.begin() + removeAt);
            ed.markDirty();
        }
        if (ImGui::SmallButton("+ Add")) {
            ed.recordUndo(label);
            list.emplace_back();
            ed.markDirty();
        }
        break;
    }
    }
    if (f.type != FieldType::StringList) tooltip(f.tooltip);
}

// --- Several entities selected -------------------------------------------------------
// The inspector draws the active entity's component; these compare a field across
// the selection (to mark it mixed) and copy an edit to the others.
int vectorSize(const Field& f) {
    return f.type == FieldType::Vec2 ? 2 : f.type == FieldType::Vec3 ? 3 : f.type == FieldType::Vec4 ? 4 : 0;
}

float* vectorData(const Field& f, void* data) {
    return f.type == FieldType::Vec2 ? &f.as<vec2>(data).x : f.type == FieldType::Vec3 ? &f.as<vec3>(data).x : &f.as<vec4>(data).x;
}

bool sameFloat(float a, float b) { return std::abs(a - b) <= 1e-6f * std::max(1.0f, std::max(std::abs(a), std::abs(b))); }

// Bit i set = component i of a vector differs; bit 0 for every other type.
int fieldDifference(const Field& f, void* a, void* b) {
    switch (f.type) {
    case FieldType::Bool: return f.as<bool>(a) != f.as<bool>(b);
    case FieldType::Int: return f.as<int>(a) != f.as<int>(b);
    case FieldType::Float: return !sameFloat(f.as<float>(a), f.as<float>(b));
    case FieldType::String: return f.as<std::string>(a) != f.as<std::string>(b);
    case FieldType::Vec2:
    case FieldType::Vec3:
    case FieldType::Vec4: {
        int mask = 0;
        const float* va = vectorData(f, a);
        const float* vb = vectorData(f, b);
        for (int i = 0; i < vectorSize(f); ++i)
            if (!sameFloat(va[i], vb[i])) mask |= 1 << i;
        return mask;
    }
    case FieldType::Quat: return !sameRotation(f.as<quat>(a), f.as<quat>(b));
    case FieldType::Entity: return f.as<Entity>(a) != f.as<Entity>(b);
    case FieldType::Mesh: return f.as<MeshRef>(a) != f.as<MeshRef>(b);
    case FieldType::Enum: return f.enumValue(a) != f.enumValue(b);
    case FieldType::StringList: return f.as<std::vector<std::string>>(a) != f.as<std::vector<std::string>>(b);
    }
    return 0;
}

// Copies the field from `src` to `dst`. Vectors: only the components in `mask`, so
// dragging X leaves every entity's own Y and Z alone.
void copyField(const Field& f, void* src, void* dst, int mask) {
    switch (f.type) {
    case FieldType::Bool: f.as<bool>(dst) = f.as<bool>(src); break;
    case FieldType::Int: f.as<int>(dst) = f.as<int>(src); break;
    case FieldType::Float: f.as<float>(dst) = f.as<float>(src); break;
    case FieldType::String: f.as<std::string>(dst) = f.as<std::string>(src); break;
    case FieldType::Vec2:
    case FieldType::Vec3:
    case FieldType::Vec4:
        for (int i = 0; i < vectorSize(f); ++i)
            if (mask & (1 << i)) vectorData(f, dst)[i] = vectorData(f, src)[i];
        break;
    case FieldType::Quat: f.as<quat>(dst) = f.as<quat>(src); break;
    case FieldType::Entity: f.as<Entity>(dst) = f.as<Entity>(src); break;
    case FieldType::Mesh: f.as<MeshRef>(dst) = f.as<MeshRef>(src); break;
    case FieldType::Enum: f.setEnumValue(dst, f.enumValue(src)); break;
    case FieldType::StringList: f.as<std::vector<std::string>>(dst) = f.as<std::vector<std::string>>(src); break;
    }
}

// Covers the widget just drawn (or the vector components in `mask`) with a dash:
// the selected entities have different values there. The widget underneath still
// works; the cover goes away while it is being edited.
void mixedOverlay(const Field& f, int mask) {
    if (!mask || ImGui::IsItemActive()) return;
    const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiStyle& style = ImGui::GetStyle();
    auto cover = [&](float x0, float x1) {
        dl->AddRectFilled(ImVec2(x0, mn.y), ImVec2(x1, mx.y), ImGui::GetColorU32(ImGuiCol_WindowBg), style.FrameRounding);
        dl->AddRectFilled(ImVec2(x0, mn.y), ImVec2(x1, mx.y), ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
        const float cx = (x0 + x1) * 0.5f, cy = (mn.y + mx.y) * 0.5f, half = std::min(6.0f, (x1 - x0) * 0.3f);
        dl->AddLine(ImVec2(cx - half, cy), ImVec2(cx + half, cy), ImGui::GetColorU32(ImGuiCol_TextDisabled), 1.5f);
    };
    const int n = vectorSize(f);
    if (n == 0 || f.hint == Hint::Color) {
        cover(mn.x, mx.x);
        return;
    }
    // Same split as ImGui's multi-component widgets: equal items with inner spacing between.
    const float spacing = style.ItemInnerSpacing.x;
    const float w = std::floor((mx.x - mn.x - spacing * static_cast<float>(n - 1)) / static_cast<float>(n));
    for (int i = 0; i < n; ++i) {
        if (!(mask & (1 << i))) continue;
        const float x0 = mn.x + static_cast<float>(i) * (w + spacing);
        cover(x0, i == n - 1 ? mx.x : x0 + w);
    }
}

// One reflected field of a component that every entity in `targets` has. The widget
// edits `data` (the first target's component); the change is then copied to the rest
// inside the same undo step.
void drawSharedField(Editor& ed, const std::vector<Entity>& targets, const ComponentInfo& info, const Field& f, void* data) {
    World& world = ed.world();
    if (targets.size() < 2) {
        drawField(ed, targets.front(), info, f, data);
        return;
    }
    std::vector<void*> others;
    int mixed = 0;
    for (size_t i = 1; i < targets.size(); ++i)
        if (void* other = info.get(world, targets[i])) {
            others.push_back(other);
            mixed |= fieldDifference(f, data, other);
        }
    vec4 before{0.0f};
    const int n = vectorSize(f);
    for (int i = 0; i < n; ++i) before[i] = vectorData(f, data)[i];

    const u64 serial = ed.changeSerial();
    drawField(ed, targets.front(), info, f, data);
    if (ed.changeSerial() != serial) {
        int changed = n == 0 ? 1 : 0;
        for (int i = 0; i < n; ++i)
            if (!sameFloat(before[i], vectorData(f, data)[i])) changed |= 1 << i;
        for (void* other : others) copyField(f, data, other, changed);
        // Transforms are interpolated: keep the previous one in step, as setTransformImmediate does.
        if (info.typeId == entt::type_hash<Transform>::value())
            for (size_t i = 1; i < targets.size(); ++i) world.setTransformImmediate(targets[i], world.get<Transform>(targets[i]));
    } else if (f.type == FieldType::StringList) {
        if (mixed) ImGui::TextDisabled("(differs between the selected entities)");
    } else {
        mixedOverlay(f, mixed);
    }
}

// --- Custom component inspectors (registerComponentInspector) ---------------------
std::unordered_map<std::string, ComponentInspectorFn>& componentInspectors() {
    static std::unordered_map<std::string, ComponentInspectorFn> fns;
    return fns;
}

// --- Field group widgets (registerFieldGroupWidget) -------------------------------
std::unordered_map<std::string, std::vector<FieldGroupWidget>>& fieldGroups() {
    static std::unordered_map<std::string, std::vector<FieldGroupWidget>> groups;
    return groups;
}

// The group widget that covers `field` of the component, or nullptr.
const FieldGroupWidget* fieldGroup(const ComponentInfo& info, const std::string& field) {
    auto it = fieldGroups().find(info.name);
    if (it == fieldGroups().end()) return nullptr;
    for (const FieldGroupWidget& g : it->second)
        if (std::find(g.fields.begin(), g.fields.end(), field) != g.fields.end()) return &g;
    return nullptr;
}

// The group's row goes where its first field (in registration order) would be.
bool isGroupAnchor(const ComponentInfo& info, const FieldGroupWidget& g, const std::string& field) {
    for (const Field& f : info.fields)
        if (std::find(g.fields.begin(), g.fields.end(), f.name) != g.fields.end()) return f.name == field;
    return false;
}

// A group widget takes the whole width of the inspector (curves and gradients need the
// room): its name on one line, the widget below, between two halves of the fields table.
void drawGroupRow(Editor& ed, const std::vector<Entity>& targets, const ComponentInfo& info, const FieldGroupWidget& g, void* data,
                  bool marks) {
    std::vector<PrefabOverride> overs;
    if (marks)
        for (const std::string& name : g.fields)
            if (const PrefabOverride* o = g_marks.find(info.name, name)) overs.push_back(*o);
    std::string tip = g.tooltip;
    if (!overs.empty()) tip += (tip.empty() ? "" : "\n") + std::string("Overrides the prefab (right-click the name to revert or apply)");

    // Do the selected entities agree on every field of the group?
    bool mixed = false;
    if (targets.size() > 1)
        for (size_t i = 1; i < targets.size() && !mixed; ++i)
            if (void* other = info.get(ed.world(), targets[i]))
                for (const std::string& name : g.fields)
                    if (const Field* f = info.findField(name); f && fieldDifference(*f, data, other)) mixed = true;

    const ImGuiStyle& style = ImGui::GetStyle();
    const float top = ImGui::GetCursorScreenPos().y;
    ImGui::AlignTextToFramePadding();
    if (!overs.empty()) ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    ImGui::TextUnformatted(g.label.c_str());
    if (!overs.empty()) ImGui::PopFont();
    tooltip(tip);
    if (mixed) {
        ImGui::SameLine();
        ImGui::TextDisabled("(differs)");
        ImGui::SetItemTooltip("The selected entities differ here. Shown: %s; an edit sets them all to it.",
                              ed.entityLabel(targets.front()).c_str());
    }
    const float labelBottom = ImGui::GetItemRectMax().y;
    ImGui::PushItemWidth(-FLT_MIN);
    ImGui::BeginGroup();
    g.draw(ed, targets, data);
    ImGui::EndGroup();
    ImGui::PopItemWidth();
    const float bottom = ImGui::GetItemRectMax().y;
    ImGui::Dummy(ImVec2(0.0f, style.ItemSpacing.y * 0.5f));

    if (overs.empty()) return;
    overrideBar(top, bottom);
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseHoveringRect(ImVec2(window->InnerRect.Min.x, top), ImVec2(window->InnerRect.Max.x, labelBottom)) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        ImGui::OpenPopup("prefab_group");
    if (ImGui::BeginPopup("prefab_group")) {
        ImGui::TextUnformatted((info.name + "." + g.label).c_str());
        ImGui::Separator();
        const bool icons = theme::fonts().icons;
        if (ImGui::MenuItem(icons ? ICON_FA_ROTATE_LEFT "  Revert All to Prefab" : "Revert All to Prefab"))
            for (const PrefabOverride& o : overs) g_prefabActions.push_back({false, true, o});
        if (ImGui::MenuItem(icons ? ICON_FA_FILE_EXPORT "  Apply All to Prefab" : "Apply All to Prefab"))
            for (const PrefabOverride& o : overs) g_prefabActions.push_back({true, true, o});
        if (overs.size() > 1) {
            ImGui::Separator();
            ImGui::TextDisabled("One value");
            for (const PrefabOverride& o : overs) {
                if (ImGui::BeginMenu(o.key.c_str())) {
                    overrideMenuItems(o);
                    ImGui::EndMenu();
                }
            }
        }
        ImGui::EndPopup();
    }
}

// --- Add Component popup ---------------------------------------------------------
void addComponentPopup(Editor& ed, const std::vector<Entity>& targets) {
    static std::string search;
    if (ImGui::IsWindowAppearing()) {
        search.clear();
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    ImGui::InputTextWithHint("##search", "Search...", &search);

    World& world = ed.world();
    // Offered while at least one of the entities doesn't have it yet; added to those.
    auto offered = [&](const ComponentInfo& c) {
        return c.inAddMenu && std::any_of(targets.begin(), targets.end(), [&](Entity e) { return !c.has(world, e); });
    };
    auto item = [&](const ComponentInfo& c) {
        if (ImGui::MenuItem(c.name.c_str())) {
            ed.recordUndo("Add " + c.name);
            for (Entity e : targets)
                if (!c.has(world, e)) c.add(world, e);
            ed.markDirty();
            ImGui::CloseCurrentPopup();
        }
    };

    bool any = false;
    if (!search.empty()) {
        for (const ComponentInfo& c : components())
            if (offered(c) && (containsNoCase(c.name, search) || containsNoCase(c.category, search))) {
                item(c);
                any = true;
            }
    } else {
        std::vector<std::string> categories;
        for (const ComponentInfo& c : components()) {
            if (!offered(c)) continue;
            any = true;
            if (!c.category.empty() && std::find(categories.begin(), categories.end(), c.category) == categories.end())
                categories.push_back(c.category);
        }
        for (const std::string& cat : categories) {
            if (ImGui::BeginMenu(cat.c_str())) {
                for (const ComponentInfo& c : components())
                    if (offered(c) && c.category == cat) item(c);
                ImGui::EndMenu();
            }
        }
        for (const ComponentInfo& c : components())
            if (offered(c) && c.category.empty()) item(c);
    }
    if (!any) ImGui::TextDisabled("Nothing to add");
}

// "Copy Component" / "Paste Values" in a component's menu.
struct ComponentClipboard {
    std::string component;
    std::string json;
};
ComponentClipboard& componentClipboard() {
    static ComponentClipboard clip;
    return clip;
}

// Back to a default-constructed component, on every target.
void resetComponent(Editor& ed, const ComponentInfo& info, const std::vector<Entity>& targets) {
    World& world = ed.world();
    ed.recordUndo("Reset " + info.name);
    Entity blank = world.create(); // a fresh entity to copy the defaults from
    info.add(world, blank);
    for (Entity e : targets) {
        info.copy(world, blank, e);
        if (info.typeId == entt::type_hash<Transform>::value()) world.setTransformImmediate(e, world.get<Transform>(e));
    }
    world.destroyImmediate(blank);
    ed.markDirty();
}

void pasteComponent(Editor& ed, const ComponentInfo& info, const std::vector<Entity>& targets) {
    World& world = ed.world();
    Json json = Json::parse(componentClipboard().json, nullptr, false);
    if (json.is_discarded() || !info.fromJson) return;
    ed.recordUndo("Paste " + info.name + " values");
    SerializeContext ctx = ed.serializeContext();
    for (Entity e : targets)
        if (void* data = info.get(world, e)) {
            info.fromJson(data, json, ctx);
            if (info.typeId == entt::type_hash<Transform>::value()) world.setTransformImmediate(e, world.get<Transform>(e));
        }
    ed.markDirty();
}

// Draws one component that every entity in `targets` has (`data` is the first
// one's). Returns true if the user asked to remove it.
bool drawComponent(Editor& ed, const std::vector<Entity>& targets, const ComponentInfo& info, void* data) {
    ImGui::PushID(info.name.c_str());
    const Entity entity = targets.front();
    const bool isParent = info.typeId == entt::type_hash<Parent>::value();
    // Remember the right edge before the header so the buttons line up.
    float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const bool marks = targets.size() == 1 && g_marks.part;
    const bool componentOverride = marks && g_marks.any(info.name);
    theme::pushHeaderColors();
    if (componentOverride) ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    bool open = ImGui::CollapsingHeader(theme::componentHeaderLabel(info.name).c_str(),
                                        ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    if (componentOverride) ImGui::PopFont();
    theme::popHeaderColors();
    if (componentOverride) {
        overrideBar(ImGui::GetItemRectMin().y, ImGui::GetItemRectMax().y);
        ImGui::SetItemTooltip(g_marks.has(info.name, "") ? "Added to this prefab instance (an override)"
                                                         : "Some values differ from the prefab (overrides)");
    }
    bool remove = false;

    // Right-click the header, or the "..." button on it.
    const ImGuiStyle& style = ImGui::GetStyle();
    const char* menuLabel = theme::fonts().icons ? ICON_FA_ELLIPSIS : "...";
    const float menuW = ImGui::CalcTextSize(menuLabel).x + style.FramePadding.x * 2.0f;
    const char* removeLabel = theme::fonts().icons ? ICON_FA_XMARK : "x";
    const float removeW = info.removable ? ImGui::CalcTextSize(removeLabel).x + style.FramePadding.x * 2.0f + style.ItemInnerSpacing.x : 0.0f;
    ImGui::OpenPopupOnItemClick("component_ctx", ImGuiPopupFlags_MouseButtonRight);
    ImGui::SameLine(right - menuW - removeW - style.ItemInnerSpacing.x);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    if (ImGui::SmallButton(menuLabel)) ImGui::OpenPopup("component_ctx");
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%s options (or right-click the header)", info.name.c_str());
    if (info.removable) {
        ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        if (ImGui::SmallButton(removeLabel)) remove = true;
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("Remove %s", info.name.c_str());
    }
    bool changedShape = false; // the component was replaced: don't touch `data` any more this frame
    if (ImGui::BeginPopup("component_ctx")) {
        ComponentClipboard& clip = componentClipboard();
        if (ImGui::MenuItem("Reset", nullptr, false, !isParent && static_cast<bool>(info.copy))) {
            resetComponent(ed, info, targets);
            changedShape = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Copy Component", nullptr, false, static_cast<bool>(info.toJson))) {
            Json json = Json::object();
            info.toJson(data, json, ed.serializeContext());
            clip.component = info.name;
            clip.json = json.dump();
        }
        if (ImGui::MenuItem("Paste Values", nullptr, false, !isParent && clip.component == info.name)) {
            pasteComponent(ed, info, targets);
            changedShape = true;
        }
        if (!clip.component.empty() && clip.component != info.name) ImGui::SetItemTooltip("The clipboard holds a %s", clip.component.c_str());
        ImGui::Separator();
        if (ImGui::MenuItem("Remove", nullptr, false, info.removable)) remove = true;
        if (marks) {
            if (const PrefabOverride* whole = g_marks.find(info.name, "")) {
                ImGui::Separator();
                overrideMenuItems(*whole);
            } else if (componentOverride) {
                ImGui::Separator();
                ImGui::TextDisabled("Prefab overrides");
                const bool icons = theme::fonts().icons;
                if (ImGui::BeginMenu(icons ? ICON_FA_ROTATE_LEFT "  Revert Value" : "Revert Value")) {
                    for (const PrefabOverride& o : g_marks.mine)
                        if (o.component == info.name && ImGui::MenuItem(o.key.c_str())) g_prefabAction = {false, true, o};
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu(icons ? ICON_FA_FILE_EXPORT "  Apply Value to Prefab" : "Apply Value to Prefab")) {
                    for (const PrefabOverride& o : g_marks.mine)
                        if (o.component == info.name && ImGui::MenuItem(o.key.c_str())) g_prefabAction = {true, true, o};
                    ImGui::EndMenu();
                }
            }
        }
        ImGui::EndPopup();
    }

    if (open && !remove && !changedShape) {
        auto custom = componentInspectors().find(info.name);
        const bool hasCustom = custom != componentInspectors().end() && custom->second;
        if (info.fields.empty()) {
            if (!hasCustom) ImGui::TextDisabled("(no fields)");
        } else if (beginProps("fields")) {
            bool inTable = true;
            for (const Field& f : info.fields) {
                if (const FieldGroupWidget* group = fieldGroup(info, f.name)) {
                    if (!isGroupAnchor(info, *group, f.name)) continue; // hidden: the group's row stands in for it
                    ImGui::EndTable(); // full width, between two halves of the table
                    ImGui::PushID(f.name.c_str());
                    drawGroupRow(ed, targets, info, *group, data, marks);
                    ImGui::PopID();
                    inTable = beginProps("fields");
                    if (!inTable) break;
                    continue;
                }
                ImGui::PushID(f.name.c_str());
                const PrefabOverride* over = marks ? g_marks.find(info.name, f.name) : nullptr;
                const float top = propLabel(f.name, over ? f.tooltip + (f.tooltip.empty() ? "" : "\n") + "Overrides the prefab (right-click to revert or apply)" : f.tooltip,
                                            over != nullptr);
                drawSharedField(ed, targets, info, f, data);
                if (over) {
                    const float bottom = std::max(ImGui::GetItemRectMax().y, top + ImGui::GetFrameHeight());
                    overrideBar(top, bottom);
                    const ImVec2 a(ImGui::GetCurrentWindow()->InnerRect.Min.x, top), b(ImGui::GetCurrentWindow()->InnerRect.Max.x, bottom);
                    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(a, b) &&
                        ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                        ImGui::OpenPopup("prefab_field");
                    if (ImGui::BeginPopup("prefab_field")) {
                        ImGui::TextUnformatted((info.name + "." + f.name).c_str());
                        ImGui::Separator();
                        overrideMenuItems(*over);
                        ImGui::EndPopup();
                    }
                }
                ImGui::PopID();
            }
            if (inTable) ImGui::EndTable();
        }
        if (hasCustom) {
            if (targets.size() > 1) ImGui::TextDisabled("Below: %s only", ed.entityLabel(entity).c_str());
            custom->second(ed, entity, data);
        }
        ImGui::Spacing();
    }
    ImGui::PopID();
    return remove;
}

} // namespace

void registerComponentInspector(const std::string& componentName, ComponentInspectorFn fn) {
    componentInspectors()[componentName] = std::move(fn);
}

void registerFieldGroupWidget(const std::string& componentName, FieldGroupWidget widget) {
    std::vector<FieldGroupWidget>& list = fieldGroups()[componentName];
    for (FieldGroupWidget& g : list)
        if (g.label == widget.label) {
            g = std::move(widget);
            return;
        }
    list.push_back(std::move(widget));
}

namespace {
float g_inspectorScroll = -1.0f;
int g_inspectorScrollFrames = 0;
} // namespace

void requestInspectorScroll(float pixels) {
    g_inspectorScroll = pixels;
    g_inspectorScrollFrames = 6; // the first layout frames may not have the content height yet
}

// --- Inspector --------------------------------------------------------------------
// Tag and Layer under the name, as in Unity's inspector header: the project's tags (or a
// new one, added to the project's list) and its eight physics layers. One undo step each.
static void drawTagLayerRow(Editor& ed, const std::vector<Entity>& targets) {
    const Entity e = targets.front();
    const std::string tag = ed.tagOf(e);
    const int layer = ed.layerOf(e);
    bool mixedTag = false, mixedLayer = false;
    for (Entity other : targets) {
        mixedTag = mixedTag || ed.tagOf(other) != tag;
        mixedLayer = mixedLayer || ed.layerOf(other) != layer;
    }
    const bool icons = theme::fonts().icons;
    const float labelW = ImGui::CalcTextSize("Layer").x + ImGui::GetStyle().ItemSpacing.x;
    if (!ImGui::BeginTable("##taglayer", 4, ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("tagLabel", ImGuiTableColumnFlags_WidthFixed, labelW);
    ImGui::TableSetupColumn("tag", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("layerLabel", ImGuiTableColumnFlags_WidthFixed, labelW);
    ImGui::TableSetupColumn("layer", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextRow();

    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Tag");
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    const std::string tagPreview = mixedTag ? "(different)" : tag.empty() ? "Untagged" : tag;
    ProjectSettings& project = ed.project();
    if (ImGui::BeginCombo("##tag", tagPreview.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable("Untagged", !mixedTag && tag.empty())) ed.setTag(targets, "");
        ImGui::Separator();
        bool listed = tag.empty();
        for (const std::string& t : project.tags) {
            listed = listed || t == tag;
            if (ImGui::Selectable(t.c_str(), !mixedTag && t == tag)) ed.setTag(targets, t);
        }
        if (!listed && !mixedTag) {
            ImGui::Selectable((tag + "  (not in the project's tags)").c_str(), true);
            ImGui::SetItemTooltip("Any text works as a tag; Project Settings > Tags lists the usual ones");
        }
        ImGui::Separator();
        static std::string newTag;
        if (ImGui::IsWindowAppearing()) newTag.clear();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##newtag", "New tag, Enter to add", &newTag, ImGuiInputTextFlags_EnterReturnsTrue) && !newTag.empty()) {
            if (std::find(project.tags.begin(), project.tags.end(), newTag) == project.tags.end()) {
                project.tags.push_back(newTag);
                ed.projectChanged();
            }
            ed.setTag(targets, newTag);
            newTag.clear();
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable(icons ? ICON_FA_TAGS "  Edit Tags..." : "Edit Tags...")) ed.showProjectSettings(true, "Tags");
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Tag: a label for gameplay lookups (World::findAllByTag)");

    ImGui::TableSetColumnIndex(2);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Layer");
    ImGui::TableSetColumnIndex(3);
    ImGui::SetNextItemWidth(-FLT_MIN);
    const std::string layerPreview = mixedLayer ? "(different)" : ed.layerName(layer);
    if (ImGui::BeginCombo("##layer", layerPreview.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (int i = 0; i < ProjectSettings::kLayerCount; ++i) {
            const bool named = !project.layerNames[static_cast<size_t>(i)].empty();
            if (!named && i != layer) continue; // unnamed layers: name them in Project Settings first
            const std::string item = std::to_string(i) + ": " + ed.layerName(i);
            if (ImGui::Selectable(item.c_str(), !mixedLayer && i == layer)) ed.setLayer(targets, i);
        }
        ImGui::Separator();
        if (ImGui::Selectable(icons ? ICON_FA_LAYER_GROUP "  Edit Layers..." : "Edit Layers...")) ed.showProjectSettings(true, "Physics");
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Layer: one of the project's physics layers. A RigidBody on the Default layer uses it.");
    ImGui::EndTable();
}

void drawInspector(Editor& ed) {
    if (!panels().inspector) return;
    if (!ImGui::Begin(kInspectorWindow, &panels().inspector)) {
        ImGui::End();
        return;
    }
    if (g_inspectorScrollFrames > 0) {
        --g_inspectorScrollFrames;
        ImGui::SetScrollY(g_inspectorScroll);
    }
    World& world = ed.world();
    Entity e = ed.selected();
    if (e == kNullEntity || !world.valid(e) || world.pendingDestroy(e)) {
        ImGui::TextDisabled("Nothing selected");
        ImGui::End();
        return;
    }
    // Everything selected, the active entity first: its values are the ones shown.
    std::vector<Entity> targets{e};
    for (Entity other : ed.selection())
        if (other != e && world.valid(other) && !world.pendingDestroy(other)) targets.push_back(other);
    const bool multi = targets.size() > 1;

    ImGui::PushID(static_cast<int>(entityId(e)));

    // Name (the Name component is added on the first keystroke).
    {
        const Name* name = world.tryGet<Name>(e);
        std::string current = name ? name->value : std::string();
        bool mixedNames = false;
        for (Entity other : targets) {
            const Name* n = world.tryGet<Name>(other);
            if ((n ? n->value : std::string()) != current) mixedNames = true;
        }
        if (mixedNames) current.clear();
        ImGui::AlignTextToFramePadding();
        if (multi) ImGui::TextDisabled("%zu entities", targets.size());
        else ImGui::TextDisabled("#%u", entityId(e));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        editWith(
            ed, current, multi ? "Rename entities" : "Rename", std::to_string(entityId(e)) + "/Name",
            [&](std::string& v) { return ImGui::InputTextWithHint("##name", mixedNames ? "(different names)" : "Name", &v); },
            [&](const std::string& v) {
                for (Entity target : targets) {
                    Name* n = world.tryGet<Name>(target);
                    if (!n) n = &world.add<Name>(target);
                    n->value = v;
                }
            });
        if (multi) ImGui::SetItemTooltip("Typing here names every selected entity");
    }
    drawTagLayerRow(ed, targets);
    ImGui::Separator();
    if (!multi) drawPrefabHeader(ed, e); // prefab instances: source, overrides, Select / Apply / Revert / Unpack

    // Overrides of this entity, for the markers on its components.
    g_marks = {};
    if (!multi) {
        g_marks.root = ed.prefabInstanceRoot(e);
        std::string path;
        if (g_marks.root != kNullEntity && ed.prefabPartPath(e, path)) {
            g_marks.part = true;
            for (PrefabOverride& o : ed.prefabOverrides(g_marks.root))
                if (o.target == path) g_marks.mine.push_back(std::move(o));
        }
    }

    // Transform first, then the rest in registration order. Name is edited above;
    // the sibling order belongs to the hierarchy panel.
    const ComponentInfo* transformInfo = components().find<Transform>();
    const ComponentInfo* nameInfo = components().find<Name>();
    const ComponentInfo* orderInfo = components().find<SiblingIndex>();
    const ComponentInfo* parentInfo = components().find<Parent>();
    const ComponentInfo* prefabInfo = components().find<PrefabInstance>(); // shown as the prefab header above
    const ComponentInfo* tagInfo = components().find<EntityTag>();          // the Tag / Layer row above
    const ComponentInfo* layerInfo = components().find<EntityLayer>();
    std::vector<const ComponentInfo*> order;
    if (transformInfo) order.push_back(transformInfo);
    for (const ComponentInfo& c : components())
        if (&c != transformInfo && &c != nameInfo && &c != orderInfo && &c != prefabInfo && &c != tagInfo && &c != layerInfo)
            order.push_back(&c);

    // With several entities: only the components they all have.
    const ComponentInfo* toRemove = nullptr;
    int notShared = 0;
    for (const ComponentInfo* info : order) {
        void* data = info->get(world, e);
        bool all = data != nullptr, any = data != nullptr;
        for (size_t i = 1; i < targets.size(); ++i) {
            const bool has = info->has(world, targets[i]);
            all = all && has;
            any = any || has;
        }
        if (multi && info == parentInfo) continue; // reparent in the hierarchy instead
        if (!all) {
            if (any) ++notShared;
            continue;
        }
        if (drawComponent(ed, targets, *info, data)) toRemove = info;
    }
    if (toRemove) {
        if (toRemove->typeId == entt::type_hash<Parent>::value()) {
            ed.reparent(e, kNullEntity);
        } else {
            ed.recordUndo("Remove " + toRemove->name);
            for (Entity target : targets) toRemove->remove(world, target);
            ed.markDirty();
        }
    }
    if (g_prefabAction.pending) {
        g_prefabAction.pending = false;
        g_prefabActions.push_back(g_prefabAction);
    }
    for (const PrefabAction& a : g_prefabActions) {
        if (g_marks.root == kNullEntity) break;
        if (a.apply) ed.applyPrefabOverride(g_marks.root, a.target);
        else ed.revertPrefabOverride(g_marks.root, a.target);
    }
    g_prefabActions.clear();
    if (notShared > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("Not shown: %d component type%s that only some of them have.", notShared, notShared == 1 ? "" : "s");
        ImGui::PopStyleColor();
    }

    ImGui::Spacing();
    float w = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 14.0f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - w) * 0.5f);
    if (ImGui::Button(multi ? "Add Component to All" : "Add Component", ImVec2(w, 0))) ImGui::OpenPopup("add_component");
    if (ImGui::BeginPopup("add_component")) {
        addComponentPopup(ed, targets);
        ImGui::EndPopup();
    }

    ImGui::PopID();
    ImGui::End();
}

// --- Scene settings ------------------------------------------------------------------
void drawSceneSettings(Editor& ed) {
    if (!panels().scene) return;
    if (!ImGui::Begin(kSceneWindow, &panels().scene)) {
        ImGui::End();
        return;
    }
    SceneSettings& s = ed.settings();

    ImGui::SeparatorText("Game scene");
    if (beginProps("scene")) {
        propLabel("Scene type", "Registered scene class that runs this scene in Play mode");
        const char* none = "(none: plain scene)";
        std::vector<std::string> names = sceneNames();
        std::string preview = s.sceneType.empty() ? std::string(none) : s.sceneType;
        if (!s.sceneType.empty() && std::find(names.begin(), names.end(), s.sceneType) == names.end())
            preview += " (not registered)";
        std::string picked = s.sceneType;
        if (ImGui::BeginCombo("##type", preview.c_str())) {
            if (ImGui::Selectable(none, s.sceneType.empty())) picked.clear();
            for (const std::string& n : names)
                if (ImGui::Selectable(n.c_str(), n == s.sceneType)) picked = n;
            ImGui::EndCombo();
        }
        if (picked != s.sceneType) {
            ed.recordUndo("Edit Scene type");
            s.sceneType = picked;
            ed.markDirty();
        }
        ImGui::EndTable();
    }

    // Environment and post-processing: saved with the scene.
    Environment& env = ed.environment();
    auto drawStruct = [&](const ComponentInfo& info, void* data, const char* id) {
        if (!beginProps(id)) return;
        for (const Field& f : info.fields) {
            ImGui::PushID(f.name.c_str());
            propLabel(f.name, f.tooltip);
            drawField(ed, kNullEntity, info, f, data);
            ImGui::PopID();
        }
        ImGui::EndTable();
    };
    theme::pushHeaderColors();
    const bool envOpen = ImGui::CollapsingHeader(theme::label(ICON_FA_SUN, "Environment").append("###Environment").c_str(),
                                                 ImGuiTreeNodeFlags_DefaultOpen);
    theme::popHeaderColors();
    if (envOpen) drawStruct(environmentInfo(), &env, "env");
    theme::pushHeaderColors();
    const bool postOpen = ImGui::CollapsingHeader(theme::label(ICON_FA_WAND_MAGIC_SPARKLES, "Post Processing").append("###Post Processing").c_str());
    theme::popHeaderColors();
    if (postOpen) drawStruct(postProcessInfo(), &env.post, "post");

    ImGui::SeparatorText("Game camera");
    Camera& cam = s.camera;
    if (beginProps("camera")) {
        propLabel("Position");
        editValue(ed, cam.position, "Edit Camera.Position", "cam/position",
                  [](vec3& v) { return ImGui::DragFloat3("##pos", &v.x, 0.05f); });
        propLabel("Rotation", "Euler angles in degrees (X pitch, Y yaw, Z roll)");
        editQuat(ed, cam.rotation, "Edit Camera.Rotation", "cam/rotation");
        propLabel("Field of view", "Vertical, in degrees");
        editWith(
            ed, math::degrees(cam.fovY), "Edit Camera.FOV", "cam/fov",
            [](float& v) { return ImGui::DragFloat("##fov", &v, 0.2f, 5.0f, 170.0f, "%.1f\xc2\xb0", ImGuiSliderFlags_AlwaysClamp); },
            [&](float v) { cam.fovY = math::radians(v); });
        propLabel("Near");
        editValue(ed, cam.nearPlane, "Edit Camera.Near", "cam/near", [&](float& v) {
            return ImGui::DragFloat("##near", &v, 0.005f, 0.001f, std::max(0.002f, cam.farPlane - 0.001f), "%.3f",
                                    ImGuiSliderFlags_AlwaysClamp);
        });
        propLabel("Far");
        editValue(ed, cam.farPlane, "Edit Camera.Far", "cam/far", [&](float& v) {
            return ImGui::DragFloat("##far", &v, 1.0f, cam.nearPlane + 0.001f, 100000.0f, "%.1f",
                                    ImGuiSliderFlags_AlwaysClamp);
        });
        ImGui::EndTable();
    }
    if (ImGui::Button("Set from editor view")) {
        ed.recordUndo("Set game camera from view");
        cam = ed.viewport().camera;
        ed.markDirty();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Preview in viewport", &ed.viewport().gameCamera);

    ImGui::End();
}

} // namespace sd::editor

namespace sd::editor {

// --- Render settings (per machine, not saved with the scene) -----------------------
bool drawSettingsFields(Editor& ed, const ComponentInfo& info, void* object, const char* tableId) {
    Json before;
    fieldsToJson(info, object, before, {});
    const bool wasUntracked = g_untracked;
    g_untracked = true;
    if (beginProps(tableId)) {
        for (const Field& f : info.fields) {
            ImGui::PushID(f.name.c_str());
            propLabel(f.name, f.tooltip);
            drawField(ed, kNullEntity, info, f, object);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    g_untracked = wasUntracked;
    Json after;
    fieldsToJson(info, object, after, {});
    return before != after;
}

void drawRenderSettings(Editor& ed) {
    if (!panels().render) return;
    // Layouts saved before this panel existed: put it in a tab next to Scene.
    if (ImGuiWindow* scene = ImGui::FindWindowByName(kSceneWindow); scene && scene->DockId &&
        !ImGui::FindWindowSettingsByID(ImHashStr(kRenderWindow)))
        ImGui::SetNextWindowDockID(scene->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kRenderWindow, &panels().render, ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::End();
        return;
    }
    RenderSettings& rs = ed.app().renderer().settings();
    ImGui::TextDisabled("Quality settings for this machine. Not saved with the scene.");
    const char* presets[] = {"Low", "Medium", "High", "Ultra"};
    int q = static_cast<int>(rs.quality);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::Combo("##quality", &q, presets, 4)) rs = RenderSettings::forQuality(static_cast<Quality>(q));
    ImGui::SetItemTooltip("Quality preset: resets the options below");
    g_untracked = true;
    if (beginProps("render")) {
        const ComponentInfo& info = renderSettingsInfo();
        for (const Field& f : info.fields) {
            ImGui::PushID(f.name.c_str());
            propLabel(f.name, f.tooltip);
            drawField(ed, kNullEntity, info, f, &rs);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    g_untracked = false;
    ImGui::End();
}

} // namespace sd::editor
