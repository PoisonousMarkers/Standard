// Game Data window (items, npcs with dialogue, sequences with a timeline) and the Flags
// window (the running game's GameState). All data edits go through the editor's undo:
// see GameplayWidgets.h.
#include "Editor.h"
#include "GameplayWidgets.h"
#include "gameplay/GameplaySystem.h"
#include <imgui.h>
#include <imgui_internal.h> // FindWindowByName, DockId
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <set>

namespace sd::editor {

namespace {

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }
const ImVec4 kErrorColor(1.0f, 0.42f, 0.38f, 1.0f);

struct PanelState {
    std::string requestedTab;
    int npc = 0;
    int sequence = 0;
    int action = -1;          // selected action in the sequence timeline
    float pxPerSecond = 90.0f;
    // Timeline drag: the value when the drag started.
    int dragIndex = -1;
    float dragStart = 0.0f;
    // Playhead after "Play".
    double playStart = -1.0;
    std::string playingSequence;
    std::string renameBuffer;
    std::string flagFilter;
    std::string newFlag;
    bool showInternalFlags = false;
    bool timelineHovered = false; // set by the timeline each frame it is hovered
    bool zoomLock = false;        // it was hovered last frame and Ctrl is down: parents mustn't scroll
};

PanelState& state() {
    static PanelState s;
    return s;
}

// A unique id like "item_3".
template <typename List, typename GetId> std::string uniqueId(const List& list, const std::string& base, GetId getId) {
    for (int n = 1;; ++n) {
        std::string id = base + "_" + std::to_string(n);
        bool used = false;
        for (const auto& v : list) used |= getId(v) == id;
        if (!used) return id;
    }
}

bool duplicateIn(const std::vector<ItemDef>& items, const std::string& id) {
    int n = 0;
    for (const ItemDef& i : items) n += i.id == id;
    return n > 1;
}

const char* modeName(NodeMode m) { return m == NodeMode::Once ? "Once" : m == NodeMode::Cycle ? "Cycle" : "Normal"; }

// Header line: counts and lint problems.
void drawSummary(Editor& ed) {
    const GameData& d = ed.gameData();
    ImGui::TextDisabled("%zu items  |  %zu npcs  |  %zu sequences  |  saved to %sdata/", d.items.size(), d.npcs.size(),
                        d.sequences.size(), ed.projectDir().c_str());
    std::vector<std::string> problems = d.lint();
    ImGui::SameLine();
    if (problems.empty()) {
        ImGui::TextDisabled("|  no problems");
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::Text("|  %zu problem%s", problems.size(), problems.size() == 1 ? "" : "s");
        ImGui::PopStyleColor();
        if (ImGui::BeginItemTooltip()) {
            for (const std::string& p : problems) ImGui::BulletText("%s", p.c_str());
            ImGui::EndTooltip();
        }
    }
    if (ed.gameDataChanged()) {
        ImGui::SameLine();
        ImGui::TextDisabled("|  unsaved (Ctrl+S)");
    }
}

// --- Items --------------------------------------------------------------------------------------

void drawItems(Editor& ed) {
    std::vector<ItemDef>& items = ed.gameData().items;
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    const float footer = ImGui::GetFrameHeightWithSpacing();
    int opIndex = -1, op = kRowNone;
    if (ImGui::BeginTable("items", 8, flags, ImVec2(0, -footer))) {
        const float fs = ImGui::GetFontSize();
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, fs * 1.5f);
        ImGui::TableSetupColumn("Id", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Examine", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("Color", ImGuiTableColumnFlags_WidthFixed, fs * 2.6f);
        ImGui::TableSetupColumn("Dot", ImGuiTableColumnFlags_WidthFixed, fs * 2.6f);
        ImGui::TableSetupColumn("Icon", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("##ops", ImGuiTableColumnFlags_WidthFixed, fs * 7.2f);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < items.size(); ++i) {
            ItemDef& item = items[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%zu", i + 1);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool dup = item.id.empty() || duplicateIn(items, item.id);
            if (dup) ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
            undoable(ed, item.id, "Edit Item.Id", [](std::string& v) { return ImGui::InputTextWithHint("##id", "id", &v); });
            if (dup) {
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip(item.id.empty() ? "An item needs an id" : "Another item has this id");
            } else {
                ImGui::SetItemTooltip("Used by conditions (has(%s)) and actions", item.id.c_str());
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            undoable(ed, item.name, "Edit Item.Name", [](std::string& v) { return ImGui::InputTextWithHint("##name", "shown in the inventory", &v); });
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            undoable(ed, item.examine, "Edit Item.Examine", [](std::string& v) { return ImGui::InputTextWithHint("##examine", "shown when examined", &v); });
            ImGui::TableNextColumn();
            undoable(ed, item.color, "Edit Item.Color", [](vec3& v) {
                return ImGui::ColorEdit3("##color", &v.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_Float);
            });
            ImGui::TableNextColumn();
            undoable(ed, item.dot, "Edit Item.Dot", [](vec3& v) {
                return ImGui::ColorEdit3("##dot", &v.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_Float);
            });
            ImGui::SetItemTooltip("Small accent (e.g. a flame); black = none");
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
            undoable(ed, item.icon, "Edit Item.Icon", [](std::string& v) { return ImGui::InputTextWithHint("##icon", "texture path", &v); });
            ImGui::TableNextColumn();
            int rowOp = rowControls(i > 0, i + 1 < items.size(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
            if (rowOp != kRowNone) {
                op = rowOp;
                opIndex = static_cast<int>(i);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (op == kRowDuplicate) {
        ItemDef copy = items[static_cast<size_t>(opIndex)];
        copy.id = uniqueId(items, copy.id.empty() ? std::string("item") : copy.id, [](const ItemDef& v) { return v.id; });
        commit(ed, "Duplicate item", [&] { items.insert(items.begin() + opIndex + 1, std::move(copy)); });
    } else if (op != kRowNone) {
        applyRowOp(ed, items, opIndex, op, "item");
    }
    if (ImGui::Button("+ Add item")) {
        ItemDef item;
        item.id = uniqueId(items, "item", [](const ItemDef& v) { return v.id; });
        item.name = "New item";
        commit(ed, "Add item", [&] { items.push_back(std::move(item)); });
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Inventory order follows this list.");
}

// --- NPCs -----------------------------------------------------------------------------------

// The fields of one dialogue node.
void editNode(Editor& ed, DialogueNode& node) {
    if (beginFieldTable("node", 5.5f)) {
        fieldLabel("Id", "Unique per npc; voice files are voice/<id>_<n>.wav");
        undoable(ed, node.id, "Edit node id", [](std::string& v) { return ImGui::InputText("##id", &v); });
        fieldLabel("Mode", "Normal: every time. Once: at most once per playthrough. Cycle: one line per visit, in order");
        {
            int mode = static_cast<int>(node.mode);
            const char* modes[] = {"Normal", "Once", "Cycle"};
            if (undoable(ed, mode, "Edit node mode", [&](int& v) { return ImGui::Combo("##mode", &v, modes, 3); }, false))
                node.mode = static_cast<NodeMode>(mode);
        }
        fieldLabel("When", "Picked only while this holds; empty = always");
        editCondition(ed, "##when", node.when);
        fieldLabel("Lines", "One line of dialogue per line");
        editLines(ed, "##lines", node.lines, node.mode == NodeMode::Cycle ? 3.0f : 2.5f);
        ImGui::EndTable();
    }
    ImGui::TextDisabled("After the last line:");
    editActionList(ed, "actions", node.actions);
}

void drawNpc(Editor& ed, NpcDef& npc) {
    const std::vector<std::string> sounds = soundIds(ed);
    // Which node talking would play now, from the running game's state.
    GameplaySystem* game = ed.playing() ? activeGameplay() : nullptr;
    const DialogueNode* preview = game ? game->pickTalkNode(npc) : nullptr;
    ImGui::AlignTextToFramePadding();
    if (!game) {
        ImGui::TextDisabled("Preview: play the scene to see which talk node would be picked now.");
    } else if (!preview) {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.4f, 1.0f), "Preview: no talk node's condition holds (talking does nothing)");
    } else {
        std::string first = preview->lines.empty() ? std::string() : preview->lines.front();
        ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.6f, 1.0f), "Preview: talking now plays \"%s\"", preview->id.c_str());
        if (!first.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("- %s", first.c_str());
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Talk")) game->talk(npc.id);
        ImGui::SetItemTooltip("Start this dialogue in the running game");
    }

    ImGui::BeginDisabled(ed.playing()); // data edits happen in edit mode, where they can be undone
    // Two label | value pairs per row: the npc's own fields are short.
    if (ImGui::BeginTable("npc", 4, ImGuiTableFlags_SizingStretchProp)) {
        const float label = ImGui::GetFontSize() * 4.5f;
        ImGui::TableSetupColumn("l1", ImGuiTableColumnFlags_WidthFixed, label);
        ImGui::TableSetupColumn("v1", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("l2", ImGuiTableColumnFlags_WidthFixed, label);
        ImGui::TableSetupColumn("v2", ImGuiTableColumnFlags_WidthStretch);
        auto cell = [](const char* name, const char* tip, bool newRow) {
            if (newRow) ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name);
            if (tip) ImGui::SetItemTooltip("%s", tip);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-FLT_MIN);
        };
        cell("Id", "File name (data/npcs/<id>.json); used by Say / Talk / NpcSpawn", true);
        undoable(ed, npc.id, "Edit Npc.Id", [](std::string& v) { return ImGui::InputText("##id", &v); });
        cell("Name", "Speaker label", false);
        undoable(ed, npc.name, "Edit Npc.Name", [](std::string& v) { return ImGui::InputText("##name", &v); });
        cell("Color", "Speaker label colour", true);
        undoable(ed, npc.color, "Edit Npc.Color", [](vec3& v) { return ImGui::ColorEdit3("##color", &v.x, ImGuiColorEditFlags_Float); });
        cell("Blip", "Typewriter sound id", false);
        undoable(ed, npc.blip, "Edit Npc.Blip", [&](std::string& v) { return comboInput("##blip", v, sounds, "sound id", "No such file in sounds/"); });
        cell("Chars/s", "Typewriter speed, characters per second", true);
        undoable(ed, npc.charsPerSecond, "Edit Npc.CharsPerSecond",
                 [](float& v) { return ImGui::DragFloat("##cps", &v, 0.2f, 1.0f, 500.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp); });
        ImGui::EndTable();
    }

    const std::vector<std::string> items = itemIds(ed);
    ImGui::SeparatorText("Talk");
    ImGui::TextDisabled("The first node whose condition holds is played. Drag rows to reorder.");
    RowAction rowAction;
    for (size_t i = 0; i < npc.talk.size(); ++i) {
        DialogueNode& node = npc.talk[i];
        ImGui::PushID(static_cast<int>(i));
        std::string header = (node.id.empty() ? std::string("(no id)") : node.id) + "  [" + modeName(node.mode) + "]";
        if (!node.when.empty()) header += "  if " + node.when.source();
        if (!node.lines.empty()) header += "   \"" + node.lines.front() + (node.lines.size() > 1 ? "\" ..." : "\"");
        const bool picked = preview == &node;
        if (picked) ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.22f, 0.45f, 0.30f, 1.0f));
        const bool open = rowHeader("###node", header, static_cast<int>(i), static_cast<int>(npc.talk.size()), "SD_TALK_NODE", rowAction);
        if (picked) ImGui::PopStyleColor();
        if (open) {
            editNode(ed, node);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (rowAction.op != kRowNone) applyRowAction(ed, npc.talk, rowAction, "talk node");
    if (ImGui::SmallButton("+ Talk node")) {
        DialogueNode node;
        node.id = npc.id + "_" + std::to_string(npc.talk.size() + 1);
        commit(ed, "Add talk node", [&] { npc.talk.push_back(std::move(node)); });
    }

    ImGui::SeparatorText("Show rules");
    ImGui::TextDisabled("Played when the player uses an item on the npc. First match wins.");
    rowAction = {};
    for (size_t i = 0; i < npc.show.size(); ++i) {
        ShowRule& rule = npc.show[i];
        ImGui::PushID(static_cast<int>(i) + 10000);
        std::string header = itemsSummary(rule.items, false) + "  ->  " + (rule.node.id.empty() ? std::string("(no id)") : rule.node.id);
        if (!rule.node.when.empty()) header += "  if " + rule.node.when.source();
        const bool open = rowHeader("###show", header, static_cast<int>(i), static_cast<int>(npc.show.size()), "SD_SHOW_RULE", rowAction);
        if (open) {
            if (beginFieldTable("show", 5.5f)) {
                fieldLabel("Items", "The item used must be one of these; none ticked = any item");
                undoable(ed, rule.items, "Edit show rule items", [&](std::vector<std::string>& v) {
                    return itemsMultiSelect("##items", v, items, false);
                }, false);
                ImGui::EndTable();
            }
            editNode(ed, rule.node);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (rowAction.op != kRowNone) applyRowAction(ed, npc.show, rowAction, "show rule");
    if (ImGui::SmallButton("+ Show rule")) {
        ShowRule rule;
        rule.node.id = npc.id + "_show_" + std::to_string(npc.show.size() + 1);
        commit(ed, "Add show rule", [&] { npc.show.push_back(std::move(rule)); });
    }

    ImGui::SeparatorText("Fallback");
    if (beginFieldTable("fallback", 6.5f)) {
        fieldLabel("Line", "Said when an item matches no show rule; empty = nothing happens");
        undoable(ed, npc.fallback, "Edit Npc.Fallback", [](std::string& v) { return ImGui::InputTextWithHint("##fallback", "e.g. Not interested.", &v); });
        fieldLabel("Voice id", "voice/<id>_1.wav");
        undoable(ed, npc.fallbackId, "Edit Npc.FallbackId", [](std::string& v) { return ImGui::InputText("##fallbackId", &v); });
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
}

// A list on the left with add / delete; returns the selected index (or -1).
template <typename T, typename Label>
int drawList(Editor& ed, const char* id, std::vector<T>& list, int& selected, Label label, const char* what,
             const std::function<T()>& make) {
    if (selected >= static_cast<int>(list.size())) selected = static_cast<int>(list.size()) - 1;
    if (selected < 0 && !list.empty()) selected = 0;
    ImGui::BeginChild(id, ImVec2(ImGui::GetFontSize() * 11.0f, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    const float footer = ImGui::GetFrameHeightWithSpacing();
    ImGui::BeginChild("##entries", ImVec2(0, -footer));
    for (size_t i = 0; i < list.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Selectable(label(list[i]).c_str(), selected == static_cast<int>(i))) selected = static_cast<int>(i);
        ImGui::PopID();
    }
    if (list.empty()) ImGui::TextDisabled("None yet");
    ImGui::EndChild();
    ImGui::BeginDisabled(ed.playing());
    if (ImGui::SmallButton("+ Add")) {
        T value = make();
        commit(ed, std::string("Add ") + what, [&] { list.push_back(std::move(value)); });
        selected = static_cast<int>(list.size()) - 1;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(selected < 0);
    if (ImGui::SmallButton("Delete") && selected >= 0) {
        commit(ed, std::string("Delete ") + what, [&] { list.erase(list.begin() + selected); });
        selected = std::min(selected, static_cast<int>(list.size()) - 1);
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::EndChild();
    return selected;
}

void drawNpcs(Editor& ed) {
    PanelState& st = state();
    std::vector<NpcDef>& npcs = ed.gameData().npcs;
    int sel = drawList<NpcDef>(
        ed, "npc_list", npcs, st.npc,
        [](const NpcDef& n) { return (n.id.empty() ? std::string("(no id)") : n.id) + (n.name.empty() ? "" : "  " + n.name); },
        "npc", [&] {
            NpcDef n;
            n.id = uniqueId(npcs, "npc", [](const NpcDef& v) { return v.id; });
            n.name = "NPC";
            DialogueNode hello;
            hello.id = n.id + "_hello";
            hello.lines = {"Hello."};
            n.talk.push_back(hello);
            return n;
        });
    ImGui::SameLine();
    ImGui::BeginChild("npc_edit", ImVec2(0, 0));
    if (sel >= 0 && sel < static_cast<int>(npcs.size())) {
        ImGui::PushID(sel);
        drawNpc(ed, npcs[static_cast<size_t>(sel)]);
        ImGui::PopID();
    } else {
        ImGui::TextDisabled("No npc selected. Add one on the left.");
    }
    ImGui::EndChild();
}

// --- Sequences -----------------------------------------------------------------------------

// Seconds between ruler labels so they stay ~70 px apart.
float rulerStep(float pxPerSecond) {
    const float steps[] = {0.1f, 0.2f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 15.0f, 30.0f, 60.0f};
    for (float s : steps)
        if (s * pxPerSecond >= 70.0f) return s;
    return 120.0f;
}

void drawTimeline(Editor& ed, Sequence& seq, int seqIndex, bool fill) {
    PanelState& st = state();
    ActionList& actions = seq.actions;
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float rulerH = ImGui::GetFrameHeight();
    const float rowH = ImGui::GetFrameHeight() + 4.0f;
    const int rows = std::max(1, static_cast<int>(actions.size()));
    const float length = std::max(listDuration(actions), 1.0f);
    const float natural = rulerH + rowH * static_cast<float>(rows) + style.ScrollbarSize + style.WindowPadding.y * 2.0f + 2.0f;
    const float height = fill ? std::max(ImGui::GetContentRegionAvail().y, rulerH + rowH * 2.0f)
                              : std::min(natural, std::max(ImGui::GetContentRegionAvail().y * 0.55f, rulerH + rowH * 3.0f));

    ImGuiWindowFlags wflags = ImGuiWindowFlags_HorizontalScrollbar;
    if (io.KeyCtrl) wflags |= ImGuiWindowFlags_NoScrollWithMouse; // Ctrl+wheel zooms instead
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.085f, 0.10f, 1.0f));
    ImGui::BeginChild("timeline", ImVec2(0, height), ImGuiChildFlags_Borders, wflags);
    ImGui::PopStyleColor();

    const float visibleW = ImGui::GetContentRegionAvail().x;
    const float pps = st.pxPerSecond;
    const float contentW = std::max((length + 2.0f) * pps, visibleW);
    const ImVec2 origin = ImGui::GetCursorScreenPos(); // includes the scroll
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 winMin = ImGui::GetWindowPos();
    const float clipRight = winMin.x + ImGui::GetWindowWidth();

    // Zoom around the mouse.
    st.timelineHovered = ImGui::IsWindowHovered();
    if (st.timelineHovered && io.KeyCtrl && io.MouseWheel != 0.0f) {
        const float mouseT = (io.MousePos.x - origin.x) / pps;
        const float newPps = std::clamp(pps * std::pow(1.2f, io.MouseWheel), 10.0f, 1200.0f);
        st.pxPerSecond = newPps;
        ImGui::SetScrollX(std::max(0.0f, ImGui::GetScrollX() + mouseT * (newPps - pps)));
    }

    // Ruler.
    const float rowsTop = origin.y + rulerH;
    dl->AddRectFilled(ImVec2(winMin.x, origin.y), ImVec2(clipRight, rowsTop), rgba(0.13f, 0.14f, 0.17f, 1.0f));
    const float step = rulerStep(pps);
    const float minor = step / 5.0f;
    const float rowsBottom = rowsTop + rowH * static_cast<float>(rows);
    for (int k = 0;; ++k) {
        const float t = static_cast<float>(k) * minor;
        const float x = origin.x + t * pps;
        if (x > origin.x + contentW) break;
        if (x < winMin.x - 50.0f) continue;
        const bool major = k % 5 == 0;
        dl->AddLine(ImVec2(x, rowsTop - (major ? rulerH * 0.45f : rulerH * 0.2f)), ImVec2(x, rowsTop), rgba(1, 1, 1, major ? 0.5f : 0.25f));
        if (major) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%gs", static_cast<double>(std::round(t * 100.0f) / 100.0f));
            dl->AddText(ImVec2(x + 3.0f, origin.y + 1.0f), rgba(1, 1, 1, 0.6f), buf);
            dl->AddLine(ImVec2(x, rowsTop), ImVec2(x, rowsBottom), rgba(1, 1, 1, 0.06f));
        }
    }
    // End of the sequence.
    const float endX = origin.x + listDuration(actions) * pps;
    dl->AddLine(ImVec2(endX, rowsTop), ImVec2(endX, rowsBottom), rgba(1.0f, 1.0f, 1.0f, 0.25f), 1.0f);

    if (actions.empty()) {
        ImGui::SetCursorScreenPos(ImVec2(origin.x + 8.0f, rowsTop + 4.0f));
        ImGui::TextDisabled("No actions. Add one with \"+ Action\".");
    }

    const bool editable = !ed.playing();
    for (size_t i = 0; i < actions.size(); ++i) {
        Action& a = actions[i];
        ImGui::PushID(static_cast<int>(i));
        const float y0 = rowsTop + rowH * static_cast<float>(i) + 2.0f, y1 = y0 + rowH - 4.0f;
        if (i % 2 == 1) dl->AddRectFilled(ImVec2(winMin.x, y0 - 2.0f), ImVec2(clipRight, y1 + 2.0f), rgba(1, 1, 1, 0.025f));
        const bool selected = st.action == static_cast<int>(i);
        if (selected) dl->AddRectFilled(ImVec2(winMin.x, y0 - 2.0f), ImVec2(clipRight, y1 + 2.0f), rgba(0.35f, 0.55f, 0.95f, 0.12f));
        const float x0 = origin.x + a.at * pps;
        const float x1 = std::max(x0 + 8.0f, origin.x + (a.at + a.duration) * pps);
        const float handle = std::min(6.0f, (x1 - x0) * 0.5f);
        const std::string mergeKey = "timeline/" + std::to_string(seqIndex) + "/" + std::to_string(i);

        // Body: select, drag to move.
        ImGui::SetCursorScreenPos(ImVec2(x0, y0));
        ImGui::InvisibleButton("bar", ImVec2(std::max(1.0f, x1 - x0 - handle), y1 - y0));
        const bool bodyHovered = ImGui::IsItemHovered();
        if (ImGui::IsItemActivated()) {
            st.action = static_cast<int>(i);
            st.dragIndex = static_cast<int>(i);
            st.dragStart = a.at;
        }
        if (editable && ImGui::IsItemActive() && st.dragIndex == static_cast<int>(i) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
            float v = st.dragStart + ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x / pps;
            if (!io.KeyShift) v = std::round(v * 10.0f) / 10.0f;
            v = std::max(0.0f, v);
            if (v != a.at) {
                ed.recordUndo("Move action", mergeKey + "/at");
                a.at = v;
                ed.markDirty();
            }
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        if (ImGui::IsItemDeactivated()) {
            ed.endUndoMerge();
            st.dragIndex = -1;
        }
        if (bodyHovered && !ImGui::IsItemActive())
            ImGui::SetTooltip("%s\nat %.2f s, %.2f s long\nDrag to move (Shift: no snapping)", actionSummary(a).c_str(),
                              static_cast<double>(a.at), static_cast<double>(a.duration));

        // Right edge: drag to change the duration.
        ImGui::SetCursorScreenPos(ImVec2(x1 - handle, y0));
        ImGui::InvisibleButton("edge", ImVec2(std::max(1.0f, handle), y1 - y0));
        const bool edgeHot = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (edgeHot) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if (ImGui::IsItemActivated()) {
            st.action = static_cast<int>(i);
            st.dragIndex = static_cast<int>(i) + 100000;
            st.dragStart = a.duration;
        }
        if (editable && ImGui::IsItemActive() && st.dragIndex == static_cast<int>(i) + 100000 &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
            float v = st.dragStart + ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x / pps;
            if (!io.KeyShift) v = std::round(v * 10.0f) / 10.0f;
            v = std::max(0.0f, v);
            if (v != a.duration) {
                ed.recordUndo("Change action duration", mergeKey + "/duration");
                a.duration = v;
                ed.markDirty();
            }
        }
        if (ImGui::IsItemDeactivated()) {
            ed.endUndoMerge();
            st.dragIndex = -1;
        }

        // Draw.
        const float bx1 = origin.x + (a.at + a.duration) * pps;
        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), actionColor(a.type, bodyHovered ? 0.95f : 0.8f), 3.0f);
        if (a.duration <= 0.0f || bx1 < x1) // instant: a diamond marks the exact time
            dl->AddTriangleFilled(ImVec2(x0, y0), ImVec2(x0 + 5.0f, y0), ImVec2(x0, y0 + 5.0f), rgba(1, 1, 1, 0.8f));
        if (edgeHot) dl->AddRectFilled(ImVec2(x1 - handle, y0), ImVec2(x1, y1), rgba(1, 1, 1, 0.5f), 2.0f);
        if (selected) dl->AddRect(ImVec2(x0 - 1, y0 - 1), ImVec2(x1 + 1, y1 + 1), rgba(1, 1, 1, 0.95f), 3.0f, 0, 2.0f);
        const std::string label = actionSummary(a);
        dl->AddText(ImVec2(x0 + 5.0f, y0 + (y1 - y0 - ImGui::GetTextLineHeight()) * 0.5f), rgba(1, 1, 1, 0.95f), label.c_str());
        ImGui::PopID();
    }

    // Playhead after "Play".
    if (st.playStart >= 0.0 && st.playingSequence == seq.id) {
        const float t = static_cast<float>(ImGui::GetTime() - st.playStart);
        if (t > length + 0.5f || !ed.playing()) {
            st.playStart = -1.0;
        } else {
            const float x = origin.x + t * pps;
            dl->AddLine(ImVec2(x, origin.y), ImVec2(x, rowsBottom), rgba(1.0f, 0.35f, 0.3f, 0.95f), 2.0f);
        }
    }

    // Size the scroll area.
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(contentW, rulerH + rowH * static_cast<float>(rows)));
    ImGui::EndChild();
}

// The form for the action selected in the timeline.
void drawSelectedAction(Editor& ed, Sequence& seq) {
    PanelState& st = state();
    if (st.action >= 0 && st.action < static_cast<int>(seq.actions.size())) {
        ImGui::PushID(st.action);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Action %d", st.action + 1);
        ImGui::BeginDisabled(ed.playing());
        int op = rowControls(st.action > 0, st.action + 1 < static_cast<int>(seq.actions.size()),
                             ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        if (op != kRowNone) {
            int moved = applyRowOp(ed, seq.actions, st.action, op, "action");
            st.action = op == kRowDelete ? std::min(st.action, static_cast<int>(seq.actions.size()) - 1) : moved;
        } else {
            editAction(ed, "selected", seq.actions[static_cast<size_t>(st.action)]);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    } else {
        ImGui::TextDisabled("Click a bar to edit its action.");
    }
}

void drawSequence(Editor& ed, Sequence& seq, int seqIndex) {
    PanelState& st = state();
    if (st.action >= static_cast<int>(seq.actions.size())) st.action = static_cast<int>(seq.actions.size()) - 1;
    if (st.action < 0 && !seq.actions.empty()) st.action = 0;

    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", seq.id.empty() ? "(no id)" : seq.id.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%.2f s, %zu actions", static_cast<double>(listDuration(seq.actions)), seq.actions.size());

    // Toolbar.
    GameplaySystem* game = ed.playing() ? activeGameplay() : nullptr;
    ImGui::SameLine();
    ImGui::BeginDisabled(!game);
    if (ImGui::Button("Play")) {
        ActionList actions = seq.actions; // the editor's current version, not the game's copy
        game->run(actions);
        st.playStart = ImGui::GetTime();
        st.playingSequence = seq.id;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip(game ? "Run this sequence in the running game" : "Play the scene to run sequences");
    ImGui::SameLine();
    ImGui::BeginDisabled(ed.playing());
    if (ImGui::Button("+ Action")) ImGui::OpenPopup("add_seq_action");
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("add_seq_action")) {
        const std::vector<std::string>& names = actionTypeNames();
        for (size_t t = 0; t < names.size(); ++t)
            if (ImGui::Selectable(names[t].c_str())) {
                Action a;
                a.type = static_cast<ActionType>(t);
                a.at = std::round(listDuration(seq.actions) * 10.0f) / 10.0f;
                commit(ed, "Add action", [&] { seq.actions.push_back(a); });
                st.action = static_cast<int>(seq.actions.size()) - 1;
            }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
    ImGui::SliderFloat("##zoom", &st.pxPerSecond, 10.0f, 1200.0f, "%.0f px/s", ImGuiSliderFlags_Logarithmic);
    ImGui::SetItemTooltip("Zoom (Ctrl+wheel over the timeline)");

    ImGui::BeginDisabled(ed.playing());
    if (beginFieldTable("seq", 4.0f)) {
        fieldLabel("Notes", "Free text for the author");
        undoable(ed, seq.notes, "Edit Sequence.Notes", [](std::string& v) {
            return ImGui::InputTextMultiline("##notes", &v, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 2.0f + 8.0f));
        });
        ImGui::EndTable();
    }
    ImGui::EndDisabled();

    // Wide window: timeline left, the selected action's form right. Narrow: stacked.
    const bool wide = ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 60.0f;
    if (wide && ImGui::BeginTable("seq_split", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV,
                                  ImVec2(0, ImGui::GetContentRegionAvail().y))) {
        ImGui::TableSetupColumn("timeline", ImGuiTableColumnFlags_WidthStretch, 1.7f);
        ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawTimeline(ed, seq, seqIndex, true);
        ImGui::TableNextColumn();
        ImGui::BeginChild("action_form", ImVec2(0, ImGui::GetContentRegionAvail().y));
        drawSelectedAction(ed, seq);
        ImGui::EndChild();
        ImGui::EndTable();
    } else {
        drawTimeline(ed, seq, seqIndex, false);
        drawSelectedAction(ed, seq);
    }
}

void drawSequences(Editor& ed) {
    PanelState& st = state();
    std::vector<Sequence>& seqs = ed.gameData().sequences;
    const int before = st.sequence;
    int sel = drawList<Sequence>(
        ed, "seq_list", seqs, st.sequence, [](const Sequence& s) { return s.id.empty() ? std::string("(no id)") : s.id; },
        "sequence", [&] {
            Sequence s;
            s.id = uniqueId(seqs, "sequence", [](const Sequence& v) { return v.id; });
            return s;
        });
    if (sel != before) st.action = -1;
    ImGui::SameLine();
    ImGui::BeginChild("seq_edit", ImVec2(0, 0), ImGuiChildFlags_None, st.zoomLock ? ImGuiWindowFlags_NoScrollWithMouse : 0);
    if (sel >= 0 && sel < static_cast<int>(seqs.size())) {
        Sequence& seq = seqs[static_cast<size_t>(sel)];
        ImGui::PushID(sel);
        ImGui::BeginDisabled(ed.playing());
        if (ImGui::Button("Rename")) {
            st.renameBuffer = seq.id;
            ImGui::OpenPopup("rename_seq");
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("rename_seq")) {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            bool enter = ImGui::InputText("##rename", &st.renameBuffer, ImGuiInputTextFlags_EnterReturnsTrue);
            bool taken = false;
            for (const Sequence& s : seqs) taken |= &s != &seq && s.id == st.renameBuffer;
            if (taken) ImGui::TextColored(kErrorColor, "Another sequence has this id");
            ImGui::BeginDisabled(taken || st.renameBuffer.empty());
            if ((ImGui::Button("Rename") || enter) && !taken && !st.renameBuffer.empty()) {
                if (st.renameBuffer != seq.id) commit(ed, "Rename sequence", [&] { seq.id = st.renameBuffer; });
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        drawSequence(ed, seq, sel);
        ImGui::PopID();
    } else {
        ImGui::TextDisabled("No sequence selected. Add one on the left.");
    }
    ImGui::EndChild();
}

} // namespace

void requestGameDataTab(const std::string& tab) { state().requestedTab = tab; }

void drawGameData(Editor& ed) {
    if (!panels().gameData) return;
    // Layouts saved before this window existed: a tab next to the Console.
    if (ImGuiWindow* console = ImGui::FindWindowByName(kConsoleWindow); console && console->DockId &&
        !ImGui::FindWindowSettingsByID(ImHashStr(kGameDataWindow)))
        ImGui::SetNextWindowDockID(console->DockId, ImGuiCond_FirstUseEver);
    PanelState& st = state();
    st.zoomLock = st.timelineHovered && ImGui::GetIO().KeyCtrl;
    st.timelineHovered = false;
    if (!ImGui::Begin(kGameDataWindow, &panels().gameData,
                      ImGuiWindowFlags_NoFocusOnAppearing | (st.zoomLock ? ImGuiWindowFlags_NoScrollWithMouse : 0))) {
        ImGui::End();
        return;
    }
    drawSummary(ed);
    if (ed.playing()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.4f, 1.0f), "|  playing: stop to edit");
    }
    if (ImGui::BeginTabBar("gamedata")) {
        auto flagsFor = [&](const char* name) {
            ImGuiTabItemFlags f = 0;
            if (st.requestedTab == name) f |= ImGuiTabItemFlags_SetSelected;
            return f;
        };
        const bool editing = !ed.playing();
        if (ImGui::BeginTabItem("Items", nullptr, flagsFor("Items"))) {
            ImGui::BeginDisabled(!editing);
            drawItems(ed);
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("NPCs", nullptr, flagsFor("NPCs"))) {
            drawNpcs(ed);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sequences", nullptr, flagsFor("Sequences"))) {
            drawSequences(ed);
            ImGui::EndTabItem();
        }
        st.requestedTab.clear();
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// --- Flags (the running game's state) ---------------------------------------------------------

void drawFlags(Editor& ed) {
    if (!panels().flags) return;
    if (ImGuiWindow* inspector = ImGui::FindWindowByName(kInspectorWindow); inspector && inspector->DockId &&
        !ImGui::FindWindowSettingsByID(ImHashStr(kFlagsWindow)))
        ImGui::SetNextWindowDockID(inspector->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kFlagsWindow, &panels().flags, ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::End();
        return;
    }
    GameplaySystem* game = ed.playing() ? activeGameplay() : nullptr;
    if (!game) {
        ImGui::TextDisabled(ed.playing() ? "The running scene has no GameplaySystem."
                                         : "Play the scene to see and edit its flags and inventory.");
        ImGui::End();
        return;
    }
    PanelState& st = state();
    GameState& gs = game->state();

    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Internal").x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x * 2);
    ImGui::InputTextWithHint("##filter", "Filter flags", &st.flagFilter);
    ImGui::SameLine();
    ImGui::Checkbox("Internal", &st.showInternalFlags);
    ImGui::SetItemTooltip("Show the system's own flags (_once.*, _cycle.*)");

    std::vector<std::string> names;
    for (const auto& [name, value] : gs.flags()) {
        (void)value;
        if (!st.showInternalFlags && !name.empty() && name[0] == '_') continue;
        if (!st.flagFilter.empty() && name.find(st.flagFilter) == std::string::npos) continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    const float inventoryH = ImGui::GetFrameHeightWithSpacing() * (static_cast<float>(gs.slots().size()) + 3.5f);
    if (ImGui::BeginTable("flags", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                          ImVec2(0, std::max(ImGui::GetFrameHeight() * 4.0f, ImGui::GetContentRegionAvail().y - inventoryH)))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Flag", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6.0f);
        ImGui::TableHeadersRow();
        for (const std::string& name : names) {
            ImGui::PushID(name.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(name.c_str());
            ImGui::TableNextColumn();
            int v = gs.get(name);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::DragInt("##v", &v, 0.1f)) gs.set(name, v);
            ImGui::PopID();
        }
        if (names.empty()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled(gs.flags().empty() ? "No flags set yet" : "No flags match");
        }
        ImGui::EndTable();
    }
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Add flag").x - ImGui::GetStyle().FramePadding.x * 2 - ImGui::GetStyle().ItemSpacing.x);
    bool enter = ImGui::InputTextWithHint("##newflag", "new flag name", &st.newFlag, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Add flag") || enter) && !st.newFlag.empty()) {
        if (gs.get(st.newFlag) == 0) gs.set(st.newFlag, 1);
        st.newFlag.clear();
    }

    ImGui::SeparatorText("Inventory");
    const std::vector<std::string> items = itemIds(ed);
    for (size_t i = 0; i < gs.slots().size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const std::string current = gs.slots()[i];
        const bool selected = gs.selected() == static_cast<int>(i);
        ImGui::AlignTextToFramePadding();
        if (ImGui::RadioButton("##sel", selected)) gs.select(selected ? -1 : static_cast<int>(i));
        ImGui::SetItemTooltip(selected ? "Selected (click to deselect)" : "Select this slot");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##slot", current.empty() ? "(empty)" : current.c_str())) {
            std::string pick = current;
            if (ImGui::Selectable("(empty)", current.empty())) pick.clear();
            for (const std::string& id : items)
                if (ImGui::Selectable(id.c_str(), id == current)) pick = id;
            if (pick != current) {
                // Slots are set through the JSON form: GameState has no "put in slot".
                nlohmann::ordered_json j;
                gs.toJson(j);
                j["slots"][i] = pick;
                gs.fromJson(j);
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::End();
}

} // namespace sd::editor
