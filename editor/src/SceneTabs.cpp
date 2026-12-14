// Scene tabs: several scenes open at once, one tab each above the viewport (as in Godot).
//
// Only the active tab's scene is the app's scene (it renders, Play copies it). The other
// tabs park their Scene object and everything the editor keeps per scene (settings, path,
// dirty flag, selection, hidden / locked, undo and redo, the editor camera) in a SceneTab.
// Switching swaps the two: stashActiveTab() moves the editor's members into the active
// tab's slot, activateTab() swaps the scenes, loadTab() moves the next tab's state in.
#include "Editor.h"
#include "AnimationPreview.h"
#include "ParticleWidgets.h"
#include "Theme.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // ImGuiTabBar (the order after a drag)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {
std::string tabTitle(const std::string& path) {
    if (path.empty()) return "Untitled";
    std::string name = fs::path(path).filename().string();
    for (const char* ext : {".scene.json", ".json"}) {
        const size_t n = std::strlen(ext);
        if (name.size() > n && name.compare(name.size() - n, n, ext) == 0) {
            name.resize(name.size() - n);
            break;
        }
    }
    return name;
}
} // namespace

// ---------------------------------------------------------------------------
// State swapping
// ---------------------------------------------------------------------------

void Editor::stashActiveTab() {
    SceneTab& t = m_tabs[static_cast<size_t>(m_activeTab)];
    t.settings = m_settings;
    t.path = m_scenePath;
    t.dirty = m_dirty;
    t.selected = m_selected;
    t.rangeAnchor = m_rangeAnchor;
    t.selection = std::move(m_selection);
    t.hidden = std::move(m_hidden);
    t.locked = std::move(m_locked);
    t.undo = std::move(m_undo);
    t.redo = std::move(m_redo);
    t.undoLabels = std::move(m_undoLabels);
    t.redoLabels = std::move(m_redoLabels);
    t.savedState = std::move(m_savedState);
    t.savedStep = m_savedStep;
    t.camera = m_view.camera;
    t.yaw = m_view.yaw;
    t.pitch = m_view.pitch;
    t.viewAxis = m_view.viewAxis;
    t.gameCamera = m_view.gameCamera;
    t.autosaveTimer = m_autosaveTimer;
    // Moved-from containers are valid but unspecified: make them empty.
    m_selection.clear();
    m_hidden.clear();
    m_locked.clear();
    m_undo.clear();
    m_redo.clear();
    m_undoLabels.clear();
    m_redoLabels.clear();
    m_savedState.clear();
}

void Editor::loadTab(SceneTab& t) {
    m_settings = t.settings;
    m_scenePath = t.path;
    m_dirty = t.dirty;
    m_selected = t.selected;
    m_rangeAnchor = t.rangeAnchor;
    m_selection = std::move(t.selection);
    m_hidden = std::move(t.hidden);
    m_locked = std::move(t.locked);
    m_undo = std::move(t.undo);
    m_redo = std::move(t.redo);
    m_undoLabels = std::move(t.undoLabels);
    m_redoLabels = std::move(t.redoLabels);
    m_savedState = std::move(t.savedState);
    m_savedStep = t.savedStep;
    m_view.camera = t.camera;
    m_view.yaw = t.yaw;
    m_view.pitch = t.pitch;
    m_view.viewAxis = t.viewAxis;
    m_view.gameCamera = t.gameCamera;
    m_autosaveTimer = t.autosaveTimer;
    t.selection.clear();
    t.hidden.clear();
    t.locked.clear();
    t.undo.clear();
    t.redo.clear();
    t.undoLabels.clear();
    t.redoLabels.clear();
    t.savedState.clear();
}

void Editor::activateTab(int index) {
    stashActiveTab();
    SceneTab& next = m_tabs[static_cast<size_t>(index)];
    m_tabs[static_cast<size_t>(m_activeTab)].scene = m_app->replaceSceneNow(std::move(next.scene));
    m_activeTab = index;
    loadTab(next);
    afterTabChange();
}

void Editor::afterTabChange() {
    ++m_sceneSerial; // the Scene object changed: panels that cache per scene start over
    ++m_changeSerial;
    ++m_selectionSerial;
    ++m_tabSelectSerial;
    m_undoMergeKey.clear();
    m_view.move.active = false;
    m_view.flying = false;
    m_view.marquee = false;
    m_view.pressed = false;
    m_view.hoverEntity = kNullEntity;
    m_view.pickStack.clear();
    m_view.gameCameraSelected = false;
    if (m_view.simulateParticles) setParticleSimulation(*this, false);
    stopAnimationPreview(*this);
    pruneSelection();
    saveOpenTabsToPrefs();
}

int Editor::addTabSlot() {
    stashActiveTab();
    SceneTab t;
    t.id = m_nextTabId++;
    m_tabs.push_back(std::move(t));
    m_tabs[static_cast<size_t>(m_activeTab)].scene = m_app->replaceSceneNow(std::make_unique<Scene>());
    m_activeTab = static_cast<int>(m_tabs.size()) - 1;
    // A blank state; doOpen / doNew fill it.
    m_settings = SceneSettings{};
    m_scenePath.clear();
    m_dirty = false;
    m_selected = m_rangeAnchor = kNullEntity;
    m_savedStep = -1;
    m_autosaveTimer = 0.0f;
    return m_activeTab;
}

void Editor::dropActiveTabSlot(int back) {
    SceneTab& prev = m_tabs[static_cast<size_t>(back)];
    m_app->replaceSceneNow(std::move(prev.scene)); // the slot's empty scene goes
    m_tabs.erase(m_tabs.begin() + m_activeTab);
    m_activeTab = back;
    loadTab(m_tabs[static_cast<size_t>(back)]);
    afterTabChange();
}

void Editor::saveOpenTabsToPrefs() {
    std::vector<std::string> open;
    int active = 0;
    for (int i = 0; i < tabCount(); ++i) {
        const std::string& path = i == m_activeTab ? m_scenePath : m_tabs[static_cast<size_t>(i)].path;
        if (path.empty()) continue;
        if (i == m_activeTab) active = static_cast<int>(open.size());
        open.push_back(path);
    }
    if (open == m_prefs.openScenes && active == m_prefs.activeScene) return;
    m_prefs.openScenes = std::move(open);
    m_prefs.activeScene = active;
    savePrefs();
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

std::vector<Editor::SceneTabInfo> Editor::sceneTabs() const {
    std::vector<SceneTabInfo> out;
    out.reserve(m_tabs.size());
    for (int i = 0; i < tabCount(); ++i) {
        const SceneTab& t = m_tabs[static_cast<size_t>(i)];
        SceneTabInfo info;
        info.id = t.id;
        info.active = i == m_activeTab;
        info.path = info.active ? m_scenePath : t.path;
        info.dirty = info.active ? m_dirty : t.dirty;
        info.title = tabTitle(info.path);
        out.push_back(std::move(info));
    }
    return out;
}

int Editor::findTab(const std::string& path) const {
    if (path.empty()) return -1;
    const std::string full = resolvePath(path);
    for (int i = 0; i < tabCount(); ++i) {
        const std::string& p = i == m_activeTab ? m_scenePath : m_tabs[static_cast<size_t>(i)].path;
        if (!p.empty() && p == full) return i;
    }
    return -1;
}

bool Editor::switchTab(int index) {
    if (index < 0 || index >= tabCount()) return false;
    if (index == m_activeTab) return true;
    if (playing()) {
        notify("Stop Play to switch to another scene", NotifyKind::Warning);
        ++m_tabSelectSerial; // the tab bar goes back to the playing scene
        return false;
    }
    activateTab(index);
    return true;
}

void Editor::newSceneTab() {
    if (playing()) stop();
    // An untouched untitled tab is reused (as the first one at start is).
    if (m_scenePath.empty() && !m_dirty && m_undo.empty() && m_redo.empty()) {
        doNew();
        afterTabChange();
        return;
    }
    addTabSlot();
    doNew();
    afterTabChange();
}

bool Editor::openSceneInNewTab(const std::string& path) {
    if (playing()) stop();
    const std::string full = resolvePath(path);
    if (const int open = findTab(full); open >= 0) return switchTab(open);
    if (!fs::exists(full)) {
        notify("Could not open " + fs::path(full).filename().string() + ": no such file", NotifyKind::Error);
        return false;
    }
    const int back = m_activeTab;
    addTabSlot();
    doOpen(full);
    if (m_scenePath != full) { // the file couldn't be read (doOpen said why)
        dropActiveTabSlot(back);
        return false;
    }
    afterTabChange();
    return true;
}

bool Editor::closeTab(int index, bool force) {
    if (index < 0 || index >= tabCount()) return false;
    if (playing()) {
        notify("Stop Play before closing a scene", NotifyKind::Warning);
        return false;
    }
    SceneTab& t = m_tabs[static_cast<size_t>(index)];
    const bool active = index == m_activeTab;
    const bool dirty = active ? m_dirty : t.dirty;
    if (dirty && !force) {
        m_closeTabId = t.id;
        m_askCloseTab = true;
        return false;
    }
    const std::string path = active ? m_scenePath : t.path;
    if (!path.empty()) {
        m_closedTabs.erase(std::remove(m_closedTabs.begin(), m_closedTabs.end(), path), m_closedTabs.end());
        m_closedTabs.push_back(path);
        if (m_closedTabs.size() > 20) m_closedTabs.erase(m_closedTabs.begin());
    }
    if (m_closeTabId == t.id) m_closeTabId = 0;
    if (tabCount() == 1) {
        // The last tab: a new untitled scene takes its place.
        m_tabs[0].id = m_nextTabId++;
        doNew();
        afterTabChange();
        return true;
    }
    if (active) activateTab(index + 1 < tabCount() ? index + 1 : index - 1);
    m_tabs.erase(m_tabs.begin() + index); // inactive now: its parked Scene goes with it
    if (m_activeTab > index) --m_activeTab;
    saveOpenTabsToPrefs();
    return true;
}

void Editor::resolveCloseTab(CloseChoice choice) {
    const u64 id = m_closeTabId;
    m_closeTabId = 0;
    m_askCloseTab = false;
    int index = -1;
    for (int i = 0; i < tabCount(); ++i)
        if (m_tabs[static_cast<size_t>(i)].id == id) index = i;
    if (index < 0 || choice == CloseChoice::Cancel) return;
    if (choice == CloseChoice::Discard) {
        if (gameDataChanged()) reloadGameData(); // as "Discard changes" does when opening another scene
        closeTab(index, true);
        return;
    }
    // Save: the tab's scene is saved from the active slot.
    if (index != m_activeTab && !switchTab(index)) return;
    if (m_scenePath.empty()) {
        requestSaveAs();
        notify("Choose where to save the scene, then close it again", NotifyKind::Info);
        return;
    }
    if (saveScene()) closeTab(m_activeTab, true);
}

bool Editor::reopenClosedTab() {
    while (!m_closedTabs.empty()) {
        const std::string path = m_closedTabs.back();
        m_closedTabs.pop_back();
        if (findTab(path) >= 0) continue; // open again already
        if (!fs::exists(path)) {
            notify("Can't reopen " + fs::path(path).filename().string() + ": the file is gone", NotifyKind::Warning);
            continue;
        }
        return openScene(path) && findTab(path) == m_activeTab;
    }
    return false;
}

void Editor::moveTab(int from, int to) {
    if (from < 0 || to < 0 || from >= tabCount() || to >= tabCount() || from == to) return;
    const u64 activeId = m_tabs[static_cast<size_t>(m_activeTab)].id;
    SceneTab moving = std::move(m_tabs[static_cast<size_t>(from)]);
    m_tabs.erase(m_tabs.begin() + from);
    m_tabs.insert(m_tabs.begin() + to, std::move(moving));
    for (int i = 0; i < tabCount(); ++i)
        if (m_tabs[static_cast<size_t>(i)].id == activeId) m_activeTab = i;
    ++m_tabBarGeneration; // the bar is rebuilt in the new order
    ++m_tabSelectSerial;
    saveOpenTabsToPrefs();
}

void Editor::drawCloseTabPopup() {
    if (m_askCloseTab) {
        m_askCloseTab = false;
        ImGui::OpenPopup("Close Scene");
    }
    if (!ImGui::BeginPopupModal("Close Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    std::string title = "this scene";
    for (const SceneTabInfo& t : sceneTabs())
        if (t.id == m_closeTabId) title = "\"" + t.title + "\"";
    ImGui::Text("Save the changes to %s before closing it?", title.c_str());
    ImGui::TextDisabled("Your changes are lost if you don't save them.");
    ImGui::Spacing();
    const float w = std::round(ImGui::GetFontSize() * 6.0f);
    if (ImGui::Button(theme::label(ICON_FA_FLOPPY_DISK, "Save").c_str(), ImVec2(w, 0))) {
        ImGui::CloseCurrentPopup();
        resolveCloseTab(CloseChoice::Save);
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save", ImVec2(w, 0))) {
        ImGui::CloseCurrentPopup();
        resolveCloseTab(CloseChoice::Discard);
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(w, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape) || m_closeTabId == 0) {
        ImGui::CloseCurrentPopup();
        if (m_closeTabId != 0) resolveCloseTab(CloseChoice::Cancel);
    }
    ImGui::EndPopup();
}

// ---------------------------------------------------------------------------
// The tab bar (top of the viewport)
// ---------------------------------------------------------------------------

void drawSceneTabs(Editor& ed) {
    struct BarState {
        u64 seenSelect = ~0ull;
        ImGuiID lastSelected = 0;
        int settle = 0; // frames to ignore selection changes after a forced one
    };
    static BarState st;
    const std::vector<Editor::SceneTabInfo> tabs = ed.sceneTabs();
    const float ui = ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain;

    const bool force = st.seenSelect != ed.m_tabSelectSerial;
    if (force) {
        st.seenSelect = ed.m_tabSelectSerial;
        st.settle = 2;
    }
    int clicked = -1, close = -1, closeOthers = -1, saveTab = -1;
    bool newTab = false;

    // A strip in the chrome colour, the tabs on it.
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFontSize() + std::round(8.0f * ui) + std::round(6.0f * ui);
        ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + ImGui::GetContentRegionAvail().x, at.y + h),
                                                  theme::u32(theme::palette().tintedChrome));
    }
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + std::round(4.0f * ui), ImGui::GetCursorPosY() + std::round(4.0f * ui)));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::round(10.0f * ui), std::round(4.0f * ui)));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(std::round(6.0f * ui), std::round(4.0f * ui)));
    // The open scene's tab stands out whether or not the viewport has focus (accent line on top).
    const ImVec4 selectedBg = ImGui::GetStyleColorVec4(ImGuiCol_TabSelected);
    ImGui::PushStyleColor(ImGuiCol_TabDimmedSelected, selectedBg);
    ImGui::PushStyleColor(ImGuiCol_TabDimmedSelectedOverline, theme::palette().accent);
    ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, theme::palette().accent);
    char barId[48];
    std::snprintf(barId, sizeof(barId), "##scenetabs%llu", static_cast<unsigned long long>(ed.m_tabBarGeneration));
    const ImGuiTabBarFlags barFlags = ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll |
                                      ImGuiTabBarFlags_TabListPopupButton | ImGuiTabBarFlags_NoCloseWithMiddleMouseButton;
    if (ImGui::BeginTabBar(barId, barFlags)) {
        std::vector<std::pair<ImGuiID, u64>> ids;
        for (size_t i = 0; i < tabs.size(); ++i) {
            const Editor::SceneTabInfo& t = tabs[i];
            const std::string label = (theme::fonts().icons ? std::string(ICON_FA_MOUNTAIN_SUN "  ") : std::string()) + t.title + "###tab" +
                                      std::to_string(t.id);
            const ImGuiID id = ImGui::GetID(label.c_str());
            ids.push_back({id, t.id});
            ImGuiTabItemFlags flags = t.dirty ? ImGuiTabItemFlags_UnsavedDocument : 0;
            if (force && t.active) flags |= ImGuiTabItemFlags_SetSelected;
            bool open = true;
            const bool selected = ImGui::BeginTabItem(label.c_str(), &open, flags);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                ImGui::SetTooltip("%s%s", t.path.empty() ? "Untitled scene (not saved yet)" : t.path.c_str(), t.dirty ? "\nUnsaved changes" : "");
            if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Middle)) close = static_cast<int>(i);
            if (ImGui::BeginPopupContextItem("tab_ctx")) {
                if (ImGui::MenuItemEx("Save", theme::fonts().icons ? ICON_FA_FLOPPY_DISK : nullptr, t.active ? "Ctrl+S" : nullptr, false,
                                      !ed.playing()))
                    saveTab = static_cast<int>(i);
                ImGui::Separator();
                if (ImGui::MenuItemEx("Close", theme::fonts().icons ? ICON_FA_XMARK : nullptr, t.active ? "Ctrl+W" : nullptr, false,
                                      !ed.playing()))
                    close = static_cast<int>(i);
                if (ImGui::MenuItem("Close Other Tabs", nullptr, false, !ed.playing() && tabs.size() > 1)) closeOthers = static_cast<int>(i);
                ImGui::Separator();
                if (ImGui::MenuItemEx("Copy Path", theme::fonts().icons ? ICON_FA_COPY : nullptr, nullptr, false, !t.path.empty()))
                    SDL_SetClipboardText(t.path.c_str());
                if (ImGui::MenuItemEx("Show in Assets", theme::fonts().icons ? ICON_FA_FOLDER_OPEN : nullptr, nullptr, false, !t.path.empty()))
                    ed.revealAsset(t.path);
                ImGui::EndPopup();
            }
            if (selected) {
                if (id != st.lastSelected) {
                    if (st.settle <= 0 && !t.active) clicked = static_cast<int>(i);
                    st.lastSelected = id;
                }
                ImGui::EndTabItem();
            }
            if (!open) close = static_cast<int>(i);
        }
        if (ImGui::TabItemButton(theme::fonts().icons ? ICON_FA_PLUS : "+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip))
            newTab = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("New scene (Ctrl+N)");

        // A tab dragged to a new place: the tabs follow the bar's order.
        if (ImGuiTabBar* bar = ImGui::GetCurrentTabBar()) {
            std::vector<u64> order;
            for (const ImGuiTabItem& item : bar->Tabs)
                for (const auto& [imguiId, tabId] : ids)
                    if (item.ID == imguiId) order.push_back(tabId);
            std::vector<u64> current;
            for (const Editor::SceneTabInfo& t : tabs) current.push_back(t.id);
            if (order.size() == current.size() && order != current && !force) {
                const u64 activeId = tabs[static_cast<size_t>(ed.m_activeTab)].id;
                std::vector<Editor::SceneTab> sorted;
                for (u64 tabId : order)
                    for (Editor::SceneTab& t : ed.m_tabs)
                        if (t.id == tabId) sorted.push_back(std::move(t));
                ed.m_tabs = std::move(sorted);
                for (int i = 0; i < ed.tabCount(); ++i)
                    if (ed.m_tabs[static_cast<size_t>(i)].id == activeId) ed.m_activeTab = i;
                ed.saveOpenTabsToPrefs();
            }
        }
        ImGui::EndTabBar();
    }
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    if (st.settle > 0) --st.settle;

    // Act after the bar is drawn (these change the tab list).
    if (newTab) ed.newSceneTab();
    else if (clicked >= 0) ed.switchTab(clicked);
    else if (saveTab >= 0) {
        if (ed.switchTab(saveTab)) ed.saveScene();
    } else if (close >= 0) ed.closeTab(close);
    else if (closeOthers >= 0) {
        const u64 keep = tabs[static_cast<size_t>(closeOthers)].id;
        for (int i = ed.tabCount() - 1; i >= 0; --i) {
            const std::vector<Editor::SceneTabInfo> now = ed.sceneTabs();
            if (now[static_cast<size_t>(i)].id != keep && !ed.closeTab(i)) break; // stops at the first that asks to save
        }
    }
}

} // namespace sd::editor
