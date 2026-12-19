// Editor panels: Hierarchy, Stats. (The Console is in Console.cpp.)
// The Inspector and Scene settings live in Inspector.cpp, the Viewport in Viewport.cpp,
// the Assets window in AssetBrowser.cpp.
#include "Editor.h"
#include "FluidTools.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sd::editor {

namespace fs = std::filesystem;

PanelVisibility& panels() {
    static PanelVisibility visibility;
    return visibility;
}

namespace {

constexpr const char* kEntityPayload = "SD_ENTITY"; // u32 entity id
constexpr const char* kMeshPayload = "SD_MESH";     // mesh name, NUL-terminated

u32 entityId(Entity e) { return static_cast<u32>(entt::to_integral(e)); }

bool acceptEntityDrop(Entity& out) {
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kEntityPayload)) {
        u32 id = 0;
        std::memcpy(&id, p->Data, sizeof(id));
        out = static_cast<Entity>(id);
        return true;
    }
    return false;
}

// =====================================================================================
// Hierarchy
// =====================================================================================

// Changes to the world are collected while drawing and applied afterwards, so the
// tree being iterated never changes under us.
struct HierarchyAction {
    enum Kind { None, Create, Duplicate, Delete, Move, Rename, Group, Copy, Paste, Focus, SelectChildren, SelectAll } kind = None;
    Entity entity = kNullEntity;  // Create: parent, Rename: subject
    Entity target = kNullEntity;  // Move: new parent (null = root)
    Entity before = kNullEntity;  // Move: sibling to insert in front of (null = at the end)
    std::vector<Entity> entities; // Move: what is moved
    std::string text;             // Create: preset, Rename: new name
};

struct HierarchyState {
    // Search (Editor::hierarchySearch): matching rows are shown with their ancestors.
    bool searching = false;
    EntitySearchQuery query;
    std::unordered_set<Entity> matches;
    Entity renaming = kNullEntity;
    std::string renameBuffer;
    bool renameFocus = false;
    bool renameEnded = false; // this frame (so the Esc that cancels a rename doesn't also deselect)
    HierarchyAction action;
    std::pair<int, Entity> prefabAction{0, kNullEntity}; // 1 apply all, 2 revert all, 3 unpack, 4 / 5 apply / revert an added entity: after the tree is drawn
    std::pair<std::string, Entity> assetDrop;            // a project file dropped on a row: placed after the tree is drawn

    // Built at the start of each frame.
    std::vector<Entity> roots;
    std::unordered_map<Entity, std::vector<Entity>> kids;
    int prefabDepth = 0;    // > 0 while drawing the children of a prefab instance
    float rightEdge = 0.0f; // screen x where rows end (the eye / lock buttons sit against it)
    ImVec2 itemSpacing{8.0f, 4.0f}; // the style's, for popups (rows are drawn with none)
    bool reveal = false;    // expand to and scroll to the active entity next frame

    std::vector<Entity> rows, lastRows; // rows drawn this / last frame, top to bottom (Shift+click ranges)
    Entity pendingClick = kNullEntity;  // pressed on a row of a multi-selection: selects just it on release, unless dragged
    Entity navFocus = kNullEntity;      // row that has keyboard focus (arrow keys move the selection)
    int navKeyFrame = -100;             // frame an arrow key was last pressed in the panel
    u64 seenSerial = 0;                 // Editor::selectionSerial() that was last scrolled to
    Entity scrollTo = kNullEntity;
    std::unordered_set<Entity> forceOpen; // ancestors to expand so scrollTo is on screen
};

HierarchyState& hierarchyState() {
    static HierarchyState state;
    return state;
}

// Call after the hierarchy itself changed the selection: nothing to scroll to.
void selectionSeen(Editor& ed) { hierarchyState().seenSerial = ed.selectionSerial(); }

void startRename(Editor& ed, Entity e) {
    HierarchyState& st = hierarchyState();
    st.renaming = e;
    const Name* n = ed.world().tryGet<Name>(e);
    st.renameBuffer = n ? n->value : std::string();
    st.renameFocus = true;
}

void createMenuItems(HierarchyAction& action, Entity parent) {
    static const char* const kPresets[][2] = {
        {"Empty", "empty"}, {"Cube", "cube"}, {"Sphere", "sphere"}, {"Plane", "plane"}, {"Light", "light"}, {"Terrain", "terrain"},
        {"Fluid", "fluid"}, {"Water Volume", "water"}, {"Fluid Emitter", "fluidEmitter"}, {"Fluid Drain", "fluidDrain"}};
    for (const auto& p : kPresets)
        if (ImGui::MenuItem(p[0])) {
            action = {};
            action.kind = HierarchyAction::Create;
            action.entity = parent;
            action.text = p[1];
        }
}

void setAction(HierarchyAction::Kind kind) {
    HierarchyState& st = hierarchyState();
    st.action = {};
    st.action.kind = kind;
}

void entityContextMenu(Editor& ed, Entity e) {
    HierarchyState& st = hierarchyState();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, st.itemSpacing);
    const bool menuOpen = ImGui::BeginPopupContextItem("entity_ctx");
    ImGui::PopStyleVar();
    if (!menuOpen) return;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, st.itemSpacing);
    World& world = ed.world();
    // Right-click on a row outside the selection selects it; inside, the menu is for all of them.
    if (ImGui::IsWindowAppearing() && !ed.isSelected(e)) {
        ed.select(e);
        selectionSeen(ed);
    }
    const size_t count = ed.selection().size();
    if (count > 1) {
        ImGui::TextDisabled("%zu entities", count);
        ImGui::Separator();
    }
    if (ImGui::BeginMenu("Create Child")) {
        createMenuItems(st.action, e);
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Rename", "F2")) startRename(ed, e);
    if (ImGui::MenuItem("Duplicate", "Ctrl+D")) setAction(HierarchyAction::Duplicate);
    if (ImGui::MenuItem("Delete", "Del")) setAction(HierarchyAction::Delete);
    if (ImGui::MenuItem("Group", "Ctrl+G")) setAction(HierarchyAction::Group);
    ImGui::Separator();
    if (ImGui::MenuItem("Copy", "Ctrl+C")) setAction(HierarchyAction::Copy);
    if (ImGui::MenuItem("Paste", "Ctrl+V")) setAction(HierarchyAction::Paste);
    ImGui::Separator();
    if (ImGui::MenuItem("Focus", "F")) setAction(HierarchyAction::Focus);
    if (ImGui::MenuItem("Select Children")) setAction(HierarchyAction::SelectChildren);
    bool anyParented = false;
    for (Entity s : ed.selection())
        if (world.valid(s) && world.valid(world.parent(s))) anyParented = true;
    if (ImGui::MenuItem("Unparent", nullptr, false, anyParented)) {
        setAction(HierarchyAction::Move);
        for (Entity s : ed.selection())
            if (world.valid(s) && world.valid(world.parent(s))) st.action.entities.push_back(s);
    }
    ImGui::Separator();
    // Prefabs (Prefabs.cpp). These don't change the tree's structure, so they run right away.
    if (ImGui::MenuItem("Create Prefab", nullptr, false, count == 1 && !ed.playing())) {
        const std::string rel = ed.createPrefab(e);
        if (!rel.empty()) ed.revealAsset(rel);
    }
    if (const Entity instance = ed.prefabInstanceRoot(e); instance != kNullEntity) {
        if (ImGui::MenuItem("Select Prefab Asset")) ed.revealAsset(world.get<PrefabInstance>(instance).source);
        std::string path;
        const bool added = e != instance && !ed.prefabPartPath(e, path) && ed.prefabPartPath(world.parent(e), path);
        if (added) {
            if (ImGui::MenuItem("Apply Added Entity to Prefab", nullptr, false, !ed.playing())) st.prefabAction = {4, e};
            if (ImGui::MenuItem("Revert Added Entity", nullptr, false, !ed.playing())) st.prefabAction = {5, e};
        }
        if (ImGui::MenuItem("Apply All to Prefab", nullptr, false, !ed.playing())) st.prefabAction = {1, instance};
        if (ImGui::MenuItem("Revert All to Prefab", nullptr, false, !ed.playing())) st.prefabAction = {2, instance};
        if (ImGui::MenuItem("Unpack Prefab", nullptr, false, !ed.playing())) st.prefabAction = {3, instance};
    }
    if (ed.playing()) {
        // Play mode: copy what the game did to these entities back into the edit scene on Stop.
        ImGui::Separator();
        bool all = true;
        for (Entity s : ed.selection()) all = all && ed.keepsChanges(s);
        if (ImGui::MenuItem(theme::fonts().icons ? ICON_FA_THUMBTACK "  Keep Changes on Stop" : "Keep Changes on Stop", nullptr, all && count > 0))
            ed.keepChanges(ed.selection(), !all);
        ImGui::SetItemTooltip("When Play stops, the component values these entities have then are copied into the edit scene (one undo step)");
    }
    ImGui::Separator();
    // Editor-only flags (not saved with the scene).
    const bool hidden = ed.hiddenSelf(e), locked = ed.lockedSelf(e);
    if (ImGui::MenuItem(hidden ? "Show" : "Hide"))
        for (Entity s : std::vector<Entity>(ed.selection())) ed.setHidden(s, !hidden);
    if (ImGui::MenuItem(locked ? "Unlock" : "Lock"))
        for (Entity s : std::vector<Entity>(ed.selection())) ed.setLocked(s, !locked);
    ImGui::PopStyleVar();
    ImGui::EndPopup();
}

// Small text markers after the label for lights and meshes.
void entityMarkers(World& world, Entity e) {
    const bool light = world.has<PointLightComponent>(e);
    const bool mesh = world.has<MeshRenderer>(e) || world.has<ModelRenderer>(e);
    if (!light && !mesh) return;
    ImGui::SameLine();
    ImGui::TextDisabled("%s%s", mesh ? "[M]" : "", light ? "[L]" : "");
}

// A row button drawn with lines (no icon font needed): the eye or the padlock.
// `on` = hidden / locked; `inherited` = a parent is. Shown faintly on the hovered row
// when off, always when on.
bool rowToggle(const char* id, ImVec2 at, float size, bool eye, bool on, bool inherited, bool rowHovered) {
    ImGui::SetCursorScreenPos(at);
    bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
    const bool hovered = ImGui::IsItemHovered();
    if (!on && !inherited && !rowHovered && !hovered) return clicked;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec4 base = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    base.w = hovered ? 1.0f : on ? 0.85f : inherited ? 0.45f : 0.30f;
    const ImU32 col = ImGui::ColorConvertFloat4ToU32(base);
    const ImVec2 c(at.x + size * 0.5f, at.y + size * 0.5f);
    const float r = size * 0.26f;
    if (eye) {
        dl->AddEllipse(c, ImVec2(r * 1.55f, r), col, 0.0f, 0, 1.3f);
        if (on || inherited) dl->AddLine(ImVec2(c.x - r * 1.4f, c.y + r * 1.2f), ImVec2(c.x + r * 1.4f, c.y - r * 1.2f), col, 1.5f);
        else dl->AddCircleFilled(c, r * 0.5f, col);
    } else {
        const bool closed = on || inherited;
        const float shift = closed ? 0.0f : r * 0.9f; // an open padlock has its shackle swung aside
        dl->AddRectFilled(ImVec2(c.x - r, c.y - r * 0.1f), ImVec2(c.x + r, c.y + r * 1.1f), col, 1.5f);
        dl->PathArcTo(ImVec2(c.x + shift, c.y - r * 0.1f), r * 0.62f, 3.14159265f, 6.2831853f, 8);
        dl->PathStroke(col, 0, 1.4f);
    }
    return clicked;
}

const std::vector<Entity>& siblingsOf(World& world, Entity e) {
    HierarchyState& st = hierarchyState();
    Entity p = world.parent(e);
    if (p == kNullEntity) return st.roots;
    return st.kids[p];
}

void drawEntityNode(Editor& ed, Entity e, bool tree) {
    World& world = ed.world();
    HierarchyState& st = hierarchyState();
    ImGuiIO& io = ImGui::GetIO();

    static const std::vector<Entity> kNone;
    auto kidsIt = tree ? st.kids.find(e) : st.kids.end();
    const std::vector<Entity>& kids = kidsIt != st.kids.end() ? kidsIt->second : kNone;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_DrawLinesToNodes |
                               ImGuiTreeNodeFlags_AllowOverlap;
    if (kids.empty()) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (ed.isSelected(e)) flags |= ImGuiTreeNodeFlags_Selected;

    ImGui::PushID(static_cast<int>(entityId(e)));
    const bool renaming = st.renaming == e;
    const bool hidden = ed.isHidden(e), locked = ed.isLocked(e);
    std::string label = renaming ? std::string() : ed.entityLabel(e);
    if (tree && (st.forceOpen.count(e) || (st.searching && !kids.empty()))) ImGui::SetNextItemOpen(true);
    const bool matched = st.searching && st.matches.count(e) != 0;
    // Prefab instances: the root in blue with the prefab icon, what is inside it in a paler blue.
    const bool prefabRoot = world.has<PrefabInstance>(e);
    const bool inPrefab = prefabRoot || st.prefabDepth > 0;
    if (prefabRoot && !renaming && theme::fonts().icons) label = std::string(ICON_FA_CUBES " ") + label;
    // An entity added to an instance (not in the prefab file) is marked with a plus.
    bool addedToPrefab = false;
    if (!prefabRoot && st.prefabDepth > 0) {
        std::string path;
        addedToPrefab = !ed.prefabPartPath(e, path) && ed.prefabPartPath(world.parent(e), path);
        if (addedToPrefab && !renaming && theme::fonts().icons) label = std::string(ICON_FA_CIRCLE_PLUS " ") + label;
    }
    ImVec4 textColor = ImGui::GetStyleColorVec4(hidden ? ImGuiCol_TextDisabled : ImGuiCol_Text);
    if (inPrefab) {
        const ImVec4 blue = theme::mix(theme::palette().accent, ImVec4(0.45f, 0.7f, 1.0f, 1.0f), 0.6f);
        textColor = addedToPrefab ? theme::mix(textColor, theme::palette().success, 0.6f) : theme::mix(textColor, blue, prefabRoot ? 0.9f : 0.4f);
        if (hidden) textColor.w *= 0.55f;
    }
    if (st.searching && !matched) textColor.w *= 0.45f; // an ancestor shown for context
    ImGui::PushStyleColor(ImGuiCol_Text, textColor);
    bool open = ImGui::TreeNodeEx("##node", flags, "%s", label.c_str());
    ImGui::PopStyleColor();
    if (matched && !renaming) {
        // The matched part of the name, marked like a text search.
        const std::string plain = ed.entityLabel(e);
        const std::vector<int> hits = searchHighlight(st.query, plain);
        const std::string prefix = label.size() >= plain.size() ? label.substr(0, label.size() - plain.size()) : std::string();
        const ImVec2 r0 = ImGui::GetItemRectMin();
        const float textX = r0.x + ImGui::GetTreeNodeToLabelSpacing() + ImGui::CalcTextSize(prefix.c_str()).x;
        const float textY = r0.y + ImGui::GetStyle().FramePadding.y;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec4 hi = theme::palette().accent;
        hi.w = 0.38f;
        for (size_t i = 0; i < hits.size();) {
            size_t j = i + 1;
            while (j < hits.size() && hits[j] == hits[j - 1] + 1) ++j;
            const char* base = plain.c_str();
            const float x0 = textX + ImGui::CalcTextSize(base, base + hits[i]).x;
            const float x1 = textX + ImGui::CalcTextSize(base, base + hits[j - 1] + 1).x;
            dl->AddRectFilled(ImVec2(x0 - 1.0f, textY - 1.0f), ImVec2(x1 + 1.0f, textY + ImGui::GetFontSize() + 1.0f), theme::u32(hi), 3.0f);
            i = j;
        }
        if (hits.empty()) // matched by type / tag / layer: a dot before the name
            dl->AddCircleFilled(ImVec2(textX - 5.0f, textY + ImGui::GetFontSize() * 0.5f), 2.5f, theme::u32(theme::palette().accent));
    }
    if (prefabRoot && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && !ImGui::GetDragDropPayload())
        ImGui::SetTooltip("Prefab instance: %s", world.get<PrefabInstance>(e).source.c_str());
    if (addedToPrefab && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && !ImGui::GetDragDropPayload())
        ImGui::SetTooltip("Added to the prefab instance (an override): not in the prefab file");
    const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
    const bool toggled = ImGui::IsItemToggledOpen();
    st.rows.push_back(e);
    // A closed parent with something selected inside gets a small bar, so the selection isn't lost from view.
    if (!open && !kids.empty() && !ed.isSelected(e) &&
        std::any_of(ed.selection().begin(), ed.selection().end(), [&](Entity s) { return world.valid(s) && world.isAncestor(e, s); }))
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(rmin.x, rmin.y + 3.0f), ImVec2(rmin.x + 3.0f, rmax.y - 3.0f),
                                                  ImGui::GetColorU32(ImGuiCol_HeaderActive), 1.5f);

    if (st.scrollTo == e) {
        if (!ImGui::IsItemVisible()) ImGui::SetScrollHereY(0.5f);
        st.scrollTo = kNullEntity;
    }

    // Click: plain selects, Ctrl toggles, Shift selects the range from the last click.
    // A press on a row of a multi-selection waits for the release, so the group can be dragged.
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !toggled) {
        if (io.KeyCtrl) ed.toggleSelect(e);
        else if (io.KeyShift) ed.selectRange(e, &st.lastRows);
        else if (!ed.isSelected(e) || ed.selection().size() == 1) ed.select(e);
        else st.pendingClick = e;
        selectionSeen(ed);
    }
    if (st.pendingClick == e && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (ImGui::IsItemHovered()) {
            ed.select(e);
            selectionSeen(ed);
        }
        st.pendingClick = kNullEntity;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !toggled && !io.KeyCtrl && !io.KeyShift)
        startRename(ed, e);
    // Arrow keys: the selection follows the keyboard focus.
    if (ImGui::IsItemFocused()) {
        if (io.NavVisible && st.navFocus != e && !renaming && ImGui::GetFrameCount() - st.navKeyFrame <= 2) {
            if (io.KeyShift) ed.selectRange(e, &st.lastRows);
            else ed.select(e);
            selectionSeen(ed);
        }
        st.navFocus = e;
    }

    // Drag: the whole selection if this row is part of it, else just this entity.
    if (ImGui::BeginDragDropSource()) {
        st.pendingClick = kNullEntity;
        u32 id = entityId(e);
        ImGui::SetDragDropPayload(kEntityPayload, &id, sizeof(id));
        const size_t count = ed.isSelected(e) ? ed.selection().size() : 1;
        if (count > 1) ImGui::Text("%s  + %zu more", ed.entityLabel(e).c_str(), count - 1);
        else ImGui::TextUnformatted(ed.entityLabel(e).c_str());
        ImGui::EndDragDropSource();
    }
    // Drop: onto the middle of a row makes a child; near its top / bottom edge inserts
    // above / below it (a line shows where).
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(
                kEntityPayload, ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            u32 id = 0;
            std::memcpy(&id, p->Data, sizeof(id));
            const Entity dropped = static_cast<Entity>(id);
            const float h = rmax.y - rmin.y;
            int zone = 0; // -1 above, 0 onto, 1 below
            if (tree && io.MousePos.y < rmin.y + h * 0.28f) zone = -1;
            else if (tree && io.MousePos.y > rmax.y - h * 0.28f) zone = 1;
            const bool intoOpen = zone == 1 && open && !kids.empty(); // below an open parent = its first child

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImU32 accent = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
            if (zone == 0) {
                dl->AddRect(rmin, rmax, accent, 3.0f, 0, 1.5f);
            } else {
                const float y = zone < 0 ? rmin.y : rmax.y;
                // Starts where the row's label does (one level deeper when it will become the first child).
                const float x = rmin.x + ImGui::GetTreeNodeToLabelSpacing() * (intoOpen ? 2.0f : 1.0f) - 5.0f;
                dl->AddCircleFilled(ImVec2(x, y), 3.0f, accent);
                dl->AddLine(ImVec2(x, y), ImVec2(rmax.x, y), accent, 2.0f);
            }

            std::vector<Entity> moving = ed.isSelected(dropped) ? ed.selection() : std::vector<Entity>{dropped};
            const bool onItself = std::find(moving.begin(), moving.end(), e) != moving.end();
            if (p->IsDelivery() && world.valid(dropped) && !onItself) {
                st.action = {};
                st.action.kind = HierarchyAction::Move;
                st.action.entities = std::move(moving);
                if (zone == 0) {
                    st.action.target = e;
                } else if (zone < 0) {
                    st.action.target = world.parent(e);
                    st.action.before = e;
                } else if (intoOpen) {
                    st.action.target = e;
                    st.action.before = kids.front();
                } else {
                    st.action.target = world.parent(e);
                    const std::vector<Entity>& sibs = siblingsOf(world, e);
                    auto it = std::find(sibs.begin(), sibs.end(), e);
                    // The next sibling that isn't being moved itself.
                    while (it != sibs.end() && (*it == e || std::find(st.action.entities.begin(), st.action.entities.end(), *it) !=
                                                                 st.action.entities.end()))
                        ++it;
                    st.action.before = it != sibs.end() ? *it : kNullEntity;
                }
            }
        }
        // A prefab or model from the asset browser: placed as a child of this row.
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload); p && p->Data)
            st.assetDrop = {std::string(static_cast<const char*>(p->Data)), e};
        ImGui::EndDragDropTarget();
    }
    entityContextMenu(ed, e);

    if (renaming) {
        ImGui::SameLine();
        if (st.renameFocus) {
            ImGui::SetKeyboardFocusHere();
            st.renameFocus = false;
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        bool enter = ImGui::InputText("##rename", &st.renameBuffer,
                                      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            st.renaming = kNullEntity;
            st.renameEnded = true;
        } else if (enter || ImGui::IsItemDeactivated()) {
            st.action = {};
            st.action.kind = HierarchyAction::Rename;
            st.action.entity = e;
            st.action.text = st.renameBuffer;
            st.renaming = kNullEntity;
            st.renameEnded = true;
        }
    } else {
        entityMarkers(world, e);
        if (ed.playing() && ed.keepsChanges(e)) {
            ImGui::SameLine();
            ImGui::TextColored(theme::palette().play, "%s", theme::fonts().icons ? ICON_FA_THUMBTACK " keep" : "[keep]");
            ImGui::SetItemTooltip("Keep Changes: this entity's values go back to the edit scene when Play stops");
        }
        // Eye (hide in the editor) and padlock (not pickable in the viewport), against the right edge.
        const float size = rmax.y - rmin.y;
        const bool rowHovered = ImGui::IsWindowHovered() && io.MousePos.y >= rmin.y && io.MousePos.y < rmax.y &&
                                !ImGui::GetDragDropPayload();
        ImGui::SameLine();
        if (rowToggle("##eye", ImVec2(st.rightEdge - size * 2.0f, rmin.y), size, true, ed.hiddenSelf(e), hidden, rowHovered))
            ed.setHidden(e, !ed.hiddenSelf(e));
        ImGui::SetItemTooltip(ed.hiddenSelf(e) ? "Hidden in the editor (not saved). Click to show."
                              : hidden         ? "Hidden because a parent is hidden"
                                               : "Hide in the editor (not saved with the scene)");
        ImGui::SameLine();
        if (rowToggle("##lock", ImVec2(st.rightEdge - size, rmin.y), size, false, ed.lockedSelf(e), locked, rowHovered))
            ed.setLocked(e, !ed.lockedSelf(e));
        ImGui::SetItemTooltip(ed.lockedSelf(e) ? "Locked: can't be picked in the viewport. Click to unlock."
                              : locked         ? "Locked because a parent is locked"
                                               : "Lock: can't be picked in the viewport");
    }

    if (open && !kids.empty()) {
        if (prefabRoot) ++st.prefabDepth;
        for (Entity c : kids) drawEntityNode(ed, c, true);
        if (prefabRoot) --st.prefabDepth;
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void applyHierarchyAction(Editor& ed) {
    HierarchyState& st = hierarchyState();
    HierarchyAction a = std::move(st.action);
    st.action = {};
    World& world = ed.world();
    switch (a.kind) {
    case HierarchyAction::None:
        break;
    case HierarchyAction::Create:
        if (a.text == "terrain") ed.runCommand("entity.create.terrain"); // TerrainTools.cpp
        else if (a.text == "fluid" || a.text == "water" || a.text == "fluidEmitter" || a.text == "fluidDrain")
            createFluidEntity(ed, a.text, world.valid(a.entity) ? a.entity : kNullEntity); // FluidTools.cpp
        else ed.createEntity(a.text, world.valid(a.entity) ? a.entity : kNullEntity);
        break;
    case HierarchyAction::Duplicate:
        ed.duplicateSelection();
        break;
    case HierarchyAction::Delete:
        ed.deleteSelection();
        break;
    case HierarchyAction::Group:
        ed.groupSelection();
        break;
    case HierarchyAction::Copy:
        ed.copySelection();
        break;
    case HierarchyAction::Paste:
        ed.paste();
        break;
    case HierarchyAction::Focus:
        ed.focusSelection();
        break;
    case HierarchyAction::SelectChildren:
        ed.selectChildren();
        break;
    case HierarchyAction::SelectAll:
        ed.selectAll();
        selectionSeen(ed);
        break;
    case HierarchyAction::Move:
        if (ed.moveEntities(a.entities, a.target, a.before)) st.reveal = true; // open the new parent
        break;
    case HierarchyAction::Rename:
        if (world.valid(a.entity)) {
            Name* n = world.tryGet<Name>(a.entity);
            if (!n || n->value != a.text) {
                ed.recordUndo("Rename");
                world.add<Name>(a.entity, Name{a.text});
                ed.markDirty();
            }
        }
        break;
    }
}

} // namespace

void drawHierarchy(Editor& ed) {
    if (!panels().hierarchy) return;
    if (!ImGui::Begin(kHierarchyWindow, &panels().hierarchy)) {
        ImGui::End();
        return;
    }
    World& world = ed.world();
    HierarchyState& st = hierarchyState();
    ImGuiIO& io = ImGui::GetIO();
    if (st.renaming != kNullEntity && !world.valid(st.renaming)) st.renaming = kNullEntity;
    st.renameEnded = false;

    // Toolbar: create button + search box.
    if (ImGui::Button("+")) ImGui::OpenPopup("create_popup");
    ImGui::SetItemTooltip("Create entity");
    if (ImGui::BeginPopup("create_popup")) {
        createMenuItems(st.action, kNullEntity);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    std::string& search = ed.hierarchySearch();
    const bool hierarchyFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    if (ed.takeHierarchySearchFocus() || (hierarchyFocused && io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_F, false)))
        ImGui::SetKeyboardFocusHere();
    const float clearW = search.empty() ? 0.0f : ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(-FLT_MIN - clearW);
    const char* searchHint = theme::fonts().icons ? ICON_FA_MAGNIFYING_GLASS "  Search  (t:Type  tag:  layer:)" : "Search  (t:Type  tag:  layer:)";
    ImGui::InputTextWithHint("##filter", searchHint, &search);
    if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape)) search.clear();
    ImGui::SetItemTooltip("Ctrl+F. Words match the name; t:PointLight entities with that component,\n"
                          "tag:Enemy their tag, layer:Wall their layer (name or number).\n"
                          "Everything typed must match. Matches show with their parents.");
    if (!search.empty()) {
        ImGui::SameLine();
        if (ImGui::Button(theme::fonts().icons ? ICON_FA_XMARK "##clear" : "x##clear", ImVec2(ImGui::GetFrameHeight(), 0))) search.clear();
        ImGui::SetItemTooltip("Clear the search (Esc)");
    }
    st.query = parseEntitySearch(search);
    st.searching = !st.query.empty();
    std::vector<Entity> found;
    if (st.searching) {
        found = ed.searchEntities(search);
        ImGui::AlignTextToFramePadding();
        if (found.empty()) ImGui::TextDisabled("No matches");
        else ImGui::TextDisabled("%zu match%s", found.size(), found.size() == 1 ? "" : "es");
        ImGui::SameLine();
        const char* selectLabel = theme::fonts().icons ? ICON_FA_SQUARE_CHECK "  Select all" : "Select all";
        const float buttonW = ImGui::CalcTextSize(selectLabel).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonW));
        ImGui::BeginDisabled(found.empty());
        if (ImGui::SmallButton(selectLabel)) {
            ed.selectSearchMatches();
            selectionSeen(ed);
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Select every match (Ctrl+A in the list)");
    }

    ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_None);
    // Rows touch each other, so a drag always has a row (and a drop line) under it.
    st.itemSpacing = ImGui::GetStyle().ItemSpacing;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));
    st.rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

    // The tree, in sibling order. While searching: the matches and their ancestors.
    std::vector<Entity> order = ed.hierarchyOrder();
    st.roots.clear();
    st.kids.clear();
    st.matches.clear();
    std::unordered_set<Entity> shown;
    if (st.searching) {
        for (Entity e : found) {
            st.matches.insert(e);
            for (Entity a = e; a != kNullEntity && shown.insert(a).second;) a = world.parent(a);
        }
    }
    for (Entity e : order) {
        if (st.searching && !shown.count(e)) continue;
        Entity p = world.parent(e);
        if (p == kNullEntity) st.roots.push_back(e);
        else st.kids[p].push_back(e);
    }

    // The selection changed somewhere else (viewport click, a command): bring the active entity into view.
    st.forceOpen.clear();
    if (st.seenSerial != ed.selectionSerial() || st.reveal) {
        st.seenSerial = ed.selectionSerial();
        st.reveal = false;
        st.scrollTo = ed.isSelectedValid() ? ed.selected() : kNullEntity;
        Entity p = st.scrollTo;
        for (int depth = 0; depth < 1024 && p != kNullEntity; ++depth) {
            p = world.parent(p);
            if (p != kNullEntity) st.forceOpen.insert(p);
        }
    }

    st.lastRows = std::move(st.rows);
    st.rows.clear();
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        for (ImGuiKey key : {ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_PageUp, ImGuiKey_PageDown, ImGuiKey_Home, ImGuiKey_End})
            if (ImGui::IsKeyPressed(key)) st.navKeyFrame = ImGui::GetFrameCount();
    // Copy: a row may not change the list, but be safe against it anyway.
    for (Entity e : std::vector<Entity>(st.roots)) drawEntityNode(ed, e, true);
    st.scrollTo = kNullEntity; // its row wasn't drawn (filtered out)
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left)) st.pendingClick = kNullEntity;

    // The rest of the panel: click to deselect, drop here to move to the top level
    // (at the end), right-click to create.
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float h = std::max(avail.y, ImGui::GetFrameHeight() * 2.0f);
    ImVec2 dropPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##empty", ImVec2(std::max(avail.x, 1.0f), h));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        ed.clearSelection();
        selectionSeen(ed);
    }
    ImGui::OpenPopupOnItemClick("empty_ctx", ImGuiPopupFlags_MouseButtonRight);
    if (ImGui::GetDragDropPayload() && ImGui::GetDragDropPayload()->IsDataType(kEntityPayload)) {
        ImGui::GetWindowDrawList()->AddText(ImVec2(dropPos.x + 4.0f, dropPos.y + 6.0f),
                                            ImGui::GetColorU32(ImGuiCol_TextDisabled), "Drop here: top level, at the end");
    }
    if (ImGui::BeginDragDropTarget()) {
        Entity dropped = kNullEntity;
        if (acceptEntityDrop(dropped) && world.valid(dropped)) {
            st.action = {};
            st.action.kind = HierarchyAction::Move;
            st.action.entities = ed.isSelected(dropped) ? ed.selection() : std::vector<Entity>{dropped};
        }
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload); p && p->Data)
            st.assetDrop = {std::string(static_cast<const char*>(p->Data)), kNullEntity};
        ImGui::EndDragDropTarget();
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, st.itemSpacing);
    const bool emptyMenu = ImGui::BeginPopup("empty_ctx");
    ImGui::PopStyleVar();
    if (emptyMenu) {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, st.itemSpacing);
        if (ImGui::BeginMenu("Create")) {
            createMenuItems(st.action, kNullEntity);
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Paste", "Ctrl+V")) setAction(HierarchyAction::Paste);
        if (ImGui::MenuItem("Select All", "Ctrl+A")) setAction(HierarchyAction::SelectAll);
        ImGui::PopStyleVar();
        ImGui::EndPopup();
    }

    // Keys while the hierarchy has focus (Ctrl+D / G / C / V are global).
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput && st.renaming == kNullEntity &&
        !st.renameEnded) {
        if (ed.isSelectedValid()) {
            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) setAction(HierarchyAction::Delete);
            if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) startRename(ed, ed.selected());
            if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) setAction(HierarchyAction::Focus);
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                ed.clearSelection();
                selectionSeen(ed);
            }
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            // With a search typed, "all" is what the list shows.
            if (st.searching) ed.selectSearchMatches();
            else ed.selectAll();
            selectionSeen(ed);
        }
    }

    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::End();

    applyHierarchyAction(ed);
    if (st.prefabAction.first != 0) {
        const auto [what, instance] = st.prefabAction;
        st.prefabAction = {0, kNullEntity};
        if (what == 1) ed.applyPrefab(instance);
        else if (what == 2) ed.revertPrefab(instance);
        else if (what == 4) ed.applyAddedObject(instance);
        else if (what == 5) ed.revertAddedObject(instance);
        else ed.unpackPrefab(instance);
    }
    if (!st.assetDrop.first.empty()) {
        const std::string path = std::move(st.assetDrop.first);
        const Entity parent = st.assetDrop.second;
        st.assetDrop = {};
        ed.placeAsset(path, parent != kNullEntity && ed.world().valid(parent) ? parent : kNullEntity);
    }
}

// =====================================================================================
// Stats
// =====================================================================================

void drawStats(Editor& ed) {
    if (!panels().stats) return;
    if (!ImGui::Begin(kStatsWindow, &panels().stats)) {
        ImGui::End();
        return;
    }
    const FrameTiming& t = ed.app().timing();
    const RenderStats& r = ed.app().renderer().stats();
    const char* mode = ed.mode() == Mode::Edit ? "Edit" : ed.mode() == Mode::Play ? "Play" : "Paused";

    if (ImGui::BeginTable("stats", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        auto row = [](const char* name) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(name);
            ImGui::TableSetColumnIndex(1);
        };
        row("FPS"); ImGui::Text("%.1f", t.fps);
        row("Frame"); ImGui::Text("%.2f ms", t.frameSeconds * 1000.0);
        row("Time"); ImGui::Text("%.1f s", t.timeSeconds);
        row("Fixed steps"); ImGui::Text("%llu", static_cast<unsigned long long>(t.fixedSteps));
        const GpuFrameTiming& gpu = ed.app().renderer().gpuFrameTiming();
        row("GPU");
        if (gpu.frame != 0) ImGui::Text("%.2f ms (%zu passes)", static_cast<double>(gpu.gpuMs), gpu.passes.size());
        else ImGui::TextDisabled("measuring...");
        row("Draw calls"); ImGui::Text("%u", r.drawCalls);
        row("Instances"); ImGui::Text("%u", r.instances);
        row("Triangles"); ImGui::Text("%u", r.triangles);
        row("Lights"); ImGui::Text("%u", r.lights);
        row("Entities"); ImGui::Text("%zu", ed.world().size());
        row("Mode"); ImGui::TextUnformatted(mode);
        row("Audio voices"); ImGui::Text("%d", ed.app().audio().activeVoices());
        ImGui::EndTable();
    }
    ImGui::End();
}

} // namespace sd::editor
