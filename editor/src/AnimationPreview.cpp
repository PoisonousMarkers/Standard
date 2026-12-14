// Edit-mode animation preview, Animator inspector and bones: see AnimationPreview.h.
#include "AnimationPreview.h"
#include "MaterialEditor.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sd::editor {

namespace {

AnimationPreviewState g_state;
Animator g_animator;          // the preview pose (editor-only)
const Model* g_model = nullptr; // what g_animator plays
// What applyAnimationPreview(true) did, to undo it.
enum class Applied { None, Swapped, Added } g_applied = Applied::None;

void evaluate() {
    g_animator.setTime(g_state.time);
    g_animator.evaluate();
}

std::string formatTime(float seconds) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f s", seconds);
    return b;
}

// Scrub bar: the clip from 0 to duration with second ticks and a playhead. Dragging on it
// sets `time`. Returns true while it is being dragged.
bool timeline(const char* id, float& time, float duration) {
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = std::round(26.0f * s);
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + height);
    ImGui::InvisibleButton(id, ImVec2(width, height));
    const bool active = ImGui::IsItemActive();
    const float pad = 6.0f * s;
    const float x0 = a.x + pad, x1 = b.x - pad;
    if (active && duration > 0.0f) {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - x0) / std::max(1.0f, x1 - x0), 0.0f, 1.0f);
        time = t * duration;
    }
    const theme::Palette& pal = theme::palette();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, ImGui::GetColorU32(ImGui::IsItemHovered() || active ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 4.0f * s);
    // Ticks: every second (every 0.1 s too when the clip is short).
    if (duration > 0.0f) {
        const float step = duration <= 2.0f ? 0.1f : duration <= 10.0f ? 0.5f : 1.0f;
        for (float t = 0.0f; t <= duration + 1e-4f; t += step) {
            const float x = x0 + (x1 - x0) * (t / duration);
            const bool major = std::abs(std::fmod(t + 1e-4f, step * (step < 0.5f ? 5.0f : 2.0f))) < 2e-3f;
            dl->AddLine(ImVec2(x, b.y - (major ? 9.0f : 5.0f) * s), ImVec2(x, b.y - 2.0f * s), theme::u32(pal.textFaint, major ? 0.9f : 0.5f), 1.0f);
        }
        // Progress and playhead.
        const float px = x0 + (x1 - x0) * std::clamp(time / duration, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(x0, a.y + 4.0f * s), ImVec2(px, a.y + 8.0f * s), theme::u32(pal.accent, 0.55f), 2.0f * s);
        dl->AddLine(ImVec2(px, a.y + 2.0f * s), ImVec2(px, b.y - 2.0f * s), theme::u32(pal.accent), 2.0f * s);
        dl->AddTriangleFilled(ImVec2(px - 5.0f * s, a.y + 1.0f * s), ImVec2(px + 5.0f * s, a.y + 1.0f * s), ImVec2(px, a.y + 7.0f * s),
                              theme::u32(pal.accent));
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    ImGui::SetItemTooltip("Drag to scrub");
    return active;
}

// The preview controls for entity `e` with `model`: clip list, transport, speed, timeline.
void drawPreviewControls(Editor& ed, Entity e, const Model& model) {
    const bool icons = theme::fonts().icons;
    const theme::Palette& pal = theme::palette();
    const float s = ImGui::GetFontSize() / theme::kFontSize;
    const bool mine = g_state.active && g_state.entity == e;

    ImGui::SeparatorText(icons ? ICON_FA_PERSON_RUNNING "  Preview" : "Preview");
    if (ed.playing()) {
        ImGui::TextDisabled("The preview runs in edit mode only.");
        return;
    }
    // Clips: one row each with its length; click to preview it.
    const float rowsH = std::min(static_cast<float>(model.animations.size()), 6.0f) * ImGui::GetTextLineHeightWithSpacing() + 6.0f * s;
    if (ImGui::BeginChild("##clips", ImVec2(0.0f, rowsH), ImGuiChildFlags_FrameStyle)) {
        for (const AnimationClip& clip : model.animations) {
            const bool current = mine && g_state.clip == clip.name;
            ImGui::PushID(clip.name.c_str());
            const std::string label = std::string(current && g_state.playing && icons ? ICON_FA_PLAY "  " : "    ") + clip.name;
            if (ImGui::Selectable(label.c_str(), current, ImGuiSelectableFlags_AllowOverlap)) startAnimationPreview(ed, e, clip.name);
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("00.00 s").x);
            ImGui::TextDisabled("%s", formatTime(clip.duration).c_str());
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    // Transport.
    const float button = ImGui::GetFrameHeight();
    const bool running = mine && g_state.playing;
    if (ImGui::Button(running ? (icons ? ICON_FA_PAUSE "##pp" : "||##pp") : (icons ? ICON_FA_PLAY "##pp" : ">##pp"), ImVec2(button * 1.4f, 0.0f))) {
        if (!mine) startAnimationPreview(ed, e, model.animations.front().name);
        else if (!g_state.playing && !g_state.loop && g_state.time >= animationPreviewDuration(ed) - 1e-4f) {
            setAnimationPreviewTime(ed, 0.0f); // at the end of a one-shot: from the start again
            pauseAnimationPreview(false);
        } else pauseAnimationPreview(g_state.playing);
    }
    ImGui::SetItemTooltip(running ? "Pause" : "Play the selected clip in edit mode (not saved)");
    ImGui::SameLine(0.0f, 2.0f * s);
    ImGui::BeginDisabled(!mine);
    if (ImGui::Button(icons ? ICON_FA_BACKWARD_STEP "##start" : "|<##start", ImVec2(button, 0.0f))) setAnimationPreviewTime(ed, 0.0f);
    ImGui::SetItemTooltip("Back to the start");
    ImGui::SameLine(0.0f, 2.0f * s);
    if (ImGui::Button(icons ? ICON_FA_STOP "##stop" : "[]##stop", ImVec2(button, 0.0f))) stopAnimationPreview(ed);
    ImGui::SetItemTooltip("Stop the preview (back to the rest pose)");
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, 2.0f * s);
    {
        const bool loop = g_state.loop;
        if (loop) ImGui::PushStyleColor(ImGuiCol_Button, pal.buttonOn);
        if (ImGui::Button(icons ? ICON_FA_REPEAT "##loop" : "Loop##loop", ImVec2(button, 0.0f))) setAnimationPreviewLoop(!loop);
        if (loop) ImGui::PopStyleColor();
        ImGui::SetItemTooltip(loop ? "Looping (click to play once)" : "Playing once (click to loop)");
    }
    ImGui::SameLine(0.0f, 8.0f * s);
    float speed = g_state.speed;
    ImGui::SetNextItemWidth(std::max(60.0f * s, ImGui::GetContentRegionAvail().x));
    if (ImGui::DragFloat("##speed", &speed, 0.01f, -4.0f, 4.0f, "Speed x%.2f", ImGuiSliderFlags_AlwaysClamp)) setAnimationPreviewSpeed(speed);
    ImGui::SetItemTooltip("Preview speed (negative plays backwards); double-click to type");

    // Timeline.
    const float duration = mine ? animationPreviewDuration(ed) : 0.0f;
    float time = mine ? g_state.time : 0.0f;
    static bool wasPlaying = false;
    static bool scrubbing = false;
    ImGui::BeginDisabled(!mine);
    const bool active = timeline("##timeline", time, duration);
    ImGui::EndDisabled();
    if (mine && active) {
        if (!scrubbing) wasPlaying = g_state.playing;
        scrubbing = true;
        pauseAnimationPreview(true);
        setAnimationPreviewTime(ed, time);
    } else if (scrubbing) {
        scrubbing = false;
        if (mine && wasPlaying) pauseAnimationPreview(false);
    }
    if (mine) {
        const std::string clip = g_state.clip + "   " + formatTime(g_state.time) + " / " + formatTime(duration);
        ImGui::TextDisabled("%s", clip.c_str());
        const float frames = duration * 30.0f;
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("frame 000 / 000").x);
        ImGui::TextDisabled("frame %d / %d", static_cast<int>(std::lround(g_state.time * 30.0f)), static_cast<int>(std::lround(frames)));
    } else {
        ImGui::TextDisabled("Pick a clip to preview it here (editor only, never saved).");
    }
}

// Animator: the saved clip and loop (as the scene file stores them), then the preview.
void drawAnimatorInspector(Editor& ed, Entity e, void* component) {
    Animator& anim = *static_cast<Animator*>(component);
    const Model* model = animatedModel(ed, e);
    // Same columns as the reflected fields above.
    if (!ImGui::BeginTable("##animator", 2, ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 10.0f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Clip");
    ImGui::SetItemTooltip("The clip the Animator starts with when the game runs (saved with the scene)");
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    const std::string preview = anim.clip().empty() ? std::string("(rest pose)") : anim.clip();
    if (ImGui::BeginCombo("##clip", preview.c_str())) {
        auto pick = [&](const std::string& name) {
            ed.recordUndo("Set Animator clip");
            if (name.empty()) anim.stop(0.0f);
            else anim.play(name, 0.0f, anim.looping());
            ed.markDirty();
        };
        if (ImGui::Selectable("(rest pose)", anim.clip().empty()) && !anim.clip().empty()) pick({});
        if (model)
            for (const AnimationClip& c : model->animations)
                if (ImGui::Selectable(c.name.c_str(), c.name == anim.clip()) && c.name != anim.clip()) pick(c.name);
        ImGui::EndCombo();
    }
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Loop");
    ImGui::TableSetColumnIndex(1);
    bool loop = anim.looping();
    ImGui::BeginDisabled(anim.clip().empty());
    if (ImGui::Checkbox("##loop", &loop)) {
        ed.recordUndo("Set Animator loop");
        anim.play(anim.clip(), 0.0f, loop);
        ed.markDirty();
    }
    ImGui::EndDisabled();
    ImGui::EndTable();
    if (!model) {
        ImGui::TextDisabled("Add a ModelRenderer with a skinned model (a glTF with an armature) to play clips.");
        return;
    }
    if (model->animations.empty()) {
        ImGui::TextDisabled("The model has no animation clips.");
        return;
    }
    drawPreviewControls(ed, e, *model);
}

void drawModelRendererInspector(Editor& ed, Entity e, void* component) {
    const ModelRenderer& mr = *static_cast<ModelRenderer*>(component);
    if (!mr.model) {
        ImGui::TextDisabled("No model. Drag a .glb / .gltf from the Assets panel into the viewport.");
        return;
    }
    ImGui::TextDisabled("%s  (%zu part%s%s)", mr.model->name.c_str(), mr.model->parts.size(), mr.model->parts.size() == 1 ? "" : "s",
                        mr.model->skinned() ? ", skinned" : "");
    drawModelMaterials(ed, *mr.model);
    const Model* model = animatedModel(ed, e);
    if (!model || model->animations.empty() || ed.world().has<Animator>(e)) return;
    ImGui::Spacing();
    if (ImGui::Button(theme::fonts().icons ? ICON_FA_PERSON_RUNNING "  Add Animator" : "Add Animator")) {
        ed.recordUndo("Add Animator");
        ed.world().add<Animator>(e);
        ed.markDirty();
        return;
    }
    ImGui::SetItemTooltip("Plays the model's clips when the game runs");
    drawPreviewControls(ed, e, *model);
}

} // namespace

const AnimationPreviewState& animationPreview() { return g_state; }

const Model* animatedModel(Editor& ed, Entity e) {
    World& w = ed.world();
    if (e == kNullEntity || !w.valid(e)) return nullptr;
    const ModelRenderer* mr = w.tryGet<ModelRenderer>(e);
    if (!mr || !mr->model || !mr->model->skinned()) return nullptr;
    return mr->model.get();
}

bool startAnimationPreview(Editor& ed, Entity e, const std::string& clip) {
    if (ed.playing()) return false;
    const Model* model = animatedModel(ed, e);
    if (!model || !model->findAnimation(clip)) return false;
    const ModelRenderer& mr = ed.world().get<ModelRenderer>(e);
    g_animator = Animator(mr.model, clip, g_state.loop);
    g_model = model;
    g_state.active = true;
    g_state.entity = e;
    g_state.clip = clip;
    g_state.time = g_state.speed < 0.0f ? model->findAnimation(clip)->duration : 0.0f;
    g_state.playing = true;
    evaluate();
    return true;
}

void stopAnimationPreview(Editor& ed) {
    (void)ed;
    g_state.active = false;
    g_state.playing = false;
    g_state.entity = kNullEntity;
    g_state.clip.clear();
    g_state.time = 0.0f;
    g_animator = Animator();
    g_model = nullptr;
}

void pauseAnimationPreview(bool paused) { g_state.playing = g_state.active && !paused; }

void setAnimationPreviewLoop(bool loop) {
    g_state.loop = loop;
    if (g_state.active) {
        g_animator.play(g_state.clip, 0.0f, loop);
        evaluate();
    }
}

void setAnimationPreviewSpeed(float speed) { g_state.speed = std::clamp(speed, -4.0f, 4.0f); }

float animationPreviewDuration(Editor& ed) {
    (void)ed;
    if (!g_state.active || !g_model) return 0.0f;
    const AnimationClip* clip = g_model->findAnimation(g_state.clip);
    return clip ? clip->duration : 0.0f;
}

void setAnimationPreviewTime(Editor& ed, float seconds) {
    if (!g_state.active) return;
    g_state.time = std::clamp(seconds, 0.0f, animationPreviewDuration(ed));
    evaluate();
}

void updateAnimationPreview(Editor& ed, float dt) {
    if (!g_state.active) return;
    World& w = ed.world();
    // Ends with Play, a lost selection, a gone entity or another model (a hot reload keeps the Model).
    if (ed.playing() || !w.valid(g_state.entity) || w.pendingDestroy(g_state.entity) || !ed.isSelected(g_state.entity) ||
        animatedModel(ed, g_state.entity) != g_model || !g_model->findAnimation(g_state.clip)) {
        stopAnimationPreview(ed);
        return;
    }
    if (!g_state.playing) return;
    const float duration = animationPreviewDuration(ed);
    float t = g_state.time + std::clamp(dt, 0.0f, 0.1f) * g_state.speed;
    if (g_state.loop) {
        t = duration > 0.0f ? wrapClipTime(t, duration, true) : 0.0f;
    } else if ((g_state.speed > 0.0f && t >= duration) || (g_state.speed < 0.0f && t <= 0.0f)) {
        t = std::clamp(t, 0.0f, duration);
        g_state.playing = false; // a one-shot holds its last pose
    }
    g_state.time = t;
    evaluate();
}

void applyAnimationPreview(Editor& ed, bool on) {
    World& w = ed.world();
    const Entity e = g_state.entity;
    if (on) {
        g_applied = Applied::None;
        if (!g_state.active || ed.playing() || !w.valid(e)) return;
        if (Animator* a = w.tryGet<Animator>(e)) {
            std::swap(*a, g_animator);
            g_applied = Applied::Swapped;
        } else {
            w.registry().emplace<Animator>(e, g_animator);
            g_applied = Applied::Added;
        }
        return;
    }
    if (g_applied == Applied::Swapped && w.valid(e) && w.has<Animator>(e)) std::swap(w.get<Animator>(e), g_animator);
    else if (g_applied == Applied::Added && w.valid(e)) w.remove<Animator>(e);
    g_applied = Applied::None;
}

void skeletonSegments(Editor& ed, std::vector<std::pair<vec3, vec3>>& out) {
    World& w = ed.world();
    std::vector<Entity> entities = ed.selection();
    if (g_state.active && std::find(entities.begin(), entities.end(), g_state.entity) == entities.end()) entities.push_back(g_state.entity);
    for (Entity e : entities) {
        const Model* model = animatedModel(ed, e);
        if (!model || ed.isHidden(e)) continue;
        const bool previewed = g_state.active && e == g_state.entity && g_model == model;
        std::span<const mat4> joints = previewed ? g_animator.jointMatrices() : std::span<const mat4>(model->restJointMatrices);
        if (joints.size() != model->skeleton.joints.size()) joints = model->restJointMatrices;
        if (joints.size() != model->skeleton.joints.size()) continue;
        const mat4 world = w.worldMatrix(e);
        for (size_t i = 0; i < joints.size(); ++i) {
            const int parent = model->skeleton.joints[i].parent;
            const vec3 p = vec3(world * joints[i][3]);
            if (parent >= 0) out.push_back({vec3(world * joints[static_cast<size_t>(parent)][3]), p});
            else out.push_back({p, p}); // a root: drawn as a joint dot only
        }
    }
}

void registerAnimationInspectors() {
    registerComponentInspector("Animator", drawAnimatorInspector);
    registerComponentInspector("ModelRenderer", drawModelRendererInspector);
}

} // namespace sd::editor
