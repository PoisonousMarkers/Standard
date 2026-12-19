// Editor chrome: dockspace, menu bar, toolbar, status bar, the command registry and
// palette, the Preferences and Keyboard Shortcuts windows, notifications and autosave.
#include "Editor.h"
#include "AudioTools.h"
#include "NavigationTools.h"
#include "SnapTools.h"
#include "FluidTools.h"
#include "TerrainTools.h"
#include "BuildDialog.h"
#include "LightingTools.h"
#include "ParticleWidgets.h"
#include "Theme.h"
#include "UiEditor.h"
#include "TimelinePanel.h"
#include "rhi/GpuDevice.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder, MenuItemEx
#include <imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

struct PanelInfo {
    const char* window;
    const char* name;
    const char* icon;
    bool PanelVisibility::* flag;
};

const PanelInfo kPanels[] = {
    {kHierarchyWindow, "Hierarchy", ICON_FA_LIST, &PanelVisibility::hierarchy},
    {kInspectorWindow, "Inspector", ICON_FA_CIRCLE_INFO, &PanelVisibility::inspector},
    {kSceneWindow, "Scene", ICON_FA_MOUNTAIN_SUN, &PanelVisibility::scene},
    {kAssetsWindow, "Assets", ICON_FA_FOLDER_OPEN, &PanelVisibility::assets},
    {kConsoleWindow, "Console", ICON_FA_TERMINAL, &PanelVisibility::console},
    {kStatsWindow, "Stats", ICON_FA_CHART_LINE, &PanelVisibility::stats},
    {kRenderWindow, "Render", ICON_FA_SLIDERS, &PanelVisibility::render},
    {kGameDataWindow, "Game Data", ICON_FA_DATABASE, &PanelVisibility::gameData},
    {kFlagsWindow, "Flags", ICON_FA_FLAG, &PanelVisibility::flags},
    {kHistoryWindow, "History", ICON_FA_CLOCK_ROTATE_LEFT, &PanelVisibility::history},
    {kAudioMixerWindow, "Audio Mixer", ICON_FA_SLIDERS, &PanelVisibility::audioMixer},
    {kNavigationWindow, "Navigation", ICON_FA_ROUTE, &PanelVisibility::navigation},
    {kProfilerWindow, "Profiler", ICON_FA_STOPWATCH, &PanelVisibility::profiler},
    {kUiEditorWindow, "UI Editor", ICON_FA_OBJECT_GROUP, &PanelVisibility::uiEditor},
    {kTimelineWindow, "Timeline", ICON_FA_FILM, &PanelVisibility::timeline},
    {kLightingWindow, "Lighting", ICON_FA_LIGHTBULB, &PanelVisibility::lighting},
};

std::string lowerCopy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isSceneFile(const std::string& name) {
    std::string n = lowerCopy(name);
    auto ends = [&](const char* suffix) {
        size_t l = std::strlen(suffix);
        return n.size() >= l && n.compare(n.size() - l, l, suffix) == 0;
    };
    return ends(".scene.json") || ends(".scene");
}

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

// --- Key caps ("Ctrl+Shift+P", "F5 / Alt+P") ------------------------------------------

struct Caps {
    std::vector<std::pair<std::string, bool>> parts; // text, isKey (false: separator)
};

Caps splitShortcut(const std::string& shortcut) {
    Caps caps;
    size_t start = 0;
    auto addCombo = [&](const std::string& combo) {
        size_t s = 0;
        while (s <= combo.size()) {
            size_t plus = combo.find('+', s);
            // "Ctrl++" style is not used; a lone "+" key would be ambiguous anyway.
            std::string key = combo.substr(s, plus == std::string::npos ? std::string::npos : plus - s);
            while (!key.empty() && key.front() == ' ') key.erase(key.begin());
            while (!key.empty() && key.back() == ' ') key.pop_back();
            if (!key.empty()) caps.parts.push_back({key, true});
            if (plus == std::string::npos) break;
            s = plus + 1;
        }
    };
    while (start <= shortcut.size()) {
        size_t slash = shortcut.find(" / ", start);
        addCombo(shortcut.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
        if (slash == std::string::npos) break;
        caps.parts.push_back({"/", false});
        start = slash + 3;
    }
    return caps;
}

constexpr float kCapScale = 0.84f;

float capsWidth(const std::string& shortcut) {
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize() * kCapScale;
    const float pad = 5.0f * uiScale(), gap = 3.0f * uiScale();
    float w = 0.0f;
    for (const auto& [text, key] : splitShortcut(shortcut).parts) {
        w += font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x + (key ? pad * 2.0f : 0.0f) + gap;
    }
    return std::max(0.0f, w - gap);
}

// Draws key caps with their left edge at x, centred on cy.
void drawCaps(ImDrawList* dl, float x, float cy, const std::string& shortcut, float alpha = 1.0f) {
    const theme::Palette& p = theme::palette();
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize() * kCapScale;
    const float pad = 5.0f * uiScale(), gap = 3.0f * uiScale();
    const float h = size + 5.0f * uiScale();
    for (const auto& [text, key] : splitShortcut(shortcut).parts) {
        ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
        if (key) {
            ImVec2 a(x, cy - h * 0.5f), b(x + ts.x + pad * 2.0f, cy + h * 0.5f);
            const bool light = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).x > 0.5f;
            dl->AddRectFilled(a, b, theme::u32(ImGui::GetStyleColorVec4(light ? ImGuiCol_WindowBg : ImGuiCol_FrameBgHovered), alpha),
                              3.0f * uiScale());
            dl->AddRect(a, b, theme::u32(ImGui::GetStyleColorVec4(light ? ImGuiCol_Border : ImGuiCol_FrameBgActive), alpha), 3.0f * uiScale());
            dl->AddText(font, size, ImVec2(x + pad, cy - ts.y * 0.5f), theme::u32(theme::mix(p.textDim, p.text, 0.5f), alpha), text.c_str());
            x = b.x + gap;
        } else {
            dl->AddText(font, size, ImVec2(x, cy - ts.y * 0.5f), theme::u32(p.textFaint, alpha), text.c_str());
            x += ts.x + gap;
        }
    }
}

// --- Toolbar widgets ------------------------------------------------------------------

void itemTooltip(const char* text, const char* shortcut) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) return;
    if (!ImGui::BeginTooltip()) return;
    ImGui::TextUnformatted(text);
    if (shortcut && *shortcut) {
        ImGui::SameLine(0, 12.0f * uiScale());
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float w = capsWidth(shortcut);
        ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeight()));
        drawCaps(ImGui::GetWindowDrawList(), pos.x, pos.y + ImGui::GetTextLineHeight() * 0.5f, shortcut);
    }
    ImGui::EndTooltip();
}

// A flat icon button: transparent until hovered, tinted while `active`.
bool toolButton(const char* id, const char* icon, const ImVec2& size, bool active, const char* tip, const char* shortcut,
                const ImVec4* activeColor = nullptr, const ImVec4* iconColor = nullptr) {
    const theme::Palette& p = theme::palette();
    const ImVec4 on = activeColor ? *activeColor : p.accent;
    ImGui::PushID(id);
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(on.x, on.y, on.z, 0.28f) : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(on.x, on.y, on.z, 0.38f) : ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, active ? ImVec4(on.x, on.y, on.z, 0.5f) : ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    ImVec4 text = iconColor ? *iconColor : active ? theme::mix(on, ImVec4(1, 1, 1, 1), 0.35f) : p.text;
    if (active && !activeColor && ImGui::GetStyle().Colors[ImGuiCol_WindowBg].x > 0.5f) text = on; // light theme
    ImGui::PushStyleColor(ImGuiCol_Text, text);
    bool clicked = ImGui::Button(icon, size);
    ImGui::PopStyleColor(4);
    itemTooltip(tip, shortcut);
    ImGui::PopID();
    return clicked;
}

void toolSeparator(float height) {
    ImGui::SameLine(0, 7.0f * uiScale());
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, pos.y + height * 0.2f), ImVec2(pos.x, pos.y + height * 0.8f),
                                        ImGui::GetColorU32(ImGuiCol_Separator), 1.0f);
    ImGui::Dummy(ImVec2(1, height));
    ImGui::SameLine(0, 7.0f * uiScale());
}

// Label with the matched characters drawn in the accent colour.
void drawHighlighted(ImDrawList* dl, ImVec2 pos, const std::string& text, const std::vector<int>& matched, ImU32 color, ImU32 hi) {
    if (matched.empty()) {
        dl->AddText(pos, color, text.c_str());
        return;
    }
    size_t i = 0, m = 0;
    while (i < text.size()) {
        const bool on = m < matched.size() && static_cast<size_t>(matched[m]) == i;
        size_t j = i + 1;
        if (on) {
            ++m;
            while (j < text.size() && m < matched.size() && static_cast<size_t>(matched[m]) == j) { ++j; ++m; }
        } else {
            while (j < text.size() && !(m < matched.size() && static_cast<size_t>(matched[m]) == j)) ++j;
        }
        const char* a = text.c_str() + i;
        const char* b = text.c_str() + j;
        dl->AddText(pos, on ? hi : color, a, b);
        pos.x += ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, a, b).x; // unrounded: no gaps between runs
        i = j;
    }
}

} // namespace

const char* panelWindow(const std::string& name) {
    if (name == "Viewport") return kViewportWindow;
    if (name == "Project Settings") return kProjectWindow;
    if (name == "Build") return kBuildWindow;
    for (const PanelInfo& p : kPanels)
        if (name == p.name) return p.window;
    return name.c_str();
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void Editor::registerCommands() {
    CommandRegistry& r = m_commands;
    auto editing = [](Editor& ed) { return !ed.playing(); };
    auto hasSelection = [](Editor& ed) { return ed.isSelectedValid(); };

    // File
    r.add({.id = "file.new", .label = "New Scene", .category = "File", .icon = ICON_FA_FILE_CIRCLE_PLUS, .shortcut = "Ctrl+N",
           .chord = ImGuiMod_Ctrl | ImGuiKey_N, .run = [](Editor& ed) { ed.newScene(); }});
    r.add({.id = "file.open", .label = "Open Scene...", .category = "File", .icon = ICON_FA_FOLDER_OPEN, .shortcut = "Ctrl+O",
           .chord = ImGuiMod_Ctrl | ImGuiKey_O, .run = [](Editor& ed) { ed.openCommandPalette(PaletteMode::Scenes); }});
    r.add({.id = "file.save", .label = "Save Scene", .category = "File", .icon = ICON_FA_FLOPPY_DISK, .shortcut = "Ctrl+S",
           .chord = ImGuiMod_Ctrl | ImGuiKey_S, .run = [](Editor& ed) {
               if (uiEditorHasFocus()) saveUiDocument(ed); // the UI Editor has the keyboard: its document
               else if (timelineHasFocus()) saveTimeline(ed); // the Timeline: its file
               else ed.saveScene();
           }});
    r.add({.id = "file.saveAs", .label = "Save Scene As...", .category = "File", .icon = ICON_FA_FILE_EXPORT,
           .shortcut = "Ctrl+Shift+S", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S,
           .run = [](Editor& ed) { ed.requestSaveAs(); }});
    // Scene tabs (SceneTabs.cpp)
    r.add({.id = "file.closeScene", .label = "Close Scene", .category = "File", .icon = ICON_FA_XMARK, .shortcut = "Ctrl+W",
           .chord = ImGuiMod_Ctrl | ImGuiKey_W, .run = [](Editor& ed) { ed.closeTab(ed.activeTab()); }, .enabled = editing});
    r.add({.id = "file.reopenClosed", .label = "Reopen Closed Scene", .category = "File", .icon = ICON_FA_ROTATE_LEFT,
           .shortcut = "Ctrl+Shift+T", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_T, .run = [](Editor& ed) { ed.reopenClosedTab(); },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.canReopenClosedTab(); }});
    r.add({.id = "scene.nextTab", .label = "Next Scene Tab", .category = "Scene", .icon = ICON_FA_ARROW_RIGHT, .shortcut = "Ctrl+PgDn",
           .chord = ImGuiMod_Ctrl | ImGuiKey_PageDown,
           .run = [](Editor& ed) { ed.switchTab((ed.activeTab() + 1) % ed.tabCount()); },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.tabCount() > 1; }});
    r.add({.id = "scene.prevTab", .label = "Previous Scene Tab", .category = "Scene", .icon = ICON_FA_ARROW_LEFT, .shortcut = "Ctrl+PgUp",
           .chord = ImGuiMod_Ctrl | ImGuiKey_PageUp,
           .run = [](Editor& ed) { ed.switchTab((ed.activeTab() + ed.tabCount() - 1) % ed.tabCount()); },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.tabCount() > 1; }});
    r.add({.id = "file.autosave", .label = "Write Autosave Backup Now", .category = "File", .icon = ICON_FA_CLOCK_ROTATE_LEFT,
           .run = [](Editor& ed) { ed.writeAutosave(); }, .enabled = editing});
    r.add({.id = "file.exit", .label = "Exit", .category = "File", .icon = ICON_FA_RIGHT_FROM_BRACKET,
           .run = [](Editor& ed) { ed.requestExit(); }});

    // Edit
    r.add({.id = "edit.undo", .label = "Undo", .category = "Edit", .icon = ICON_FA_ROTATE_LEFT, .shortcut = "Ctrl+Z",
           .chord = ImGuiMod_Ctrl | ImGuiKey_Z, .repeat = true,
           .run = [](Editor& ed) {
               if (uiEditorHasFocus()) uiUndo(ed); // UI Editor: its document's own history
               else if (timelineHasFocus()) timelineUndo(ed); // Timeline: its file's own history
               else ed.undo();
           },
           .enabled = [](Editor& ed) {
               return uiEditorHasFocus() ? uiCanUndo() : timelineHasFocus() ? timelineCanUndo() : ed.canUndo() && !ed.playing();
           }});
    r.add({.id = "edit.redo", .label = "Redo", .category = "Edit", .icon = ICON_FA_ROTATE_RIGHT, .shortcut = "Ctrl+Y",
           .chord = ImGuiMod_Ctrl | ImGuiKey_Y, .chord2 = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, .repeat = true,
           .run = [](Editor& ed) {
               if (uiEditorHasFocus()) uiRedo(ed);
               else if (timelineHasFocus()) timelineRedo(ed);
               else ed.redo();
           },
           .enabled = [](Editor& ed) {
               return uiEditorHasFocus() ? uiCanRedo() : timelineHasFocus() ? timelineCanRedo() : ed.canRedo() && !ed.playing();
           }});
    // Selection commands act on everything selected (Selection.cpp). Del, F, Ctrl+A and Esc
    // have no chord here: the viewport and the hierarchy handle those keys while they are
    // hovered / focused (so Esc still closes popups and Ctrl+A in the hierarchy can take
    // the search filter into account); the shortcut text is for menus and the palette.
    r.add({.id = "edit.copy", .label = "Copy", .category = "Edit", .icon = ICON_FA_COPY, .shortcut = "Ctrl+C",
           .chord = ImGuiMod_Ctrl | ImGuiKey_C,
           .run = [](Editor& ed) {
               if (uiEditorHasFocus()) uiCopySelection();
               else ed.copySelection();
           },
           .enabled = [](Editor& ed) { return uiEditorHasFocus() ? !uiSelection().empty() : ed.isSelectedValid() && !consoleHasFocus(); }});
    r.add({.id = "edit.paste", .label = "Paste", .category = "Edit", .icon = ICON_FA_PASTE, .shortcut = "Ctrl+V",
           .chord = ImGuiMod_Ctrl | ImGuiKey_V, .run = [](Editor& ed) {
               if (uiEditorHasFocus()) uiPaste(ed);
               else ed.paste();
           }});
    r.add({.id = "edit.duplicate", .label = "Duplicate", .category = "Edit", .icon = ICON_FA_CLONE, .shortcut = "Ctrl+D",
           .chord = ImGuiMod_Ctrl | ImGuiKey_D,
           .run = [](Editor& ed) {
               if (uiEditorHasFocus()) uiDuplicateSelection(ed);
               else if (timelineHasFocus()) timelineDuplicateSelection(ed);
               else ed.duplicateSelection();
           },
           .enabled = [](Editor& ed) { return uiEditorHasFocus() ? !uiSelection().empty() : timelineHasFocus() || ed.isSelectedValid(); }});
    r.add({.id = "edit.delete", .label = "Delete", .category = "Edit", .icon = ICON_FA_TRASH_CAN, .shortcut = "Del",
           .run = [](Editor& ed) {
               if (uiEditorHasFocus()) uiDeleteSelection(ed);
               else if (timelineHasFocus()) timelineDeleteSelection(ed);
               else ed.deleteSelection();
           },
           .enabled = [](Editor& ed) { return uiEditorHasFocus() ? !uiSelection().empty() : ed.isSelectedValid(); }});
    r.add({.id = "edit.group", .label = "Group", .category = "Edit", .icon = ICON_FA_OBJECT_GROUP, .shortcut = "Ctrl+G",
           .chord = ImGuiMod_Ctrl | ImGuiKey_G, .run = [](Editor& ed) { ed.groupSelection(); }, .enabled = hasSelection});
    r.add({.id = "edit.focus", .label = "Frame Selected", .category = "Edit", .icon = ICON_FA_LOCATION_CROSSHAIRS,
           .shortcut = "F", .run = [](Editor& ed) { ed.focusSelection(); }, .enabled = hasSelection});
    r.add({.id = "edit.selectAll", .label = "Select All", .category = "Edit", .icon = ICON_FA_SQUARE_CHECK,
           .shortcut = "Ctrl+A", .run = [](Editor& ed) { ed.selectAll(); }});
    r.add({.id = "edit.selectChildren", .label = "Select Children", .category = "Edit", .icon = ICON_FA_LAYER_GROUP,
           .run = [](Editor& ed) { ed.selectChildren(); }, .enabled = hasSelection});
    r.add({.id = "edit.deselectAll", .label = "Deselect All", .category = "Edit", .icon = ICON_FA_XMARK, .shortcut = "Esc",
           .run = [](Editor& ed) { ed.clearSelection(); }, .enabled = [](Editor& ed) { return !ed.selection().empty(); }});
    r.add({.id = "edit.preferences", .label = "Preferences...", .category = "Edit", .icon = ICON_FA_GEAR, .shortcut = "Ctrl+,",
           .chord = ImGuiMod_Ctrl | ImGuiKey_Comma, .run = [](Editor& ed) { ed.showPreferences(true); }});

    // Entity presets
    struct Preset {
        const char* id;
        const char* label;
        const char* icon;
    };
    const Preset presets[] = {{"empty", "Empty Entity", ICON_FA_CIRCLE_DOT}, {"cube", "Cube", ICON_FA_CUBE},
                              {"sphere", "Sphere", ICON_FA_CIRCLE}, {"plane", "Plane", ICON_FA_SQUARE},
                              {"light", "Point Light", ICON_FA_LIGHTBULB}, {"spotLight", "Spot Light", ICON_FA_LIGHTBULB},
                              {"reflectionProbe", "Reflection Probe", ICON_FA_CIRCLE_HALF_STROKE},
                              {"lightProbeVolume", "Light Probe Volume", ICON_FA_BRAILLE}};
    for (const Preset& p : presets) {
        std::string preset = p.id;
        r.add({.id = "entity.create." + preset, .label = std::string("Create ") + p.label, .category = "Entity", .icon = p.icon,
               .run = [preset](Editor& ed) { ed.createEntity(preset); }});
    }
    r.add({.id = "entity.create.child", .label = "Create Empty Child", .category = "Entity", .icon = ICON_FA_SITEMAP,
           .run = [](Editor& ed) { ed.createEntity("empty", ed.selected()); }, .enabled = hasSelection});

    // Prefabs (Prefabs.cpp)
    auto onInstance = [](Editor& ed) { return !ed.playing() && ed.isSelectedValid() && ed.prefabInstanceRoot(ed.selected()) != kNullEntity; };
    r.add({.id = "prefab.create", .label = "Create Prefab from Selection", .category = "Prefab", .icon = ICON_FA_CUBES,
           .run = [](Editor& ed) {
               const std::string rel = ed.createPrefab(ed.selected());
               if (!rel.empty()) ed.revealAsset(rel);
           },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.isSelectedValid(); }});
    r.add({.id = "prefab.place", .label = "Place Prefab or Model...", .category = "Prefab", .icon = ICON_FA_CUBE,
           .shortcut = "Ctrl+Shift+A", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_A,
           .run = [](Editor& ed) { ed.openCommandPalette(PaletteMode::Place); }, .enabled = editing});
    r.add({.id = "prefab.apply", .label = "Apply Instance to Prefab", .category = "Prefab", .icon = ICON_FA_FILE_EXPORT,
           .run = [](Editor& ed) { ed.applyPrefab(ed.prefabInstanceRoot(ed.selected())); }, .enabled = onInstance});
    r.add({.id = "prefab.revert", .label = "Revert Instance to Prefab", .category = "Prefab", .icon = ICON_FA_ROTATE_LEFT,
           .run = [](Editor& ed) { ed.revertPrefab(ed.prefabInstanceRoot(ed.selected())); }, .enabled = onInstance});
    r.add({.id = "prefab.unpack", .label = "Unpack Prefab Instance", .category = "Prefab", .icon = ICON_FA_LINK_SLASH,
           .run = [](Editor& ed) { ed.unpackPrefab(ed.prefabInstanceRoot(ed.selected())); }, .enabled = onInstance});
    r.add({.id = "prefab.select", .label = "Select Prefab Asset", .category = "Prefab", .icon = ICON_FA_MAGNIFYING_GLASS,
           .run = [](Editor& ed) {
               const Entity root = ed.prefabInstanceRoot(ed.selected());
               if (root != kNullEntity) ed.revealAsset(ed.world().get<PrefabInstance>(root).source);
           },
           .enabled = [](Editor& ed) { return ed.isSelectedValid() && ed.prefabInstanceRoot(ed.selected()) != kNullEntity; }});

    // Play
    r.add({.id = "play.toggle", .label = "Play / Stop", .category = "Play", .icon = ICON_FA_PLAY, .shortcut = "F5 / Alt+P",
           .chord = ImGuiKey_F5, .chord2 = ImGuiMod_Alt | ImGuiKey_P, .whileGameHasKeys = true,
           .run = [](Editor& ed) { ed.playing() ? ed.stop() : ed.play(); }});
    r.add({.id = "play.stop", .label = "Stop", .category = "Play", .icon = ICON_FA_STOP, .shortcut = "Shift+F5",
           .chord = ImGuiMod_Shift | ImGuiKey_F5, .whileGameHasKeys = true, .run = [](Editor& ed) { ed.stop(); },
           .enabled = [](Editor& ed) { return ed.playing(); }});
    r.add({.id = "play.pause", .label = "Pause / Resume", .category = "Play", .icon = ICON_FA_PAUSE, .shortcut = "F6",
           .chord = ImGuiKey_F6, .whileGameHasKeys = true, .run = [](Editor& ed) { ed.pause(ed.mode() != Mode::Paused); },
           .enabled = [](Editor& ed) { return ed.playing(); }, .checked = [](Editor& ed) { return ed.mode() == Mode::Paused; }});
    r.add({.id = "play.fromHere", .label = "Play from Here", .category = "Play", .icon = ICON_FA_STREET_VIEW, .shortcut = "Ctrl+F5",
           .chord = ImGuiMod_Ctrl | ImGuiKey_F5, .run = [](Editor& ed) { ed.playFromHere(); }, .enabled = editing});
    r.add({.id = "play.keepChanges", .label = "Keep Changes of Selection on Stop", .category = "Play", .icon = ICON_FA_THUMBTACK,
           .run = [](Editor& ed) {
               bool all = !ed.selection().empty();
               for (Entity e : ed.selection()) all = all && ed.keepsChanges(e);
               ed.keepChanges(ed.selection(), !all);
           },
           .enabled = [](Editor& ed) { return ed.playing() && !ed.selection().empty(); },
           .checked = [](Editor& ed) {
               bool all = !ed.selection().empty();
               for (Entity e : ed.selection()) all = all && ed.keepsChanges(e);
               return all;
           }});
    r.add({.id = "play.slower", .label = "Game Speed: Slower", .category = "Play", .icon = ICON_FA_BACKWARD, .shortcut = "Alt+,",
           .chord = ImGuiMod_Alt | ImGuiKey_Comma, .whileGameHasKeys = true, .run = [](Editor& ed) { ed.setTimeScale(ed.timeScale() * 0.5f); }});
    r.add({.id = "play.faster", .label = "Game Speed: Faster", .category = "Play", .icon = ICON_FA_FORWARD, .shortcut = "Alt+.",
           .chord = ImGuiMod_Alt | ImGuiKey_Period, .whileGameHasKeys = true, .run = [](Editor& ed) { ed.setTimeScale(ed.timeScale() * 2.0f); }});
    r.add({.id = "play.normalSpeed", .label = "Game Speed: Normal", .category = "Play", .icon = ICON_FA_GAUGE, .shortcut = "Alt+/",
           .chord = ImGuiMod_Alt | ImGuiKey_Slash, .whileGameHasKeys = true, .run = [](Editor& ed) { ed.setTimeScale(1.0f); },
           .checked = [](Editor& ed) { return ed.timeScale() == 1.0f; }});
    r.add({.id = "play.step", .label = "Step One Frame", .category = "Play", .icon = ICON_FA_FORWARD_STEP, .shortcut = "F7",
           .chord = ImGuiKey_F7, .whileGameHasKeys = true, .run = [](Editor& ed) { ed.step(); },
           .enabled = [](Editor& ed) { return ed.playing(); }});

    // Gizmo (W/E/R are handled by the viewport while it is hovered or focused)
    const char* ops[3][3] = {{"Move Tool", ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, "W"},
                             {"Rotate Tool", ICON_FA_ROTATE, "E"},
                             {"Scale Tool", ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER, "R"}};
    const char* opIds[3] = {"gizmo.move", "gizmo.rotate", "gizmo.scale"};
    for (int i = 0; i < 3; ++i) {
        r.add({.id = opIds[i], .label = ops[i][0], .category = "Tools", .icon = ops[i][1], .shortcut = ops[i][2],
               .run = [i](Editor& ed) { ed.viewport().gizmoOperation = i; },
               .checked = [i](Editor& ed) { return ed.viewport().gizmoOperation == i; }});
    }
    r.add({.id = "gizmo.space", .label = "Toggle World / Local Space", .category = "Tools", .icon = ICON_FA_GLOBE,
           .run = [](Editor& ed) { ed.viewport().gizmoLocal = !ed.viewport().gizmoLocal; },
           .checked = [](Editor& ed) { return ed.viewport().gizmoLocal; }});
    r.add({.id = "gizmo.surfaceSnap", .label = "Toggle Snap to Surface", .category = "Tools", .icon = ICON_FA_MAGNET,
           .shortcut = "Ctrl+Shift+drag", .run = [](Editor& ed) { ed.viewport().surfaceSnap = !ed.viewport().surfaceSnap; },
           .checked = [](Editor& ed) { return ed.viewport().surfaceSnap; }});
    r.add({.id = "edit.dropToFloor", .label = "Drop to Floor", .category = "Edit", .icon = ICON_FA_ARROWS_DOWN_TO_LINE,
           .shortcut = "End", .chord = ImGuiKey_End, .run = [](Editor& ed) { ed.dropSelectionToFloor(); },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.isSelectedValid(); }});
    r.add({.id = "gizmo.snap", .label = "Toggle Snapping", .category = "Tools", .icon = ICON_FA_MAGNET,
           .run = [](Editor& ed) { ed.viewport().snap = !ed.viewport().snap; },
           .checked = [](Editor& ed) { return ed.viewport().snap; }});
    r.add({.id = "gizmo.snapPerAxis", .label = "Toggle Per-Axis Move Snapping", .category = "Tools", .icon = ICON_FA_MAGNET,
           .run = [](Editor& ed) { ed.viewport().snapPerAxis = !ed.viewport().snapPerAxis; },
           .checked = [](Editor& ed) { return ed.viewport().snapPerAxis; }});
    r.add({.id = "edit.snapToGrid", .label = "Snap Selection to Grid", .category = "Edit", .icon = ICON_FA_TABLE_CELLS,
           .shortcut = "Ctrl+Shift+G", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_G,
           .run = [](Editor& ed) { snapSelectionToGrid(ed); },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.isSelectedValid(); }});

    registerTerrainCommands(r); // TerrainTools.cpp
    registerFluidCommands(r);   // FluidTools.cpp

    // Audio and navigation (AudioTools.cpp, NavigationTools.cpp)
    r.add({.id = "window.audioMixer", .label = "Show Audio Mixer", .category = "Window", .icon = ICON_FA_SLIDERS, .shortcut = "Ctrl+Shift+M",
           .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_M, .run = [](Editor&) {
               panels().audioMixer = true;
               ImGui::SetWindowFocus(kAudioMixerWindow);
           },
           .checked = [](Editor&) { return panels().audioMixer; }});
    r.add({.id = "audio.stopPreview", .label = "Stop Sound Preview", .category = "Audio", .icon = ICON_FA_STOP,
           .run = [](Editor& ed) { stopSoundPreview(ed); }, .enabled = [](Editor& ed) { return soundPreviewPlaying(ed); }});
    r.add({.id = "audio.saveMixer", .label = "Save Mixer Volumes to Project", .category = "Audio", .icon = ICON_FA_FLOPPY_DISK,
           .run = [](Editor& ed) {
               saveMixerToProject(ed);
               ed.notify("Bus volumes saved to the project settings", NotifyKind::Success);
           }});
    r.add({.id = "view.audioGizmos", .label = "Toggle Audio Gizmos", .category = "View", .icon = ICON_FA_VOLUME_HIGH,
           .run = [](Editor& ed) { ed.viewport().showAudio = !ed.viewport().showAudio; },
           .checked = [](Editor& ed) { return ed.viewport().showAudio; }});
    r.add({.id = "window.navigation", .label = "Show Navigation", .category = "Window", .icon = ICON_FA_ROUTE, .shortcut = "Ctrl+Shift+N",
           .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_N, .run = [](Editor&) {
               panels().navigation = true;
               ImGui::SetWindowFocus(kNavigationWindow);
           },
           .checked = [](Editor&) { return panels().navigation; }});
    r.add({.id = "nav.bake", .label = "Bake Navmesh", .category = "Navigation", .icon = ICON_FA_HAMMER,
           .run = [](Editor& ed) { startNavBake(ed); }, .enabled = [](Editor& ed) { return !ed.playing() && !navBaking(ed); }});
    r.add({.id = "nav.cancel", .label = "Cancel Navmesh Bake", .category = "Navigation", .icon = ICON_FA_STOP,
           .run = [](Editor& ed) { cancelNavBake(ed); }, .enabled = [](Editor& ed) { return navBaking(ed); }});
    r.add({.id = "nav.clear", .label = "Clear Navmesh", .category = "Navigation", .icon = ICON_FA_TRASH_CAN,
           .run = [](Editor& ed) { clearNavMesh(ed); }, .enabled = [](Editor& ed) { return !ed.playing(); }});
    r.add({.id = "nav.testPath", .label = "Navmesh Test Path Tool", .category = "Navigation", .icon = ICON_FA_ROUTE,
           .run = [](Editor& ed) { ed.viewport().navPathTool = !ed.viewport().navPathTool; },
           .enabled = [](Editor& ed) { return !ed.playing() && editorNavigation(ed).hasNavMesh(); },
           .checked = [](Editor& ed) { return ed.viewport().navPathTool; }});
    r.add({.id = "view.navmesh", .label = "Toggle Navmesh in Viewport", .category = "View", .icon = ICON_FA_DRAW_POLYGON,
           .run = [](Editor& ed) { ed.viewport().showNavMesh = !ed.viewport().showNavMesh; },
           .checked = [](Editor& ed) { return ed.viewport().showNavMesh; }});

    // Lighting (LightingTools.cpp)
    r.add({.id = "window.lighting", .label = "Show Lighting", .category = "Window", .icon = ICON_FA_LIGHTBULB, .shortcut = "Ctrl+Shift+L",
           .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_L, .run = [](Editor&) {
               panels().lighting = true;
               ImGui::SetWindowFocus(kLightingWindow);
           },
           .checked = [](Editor&) { return panels().lighting; }});
    r.add({.id = "lighting.bake", .label = "Bake Lighting", .category = "Lighting", .icon = ICON_FA_HAMMER,
           .run = [](Editor& ed) {
               if (!startLightingBake(ed)) ed.notify("Nothing to bake: add a Reflection Probe or a Light Probe Volume", NotifyKind::Warning);
           },
           .enabled = [](Editor& ed) { return !ed.playing() && !lightingBaking(); }});
    r.add({.id = "lighting.bakeSelected", .label = "Bake Selected Probes", .category = "Lighting", .icon = ICON_FA_HAMMER,
           .run = [](Editor& ed) { startLightingBakeSelected(ed); },
           .enabled = [](Editor& ed) { return !ed.playing() && !lightingBaking() && lightingSelectionBakeable(ed); }});
    r.add({.id = "lighting.cancel", .label = "Cancel Lighting Bake", .category = "Lighting", .icon = ICON_FA_STOP,
           .run = [](Editor& ed) { cancelLightingBake(ed); }, .enabled = [](Editor&) { return lightingBaking(); }});
    r.add({.id = "lighting.clear", .label = "Clear Baked Lighting", .category = "Lighting", .icon = ICON_FA_TRASH_CAN,
           .run = [](Editor& ed) { clearBakedLighting(ed); },
           .enabled = [](Editor& ed) { return !ed.playing() && !lightingBaking() && editorBakedLighting(ed) != nullptr; }});
    r.add({.id = "lighting.solo", .label = "Solo Selected Light", .category = "Lighting", .icon = ICON_FA_LIGHTBULB,
           .run = [](Editor& ed) { soloLight(ed, ed.selected()); },
           .enabled = [](Editor& ed) {
               return !ed.playing() && ed.isSelectedValid() && ed.world().has<PointLightComponent>(ed.selected());
           }});
    r.add({.id = "lighting.allOn", .label = "All Lights On", .category = "Lighting", .icon = ICON_FA_LIGHTBULB,
           .run = [](Editor& ed) { setAllLights(ed, true); }, .enabled = [](Editor& ed) { return !ed.playing(); }});
    r.add({.id = "lighting.allOff", .label = "All Lights Off", .category = "Lighting", .icon = ICON_FA_LIGHTBULB,
           .run = [](Editor& ed) { setAllLights(ed, false); }, .enabled = [](Editor& ed) { return !ed.playing(); }});
    for (int i = 0; i < static_cast<int>(LightingPreset::Count); ++i) {
        const LightingPreset preset = static_cast<LightingPreset>(i);
        std::string name = lightingPresetName(preset), id = name;
        for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        r.add({.id = "lighting.preset." + id, .label = "Lighting Preset: " + name, .category = "Lighting", .icon = ICON_FA_SUN,
               .run = [preset](Editor& ed) { applyLightingPreset(ed, preset); }, .enabled = [](Editor& ed) { return !ed.playing(); }});
    }
    r.add({.id = "view.probes", .label = "Toggle Probe Spheres", .category = "View", .icon = ICON_FA_CIRCLE_HALF_STROKE,
           .run = [](Editor& ed) { ed.viewport().showProbes = !ed.viewport().showProbes; },
           .checked = [](Editor& ed) { return ed.viewport().showProbes; }});

    // View
    r.add({.id = "view.commandPalette", .label = "Command Palette", .category = "View", .icon = ICON_FA_MAGNIFYING_GLASS,
           .shortcut = "Ctrl+Shift+P", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, .inPalette = false,
           .run = [](Editor& ed) { ed.openCommandPalette(PaletteMode::Commands); }});
    r.add({.id = "edit.findEntity", .label = "Find Entity...", .category = "Edit", .icon = ICON_FA_MAGNIFYING_GLASS,
           .shortcut = "Ctrl+Shift+F", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F,
           .run = [](Editor& ed) { ed.openCommandPalette(PaletteMode::FindEntity); }});
    r.add({.id = "hierarchy.search", .label = "Search Hierarchy", .category = "Edit", .icon = ICON_FA_FILTER, .shortcut = "Ctrl+F",
           .run = [](Editor& ed) {
               panels().hierarchy = true;
               ImGui::SetWindowFocus(kHierarchyWindow);
               ed.focusHierarchySearch();
           }});
    r.add({.id = "hierarchy.selectMatches", .label = "Select All Search Matches", .category = "Edit", .icon = ICON_FA_SQUARE_CHECK,
           .run = [](Editor& ed) { ed.selectSearchMatches(); },
           .enabled = [](Editor& ed) { return !parseEntitySearch(ed.hierarchySearch()).empty(); }});
    r.add({.id = "window.tags", .label = "Project Settings: Tags", .category = "Window", .icon = ICON_FA_TAGS,
           .run = [](Editor& ed) { ed.showProjectSettings(true, "Tags"); }});
    registerTimelineCommands(r); // TimelinePanel.cpp
    r.add({.id = "window.profiler", .label = "Show Profiler", .category = "Window", .icon = ICON_FA_STOPWATCH, .shortcut = "Ctrl+Alt+P",
           .chord = ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiKey_P, .run = [](Editor&) {
               panels().profiler = true;
               ImGui::SetWindowFocus(kProfilerWindow);
           },
           .checked = [](Editor&) { return panels().profiler; }});
    r.add({.id = "profiler.pause", .label = "Pause / Resume Profiler Recording", .category = "Profiler", .icon = ICON_FA_PAUSE,
           .run = [](Editor&) { setProfilerPaused(!profilerPaused()); }, .enabled = [](Editor&) { return panels().profiler; },
           .checked = [](Editor&) { return profilerPaused(); }});
    r.add({.id = "view.goTo", .label = "Go to Entity or Scene", .category = "View", .icon = ICON_FA_ARROW_POINTER,
           .shortcut = "Ctrl+P", .chord = ImGuiMod_Ctrl | ImGuiKey_P,
           .run = [](Editor& ed) { ed.openCommandPalette(PaletteMode::GoTo); }});
    for (const PanelInfo& p : kPanels) {
        bool PanelVisibility::* flag = p.flag;
        r.add({.id = std::string("view.panel.") + p.name, .label = std::string("Toggle ") + p.name + " Panel", .category = "View",
               .icon = p.icon, .run = [flag](Editor&) { panels().*flag = !(panels().*flag); },
               .checked = [flag](Editor&) { return panels().*flag; }});
    }
    r.add({.id = "view.grid", .label = "Toggle Grid", .category = "View", .icon = ICON_FA_BORDER_ALL,
           .run = [](Editor& ed) { ed.viewport().showGrid = !ed.viewport().showGrid; },
           .checked = [](Editor& ed) { return ed.viewport().showGrid; }});
    r.add({.id = "view.icons", .label = "Toggle Light Icons", .category = "View", .icon = ICON_FA_LIGHTBULB,
           .run = [](Editor& ed) { ed.viewport().showIcons = !ed.viewport().showIcons; },
           .checked = [](Editor& ed) { return ed.viewport().showIcons; }});
    r.add({.id = "view.gameCamera", .label = "Preview Game Camera", .category = "View", .icon = ICON_FA_VIDEO,
           .run = [](Editor& ed) { ed.viewport().gameCamera = !ed.viewport().gameCamera; },
           .checked = [](Editor& ed) { return ed.viewport().gameCamera; }});
    // Viewport views (ViewportCamera.cpp). The numpad keys and bookmark digits are handled by
    // the viewport while it is hovered or focused; the shortcut text is for menus and the palette.
    struct ViewCmd {
        const char* id;
        const char* label;
        ViewAxis axis;
        const char* keys;
    };
    const ViewCmd views[] = {{"view.perspective", "Perspective View", ViewAxis::Perspective, ""},
                             {"view.top", "Top View", ViewAxis::Top, "Num 7"},
                             {"view.bottom", "Bottom View", ViewAxis::Bottom, "Ctrl+Num 7"},
                             {"view.front", "Front View", ViewAxis::Front, "Num 1"},
                             {"view.back", "Back View", ViewAxis::Back, "Ctrl+Num 1"},
                             {"view.right", "Right View", ViewAxis::Right, "Num 3"},
                             {"view.left", "Left View", ViewAxis::Left, "Ctrl+Num 3"}};
    for (const ViewCmd& vc : views) {
        const ViewAxis axis = vc.axis;
        r.add({.id = vc.id, .label = vc.label, .category = "View", .icon = axis == ViewAxis::Perspective ? ICON_FA_CUBE : ICON_FA_VECTOR_SQUARE,
               .shortcut = vc.keys, .run = [axis](Editor& ed) { ed.setViewAxis(axis); },
               .checked = [axis](Editor& ed) { return ed.viewport().viewAxis == axis; }});
    }
    r.add({.id = "view.orthographic", .label = "Toggle Orthographic", .category = "View", .icon = ICON_FA_RULER_COMBINED,
           .shortcut = "Num 5", .run = [](Editor& ed) { ed.setOrthographic(!ed.viewport().camera.orthographic); },
           .checked = [](Editor& ed) { return ed.viewport().camera.orthographic; }});
    r.add({.id = "view.alignGameCamera", .label = "Align Game Camera with View", .category = "View", .icon = ICON_FA_CAMERA,
           .run = [](Editor& ed) { ed.alignGameCameraWithView(); }, .enabled = editing});
    r.add({.id = "view.alignToGameCamera", .label = "Align View with Game Camera", .category = "View", .icon = ICON_FA_EYE,
           .run = [](Editor& ed) { ed.alignViewWithGameCamera(); }});
    r.add({.id = "view.stats", .label = "Toggle Viewport Stats", .category = "View", .icon = ICON_FA_GAUGE_HIGH,
           .run = [](Editor& ed) { ed.viewport().showStats = !ed.viewport().showStats; },
           .checked = [](Editor& ed) { return ed.viewport().showStats; }});
    r.add({.id = "view.physicsDebug", .label = "Toggle Physics Debug Draw", .category = "View", .icon = ICON_FA_SHAPES,
           .shortcut = "Alt+C", .chord = ImGuiMod_Alt | ImGuiKey_C,
           .run =
               [](Editor& ed) {
                   ed.prefs().physicsDebug = !ed.prefs().physicsDebug;
                   if (ed.playing()) ed.app().scene()->physics().setDebugDraw(ed.prefs().physicsDebug);
                   ed.savePrefs();
               },
           .checked = [](Editor& ed) { return ed.prefs().physicsDebug; }});
    // Particle preview in edit mode (ParticleWidgets.cpp).
    auto hasEmitters = [](Editor& ed) { return !ed.playing() && !previewEmitters(ed).empty(); };
    r.add({.id = "particles.simulate", .label = "Simulate Selected Particles", .category = "Particles", .icon = ICON_FA_FIRE_FLAME_CURVED,
           .shortcut = "Alt+S", .chord = ImGuiMod_Alt | ImGuiKey_S,
           .run = [](Editor& ed) { setParticleSimulation(ed, !ed.viewport().simulateParticles); },
           .enabled = [](Editor& ed) { return !ed.playing() && (ed.viewport().simulateParticles || !previewEmitters(ed).empty()); },
           .checked = [](Editor& ed) { return ed.viewport().simulateParticles; }});
    r.add({.id = "particles.pause", .label = "Pause Particle Preview", .category = "Particles", .icon = ICON_FA_PAUSE,
           .run = [](Editor& ed) { ed.viewport().simulatePaused = !ed.viewport().simulatePaused; },
           .enabled = [](Editor& ed) { return !ed.playing() && ed.viewport().simulateParticles; },
           .checked = [](Editor& ed) { return ed.viewport().simulatePaused; }});
    r.add({.id = "particles.restart", .label = "Restart Particle Preview", .category = "Particles", .icon = ICON_FA_ROTATE_RIGHT,
           .shortcut = "Alt+R", .chord = ImGuiMod_Alt | ImGuiKey_R, .run = [](Editor& ed) { restartParticleSimulation(ed); },
           .enabled = hasEmitters});
    r.add({.id = "view.workLight", .label = "Toggle Work Light", .category = "View", .icon = ICON_FA_LIGHTBULB,
           .run = [](Editor& ed) { ed.viewport().workLight = !ed.viewport().workLight; },
           .checked = [](Editor& ed) { return ed.viewport().workLight; }});
    for (int i = 0; i < static_cast<int>(ViewShading::Count); ++i) {
        const ViewShading mode = static_cast<ViewShading>(i);
        std::string name = viewShadingName(mode), id;
        for (char c : name)
            if (c != ' ') id += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        r.add({.id = "view.shading." + id, .label = "Shading: " + name, .category = "View", .icon = ICON_FA_SUN,
               .run = [mode](Editor& ed) { ed.viewport().shading = mode; },
               .checked = [mode](Editor& ed) { return ed.viewport().shading == mode; }});
    }
    for (int i = 1; i <= 9; ++i) {
        const std::string n = std::to_string(i);
        r.add({.id = "view.bookmark.save" + n, .label = "Save Camera Bookmark " + n, .category = "View", .icon = ICON_FA_BOOKMARK,
               .shortcut = "Ctrl+" + n, .inPalette = i == 1, .run = [i](Editor& ed) { ed.storeBookmark(i); }});
        r.add({.id = "view.bookmark.recall" + n, .label = "Go to Camera Bookmark " + n, .category = "View", .icon = ICON_FA_BOOKMARK,
               .shortcut = n, .inPalette = i == 1, .run = [i](Editor& ed) { ed.recallBookmark(i); },
               .enabled = [i](Editor& ed) { return ed.hasBookmark(i); }});
    }
    r.add({.id = "view.resetLayout", .label = "Reset Layout", .category = "View", .icon = ICON_FA_TABLE_COLUMNS,
           .run = [](Editor& ed) { ed.resetLayout(); }});
    r.add({.id = "view.theme.dark", .label = "Dark Theme", .category = "Theme", .icon = ICON_FA_MOON,
           .run = [](Editor& ed) { ed.prefs().theme = ThemeKind::Dark; ed.applyPrefs(); ed.savePrefs(); },
           .checked = [](Editor& ed) { return ed.prefs().theme == ThemeKind::Dark; }});
    r.add({.id = "view.theme.light", .label = "Light Theme", .category = "Theme", .icon = ICON_FA_SUN,
           .run = [](Editor& ed) { ed.prefs().theme = ThemeKind::Light; ed.applyPrefs(); ed.savePrefs(); },
           .checked = [](Editor& ed) { return ed.prefs().theme == ThemeKind::Light; }});
    r.add({.id = "view.theme.toggle", .label = "Toggle Dark / Light Theme", .category = "Theme", .icon = ICON_FA_CIRCLE_HALF_STROKE,
           .run = [](Editor& ed) {
               ed.prefs().theme = ed.prefs().theme == ThemeKind::Dark ? ThemeKind::Light : ThemeKind::Dark;
               ed.applyPrefs();
               ed.savePrefs();
           }});
    // Console
    r.add({.id = "window.console", .label = "Show Console", .category = "Window", .icon = ICON_FA_TERMINAL, .shortcut = "Ctrl+Shift+C",
           .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_C, .run = [](Editor& ed) { ed.showConsole(); }});
    r.add({.id = "window.history", .label = "Show History", .category = "Window", .icon = ICON_FA_CLOCK_ROTATE_LEFT, .shortcut = "Ctrl+H",
           .chord = ImGuiMod_Ctrl | ImGuiKey_H, .run = [](Editor& ed) {
               (void)ed;
               panels().history = true;
               ImGui::SetWindowFocus(kHistoryWindow);
           },
           .checked = [](Editor&) { return panels().history; }});
    r.add({.id = "window.projectSettings", .label = "Project Settings...", .category = "Window", .icon = ICON_FA_SLIDERS,
           .shortcut = "Ctrl+Shift+,", .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Comma,
           .run = [](Editor& ed) { ed.showProjectSettings(!ed.projectSettingsVisible()); }});
    r.add({.id = "window.inputMap", .label = "Project Settings: Input Map", .category = "Window", .icon = ICON_FA_GAMEPAD,
           .run = [](Editor& ed) { ed.showProjectSettings(true, "Input"); }});
    r.add({.id = "build.dialog", .label = "Build...", .category = "Build", .icon = ICON_FA_HAMMER, .shortcut = "Ctrl+Shift+B",
           .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_B, .run = [](Editor& ed) { ed.showBuildDialog(!ed.buildDialogVisible()); }});
    r.add({.id = "build.run", .label = "Build Now", .category = "Build", .icon = ICON_FA_GEARS, .shortcut = "Ctrl+B",
           .chord = ImGuiMod_Ctrl | ImGuiKey_B, .run = [](Editor& ed) {
               ed.showBuildDialog(true);
               startBuild(ed);
           },
           .enabled = [](Editor&) { return !buildRunner().running(); }});
    r.add({.id = "build.cancel", .label = "Cancel Build", .category = "Build", .icon = ICON_FA_STOP, .run = [](Editor&) { buildRunner().cancel(); },
           .enabled = [](Editor&) { return buildRunner().running(); }});
    r.add({.id = "console.clear", .label = "Clear Console", .category = "Console", .icon = ICON_FA_BAN,
           .run = [](Editor& ed) { ed.clearLog(); }});
    r.add({.id = "console.collapse", .label = "Collapse Repeated Messages", .category = "Console", .icon = ICON_FA_LAYER_GROUP,
           .run =
               [](Editor& ed) {
                   consoleFilter().collapse = !consoleFilter().collapse;
                   ed.prefs().consoleCollapse = consoleFilter().collapse;
                   ed.savePrefs();
               },
           .checked = [](Editor&) { return consoleFilter().collapse; }});
    r.add({.id = "console.clearOnPlay", .label = "Clear Console on Play", .category = "Console", .icon = ICON_FA_CIRCLE_PLAY,
           .run =
               [](Editor& ed) {
                   ed.prefs().consoleClearOnPlay = !ed.prefs().consoleClearOnPlay;
                   ed.savePrefs();
               },
           .checked = [](Editor& ed) { return ed.prefs().consoleClearOnPlay; }});

    r.add({.id = "view.imguiDemo", .label = "ImGui Demo Window", .category = "Help", .icon = ICON_FA_WAND_MAGIC_SPARKLES,
           .run = [](Editor& ed) { ed.m_showDemo = !ed.m_showDemo; }, .checked = [](Editor& ed) { return ed.m_showDemo; }});

    // Help
    registerUiEditorCommands(*this); // UiEditor.cpp

    r.add({.id = "help.shortcuts", .label = "Keyboard Shortcuts", .category = "Help", .icon = ICON_FA_KEYBOARD, .shortcut = "F1",
           .chord = ImGuiKey_F1, .run = [](Editor& ed) { ed.showShortcuts(!ed.m_showShortcuts); },
           .checked = [](Editor& ed) { return ed.m_showShortcuts; }});
}

// ---------------------------------------------------------------------------
// Preferences, notifications, autosave
// ---------------------------------------------------------------------------

bool Editor::savePrefs() {
    if (m_prefsPath.empty()) return false;
    if (m_prefs.save(m_prefsPath)) return true;
    SD_WARN("Could not write editor preferences to {}", m_prefsPath);
    return false;
}

void Editor::resetLayout() {
    m_firstLayout = true;
    panels() = PanelVisibility{};
    notify("Layout reset", NotifyKind::Info);
}

void Editor::notify(const std::string& text, NotifyKind kind) {
    Toast t;
    t.text = text;
    t.kind = kind;
    t.id = ++m_toastCounter;
    m_toasts.push_back(std::move(t));
    while (m_toasts.size() > 5) m_toasts.pop_front();
}

void Editor::openCommandPalette(PaletteMode mode, const std::string& query) {
    m_palette.request = true;
    m_palette.mode = mode;
    m_palette.query = query;
    m_palette.selected = 0;
}

std::string Editor::autosavePath() const {
    if (m_scenePath.empty()) return m_options.projectDir + "untitled.autosave.json";
    std::string p = m_scenePath;
    if (p.size() > 5 && p.compare(p.size() - 5, 5, ".json") == 0) p.resize(p.size() - 5);
    return p + ".autosave.json";
}

bool Editor::writeAutosave() {
    if (playing() && !m_editScene) return false;
    World& editWorld = m_editScene ? m_editScene->world() : world();
    const std::string path = autosavePath();
    capturePrefabOverrides(editWorld);
    SceneResult r = saveSceneFile(path, editWorld, m_settings, serializeContext());
    if (!r) {
        SD_WARN("Autosave to {} failed: {}", path, r.error);
        notify("Autosave failed: " + r.error, NotifyKind::Warning);
        return false;
    }
    SD_INFO("Autosaved a backup to {}", path);
    notify("Autosaved backup " + fs::path(path).filename().string(), NotifyKind::Info);
    return true;
}

void Editor::updateAutosave(float dt) {
    if (!m_dirty) {
        m_autosaveTimer = 0.0f;
        return;
    }
    if (m_prefs.autosaveMinutes <= 0.0f || playing()) return;
    m_autosaveTimer += dt;
    if (m_autosaveTimer < m_prefs.autosaveMinutes * 60.0f) return;
    m_autosaveTimer = 0.0f;
    writeAutosave();
}

// ---------------------------------------------------------------------------
// Main window chrome
// ---------------------------------------------------------------------------

void Editor::drawDockspace() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 6.0f * uiScale()));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_DockingEmptyBg));
    ImGui::Begin("##EditorRoot", nullptr, flags);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);

    drawMenuBar();
    drawToolbar();

    ImGuiID dockId = ImGui::GetID("EditorDockspace");
    const float statusHeight = std::round(ImGui::GetFontSize() + 10.0f * uiScale());
    const float pad = std::round(3.0f * uiScale());
    const float bottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x + pad, ImGui::GetCursorScreenPos().y + pad));
    const ImVec2 size(ImGui::GetWindowSize().x - pad * 2.0f,
                      std::max(64.0f, bottom - statusHeight - pad - ImGui::GetCursorScreenPos().y));
    if (m_firstLayout || ImGui::DockBuilderGetNode(dockId) == nullptr) {
        m_firstLayout = false;
        ImGui::DockBuilderRemoveNode(dockId);
        ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockId, size);
        ImGuiID main = dockId;
        ImGuiID left = ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.17f, nullptr, &main);
        ImGuiID right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.27f, nullptr, &main);
        ImGuiID bottomNode = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.30f, nullptr, &main);
        ImGui::DockBuilderDockWindow(kHierarchyWindow, left);
        ImGui::DockBuilderDockWindow(kInspectorWindow, right);
        ImGui::DockBuilderDockWindow(kSceneWindow, right);
        ImGui::DockBuilderDockWindow(kRenderWindow, right);
        ImGui::DockBuilderDockWindow(kAssetsWindow, bottomNode);
        ImGui::DockBuilderDockWindow(kConsoleWindow, bottomNode);
        ImGui::DockBuilderDockWindow(kStatsWindow, bottomNode);
        ImGui::DockBuilderDockWindow(kGameDataWindow, bottomNode);
        ImGui::DockBuilderDockWindow(kFlagsWindow, bottomNode);
        ImGui::DockBuilderDockWindow(kViewportWindow, main);
        ImGui::DockBuilderDockWindow(kUiEditorWindow, main); // a tab beside the viewport
        // Open with Inspector and Assets as the visible tabs (the node shows its last docked window otherwise).
        if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(right)) n->SelectedTabId = ImHashStr(kInspectorWindow);
        if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(bottomNode)) n->SelectedTabId = ImHashStr(kAssetsWindow);
        ImGui::DockBuilderFinish(dockId);
    }
    ImGui::DockSpace(dockId, size, ImGuiDockNodeFlags_NoCloseButton);
    drawStatusBar();
    ImGui::End();
}

void Editor::drawMenuBar() {
    if (!ImGui::BeginMenuBar()) return;
    const theme::Palette& pal = theme::palette();
    auto item = [this](const char* id, const char* labelOverride = nullptr) {
        const Command* c = m_commands.find(id);
        if (!c) return;
        const bool enabled = m_commands.isEnabled(*this, *c);
        const bool checked = c->checked && c->checked(*this);
        const char* icon = theme::fonts().icons ? c->icon : nullptr;
        if (ImGui::MenuItemEx(labelOverride ? labelOverride : c->label.c_str(), icon,
                              c->shortcut.empty() ? nullptr : c->shortcut.c_str(), checked, enabled))
            runCommand(id);
    };

    // Menus get roomier rows and a wider label / shortcut gap than the bar itself.
    auto beginMenu = [](const char* name) {
        if (!ImGui::BeginMenu(name)) return false;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(18.0f * uiScale()), std::round(8.0f * uiScale())));
        return true;
    };
    auto endMenu = [] {
        ImGui::PopStyleVar();
        ImGui::EndMenu();
    };

    // Logo
    ImGui::PushStyleColor(ImGuiCol_Text, pal.accent);
    ImGui::TextUnformatted(theme::fonts().icons ? ICON_FA_CUBES : "SD");
    ImGui::PopStyleColor();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * uiScale(), 6.0f * uiScale()));
    if (!m_openMenu.empty() && m_frames > 2) {
        ImGui::OpenPopup(m_openMenu.c_str());
        m_openMenu.clear();
    }
    if (beginMenu("File")) {
        item("file.new");
        item("ui.new", "New UI");
        item("timeline.new", "New Timeline");
        item("file.open");
        item("file.reopenClosed");
        if (ImGui::BeginMenuEx("Open Recent", theme::fonts().icons ? ICON_FA_CLOCK_ROTATE_LEFT : nullptr,
                               !m_prefs.recentScenes.empty())) {
            std::string open;
            std::error_code ec;
            for (const std::string& path : m_prefs.recentScenes) {
                fs::path p(path);
                std::string rel = p.parent_path().lexically_relative(m_options.projectDir).generic_string();
                if (rel.empty() || rel.rfind("..", 0) == 0) rel = p.parent_path().generic_string();
                const bool exists = fs::exists(p, ec);
                ImGui::PushID(path.c_str());
                if (ImGui::MenuItemEx(p.filename().string().c_str(), theme::fonts().icons ? ICON_FA_FILE : nullptr, rel.c_str(),
                                      path == m_scenePath, exists))
                    open = path;
                ImGui::PopID();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("%s%s", path.c_str(), exists ? "" : "\n(missing)");
            }
            ImGui::Separator();
            if (ImGui::MenuItemEx("Clear Recent", theme::fonts().icons ? ICON_FA_XMARK : nullptr)) {
                m_prefs.recentScenes.clear();
                savePrefs();
            }
            ImGui::EndMenu();
            if (!open.empty()) openScene(open);
        }
        ImGui::Separator();
        item("file.save");
        item("file.saveAs");
        item("file.closeScene");
        ImGui::Separator();
        item("window.projectSettings");
        item("build.dialog");
        item("build.run");
        ImGui::Separator();
        item("file.exit");
        endMenu();
    }
    if (beginMenu("Edit")) {
        std::string undoLabel = m_undoLabels.empty() ? "Undo" : "Undo " + m_undoLabels.back();
        std::string redoLabel = m_redoLabels.empty() ? "Redo" : "Redo " + m_redoLabels.back();
        item("edit.undo", undoLabel.c_str());
        item("edit.redo", redoLabel.c_str());
        item("window.history", "History");
        ImGui::Separator();
        item("edit.copy");
        item("edit.paste");
        item("edit.duplicate");
        item("edit.delete");
        item("edit.group");
        ImGui::Separator();
        item("edit.focus");
        item("edit.dropToFloor");
        item("edit.snapToGrid");
        ImGui::Separator();
        item("edit.selectAll");
        item("edit.selectChildren");
        item("edit.deselectAll");
        ImGui::Separator();
        item("view.commandPalette");
        item("view.goTo");
        item("edit.findEntity");
        item("hierarchy.search");
        ImGui::Separator();
        item("edit.preferences");
        endMenu();
    }
    if (beginMenu("Entity")) {
        item("entity.create.empty", "Empty");
        ImGui::Separator();
        item("entity.create.cube", "Cube");
        item("entity.create.sphere", "Sphere");
        item("entity.create.plane", "Plane");
        ImGui::Separator();
        item("entity.create.light", "Point Light");
        item("entity.create.spotLight", "Spot Light");
        item("entity.create.reflectionProbe", "Reflection Probe");
        item("entity.create.lightProbeVolume", "Light Probe Volume");
        ImGui::Separator();
        item("entity.create.terrain", "Terrain");
        ImGui::Separator();
        item("entity.create.fluid", "Fluid");
        item("entity.create.water", "Water Volume");
        item("entity.create.fluidEmitter", "Fluid Emitter");
        item("entity.create.fluidDrain", "Fluid Drain");
        ImGui::Separator();
        item("entity.create.child", "Empty Child of Selection");
        ImGui::Separator();
        item("prefab.place");
        item("prefab.create", "Create Prefab");
        item("prefab.apply", "Apply to Prefab");
        item("prefab.revert", "Revert to Prefab");
        item("prefab.unpack", "Unpack Prefab");
        endMenu();
    }
    if (beginMenu("View")) {
        PanelVisibility& p = panels();
        for (const PanelInfo& info : kPanels) {
            bool& flag = p.*(info.flag);
            const bool console = info.flag == &PanelVisibility::console;
            if (ImGui::MenuItemEx(info.name, theme::fonts().icons ? info.icon : nullptr, console ? "Ctrl+Shift+C" : nullptr, flag)) {
                if (console && !flag) showConsole();
                else flag = !flag;
            }
        }
        ImGui::Separator();
        if (ImGui::BeginMenuEx("Console", theme::fonts().icons ? ICON_FA_TERMINAL : nullptr)) {
            item("window.console");
            item("console.clear");
            ImGui::Separator();
            item("console.collapse");
            item("console.clearOnPlay");
            ImGui::EndMenu();
        }
        ImGui::Separator();
        item("view.grid", "Grid");
        item("view.icons", "Light Icons");
        item("view.gameCamera");
        item("view.stats", "Viewport Stats");
        item("view.physicsDebug", "Physics Debug Draw");
        if (ImGui::BeginMenuEx("Audio", theme::fonts().icons ? ICON_FA_VOLUME_HIGH : nullptr)) {
            item("window.audioMixer", "Audio Mixer");
            item("audio.stopPreview");
            item("audio.saveMixer");
            ImGui::Separator();
            item("view.audioGizmos", "Audio Gizmos");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenuEx("Lighting", theme::fonts().icons ? ICON_FA_LIGHTBULB : nullptr)) {
            item("window.lighting", "Lighting Window");
            item("lighting.bake");
            item("lighting.bakeSelected");
            item("lighting.cancel");
            item("lighting.clear");
            ImGui::Separator();
            if (ImGui::BeginMenu("Presets")) {
                for (int i = 0; i < static_cast<int>(LightingPreset::Count); ++i) {
                    std::string id = lightingPresetName(static_cast<LightingPreset>(i));
                    for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    item(("lighting.preset." + id).c_str(), lightingPresetName(static_cast<LightingPreset>(i)));
                }
                ImGui::EndMenu();
            }
            item("lighting.solo");
            item("lighting.allOn");
            item("lighting.allOff");
            ImGui::Separator();
            item("view.probes", "Show Probe Spheres");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenuEx("Navigation", theme::fonts().icons ? ICON_FA_ROUTE : nullptr)) {
            item("window.navigation", "Navigation Panel");
            item("nav.bake");
            item("nav.cancel");
            item("nav.clear");
            ImGui::Separator();
            item("nav.testPath", "Test Path Tool");
            item("view.navmesh", "Show Navmesh");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenuEx("Terrain", theme::fonts().icons ? ICON_FA_MOUNTAIN : nullptr)) {
            item("window.terrain", "Terrain Panel");
            item("terrain.tool", "Terrain Tool");
            item("terrain.save");
            ImGui::EndMenu();
        }
        item("particles.simulate");
        if (ImGui::BeginMenuEx("Camera View", theme::fonts().icons ? ICON_FA_VECTOR_SQUARE : nullptr)) {
            for (const char* id : {"view.perspective", "view.top", "view.bottom", "view.front", "view.back", "view.right", "view.left"}) item(id);
            ImGui::Separator();
            item("view.orthographic", "Orthographic");
            ImGui::Separator();
            item("view.alignGameCamera");
            item("view.alignToGameCamera");
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::BeginMenuEx("Theme", theme::fonts().icons ? ICON_FA_PALETTE : nullptr)) {
            item("view.theme.dark", "Dark");
            item("view.theme.light", "Light");
            ImGui::EndMenu();
        }
        item("view.resetLayout");
        ImGui::Separator();
        item("view.imguiDemo");
        endMenu();
    }
    if (beginMenu("Play")) {
        item("play.toggle", playing() ? "Stop" : "Play");
        item("play.fromHere");
        item("play.pause", "Pause");
        item("play.step");
        ImGui::Separator();
        if (ImGui::BeginMenuEx("Game Speed", theme::fonts().icons ? ICON_FA_GAUGE : nullptr)) {
            for (float speed : {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f}) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%gx", speed);
                if (ImGui::MenuItem(buf, nullptr, std::abs(m_timeScale - speed) < 1e-4f)) setTimeScale(speed);
            }
            ImGui::Separator();
            item("play.slower", "Slower");
            item("play.faster", "Faster");
            item("play.normalSpeed", "Normal");
            ImGui::EndMenu();
        }
        item("play.keepChanges");
        endMenu();
    }
    if (beginMenu("Help")) {
        item("help.shortcuts");
        item("view.commandPalette");
        endMenu();
    }
    ImGui::PopStyleVar();

    // Right side: scene name, centred in the bar like a document title.
    {
        std::string name = m_scenePath.empty() ? "Untitled" : fs::path(m_scenePath).filename().string();
        if (m_dirty) name += "  *";
        const float w = ImGui::CalcTextSize(name.c_str()).x;
        const float x = (ImGui::GetWindowWidth() - w) * 0.5f;
        if (x > ImGui::GetCursorPosX() + 20.0f) {
            ImGui::SameLine(x);
            ImGui::TextColored(pal.textDim, "%s", name.c_str());
        }
    }
    ImGui::EndMenuBar();
}

void Editor::drawToolbar() {
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = uiScale();
    const float btn = std::round(ImGui::GetFontSize() + 13.0f * s); // square icon buttons
    const float pad = std::round(4.0f * s);
    const float height = btn + pad * 2.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetWindowWidth();
    dl->AddRectFilled(start, ImVec2(start.x + width, start.y + height), theme::u32(p.tintedChrome));
    dl->AddLine(ImVec2(start.x, start.y + height - 0.5f), ImVec2(start.x + width, start.y + height - 0.5f), theme::u32(p.chromeEdge));

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f * s, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * s);
    ImGui::SetCursorScreenPos(ImVec2(start.x + 8.0f * s, start.y + pad));
    const ImVec2 square(btn, btn);
    // Icon buttons are square; without the icon font they fit their text instead.
    auto fit = [&](const char* text) { return icons ? square : ImVec2(ImGui::CalcTextSize(text).x + 14.0f * s, btn); };

    // Transform tools
    struct Op {
        const char* icon;
        const char* text;
        const char* tip;
        const char* key;
    };
    const Op ops[3] = {{ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, "Move", "Move", "W"},
                       {ICON_FA_ROTATE, "Rot", "Rotate", "E"},
                       {ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER, "Scale", "Scale", "R"}};
    for (int i = 0; i < 3; ++i) {
        ImVec2 size = icons ? square : ImVec2(ImGui::CalcTextSize(ops[i].text).x + 14.0f * s, btn);
        if (toolButton(ops[i].tip, icons ? ops[i].icon : ops[i].text, size, m_view.gizmoOperation == i, ops[i].tip, ops[i].key))
            m_view.gizmoOperation = i;
        ImGui::SameLine();
    }
    toolSeparator(btn);

    // Space
    {
        std::string label = m_view.gizmoLocal ? theme::label(ICON_FA_CUBE, "Local") : theme::label(ICON_FA_GLOBE, "World");
        float w = ImGui::CalcTextSize(label.c_str()).x + 18.0f * s;
        if (toolButton("space", label.c_str(), ImVec2(w, btn), false,
                       m_view.gizmoLocal ? "Gizmo in local space (click for world)" : "Gizmo in world space (click for local)",
                       nullptr))
            m_view.gizmoLocal = !m_view.gizmoLocal;
        ImGui::SameLine();
    }

    // Snap toggle + increments popover
    {
        ImGui::SameLine(0, 4.0f * s);
        if (toolButton("snap", icons ? ICON_FA_MAGNET : "Snap", icons ? square : ImVec2(ImGui::CalcTextSize("Snap").x + 14.0f * s, btn),
                       m_view.snap, "Snap to increments (hold Ctrl while dragging to invert)", nullptr))
            m_view.snap = !m_view.snap;
        ImGui::SameLine(0, 0);
        ImVec2 caretPos = ImGui::GetCursorScreenPos();
        if (toolButton("snap_values", icons ? ICON_FA_ANGLE_DOWN : "v", ImVec2(std::round(btn * 0.55f), btn), false,
                       "Snap increments", nullptr))
            ImGui::OpenPopup("##snap_popover");
        ImGui::SetNextWindowPos(ImVec2(caretPos.x, caretPos.y + btn + 4.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * s, 10.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * s, 6.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f * s, 4.0f * s));
        if (ImGui::BeginPopup("##snap_popover")) {
            ImGui::PushFont(theme::fonts().bold, 0.0f);
            ImGui::TextUnformatted("Snap Increments");
            ImGui::PopFont();
            ImGui::Separator();
            ImGui::Checkbox("Snapping enabled", &m_view.snap);
            ImGui::Checkbox("Snap to surface", &m_view.surfaceSnap);
            ImGui::SetItemTooltip("Moving with the gizmo drops the selection onto the surface under the cursor.\n"
                                  "Hold Ctrl+Shift while dragging to do it once. End drops the selection to the floor.");
            ImGui::Checkbox("Align to surface normal", &m_view.surfaceAlign);
            if (ImGui::BeginTable("snap", 2, ImGuiTableFlags_SizingFixedFit)) {
                auto row = [&](const char* icon, const char* name, float* v, float speed, float lo, float hi, const char* fmt) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(theme::label(icon, name).c_str());
                    ImGui::TableSetColumnIndex(1);
                    ImGui::SetNextItemWidth(120.0f * s);
                    ImGui::PushID(name);
                    ImGui::DragFloat("##v", v, speed, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
                    ImGui::PopID();
                };
                if (m_view.snapPerAxis) {
                    // One increment per world axis, in the axis colours.
                    const char* names[3] = {"Move X", "Move Y", "Move Z"};
                    const ImVec4 axisColors[3] = {ImVec4(0.93f, 0.33f, 0.33f, 1.0f), ImVec4(0.45f, 0.82f, 0.32f, 1.0f), ImVec4(0.32f, 0.55f, 0.95f, 1.0f)};
                    for (int a = 0; a < 3; ++a) {
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextColored(axisColors[a], "%s", theme::label(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, names[a]).c_str());
                        ImGui::TableSetColumnIndex(1);
                        ImGui::SetNextItemWidth(120.0f * s);
                        ImGui::PushID(names[a]);
                        ImGui::DragFloat("##v", &m_view.snapAxis[a], 0.01f, 0.001f, 100.0f, "%.3g m", ImGuiSliderFlags_AlwaysClamp);
                        ImGui::PopID();
                    }
                } else {
                    row(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, "Move", &m_view.snapTranslate, 0.01f, 0.001f, 100.0f, "%.3g m");
                }
                row(ICON_FA_ROTATE, "Rotate", &m_view.snapRotateDeg, 0.5f, 0.1f, 180.0f, "%.3g deg");
                row(ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER, "Scale", &m_view.snapScale, 0.01f, 0.001f, 10.0f, "%.3g");
                ImGui::EndTable();
            }
            if (ImGui::Checkbox("Separate move increments per axis", &m_view.snapPerAxis) && m_view.snapPerAxis)
                m_view.snapAxis = vec3(m_view.snapTranslate);
            ImGui::SetItemTooltip("X, Y and Z increments of their own (e.g. 1 m on the ground, 0.25 m in height)");
            ImGui::TextDisabled("Hold V while moving: vertex snap");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Snaps the selection vertex nearest the cursor to the vertex under it");
            ImGui::BeginDisabled(playing() || !isSelectedValid());
            if (ImGui::Button(theme::label(ICON_FA_TABLE_CELLS, "Snap Selection to Grid").c_str())) snapSelectionToGrid(*this);
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Round the selected objects' positions to the move increments  (Ctrl+Shift+G)");
            ImGui::TextDisabled("Presets");
            const float presets[][3] = {{0.1f, 5.0f, 0.05f}, {0.25f, 15.0f, 0.1f}, {0.5f, 15.0f, 0.1f}, {1.0f, 45.0f, 0.25f}};
            for (int i = 0; i < 4; ++i) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%g / %g", presets[i][0], presets[i][1]);
                if (i) ImGui::SameLine();
                if (ImGui::SmallButton(buf)) {
                    m_view.snapTranslate = presets[i][0];
                    m_view.snapAxis = vec3(presets[i][0]);
                    m_view.snapRotateDeg = presets[i][1];
                    m_view.snapScale = presets[i][2];
                    m_view.snap = true;
                }
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar(3);
    }

    // Play controls, centred: Play / Stop, Play from Here, Pause, Step, and the game speed.
    {
        char speedText[16];
        std::snprintf(speedText, sizeof(speedText), "%gx", m_timeScale);
        const float speedW = std::round(ImGui::CalcTextSize("0.25x").x + 16.0f * s);
        const float groupW = btn * 4.0f + ImGui::GetStyle().ItemSpacing.x * 4.0f + 6.0f * s + speedW;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 24.0f * s, (width - groupW) * 0.5f));
        // Subtle well behind the group.
        ImVec2 g = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(ImVec2(g.x - 3.0f * s, g.y - 2.0f * s), ImVec2(g.x + groupW + 3.0f * s, g.y + btn + 2.0f * s),
                          ImGui::GetColorU32(ImGuiCol_FrameBg, 0.6f), 6.0f * s);
        const bool isPlaying = playing();
        const ImVec4 green = p.play;
        const ImVec4 amber = p.pause;
        if (toolButton("play", icons ? (isPlaying ? ICON_FA_STOP : ICON_FA_PLAY) : (isPlaying ? "Stop" : "Play"), fit(isPlaying ? "Stop" : "Play"), isPlaying,
                       isPlaying ? "Stop" : "Play", isPlaying ? "F5 / Shift+F5" : "F5 / Alt+P", &green, isPlaying ? nullptr : &green))
            isPlaying ? stop() : play();
        ImGui::SameLine();
        ImGui::BeginDisabled(isPlaying);
        if (toolButton("playhere", icons ? ICON_FA_STREET_VIEW : "Here", fit("Here"), false,
                       "Play from here: the game camera (and the PlayerStart, if the scene has one) starts at the editor camera",
                       "Ctrl+F5", &green))
            playFromHere();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!isPlaying);
        if (toolButton("pause", icons ? ICON_FA_PAUSE : "||", fit("||"), m_mode == Mode::Paused,
                       m_mode == Mode::Paused ? "Resume" : "Pause", "F6", &amber))
            pause(m_mode != Mode::Paused);
        ImGui::SameLine();
        if (toolButton("step", icons ? ICON_FA_FORWARD_STEP : ">|", fit(">|"), false, "Step one frame (pauses)", "F7")) step();
        ImGui::EndDisabled();
        ImGui::SameLine(0, 6.0f * s);
        // Game speed: a compact button with a popover.
        ImVec2 sp = ImGui::GetCursorScreenPos();
        const bool slowed = m_timeScale != 1.0f;
        if (toolButton("speed", speedText, ImVec2(speedW, btn), slowed, "Game speed while playing", "Alt+, / Alt+.", slowed ? &amber : nullptr))
            ImGui::OpenPopup("##speed_popover");
        ImGui::SetNextWindowPos(ImVec2(sp.x + speedW * 0.5f, sp.y + btn + 4.0f * s), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * s, 10.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f * s, 6.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f * s, 4.0f * s));
        if (ImGui::BeginPopup("##speed_popover")) {
            ImGui::PushFont(theme::fonts().bold, 0.0f);
            ImGui::TextUnformatted("Game Speed");
            ImGui::PopFont();
            ImGui::TextDisabled("Time scale of the running game (kept between plays)");
            float v = m_timeScale;
            ImGui::SetNextItemWidth(std::round(240.0f * s));
            if (ImGui::SliderFloat("##timescale", &v, 0.05f, 4.0f, "%.2fx", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
                setTimeScale(v);
            for (float preset : {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f}) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%gx", preset);
                if (preset != 0.1f) ImGui::SameLine();
                const bool on = std::abs(m_timeScale - preset) < 1e-4f;
                if (on) ImGui::PushStyleColor(ImGuiCol_Button, p.buttonOn);
                if (ImGui::SmallButton(buf)) setTimeScale(preset);
                if (on) ImGui::PopStyleColor();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar(3);
    }

    // Right side: viewport toggles, search, preferences
    {
        const std::string hint = "Search";
        const float searchW = std::round(230.0f * s);
        const float rightW = btn * 4.0f + ImGui::GetStyle().ItemSpacing.x * 4.0f + 14.0f * s + searchW + 10.0f * s;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 24.0f * s, width - rightW));
        if (toolButton("gamecam", icons ? ICON_FA_VIDEO : "Cam", fit("Cam"), m_view.gameCamera, "Preview through the game camera", nullptr))
            m_view.gameCamera = !m_view.gameCamera;
        ImGui::SameLine();
        if (toolButton("grid", icons ? ICON_FA_BORDER_ALL : "Grid", fit("Grid"), m_view.showGrid, "Show grid", nullptr))
            m_view.showGrid = !m_view.showGrid;
        ImGui::SameLine();
        if (toolButton("lighticons", icons ? ICON_FA_LIGHTBULB : "Icons", fit("Icons"), m_view.showIcons, "Show light icons", nullptr))
            m_view.showIcons = !m_view.showIcons;
        toolSeparator(btn);

        // A search "field" that opens the command palette.
        ImVec2 a = ImGui::GetCursorScreenPos();
        const float fh = std::round(ImGui::GetFontSize() + 10.0f * s);
        a.y += (btn - fh) * 0.5f;
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton("##search", ImVec2(searchW, fh))) openCommandPalette(PaletteMode::Commands);
        const bool hovered = ImGui::IsItemHovered();
        itemTooltip("Search commands, entities and scenes", "Ctrl+Shift+P");
        ImVec2 b(a.x + searchW, a.y + fh);
        dl->AddRectFilled(a, b, ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 4.0f * s);
        const float cy = a.y + fh * 0.5f;
        const float ty = cy - ImGui::GetFontSize() * 0.5f;
        float tx = a.x + 9.0f * s;
        if (icons) {
            dl->AddText(ImVec2(tx, ty), theme::u32(p.textDim), ICON_FA_MAGNIFYING_GLASS);
            tx += ImGui::CalcTextSize(ICON_FA_MAGNIFYING_GLASS).x + 6.0f * s;
        }
        dl->AddText(ImVec2(tx, ty), theme::u32(p.textFaint), hint.c_str());
        const std::string keys = "Ctrl+Shift+P";
        drawCaps(dl, b.x - capsWidth(keys) - 6.0f * s, cy, keys, 0.9f);

        ImGui::SameLine(0, 6.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, start.y + pad));
        if (toolButton("prefs", icons ? ICON_FA_GEAR : "Prefs", fit("Prefs"), m_showPrefs, "Preferences", "Ctrl+,")) showPreferences(!m_showPrefs);
    }
    ImGui::PopStyleVar(3);
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + height));
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + height));
}

void Editor::drawStatusBar() {
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = uiScale();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    const float h = std::round(ImGui::GetFontSize() + 10.0f * s);
    const float y0 = wp.y + ws.y - h;
    dl->AddRectFilled(ImVec2(wp.x, y0), ImVec2(wp.x + ws.x, wp.y + ws.y), theme::u32(p.tintedChrome));
    dl->AddLine(ImVec2(wp.x, y0 + 0.5f), ImVec2(wp.x + ws.x, y0 + 0.5f), theme::u32(p.chromeEdge));
    const float cy = y0 + h * 0.5f;
    const float ty = cy - ImGui::GetFontSize() * 0.5f;
    float x = wp.x + 8.0f * s;

    // Play state pill
    {
        const char* text = m_mode == Mode::Edit ? "EDIT" : m_mode == Mode::Play ? "PLAYING" : "PAUSED";
        const char* icon = m_mode == Mode::Edit ? ICON_FA_PEN : m_mode == Mode::Play ? ICON_FA_PLAY : ICON_FA_PAUSE;
        const ImVec4 col = m_mode == Mode::Edit ? p.textDim : m_mode == Mode::Play ? p.play : p.pause;
        std::string label = icons ? std::string(icon) + " " + text : text;
        ImFont* bold = theme::fonts().bold;
        const float fs = ImGui::GetFontSize() * 0.8f;
        ImVec2 ts = bold->CalcTextSizeA(fs, FLT_MAX, 0.0f, label.c_str());
        const float ph = fs + 6.0f * s;
        ImVec2 a(x, cy - ph * 0.5f), b(x + ts.x + 16.0f * s, cy + ph * 0.5f);
        dl->AddRectFilled(a, b, theme::u32(col, m_mode == Mode::Edit ? 0.16f : 0.22f), ph * 0.5f);
        dl->AddText(bold, fs, ImVec2(x + 8.0f * s, cy - ts.y * 0.5f), theme::u32(m_mode == Mode::Edit ? p.text : col), label.c_str());
        x = b.x + 12.0f * s;
    }
    auto text = [&](const std::string& t, const ImVec4& col) {
        dl->AddText(ImVec2(x, ty), theme::u32(col), t.c_str());
        x += ImGui::CalcTextSize(t.c_str()).x;
    };
    auto sep = [&] {
        x += 10.0f * s;
        dl->AddLine(ImVec2(x, cy - h * 0.25f), ImVec2(x, cy + h * 0.25f), ImGui::GetColorU32(ImGuiCol_Separator));
        x += 11.0f * s;
    };
    // Scene
    {
        const float x0 = x;
        if (icons) text(std::string(ICON_FA_FILE) + "  ", p.textDim);
        text(m_scenePath.empty() ? std::string("Untitled scene") : fs::path(m_scenePath).filename().string(), p.text);
        if (m_dirty) {
            x += 7.0f * s;
            dl->AddCircleFilled(ImVec2(x, cy), 3.5f * s, theme::u32(p.accent));
            x += 5.0f * s;
            text(" unsaved", p.textDim);
        }
        if (ImGui::IsMouseHoveringRect(ImVec2(x0, y0), ImVec2(x, y0 + h)) && !m_scenePath.empty()) ImGui::SetTooltip("%s", m_scenePath.c_str());
    }
    sep();
    // Selection
    {
        const size_t count = selection().size();
        if (icons) text(std::string(ICON_FA_ARROW_POINTER) + "  ", p.textDim);
        if (isSelectedValid()) {
            text(entityLabel(m_selected), p.text);
            if (count > 1) text("  (" + std::to_string(count) + " selected)", p.textDim);
        } else if (count > 0) {
            text(std::to_string(count) + " selected", p.text);
        } else {
            text("Nothing selected", p.textDim);
        }
    }

    // Right side (right to left)
    float rx = wp.x + ws.x - 10.0f * s;
    auto rtext = [&](const std::string& t, const ImVec4& col) {
        rx -= ImGui::CalcTextSize(t.c_str()).x;
        dl->AddText(ImVec2(rx, ty), theme::u32(col), t.c_str());
    };
    auto rsep = [&] {
        rx -= 11.0f * s;
        dl->AddLine(ImVec2(rx, cy - h * 0.25f), ImVec2(rx, cy + h * 0.25f), ImGui::GetColorU32(ImGuiCol_Separator));
        rx -= 10.0f * s;
    };
    // Console counts: warnings and errors since the last Clear; click to open the Console.
    {
        const LogCounts lc = logCounts();
        const float fs = ImGui::GetFontSize();
        char wbuf[32], ebuf[32];
        std::snprintf(wbuf, sizeof(wbuf), "%d", lc.warn);
        std::snprintf(ebuf, sizeof(ebuf), "%d", lc.error);
        const char* wIcon = icons ? ICON_FA_TRIANGLE_EXCLAMATION : "W";
        const char* eIcon = icons ? ICON_FA_CIRCLE_EXCLAMATION : "E";
        const float gap = 5.0f * s, between = 12.0f * s, padX = 7.0f * s;
        const float wW = ImGui::CalcTextSize(wIcon).x + gap + ImGui::CalcTextSize(wbuf).x;
        const float eW = ImGui::CalcTextSize(eIcon).x + gap + ImGui::CalcTextSize(ebuf).x;
        const float x1 = rx + 4.0f * s, x0 = rx - wW - between - eW - padX;
        const ImVec2 a(x0, cy - fs * 0.5f - 3.0f * s), b(x1, cy + fs * 0.5f + 3.0f * s);
        const bool hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(a, b);
        if (hovered) dl->AddRectFilled(a, b, ImGui::GetColorU32(ImGuiCol_ButtonHovered), 4.0f * s);
        const ImVec4 eCol = lc.error > 0 ? p.error : p.textFaint, wCol = lc.warn > 0 ? p.warn : p.textFaint;
        float cx = x0 + padX * 0.5f;
        dl->AddText(ImVec2(cx, ty), theme::u32(wCol), wIcon);
        cx += ImGui::CalcTextSize(wIcon).x + gap;
        dl->AddText(ImVec2(cx, ty), theme::u32(lc.warn > 0 ? p.text : p.textFaint), wbuf);
        cx += ImGui::CalcTextSize(wbuf).x + between;
        dl->AddText(ImVec2(cx, ty), theme::u32(eCol), eIcon);
        cx += ImGui::CalcTextSize(eIcon).x + gap;
        dl->AddText(ImVec2(cx, ty), theme::u32(lc.error > 0 ? p.text : p.textFaint), ebuf);
        if (hovered) {
            ImGui::SetTooltip("%d warning%s, %d error%s in the console\nClick to open the Console  (Ctrl+Shift+C)", lc.warn,
                              lc.warn == 1 ? "" : "s", lc.error, lc.error == 1 ? "" : "s");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) showConsole();
        }
        rx = x0;
    }
    rsep();
    rtext(m_app->gpu().backendName(), p.textDim);
    if (icons) rtext(std::string(ICON_FA_DISPLAY) + "  ", p.textFaint);
    rsep();
    char buf[64];
    const double fps = m_app->timing().fps;
    std::snprintf(buf, sizeof(buf), "%.0f fps  %.1f ms", fps, fps > 0.0 ? 1000.0 / fps : 0.0);
    rtext(buf, p.textDim);
    if (icons) rtext(std::string(ICON_FA_CHART_LINE) + "  ", p.textFaint);
    rsep();
    std::snprintf(buf, sizeof(buf), "%zu entities", world().size());
    rtext(buf, p.textDim);
    if (icons) rtext(std::string(ICON_FA_CUBES) + "  ", p.textFaint);
    if (playing()) {
        // Play frame counter: fixed steps since Play (Step adds one) and the game time.
        rsep();
        const float x1 = rx;
        if (m_timeScale != 1.0f) {
            std::snprintf(buf, sizeof(buf), "   %gx", m_timeScale);
            rtext(buf, p.pause);
        }
        std::snprintf(buf, sizeof(buf), "Frame %llu   %.2f s", static_cast<unsigned long long>(playFrame()), playSeconds());
        rtext(buf, m_mode == Mode::Paused ? p.pause : p.text);
        if (icons) rtext(std::string(ICON_FA_FILM) + "  ", p.textFaint);
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(rx, y0), ImVec2(x1, y0 + h)))
            ImGui::SetTooltip("Fixed simulation steps since Play started (%.0f per second)\nF7 steps one frame", 1.0 / m_app->fixedStep());
    }
    if (m_prefs.autosaveMinutes > 0.0f && m_dirty && !playing()) {
        rsep();
        const int left = static_cast<int>(std::max(0.0f, m_prefs.autosaveMinutes * 60.0f - m_autosaveTimer));
        std::snprintf(buf, sizeof(buf), "autosave in %d:%02d", left / 60, left % 60);
        rtext(buf, p.textFaint);
        if (icons) rtext(std::string(ICON_FA_CLOCK_ROTATE_LEFT) + "  ", p.textFaint);
    }
}

// ---------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------

void Editor::drawNotifications() {
    if (m_toasts.empty()) return;
    const theme::Palette& p = theme::palette();
    const float s = uiScale();
    // Age with a capped step so a long frame (loading, a hitch) doesn't skip the message.
    const double step = std::min(static_cast<double>(ImGui::GetIO().DeltaTime), 1.0 / 30.0);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float statusH = std::round(ImGui::GetFontSize() + 10.0f * s);
    float y = vp->WorkPos.y + vp->WorkSize.y - statusH - 12.0f * s;
    const float x = vp->WorkPos.x + vp->WorkSize.x - 14.0f * s;

    for (auto it = m_toasts.rbegin(); it != m_toasts.rend();) {
        Toast& t = *it;
        t.time = std::max(0.0, t.time) + step;
        const double age = t.time;
        const double life = t.kind == NotifyKind::Error ? 7.0 : t.kind == NotifyKind::Warning ? 5.0 : 3.5;
        if (age > life) {
            it = decltype(it)(m_toasts.erase(std::next(it).base()));
            continue;
        }
        const float alpha = static_cast<float>(std::clamp((life - age) / 0.4, 0.0, 1.0));
        const ImVec4 col = t.kind == NotifyKind::Success ? p.success
                           : t.kind == NotifyKind::Warning ? p.warn
                           : t.kind == NotifyKind::Error   ? p.error
                                                           : p.accent;
        const char* icon = t.kind == NotifyKind::Success ? ICON_FA_CIRCLE_CHECK
                           : t.kind == NotifyKind::Warning ? ICON_FA_TRIANGLE_EXCLAMATION
                           : t.kind == NotifyKind::Error   ? ICON_FA_CIRCLE_XMARK
                                                           : ICON_FA_CIRCLE_INFO;
        ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowSizeConstraints(ImVec2(220.0f * s, 0), ImVec2(460.0f * s, FLT_MAX));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * s, 10.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * s);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));
        char name[32];
        std::snprintf(name, sizeof(name), "##toast%d", t.id);
        ImGui::Begin(name, nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
        // Docked panels bring the dock host to the front when focused; stay above it.
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        ImVec2 wpos = ImGui::GetWindowPos(), wsize = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddRectFilled(wpos, ImVec2(wpos.x + 3.0f * s, wpos.y + wsize.y), theme::u32(col, alpha), 6.0f * s,
                                                  ImDrawFlags_RoundCornersLeft);
        if (theme::fonts().icons) {
            ImGui::TextColored(col, "%s", icon);
            ImGui::SameLine(0, 8.0f * s);
        }
        ImGui::PushTextWrapPos(400.0f * s);
        ImGui::TextUnformatted(t.text.c_str());
        ImGui::PopTextWrapPos();
        y -= wsize.y + 8.0f * s;
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
        ++it;
    }
}

// ---------------------------------------------------------------------------
// Command palette
// ---------------------------------------------------------------------------

namespace {
struct PaletteItem {
    enum Kind { Cmd, Ent, SceneFile, Place } kind = Cmd;
    std::string label, detail, shortcut, id;
    const char* icon = "";
    Entity entity = kNullEntity;
    int score = 0;
    std::vector<int> matched;
    bool enabled = true;
    int order = 0;
};

int historyCallback(ImGuiInputTextCallbackData* data) {
    int* delta = static_cast<int*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        if (data->EventKey == ImGuiKey_UpArrow) *delta -= 1;
        else if (data->EventKey == ImGuiKey_DownArrow) *delta += 1;
    }
    return 0;
}
} // namespace

void Editor::drawCommandPalette() {
    PaletteState& st = m_palette;
    const float s = uiScale();
    if (st.request) {
        st.request = false;
        st.focusInput = true;
        st.selected = 0;
        st.scrollToSelected = true;
        // Scene files in the project (relative paths).
        st.scenes.clear();
        st.placeable.clear();
        std::error_code ec;
        fs::recursive_directory_iterator itDir(m_options.projectDir, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && itDir != end && st.scenes.size() < 1000; itDir.increment(ec)) {
            if (!itDir->is_regular_file(ec)) continue;
            const std::string name = itDir->path().filename().string();
            if (!name.empty() && name[0] == '.') continue;
            const std::string rel = itDir->path().lexically_relative(m_options.projectDir).generic_string();
            if (rel.empty() || rel[0] == '.' || rel.find("/.") != std::string::npos) continue; // .trash, .thumbs
            if (isSceneFile(name)) st.scenes.push_back(rel);
            const AssetKind kind = assetKind(name);
            if (kind == AssetKind::Prefab || kind == AssetKind::Model) st.placeable.push_back(rel);
        }
        std::sort(st.scenes.begin(), st.scenes.end());
        std::sort(st.placeable.begin(), st.placeable.end());
        ImGui::OpenPopup("##CommandPalette");
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float width = std::min(std::round(660.0f * s), vp->WorkSize.x * 0.8f);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * s, 6.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.0f);
    const bool open = ImGui::BeginPopup("##CommandPalette", ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(3);
    if (!open) return;

    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;

    // --- Query field ---
    int delta = 0;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * s, 8.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * s);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
    const char* hint = st.mode == PaletteMode::Commands ? "Type a command..."
                       : st.mode == PaletteMode::Place  ? "Place a prefab or model in the scene..."
                       : st.mode == PaletteMode::Scenes ? "Open a scene by name..."
                       : st.mode == PaletteMode::FindEntity ? "Find an entity: name, t:Type, tag:Tag, layer:Layer"
                                                        : "Go to an entity or scene  (type > for commands)";
    ImVec2 fieldPos = ImGui::GetCursorScreenPos();
    const float iconPad = icons ? ImGui::GetFontSize() + 12.0f * s : 0.0f;
    ImGui::SetCursorScreenPos(ImVec2(fieldPos.x + iconPad, fieldPos.y));
    if (st.focusInput || (!ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left))) ImGui::SetKeyboardFocusHere();
    st.focusInput = false;
    ImGui::SetNextItemWidth(-FLT_MIN);
    std::string before = st.query;
    bool enter = ImGui::InputTextWithHint("##palette_query", hint, &st.query,
                                          ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, historyCallback, &delta);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    if (icons)
        ImGui::GetWindowDrawList()->AddText(ImVec2(fieldPos.x + 8.0f * s, ImGui::GetItemRectMin().y + (ImGui::GetItemRectSize().y - ImGui::GetFontSize()) * 0.5f),
                                            theme::u32(pal.textDim), ICON_FA_MAGNIFYING_GLASS);
    if (st.query != before) {
        st.selected = 0;
        st.scrollToSelected = true;
    }

    // --- Collect items ---
    PaletteMode mode = st.mode;
    std::string query = st.query;
    if (mode != PaletteMode::Commands && !query.empty() && query[0] == '>') {
        mode = PaletteMode::Commands;
        query.erase(0, 1);
    }
    while (!query.empty() && query.front() == ' ') query.erase(query.begin());

    std::vector<PaletteItem> items;
    int order = 0;
    auto consider = [&](PaletteItem item, const std::string& alt = {}) {
        item.order = order++;
        if (query.empty()) {
            items.push_back(std::move(item));
            return;
        }
        std::vector<int> pos;
        // Scattered single-letter matches ("sav" in "Toggle Inspector Panel") are noise.
        const int minScore = static_cast<int>(query.size());
        int sc = fuzzyScore(query, item.label, &pos);
        if (sc < minScore) sc = -1;
        if (sc >= 0) {
            item.score = sc;
            item.matched = std::move(pos);
        } else if (!alt.empty() && (sc = fuzzyScore(query, alt)) >= minScore) {
            item.score = std::max(0, sc - 6);
        } else {
            return;
        }
        items.push_back(std::move(item));
    };

    if (mode == PaletteMode::Commands) {
        // Recently used first when the query is empty.
        std::vector<const Command*> cmds;
        for (const std::string& id : st.recentCommands)
            if (const Command* c = m_commands.find(id); c && c->inPalette) cmds.push_back(c);
        for (const Command& c : m_commands.all())
            if (c.inPalette && std::find(cmds.begin(), cmds.end(), &c) == cmds.end()) cmds.push_back(&c);
        for (const Command* c : cmds) {
            PaletteItem it;
            it.kind = PaletteItem::Cmd;
            it.id = c->id;
            it.label = c->label;
            it.detail = c->category;
            it.shortcut = c->shortcut;
            it.icon = c->icon;
            it.enabled = m_commands.isEnabled(*this, *c);
            if (c->checked && c->checked(*this)) it.detail += "  (on)";
            consider(std::move(it), c->category + " " + c->label);
        }
    } else if (mode == PaletteMode::FindEntity) {
        // The hierarchy's search syntax, over the whole scene, in hierarchy order.
        World& w = world();
        const EntitySearchQuery q = parseEntitySearch(query);
        for (Entity e : hierarchyOrder()) {
            if (!q.empty() && !entityMatches(*this, e, q)) continue;
            PaletteItem it;
            it.kind = PaletteItem::Ent;
            it.entity = e;
            it.label = entityLabel(e);
            it.matched = searchHighlight(q, it.label);
            std::string path;
            for (Entity p = w.parent(e); p != kNullEntity; p = w.parent(p)) path = entityLabel(p) + (path.empty() ? "" : " / ") + path;
            it.detail = path;
            if (const std::string tag = tagOf(e); !tag.empty()) it.detail += (it.detail.empty() ? "" : "   ") + std::string("#") + tag;
            if (const int layer = layerOf(e); layer != 0) it.detail += (it.detail.empty() ? "" : "   ") + std::string("layer ") + layerName(layer);
            it.icon = w.has<PointLightComponent>(e) ? ICON_FA_LIGHTBULB : w.has<MeshRenderer>(e) ? ICON_FA_CUBE : ICON_FA_CIRCLE_DOT;
            it.order = order++;
            items.push_back(std::move(it));
        }
    } else if (mode == PaletteMode::Place) {
        for (const std::string& rel : st.placeable) {
            PaletteItem it;
            it.kind = PaletteItem::Place;
            fs::path p(rel);
            const bool prefab = assetKind(p.filename().string()) == AssetKind::Prefab;
            it.label = p.filename().string();
            if (prefab && it.label.size() > std::strlen(kPrefabExtension)) it.label.resize(it.label.size() - std::strlen(kPrefabExtension));
            it.detail = (prefab ? "Prefab" : "Model") + std::string(p.has_parent_path() ? "  " + p.parent_path().generic_string() : "");
            it.id = rel;
            it.icon = prefab ? ICON_FA_CUBES : ICON_FA_CUBE;
            it.enabled = !playing();
            consider(std::move(it), rel);
        }
    } else {
        if (mode == PaletteMode::GoTo) {
            World& w = world();
            for (auto [e, t] : w.view<Transform>().each()) {
                (void)t;
                if (w.pendingDestroy(e)) continue;
                PaletteItem it;
                it.kind = PaletteItem::Ent;
                it.entity = e;
                it.label = entityLabel(e);
                std::string path;
                for (Entity p = w.parent(e); p != kNullEntity; p = w.parent(p)) path = entityLabel(p) + (path.empty() ? "" : " / ") + path;
                it.detail = path.empty() ? "Entity" : path;
                it.icon = w.has<PointLightComponent>(e) ? ICON_FA_LIGHTBULB : w.has<MeshRenderer>(e) ? ICON_FA_CUBE : ICON_FA_CIRCLE_DOT;
                consider(std::move(it));
            }
            // Hierarchy-like order: by parent path, then name (the ECS order is arbitrary).
            std::stable_sort(items.begin(), items.end(), [](const PaletteItem& a, const PaletteItem& b) {
                const std::string ka = (a.detail == "Entity" ? std::string() : a.detail + " / ") + a.label;
                const std::string kb = (b.detail == "Entity" ? std::string() : b.detail + " / ") + b.label;
                return lowerCopy(ka) < lowerCopy(kb);
            });
        }
        for (const std::string& rel : st.scenes) {
            PaletteItem it;
            it.kind = PaletteItem::SceneFile;
            fs::path p(rel);
            it.label = p.filename().string();
            it.detail = p.parent_path().generic_string();
            it.id = rel;
            it.icon = ICON_FA_FILE;
            it.enabled = !playing();
            if (resolvePath(rel) == m_scenePath) it.detail += it.detail.empty() ? "open" : "  (open)";
            consider(std::move(it), rel);
        }
    }
    if (!query.empty() && mode != PaletteMode::FindEntity)
        std::stable_sort(items.begin(), items.end(), [](const PaletteItem& a, const PaletteItem& b) {
            if (a.enabled != b.enabled) return a.enabled;
            return a.score > b.score;
        });
    const int count = static_cast<int>(items.size());
    if (delta != 0 && count > 0) {
        st.selected = (st.selected + delta % count + count) % count;
        st.scrollToSelected = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown) && count > 0) { st.selected = std::min(count - 1, st.selected + 10); st.scrollToSelected = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp) && count > 0) { st.selected = std::max(0, st.selected - 10); st.scrollToSelected = true; }
    st.selected = count > 0 ? std::clamp(st.selected, 0, count - 1) : 0;

    // --- Results ---
    int chosen = -1;
    const float rowH = std::round(ImGui::GetFontSize() + 12.0f * s);
    const int visibleRows = std::clamp(count, 1, 12);
    ImGui::Dummy(ImVec2(0, 2.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * s);
    ImGui::BeginChild("##palette_results", ImVec2(0, rowH * static_cast<float>(visibleRows)), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoNav);
    if (count == 0) {
        ImGui::SetCursorPos(ImVec2(12.0f * s, (rowH - ImGui::GetFontSize()) * 0.5f));
        ImGui::TextDisabled("No matches");
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGuiListClipper clipper;
    clipper.Begin(count, rowH);
    if (st.scrollToSelected && count > 0) clipper.IncludeItemByIndex(st.selected);
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const PaletteItem& it = items[static_cast<size_t>(i)];
            ImGui::PushID(i);
            const ImVec2 rmin = ImGui::GetCursorScreenPos();
            const bool sel = i == st.selected;
            ImGui::PushStyleColor(ImGuiCol_Header, theme::mix(pal.accent, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg), 0.55f));
            if (ImGui::Selectable("##row", sel, ImGuiSelectableFlags_None, ImVec2(0, rowH))) chosen = i;
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f)) st.selected = i;
            if (sel && st.scrollToSelected) {
                ImGui::SetScrollHereY(0.5f);
                st.scrollToSelected = false;
            }
            const float rw = ImGui::GetContentRegionMax().x;
            const float cy = rmin.y + rowH * 0.5f;
            const float ty = cy - ImGui::GetFontSize() * 0.5f;
            const float alpha = it.enabled ? 1.0f : 0.45f;
            float x = rmin.x + 10.0f * s;
            if (icons && it.icon && *it.icon) {
                const ImVec4 ic = sel ? pal.text : pal.textDim;
                dl->AddText(ImVec2(x, ty), theme::u32(ic, alpha), it.icon);
            }
            if (icons) x += ImGui::GetFontSize() * 1.15f + 8.0f * s;
            const ImVec4 hi = sel ? theme::mix(pal.accent, ImVec4(1, 1, 1, 1), 0.75f) : pal.accentActive;
            drawHighlighted(dl, ImVec2(x, ty), it.label, it.matched, theme::u32(pal.text, alpha), theme::u32(hi, alpha));
            x += ImGui::CalcTextSize(it.label.c_str()).x + 10.0f * s;
            float right = rmin.x + rw - 10.0f * s;
            if (!it.shortcut.empty()) {
                const float cw = capsWidth(it.shortcut);
                right -= cw;
                drawCaps(dl, right, cy, it.shortcut, alpha);
                right -= 12.0f * s;
            }
            if (!it.detail.empty()) {
                ImVec2 ds = ImGui::CalcTextSize(it.detail.c_str());
                if (it.kind == PaletteItem::Cmd) {
                    // Category on the right, before the shortcut.
                    if (right - ds.x > x) dl->AddText(ImVec2(right - ds.x, ty), theme::u32(sel ? pal.textDim : pal.textFaint, alpha), it.detail.c_str());
                } else if (x + ds.x < right) {
                    dl->AddText(ImVec2(x, ty), theme::u32(sel ? pal.textDim : pal.textFaint, alpha), it.detail.c_str());
                }
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    // --- Footer ---
    ImGui::Separator();
    {
        ImGui::Dummy(ImVec2(0, 1.0f * s));
        const ImVec2 fp = ImGui::GetCursorScreenPos();
        const float fh = ImGui::GetFontSize() + 6.0f * s;
        ImDrawList* wdl = ImGui::GetWindowDrawList();
        float x = fp.x + 6.0f * s;
        const float cy = fp.y + fh * 0.5f;
        auto hintItem = [&](const char* keys, const char* what) {
            drawCaps(wdl, x, cy, keys);
            x += capsWidth(keys) + 6.0f * s;
            const float fsz = ImGui::GetFontSize() * kCapScale;
            wdl->AddText(ImGui::GetFont(), fsz, ImVec2(x, cy - fsz * 0.5f), theme::u32(pal.textDim), what);
            x += ImGui::GetFont()->CalcTextSizeA(fsz, FLT_MAX, 0, what).x + 16.0f * s;
        };
        hintItem("Up / Down", "navigate");
        hintItem("Enter", mode == PaletteMode::FindEntity ? "select" : "run");
        if (mode == PaletteMode::FindEntity) hintItem("Ctrl+Enter", "select all");
        hintItem("Esc", "close");
        const char* modeName = mode == PaletteMode::Commands     ? "Commands"
                               : mode == PaletteMode::Scenes     ? "Scenes"
                               : mode == PaletteMode::Place      ? "Place"
                               : mode == PaletteMode::FindEntity ? "Entities"
                                                                 : "Go to";
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s  %d", modeName, count);
        const float fsz = ImGui::GetFontSize() * kCapScale;
        const float bw = ImGui::GetFont()->CalcTextSizeA(fsz, FLT_MAX, 0, buf).x;
        wdl->AddText(ImGui::GetFont(), fsz, ImVec2(fp.x + ImGui::GetContentRegionAvail().x - bw - 6.0f * s, cy - fsz * 0.5f),
                     theme::u32(pal.textFaint), buf);
        ImGui::Dummy(ImVec2(0, fh));
    }

    if (enter || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) chosen = st.selected;
    bool close = ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (mode == PaletteMode::FindEntity && chosen >= 0 && ImGui::GetIO().KeyCtrl && count > 0) {
        // Ctrl+Enter: every entity listed.
        std::vector<Entity> all;
        for (const PaletteItem& it : items) all.push_back(it.entity);
        setSelection(all, items[static_cast<size_t>(std::clamp(st.selected, 0, count - 1))].entity);
        focusSelection();
        chosen = -1;
        close = true;
    }
    std::string runId;
    Entity goTo = kNullEntity;
    std::string openPath, placePath;
    if (chosen >= 0 && chosen < count) {
        const PaletteItem& it = items[static_cast<size_t>(chosen)];
        if (it.enabled) {
            close = true;
            if (it.kind == PaletteItem::Cmd) runId = it.id;
            else if (it.kind == PaletteItem::Ent) goTo = it.entity;
            else if (it.kind == PaletteItem::Place) placePath = it.id;
            else openPath = it.id;
        } else {
            st.focusInput = true;
        }
    }
    if (close) {
        st.query.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();

    if (!runId.empty()) {
        auto& recent = st.recentCommands;
        recent.erase(std::remove(recent.begin(), recent.end(), runId), recent.end());
        recent.insert(recent.begin(), runId);
        if (recent.size() > 8) recent.resize(8);
        runCommand(runId);
    }
    if (goTo != kNullEntity && world().valid(goTo)) {
        select(goTo);
        focus(goTo);
    }
    if (!openPath.empty()) openScene(openPath);
    if (!placePath.empty()) {
        if (const Entity placed = placeAsset(placePath); placed != kNullEntity) focus(placed);
    }
}

// ---------------------------------------------------------------------------
// Preferences window
// ---------------------------------------------------------------------------

void Editor::drawPreferences() {
    if (!m_showPrefs) return;
    const float s = uiScale();
    const theme::Palette& pal = theme::palette();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::round(700.0f * s), std::round(470.0f * s)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.45f),
                            ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin(theme::fonts().icons ? ICON_FA_GEAR " Preferences###Preferences" : "Preferences###Preferences", &m_showPrefs,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
        ImGui::End();
        return;
    }
    static int section = 0;
    const char* sections[][2] = {{ICON_FA_PALETTE, "Interface"}, {ICON_FA_FLOPPY_DISK, "Editor"}, {ICON_FA_VIDEO, "Viewport"},
                                 {ICON_FA_KEYBOARD, "Keyboard"}};
    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y + 4.0f * s;

    // Section list
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f * s);
    ImGui::BeginChild("##sections", ImVec2(std::round(170.0f * s), -footer), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    for (int i = 0; i < 4; ++i) {
        std::string l = theme::label(sections[i][0], sections[i][1]);
        if (ImGui::Selectable(l.c_str(), section == i, 0, ImVec2(0, ImGui::GetFrameHeight()))) section = i;
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 12.0f * s);

    bool changed = false; // save the prefs
    ImGui::BeginChild("##page", ImVec2(0, -footer));
    ImGui::PushFont(theme::fonts().bold, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(sections[section][1]);
    ImGui::PopFont();
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 4.0f * s));

    auto beginRows = [&] {
        return ImGui::BeginTable("##rows", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX);
    };
    auto note = [&](const char* text) {
        ImGui::PushStyleColor(ImGuiCol_Text, pal.textFaint);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 4.0f * s));
    };
    auto row = [&](const char* name, const char* help = nullptr) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        if (help && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", help);
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };

    if (section == 0 && beginRows()) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::round(150.0f * s));
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);

        row("Theme");
        {
            int t = static_cast<int>(m_prefs.theme);
            const char* names[2] = {"Dark", "Light"};
            const char* ic[2] = {ICON_FA_MOON, ICON_FA_SUN};
            for (int i = 0; i < 2; ++i) {
                if (i) ImGui::SameLine(0, 4.0f * s);
                const bool on = t == i;
                if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
                if (ImGui::Button(theme::label(ic[i], names[i]).c_str(), ImVec2(std::round(110.0f * s), 0)) && !on) {
                    m_prefs.theme = static_cast<ThemeKind>(i);
                    applyPrefs();
                    changed = true;
                }
                if (on) ImGui::PopStyleColor();
            }
            note("Colours of panels, text and widgets.");
        }

        row("UI scale", "Scales text and spacing (on top of the display scale). Applies when you let go.");
        {
            static float pending = 0.0f;
            if (!ImGui::IsAnyItemActive() || pending <= 0.0f) pending = m_prefs.uiScale * 100.0f;
            ImGui::SetNextItemWidth(std::round(180.0f * s));
            ImGui::SliderFloat("##scale", &pending, 75.0f, 200.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                m_prefs.uiScale = std::round(pending / 5.0f) * 0.05f;
                applyPrefs();
                changed = true;
            }
            const float steps[] = {1.0f, 1.25f, 1.5f};
            for (float v : steps) {
                ImGui::SameLine(0, 4.0f * s);
                char b[16];
                std::snprintf(b, sizeof(b), "%.0f%%", v * 100.0f);
                if (ImGui::Button(b) && m_prefs.uiScale != v) {
                    m_prefs.uiScale = v;
                    applyPrefs();
                    changed = true;
                }
            }
            note("Text and spacing, on top of the display's scale. Applies when the slider is released.");
        }

        row("Accent colour", "Selection, active tabs, toggles and sliders");
        {
            if (ImGui::ColorEdit3("##accent", m_prefs.accent, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) applyPrefs();
            if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
            const float presets[][3] = {{0.26f, 0.53f, 0.96f}, {0.16f, 0.71f, 0.69f}, {0.55f, 0.42f, 0.95f},
                                        {0.95f, 0.55f, 0.18f}, {0.30f, 0.72f, 0.38f}, {0.92f, 0.36f, 0.55f}};
            for (int i = 0; i < 6; ++i) {
                ImGui::SameLine(0, 6.0f * s);
                ImGui::PushID(i);
                ImVec4 c(presets[i][0], presets[i][1], presets[i][2], 1.0f);
                const float sw = std::round(ImGui::GetFrameHeight() * 0.8f);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - sw) * 0.5f);
                if (ImGui::ColorButton("##preset", c, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder, ImVec2(sw, sw))) {
                    std::copy(std::begin(presets[i]), std::end(presets[i]), m_prefs.accent);
                    applyPrefs();
                    changed = true;
                }
                const bool current = std::equal(std::begin(presets[i]), std::end(presets[i]), m_prefs.accent);
                if (current) {
                    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
                    ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x - 2.5f * s, a.y - 2.5f * s), ImVec2(b.x + 2.5f * s, b.y + 2.5f * s),
                                                        theme::u32(pal.text), 4.0f * s, 0, 1.5f * s);
                }
                ImGui::PopID();
            }
            note("Selection, active tabs, toggles, sliders and focus rings.");
        }

        row("Play mode tint", "Tint the editor's frame while the game is playing, so edits that will be lost stand out");
        {
            if (ImGui::Checkbox("##tint", &m_prefs.playModeTint)) changed = true;
            ImGui::SameLine(0, 10.0f * s);
            ImGui::BeginDisabled(!m_prefs.playModeTint);
            ImGui::ColorEdit3("##tintcolor", m_prefs.playTint, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
            ImGui::EndDisabled();
            note("Tints the menu bar, toolbar, tabs and panels, and frames the viewport in this colour while playing, so changes that will be thrown away on Stop stand out.");
        }
        ImGui::EndTable();
    } else if (section == 1 && beginRows()) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::round(150.0f * s));
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        row("Autosave every", "While the scene has unsaved changes, write a backup next to it. 0 turns autosave off.");
        ImGui::SetNextItemWidth(std::round(180.0f * s));
        ImGui::SliderFloat("##autosave", &m_prefs.autosaveMinutes, 0.0f, 30.0f,
                           m_prefs.autosaveMinutes <= 0.0f ? "Off" : "%.0f min", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            m_prefs.autosaveMinutes = std::round(m_prefs.autosaveMinutes);
            changed = true;
        }
        row("Backup file");
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", fs::path(autosavePath()).filename().string().c_str());
        ImGui::TextDisabled("Written next to the scene; the scene file itself is never overwritten. Removed after a successful save.");
        ImGui::PopTextWrapPos();
        row("Script editor", "Command that opens a script; {file} and {line} are replaced. Empty: the system's default app.");
        {
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##exteditor", "System default (e.g. code -g {file}:{line})", &m_prefs.externalEditor);
            if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
            const char* presets[][2] = {{"VS Code", "code -g {file}:{line}"}, {"Sublime", "subl {file}:{line}"}, {"Default", ""}};
            for (int i = 0; i < 3; ++i) {
                if (i) ImGui::SameLine(0, 4.0f * s);
                if (ImGui::SmallButton(presets[i][0])) {
                    m_prefs.externalEditor = presets[i][1];
                    changed = true;
                }
            }
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Opens .luau files (Open in the Script inspector, double-click in Assets, file:line links in the Console).");
            ImGui::PopTextWrapPos();
        }
        row("Recent scenes");
        ImGui::Text("%zu", m_prefs.recentScenes.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) {
            m_prefs.recentScenes.clear();
            changed = true;
        }
        ImGui::EndTable();
    } else if (section == 2 && beginRows()) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::round(150.0f * s));
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        row("Fly speed", "Default camera speed while flying (RMB + WASD). The mouse wheel changes it while flying.");
        ImGui::SetNextItemWidth(std::round(180.0f * s));
        if (ImGui::DragFloat("##fly", &m_prefs.flySpeed, 0.1f, 0.5f, 200.0f, "%.1f m/s", ImGuiSliderFlags_AlwaysClamp)) m_view.moveSpeed = m_prefs.flySpeed;
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        row("Current speed");
        ImGui::TextDisabled("%.1f m/s", m_view.moveSpeed);
        ImGui::EndTable();
    } else if (section == 3) {
        ImGui::TextWrapped("Every editor command, its shortcut and the command palette.");
        ImGui::Dummy(ImVec2(0, 4.0f * s));
        if (ImGui::Button(theme::label(ICON_FA_KEYBOARD, "Show Keyboard Shortcuts").c_str())) showShortcuts(true);
        ImGui::SameLine();
        if (ImGui::Button(theme::label(ICON_FA_MAGNIFYING_GLASS, "Command Palette").c_str())) openCommandPalette(PaletteMode::Commands);
    }
    ImGui::EndChild();

    // Footer
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(pal.textFaint, "%s", m_prefsPath.c_str());
    const float bw = ImGui::CalcTextSize("Restore Defaults").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SameLine(ImGui::GetContentRegionMax().x - bw);
    if (ImGui::Button("Restore Defaults")) {
        EditorPrefs defaults;
        defaults.recentScenes = m_prefs.recentScenes;
        defaults.layoutVersion = m_prefs.layoutVersion;
        m_prefs = defaults;
        m_view.moveSpeed = m_prefs.flySpeed;
        applyPrefs();
        changed = true;
    }
    if (changed) savePrefs();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Keyboard shortcuts window
// ---------------------------------------------------------------------------

void Editor::drawShortcuts() {
    if (!m_showShortcuts) return;
    const float s = uiScale();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::round(560.0f * s), std::round(600.0f * s)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_FirstUseEver,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin(theme::fonts().icons ? ICON_FA_KEYBOARD " Keyboard Shortcuts###Shortcuts" : "Keyboard Shortcuts###Shortcuts",
                      &m_showShortcuts, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    static std::string filter;
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", theme::fonts().icons ? ICON_FA_MAGNIFYING_GLASS "  Filter" : "Filter", &filter);
    ImGui::Dummy(ImVec2(0, 2.0f * s));

    struct Row {
        std::string category, action, keys;
    };
    std::vector<Row> rows;
    for (const Command& c : m_commands.all())
        if (!c.shortcut.empty()) rows.push_back({c.category, c.label, c.shortcut});
    const Row viewport[] = {
        {"Viewport", "Fly camera", "RMB + W / A / S / D / Q / E"},
        {"Viewport", "Fly faster", "Shift"},
        {"Viewport", "Change fly speed", "RMB + Wheel"},
        {"Viewport", "Orbit", "Alt + LMB"},
        {"Viewport", "Pan", "MMB"},
        {"Viewport", "Zoom", "Wheel"},
        {"Viewport", "Select / cycle overlapping", "LMB"},
        {"Viewport", "Add to / remove from selection", "Ctrl / Shift + LMB"},
        {"Viewport", "Box select", "LMB drag"},
        {"Viewport", "Front / right / top view", "Num 1 / Num 3 / Num 7"},
        {"Viewport", "Back / left / bottom view", "Ctrl + Num 1 / 3 / 7"},
        {"Viewport", "Orthographic on / off", "Num 5"},
        {"Viewport", "Save / go to camera bookmark", "Ctrl+1..9 / 1..9"},
        {"Viewport", "Snap to surface while moving", "Ctrl+Shift + drag"},
        {"Viewport", "Vertex snap while moving (nearest vertex to the one under the cursor)", "Hold V + drag"},
        {"Viewport", "Test path tool: place start / end", "LMB / Shift + LMB"},
        {"Hierarchy", "Select a range", "Shift + LMB"},
        {"Hierarchy", "Rename", "F2"},
        {"Hierarchy", "Parent / reorder", "Drag and drop"},
        {"Hierarchy", "Search (name, t:Type, tag:, layer:)", "Ctrl+F"},
        {"Hierarchy", "Select every search match", "Ctrl+A"},
        {"Scene Tabs", "Close a tab", "MMB on the tab"},
        {"Scene Tabs", "Reorder tabs", "Drag a tab"},
        {"Profiler", "Previous / next frame", "Left / Right"},
        {"Viewport", "Invert snapping while dragging", "Ctrl"},
        {"Play", "Give the mouse back to the editor", "Shift+F1"},
    };
    rows.insert(rows.end(), std::begin(viewport), std::end(viewport));
    // Group by category, keeping first-seen order.
    std::vector<std::string> cats;
    for (const Row& r : rows)
        if (std::find(cats.begin(), cats.end(), r.category) == cats.end()) cats.push_back(r.category);

    const std::string needle = lowerCopy(filter);
    ImGui::BeginChild("##list");
    for (const std::string& cat : cats) {
        bool any = false;
        for (const Row& r : rows)
            if (r.category == cat && (needle.empty() || lowerCopy(r.action + " " + r.keys + " " + r.category).find(needle) != std::string::npos))
                any = true;
        if (!any) continue;
        ImGui::PushFont(theme::fonts().bold, 0.0f);
        ImGui::SeparatorText(cat.c_str());
        ImGui::PopFont();
        if (ImGui::BeginTable(cat.c_str(), 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
            ImGui::TableSetupColumn("action", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("keys", ImGuiTableColumnFlags_WidthFixed, std::round(220.0f * s));
            for (const Row& r : rows) {
                if (r.category != cat) continue;
                if (!needle.empty() && lowerCopy(r.action + " " + r.keys + " " + r.category).find(needle) == std::string::npos) continue;
                ImGui::TableNextRow(0, ImGui::GetFrameHeight());
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(r.action.c_str());
                ImGui::TableSetColumnIndex(1);
                ImVec2 pos = ImGui::GetCursorScreenPos();
                const float h = ImGui::GetFrameHeight();
                const float w = ImGui::GetContentRegionAvail().x;
                drawCaps(ImGui::GetWindowDrawList(), pos.x + w - capsWidth(r.keys), pos.y + h * 0.5f, r.keys);
                ImGui::Dummy(ImVec2(w, h));
            }
            ImGui::EndTable();
        }
        ImGui::Dummy(ImVec2(0, 4.0f * s));
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace sd::editor
