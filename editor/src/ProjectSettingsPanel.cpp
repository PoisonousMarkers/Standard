#include "ProjectSettingsPanel.h"
#include "Editor.h"
#include "Theme.h"
#include "scene/SettingsReflection.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

std::string projectJson(const ProjectSettings& p) {
    nlohmann::ordered_json j;
    p.toJson(j);
    return j.dump();
}

// "Press to bind" state.
struct Capture {
    bool active = false;
    bool openPopup = false;
    std::string action;
};
Capture& capture() {
    static Capture c;
    return c;
}

const char* bindingIcon(const InputBinding& b) {
    switch (b.kind) {
    case InputBinding::Kind::Key: return ICON_FA_KEYBOARD;
    case InputBinding::Kind::Mouse: return ICON_FA_COMPUTER_MOUSE;
    case InputBinding::Kind::Gamepad: return ICON_FA_GAMEPAD;
    }
    return ICON_FA_KEYBOARD;
}

void addBinding(Editor& ed, const std::string& action, InputBinding b) {
    InputAction* a = ed.project().input.find(action);
    if (!a) return;
    if (std::find(a->bindings.begin(), a->bindings.end(), b) != a->bindings.end()) {
        ed.notify("'" + action + "' already has " + b.displayName(), NotifyKind::Info);
        return;
    }
    a->bindings.push_back(b);
    ed.projectChanged();
    SD_INFO("Input: bound {} to '{}'", b.toString(), action);
}

constexpr const char* kSections[] = {"General", "Input", "Physics", "Tags", "Rendering"};
constexpr const char* kSectionIcons[] = {ICON_FA_GEAR, ICON_FA_GAMEPAD, ICON_FA_WEIGHT_HANGING, ICON_FA_TAGS, ICON_FA_IMAGE};
constexpr const char* kSectionNotes[] = {
    "The project's name and the scene a built game opens first.",
    ("Named actions bound to keys, mouse buttons and gamepad buttons. Game code asks "
     "app().inputMap().pressed(\"jump\", app().input()) instead of checking keys."),
    "Gravity, the fixed simulation rate and which physics layers collide (RigidBody / CharacterController layer bits).",
    ("The tags the inspector offers for entities (any text works as a tag). Games find tagged "
     "entities with world().findAllByTag(\"Enemy\"). An entity's Layer is one of the physics layers."),
    "The render settings a built game starts with. The editor's Render panel stays per machine.",
};

std::vector<std::string> projectScenes(const std::string& dir) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const std::string name = it->path().filename().string();
        if (name.size() > 11 && name.compare(name.size() - 11, 11, ".scene.json") == 0 && name.find(".autosave.") == std::string::npos)
            out.push_back(it->path().lexically_relative(dir).generic_string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// Editor: the project file
// ---------------------------------------------------------------------------

std::string Editor::projectPath() const { return ProjectSettings::pathIn(m_options.projectDir); }

bool Editor::reloadProject() {
    ProjectSettings p;
    std::vector<std::string> errors;
    const bool loaded = p.load(projectPath(), &errors);
    for (const std::string& e : errors) SD_WARN("Project settings: {}", e);
    if (!loaded) {
        // No project.json yet: defaults named after the folder; the render defaults start
        // from what the renderer uses now. Nothing is written until something changes.
        p.name = fs::path(m_options.projectDir).parent_path().filename().string();
        if (m_app) p.render = m_app->renderer().settings();
    }
    m_project = p;
    m_projectSaved = loaded ? projectJson(m_project) : std::string();
    if (!loaded) m_projectSaved = projectJson(m_project); // defaults aren't "unsaved changes"
    m_projectSaveTimer = -1.0f;
    if (m_app) m_app->applyProjectSettings(m_project);
    SD_INFO("Project settings: {} ({}; {} input actions)", projectPath(), loaded ? "loaded" : "defaults, no file yet",
            m_project.input.actions().size());
    return loaded;
}

bool Editor::projectDirty() const { return projectJson(m_project) != m_projectSaved; }

bool Editor::saveProject() {
    m_projectSaveTimer = -1.0f;
    if (!m_project.save(projectPath())) {
        notify("Could not write " + projectPath(), NotifyKind::Error);
        return false;
    }
    m_projectSaved = projectJson(m_project);
    SD_INFO("Saved project settings to {}", projectPath());
    return true;
}

void Editor::projectChanged(bool render) {
    ProjectSettings applied = m_project;
    if (!render && m_app) applied.render = m_app->renderer().settings(); // keep the view's own settings
    if (m_app) m_app->applyProjectSettings(applied);
    m_projectSaveTimer = 0.6f; // saved shortly after the last change (drags make many)
}

void Editor::updateProjectAutosave(float dt) {
    if (m_projectSaveTimer < 0.0f) return;
    m_projectSaveTimer -= dt;
    if (m_projectSaveTimer <= 0.0f && !ImGui::IsAnyItemActive()) saveProject();
}

void Editor::showProjectSettings(bool show, const std::string& section) {
    m_showProject = show;
    if (!section.empty()) m_projectSection = section;
    if (show && ImGui::GetCurrentContext() && ImGui::GetCurrentContext()->WithinFrameScope) ImGui::SetWindowFocus(kProjectWindow);
}

// ---------------------------------------------------------------------------
// Press to bind
// ---------------------------------------------------------------------------

void beginBindCapture(Editor& ed, const std::string& action) {
    if (!ed.project().input.find(action)) return;
    capture() = {true, true, action};
}

bool bindCaptureActive() { return capture().active; }

void cancelBindCapture() { capture().active = false; }

bool bindCaptureEvent(Editor& ed, const SDL_Event& ev) {
    Capture& c = capture();
    if (!c.active) return false;
    if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
        c.active = false;
        if (ev.key.scancode != SDL_SCANCODE_ESCAPE) addBinding(ed, c.action, InputBinding::key(ev.key.scancode));
        return true;
    }
    if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        c.active = false;
        addBinding(ed, c.action, InputBinding::gamepad(ev.gbutton.button));
        return true;
    }
    return false; // mouse buttons: clicked inside the capture box (drawProjectSettings)
}

// ---------------------------------------------------------------------------
// Window
// ---------------------------------------------------------------------------

namespace {

void sectionGeneral(Editor& ed) {
    ProjectSettings& p = ed.project();
    const float s = uiScale();
    static std::vector<std::string> scenes;
    if (ImGui::IsWindowAppearing() || scenes.empty()) scenes = projectScenes(ed.projectDir());
    if (!ImGui::BeginTable("##general", 2, ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::round(130.0f * s));
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    auto row = [](const char* name, const char* tip) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        ImGui::SetItemTooltip("%s", tip);
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-FLT_MIN);
    };
    row("Name", "Shown in the editor's title and a built game's window");
    if (ImGui::InputText("##name", &p.name)) ed.projectChanged();
    row("Startup scene", "The scene a built game opens first (project-relative)");
    ImGui::SetNextItemWidth(-std::round(150.0f * s));
    if (ImGui::BeginCombo("##startup", p.startupScene.empty() ? "(none)" : p.startupScene.c_str())) {
        if (ImGui::Selectable("(none)", p.startupScene.empty())) {
            p.startupScene.clear();
            ed.projectChanged();
        }
        for (const std::string& sc : scenes)
            if (ImGui::Selectable(sc.c_str(), sc == p.startupScene)) {
                p.startupScene = sc;
                ed.projectChanged();
            }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    const std::string current = ed.assetRelative(ed.scenePath());
    ImGui::BeginDisabled(current.empty() || current == p.startupScene);
    if (ImGui::Button("Use Open Scene", ImVec2(-FLT_MIN, 0))) {
        p.startupScene = current;
        ed.projectChanged();
    }
    ImGui::EndDisabled();
    row("Project folder", "Where scenes, data/ and project.json live");
    ImGui::TextDisabled("%s", ed.projectDir().c_str());
    row("Settings file", "Written a moment after each change");
    ImGui::TextDisabled("%s", ed.projectPath().c_str());
    ImGui::EndTable();
}

void sectionInput(Editor& ed) {
    ProjectSettings& p = ed.project();
    const float s = uiScale();
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    static std::string filter;
    if (ImGui::Button(theme::label(ICON_FA_PLUS, "Add Action").c_str())) {
        std::string name = "new_action";
        for (int i = 2; p.input.find(name); ++i) name = "new_action_" + std::to_string(i);
        p.input.add(name);
        ed.projectChanged();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", icons ? ICON_FA_MAGNIFYING_GLASS "  Filter actions" : "Filter actions", &filter);
    ImGui::Spacing();

    std::string removeAction;
    if (ImGui::BeginTable("##actions", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, std::round(170.0f * s));
        ImGui::TableSetupColumn("Bindings", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##del", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        ImGui::TableHeadersRow();
        std::vector<InputAction>& actions = p.input.actions();
        for (size_t ai = 0; ai < actions.size(); ++ai) {
            InputAction& a = actions[ai];
            if (!filter.empty() && a.name.find(filter) == std::string::npos) continue;
            ImGui::PushID(static_cast<int>(ai));
            ImGui::TableNextRow(0, ImGui::GetFrameHeight() + 6.0f * s);
            ImGui::TableSetColumnIndex(0);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.0f * s);
            // Rename on Enter / focus loss; empty or duplicate names are refused.
            static int renaming = -1;
            static std::string renameBuf;
            std::string shown = a.name;
            std::string& text = renaming == static_cast<int>(ai) ? renameBuf : shown;
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputText("##name", &text);
            if (ImGui::IsItemActivated()) {
                renaming = static_cast<int>(ai);
                renameBuf = a.name;
            }
            if (ImGui::IsItemDeactivated()) {
                const std::string name = renameBuf;
                renaming = -1;
                if (!name.empty() && name != a.name && !p.input.find(name)) {
                    a.name = name;
                    ed.projectChanged();
                } else if (name != a.name) {
                    ed.notify(name.empty() ? "An action needs a name" : "There is already an action named '" + name + "'", NotifyKind::Warning);
                }
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.0f * s);
            int removeBinding = -1;
            for (size_t bi = 0; bi < a.bindings.size(); ++bi) {
                const InputBinding& b = a.bindings[bi];
                ImGui::PushID(static_cast<int>(bi));
                std::string chip = icons ? std::string(bindingIcon(b)) + "  " + b.displayName() : b.displayName();
                ImGui::PushStyleColor(ImGuiCol_Button, theme::mix(ImGui::GetStyleColorVec4(ImGuiCol_FrameBg), pal.accent, 0.18f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * s);
                if (ImGui::Button(chip.c_str())) removeBinding = static_cast<int>(bi);
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::SetItemTooltip("%s\nClick to remove", b.toString().c_str());
                ImGui::SameLine(0, 4.0f * s);
                ImGui::PopID();
            }
            if (ImGui::Button(icons ? ICON_FA_PLUS "##bind" : "+##bind")) beginBindCapture(ed, a.name);
            ImGui::SetItemTooltip("Add a binding: press a key, a gamepad button or click a mouse button");
            if (a.bindings.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("no bindings");
            }
            if (removeBinding >= 0) {
                a.bindings.erase(a.bindings.begin() + removeBinding);
                ed.projectChanged();
            }
            ImGui::TableSetColumnIndex(2);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.0f * s);
            if (ImGui::Button(icons ? ICON_FA_TRASH_CAN : "x")) removeAction = a.name;
            ImGui::SetItemTooltip("Remove the action");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (p.input.actions().empty()) ImGui::TextDisabled("No actions yet. Add one, then bind keys to it.");
    if (!removeAction.empty()) {
        p.input.remove(removeAction);
        ed.projectChanged();
    }

    // Press-to-bind popup.
    Capture& c = capture();
    if (c.openPopup) {
        ImGui::OpenPopup("Bind Input");
        c.openPopup = false;
    }
    ImGui::SetNextWindowSize(ImVec2(std::round(360.0f * s), 0));
    if (ImGui::BeginPopupModal("Bind Input", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        if (!c.active) ImGui::CloseCurrentPopup();
        ImGui::Text("Binding '%s'", c.action.c_str());
        ImGui::TextDisabled("Press a key or a gamepad button. Esc cancels.");
        ImGui::Spacing();
        // Mouse buttons: click inside the box.
        const ImVec2 box(ImGui::GetContentRegionAvail().x, std::round(70.0f * s));
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##mousebox", box, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + box.x, a.y + box.y), ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 6.0f * s);
        const float t = static_cast<float>(ImGui::GetTime());
        dl->AddRect(a, ImVec2(a.x + box.x, a.y + box.y), theme::u32(pal.accent, 0.55f + 0.45f * std::sin(t * 4.0f)), 6.0f * s, 0, 1.5f * s);
        const char* hint = icons ? ICON_FA_COMPUTER_MOUSE "  or click here with a mouse button" : "or click here with a mouse button";
        const ImVec2 ts = ImGui::CalcTextSize(hint);
        dl->AddText(ImVec2(a.x + (box.x - ts.x) * 0.5f, a.y + (box.y - ts.y) * 0.5f), theme::u32(pal.textDim), hint);
        if (hovered && c.active)
            for (int mb = 0; mb < 5; ++mb)
                if (ImGui::IsMouseClicked(mb)) {
                    c.active = false;
                    addBinding(ed, c.action, InputBinding::mouse(static_cast<MouseButton>(mb)));
                    ImGui::CloseCurrentPopup();
                    break;
                }
        ImGui::Spacing();
        if (ImGui::Button("Cancel", ImVec2(-FLT_MIN, 0))) {
            c.active = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else if (c.active && !c.openPopup && !ImGui::IsPopupOpen("Bind Input")) {
        c.active = false; // closed some other way
    }
}

void sectionPhysics(Editor& ed) {
    ProjectSettings& p = ed.project();
    const float s = uiScale();
    if (ImGui::BeginTable("##physics", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, std::round(130.0f * s));
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Gravity");
        ImGui::SetItemTooltip("m/s^2, applied to every scene when it starts");
        ImGui::TableSetColumnIndex(1);
        ImGui::SetNextItemWidth(-std::round(70.0f * s));
        if (ImGui::DragFloat3("##gravity", &p.gravity.x, 0.05f, -100.0f, 100.0f, "%.2f")) ed.projectChanged();
        ImGui::SameLine();
        if (ImGui::Button("Earth", ImVec2(-FLT_MIN, 0))) {
            p.gravity = {0.0f, -9.81f, 0.0f};
            ed.projectChanged();
        }
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Fixed rate");
        ImGui::SetItemTooltip("Simulation steps per second (gameplay fixedUpdate, physics)");
        ImGui::TableSetColumnIndex(1);
        float hz = static_cast<float>(p.fixedHz);
        ImGui::SetNextItemWidth(std::round(160.0f * s));
        if (ImGui::DragFloat("##hz", &hz, 0.5f, 10.0f, 240.0f, "%.0f Hz", ImGuiSliderFlags_AlwaysClamp)) {
            p.fixedHz = std::round(hz);
            ed.projectChanged();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%.2f ms per step", 1000.0 / p.fixedHz);
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::SeparatorText("Layers");
    ImGui::TextDisabled("Bit i of RigidBody / CharacterController Layer. The first four are the engine's built-in layers.");
    if (ImGui::BeginTable("##layers", 4, ImGuiTableFlags_SizingStretchSame)) {
        for (int i = 0; i < ProjectSettings::kLayerCount; ++i) {
            ImGui::TableNextColumn();
            ImGui::PushID(i);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%d", i);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputTextWithHint("##layer", "(unnamed)", &p.layerNames[static_cast<size_t>(i)])) ed.projectChanged();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::SeparatorText("Layer Collision Matrix");
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Checked: bodies on these two layers can collide. Applies on top of each body's Collides With mask.");
    ImGui::PopTextWrapPos();
    static bool showUnnamed = false;
    ImGui::Checkbox("Show unnamed layers", &showUnnamed);
    // The layers in the matrix: named ones (all with showUnnamed).
    std::vector<int> shown;
    for (int i = 0; i < ProjectSettings::kLayerCount; ++i)
        if (showUnnamed || !p.layerNames[static_cast<size_t>(i)].empty()) shown.push_back(i);
    const int n = static_cast<int>(shown.size());
    auto layerName = [&](int i) {
        const std::string& nm = p.layerNames[static_cast<size_t>(i)];
        return nm.empty() ? "Layer " + std::to_string(i) : nm;
    };
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2.0f * s, 2.0f * s));
    const ImGuiTableFlags flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_HighlightHoveredColumn | ImGuiTableFlags_BordersInnerV;
    if (n > 0 && ImGui::BeginTable("##matrix", n + 1, flags)) {
        ImGui::TableSetupColumn("##rows", ImGuiTableColumnFlags_WidthFixed, std::round(120.0f * s));
        // Columns from the last layer to the first, so the checkboxes make a triangle (each pair once).
        std::vector<std::string> headers(static_cast<size_t>(n));
        for (int c = 0; c < n; ++c) {
            headers[static_cast<size_t>(c)] = layerName(shown[static_cast<size_t>(n - 1 - c)]);
            ImGui::TableSetupColumn(headers[static_cast<size_t>(c)].c_str(), ImGuiTableColumnFlags_AngledHeader | ImGuiTableColumnFlags_WidthFixed);
        }
        ImGui::TableAngledHeadersRow();
        for (int r = 0; r < n; ++r) {
            const int row = shown[static_cast<size_t>(r)];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(layerName(row).c_str());
            for (int c = 0; c < n - r; ++c) {
                const int other = shown[static_cast<size_t>(n - 1 - c)];
                ImGui::TableSetColumnIndex(c + 1);
                ImGui::PushID(row * 64 + other);
                bool on = p.layersCollide(row, other);
                if (ImGui::Checkbox("##c", &on)) {
                    p.setLayersCollide(row, other, on);
                    ed.projectChanged();
                }
                ImGui::SetItemTooltip("%s and %s", layerName(row).c_str(), layerName(other).c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

void sectionTags(Editor& ed) {
    ProjectSettings& p = ed.project();
    const float s = uiScale();
    int remove = -1, up = -1;
    if (ImGui::BeginTable("##tags", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("buttons", ImGuiTableColumnFlags_WidthFixed, std::round(64.0f * s));
        for (int i = 0; i < static_cast<int>(p.tags.size()); ++i) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::PushID(i);
            ImGui::SetNextItemWidth(-FLT_MIN);
            std::string name = p.tags[static_cast<size_t>(i)];
            // Renaming here doesn't touch the entities that use the old name.
            if (ImGui::InputText("##tag", &name, ImGuiInputTextFlags_EnterReturnsTrue) && !name.empty()) {
                p.tags[static_cast<size_t>(i)] = name;
                ed.projectChanged();
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton(theme::fonts().icons ? ICON_FA_ARROW_UP : "^")) up = i;
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Move up");
            ImGui::SameLine();
            if (ImGui::SmallButton(theme::fonts().icons ? ICON_FA_XMARK : "x")) remove = i;
            ImGui::SetItemTooltip("Remove from the list (entities keep their tag)");
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0) {
        p.tags.erase(p.tags.begin() + remove);
        ed.projectChanged();
    } else if (up > 0) {
        std::swap(p.tags[static_cast<size_t>(up)], p.tags[static_cast<size_t>(up - 1)]);
        ed.projectChanged();
    }
    static std::string newTag;
    ImGui::SetNextItemWidth(std::round(220.0f * s));
    const bool enter = ImGui::InputTextWithHint("##newtag", "New tag", &newTag, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button(theme::label(ICON_FA_PLUS, "Add Tag").c_str()) || enter) && !newTag.empty()) {
        if (std::find(p.tags.begin(), p.tags.end(), newTag) == p.tags.end()) {
            p.tags.push_back(newTag);
            ed.projectChanged();
        }
        newTag.clear();
    }
    // How many entities of the open scene use each tag, for a quick overview.
    ImGui::Spacing();
    ImGui::SeparatorText("In this scene");
    std::map<std::string, int> used;
    for (auto [e, t] : ed.world().view<EntityTag>().each()) {
        (void)e;
        ++used[t.value];
    }
    if (used.empty()) ImGui::TextDisabled("No tagged entities.");
    for (const auto& [name, count] : used) {
        const bool listed = std::find(p.tags.begin(), p.tags.end(), name) != p.tags.end();
        ImGui::BulletText("%s: %d entit%s%s", name.c_str(), count, count == 1 ? "y" : "ies", listed ? "" : "  (not in the list)");
    }
}

void sectionRendering(Editor& ed) {
    ProjectSettings& p = ed.project();
    const float s = uiScale();
    const char* presets[] = {"Low", "Medium", "High", "Ultra"};
    int q = static_cast<int>(p.render.quality);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Quality preset");
    ImGui::SameLine(std::round(140.0f * s));
    ImGui::SetNextItemWidth(std::round(160.0f * s));
    if (ImGui::Combo("##quality", &q, presets, 4)) {
        p.render = RenderSettings::forQuality(static_cast<Quality>(q));
        ed.projectChanged(true);
    }
    ImGui::SetItemTooltip("Resets the options below");
    ImGui::SameLine();
    if (ImGui::Button("Copy From Render Panel")) {
        p.render = ed.app().renderer().settings();
        ed.projectChanged(true);
    }
    ImGui::SetItemTooltip("Use the editor's current render settings (Render panel) as the game's defaults");
    ImGui::TextDisabled("Changing these also applies them to the editor's view.");
    ImGui::Spacing();
    if (drawSettingsFields(ed, renderSettingsInfo(), &p.render, "##projrender")) ed.projectChanged(true);
}

} // namespace

void drawProjectSettings(Editor& ed) {
    if (!ed.projectSettingsVisible()) {
        cancelBindCapture(); // nothing shows the capture box: don't swallow keys
        return;
    }
    const float s = uiScale();
    const theme::Palette& pal = theme::palette();
    const bool icons = theme::fonts().icons;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::round(800.0f * s), std::round(640.0f * s)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_FirstUseEver,
                            ImVec2(0.5f, 0.5f));
    bool open = true;
    const bool visible = ImGui::Begin(kProjectWindow, &open, ImGuiWindowFlags_NoCollapse);
    if (!open) {
        ed.showProjectSettings(false);
        if (ed.projectDirty()) ed.saveProject();
    }
    if (!visible) {
        ImGui::End();
        return;
    }
    int section = 0;
    for (int i = 0; i < 5; ++i)
        if (ed.projectSection() == kSections[i]) section = i;

    // Navigation
    ImGui::BeginChild("##nav", ImVec2(std::round(170.0f * s), 0), ImGuiChildFlags_None);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
    for (int i = 0; i < 5; ++i) {
        const std::string label = icons ? std::string(kSectionIcons[i]) + "   " + kSections[i] : kSections[i];
        if (ImGui::Selectable(label.c_str(), section == i, 0, ImVec2(0, std::round(30.0f * s)))) ed.setProjectSection(kSections[i]);
    }
    ImGui::PopStyleVar();
    // Save state at the bottom of the list.
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeightWithSpacing() * 2.2f);
    const bool dirty = ed.projectDirty();
    ImGui::TextColored(dirty ? pal.warn : pal.success, "%s %s", icons ? (dirty ? ICON_FA_CIRCLE_DOT : ICON_FA_CIRCLE_CHECK) : "",
                       dirty ? "Saving..." : "Saved");
    ImGui::SetItemTooltip("%s", ed.projectPath().c_str());
    if (ImGui::Button("Reload From Disk", ImVec2(-FLT_MIN, 0))) ed.reloadProject();
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##content", ImVec2(0, 0), ImGuiChildFlags_None);
    ImGui::PushFont(theme::fonts().bold, ImGui::GetStyle().FontSizeBase * 1.25f);
    ImGui::TextUnformatted(kSections[section]);
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", kSectionNotes[section]);
    ImGui::PopTextWrapPos();
    ImGui::Separator();
    ImGui::Spacing();
    switch (section) {
    case 0: sectionGeneral(ed); break;
    case 1: sectionInput(ed); break;
    case 2: sectionPhysics(ed); break;
    case 3: sectionTags(ed); break;
    default: sectionRendering(ed); break;
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace sd::editor
