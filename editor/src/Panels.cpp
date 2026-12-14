// Editor panels: Hierarchy, Assets, Console (+ log capture), Stats.
// The Inspector and Scene settings live in Inspector.cpp; the Viewport in Viewport.cpp.
#include "Editor.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <spdlog/sinks/base_sink.h>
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

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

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
    std::string filter;
    Entity renaming = kNullEntity;
    std::string renameBuffer;
    bool renameFocus = false;
    bool renameEnded = false; // this frame (so the Esc that cancels a rename doesn't also deselect)
    HierarchyAction action;

    // Built at the start of each frame.
    std::vector<Entity> roots;
    std::unordered_map<Entity, std::vector<Entity>> kids;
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
        {"Empty", "empty"}, {"Cube", "cube"}, {"Sphere", "sphere"}, {"Plane", "plane"}, {"Light", "light"}};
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

// The search box: words match the name, "t:light" matches a component type. All must match.
struct FilterToken {
    bool type = false;
    std::string text;
};

std::vector<FilterToken> parseFilter(const std::string& filter) {
    std::vector<FilterToken> out;
    size_t i = 0;
    while (i < filter.size()) {
        while (i < filter.size() && filter[i] == ' ') ++i;
        size_t end = filter.find(' ', i);
        if (end == std::string::npos) end = filter.size();
        if (end > i) {
            FilterToken t;
            t.text = lower(filter.substr(i, end - i));
            if (t.text.rfind("t:", 0) == 0) {
                t.type = true;
                t.text.erase(0, 2);
            }
            out.push_back(std::move(t));
        }
        i = end;
    }
    return out;
}

bool matchesFilter(Editor& ed, Entity e, const std::vector<FilterToken>& tokens) {
    World& world = ed.world();
    const std::string name = lower(ed.entityLabel(e));
    for (const FilterToken& t : tokens) {
        if (!t.type) {
            if (name.find(t.text) == std::string::npos) return false;
            continue;
        }
        bool any = false;
        for (const ComponentInfo& c : components())
            if (c.has(world, e) && lower(c.name).find(t.text) != std::string::npos) {
                any = true;
                break;
            }
        if (!any) return false;
    }
    return true;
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
    if (tree && st.forceOpen.count(e)) ImGui::SetNextItemOpen(true);
    if (hidden) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    bool open = ImGui::TreeNodeEx("##node", flags, "%s", label.c_str());
    if (hidden) ImGui::PopStyleColor();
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
        for (Entity c : kids) drawEntityNode(ed, c, true);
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
        ed.createEntity(a.text, world.valid(a.entity) ? a.entity : kNullEntity);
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
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "Search name, or t:Type", &st.filter);
    ImGui::SetItemTooltip("Words match the name; t:light matches entities with a component whose\ntype contains \"light\". Everything typed must match.");

    ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_None);
    // Rows touch each other, so a drag always has a row (and a drop line) under it.
    st.itemSpacing = ImGui::GetStyle().ItemSpacing;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));
    st.rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

    // The tree, in sibling order.
    std::vector<Entity> order = ed.hierarchyOrder();
    st.roots.clear();
    st.kids.clear();
    for (Entity e : order) {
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
    const std::vector<FilterToken> tokens = parseFilter(st.filter);
    if (!tokens.empty()) {
        // Flat list of matches.
        for (Entity e : order)
            if (matchesFilter(ed, e, tokens)) drawEntityNode(ed, e, false);
        if (st.rows.empty()) ImGui::TextDisabled("No matches");
    } else {
        // Copy: a row may not change the list, but be safe against it anyway.
        for (Entity e : std::vector<Entity>(st.roots)) drawEntityNode(ed, e, true);
    }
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
            if (!tokens.empty()) ed.setSelection(st.rows, ed.selected());
            else ed.selectAll();
            selectionSeen(ed);
        }
    }

    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::End();

    applyHierarchyAction(ed);
}

// =====================================================================================
// Assets
// =====================================================================================

namespace {

struct DirEntry {
    fs::path path;
    std::string name;
    bool isDir = false;
    uintmax_t size = 0;
};

struct AssetsState {
    fs::path current; // folder shown on the right
    std::map<fs::path, std::vector<DirEntry>> cache;
    double cacheTime = -1.0;
    std::unordered_map<std::string, SoundRef> sounds;
    std::string meshFilter;
};

AssetsState& assetsState() {
    static AssetsState state;
    return state;
}

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

const std::vector<DirEntry>& listDir(const fs::path& dir) {
    AssetsState& st = assetsState();
    auto it = st.cache.find(dir);
    if (it != st.cache.end()) return it->second;
    std::vector<DirEntry> out;
    std::error_code ec;
    for (fs::directory_iterator i(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && i != end;
         i.increment(ec)) {
        DirEntry d;
        d.path = i->path();
        d.name = d.path.filename().string();
        if (d.name.empty() || d.name[0] == '.') continue; // hidden files
        std::error_code e2;
        d.isDir = i->is_directory(e2);
        if (!d.isDir) d.size = i->file_size(e2);
        out.push_back(std::move(d));
    }
    std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) {
        if (a.isDir != b.isDir) return a.isDir;
        return lower(a.name) < lower(b.name);
    });
    return st.cache.emplace(dir, std::move(out)).first->second;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isScene(const std::string& name) {
    std::string n = lower(name);
    return endsWith(n, ".scene.json") || endsWith(n, ".scene");
}
bool isWav(const std::string& name) { return endsWith(lower(name), ".wav"); }

void folderTree(const fs::path& dir, const std::string& label) {
    AssetsState& st = assetsState();
    bool hasSubdirs = false;
    for (const DirEntry& d : listDir(dir))
        if (d.isDir) {
            hasSubdirs = true;
            break;
        }
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth;
    if (!hasSubdirs) flags |= ImGuiTreeNodeFlags_Leaf;
    if (st.current == dir) flags |= ImGuiTreeNodeFlags_Selected;
    // A folder on the way to the current one starts open.
    std::string cur = st.current.generic_string(), here = dir.generic_string();
    if (cur.size() > here.size() && cur.compare(0, here.size(), here) == 0) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    bool open = ImGui::TreeNodeEx(here.c_str(), flags, "%s", label.c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) st.current = dir;
    if (open) {
        for (const DirEntry& d : listDir(dir))
            if (d.isDir) folderTree(d.path, d.name);
        ImGui::TreePop();
    }
}

std::string sizeText(uintmax_t bytes) {
    char buf[32];
    if (bytes < 1024) std::snprintf(buf, sizeof(buf), "%u B", static_cast<unsigned>(bytes));
    else if (bytes < 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    else std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    return buf;
}

void filesTab(Editor& ed) {
    AssetsState& st = assetsState();
    std::error_code ec;
    fs::path root = ed.projectDir().empty() ? fs::current_path(ec) : fs::absolute(ed.projectDir(), ec);
    root = root.lexically_normal();
    if (!root.has_filename() && root.has_relative_path()) root = root.parent_path(); // drop a trailing separator
    if (st.current.empty() || st.current.generic_string().rfind(root.generic_string(), 0) != 0 ||
        !fs::is_directory(st.current, ec))
        st.current = root;

    // Refresh the cached listings every ~2 s, or on demand.
    double now = nowSeconds();
    bool refresh = ImGui::Button("Refresh");
    if (refresh || now - st.cacheTime > 2.0) {
        st.cache.clear();
        st.cacheTime = now;
    }

    // Breadcrumb: root > sub > sub
    ImGui::SameLine();
    fs::path rel = st.current.lexically_relative(root);
    fs::path walk = root;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, ImGui::GetStyle().ItemSpacing.y));
    if (ImGui::SmallButton(root.filename().string().empty() ? root.string().c_str() : root.filename().string().c_str()))
        st.current = root;
    int depth = 0;
    for (const fs::path& part : rel) {
        if (part == ".") continue;
        walk /= part;
        ImGui::SameLine();
        ImGui::TextDisabled(">");
        ImGui::SameLine();
        ImGui::PushID(depth++);
        if (ImGui::SmallButton(part.string().c_str())) st.current = walk;
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::Separator();

    // Left: folder tree. Right: contents of the current folder.
    ImGui::BeginChild("folders", ImVec2(ImGui::GetFontSize() * 12.0f, 0),
                      ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    folderTree(root, root.filename().string().empty() ? root.string() : root.filename().string());
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("files", ImVec2(0, 0));
    if (st.current != root && ImGui::Selectable("..", false, ImGuiSelectableFlags_AllowDoubleClick) &&
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        st.current = st.current.parent_path();

    fs::path next; // folder to enter (applied after the loop: the listing may be invalidated)
    if (ImGui::BeginTable("files_table", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("size", ImGuiTableColumnFlags_WidthFixed);
        int row = 0;
        for (const DirEntry& d : listDir(st.current)) {
            ImGui::PushID(row++);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const bool scene = !d.isDir && isScene(d.name);
            std::string label = d.isDir ? "[" + d.name + "]" : d.name;
            if (scene) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.8f, 1.0f, 1.0f));
            bool clicked = ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick);
            if (scene) ImGui::PopStyleColor();
            if (clicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if (d.isDir) next = d.path;
                else if (scene) ed.openScene(d.path.string());
            }
            if (scene) ImGui::SetItemTooltip("Double-click to open");
            if (ImGui::BeginPopupContextItem("file_ctx")) {
                if (scene && ImGui::MenuItem("Open scene")) ed.openScene(d.path.string());
                if (ImGui::MenuItem("Copy path")) ImGui::SetClipboardText(d.path.generic_string().c_str());
                ImGui::EndPopup();
            }

            ImGui::TableSetColumnIndex(1);
            if (!d.isDir && isWav(d.name) && ed.app().audio().available()) {
                if (ImGui::SmallButton("Play")) {
                    std::string key = d.path.string();
                    SoundRef& sound = st.sounds[key];
                    if (!sound) sound = ed.app().audio().loadFile(key);
                    if (sound) ed.app().audio().play(sound);
                }
            }
            ImGui::TableSetColumnIndex(2);
            if (!d.isDir) ImGui::TextDisabled("%s", sizeText(d.size).c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    if (!next.empty()) st.current = next;
    if (refresh) st.sounds.clear(); // pick up re-exported sounds
}

void meshesTab(Editor& ed) {
    AssetsState& st = assetsState();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##meshfilter", "Search", &st.meshFilter);
    ImGui::TextDisabled("Drag a mesh onto a Mesh field in the Inspector.");
    ImGui::BeginChild("mesh_list");
    std::string needle = lower(st.meshFilter);
    for (const std::string& name : ed.meshes().names()) {
        if (!needle.empty() && lower(name).find(needle) == std::string::npos) continue;
        ImGui::Selectable(name.c_str());
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload(kMeshPayload, name.c_str(), name.size() + 1);
            ImGui::Text("Mesh: %s", name.c_str());
            ImGui::EndDragDropSource();
        }
    }
    ImGui::EndChild();
}

} // namespace

void drawAssets(Editor& ed) {
    if (!panels().assets) return;
    if (!ImGui::Begin(kAssetsWindow, &panels().assets)) {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTabBar("assets_tabs")) {
        if (ImGui::BeginTabItem("Files")) {
            filesTab(ed);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Meshes")) {
            meshesTab(ed);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// =====================================================================================
// Console
// =====================================================================================

std::mutex& capturedLogMutex();

namespace {

constexpr size_t kMaxLogLines = 3000;

// Keeps formatted lines (no colour codes) in capturedLog(). spdlog may call it
// from any thread (e.g. audio), so the deque is guarded by capturedLogMutex().
class CaptureSink final : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t buf;
        formatter_->format(msg, buf);
        std::string text(buf.data(), buf.size());
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
        std::lock_guard lock(capturedLogMutex());
        std::deque<LogLine>& log = capturedLog();
        log.push_back({static_cast<int>(msg.level), std::move(text)});
        while (log.size() > kMaxLogLines) log.pop_front();
    }
    void flush_() override {}
};

struct ConsoleState {
    bool showInfo = true, showWarn = true, showError = true;
    ImGuiTextFilter filter;
    size_t lastCount = 0;
    bool scrollToBottom = false;
};

ConsoleState& consoleState() {
    static ConsoleState state;
    return state;
}

ImVec4 levelColor(int level) {
    switch (level) {
    case spdlog::level::trace:
    case spdlog::level::debug:
        return ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
    case spdlog::level::warn:
        return ImVec4(1.0f, 0.8f, 0.3f, 1.0f);
    case spdlog::level::err:
    case spdlog::level::critical:
        return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
    default:
        return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }
}

bool levelShown(const ConsoleState& st, int level) {
    if (level >= spdlog::level::err) return st.showError;
    if (level == spdlog::level::warn) return st.showWarn;
    return st.showInfo;
}

} // namespace

// Guards capturedLog(). Not declared in Editor.h yet; Editor::clearLog() should lock it:
//   std::mutex& capturedLogMutex();
std::mutex& capturedLogMutex() {
    static std::mutex m;
    return m;
}

std::deque<LogLine>& capturedLog() {
    static std::deque<LogLine> lines;
    return lines;
}

void installLogCapture() {
    static bool installed = false;
    if (installed) return;
    installed = true;
    log::init(); // make sure the "standard" logger is the default before adding to it
    auto sink = std::make_shared<CaptureSink>();
    sink->set_pattern("[%H:%M:%S.%e] [%l] %v");
    spdlog::default_logger()->sinks().push_back(std::move(sink));
}

void drawConsole(Editor& ed) {
    (void)ed;
    if (!panels().console) return;
    if (!ImGui::Begin(kConsoleWindow, &panels().console)) {
        ImGui::End();
        return;
    }
    ConsoleState& st = consoleState();

    bool clear = ImGui::Button("Clear");
    ImGui::SameLine();
    bool copy = ImGui::Button("Copy");
    ImGui::SameLine();
    ImGui::Checkbox("Info", &st.showInfo);
    ImGui::SameLine();
    ImGui::Checkbox("Warn", &st.showWarn);
    ImGui::SameLine();
    ImGui::Checkbox("Error", &st.showError);
    ImGui::SameLine();
    st.filter.Draw("##filter", -FLT_MIN);
    if (ImGui::IsItemHovered() && !st.filter.IsActive()) ImGui::SetTooltip("Filter (\"word,-exclude\")");
    ImGui::Separator();

    ImGui::BeginChild("log", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    {
        // Held while drawing: other threads only wait for the length of this panel.
        std::lock_guard lock(capturedLogMutex());
        std::deque<LogLine>& log = capturedLog();
        if (clear) {
            log.clear();
            st.lastCount = 0;
        }
        std::vector<int> visible;
        visible.reserve(log.size());
        for (size_t i = 0; i < log.size(); ++i)
            if (levelShown(st, log[i].level) && st.filter.PassFilter(log[i].text.c_str()))
                visible.push_back(static_cast<int>(i));

        if (copy) {
            std::string all;
            for (int i : visible) all += log[static_cast<size_t>(i)].text + "\n";
            ImGui::SetClipboardText(all.c_str());
        }

        // Follow new lines only if the view was already at the bottom.
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visible.size()));
        while (clipper.Step())
            for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
                const LogLine& line = log[static_cast<size_t>(visible[static_cast<size_t>(r)])];
                ImGui::PushStyleColor(ImGuiCol_Text, levelColor(line.level));
                ImGui::TextUnformatted(line.text.c_str());
                ImGui::PopStyleColor();
            }
        if (log.size() != st.lastCount && atBottom) st.scrollToBottom = true;
        st.lastCount = log.size();
    }
    if (st.scrollToBottom) {
        ImGui::SetScrollHereY(1.0f);
        st.scrollToBottom = false;
    }
    ImGui::EndChild();
    ImGui::End();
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
