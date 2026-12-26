#include "TuningPanel.h"

#include "Prefs.h"
#include "Theme.h"
#include "core/Log.h"
#include "rhi/GpuDevice.h"
#include "render/Renderer.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // ClearActiveID
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sd {

namespace {

namespace fs = std::filesystem;

constexpr float kSaveDelay = 0.7f; // seconds after the last change

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

bool contains(const std::vector<std::string>& list, const std::string& name) {
    return std::find(list.begin(), list.end(), name) != list.end();
}

bool matches(const std::string& text, const std::string& filter) {
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    return std::search(text.begin(), text.end(), filter.begin(), filter.end(), same) != text.end();
}

bool editable(const Field& f) {
    switch (f.type) {
    case FieldType::Bool:
    case FieldType::Int:
    case FieldType::Float:
    case FieldType::Vec2:
    case FieldType::Vec3:
    case FieldType::Vec4:
    case FieldType::Enum: return true;
    default: return false;
    }
}

// The widget for one field; true if the value was changed.
bool edit(const Field& f, void* object) {
    const float speed = f.speed > 0.0f ? f.speed : 0.01f;
    // Wide ranges (metres of fog, map sizes) are hopeless as sliders: drag those.
    const bool slider = f.hasRange() && f.max - f.min <= 120.0f;
    const float lo = f.hasRange() ? f.min : 0.0f, hi = f.hasRange() ? f.max : 0.0f;
    // Without a range the limits are 0 and 0, which AlwaysClamp would hold every value to.
    const ImGuiSliderFlags kClamp = f.hasRange() ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None;
    switch (f.type) {
    case FieldType::Bool: return ImGui::Checkbox("##v", &f.as<bool>(object));
    case FieldType::Int: {
        int& v = f.as<int>(object);
        if (!f.enumNames.empty()) break;
        return slider ? ImGui::SliderInt("##v", &v, static_cast<int>(lo), static_cast<int>(hi), "%d", kClamp)
                      : ImGui::DragInt("##v", &v, speed, static_cast<int>(lo), static_cast<int>(hi), "%d", kClamp);
    }
    case FieldType::Float: {
        float& v = f.as<float>(object);
        const char* format = slider && hi - lo > 10.0f ? "%.2f" : "%.3f";
        return slider ? ImGui::SliderFloat("##v", &v, lo, hi, format, kClamp) : ImGui::DragFloat("##v", &v, speed, lo, hi, "%.3f", kClamp);
    }
    case FieldType::Vec2: return ImGui::DragFloat2("##v", &f.as<vec2>(object).x, speed, lo, hi, "%.3f", kClamp);
    case FieldType::Vec3:
        if (f.hint == Hint::Color) return ImGui::ColorEdit3("##v", &f.as<vec3>(object).x, ImGuiColorEditFlags_Float);
        return ImGui::DragFloat3("##v", &f.as<vec3>(object).x, speed, lo, hi, "%.3f", kClamp);
    case FieldType::Vec4:
        if (f.hint == Hint::Color) return ImGui::ColorEdit4("##v", &f.as<vec4>(object).x, ImGuiColorEditFlags_Float);
        return ImGui::DragFloat4("##v", &f.as<vec4>(object).x, speed, lo, hi, "%.3f", kClamp);
    case FieldType::Enum: break;
    default: return false;
    }
    // A list of names.
    const bool isEnum = f.type == FieldType::Enum;
    const int now = isEnum ? f.enumValue(object) : f.as<int>(object);
    const bool known = now >= 0 && now < static_cast<int>(f.enumNames.size());
    bool changed = false;
    if (ImGui::BeginCombo("##v", known ? f.enumNames[static_cast<size_t>(now)].c_str() : "?")) {
        for (int i = 0; i < static_cast<int>(f.enumNames.size()); ++i) {
            if (!ImGui::Selectable(f.enumNames[static_cast<size_t>(i)].c_str(), i == now) || i == now) continue;
            if (isEnum) f.setEnumValue(object, i);
            else f.as<int>(object) = i;
            changed = true;
        }
        ImGui::EndCombo();
    }
    return changed;
}

} // namespace

struct TuningPanel::Section {
    TuningSection desc;
    std::vector<const Field*> fields;
    void* bound = nullptr; // the object the values below were taken from
    bool shown = false;    // it is there now
    Json defaults;         // the game's own values
    Json values;           // the ones that differ: what is saved
};

TuningPanel::TuningPanel(Config config) : m_config(std::move(config)) {}
TuningPanel::~TuningPanel() = default;

void TuningPanel::add(TuningSection desc) {
    auto s = std::make_unique<Section>();
    s->values = Json::object();
    const auto wanted = [&](const Field& f) { return editable(f) && !contains(desc.except, f.name); };
    if (desc.only.empty()) {
        for (const Field& f : desc.info->fields)
            if (wanted(f)) s->fields.push_back(&f);
    } else {
        for (const std::string& name : desc.only) {
            const auto it = std::find_if(desc.info->fields.begin(), desc.info->fields.end(), [&](const Field& f) { return f.name == name; });
            if (it != desc.info->fields.end() && wanted(*it)) s->fields.push_back(&*it);
            else SD_WARN("Tuning panel: section '{}' has no field '{}' to show", desc.name, name);
        }
    }
    s->desc = std::move(desc);
    m_sections.push_back(std::move(s));
}

// --- Setup -----------------------------------------------------------------------------------

void TuningPanel::onAttach(Application& app) {
    m_app = &app;
    IMGUI_CHECKVERSION();
    m_context = ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    m_scale = SDL_GetWindowDisplayScale(app.window().handle());
    if (m_scale <= 0.0f) m_scale = 1.0f;
    editor::theme::loadFonts();
    editor::theme::apply(editor::EditorPrefs{}, m_scale);
    ImGui_ImplSDL3_InitForSDLGPU(app.window().handle());
    ImGui_ImplSDLGPU3_InitInfo info{};
    info.Device = app.gpu().handle();
    info.ColorTargetFormat = app.gpu().swapchainFormat();
    info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    ImGui_ImplSDLGPU3_Init(&info);
    app.renderer().setUiPass([this](SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32, u32) {
        ImDrawData* draw = m_visible ? ImGui::GetDrawData() : nullptr;
        if (!draw) return;
        ImGui_ImplSDLGPU3_PrepareDrawData(draw, cmd);
        SDL_GPUColorTargetInfo target{};
        target.texture = swapchain;
        target.load_op = SDL_GPU_LOADOP_LOAD; // over the game's picture
        target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
        ImGui_ImplSDLGPU3_RenderDrawData(draw, cmd, pass);
        SDL_EndGPURenderPass(pass);
    });
    m_visible = m_config.visible;
    load();
}

void TuningPanel::onDetach() {
    if (!m_app) return;
    if (m_saveIn > 0.0f) save();
    m_app->renderer().setUiPass({});
    SDL_WaitForGPUIdle(m_app->gpu().handle());
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(static_cast<ImGuiContext*>(m_context));
    m_context = nullptr;
    m_app = nullptr;
}

// Remembers a new object's own values, then puts the saved ones over them.
void TuningPanel::bindSections() {
    for (auto& s : m_sections) {
        void* object = s->desc.object ? s->desc.object() : nullptr;
        s->shown = object != nullptr;
        if (!object || object == s->bound) continue; // gone for a while: its values are still known when it is back
        s->bound = object;
        s->defaults = Json::object();
        fieldsToJson(*s->desc.info, object, s->defaults, {});
        fieldsFromJson(*s->desc.info, object, s->values, {});
    }
}

// --- Mouse and keys --------------------------------------------------------------------------

void TuningPanel::takeMouse() {
    m_hasMouse = true;
    m_gameWantsMouse = m_app->window().relativeMouse();
    m_app->window().setRelativeMouse(false);
    float x = 0.0f, y = 0.0f; // a click may come before the mouse has moved
    SDL_GetMouseState(&x, &y);
    ImGui::GetIO().AddMousePosEvent(x, y);
}

void TuningPanel::giveMouseBack() {
    m_hasMouse = false;
    if (ImGui::GetIO().WantTextInput) SDL_StopTextInput(m_app->window().handle()); // a value was being typed
    ImGui::ClearActiveID();
    ImGuiIO& io = ImGui::GetIO(); // nothing may stay held while the game has the mouse
    io.ClearEventsQueue();
    io.ClearInputKeys();
    io.ClearInputMouse();
    if (m_gameWantsMouse) m_app->window().setRelativeMouse(true);
}

bool TuningPanel::onEvent(SDL_Event& ev) {
    if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == m_config.key) {
        if (ev.key.repeat) return true;
        if (!m_visible) {
            m_visible = true;
            takeMouse();
        } else if (!m_hasMouse) {
            takeMouse(); // from playing back to the sliders
        } else {
            giveMouseBack();
            m_visible = false;
        }
        return true;
    }
    // Releases always: the press may have been the click that gave the mouse back.
    const bool release = ev.type == SDL_EVENT_MOUSE_BUTTON_UP || ev.type == SDL_EVENT_KEY_UP;
    if (m_hasMouse || release) ImGui_ImplSDL3_ProcessEvent(&ev);
    if (!m_visible || !m_hasMouse) return false;
    const ImGuiIO& io = ImGui::GetIO();
    switch (ev.type) {
    case SDL_EVENT_KEY_DOWN:
        if (io.WantTextInput) return true; // typing a value
        if (ev.key.scancode == SDL_SCANCODE_ESCAPE) {
            giveMouseBack();
            m_visible = false;
            return true;
        }
        return false; // walking still works
    case SDL_EVENT_TEXT_INPUT: return io.WantTextInput;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (io.WantCaptureMouse) return true;
        if (m_gameWantsMouse) { // a click on the game: play, with the panel still up
            giveMouseBack();
            return true;
        }
        return false; // a menu of the game's
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_WHEEL: return io.WantCaptureMouse || m_gameWantsMouse;
    default: return false;
    }
}

// --- The panel -------------------------------------------------------------------------------

void TuningPanel::onFrame(float dt) {
    bindSections();
    if (m_saveIn > 0.0f && (m_saveIn -= dt) <= 0.0f) save();
    if (!m_visible) return;
    if (m_config.visible && !m_hasMouse) takeMouse(); // open from the start
    m_config.visible = false;
    if (m_hasMouse && m_config.gameWantsMouse) m_gameWantsMouse = m_config.gameWantsMouse();
    if (m_hasMouse && m_app->window().relativeMouse()) { // the game took it meanwhile (closed a menu)
        m_gameWantsMouse = true;
        m_app->window().setRelativeMouse(false);
    }
    ImGui_ImplSDLGPU3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float top = std::round(screen.y * 0.12f); // clear of what games show in the corner
    ImGui::SetNextWindowPos({12.0f * m_scale, top}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({std::min(430.0f * m_scale, screen.x * 0.5f), screen.y - top - 24.0f * m_scale}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(m_hasMouse ? 0.94f : 0.6f);
    if (ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoCollapse)) {
        const char* key = SDL_GetScancodeName(m_config.key);
        if (!m_hasMouse) ImGui::TextWrapped("%s: back to the sliders", key);
        else if (m_gameWantsMouse) ImGui::TextWrapped("Click on the game to play with this open. %s: close. Ctrl+click a slider to type.", key);
        else ImGui::TextWrapped("%s: close. Ctrl+click a slider to type.", key);
        if (ImGui::Button("Copy changes")) {
            SDL_SetClipboardText(changedJson().c_str());
            m_message = "Copied";
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset all")) ImGui::OpenPopup("reset");
        if (ImGui::BeginPopup("reset")) {
            ImGui::TextUnformatted("Put every value back?");
            if (ImGui::Button("Reset")) {
                resetAll();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (!m_message.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", m_message.c_str());
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "Find a setting", &m_filter);
        if (ImGui::BeginChild("values")) {
            const Section* heading = nullptr;
            bool open = false;
            for (auto& section : m_sections) {
                Section& s = *section;
                if (!s.shown) continue;
                if (!heading || heading->desc.name != s.desc.name) {
                    heading = &s;
                    open = drawHeading(s);
                }
                if (open) drawSection(s);
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::Render();
}

// The heading of a section and of those after it with the same name; true if they are unfolded.
bool TuningPanel::drawHeading(const Section& s) {
    if (m_filter.empty()) {
        ImGui::SetNextItemOpen(s.desc.open, ImGuiCond_FirstUseEver);
        return ImGui::CollapsingHeader(s.desc.name.c_str());
    }
    // Searching: every match is shown, folded or not.
    const bool any = std::any_of(m_sections.begin(), m_sections.end(), [&](const auto& other) {
        return other->desc.name == s.desc.name && (matches(s.desc.name, m_filter) || std::any_of(other->fields.begin(), other->fields.end(), [&](const Field* f) {
                                                       return matches(f->name, m_filter);
                                                   }));
    });
    if (any) ImGui::SeparatorText(s.desc.name.c_str());
    return any;
}

void TuningPanel::drawSection(Section& s) {
    const bool whole = m_filter.empty() || matches(s.desc.name, m_filter);
    ImGui::PushID(&s);
    if (ImGui::BeginTable("fields", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableSetupColumn("reset", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Reset").x + 2.0f * ImGui::GetStyle().FramePadding.x);
        for (const Field* f : s.fields) {
            if (!whole && !matches(f->name, m_filter)) continue;
            ImGui::PushID(f);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            const bool differs = s.values.contains(f->name);
            if (differs) ImGui::TextUnformatted(f->name.c_str());
            else ImGui::TextDisabled("%s", f->name.c_str());
            if (!f->tooltip.empty()) ImGui::SetItemTooltip("%s", f->tooltip.c_str());
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.0f);
            bool changed = edit(*f, s.bound);
            if (!f->tooltip.empty()) ImGui::SetItemTooltip("%s", f->tooltip.c_str());
            ImGui::TableNextColumn();
            if (differs && ImGui::Button("Reset")) {
                fieldsFromJson(*s.desc.info, s.bound, Json{{f->name, s.defaults[f->name]}}, {});
                changed = true;
            }
            if (changed) {
                Json now = Json::object();
                fieldsToJson(*s.desc.info, s.bound, now, {});
                if (now[f->name] == s.defaults[f->name]) s.values.erase(f->name);
                else s.values[f->name] = now[f->name];
                if (!s.desc.sessionOnly) m_saveIn = kSaveDelay;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
}

void TuningPanel::resetAll() {
    for (auto& s : m_sections) {
        if (!s->shown) continue; // a different scene's settings must survive a reset here
        if (!s->desc.sessionOnly && !s->values.empty()) m_saveIn = kSaveDelay;
        s->values = Json::object();
        // Only the fields shown here: the game may have moved the others on since.
        Json own = Json::object();
        for (const Field* f : s->fields)
            if (s->defaults.contains(f->name)) own[f->name] = s->defaults[f->name];
        fieldsFromJson(*s->desc.info, s->bound, own, {});
    }
}

// --- File ------------------------------------------------------------------------------------

std::string TuningPanel::changedJson(bool forFile) const {
    Json out = Json::object();
    for (const auto& s : m_sections)
        if ((forFile ? !s->desc.sessionOnly : s->shown) && !s->values.empty()) out[s->desc.name].update(s->values);
    return out.dump(2);
}

void TuningPanel::load() {
    if (m_config.file.empty()) return;
    std::ifstream in(fromUtf8(m_config.file));
    if (!in) return; // nothing changed yet
    const Json j = Json::parse(in, nullptr, false);
    if (!j.is_object()) {
        SD_WARN("Tuning panel: {} is not valid JSON, so the game's own values are used", m_config.file);
        return;
    }
    size_t count = 0;
    for (auto& s : m_sections) {
        if (s->desc.sessionOnly) continue;
        const auto it = j.find(s->desc.name);
        if (it == j.end() || !it->is_object()) continue;
        for (const Field* f : s->fields)
            if (it->contains(f->name)) s->values[f->name] = (*it)[f->name];
        count += s->values.size();
    }
    if (count > 0) SD_INFO("Tuning panel: {} changed value(s) from {}", count, m_config.file);
}

void TuningPanel::save() {
    m_saveIn = 0.0f;
    if (m_config.file.empty()) return;
    // Written beside it and moved over it, so a crash can't leave half a file.
    const fs::path path = fromUtf8(m_config.file), fresh = fromUtf8(m_config.file + ".new");
    std::ofstream out(fresh, std::ios::trunc);
    out << changedJson(true) << '\n';
    out.close();
    std::error_code error;
    if (out) fs::rename(fresh, path, error);
    const bool ok = out && !error;
    m_message = ok ? "Saved" : "Could not save";
    if (!ok) SD_ERROR("Tuning panel: cannot write {}", m_config.file);
}

} // namespace sd
