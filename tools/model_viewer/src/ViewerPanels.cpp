// The viewer's interface: the model list, the view, the clip player and the details.
#include "Viewer.h"
#include <Theme.h>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

using namespace sd;
namespace theme = sd::editor::theme;

namespace viewer {

namespace {

constexpr ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoBringToFrontOnFocus;

void beginPanel(const char* name, float x, float y, float width, float height, ImGuiWindowFlags flags = 0) {
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::Begin(name, nullptr, kPanel | flags);
}

std::string icon(const char* glyph, const char* fallback) { return theme::fonts().icons ? glyph : fallback; }

std::string lengthText(float metres) {
    char b[32];
    if (metres < 1.0f) std::snprintf(b, sizeof(b), "%.1f cm", static_cast<double>(metres * 100.0f));
    else std::snprintf(b, sizeof(b), "%.2f m", static_cast<double>(metres));
    return b;
}

std::string grouped(u64 n) { // 12,345
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

void row(const char* name, const std::string& value) {
    ImGui::TextDisabled("%s", name);
    ImGui::SameLine(ImGui::GetFontSize() * 6.0f);
    ImGui::TextWrapped("%s", value.c_str());
}

void SDLCALL folderPicked(void* text, const char* const* files, int) {
    // text points at a {mutex, string} pair owned by the viewer.
    if (!files || !files[0]) return;
    auto& out = *static_cast<std::pair<std::mutex*, std::string*>*>(text);
    const std::lock_guard lock(*out.first);
    *out.second = files[0];
}

} // namespace

void Viewer::askForFolder() {
    static std::pair<std::mutex*, std::string*> target; // the dialog outlives this call
    target = {&m_pickedMutex, &m_picked};
    SDL_ShowOpenFolderDialog(folderPicked, &target, m_app->window().handle(), m_folder.empty() ? nullptr : m_folder.c_str(), false);
}

void Viewer::handleKeys() {
    if (ImGui::GetIO().WantTextInput) return;
    auto pressed = [](ImGuiKey key, bool repeat = false) { return ImGui::IsKeyPressed(key, repeat); };
    if (pressed(ImGuiKey_DownArrow, true)) selectNext(1);
    if (pressed(ImGuiKey_UpArrow, true)) selectNext(-1);
    if (pressed(ImGuiKey_Space)) togglePlay();
    if (pressed(ImGuiKey_LeftArrow, true)) stepFrame(-1);
    if (pressed(ImGuiKey_RightArrow, true)) stepFrame(1);
    if (pressed(ImGuiKey_LeftBracket)) stepClip(-1);
    if (pressed(ImGuiKey_RightBracket)) stepClip(1);
    if (pressed(ImGuiKey_L)) setLoop(!m_loop);
    if (pressed(ImGuiKey_F)) frameModel();
    if (pressed(ImGuiKey_T)) m_turntable = !m_turntable;
    if (pressed(ImGuiKey_B)) m_showBones = !m_showBones;
    if (pressed(ImGuiKey_G)) m_showGrid = !m_showGrid;
    if (pressed(ImGuiKey_P)) m_opt.look = m_opt.look == Look::Painted ? Look::Studio : Look::Painted;
}

// --- Left: the models ----------------------------------------------------------------------

void Viewer::drawModelList(float width, float height) {
    beginPanel("Models", 0.0f, 0.0f, width, height);
    // Which folder.
    std::string current = "No folder";
    if (const size_t slash = m_folder.find_last_of('/'); slash != std::string::npos) { // .../name/assets reads better as "name / assets"
        const size_t parent = slash > 0 ? m_folder.find_last_of('/', slash - 1) : std::string::npos;
        current = (parent == std::string::npos ? "" : m_folder.substr(parent + 1, slash - parent - 1) + " / ") + m_folder.substr(slash + 1);
    }
    for (const Project& p : m_projects)
        if (p.folder == m_folder) current = p.name;
    const std::string open = icon(ICON_FA_FOLDER_OPEN, "...");
    const float button = ImGui::CalcTextSize(open.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SetNextItemWidth(-button - ImGui::GetStyle().ItemSpacing.x);
    std::string chosen;
    if (ImGui::BeginCombo("##project", current.c_str())) {
        for (const Project& p : m_projects) {
            if (ImGui::Selectable(p.name.c_str(), p.folder == m_folder)) chosen = p.folder;
            ImGui::SetItemTooltip("%s", p.folder.c_str());
        }
        ImGui::EndCombo();
    }
    if (!m_folder.empty()) ImGui::SetItemTooltip("%s", m_folder.c_str());
    ImGui::SameLine();
    if (ImGui::Button(open.c_str())) askForFolder();
    ImGui::SetItemTooltip("Open any folder of .glb or .gltf models.\nYou can also drop a folder or a model on the window.");

    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", "Search", &m_search);
    ImGui::Checkbox("Animated only", &m_animatedOnly);

    int click = -1;
    if (ImGui::BeginChild("##list")) {
        const theme::Palette& pal = theme::palette();
        const std::string* folder = nullptr;
        bool openFolderNode = true, any = false;
        for (size_t i = 0; i < m_files.size(); ++i) {
            const ModelFile& file = m_files[i];
            if (!listed(file)) continue;
            any = true;
            if (!folder || *folder != file.folder) {
                folder = &file.folder;
                const std::string title = file.folder.empty() ? "(top folder)" : file.folder;
                const bool selectedHere = m_selected >= 0 && m_files[static_cast<size_t>(m_selected)].folder == file.folder;
                if (selectedHere && m_scrollToSelected) ImGui::SetNextItemOpen(true);
                theme::pushHeaderColors();
                openFolderNode = ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
                theme::popHeaderColors();
            }
            if (!openFolderNode) continue;
            ImGui::PushID(static_cast<int>(i));
            const bool selected = static_cast<int>(i) == m_selected;
            if (ImGui::Selectable(file.name.c_str(), selected)) click = static_cast<int>(i);
            if (selected && m_scrollToSelected) {
                if (!ImGui::IsItemVisible()) ImGui::SetScrollHereY();
                m_scrollToSelected = false;
            }
            if (file.animated()) {
                char text[32];
                std::snprintf(text, sizeof(text), "%s%d", icon(ICON_FA_PERSON_RUNNING " ", "clips: ").c_str(), static_cast<int>(file.clips.size()));
                ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(text).x);
                ImGui::TextColored(pal.accentHover, "%s", text);
            } else if (!file.readable) {
                ImGui::SameLine();
                ImGui::TextColored(pal.error, "unreadable");
            }
            ImGui::PopID();
        }
        if (!any) ImGui::TextWrapped("%s", m_files.empty() ? "No .glb or .gltf models in this folder." : "Nothing matches.");
    }
    ImGui::EndChild();
    ImGui::End();
    if (!chosen.empty()) openFolder(chosen); // after the loop: both replace what it reads
    else if (click >= 0) select(click);
}

// --- Centre: the model ---------------------------------------------------------------------

void Viewer::drawView(float x, float width, float height) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    beginPanel("View", x, 0.0f, width, height, ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 pos = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    m_viewSize = {std::max(static_cast<int>(size.x * io.DisplayFramebufferScale.x), 8), std::max(static_cast<int>(size.y * io.DisplayFramebufferScale.y), 8)};
    if (SDL_GPUTexture* tex = m_app->renderer().sceneTexture())
        ImGui::GetWindowDrawList()->AddImage(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex))), pos,
                                             ImVec2(pos.x + size.x, pos.y + size.y));
    ImGui::InvisibleButton("##orbit", ImVec2(std::max(size.x, 1.0f), std::max(size.y, 1.0f)),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    if (ImGui::IsItemActive()) {
        const ImVec2 d = io.MouseDelta;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            m_yaw -= d.x * 0.008f / m_scale;
            m_pitch = std::clamp(m_pitch - d.y * 0.008f / m_scale, -1.55f, 1.55f);
        } else {
            // The point under the cursor stays under it.
            const Camera cam = camera();
            const float perPixel = 2.0f * m_distance * std::tan(cam.fovY * 0.5f) / std::max(size.y, 1.0f);
            m_target += (cam.up() * d.y - cam.right() * d.x) * perPixel;
        }
    }
    if (ImGui::IsItemHovered()) {
        if (io.MouseWheel != 0.0f) m_distance = std::clamp(m_distance * std::pow(0.88f, io.MouseWheel), m_modelRadius * 0.05f, m_modelRadius * 60.0f);
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) frameModel();
    }

    if (m_showBones) drawBones(pos.x, pos.y, size.x, size.y);
    std::string status = m_problem;
    if (m_files.empty()) status = "Open a folder of models, or drop one here.";
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float pad = 12.0f * m_scale;
    auto text = [&](ImVec2 at, const std::string& s, float alpha) { // readable over any picture
        dl->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, static_cast<int>(200.0f * alpha)), s.c_str());
        dl->AddText(at, IM_COL32(255, 255, 255, static_cast<int>(255.0f * alpha)), s.c_str());
    };
    if (!status.empty()) text(ImVec2(pos.x + pad, pos.y + pad), status, 1.0f);
    text(ImVec2(pos.x + pad, pos.y + size.y - pad - ImGui::GetFontSize()), "Drag to turn, right-drag to move, wheel to zoom, F to frame", 0.8f);
    ImGui::End();
}

void Viewer::drawBones(float x, float y, float width, float height) {
    if (!m_model || !m_model->skinned()) return;
    const Animator* a = animator();
    std::span<const mat4> joints = a ? a->jointMatrices() : std::span<const mat4>();
    if (joints.size() != m_model->skeleton.joints.size()) joints = m_model->restJointMatrices;
    if (joints.size() != m_model->skeleton.joints.size()) return;
    const mat4 viewProjection = camera().viewProjection(width / std::max(height, 1.0f));
    auto project = [&](const mat4& joint, ImVec2& out) {
        const vec4 p = viewProjection * joint[3];
        if (p.w <= 1e-4f) return false;
        out = ImVec2(x + (p.x / p.w * 0.5f + 0.5f) * width, y + (0.5f - p.y / p.w * 0.5f) * height);
        return true;
    };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    float nearest = 10.0f * m_scale;
    int hovered = -1;
    for (size_t i = 0; i < joints.size(); ++i) {
        ImVec2 p, q;
        if (!project(joints[i], p)) continue;
        const int parent = m_model->skeleton.joints[i].parent;
        if (parent >= 0 && project(joints[static_cast<size_t>(parent)], q)) {
            dl->AddLine(q, p, IM_COL32(0, 0, 0, 150), 4.0f * m_scale);
            dl->AddLine(q, p, IM_COL32(255, 196, 64, 255), 2.0f * m_scale);
        }
        dl->AddCircleFilled(p, 3.5f * m_scale, IM_COL32(255, 240, 200, 255));
        const float d = std::hypot(mouse.x - p.x, mouse.y - p.y);
        if (d < nearest) {
            nearest = d;
            hovered = static_cast<int>(i);
        }
    }
    if (hovered >= 0 && ImGui::IsItemHovered() && !ImGui::IsItemActive()) ImGui::SetTooltip("%s", m_model->skeleton.joints[static_cast<size_t>(hovered)].name.c_str());
}

// --- Below: the clip player ----------------------------------------------------------------

void Viewer::drawPlayer(float x, float y, float width, float height) {
    beginPanel("Player", x, y, width, height);
    Animator* a = animator();
    if (!a) {
        ImGui::End();
        return;
    }
    const theme::Palette& pal = theme::palette();

    // The clips, side by side.
    std::string play;
    if (ImGui::BeginChild("##clips", ImVec2(0.0f, ImGui::GetFrameHeight() + ImGui::GetStyle().ScrollbarSize), 0, ImGuiWindowFlags_HorizontalScrollbar)) {
        for (size_t i = 0; i < m_model->animations.size(); ++i) {
            const AnimationClip& clip = m_model->animations[i];
            const bool current = clip.name == a->clip();
            ImGui::PushID(static_cast<int>(i));
            if (i > 0) ImGui::SameLine();
            if (current) ImGui::PushStyleColor(ImGuiCol_Button, pal.accentActive);
            if (ImGui::Button(clip.name.empty() ? "(unnamed)" : clip.name.c_str())) play = clip.name;
            if (current) ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%.2f seconds", static_cast<double>(clip.duration));
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    // Transport.
    if (ImGui::Button((icon(ICON_FA_BACKWARD_STEP, "<") + "##back").c_str())) stepFrame(-1);
    ImGui::SetItemTooltip("One frame back (Left)");
    ImGui::SameLine();
    if (ImGui::Button((m_playing ? icon(ICON_FA_PAUSE, "Pause") : icon(ICON_FA_PLAY, "Play")).append("##play").c_str(), ImVec2(56.0f * m_scale, 0.0f))) togglePlay();
    ImGui::SetItemTooltip(m_playing ? "Pause (Space)" : "Play (Space)");
    ImGui::SameLine();
    if (ImGui::Button((icon(ICON_FA_FORWARD_STEP, ">") + "##forward").c_str())) stepFrame(1);
    ImGui::SetItemTooltip("One frame on (Right)");
    ImGui::SameLine();
    bool loop = m_loop;
    if (ImGui::Checkbox("Loop", &loop)) setLoop(loop);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f * m_scale);
    ImGui::SliderFloat("##speed", &m_speed, -2.0f, 2.0f, "Speed %.2fx");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) m_speed = 1.0f;
    ImGui::SetItemTooltip("Below zero plays backwards. Right-click for normal speed.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f * m_scale);
    ImGui::SliderFloat("##blend", &m_blend, 0.0f, 1.0f, "Blend %.2f s");
    ImGui::SetItemTooltip("How long one clip takes to fade into the next");

    // Timeline.
    const float duration = a->duration();
    float time = a->time();
    ImGui::BeginDisabled(duration <= 0.0f);
    ImGui::SetNextItemWidth(-FLT_MIN);
    char format[64];
    std::snprintf(format, sizeof(format), "%%.2f / %.2f s    frame %d", static_cast<double>(duration), static_cast<int>(std::lround(time * 30.0f)));
    const bool moved = ImGui::SliderFloat("##time", &time, 0.0f, std::max(duration, 0.001f), format, ImGuiSliderFlags_NoInput);
    ImGui::EndDisabled();
    if (ImGui::IsItemActivated()) {
        m_scrubbing = true;
        m_resumeAfterScrub = m_playing;
        m_playing = false;
    }
    if (moved) scrub(time);
    if (m_scrubbing && ImGui::IsItemDeactivated()) {
        m_scrubbing = false;
        m_playing = m_resumeAfterScrub;
    }
    ImGui::End();
    if (!play.empty()) playClip(play);
}

// --- Right: options and facts --------------------------------------------------------------

void Viewer::drawDetails(float x, float width, float height) {
    beginPanel("Details", x, 0.0f, width, height);
    ImGui::PushItemWidth(-FLT_MIN);

    ImGui::SeparatorText("Look");
    int look = static_cast<int>(m_opt.look);
    if (ImGui::RadioButton("Painted, as in the game", &look, 0) | ImGui::RadioButton("Studio, no paint", &look, 1)) m_opt.look = static_cast<Look>(look);
    if (m_opt.look == Look::Painted) {
        int season = static_cast<int>(m_opt.season);
        if (ImGui::Combo("##season", &season, "Spring\0Summer\0Autumn\0Winter\0")) m_opt.season = static_cast<Season>(season);
        char clock[32];
        const int minutes = static_cast<int>(std::lround(m_opt.hour * 60.0f));
        std::snprintf(clock, sizeof(clock), "%02d:%02d", minutes / 60 % 24, minutes % 60);
        ImGui::SliderFloat("##hour", &m_opt.hour, 5.0f, 24.0f, clock, ImGuiSliderFlags_NoInput);
        ImGui::SetItemTooltip("Time of day");
    }
    ImGui::Combo("##shading", &m_shading, "Finished picture\0Colours only\0Normals\0Roughness\0Light on clay\0Wireframe\0");
    ImGui::SetItemTooltip("What to show of the model's surface");

    ImGui::SeparatorText("Show");
    ImGui::Checkbox("Turntable (T)", &m_turntable);
    ImGui::Checkbox("Ground", &m_showGround);
    ImGui::Checkbox("Grid (G)", &m_showGrid);
    ImGui::SetItemTooltip("1 m squares, or 10 cm around something small");
    if (ImGui::Checkbox("1.7 m person for scale", &m_showPerson)) frameModel();
    ImGui::BeginDisabled(!m_model || !m_model->skinned());
    ImGui::Checkbox("Bones (B)", &m_showBones);
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Point at a joint to see its name");
    if (ImGui::Button("Frame the model (F)", ImVec2(-FLT_MIN, 0.0f))) frameModel();

    if (m_model) {
        ImGui::SeparatorText("Model");
        const Model& model = *m_model;
        u64 triangles = 0, vertices = 0;
        std::set<const Texture*> textures;
        for (const ModelPart& p : model.parts) {
            if (p.mesh) {
                triangles += p.mesh->indexCount() / 3;
                vertices += p.mesh->vertexCount();
            }
            for (const TextureRef& t : {p.material.albedo, p.material.normalMap, p.material.metallicRoughness, p.material.occlusion, p.material.emissiveMap})
                if (t) textures.insert(t.get());
        }
        const vec3 extent = model.bounds.max - model.bounds.min;
        row("File", model.name);
        row("Width", lengthText(extent.x));
        row("Height", lengthText(extent.y));
        row("Depth", lengthText(extent.z));
        row("Triangles", grouped(triangles));
        row("Vertices", grouped(vertices));
        row("Textures", std::to_string(textures.size()));
        if (model.skinned()) row("Joints", std::to_string(model.skeleton.joints.size()));
        if (m_selected >= 0 && m_files[static_cast<size_t>(m_selected)].path == model.name) {
            char size[32];
            const double bytes = static_cast<double>(m_files[static_cast<size_t>(m_selected)].bytes);
            std::snprintf(size, sizeof(size), bytes < 1e6 ? "%.0f KB" : "%.1f MB", bytes < 1e6 ? bytes / 1e3 : bytes / 1e6);
            row("On disk", size);
        }
        if (ImGui::TreeNode("parts", "Parts (%d)", static_cast<int>(model.parts.size()))) {
            for (const ModelPart& p : model.parts)
                ImGui::BulletText("%s: %s triangles", p.name.empty() ? "(unnamed)" : p.name.c_str(), grouped(p.mesh ? p.mesh->indexCount() / 3 : 0).c_str());
            ImGui::TreePop();
        }
    }
    ImGui::PopItemWidth();
    ImGui::End();
}

} // namespace viewer
