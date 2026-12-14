// UI Editor panels: widget palette, hierarchy and inspector (see UiEditor.h).
#include "UiEditorInternal.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace sd::editor::uied {

namespace {

constexpr const char* kNodePayload = "SD_UI_NODE";

void sectionHeader(const char* icon, const char* text) {
    const theme::Palette& p = theme::palette();
    ImGui::PushStyleColor(ImGuiCol_Text, p.textDim);
    ImGui::TextUnformatted(theme::label(icon, text).c_str());
    ImGui::PopStyleColor();
}

ImU32 col(const ImVec4& c, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a)); }

// --- Property rows ---------------------------------------------------------------------

bool beginProps(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, 96.0f * scale());
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}
void prop(const char* label, const char* tip = nullptr) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
}
// After an edit widget: a finished drag / edit ends the undo merge.
void done(Doc& d) {
    if (ImGui::IsItemDeactivated()) d.mergeKey.clear();
}

bool openSection(const char* icon, const char* title, bool defaultOpen = true) {
    State& s = state();
    ImGui::PushID(title);
    ImGui::PushID(s.sectionsGeneration);
    if (s.sectionsGeneration > 0) ImGui::SetNextItemOpen(s.sectionsOpen || defaultOpen, ImGuiCond_Appearing);
    theme::pushHeaderColors();
    const bool open = ImGui::CollapsingHeader(theme::label(icon, title).c_str(), defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    theme::popHeaderColors();
    ImGui::PopID();
    ImGui::PopID();
    return open;
}

// --- Size fields -------------------------------------------------------------------------

const char* kUnits[] = {"Auto", "Px", "%", "Fill"};

bool sizeField(const char* id, UiSize& size, float current) {
    bool changed = false;
    ImGui::PushID(id);
    const float w = ImGui::GetContentRegionAvail().x;
    const float unitW = 58.0f * scale();
    ImGui::SetNextItemWidth(unitW);
    int unit = static_cast<int>(size.unit);
    if (ImGui::Combo("##unit", &unit, kUnits, 4)) {
        const UiUnit u = static_cast<UiUnit>(unit);
        if (u == UiUnit::Px) size = px(std::round(current));
        else if (u == UiUnit::Percent) size = percent(100.0f);
        else if (u == UiUnit::Fill) size = fill(1.0f);
        else size = autoSize();
        changed = true;
    }
    ImGui::SameLine(0, 4.0f * scale());
    ImGui::SetNextItemWidth(std::max(40.0f, w - unitW - 4.0f * scale()));
    if (size.unit == UiUnit::Auto) {
        ImGui::BeginDisabled();
        float c = current;
        ImGui::DragFloat("##v", &c, 1.0f, 0.0f, 0.0f, "%.0f (content)");
        ImGui::EndDisabled();
    } else {
        const char* fmt = size.unit == UiUnit::Percent ? "%.1f %%" : size.unit == UiUnit::Fill ? "weight %.2f" : "%.0f px";
        const float speed = size.unit == UiUnit::Fill ? 0.05f : size.unit == UiUnit::Percent ? 0.25f : 1.0f;
        changed |= ImGui::DragFloat("##v", &size.value, speed, 0.0f, 100000.0f, fmt);
    }
    ImGui::PopID();
    return changed;
}

bool edgesField(const char* id, UiEdges& e) {
    float v[4] = {e.left, e.top, e.right, e.bottom};
    ImGui::PushID(id);
    const bool changed = ImGui::DragFloat4("##e", v, 0.5f, 0.0f, 10000.0f, "%.0f");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Left, top, right, bottom");
    ImGui::PopID();
    if (changed) e = UiEdges(v[0], v[1], v[2], v[3]);
    return changed;
}

// --- Anchor presets ----------------------------------------------------------------------

// Which preset (h, v in 0..3) a node's anchor matches; -1 if none.
int presetAxis(const UiLayout& L, int axis) {
    const UiSize& size = axis == 0 ? L.width : L.height;
    if (size.unit == UiUnit::Fill || (size.unit == UiUnit::Percent && size.value >= 99.99f)) return 3;
    const float a = L.anchor[axis];
    if (std::fabs(L.pivot[axis] - a) > 1e-3f) return -1;
    if (a == 0.0f) return 0;
    if (a == 0.5f) return 1;
    if (a == 1.0f) return 2;
    return -1;
}

// A small picture of a preset: the parent box, the node, the anchor point / stretch lines.
void drawPresetIcon(ImDrawList* dl, ImVec2 a, ImVec2 b, int h, int v, bool on) {
    const theme::Palette& p = theme::palette();
    const ImU32 frame = on ? col(p.accent) : IM_COL32(150, 154, 164, 255);
    const ImU32 red = IM_COL32(235, 85, 85, 255);
    const float pad = (b.x - a.x) * 0.16f;
    const ImVec2 o(a.x + pad, a.y + pad), q(b.x - pad, b.y - pad);
    dl->AddRect(o, q, frame, 0.0f, 0, 1.0f);
    const float w = q.x - o.x, hgt = q.y - o.y;
    // The node.
    auto pos = [&](int k, float lo, float len, float size) { return k == 3 ? lo : lo + (len - size) * 0.5f * static_cast<float>(k); };
    const float nw = h == 3 ? w : w * 0.42f, nh = v == 3 ? hgt : hgt * 0.42f;
    const ImVec2 n0(pos(h, o.x, w, nw), pos(v, o.y, hgt, nh));
    dl->AddRectFilled(n0, ImVec2(n0.x + nw, n0.y + nh), on ? col(p.accent, 0.55f) : IM_COL32(110, 114, 124, 255));
    // Anchor: a red dot, or red arrows across for stretch.
    if (h == 3) dl->AddLine(ImVec2(o.x - 2, o.y + hgt * 0.5f), ImVec2(q.x + 2, o.y + hgt * 0.5f), red, 1.5f);
    if (v == 3) dl->AddLine(ImVec2(o.x + w * 0.5f, o.y - 2), ImVec2(o.x + w * 0.5f, q.y + 2), red, 1.5f);
    if (h != 3 && v != 3) dl->AddCircleFilled(ImVec2(o.x + w * 0.5f * h, o.y + hgt * 0.5f * v), 2.5f, red);
    else if (h != 3) dl->AddLine(ImVec2(o.x + w * 0.5f * h, o.y), ImVec2(o.x + w * 0.5f * h, q.y), red, 1.5f);
    else if (v != 3) dl->AddLine(ImVec2(o.x, o.y + hgt * 0.5f * v), ImVec2(q.x, o.y + hgt * 0.5f * v), red, 1.5f);
}

} // namespace

void drawAnchorPresetGrid(Editor& ed, Doc& d, UiNode& n) {
    const float cell = 40.0f * scale();
    const char* cols[] = {"left", "center", "right", "stretch"};
    const char* rows[] = {"top", "middle", "bottom", "stretch"};
    const int curH = n.layout.absolute ? presetAxis(n.layout, 0) : -1;
    const int curV = n.layout.absolute ? presetAxis(n.layout, 1) : -1;
    ImGui::TextDisabled("Anchor presets  (Shift: also move it there)");
    ImGui::Dummy(ImVec2(56.0f * scale(), 0));
    for (int h = 0; h < 4; ++h) {
        ImGui::SameLine(56.0f * scale() + h * (cell + 4.0f * scale()));
        ImGui::TextDisabled("%s", cols[h]);
    }
    for (int v = 0; v < 4; ++v) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", rows[v]);
        for (int h = 0; h < 4; ++h) {
            ImGui::SameLine(56.0f * scale() + h * (cell + 4.0f * scale()));
            ImGui::PushID(v * 4 + h);
            const ImVec2 a = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##preset", ImVec2(cell, cell))) {
                const bool keep = !ImGui::GetIO().KeyShift;
                for (UiNode* m : selectedNodes(d)) uiApplyAnchorPreset(ed, m, h, v, keep);
                ImGui::CloseCurrentPopup();
            }
            const bool hov = ImGui::IsItemHovered();
            const bool on = h == curH && v == curV;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(a, ImVec2(a.x + cell, a.y + cell), hov ? IM_COL32(255, 255, 255, 30) : IM_COL32(0, 0, 0, 60), 4.0f);
            if (on) dl->AddRect(a, ImVec2(a.x + cell, a.y + cell), col(theme::palette().accent), 4.0f, 0, 1.5f);
            drawPresetIcon(dl, a, ImVec2(a.x + cell, a.y + cell), h, v, on);
            if (hov) ImGui::SetTooltip("%s / %s", rows[v], cols[h]);
            ImGui::PopID();
        }
    }
}

// --- Palette -----------------------------------------------------------------------------

void drawPalette(Editor& ed, Doc& d) {
    const float sc = scale();
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 8.0f * sc, ImGui::GetCursorPosY() + 6.0f * sc));
    sectionHeader(ICON_FA_SHAPES, "Widgets");
    const char* kinds[] = {"panel", "label", "button", "image", "toggle", "slider", "progress", "input", "dropdown", "scroll", "column", "row", "node"};
    const float avail = ImGui::GetContentRegionAvail().x - 12.0f * sc;
    const float gap = 4.0f * sc;
    const float w = std::floor((avail - gap) * 0.5f);
    const float h = std::round(ImGui::GetFontSize() + 12.0f * sc);
    ImGui::BeginDisabled(d.preview);
    for (size_t i = 0; i < std::size(kinds); ++i) {
        const std::string kind = kinds[i];
        if (i % 2 == 0) ImGui::SetCursorPosX(8.0f * sc);
        else ImGui::SameLine(0, gap);
        ImGui::PushID(kinds[i]);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::Button("##w", ImVec2(w, h))) uiAddWidget(ed, kind);
        const bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetTooltip("Click to add to the selection (or the root); drag onto the canvas or the hierarchy");
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload(kUiWidgetPayload, kind.c_str(), kind.size() + 1);
            ImGui::Text("%s  %s", kindIcon(kind), kindLabel(kind).c_str());
            ImGui::EndDragDropSource();
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float ty = p.y + (h - ImGui::GetFontSize()) * 0.5f;
        dl->AddText(ImVec2(p.x + 8.0f * sc, ty), col(kindColor(kind)), kindIcon(kind));
        dl->AddText(ImVec2(p.x + 30.0f * sc, ty), ImGui::GetColorU32(ImGuiCol_Text), kindLabel(kind).c_str());
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::Dummy(ImVec2(0, 6.0f * sc));
}

// --- Hierarchy ---------------------------------------------------------------------------

namespace {

struct DropAction {
    std::string nodePath; // move this node...
    std::string widget;   // ...or add this widget
    std::string target;
    int where = 0;        // -1 before, 0 into, 1 after
    bool pending = false;
};

void rowMenu(Editor& ed, Doc& d, UiNode& n) {
    const bool isRoot = &n == d.root;
    if (ImGui::BeginMenu(theme::label(ICON_FA_PLUS, "Add Child").c_str())) {
        for (const char* k : {"panel", "label", "button", "image", "toggle", "slider", "progress", "input", "dropdown", "scroll", "column", "row", "node"})
            if (ImGui::MenuItem((std::string(kindIcon(k)) + "  " + kindLabel(k)).c_str())) uiAddWidget(ed, k, &n);
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem(theme::label(ICON_FA_PEN, "Rename").c_str(), "F2")) {
        state().renaming = pathOf(d, &n);
        state().renameBuffer = n.id();
        state().renameFocus = true;
    }
    if (ImGui::MenuItem(theme::label(ICON_FA_CLONE, "Duplicate").c_str(), "Ctrl+D", false, !isRoot)) uiDuplicateSelection(ed);
    if (ImGui::MenuItem(theme::label(ICON_FA_COPY, "Copy").c_str(), "Ctrl+C", false, !isRoot)) copySelection(d);
    if (ImGui::MenuItem(theme::label(ICON_FA_PASTE, "Paste Inside").c_str(), "Ctrl+V", false, !state().clipboard.empty())) pasteInto(ed, d, &n);
    ImGui::Separator();
    if (ImGui::MenuItem(theme::label(ICON_FA_ARROW_UP, "Move Up").c_str(), nullptr, false, !isRoot && n.indexInParent() > 0)) moveInParent(ed, d, &n, -1);
    if (ImGui::MenuItem(theme::label(ICON_FA_ARROW_DOWN, "Move Down").c_str(), nullptr, false,
                        !isRoot && n.parent() && n.indexInParent() + 1 < n.parent()->children().size()))
        moveInParent(ed, d, &n, 1);
    if (ImGui::MenuItem(theme::label(ICON_FA_TURN_UP, "Select Parent").c_str(), nullptr, false, !isRoot && n.parent()))
        setSelection(d, {n.parent()});
    ImGui::Separator();
    if (ImGui::MenuItem(theme::label(ICON_FA_TRASH_CAN, "Delete").c_str(), "Del", false, !isRoot)) deleteNodes(ed, d, selectedNodes(d));
}

void drawRow(Editor& ed, Doc& d, UiNode& n, DropAction& drop) {
    if (n.removed()) return;
    State& s = state();
    const std::string path = pathOf(d, &n);
    const bool selected = std::find(d.selection.begin(), d.selection.end(), path) != d.selection.end();
    bool hasKids = false;
    for (const auto& c : n.children()) hasKids = hasKids || !c->removed();
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_FramePadding;
    if (!hasKids) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (selected) flags |= ImGuiTreeNodeFlags_Selected;
    const std::string type = n.typeName();
    const bool renaming = &n != d.root && !s.renaming.empty() && s.renaming == path && !d.preview; // the root has path ""
    ImGui::PushID(path.c_str());
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * scale(), 3.0f * scale()));
    const bool open = ImGui::TreeNodeEx("##row", flags, "%s", "");
    ImGui::PopStyleVar();
    const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
    if (ImGui::IsItemHovered()) s.hoverPath = path;
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen() && !d.preview) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.KeyCtrl) {
            std::vector<UiNode*> sel = selectedNodes(d);
            auto it = std::find(sel.begin(), sel.end(), &n);
            if (it != sel.end()) sel.erase(it);
            else sel.push_back(&n);
            setSelection(d, sel, it == sel.end() ? &n : nullptr);
        } else {
            setSelection(d, {&n});
        }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !d.preview && &n != d.root) {
        s.renaming = path;
        s.renameBuffer = n.id();
        s.renameFocus = true;
    }
    if (ImGui::BeginPopupContextItem("##ctx")) {
        if (!selected) setSelection(d, {&n});
        rowMenu(ed, d, n);
        ImGui::EndPopup();
    }
    // Drag a row to reparent / reorder it.
    if (&n != d.root && !d.preview && ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kNodePayload, path.c_str(), path.size() + 1);
        ImGui::Text("%s  %s", kindIcon(type), nodeLabel(n).c_str());
        ImGui::EndDragDropSource();
    }
    if (!d.preview && ImGui::BeginDragDropTarget()) {
        const float y = ImGui::GetIO().MousePos.y;
        const float h = rmax.y - rmin.y;
        int where = 0;
        if (&n != d.root) {
            if (y < rmin.y + h * 0.28f) where = -1;
            else if (y > rmax.y - h * 0.28f && !(hasKids && open)) where = 1;
        }
        if (where == 0 && !isContainer(n) && &n != d.root) where = y < (rmin.y + rmax.y) * 0.5f ? -1 : 1;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 c = IM_COL32(255, 70, 190, 255);
        if (where == 0) dl->AddRect(rmin, rmax, c, 3.0f, 0, 2.0f);
        else dl->AddLine(ImVec2(rmin.x, where < 0 ? rmin.y : rmax.y), ImVec2(rmax.x, where < 0 ? rmin.y : rmax.y), c, 2.5f);
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kNodePayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            drop = {static_cast<const char*>(p->Data), {}, path, where, true};
        } else if (const ImGuiPayload* w = ImGui::AcceptDragDropPayload(kUiWidgetPayload, ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            drop = {{}, static_cast<const char*>(w->Data), path, where, true};
        }
        ImGui::EndDragDropTarget();
    }

    // The label: icon, name, a hint of the text; an eye to hide.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float x0 = ImGui::GetItemRectMin().x + ImGui::GetTreeNodeToLabelSpacing();
    const float ty = rmin.y + (rmax.y - rmin.y - ImGui::GetFontSize()) * 0.5f;
    const theme::Palette& pal = theme::palette();
    const float alpha = n.visible() ? 1.0f : 0.45f;
    dl->AddText(ImVec2(x0, ty), col(kindColor(type), alpha), kindIcon(type));
    const float nameX = x0 + 20.0f * scale();
    if (renaming) {
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(nameX, rmin.y));
        ImGui::SetNextItemWidth(rmax.x - nameX - 4.0f);
        if (s.renameFocus) {
            ImGui::SetKeyboardFocusHere();
            s.renameFocus = false;
        }
        const bool enter = ImGui::InputText("##rename", &s.renameBuffer, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (enter || ImGui::IsItemDeactivated()) {
            std::string name = s.renameBuffer;
            if (!ImGui::IsKeyPressed(ImGuiKey_Escape) && name != n.id()) {
                if (!name.empty() && d.root->find(name) && d.root->find(name) != &n) name = uniqueName(d, name);
                record(ed, d, "Rename " + nodeLabel(n));
                n.setId(name);
                changed(d);
            }
            s.renaming.clear();
        }
    } else {
        const std::string name = &n == d.root ? (n.id().empty() ? std::string("root") : n.id()) : nodeLabel(n);
        dl->AddText(ImVec2(nameX, ty), col(n.id().empty() ? pal.textDim : pal.text, alpha), name.c_str());
        std::string hint;
        if (!dynamic_cast<UiDropdown*>(&n) && !n.text().empty()) hint = n.text();
        else if (n.layout.absolute && &n != d.root) hint = "";
        if (!hint.empty()) {
            // Without rich-text tags, on one line.
            std::string plain;
            bool tag = false;
            for (char c : hint) {
                if (c == '<') tag = true;
                else if (c == '>') tag = false;
                else if (!tag && c != '\n') plain += c;
            }
            if (plain.size() > 28) plain = plain.substr(0, 26) + "...";
            const float hx = nameX + ImGui::CalcTextSize(name.c_str()).x + 8.0f * scale();
            const float clipRight = rmax.x - ((n.layout.absolute ? 46.0f : 26.0f) * scale()); // before the pin and the eye
            dl->PushClipRect(rmin, ImVec2(clipRight, rmax.y), true);
            dl->AddText(ImVec2(hx, ty), col(pal.textFaint, alpha), ("\"" + plain + "\"").c_str());
            dl->PopClipRect();
        }
        if (n.layout.absolute && &n != d.root) {
            // A small pin: positioned by anchor (out of the flow).
            dl->AddText(ImVec2(rmax.x - 40.0f * scale(), ty), col(pal.textFaint), ICON_FA_THUMBTACK);
        }
    }
    // Visibility toggle.
    if (&n != d.root) {
        ImGui::SetCursorScreenPos(ImVec2(rmax.x - 22.0f * scale(), rmin.y));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f * scale(), 3.0f * scale()));
        ImGui::PushStyleColor(ImGuiCol_Text, n.visible() ? pal.textDim : pal.textFaint);
        if (ImGui::SmallButton(n.visible() ? ICON_FA_EYE : ICON_FA_EYE_SLASH) && !d.preview) {
            record(ed, d, n.visible() ? "Hide " + nodeLabel(n) : "Show " + nodeLabel(n));
            n.setVisible(!n.visible());
            changed(d);
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Visible (saved with the document)");
    }
    if (open && hasKids) {
        for (size_t i = 0; i < n.children().size(); ++i) drawRow(ed, d, *n.children()[i], drop);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

} // namespace

void drawHierarchyPanel(Editor& ed, Doc& d) {
    State& s = state();
    const float sc = scale();
    ImGui::Separator();
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 8.0f * sc, ImGui::GetCursorPosY() + 4.0f * sc));
    sectionHeader(ICON_FA_LIST, "Hierarchy");
    s.hoverPath.clear();
    if (!d.root) return;
    DropAction drop;
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 14.0f * sc);
    if (ImGui::BeginChild("##uitree", ImVec2(0, 0), ImGuiChildFlags_None)) {
        drawRow(ed, d, *d.root, drop);
        // Keys while the tree has focus.
        if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput && !d.preview) {
            if (ImGui::IsKeyPressed(ImGuiKey_F2))
                if (UiNode* a = activeNode(d); a && a != d.root) {
                    s.renaming = pathOf(d, a);
                    s.renameBuffer = a->id();
                    s.renameFocus = true;
                }
            if (ImGui::IsKeyPressed(ImGuiKey_Delete)) deleteNodes(ed, d, selectedNodes(d));
        }
        ImGui::Dummy(ImVec2(0, 24.0f * sc));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    if (!drop.pending) return;
    UiNode* target = nodeAt(d, drop.target);
    if (!target) return;
    UiNode* parent = drop.where == 0 ? target : target->parent();
    size_t index = drop.where == 0 ? static_cast<size_t>(-1) : target->indexInParent() + (drop.where > 0 ? 1 : 0);
    if (!parent) return;
    if (!drop.widget.empty()) {
        uiAddWidget(ed, drop.widget, parent, nullptr, index);
    } else if (UiNode* moved = nodeAt(d, drop.nodePath)) {
        if (!uiReparent(ed, moved, parent, index)) ed.notify("A node can't go inside itself", NotifyKind::Warning);
    }
}

// --- Inspector ---------------------------------------------------------------------------

namespace {

// The style states the inspector edits ("all" writes every state).
UiVisual* stateVisual(UiStyle& s, const std::string& which) {
    if (which == "hover") return &s.hover;
    if (which == "pressed") return &s.pressed;
    if (which == "focused") return &s.focused;
    if (which == "disabled") return &s.disabled;
    return &s.normal;
}

template <typename F> void forStates(UiStyle& s, const std::string& which, F fn) {
    if (which == "all") {
        for (UiVisual* v : {&s.normal, &s.hover, &s.pressed, &s.focused, &s.disabled}) fn(*v);
    } else {
        fn(*stateVisual(s, which));
    }
}

bool colorField(const char* id, vec4& c) {
    return ImGui::ColorEdit4(id, &c.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_Uint8);
}

void textureField(Editor& ed, Doc& d, const char* id, const std::string& current, const std::function<void(UiNode&, const std::string&, TextureRef)>& set) {
    std::string path = current;
    ImGui::PushID(id);
    const bool enter = ImGui::InputTextWithHint("##path", "textures/... (drag an image here)", &path, ImGuiInputTextFlags_EnterReturnsTrue);
    std::string dropped;
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kAssetPayload)) dropped = static_cast<const char*>(p->Data);
        ImGui::EndDragDropTarget();
    }
    ImGui::PopID();
    if (!dropped.empty()) path = dropped;
    if ((enter || !dropped.empty()) && path != current) {
        TextureRef tex = path.empty() ? nullptr : ed.app().renderer().loadTexture(ed.assetRelative(path).empty() ? path : ed.assetRelative(path));
        const std::string rel = ed.assetRelative(path).empty() ? path : ed.assetRelative(path);
        editSelected(ed, d, "Image", {}, [&](UiNode& m) { set(m, rel, tex); });
    }
}

void documentSection(Editor& ed, Doc& d) {
    if (!openSection(ICON_FA_FILE, "Document")) return;
    if (beginProps("##doc")) {
        prop("Reference", "The resolution the document is designed at: 1 UI unit = 1 pixel there; other screens scale it");
        vec2 ref = d.info.reference;
        if (ImGui::DragFloat2("##ref", &ref.x, 1.0f, 16.0f, 8192.0f, "%.0f")) {
            record(ed, d, "Reference Resolution", "doc-ref");
            d.info.reference = glm::max(ref, vec2(16.0f));
            d.ctx->setReferenceResolution(d.info.reference, d.info.match);
            changed(d);
        }
        done(d);
        prop("Match", "Scaling on other screens: 0 follows the width, 1 the height, 0.5 both");
        float m = d.info.match;
        if (ImGui::SliderFloat("##match", &m, 0.0f, 1.0f, "%.2f")) {
            record(ed, d, "Match Width / Height", "doc-match");
            d.info.match = m;
            d.ctx->setReferenceResolution(d.info.reference, d.info.match);
            changed(d);
        }
        done(d);
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%s", ed.assetRelative(d.path).empty() ? d.path.c_str() : ed.assetRelative(d.path).c_str());
}

void rectSection(Editor& ed, Doc& d, UiNode& n) {
    if (!openSection(ICON_FA_VECTOR_SQUARE, "Rect")) return;
    UiLayout& L = n.layout;
    const UiRect r = n.rect();
    const float sc = scale();
    // Anchor preset button + position mode.
    {
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float bs = 46.0f * sc;
        // (A capture's request waits a few frames: the editor moves focus around while starting up.)
        if (ImGui::InvisibleButton("##anchors", ImVec2(bs, bs)) || (state().openAnchorPopup && ImGui::GetFrameCount() > 8)) {
            ImGui::SetNextWindowPos(ImVec2(a.x, a.y + bs + 4.0f * sc));
            ImGui::OpenPopup("##anchorgrid");
            state().openAnchorPopup = false;
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + bs, a.y + bs), ImGui::IsItemHovered() ? IM_COL32(255, 255, 255, 36) : IM_COL32(0, 0, 0, 70), 5.0f);
        const int h = L.absolute ? presetAxis(L, 0) : -1, v = L.absolute ? presetAxis(L, 1) : -1;
        if (h >= 0 && v >= 0) drawPresetIcon(dl, a, ImVec2(a.x + bs, a.y + bs), h, v, true);
        else {
            const char* t = L.absolute ? "custom" : "flow";
            const ImVec2 ts = ImGui::CalcTextSize(t);
            dl->AddText(ImVec2(a.x + (bs - ts.x) * 0.5f, a.y + (bs - ts.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), t);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Anchor presets");
        if (ImGui::BeginPopup("##anchorgrid")) {
            drawAnchorPresetGrid(ed, d, n);
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextUnformatted(L.absolute ? "Anchored (out of the flow)" : "In the parent's layout");
        ImGui::TextDisabled("%.0f, %.0f   %.0f x %.0f", r.pos.x, r.pos.y, r.size.x, r.size.y);
        if (L.absolute) {
            if (ImGui::SmallButton("Put in Layout Flow"))
                editSelected(ed, d, "Layout Flow", {}, [](UiNode& m) { m.layout.absolute = false; });
        } else if (ImGui::SmallButton("Anchor It")) {
            for (UiNode* m : selectedNodes(d)) uiApplyAnchorPreset(ed, m, 0, 0, true);
        }
        ImGui::EndGroup();
    }
    if (beginProps("##rect")) {
        if (L.absolute) {
            prop("Anchor", "Point of the parent's inner box the node is pinned to: (0, 0) top-left .. (1, 1) bottom-right");
            vec2 v = L.anchor;
            if (ImGui::DragFloat2("##anchor", &v.x, 0.01f, 0.0f, 1.0f, "%.2f"))
                editSelected(ed, d, "Anchor", "anchor", [&](UiNode& m) { m.layout.anchor = v; });
            done(d);
            prop("Pivot", "Point of the node that sits on the anchor");
            v = L.pivot;
            if (ImGui::DragFloat2("##pivot", &v.x, 0.01f, 0.0f, 1.0f, "%.2f"))
                editSelected(ed, d, "Pivot", "pivot", [&](UiNode& m) { m.layout.pivot = v; });
            done(d);
            prop("Offset", "From the anchor, in UI units");
            v = L.offset;
            if (ImGui::DragFloat2("##offset", &v.x, 1.0f, 0.0f, 0.0f, "%.0f"))
                editSelected(ed, d, "Offset", "offset", [&](UiNode& m) { m.layout.offset = v; });
            done(d);
        }
        prop("Width", "Auto: fits the content; Px; % of the parent's inner width; Fill: a share of the space left");
        UiSize w = L.width;
        if (sizeField("w", w, r.size.x)) editSelected(ed, d, "Width", "width", [&](UiNode& m) { m.layout.width = w; });
        done(d);
        prop("Height");
        UiSize h = L.height;
        if (sizeField("h", h, r.size.y)) editSelected(ed, d, "Height", "height", [&](UiNode& m) { m.layout.height = h; });
        done(d);
        prop("Min size");
        vec2 mn = L.minSize;
        if (ImGui::DragFloat2("##min", &mn.x, 1.0f, 0.0f, 100000.0f, "%.0f"))
            editSelected(ed, d, "Min Size", "min", [&](UiNode& m) { m.layout.minSize = mn; });
        done(d);
        prop("Max size", "0 = no limit");
        vec2 mx(std::isfinite(L.maxSize.x) ? L.maxSize.x : 0.0f, std::isfinite(L.maxSize.y) ? L.maxSize.y : 0.0f);
        if (ImGui::DragFloat2("##max", &mx.x, 1.0f, 0.0f, 100000.0f, "%.0f"))
            editSelected(ed, d, "Max Size", "max", [&](UiNode& m) {
                const float inf = std::numeric_limits<float>::infinity();
                m.layout.maxSize = vec2(mx.x > 0.0f ? mx.x : inf, mx.y > 0.0f ? mx.y : inf);
            });
        done(d);
        if (!L.absolute) {
            prop("Margin", "Space around the node in the parent's layout");
            UiEdges e = L.margin;
            if (edgesField("margin", e)) editSelected(ed, d, "Margin", "margin", [&](UiNode& m) { m.layout.margin = e; });
            done(d);
        }
        ImGui::EndTable();
    }
}

void layoutSection(Editor& ed, Doc& d, UiNode& n) {
    if (!openSection(ICON_FA_TABLE_COLUMNS, "Layout (children)", isContainer(n))) return;
    UiLayout& L = n.layout;
    if (beginProps("##layout")) {
        prop("Direction");
        const bool row = L.direction == UiDirection::Row;
        if (ImGui::RadioButton("Column", !row)) editSelected(ed, d, "Direction", {}, [](UiNode& m) { m.layout.direction = UiDirection::Column; });
        ImGui::SameLine();
        if (ImGui::RadioButton("Row", row)) editSelected(ed, d, "Direction", {}, [](UiNode& m) { m.layout.direction = UiDirection::Row; });
        prop("Align", "Cross axis");
        int a = static_cast<int>(L.align);
        const char* aligns[] = {"Start", "Center", "End", "Stretch"};
        if (ImGui::Combo("##align", &a, aligns, 4)) editSelected(ed, d, "Align", {}, [&](UiNode& m) { m.layout.align = static_cast<UiAlign>(a); });
        prop("Justify", "Main axis");
        int j = static_cast<int>(L.justify);
        const char* justs[] = {"Start", "Center", "End", "Space Between", "Space Around"};
        if (ImGui::Combo("##justify", &j, justs, 5)) editSelected(ed, d, "Justify", {}, [&](UiNode& m) { m.layout.justify = static_cast<UiJustify>(j); });
        prop("Gap");
        float g = L.gap;
        if (ImGui::DragFloat("##gap", &g, 0.5f, 0.0f, 1000.0f, "%.0f")) editSelected(ed, d, "Gap", "gap", [&](UiNode& m) { m.layout.gap = g; });
        done(d);
        prop("Padding", "Left, top, right, bottom");
        UiEdges e = L.padding;
        if (edgesField("padding", e)) editSelected(ed, d, "Padding", "padding", [&](UiNode& m) { m.layout.padding = e; });
        done(d);
        if (row) {
            prop("Wrap", "Start a new line when a row is full (grids)");
            bool w = L.wrap;
            if (ImGui::Checkbox("##wrap", &w)) editSelected(ed, d, "Wrap", {}, [&](UiNode& m) { m.layout.wrap = w; });
        }
        ImGui::EndTable();
    }
}

void textSection(Editor& ed, Doc& d, UiNode& n) {
    auto* label = dynamic_cast<UiLabel*>(&n);
    const bool hasText = label || dynamic_cast<UiButton*>(&n) || dynamic_cast<UiToggle*>(&n);
    if (!hasText) return;
    if (!openSection(ICON_FA_FONT, "Text")) return;
    std::string text = n.text();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextMultiline("##text", &text, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3.2f)))
        editSelected(ed, d, "Text", "text", [&](UiNode& m) { m.setText(text); });
    done(d);
    ImGui::TextDisabled("Tags: <b> <color=#ffcc00> <size=32> <br>");
    if (beginProps("##textprops")) {
        if (label) {
            prop("Size", "0 = the style's font size");
            float fs = label->fontSize;
            if (ImGui::DragFloat("##fs", &fs, 0.25f, 0.0f, 400.0f, fs > 0.0f ? "%.0f px" : "style"))
                editSelected(ed, d, "Font Size", "fontsize", [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->fontSize = fs;
                });
            done(d);
            prop("Bold");
            bool b = label->bold;
            if (ImGui::Checkbox("##bold", &b))
                editSelected(ed, d, "Bold", {}, [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->bold = b;
                });
            prop("Align");
            int a = static_cast<int>(label->align);
            const char* aligns[] = {"Left", "Center", "Right"};
            if (ImGui::Combo("##talign", &a, aligns, 3))
                editSelected(ed, d, "Text Align", {}, [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->align = static_cast<TextAlign>(a);
                });
            prop("Colour", "Alpha 0 = the style's text colour");
            vec4 c = label->color;
            if (colorField("##lc", c))
                editSelected(ed, d, "Text Colour", "lcolor", [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->color = c;
                });
            done(d);
            prop("Word wrap");
            bool w = label->wrap;
            if (ImGui::Checkbox("##ww", &w))
                editSelected(ed, d, "Word Wrap", {}, [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->wrap = w;
                });
            ImGui::SameLine();
            bool rich = label->rich;
            if (ImGui::Checkbox("Rich", &rich))
                editSelected(ed, d, "Rich Text", {}, [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->rich = rich;
                });
            ImGui::SameLine();
            bool cv = label->centerVertically;
            if (ImGui::Checkbox("V-centre", &cv))
                editSelected(ed, d, "Centre Vertically", {}, [&](UiNode& m) {
                    if (auto* l = dynamic_cast<UiLabel*>(&m)) l->centerVertically = cv;
                });
        } else {
            prop("Font size");
            float fs = n.style.fontSize;
            if (ImGui::DragFloat("##sfs", &fs, 0.25f, 4.0f, 400.0f, "%.0f px"))
                editSelected(ed, d, "Font Size", "sfontsize", [&](UiNode& m) { m.style.fontSize = fs; });
            done(d);
            prop("Bold");
            bool b = n.style.bold;
            if (ImGui::Checkbox("##sbold", &b)) editSelected(ed, d, "Bold", {}, [&](UiNode& m) { m.style.bold = b; });
        }
        ImGui::EndTable();
    }
}

void widgetSection(Editor& ed, Doc& d, UiNode& n) {
    const std::string type = n.typeName();
    if (type == "node" || type == "panel" || type == "label" || type == "button") return;
    if (!openSection(kindIcon(type), kindLabel(type).c_str())) return;
    if (!beginProps("##widget")) return;
    if (auto* im = dynamic_cast<UiImage*>(&n)) {
        prop("Texture", "An image file from the project (drag it from Assets)");
        textureField(ed, d, "tex", im->texture && !im->texture->path().empty() ? im->texture->path() : im->path,
                     [](UiNode& m, const std::string& path, TextureRef tex) {
                         if (auto* i = dynamic_cast<UiImage*>(&m)) {
                             i->path = path;
                             i->texture = tex;
                         }
                     });
        prop("Tint");
        vec4 t = im->tint;
        if (colorField("##tint", t))
            editSelected(ed, d, "Tint", "tint", [&](UiNode& m) {
                if (auto* i = dynamic_cast<UiImage*>(&m)) i->tint = t;
            });
        done(d);
        prop("UV min / max");
        vec4 uv(im->uv0, im->uv1);
        if (ImGui::DragFloat4("##uv", &uv.x, 0.005f, -4.0f, 4.0f, "%.3f"))
            editSelected(ed, d, "UV", "uv", [&](UiNode& m) {
                if (auto* i = dynamic_cast<UiImage*>(&m)) {
                    i->uv0 = vec2(uv.x, uv.y);
                    i->uv1 = vec2(uv.z, uv.w);
                }
            });
        done(d);
        prop("Options");
        bool pa = im->preserveAspect, ns = im->nineSlice;
        if (ImGui::Checkbox("Keep aspect", &pa))
            editSelected(ed, d, "Keep Aspect", {}, [&](UiNode& m) {
                if (auto* i = dynamic_cast<UiImage*>(&m)) i->preserveAspect = pa;
            });
        ImGui::SameLine();
        if (ImGui::Checkbox("9-slice", &ns))
            editSelected(ed, d, "9-Slice", {}, [&](UiNode& m) {
                if (auto* i = dynamic_cast<UiImage*>(&m)) i->nineSlice = ns;
            });
    } else if (auto* t = dynamic_cast<UiToggle*>(&n)) {
        prop("On");
        bool on = t->on();
        if (ImGui::Checkbox("##on", &on))
            editSelected(ed, d, "Toggle", {}, [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiToggle*>(&m)) x->setOn(on);
            });
    } else if (auto* s = dynamic_cast<UiSlider*>(&n)) {
        prop("Range");
        vec2 range(s->min, s->max);
        if (ImGui::DragFloat2("##range", &range.x, 0.05f))
            editSelected(ed, d, "Slider Range", "range", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiSlider*>(&m)) {
                    x->min = range.x;
                    x->max = range.y;
                    x->setValue(x->value());
                }
            });
        done(d);
        prop("Value");
        float v = s->value();
        if (ImGui::SliderFloat("##value", &v, s->min, s->max))
            editSelected(ed, d, "Slider Value", "svalue", [&](UiNode& m) { m.setValue(v); });
        done(d);
        prop("Step", "0 = continuous");
        float st = s->step;
        if (ImGui::DragFloat("##step", &st, 0.01f, 0.0f, 1000.0f))
            editSelected(ed, d, "Slider Step", "sstep", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiSlider*>(&m)) x->step = st;
            });
        done(d);
        prop("Show value");
        bool sv = s->showValue;
        if (ImGui::Checkbox("##showv", &sv))
            editSelected(ed, d, "Show Value", {}, [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiSlider*>(&m)) x->showValue = sv;
            });
        ImGui::SameLine();
        int dec = s->decimals;
        ImGui::SetNextItemWidth(90.0f * scale());
        if (ImGui::InputInt("decimals", &dec))
            editSelected(ed, d, "Decimals", {}, [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiSlider*>(&m)) x->decimals = std::clamp(dec, 0, 6);
            });
    } else if (auto* p = dynamic_cast<UiProgressBar*>(&n)) {
        prop("Value");
        float v = p->value();
        if (ImGui::SliderFloat("##pv", &v, 0.0f, 1.0f)) editSelected(ed, d, "Progress", "pvalue", [&](UiNode& m) { m.setValue(v); });
        done(d);
        prop("Fill colour", "Alpha 0 = the style's accent");
        vec4 c = p->fillColor;
        if (colorField("##fill", c))
            editSelected(ed, d, "Fill Colour", "pfill", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiProgressBar*>(&m)) x->fillColor = c;
            });
        done(d);
        prop("Show text");
        bool st = p->showText;
        if (ImGui::Checkbox("##pst", &st))
            editSelected(ed, d, "Show Text", {}, [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiProgressBar*>(&m)) x->showText = st;
            });
    } else if (auto* in = dynamic_cast<UiTextInput*>(&n)) {
        prop("Placeholder");
        std::string ph = in->placeholder;
        if (ImGui::InputText("##ph", &ph))
            editSelected(ed, d, "Placeholder", "ph", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiTextInput*>(&m)) x->placeholder = ph;
            });
        done(d);
        prop("Text");
        std::string text = n.text();
        if (ImGui::InputText("##intext", &text)) editSelected(ed, d, "Text", "intext", [&](UiNode& m) { m.setText(text); });
        done(d);
        prop("Max length");
        int ml = static_cast<int>(in->maxLength);
        if (ImGui::InputInt("##ml", &ml))
            editSelected(ed, d, "Max Length", {}, [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiTextInput*>(&m)) x->maxLength = static_cast<size_t>(std::max(1, ml));
            });
    } else if (auto* dd = dynamic_cast<UiDropdown*>(&n)) {
        prop("Options", "One per line");
        std::string text;
        for (size_t i = 0; i < dd->options.size(); ++i) text += (i ? "\n" : "") + dd->options[i];
        if (ImGui::InputTextMultiline("##opts", &text, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.5f)))
            editSelected(ed, d, "Options", "opts", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiDropdown*>(&m)) {
                    x->options.clear();
                    size_t a = 0;
                    while (a <= text.size()) {
                        size_t b = text.find('\n', a);
                        if (b == std::string::npos) b = text.size();
                        if (b > a) x->options.push_back(text.substr(a, b - a));
                        a = b + 1;
                    }
                    x->select(std::min(x->selected(), static_cast<int>(x->options.size()) - 1));
                }
            });
        done(d);
        prop("Selected");
        int sel = dd->selected();
        if (ImGui::SliderInt("##sel", &sel, 0, std::max(0, static_cast<int>(dd->options.size()) - 1)))
            editSelected(ed, d, "Selected Option", "ddsel", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiDropdown*>(&m)) x->select(sel);
            });
        done(d);
    } else if (auto* sv = dynamic_cast<UiScrollView*>(&n)) {
        prop("Wheel speed");
        float w = sv->wheelSpeed;
        if (ImGui::DragFloat("##ws", &w, 1.0f, 1.0f, 1000.0f, "%.0f"))
            editSelected(ed, d, "Wheel Speed", "ws", [&](UiNode& m) {
                if (auto* x = dynamic_cast<UiScrollView*>(&m)) x->wheelSpeed = w;
            });
        done(d);
    }
    ImGui::EndTable();
}

void styleSection(Editor& ed, Doc& d, UiNode& n) {
    if (!openSection(ICON_FA_PALETTE, "Style")) return;
    State& s = state();
    UiStyle& st = n.style;
    // Which state to edit.
    {
        const char* states[] = {"all", "normal", "hover", "pressed", "focused", "disabled"};
        const char* labels[] = {"All", "Normal", "Hover", "Pressed", "Focused", "Disabled"};
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * scale(), 3.0f * scale()));
        for (int i = 0; i < 6; ++i) {
            if (i) ImGui::SameLine(0, 2.0f * scale());
            const bool on = s.inspectorState == states[i];
            if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            if (ImGui::SmallButton(labels[i])) s.inspectorState = states[i];
            if (on) ImGui::PopStyleColor();
        }
        ImGui::PopStyleVar();
        if (s.inspectorState == "all") ImGui::TextDisabled("Colour edits apply to every state");
    }
    UiVisual& v = *stateVisual(st, s.inspectorState);
    const std::string which = s.inspectorState;
    if (beginProps("##style")) {
        auto colorProp = [&](const char* label, const char* key, vec4 UiVisual::* member, const char* tip = nullptr) {
            prop(label, tip);
            vec4 c = v.*member;
            if (colorField((std::string("##") + key).c_str(), c))
                editSelected(ed, d, label, std::string("st-") + key + which, [&](UiNode& m) { forStates(m.style, which, [&](UiVisual& x) { x.*member = c; }); });
            done(d);
        };
        colorProp("Background", "bg", &UiVisual::background);
        colorProp("Border", "border", &UiVisual::border);
        prop("Border width");
        float bw = v.borderWidth;
        if (ImGui::DragFloat("##bw", &bw, 0.1f, 0.0f, 64.0f, "%.1f"))
            editSelected(ed, d, "Border Width", "st-bw" + which, [&](UiNode& m) { forStates(m.style, which, [&](UiVisual& x) { x.borderWidth = bw; }); });
        done(d);
        colorProp("Text", "text", &UiVisual::text);
        colorProp("Accent", "accent", &UiVisual::accent, "Slider fill, toggle knob, progress fill, caret");
        prop("Scale / offset", "Pressed buttons shrink a little and move down");
        vec3 so(v.scale, v.offset.x, v.offset.y);
        if (ImGui::DragFloat3("##so", &so.x, 0.005f, -100.0f, 100.0f, "%.2f"))
            editSelected(ed, d, "State Scale", "st-so" + which, [&](UiNode& m) {
                forStates(m.style, which, [&](UiVisual& x) {
                    x.scale = so.x;
                    x.offset = vec2(so.y, so.z);
                });
            });
        done(d);
        prop("Corner radius");
        float r = st.radius;
        if (ImGui::DragFloat("##radius", &r, 0.25f, 0.0f, 500.0f, "%.0f")) editSelected(ed, d, "Corner Radius", "radius", [&](UiNode& m) { m.style.radius = r; });
        done(d);
        prop("Shadow");
        vec4 sc = st.shadowColor;
        if (colorField("##shadow", sc)) editSelected(ed, d, "Shadow Colour", "shadowc", [&](UiNode& m) { m.style.shadowColor = sc; });
        done(d);
        prop("Shadow offset / blur");
        vec3 sob(st.shadowOffset.x, st.shadowOffset.y, st.shadowBlur);
        if (ImGui::DragFloat3("##sob", &sob.x, 0.25f, -200.0f, 200.0f, "%.0f"))
            editSelected(ed, d, "Shadow", "shadow", [&](UiNode& m) {
                m.style.shadowOffset = vec2(sob.x, sob.y);
                m.style.shadowBlur = std::max(0.0f, sob.z);
            });
        done(d);
        if (!dynamic_cast<UiLabel*>(&n) && !dynamic_cast<UiButton*>(&n) && !dynamic_cast<UiToggle*>(&n)) {
            prop("Font size");
            float fs = st.fontSize;
            if (ImGui::DragFloat("##stfs", &fs, 0.25f, 4.0f, 400.0f, "%.0f px")) editSelected(ed, d, "Font Size", "stfs", [&](UiNode& m) { m.style.fontSize = fs; });
            done(d);
        }
        prop("Transition", "Seconds to blend between states");
        float tr = st.transition;
        if (ImGui::DragFloat("##tr", &tr, 0.005f, 0.0f, 2.0f, "%.2f s")) editSelected(ed, d, "Transition", "transition", [&](UiNode& m) { m.style.transition = tr; });
        done(d);
        prop("9-slice image", "Background image drawn 9-sliced and tinted by the background colour");
        textureField(ed, d, "simg", st.image ? st.image->path() : std::string(), [](UiNode& m, const std::string&, TextureRef tex) { m.style.image = tex; });
        if (st.image) {
            prop("Slice (px)", "Left, top, right, bottom border of the texture that keeps its size");
            vec4 sl = st.imageSlice;
            if (ImGui::DragFloat4("##slice", &sl.x, 0.5f, 0.0f, 4096.0f, "%.0f"))
                editSelected(ed, d, "Slice", "slice", [&](UiNode& m) { m.style.imageSlice = sl; });
            done(d);
        }
        ImGui::EndTable();
    }
    if (ImGui::SmallButton(theme::label(ICON_FA_ROTATE_LEFT, "Reset to Theme").c_str()))
        editSelected(ed, d, "Reset Style", {}, [&](UiNode& m) {
            const TextureRef keep = m.style.image;
            m.restyle(d.ctx->theme());
            (void)keep;
        });
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("The theme's style for this kind of widget");
}

void behaviourSection(Editor& ed, Doc& d, UiNode& n) {
    if (!openSection(ICON_FA_HAND_POINTER, "Behaviour", false)) return;
    if (beginProps("##beh")) {
        auto flag = [&](const char* label, bool value, void (*set)(UiNode&, bool), const char* tip) {
            prop(label, tip);
            bool b = value;
            if (ImGui::Checkbox((std::string("##") + label).c_str(), &b)) editSelected(ed, d, label, {}, [&](UiNode& m) { set(m, b); });
        };
        flag("Visible", n.visible(), [](UiNode& m, bool b) { m.setVisible(b); }, "Hidden nodes take no space");
        flag("Enabled", n.enabledSelf(), [](UiNode& m, bool b) { m.setEnabled(b); }, "Disabled widgets (and their children) ignore input");
        flag("Focusable", n.focusable(), [](UiNode& m, bool b) { m.setFocusable(b); }, "Reached with keys / gamepad");
        flag("Blocks input", n.blocksInput(), [](UiNode& m, bool b) { m.setBlocksInput(b); }, "Clicks on it don't reach gameplay");
        flag("Modal", n.modal(), [](UiNode& m, bool b) { m.setModal(b); }, "While shown, focus and clicks stay inside it");
        prop("Tooltip");
        std::string tip = n.tooltip();
        if (ImGui::InputText("##tip", &tip)) editSelected(ed, d, "Tooltip", "tooltip", [&](UiNode& m) { m.setTooltip(tip); });
        done(d);
        ImGui::EndTable();
    }
}

} // namespace

void drawInspectorPanel(Editor& ed, Doc& d) {
    const float sc = scale();
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 8.0f * sc, ImGui::GetCursorPosY() + 6.0f * sc));
    sectionHeader(ICON_FA_CIRCLE_INFO, "Inspector");
    ImGui::Indent(6.0f * sc);
    if (d.preview) {
        ImGui::TextWrapped("Previewing: interact with the UI on the canvas. Stop the preview to edit again (the document is restored).");
        ImGui::Unindent(6.0f * sc);
        return;
    }
    UiNode* n = activeNode(d);
    std::vector<UiNode*> sel = selectedNodes(d);
    if (!n) n = d.root;
    if (!n) {
        ImGui::Unindent(6.0f * sc);
        return;
    }
    const std::string type = n->typeName();
    // Header: kind, name.
    {
        ImGui::PushStyleColor(ImGuiCol_Text, kindColor(type));
        ImGui::TextUnformatted(kindIcon(type));
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextUnformatted(n == d.root ? "Document root" : kindLabel(type).c_str());
        if (sel.size() > 1) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu selected: edits apply to all)", sel.size());
        }
        std::string name = n->id();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##name", "name (for find() in code)", &name, ImGuiInputTextFlags_EnterReturnsTrue) && name != n->id()) {
            if (!name.empty() && d.root->find(name) && d.root->find(name) != n) name = uniqueName(d, name);
            record(ed, d, "Rename");
            n->setId(name);
            changed(d);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Games find the node by this name: ui.find<UiButton>(\"%s\")", n->id().c_str());
    }
    ImGui::Spacing();
    if (n == d.root) {
        documentSection(ed, d);
        if (sel.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("Select a node on the canvas or in the hierarchy.");
        }
    }
    if (n != d.root) rectSection(ed, d, *n);
    layoutSection(ed, d, *n);
    textSection(ed, d, *n);
    widgetSection(ed, d, *n);
    if (n != d.root) styleSection(ed, d, *n);
    behaviourSection(ed, d, *n);
    ImGui::Dummy(ImVec2(0, 20.0f * sc));
    ImGui::Unindent(6.0f * sc);
}

} // namespace sd::editor::uied
