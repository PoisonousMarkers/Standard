// History panel: the undo / redo steps as a list. Click a step to go back (or forward)
// to the state right after it; the current state is highlighted and the state that is
// saved on disk carries a disk icon.
#include "Editor.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace sd::editor {

std::string Editor::historyLabel(int position) const {
    const int u = static_cast<int>(m_undoLabels.size()), r = static_cast<int>(m_redoLabels.size());
    if (position >= 1 && position <= u) return m_undoLabels[static_cast<size_t>(position - 1)];
    // Redo steps are a stack: the next one to redo is at the back.
    if (position > u && position <= u + r) return m_redoLabels[static_cast<size_t>(r - (position - u))];
    return {};
}

void Editor::jumpToHistory(int position) {
    if (playing()) return;
    position = std::clamp(position, 0, historySize());
    const int from = historyPosition();
    if (position == from) return;
    while (historyPosition() > position && canUndo()) undo();
    while (historyPosition() < position && canRedo()) redo();
    SD_INFO("History: moved {} step{} {}", std::abs(position - from), std::abs(position - from) == 1 ? "" : "s",
            position < from ? "back" : "forward");
}

namespace {
const char* stepIcon(const std::string& label) {
    auto has = [&](const char* word) { return label.find(word) != std::string::npos; };
    if (has("Create") || has("Paste") || has("Instantiate") || has("Place")) return ICON_FA_PLUS;
    if (has("Delete") || has("Remove")) return ICON_FA_TRASH_CAN;
    if (has("Duplicate")) return ICON_FA_CLONE;
    if (has("Move") || has("Reparent") || has("Group")) return ICON_FA_SITEMAP;
    if (has("Transform") || has("Gizmo") || has("Drop")) return ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT;
    if (has("Keep Play")) return ICON_FA_CIRCLE_PLAY;
    if (has("Prefab")) return ICON_FA_CUBES;
    if (has("Rename") || has("Name")) return ICON_FA_PEN;
    return ICON_FA_CIRCLE_DOT;
}
} // namespace

void drawHistory(Editor& ed) {
    bool& open = panels().history;
    if (!open) return;
    const float s = ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain;
    // First time: dock it next to the Inspector.
    if (ImGuiWindow* insp = ImGui::FindWindowByName(kInspectorWindow); insp && insp->DockId &&
        !ImGui::FindWindowSettingsByID(ImHashStr(kHistoryWindow)))
        ImGui::SetNextWindowDockID(insp->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kHistoryWindow, &open)) {
        ImGui::End();
        return;
    }
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    const int size = ed.historySize(), current = ed.historyPosition(), saved = ed.savedHistoryPosition();

    // Header: undo / redo buttons and the step count.
    ImGui::BeginDisabled(ed.playing() || !ed.canUndo());
    if (ImGui::Button(icons ? ICON_FA_ROTATE_LEFT : "Undo")) ed.undo();
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Undo  (Ctrl+Z)");
    ImGui::SameLine(0, 4.0f * s);
    ImGui::BeginDisabled(ed.playing() || !ed.canRedo());
    if (ImGui::Button(icons ? ICON_FA_ROTATE_RIGHT : "Redo")) ed.redo();
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Redo  (Ctrl+Y)");
    ImGui::SameLine(0, 10.0f * s);
    ImGui::AlignTextToFramePadding();
    if (ed.playing()) ImGui::TextColored(p.warn, "Playing: the history is frozen until Stop");
    else ImGui::TextDisabled("%d step%s, at %d", size, size == 1 ? "" : "s", current);
    ImGui::Separator();

    static int lastSize = -1, lastCurrent = -1;
    const bool scrollToCurrent = size != lastSize || current != lastCurrent;
    lastSize = size;
    lastCurrent = current;

    ImGui::BeginChild("##steps", ImVec2(0, 0), ImGuiChildFlags_None);
    ImGui::BeginDisabled(ed.playing());
    int jump = -1;
    const float rowH = ImGui::GetFrameHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i <= size; ++i) {
        ImGui::PushID(i);
        const bool isCurrent = i == current, isFuture = i > current;
        const std::string label = i == 0 ? std::string(ed.scenePath().empty() ? "New scene" : "Opened " + fs::path(ed.scenePath()).filename().string())
                                         : ed.historyLabel(i);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        if (ImGui::Selectable("##row", isCurrent, ImGuiSelectableFlags_None, ImVec2(w, rowH))) jump = i;
        if (ImGui::IsItemHovered() && !isCurrent)
            ImGui::SetTooltip(i < current ? "Undo back to here (%d step%s)" : "Redo up to here (%d step%s)", std::abs(current - i),
                              std::abs(current - i) == 1 ? "" : "s");
        if (isCurrent && scrollToCurrent) ImGui::SetScrollHereY(0.5f);
        // Row content: step number, icon, label, saved marker.
        const float ty = a.y + (rowH - ImGui::GetFontSize()) * 0.5f;
        float x = a.x + 6.0f * s;
        const ImU32 dim = theme::u32(p.textFaint), text = theme::u32(isFuture ? p.textFaint : p.text);
        char num[16];
        std::snprintf(num, sizeof(num), "%d", i);
        dl->AddText(ImVec2(x + 22.0f * s - ImGui::CalcTextSize(num).x, ty), dim, num);
        x += 30.0f * s;
        if (icons) {
            const char* icon = i == 0 ? ICON_FA_FILE : stepIcon(label);
            dl->AddText(ImVec2(x, ty), isFuture ? dim : theme::u32(isCurrent ? p.text : p.textDim), icon);
            x += 22.0f * s;
        }
        dl->AddText(ImVec2(x, ty), text, label.c_str());
        if (i == saved) {
            const char* mark = icons ? ICON_FA_FLOPPY_DISK " saved" : "saved";
            const float mw = ImGui::CalcTextSize(mark).x;
            dl->AddText(ImVec2(a.x + w - mw - 8.0f * s, ty), theme::u32(p.success), mark);
        }
        ImGui::PopID();
    }
    if (size == 0) ImGui::TextDisabled("Nothing to undo yet. Changes to the scene show up here.");
    ImGui::EndDisabled();
    ImGui::EndChild();
    ImGui::End();
    if (jump >= 0) ed.jumpToHistory(jump);
}

} // namespace sd::editor
