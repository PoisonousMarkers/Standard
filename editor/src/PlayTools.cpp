// Play mode tools: Play from here, the game speed, the play frame counter and
// "Keep Changes" (copy component values from the running game back into the edit
// scene when Play stops).
#include "Editor.h"
#include "gameplay/GameplayComponents.h"
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

namespace sd::editor {

namespace {
bool alive(World& w, Entity e) { return e != kNullEntity && w.valid(e) && !w.pendingDestroy(e); }

// Components that Keep Changes leaves alone: the hierarchy stays as it is in the edit
// scene (Parent / sibling order are structure, not values).
bool keepSkips(const ComponentInfo& info) { return !info.saved || info.name == "Parent" || info.name == "SiblingIndex"; }
} // namespace

// ---------------------------------------------------------------------------
// Play from here
// ---------------------------------------------------------------------------

void Editor::playFromHere() {
    if (playing()) return;
    m_playFromHere = true;
    play();
    m_playFromHere = false;
}

void Editor::preparePlayFromHere(Scene& scene) {
    // The game camera starts where the editor camera is (games that drive their own camera
    // move it in onEnter anyway).
    const Camera& view = m_view.camera;
    scene.camera.position = view.position;
    scene.camera.rotation = view.rotation;
    scene.camera.orthographic = false;

    World& w = scene.world();
    Entity start = kNullEntity;
    for (auto [e, t, ps] : w.view<Transform, PlayerStart>().each()) {
        (void)t;
        (void)ps;
        if (!w.pendingDestroy(e)) {
            start = e;
            break;
        }
    }
    if (start == kNullEntity) {
        notify("No PlayerStart in this scene: only the game camera starts at the view", NotifyKind::Warning);
        return;
    }
    // The PlayerStart goes on the ground under the camera (feet), or to the camera itself
    // when there is nothing below it. It faces where the camera looks.
    vec3 at = view.position;
    const RayHit hit = raycastScene(Ray{view.position, vec3(0.0f, -1.0f, 0.0f)}, {start}, 200.0f);
    if (hit) at = hit.point;
    Transform& t = w.get<Transform>(start);
    const Entity parent = w.parent(start);
    t.position = alive(w, parent) ? vec3(glm::inverse(w.worldMatrix(parent)) * vec4(at, 1.0f)) : at;
    PlayerStart& ps = w.get<PlayerStart>(start);
    ps.yaw = math::degrees(m_view.yaw);
    ps.pitch = math::clamp(math::degrees(m_view.pitch), -89.0f, 89.0f);
    t.rotation = math::fromYawPitch(m_view.yaw, 0.0f);
    SD_INFO("Play from here: {} at ({:.2f}, {:.2f}, {:.2f})", entityLabel(start), at.x, at.y, at.z);
}

// ---------------------------------------------------------------------------
// Speed and frame counter
// ---------------------------------------------------------------------------

void Editor::setTimeScale(float scale) {
    m_timeScale = math::clamp(scale, 0.05f, 4.0f);
    if (playing()) m_app->setTimeScale(m_timeScale);
}

u64 Editor::playFrame() const {
    if (!playing() || !m_app) return 0;
    const u64 now = m_app->timing().fixedSteps;
    return now >= m_playStartSteps ? now - m_playStartSteps : 0;
}

double Editor::playSeconds() const { return m_app ? static_cast<double>(playFrame()) * m_app->fixedStep() : 0.0; }

// ---------------------------------------------------------------------------
// Keep Changes
// ---------------------------------------------------------------------------

void Editor::keepChanges(const std::vector<Entity>& entities, bool keep) {
    if (!playing()) return;
    int changed = 0;
    for (Entity e : entities) {
        auto it = std::find(m_keep.begin(), m_keep.end(), e);
        if (keep && it == m_keep.end() && m_editScene && m_editScene->world().valid(e)) {
            m_keep.push_back(e);
            ++changed;
        } else if (!keep && it != m_keep.end()) {
            m_keep.erase(it);
            ++changed;
        }
    }
    if (keep && changed == 0 && !entities.empty()) {
        notify("Only entities that exist in the edit scene can keep their changes", NotifyKind::Warning);
        return;
    }
    if (changed > 0)
        notify(keep ? "Changes to " + std::to_string(m_keep.size()) + (m_keep.size() == 1 ? " entity" : " entities") + " will be kept when Play stops"
                    : "Changes will be thrown away on Stop",
               NotifyKind::Info);
}

bool Editor::keepsChanges(Entity e) const { return std::find(m_keep.begin(), m_keep.end(), e) != m_keep.end(); }

std::vector<Editor::KeptValues> Editor::captureKeptChanges() {
    std::vector<KeptValues> out;
    World& w = world(); // the play world
    const SerializeContext ctx = serializeContext();
    for (Entity e : m_keep) {
        if (!alive(w, e)) continue;
        KeptValues kv;
        kv.entity = e;
        for (const ComponentInfo& info : components()) {
            if (keepSkips(info) || !info.has(w, e)) continue;
            Json j;
            info.toJson(info.get(w, e), j, ctx);
            kv.components.emplace_back(info.name, j.dump());
        }
        out.push_back(std::move(kv));
    }
    return out;
}

void Editor::applyKeptChanges(const std::vector<KeptValues>& kept) {
    World& w = world(); // the edit world again
    std::vector<const KeptValues*> todo;
    for (const KeptValues& kv : kept)
        if (alive(w, kv.entity)) todo.push_back(&kv);
    if (todo.empty()) return;
    recordUndo(todo.size() == 1 ? "Keep Play Mode Changes (" + entityLabel(todo.front()->entity) + ")"
                                : "Keep Play Mode Changes (" + std::to_string(todo.size()) + " entities)");
    const SerializeContext ctx = serializeContext();
    for (const KeptValues* kv : todo) {
        const Entity e = kv->entity;
        for (const ComponentInfo& info : components()) {
            if (keepSkips(info)) continue;
            auto it = std::find_if(kv->components.begin(), kv->components.end(), [&](const auto& c) { return c.first == info.name; });
            if (it == kv->components.end()) {
                if (info.removable && info.has(w, e)) info.remove(w, e); // removed while playing
                continue;
            }
            const Json j = Json::parse(it->second, nullptr, false);
            if (j.is_discarded()) continue;
            info.fromJson(info.has(w, e) ? info.get(w, e) : info.add(w, e), j, ctx); // every saved field is in j
        }
    }
    markDirty();
    notify("Kept the play mode changes of " + std::to_string(todo.size()) + (todo.size() == 1 ? " entity" : " entities") + " (Ctrl+Z undoes)",
           NotifyKind::Success);
}

} // namespace sd::editor
