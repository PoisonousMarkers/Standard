// Gameplay authoring widgets (see GameplayWidgets.h) and the inspectors for the engine's
// gameplay components (Interactable rules, Trigger condition and actions).
#include "GameplayWidgets.h"
#include "gameplay/GameplayComponents.h"
#include <imgui_stdlib.h>
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }

const ImVec4 kErrorColor(1.0f, 0.42f, 0.38f, 1.0f);
const ImVec4 kUnknownColor(1.0f, 0.68f, 0.3f, 1.0f);

std::string joinLines(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) out += '\n';
        out += lines[i];
    }
    return out;
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> out;
    if (text.empty()) return out;
    size_t start = 0;
    while (true) {
        size_t nl = text.find('\n', start);
        std::string line = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(std::move(line));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out;
}

bool contains(const std::vector<std::string>& list, const std::string& v) {
    return std::find(list.begin(), list.end(), v) != list.end();
}

std::string quoted(const std::string& s, size_t max = 28) {
    std::string t = s.size() > max ? s.substr(0, max - 3) + "..." : s;
    return "\"" + t + "\"";
}

std::string fmtSeconds(float s) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(std::round(s * 100.0f) / 100.0f));
    return buf;
}

// Which fields an action type uses (per the comments in gameplay/Action.h).
enum class TargetKind { None, Flag, Item, Npc, Sound, Entity, Sequence, Hook };
struct ActionFields {
    TargetKind target = TargetKind::None;
    const char* targetLabel = "Target";
    bool value = false;
    const char* valueLabel = "Value";
    bool text = false;
    const char* textLabel = "Text";
    bool textIsItem = false;
    bool lines = false;
    bool amount = false;
    const char* amountLabel = "Amount";
    bool vec = false;
    const char* vecLabel = "Vector";
    int color = 0; // 0 none, 3 rgb, 4 rgba
};

ActionFields fieldsOf(ActionType t) {
    ActionFields f;
    switch (t) {
    case ActionType::SetFlag: f.target = TargetKind::Flag; f.targetLabel = "Flag"; f.value = true; break;
    case ActionType::AddFlag: f.target = TargetKind::Flag; f.targetLabel = "Flag"; f.value = true; f.valueLabel = "Delta"; break;
    case ActionType::Give:
    case ActionType::Take: f.target = TargetKind::Item; f.targetLabel = "Item"; break;
    case ActionType::Swap:
        f.target = TargetKind::Item; f.targetLabel = "Item";
        f.text = true; f.textLabel = "Replace with"; f.textIsItem = true;
        break;
    case ActionType::Look: f.text = true; break;
    case ActionType::Say:
        f.target = TargetKind::Npc; f.targetLabel = "Npc";
        f.lines = true;
        f.text = true; f.textLabel = "Voice id";
        break;
    case ActionType::Talk: f.target = TargetKind::Npc; f.targetLabel = "Npc"; break;
    case ActionType::Sound:
        f.target = TargetKind::Sound; f.targetLabel = "Sound";
        f.amount = true; f.amountLabel = "Volume";
        f.value = true; f.valueLabel = "Pitch %";
        break;
    case ActionType::Show:
    case ActionType::Hide:
    case ActionType::Enable:
    case ActionType::Disable: f.target = TargetKind::Entity; f.targetLabel = "Entity"; break;
    case ActionType::Move: f.target = TargetKind::Entity; f.targetLabel = "Entity"; f.vec = true; f.vecLabel = "Position"; break;
    case ActionType::Rotate: f.target = TargetKind::Entity; f.targetLabel = "Entity"; f.vec = true; f.vecLabel = "Rotation"; break;
    case ActionType::TweenLight:
        f.target = TargetKind::Entity; f.targetLabel = "Light";
        f.amount = true; f.amountLabel = "Intensity";
        f.color = 4;
        break;
    case ActionType::TweenEmissive:
        f.target = TargetKind::Entity; f.targetLabel = "Entity";
        f.color = 3;
        f.amount = true; f.amountLabel = "Strength";
        break;
    case ActionType::PlaySequence: f.target = TargetKind::Sequence; f.targetLabel = "Sequence"; break;
    case ActionType::Hook: f.target = TargetKind::Hook; f.targetLabel = "Hook"; break;
    }
    return f;
}

// Cached list of the project's sound files.
struct SoundCache {
    std::string root;
    double time = -100.0;
    std::vector<std::string> ids;
};

void collectFlags(const Condition& c, std::set<std::string>& out) {
    for (const std::string& f : c.flagsUsed()) out.insert(f);
}
void collectFlags(const ActionList& list, std::set<std::string>& out) {
    for (const Action& a : list)
        if ((a.type == ActionType::SetFlag || a.type == ActionType::AddFlag) && !a.target.empty()) out.insert(a.target);
}

} // namespace

// --- Basics ---------------------------------------------------------------------------------

std::string undoKey(const char* label) { return "gp/" + std::to_string(ImGui::GetID(label)); }

bool beginFieldTable(const char* id, float labelEm) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * labelEm);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

void fieldLabel(const char* name, const char* tooltip) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    if (tooltip && *tooltip) ImGui::SetItemTooltip("%s", tooltip);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
}

bool rowButton(const char* label, const char* tooltip) {
    bool clicked = ImGui::SmallButton(label);
    if (tooltip) ImGui::SetItemTooltip("%s", tooltip);
    return clicked;
}

float rowControlsWidth() {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float h = ImGui::GetFrameHeight();
    return h * 2 + ImGui::CalcTextSize("Dup").x + ImGui::CalcTextSize("x").x + st.FramePadding.x * 4 + st.ItemInnerSpacing.x * 3;
}

std::string fitText(const std::string& text, float width) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    const float dots = ImGui::CalcTextSize("...").x;
    size_t lo = 0, hi = text.size();
    while (lo < hi) { // longest prefix that fits with the dots
        size_t mid = (lo + hi + 1) / 2;
        if (ImGui::CalcTextSize(text.c_str(), text.c_str() + mid).x + dots <= width) lo = mid;
        else hi = mid - 1;
    }
    while (lo > 0 && (static_cast<unsigned char>(text[lo]) & 0xC0) == 0x80) --lo; // don't split a UTF-8 sequence
    return text.substr(0, lo) + "...";
}

bool rowHeader(const char* id, const std::string& label, int index, int count, const char* dragType, RowAction& action,
               ImGuiTreeNodeFlags extraFlags) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float menuW = ImGui::CalcTextSize("...").x + st.FramePadding.x * 2.0f;
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    // Arrow + padding on the left, the menu button and a gap on the right.
    const float room = ImGui::GetContentRegionAvail().x - menuW - ImGui::GetFontSize() - st.FramePadding.x * 3 - st.ItemSpacing.x * 2;
    std::string text = fitText(label, std::max(10.0f, room)) + id;
    const bool open = ImGui::TreeNodeEx(text.c_str(), ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_AllowOverlap |
                                                          ImGuiTreeNodeFlags_FramePadding | extraFlags);
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(dragType, &index, sizeof(index));
        ImGui::Text("Move %s", fitText(label, ImGui::GetFontSize() * 20.0f).c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(dragType)) {
            int from = -1;
            std::memcpy(&from, p->Data, sizeof(from));
            if (from != index && from >= 0 && from < count) action = {kRowMove, from, index};
        }
        ImGui::EndDragDropTarget();
    }
    auto menu = [&] {
        if (ImGui::MenuItem("Move up", nullptr, false, index > 0)) action = {kRowUp, index, -1};
        if (ImGui::MenuItem("Move down", nullptr, false, index + 1 < count)) action = {kRowDown, index, -1};
        if (ImGui::MenuItem("Duplicate")) action = {kRowDuplicate, index, -1};
        ImGui::Separator();
        if (ImGui::MenuItem("Delete")) action = {kRowDelete, index, -1};
    };
    if (ImGui::BeginPopupContextItem("##rowctx")) {
        menu();
        ImGui::EndPopup();
    }
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), right - menuW));
    if (ImGui::Button("...", ImVec2(menuW, 0))) ImGui::OpenPopup("##rowmenu");
    ImGui::SetItemTooltip("Move, duplicate or delete (or drag the row to reorder)");
    if (ImGui::BeginPopup("##rowmenu")) {
        menu();
        ImGui::EndPopup();
    }
    return open;
}

int rowControls(bool canUp, bool canDown, float rightEdge) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float h = ImGui::GetFrameHeight();
    const float w = rowControlsWidth();
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), rightEdge - w));
    int op = kRowNone;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(st.ItemInnerSpacing.x, st.ItemSpacing.y));
    ImGui::BeginDisabled(!canUp);
    if (ImGui::ArrowButton("##up", ImGuiDir_Up)) op = kRowUp;
    ImGui::SetItemTooltip("Move up");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canDown);
    if (ImGui::ArrowButton("##down", ImGuiDir_Down)) op = kRowDown;
    ImGui::SetItemTooltip("Move down");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Dup", ImVec2(0, h))) op = kRowDuplicate;
    ImGui::SetItemTooltip("Duplicate");
    ImGui::SameLine();
    if (ImGui::Button("x", ImVec2(0, h))) op = kRowDelete;
    ImGui::SetItemTooltip("Delete");
    ImGui::PopStyleVar();
    return op;
}

// --- Pickers -----------------------------------------------------------------------------------

bool comboInput(const char* id, std::string& value, const std::vector<std::string>& options, const char* hint,
                const char* unknownTooltip) {
    ImGui::PushID(id);
    ImGui::BeginGroup();
    const ImGuiStyle& st = ImGui::GetStyle();
    const float button = ImGui::GetFrameHeight();
    const float width = std::max(40.0f, ImGui::CalcItemWidth());
    const bool unknown = !value.empty() && !options.empty() && !contains(options, value);
    bool changed = false;

    ImGui::SetNextItemWidth(std::max(20.0f, width - button - st.ItemInnerSpacing.x));
    if (unknown) ImGui::PushStyleColor(ImGuiCol_Text, kUnknownColor);
    changed |= ImGui::InputTextWithHint("##text", hint ? hint : "", &value);
    if (unknown) ImGui::PopStyleColor();
    if (unknown && unknownTooltip) ImGui::SetItemTooltip("%s", unknownTooltip);
    const ImVec2 popupPos(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y);
    ImGui::SameLine(0, st.ItemInnerSpacing.x);
    if (ImGui::ArrowButton("##open", ImGuiDir_Down)) ImGui::OpenPopup("##choices");
    ImGui::SetNextWindowPos(popupPos);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(FLT_MAX, ImGui::GetTextLineHeightWithSpacing() * 14));
    if (ImGui::BeginPopup("##choices")) {
        if (options.empty()) ImGui::TextDisabled("(nothing to choose from)");
        for (const std::string& o : options)
            if (ImGui::Selectable(o.c_str(), o == value) && o != value) {
                value = o;
                changed = true;
            }
        ImGui::EndPopup();
    }
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}

std::vector<std::string> entityNames(Editor& ed) {
    std::set<std::string> names;
    World& w = ed.world();
    for (auto [e, n] : w.view<Name>().each())
        if (!n.value.empty() && !w.pendingDestroy(e)) names.insert(n.value);
    for (auto [e, it] : w.view<Interactable>().each())
        if (!it.id.empty() && !w.pendingDestroy(e)) names.insert(it.id);
    return {names.begin(), names.end()};
}

std::vector<std::string> itemIds(Editor& ed) {
    std::vector<std::string> out;
    for (const ItemDef& i : ed.gameData().items)
        if (!i.id.empty() && !contains(out, i.id)) out.push_back(i.id);
    return out;
}

std::vector<std::string> npcIds(Editor& ed) {
    std::vector<std::string> out;
    for (const NpcDef& n : ed.gameData().npcs)
        if (!n.id.empty()) out.push_back(n.id);
    return out;
}

std::vector<std::string> sequenceIds(Editor& ed) {
    std::vector<std::string> out;
    for (const Sequence& s : ed.gameData().sequences)
        if (!s.id.empty()) out.push_back(s.id);
    return out;
}

std::vector<std::string> soundIds(Editor& ed) {
    static SoundCache cache;
    const double now = ImGui::GetTime();
    if (cache.root != ed.projectDir() || now - cache.time > 2.0) {
        cache.root = ed.projectDir();
        cache.time = now;
        cache.ids.clear();
        fs::path dir = fs::path(ed.projectDir()) / "sounds";
        std::error_code ec;
        if (fs::is_directory(dir, ec)) {
            for (fs::recursive_directory_iterator i(dir, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && i != end; i.increment(ec)) {
                std::error_code e2;
                if (!i->is_regular_file(e2)) continue;
                fs::path rel = i->path().lexically_relative(dir);
                std::string ext = rel.extension().string();
                if (ext != ".wav" && ext != ".WAV") continue;
                cache.ids.push_back(rel.replace_extension().generic_string());
            }
            std::sort(cache.ids.begin(), cache.ids.end());
        }
    }
    return cache.ids;
}

std::vector<std::string> knownFlags(Editor& ed) {
    std::set<std::string> flags;
    const GameData& d = ed.gameData();
    auto node = [&](const DialogueNode& n) {
        collectFlags(n.when, flags);
        collectFlags(n.actions, flags);
    };
    for (const NpcDef& n : d.npcs) {
        for (const DialogueNode& t : n.talk) node(t);
        for (const ShowRule& r : n.show) node(r.node);
    }
    for (const Sequence& s : d.sequences) collectFlags(s.actions, flags);
    World& w = ed.world();
    for (auto [e, it] : w.view<Interactable>().each())
        for (const UseRule& r : it.rules) {
            collectFlags(r.when, flags);
            collectFlags(r.actions, flags);
        }
    for (auto [e, t] : w.view<Trigger>().each()) {
        collectFlags(t.when, flags);
        collectFlags(t.actions, flags);
    }
    return {flags.begin(), flags.end()};
}

std::string itemsSummary(const std::vector<std::string>& items, bool useRule) {
    if (items.empty()) return useRule ? "(empty hands)" : "(any item)";
    if (contains(items, "*")) return "(any item)";
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) out += ", ";
        out += items[i];
    }
    return out;
}

bool itemsMultiSelect(const char* id, std::vector<std::string>& items, const std::vector<std::string>& known, bool useRule) {
    ImGui::PushID(id);
    bool changed = false;
    std::string preview = itemsSummary(items, useRule);
    if (ImGui::BeginCombo("##items", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (useRule) {
            if (ImGui::Selectable("Empty hands", items.empty(), ImGuiSelectableFlags_NoAutoClosePopups)) {
                changed = !items.empty();
                items.clear();
            }
            ImGui::SetItemTooltip("Matches only when no item is selected");
            bool any = contains(items, "*");
            if (ImGui::Checkbox("Any item (*)", &any)) {
                std::erase(items, std::string("*"));
                if (any) items.push_back("*");
                changed = true;
            }
        } else {
            if (ImGui::Selectable("Any item", items.empty(), ImGuiSelectableFlags_NoAutoClosePopups)) {
                changed = !items.empty();
                items.clear();
            }
        }
        ImGui::Separator();
        if (known.empty()) ImGui::TextDisabled("No items in Game Data yet");
        for (const std::string& k : known) {
            bool on = contains(items, k);
            if (ImGui::Checkbox(k.c_str(), &on)) {
                std::erase(items, k);
                if (on) items.push_back(k);
                changed = true;
            }
        }
        // Ids that aren't (or no longer) items: offer to remove them.
        for (size_t i = 0; i < items.size(); ++i) {
            const std::string& v = items[i];
            if (v == "*" || contains(known, v)) continue;
            bool on = true;
            ImGui::PushStyleColor(ImGuiCol_Text, kUnknownColor);
            std::string label = v + " (unknown)";
            if (ImGui::Checkbox(label.c_str(), &on) && !on) {
                items.erase(items.begin() + static_cast<long>(i));
                changed = true;
                ImGui::PopStyleColor();
                break;
            }
            ImGui::PopStyleColor();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return changed;
}

// --- Conditions ------------------------------------------------------------------------------

bool editCondition(const char* label, Condition& condition) {
    ImGui::PushID(label);
    ImGui::BeginGroup();
    std::string text = condition.source();
    const bool bad = !condition.valid();
    if (bad) ImGui::PushStyleColor(ImGuiCol_Border, kErrorColor);
    if (bad) ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    const bool changed = ImGui::InputTextWithHint("##cond", "always", &text);
    if (bad) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted("Condition, e.g.  seq >= 3 && has(papers) || !door_barred");
        std::vector<std::string> flags = condition.flagsUsed(), items = condition.itemsUsed();
        if (condition.empty()) ImGui::TextDisabled("Empty: always true");
        if (!flags.empty()) {
            ImGui::SeparatorText("Flags");
            for (const std::string& f : flags) ImGui::BulletText("%s", f.c_str());
        }
        if (!items.empty()) {
            ImGui::SeparatorText("Items");
            for (const std::string& i : items) ImGui::BulletText("%s", i.c_str());
        }
        ImGui::EndTooltip();
    }
    if (changed) condition = text;
    if (!condition.valid()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::TextWrapped("%s", condition.error().c_str());
        ImGui::PopStyleColor();
    }
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}

bool editCondition(Editor& ed, const char* label, Condition& condition) {
    return undoable(ed, condition, label, [&](Condition& c) { return editCondition(label, c); });
}

bool editLines(Editor& ed, const char* label, std::vector<std::string>& lines, float heightInLines) {
    std::string text = joinLines(lines);
    const float h = ImGui::GetTextLineHeight() * std::max(1.0f, heightInLines) + ImGui::GetStyle().FramePadding.y * 2.0f;
    bool changed = undoable(ed, text, label, [&](std::string& v) {
        return ImGui::InputTextMultiline(label, &v, ImVec2(-FLT_MIN, h));
    });
    if (ImGui::IsItemHovered()) ImGui::SetItemTooltip("One line of dialogue per line");
    if (changed) lines = splitLines(text); // undo was recorded inside undoable, before `text` changed
    return changed;
}

// --- Actions -----------------------------------------------------------------------------------

std::string actionSummary(const Action& a) {
    std::string s = actionTypeName(a.type);
    const ActionFields f = fieldsOf(a.type);
    auto add = [&](const std::string& part) {
        if (!part.empty()) s += " " + part;
    };
    switch (a.type) {
    case ActionType::SetFlag: add(a.target + " = " + std::to_string(a.value)); break;
    case ActionType::AddFlag: add(a.target + (a.value >= 0 ? " += " : " -= ") + std::to_string(std::abs(a.value))); break;
    case ActionType::Swap: add(a.target + " -> " + a.text); break;
    case ActionType::Look: add(quoted(a.text)); break;
    case ActionType::Say: add(a.target + (a.lines.empty() ? std::string() : " " + quoted(a.lines.front(), 20))); break;
    default:
        if (f.target != TargetKind::None) add(a.target);
        break;
    }
    return s;
}

ImU32 actionColor(ActionType t, float alpha) {
    switch (t) {
    case ActionType::SetFlag:
    case ActionType::AddFlag:
    case ActionType::Give:
    case ActionType::Take:
    case ActionType::Swap: return rgba(0.30f, 0.62f, 0.40f, alpha); // state: green
    case ActionType::Look:
    case ActionType::Say:
    case ActionType::Talk:
    case ActionType::Sound: return rgba(0.32f, 0.50f, 0.82f, alpha); // feedback: blue
    case ActionType::PlaySequence:
    case ActionType::Hook: return rgba(0.55f, 0.55f, 0.60f, alpha); // flow: grey
    default: return rgba(0.80f, 0.55f, 0.28f, alpha);                // world: orange
    }
}

bool editAction(Editor& ed, const char* id, Action& a) {
    ImGui::PushID(id);
    bool changed = false;
    const ActionFields f = fieldsOf(a.type);
    if (beginFieldTable("action", 5.5f)) {
        fieldLabel("Type");
        {
            int type = static_cast<int>(a.type);
            const std::vector<std::string>& names = actionTypeNames();
            changed |= undoable(
                ed, type, "Edit action type",
                [&](int& v) {
                    bool picked = false;
                    if (ImGui::BeginCombo("##type", actionTypeName(static_cast<ActionType>(v)), ImGuiComboFlags_HeightLarge)) {
                        for (size_t i = 0; i < names.size(); ++i) {
                            if (i == 5 || i == 9 || i == 17) ImGui::Separator(); // state | feedback | world | flow
                            if (ImGui::Selectable(names[i].c_str(), static_cast<int>(i) == v) && static_cast<int>(i) != v) {
                                v = static_cast<int>(i);
                                picked = true;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    return picked;
                },
                false);
            a.type = static_cast<ActionType>(type);
        }
        fieldLabel("At / Dur.", "Start time in seconds after the list starts, and duration (tweens; 0 = instant)");
        {
            vec2 times{a.at, a.duration};
            if (undoable(ed, times, "Edit action time", [](vec2& v) {
                    bool c = ImGui::DragFloat2("##time", &v.x, 0.01f, 0.0f, 600.0f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
                    return c;
                })) {
                a.at = times.x;
                a.duration = times.y;
                changed = true;
            }
        }
        if (f.target != TargetKind::None) {
            fieldLabel(f.targetLabel);
            std::vector<std::string> options;
            const char* hint = "";
            const char* unknown = "Not a known id";
            switch (f.target) {
            case TargetKind::Flag: options = knownFlags(ed); hint = "flag name"; unknown = nullptr; break;
            case TargetKind::Item: options = itemIds(ed); hint = "item id"; unknown = "Not an item in Game Data"; break;
            case TargetKind::Npc: options = npcIds(ed); hint = "npc id"; unknown = "Not an npc in Game Data"; break;
            case TargetKind::Sound: options = soundIds(ed); hint = "sound id"; unknown = "No such file in sounds/"; break;
            case TargetKind::Entity: options = entityNames(ed); hint = "entity name"; unknown = "No entity has this name in the scene"; break;
            case TargetKind::Sequence: options = sequenceIds(ed); hint = "sequence id"; unknown = "Not a sequence in Game Data"; break;
            case TargetKind::Hook: hint = "hook name (handled by game code)"; break;
            case TargetKind::None: break;
            }
            if (f.target == TargetKind::Hook)
                changed |= undoable(ed, a.target, "Edit action target", [&](std::string& v) { return ImGui::InputTextWithHint("##target", hint, &v); });
            else
                changed |= undoable(ed, a.target, "Edit action target", [&](std::string& v) { return comboInput("##target", v, options, hint, unknown); });
        }
        if (f.text) {
            fieldLabel(f.textLabel);
            if (f.textIsItem) {
                std::vector<std::string> options = itemIds(ed);
                changed |= undoable(ed, a.text, "Edit action text", [&](std::string& v) {
                    return comboInput("##text", v, options, "item id", "Not an item in Game Data");
                });
            } else if (a.type == ActionType::Say) {
                changed |= undoable(ed, a.text, "Edit action text", [&](std::string& v) {
                    return ImGui::InputTextWithHint("##text", "voice id (default <npc>_say)", &v);
                });
            } else {
                changed |= undoable(ed, a.text, "Edit action text", [&](std::string& v) {
                    return ImGui::InputTextMultiline("##text", &v, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 2.0f + 8.0f));
                });
            }
        }
        if (f.lines) {
            fieldLabel("Lines");
            changed |= editLines(ed, "##lines", a.lines, 3.0f);
        }
        if (f.value) {
            fieldLabel(f.valueLabel, a.type == ActionType::Sound ? "Pitch in percent; 0 = 100" : nullptr);
            changed |= undoable(ed, a.value, "Edit action value", [](int& v) { return ImGui::DragInt("##value", &v, 0.2f); });
        }
        if (f.amount) {
            fieldLabel(f.amountLabel);
            changed |= undoable(ed, a.amount, "Edit action amount",
                                [](float& v) { return ImGui::DragFloat("##amount", &v, 0.01f, 0.0f, 1000.0f, "%.2f"); });
        }
        if (f.vec) {
            fieldLabel(f.vecLabel, a.type == ActionType::Rotate ? "Euler angles in degrees" : "World position");
            changed |= undoable(ed, a.vec, "Edit action vector", [&](vec3& v) {
                return ImGui::DragFloat3("##vec", &v.x, a.type == ActionType::Rotate ? 0.5f : 0.02f, 0.0f, 0.0f, "%.2f");
            });
        }
        if (f.color == 3) {
            fieldLabel("Color");
            changed |= undoable(ed, a.color, "Edit action color", [](vec4& v) {
                return ImGui::ColorEdit3("##color", &v.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
            });
        } else if (f.color == 4) {
            fieldLabel("Color", "Alpha 0 keeps the light's colour; above 0 the colour is tweened too");
            changed |= undoable(ed, a.color, "Edit action color", [](vec4& v) {
                return ImGui::ColorEdit4("##color", &v.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_AlphaBar);
            });
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    return changed;
}

bool editActionList(Editor& ed, const char* id, ActionList& list) {
    ImGui::PushID(id);
    bool changed = false;
    RowAction rowAction;
    static ImGuiID s_openNext = 0; // a row just added opens
    const std::string dragType = "SD_ACT" + std::to_string(ImGui::GetID("drag") & 0xffffff);
    for (size_t i = 0; i < list.size(); ++i) {
        Action& a = list[i];
        ImGui::PushID(static_cast<int>(i));
        if (s_openNext == ImGui::GetID("###row")) {
            ImGui::SetNextItemOpen(true);
            s_openNext = 0;
        }
        ImGui::PushStyleColor(ImGuiCol_Header, actionColor(a.type, 0.28f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, actionColor(a.type, 0.42f));
        const bool open = rowHeader("###row", fmtSeconds(a.at) + "s  " + actionSummary(a), static_cast<int>(i),
                                    static_cast<int>(list.size()), dragType.c_str(), rowAction);
        ImGui::PopStyleColor(2);
        if (open) {
            changed |= editAction(ed, "action", a);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (rowAction.op != kRowNone) {
        int moved = applyRowAction(ed, list, rowAction, "action");
        if (rowAction.op == kRowDuplicate && moved >= 0) {
            ImGui::PushID(moved);
            s_openNext = ImGui::GetID("###row");
            ImGui::PopID();
        }
        changed = true;
    }
    if (ImGui::SmallButton("+ Action")) ImGui::OpenPopup("add_action");
    if (list.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("no actions");
    }
    if (ImGui::BeginPopup("add_action")) {
        const std::vector<std::string>& names = actionTypeNames();
        for (size_t t = 0; t < names.size(); ++t) {
            if (t == 5 || t == 9 || t == 17) ImGui::Separator();
            if (ImGui::Selectable(names[t].c_str())) {
                Action a;
                a.type = static_cast<ActionType>(t);
                if (!list.empty()) a.at = list.back().at;
                commit(ed, "Add action", [&] { list.push_back(a); });
                ImGui::PushID(static_cast<int>(list.size() - 1));
                s_openNext = ImGui::GetID("###row");
                ImGui::PopID();
                changed = true;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

// --- Component inspectors ----------------------------------------------------------------------

namespace {

bool hasColliderBelow(World& w, Entity e, int depth = 0) {
    if (w.has<Collider>(e)) return true;
    if (depth > 32) return false;
    for (Entity c : w.children(e))
        if (hasColliderBelow(w, c, depth + 1)) return true;
    return false;
}

void drawInteractableRules(Editor& ed, Entity e, void* component) {
    auto& it = *static_cast<Interactable*>(component);
    World& w = ed.world();
    if (!hasColliderBelow(w, e)) {
        ImGui::PushStyleColor(ImGuiCol_Text, kUnknownColor);
        ImGui::TextWrapped("Needs a Collider (on this entity or a child) to be clickable.");
        ImGui::PopStyleColor();
        if (ImGui::SmallButton("Add Collider")) {
            commit(ed, "Add Collider", [&] {
                Collider c = Collider::box(vec3(0.5f));
                if (auto* mr = w.tryGet<MeshRenderer>(e); mr && mr->mesh) {
                    AABB b = mr->mesh->bounds();
                    c.halfExtents = glm::max((b.max - b.min) * 0.5f, vec3(0.01f));
                }
                w.add<Collider>(e, c);
            });
        }
    }
    ImGui::SeparatorText("Rules");
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("First match wins: the selected item, then the condition.");
    ImGui::PopStyleColor();
    const std::vector<std::string> items = itemIds(ed);
    RowAction rowAction;
    for (size_t i = 0; i < it.rules.size(); ++i) {
        UseRule& rule = it.rules[i];
        ImGui::PushID(static_cast<int>(i));
        std::string header = "Rule " + std::to_string(i + 1) + ": " + itemsSummary(rule.items, true);
        if (!rule.when.empty()) header += "  if " + rule.when.source();
        bool open = rowHeader("###rule", header, static_cast<int>(i), static_cast<int>(it.rules.size()), "SD_USE_RULE", rowAction,
                              ImGuiTreeNodeFlags_DefaultOpen);
        if (open) {
            if (beginFieldTable("rule", 5.5f)) {
                fieldLabel("Items", "The selected item must be one of these. Empty hands = no item selected; * = any item");
                undoable(ed, rule.items, "Edit rule items", [&](std::vector<std::string>& v) {
                    return itemsMultiSelect("##items", v, items, true);
                }, false);
                fieldLabel("When", "Extra condition; empty = always");
                editCondition(ed, "##when", rule.when);
                ImGui::EndTable();
            }
            editActionList(ed, "actions", rule.actions);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (rowAction.op != kRowNone) applyRowAction(ed, it.rules, rowAction, "rule");
    if (ImGui::SmallButton("+ Rule")) commit(ed, "Add rule", [&] { it.rules.emplace_back(); });
}

void drawTriggerLogic(Editor& ed, Entity, void* component) {
    auto& t = *static_cast<Trigger*>(component);
    if (beginFieldTable("trigger", 5.5f)) {
        fieldLabel("When", "Fires only while this holds; empty = always");
        editCondition(ed, "##when", t.when);
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Actions");
    editActionList(ed, "actions", t.actions);
}

} // namespace

void registerGameplayInspectors() {
    registerComponentInspector("Interactable", drawInteractableRules);
    registerComponentInspector("Trigger", drawTriggerLogic);
}

// --- Viewport overlay ----------------------------------------------------------------------

void drawGameplayGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj) {
    if (!dl || !pj.line) return;
    World& w = ed.world();
    auto box = [&](Entity e, const vec3& size, ImU32 color, float thickness, const std::string& label) {
        mat4 m = w.worldMatrix(e);
        vec3 h = glm::abs(size) * 0.5f;
        vec3 c[8];
        for (int i = 0; i < 8; ++i)
            c[i] = vec3(m * vec4((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z, 1.0f));
        const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (auto& edge : edges) pj.line(c[edge[0]], c[edge[1]], color, thickness);
        ImVec2 s;
        if (!label.empty() && pj.project && pj.project(vec3(m * vec4(0, h.y, 0, 1)), s)) dl->AddText(s, color, label.c_str());
    };
    const Entity sel = ed.selected();
    for (auto [e, t] : w.view<Trigger>().each()) {
        if (w.pendingDestroy(e)) continue;
        const bool on = e == sel;
        box(e, t.size, rgba(0.35f, 0.9f, 0.45f, t.enabled ? (on ? 1.0f : 0.6f) : 0.25f), on ? 2.0f : 1.0f, on ? ed.entityLabel(e) : std::string());
    }
    for (auto [e, a] : w.view<Area>().each()) {
        if (w.pendingDestroy(e)) continue;
        const bool on = e == sel;
        box(e, a.size, rgba(0.4f, 0.65f, 1.0f, on ? 1.0f : 0.45f), on ? 2.0f : 1.0f, on ? (a.id.empty() ? ed.entityLabel(e) : a.id) : std::string());
    }
}

} // namespace sd::editor
