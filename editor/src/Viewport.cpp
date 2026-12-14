// Viewport: shows the rendered scene, flies the editor camera, picks entities,
// and draws the grid, light icons, selection box and the transform gizmo.
#include "Editor.h"
#include "GameplayWidgets.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <imgui.h>
#include <ImGuizmo.h> // after imgui.h
#include <limits>
#include <optional>
#include <cstdio>

namespace sd::editor {

namespace {

struct Projector {
    mat4 view, proj, viewProj;
    vec2 origin, size;

    // Window-space position of a world point; false if behind the camera.
    bool project(const vec3& p, ImVec2& out) const {
        vec4 c = viewProj * vec4(p, 1.0f);
        if (c.w <= 1e-4f) return false;
        vec3 ndc = vec3(c) / c.w;
        out = ImVec2(origin.x + (ndc.x * 0.5f + 0.5f) * size.x, origin.y + (0.5f - ndc.y * 0.5f) * size.y);
        return true;
    }

    // Line clipped against the camera's near side, so lines that pass behind
    // the camera still draw correctly.
    void line(ImDrawList* dl, vec3 a, vec3 b, ImU32 color, float thickness = 1.0f) const {
        const float nearZ = -0.05f; // view space looks down -Z
        vec3 va = vec3(view * vec4(a, 1.0f)), vb = vec3(view * vec4(b, 1.0f));
        if (va.z > nearZ && vb.z > nearZ) return;
        if (va.z > nearZ) a = glm::mix(a, b, (va.z - nearZ) / (va.z - vb.z));
        else if (vb.z > nearZ) b = glm::mix(b, a, (vb.z - nearZ) / (vb.z - va.z));
        ImVec2 pa, pb;
        if (project(a, pa) && project(b, pb)) dl->AddLine(pa, pb, color, thickness);
    }

    Ray ray(vec2 mouse) const {
        vec2 ndc{(mouse.x - origin.x) / size.x * 2.0f - 1.0f, 1.0f - (mouse.y - origin.y) / size.y * 2.0f};
        mat4 inv = glm::inverse(viewProj);
        vec4 n = inv * vec4(ndc, 0.0f, 1.0f), f = inv * vec4(ndc, 1.0f, 1.0f);
        vec3 a = vec3(n) / n.w, b = vec3(f) / f.w;
        return Ray{a, glm::normalize(b - a)};
    }
};

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }

void drawGrid(const Projector& pj, ImDrawList* dl, const vec3& camPos) {
    // 1 m lines near the camera, 10 m lines further out.
    const int half = 40;
    vec3 c = glm::floor(camPos);
    for (int i = -half; i <= half; ++i) {
        float x = c.x + static_cast<float>(i), z = c.z + static_cast<float>(i);
        bool majorX = static_cast<int>(x) % 10 == 0, majorZ = static_cast<int>(z) % 10 == 0;
        ImU32 colX = x == 0.0f ? rgba(0.35f, 0.45f, 0.9f, 0.8f) : rgba(1, 1, 1, majorX ? 0.16f : 0.06f);
        ImU32 colZ = z == 0.0f ? rgba(0.9f, 0.35f, 0.35f, 0.8f) : rgba(1, 1, 1, majorZ ? 0.16f : 0.06f);
        pj.line(dl, {x, 0, c.z - half}, {x, 0, c.z + half}, colX); // along Z (the x = 0 line is the Z axis, blue)
        pj.line(dl, {c.x - half, 0, z}, {c.x + half, 0, z}, colZ); // along X (red)
    }
}

void drawBox(const Projector& pj, ImDrawList* dl, const mat4& model, const AABB& b, ImU32 color) {
    vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
        vec3 p{(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
        corners[i] = vec3(model * vec4(p, 1.0f));
    }
    const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (auto& e : edges) pj.line(dl, corners[e[0]], corners[e[1]], color, 1.5f);
}

void drawCircle(const Projector& pj, ImDrawList* dl, const vec3& center, float radius, const vec3& u, const vec3& v,
                ImU32 color) {
    const int n = 48;
    vec3 prev = center + u * radius;
    for (int i = 1; i <= n; ++i) {
        float a = static_cast<float>(i) / n * math::kTau;
        vec3 p = center + (u * std::cos(a) + v * std::sin(a)) * radius;
        pj.line(dl, prev, p, color);
        prev = p;
    }
}

struct Hit {
    Entity entity;
    float distance;
};

// Ray test against one entity's local bounds; returns the world-space distance.
std::optional<float> hitBounds(const mat4& m, AABB b, const Ray& ray) {
    mat4 inv = glm::inverse(m);
    vec3 o = vec3(inv * vec4(ray.origin, 1.0f));
    vec3 d = vec3(inv * vec4(ray.direction, 0.0f));
    float len = glm::length(d);
    if (len < 1e-8f) return std::nullopt;
    // Flat meshes (planes) get a little thickness so they can be clicked.
    for (int i = 0; i < 3; ++i)
        if (b.max[i] - b.min[i] < 0.02f) {
            b.min[i] -= 0.01f;
            b.max[i] += 0.01f;
        }
    auto hit = geom::raycast(Ray{o, d / len}, b);
    if (!hit) return std::nullopt;
    vec3 local = o + d / len * *hit;
    return glm::length(vec3(m * vec4(local, 1.0f)) - ray.origin);
}

// Everything under the mouse, nearest first: meshes and models by their bounds,
// lights and empties by their icon.
std::vector<Hit> pickAll(Editor& ed, const Projector& pj, vec2 mouse) {
    World& w = ed.world();
    Ray ray = pj.ray(mouse);
    std::vector<Hit> hits;
    for (auto [e, t, mr] : w.view<Transform, MeshRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.mesh || w.pendingDestroy(e)) continue;
        if (auto d = hitBounds(w.worldMatrix(e), mr.mesh->bounds(), ray)) hits.push_back({e, *d});
    }
    for (auto [e, t, mr] : w.view<Transform, ModelRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.model || w.pendingDestroy(e)) continue;
        if (auto d = hitBounds(w.worldMatrix(e), mr.model->bounds, ray)) hits.push_back({e, *d});
    }
    for (auto [e, t] : w.view<Transform>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || w.has<MeshRenderer>(e) || w.has<ModelRenderer>(e)) continue;
        vec3 p = vec3(w.worldMatrix(e)[3]);
        ImVec2 s;
        if (!pj.project(p, s)) continue;
        float dx = s.x - mouse.x, dy = s.y - mouse.y;
        if (dx * dx + dy * dy < 12.0f * 12.0f) hits.push_back({e, glm::length(p - ray.origin) - 0.01f}); // icons win ties
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.distance < b.distance; });
    // An entity can be hit twice (mesh and model); keep the nearest.
    std::vector<Hit> unique;
    for (const Hit& h : hits)
        if (std::none_of(unique.begin(), unique.end(), [&](const Hit& u) { return u.entity == h.entity; })) unique.push_back(h);
    return unique;
}

// World-space bounds of an entity for framing and outlines (unit box around empties).
bool entityBounds(World& w, Entity e, AABB& out) {
    if (auto* mr = w.tryGet<MeshRenderer>(e); mr && mr->mesh) {
        out = mr->mesh->bounds();
        return true;
    }
    if (auto* mr = w.tryGet<ModelRenderer>(e); mr && mr->model) {
        out = mr->model->bounds;
        return true;
    }
    return false;
}

} // namespace

namespace {

// How far one can see from `from` along `dir` before a solid collider, up to `want`.
// The entity itself and shapes around `from` (its own collider may be a separate entity) don't count.
float clearDistance(World& w, Entity self, const vec3& from, const vec3& dir, float want) {
    constexpr float kMargin = 0.15f; // stay off the wall, clear of the near plane
    float best = want + kMargin;
    w.forEachCollider([&](Entity e, const Collider& c) {
        if (e == self || !c.enabled || c.isTrigger) return;
        auto t = geom::raycast(Ray{from, dir}, w.colliderBounds(e, c));
        if (t && *t > 0.0f) best = std::min(best, *t);
    });
    return std::max(best - kMargin, 0.0f);
}

} // namespace

vec3 Editor::frameEntity(Entity e, Camera& cam) {
    World& w = world();
    mat4 m = w.worldMatrix(e);
    vec3 center = vec3(m[3]);
    float radius = 1.0f;
    AABB b;
    if (entityBounds(w, e, b)) {
        center = vec3(m * vec4(b.center(), 1.0f));
        radius = std::max(0.5f, glm::length(vec3(m * vec4(b.halfExtents(), 0.0f))));
    }
    const float want = radius * 2.5f + 1.0f;
    const float closest = radius * 1.2f + 0.3f; // nearer than this the entity doesn't fit the view
    vec3 back = -cam.forward();
    float dist = clearDistance(w, e, center, back, want);
    if (dist < closest) {
        // Blocked this way: look from the side with the most room, turning as little as possible.
        const vec3 start = back;
        for (float degrees : {45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f}) {
            vec3 dir = glm::angleAxis(math::radians(degrees), vec3(0, 1, 0)) * start;
            float d = clearDistance(w, e, center, dir, want);
            if (d > dist + 0.01f) {
                dist = d;
                back = dir;
            }
        }
    }
    cam.position = center + back * std::max(dist, 0.3f);
    if (std::abs(back.y) < 0.999f) cam.lookAt(center); // straight up or down keeps its rotation
    return center;
}

void Editor::updateViewportCamera(float dt) {
    ViewportState& v = m_view;
    ImGuiIO& io = ImGui::GetIO();
    Camera& cam = v.camera;
    Window& win = m_app->window();
    const vec2 delta = v.rawDelta;
    v.rawDelta = vec2(0.0f);
    if (v.speedToast > 0.0f) v.speedToast -= dt;

    if (m_focusRequest != kNullEntity) {
        World& w = world();
        if (w.valid(m_focusRequest)) {
            v.pivot = frameEntity(m_focusRequest, cam);
            vec3 f = cam.forward();
            v.yaw = std::atan2(-f.x, -f.z);
            v.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
        }
        m_focusRequest = kNullEntity;
    }

    // Capture the mouse (hidden, raw deltas) while flying or orbiting so it can't
    // run off the window edge; put the cursor back where it was afterwards.
    auto setCaptured = [&](bool on) {
        if (on == v.captured) return;
        v.captured = on;
        if (on) {
            v.flyRestore = {io.MousePos.x, io.MousePos.y};
            win.setRelativeMouse(true);
        } else {
            win.setRelativeMouse(false);
            SDL_WarpMouseInWindow(win.handle(), v.flyRestore.x, v.flyRestore.y);
        }
    };

    // Playing: the game's camera drives the view.
    if (playing()) {
        v.flying = v.orbiting = false;
        setCaptured(false);
        return;
    }

    // The point the camera orbits and zooms toward: the selection, else 10 m ahead.
    auto updatePivot = [&] {
        if (isSelectedValid()) {
            World& w = world();
            mat4 m = w.worldMatrix(m_selected);
            AABB b;
            v.pivot = entityBounds(w, m_selected, b) ? vec3(m * vec4(b.center(), 1.0f)) : vec3(m[3]);
        } else {
            v.pivot = cam.position + cam.forward() * 10.0f;
        }
    };

    const bool canStart = v.hovered && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing();
    if (canStart && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) v.flying = true;
    if (canStart && io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        v.orbiting = true;
        updatePivot();
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) v.flying = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) v.orbiting = false;
    setCaptured(v.flying || v.orbiting);
    if (v.flying || v.orbiting) ImGui::SetWindowFocus(kViewportWindow);

    const float sensitivity = 0.0035f;
    if (v.flying) {
        v.yaw -= delta.x * sensitivity;
        v.pitch -= delta.y * sensitivity;
        v.pitch = math::clamp(v.pitch, -1.55f, 1.55f);
        if (io.MouseWheel != 0.0f) {
            v.moveSpeed = math::clamp(v.moveSpeed * (io.MouseWheel > 0 ? 1.25f : 1.0f / 1.25f), 0.25f, 200.0f);
            v.speedToast = 1.2f;
        }
        vec3 move{0.0f};
        if (ImGui::IsKeyDown(ImGuiKey_W)) move.z += 1;
        if (ImGui::IsKeyDown(ImGuiKey_S)) move.z -= 1;
        if (ImGui::IsKeyDown(ImGuiKey_D)) move.x += 1;
        if (ImGui::IsKeyDown(ImGuiKey_A)) move.x -= 1;
        if (ImGui::IsKeyDown(ImGuiKey_E)) move.y += 1;
        if (ImGui::IsKeyDown(ImGuiKey_Q)) move.y -= 1;
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        if (glm::dot(move, move) > 0.0f) {
            float speed = v.moveSpeed * (io.KeyShift ? 4.0f : io.KeyCtrl ? 0.25f : 1.0f);
            vec3 dir = cam.right() * move.x + math::kUp * move.y + cam.forward() * move.z;
            cam.position += glm::normalize(dir) * speed * dt;
        }
    } else if (v.orbiting) {
        float dist = std::max(0.1f, glm::length(v.pivot - cam.position));
        v.yaw -= delta.x * sensitivity;
        v.pitch -= delta.y * sensitivity;
        v.pitch = math::clamp(v.pitch, -1.55f, 1.55f);
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        cam.position = v.pivot - cam.forward() * dist;
    } else if (v.hovered) {
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        // Wheel zooms toward what's under the cursor, by a share of the distance to it,
        // so it is fine near small props and still quick across a big level.
        if (io.MouseWheel != 0.0f) {
            Projector pj;
            pj.view = cam.view();
            pj.proj = cam.projection(v.size.x / std::max(v.size.y, 1.0f));
            pj.viewProj = pj.proj * pj.view;
            pj.origin = v.origin;
            pj.size = v.size;
            Ray ray = pj.ray({io.MousePos.x, io.MousePos.y});
            std::vector<Hit> hits = pickAll(*this, pj, {io.MousePos.x, io.MousePos.y});
            float dist = hits.empty() ? glm::length(v.pivot - cam.position) : hits.front().distance;
            dist = math::clamp(dist, 0.5f, 500.0f);
            float step = std::min(dist * 0.2f, dist - 0.2f) * (io.KeyShift ? 3.0f : 1.0f);
            cam.position += ray.direction * io.MouseWheel * std::max(step, 0.05f);
        }
        // Middle mouse pans; the speed matches the distance to the pivot so the
        // scene stays under the cursor.
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) updatePivot();
            float dist = math::clamp(glm::length(v.pivot - cam.position), 1.0f, 500.0f);
            float k = 2.0f * dist * std::tan(cam.fovY * 0.5f) / std::max(v.size.y, 1.0f);
            cam.position += (-cam.right() * io.MouseDelta.x + cam.up() * io.MouseDelta.y) * k;
        }
    }
}

void drawViewport(Editor& ed) {
    Editor::ViewportState& v = ed.viewport();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool open = ImGui::Begin(kViewportWindow, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (!open) {
        v.size = {0, 0};
        v.hovered = v.focused = false;
        ImGui::End();
        return;
    }

    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    v.origin = {pos.x, pos.y};
    v.size = {std::max(avail.x, 1.0f), std::max(avail.y, 1.0f)};

    Renderer& r = ed.app().renderer();
    if (SDL_GPUTexture* tex = r.sceneTexture()) {
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex))), avail);
    } else {
        ImGui::Dummy(avail);
    }
    v.hovered = ImGui::IsItemHovered();
    v.focused = ImGui::IsWindowFocused();
    // In play mode a click into the viewport gives the game the keyboard.
    if (ed.playing() && v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ImGui::SetWindowFocus();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(pos, ImVec2(pos.x + avail.x, pos.y + avail.y), true);

    // The camera the image was rendered with.
    const Scene* scene = ed.app().scene();
    const Camera& cam = ed.playing() ? scene->camera : (v.gameCamera ? ed.settings().camera : v.camera);
    Projector pj;
    pj.view = cam.view();
    pj.proj = cam.projection(v.size.x / v.size.y);
    pj.viewProj = pj.proj * pj.view;
    pj.origin = v.origin;
    pj.size = v.size;

    World& w = ed.world();
    const bool editing = !ed.playing();
    if (editing && v.showGrid) drawGrid(pj, dl, cam.position);

    if (editing && v.showIcons) {
        for (auto [e, t, light] : w.view<Transform, PointLightComponent>().each()) {
            (void)t;
            if (w.pendingDestroy(e)) continue;
            ImVec2 s;
            if (!pj.project(vec3(w.worldMatrix(e)[3]), s)) continue;
            ImU32 c = rgba(light.color.r, light.color.g, light.color.b, light.enabled ? 1.0f : 0.35f);
            dl->AddCircleFilled(s, 6.0f, c);
            dl->AddCircle(s, 8.0f, rgba(0, 0, 0, 0.7f), 0, 1.5f);
        }
    }

    if (editing) {
        drawGameplayGizmos(ed, dl,
                           {[&](const vec3& p, ImVec2& out) { return pj.project(p, out); },
                            [&](const vec3& a, const vec3& b, ImU32 c, float t) { pj.line(dl, a, b, c, t); }});
    }

    // Hover: a faint box around what a click would select.
    v.hoverEntity = kNullEntity;
    if (editing && v.hovered && !v.flying && !v.orbiting && !ImGuizmo::IsUsing()) {
        ImVec2 m = ImGui::GetMousePos();
        std::vector<Hit> hits = pickAll(ed, pj, {m.x, m.y});
        if (!hits.empty()) v.hoverEntity = hits.front().entity;
        AABB b;
        if (v.hoverEntity != ed.selected() && v.hoverEntity != kNullEntity && entityBounds(w, v.hoverEntity, b))
            drawBox(pj, dl, w.worldMatrix(v.hoverEntity), b, rgba(1.0f, 1.0f, 1.0f, 0.25f));
    }

    // Selection outline, light radius and gizmo.
    if (ed.isSelectedValid()) {
        Entity sel = ed.selected();
        mat4 model = w.worldMatrix(sel);
        AABB selBounds;
        if (entityBounds(w, sel, selBounds)) drawBox(pj, dl, model, selBounds, rgba(1.0f, 0.62f, 0.2f, 0.9f));
        if (auto* light = w.tryGet<PointLightComponent>(sel)) {
            Transform wt = Transform::fromMatrix(model);
            vec3 p = wt.position + wt.rotation * light->offset;
            ImU32 c = rgba(light->color.r, light->color.g, light->color.b, 0.55f);
            drawCircle(pj, dl, p, light->radius, math::kRight, vec3(0, 0, 1), c);
            drawCircle(pj, dl, p, light->radius, math::kRight, math::kUp, c);
            drawCircle(pj, dl, p, light->radius, vec3(0, 0, 1), math::kUp, c);
        }

        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(dl);
        ImGuizmo::SetRect(pos.x, pos.y, avail.x, avail.y);
        ImGuizmo::OPERATION op = v.gizmoOperation == 0 ? ImGuizmo::TRANSLATE : v.gizmoOperation == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        ImGuizmo::MODE mode = (v.gizmoLocal || op == ImGuizmo::SCALE) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
        vec3 snap{0.0f};
        if (v.snap != ImGui::GetIO().KeyCtrl) { // Ctrl inverts the snap toggle while dragging
            float s = op == ImGuizmo::TRANSLATE ? v.snapTranslate : op == ImGuizmo::ROTATE ? v.snapRotateDeg : v.snapScale;
            snap = vec3(s);
        }
        mat4 edited = model;
        bool snapping = snap.x > 0.0f;
        if (ImGuizmo::Manipulate(glm::value_ptr(pj.view), glm::value_ptr(pj.proj), op, mode, glm::value_ptr(edited), nullptr,
                                 snapping ? glm::value_ptr(snap) : nullptr)) {
            if (!v.gizmoWasUsing) ed.recordUndo(op == ImGuizmo::TRANSLATE ? "Move" : op == ImGuizmo::ROTATE ? "Rotate" : "Scale", "gizmo");
            Entity parent = w.parent(sel);
            mat4 parentWorld = parent != kNullEntity ? w.worldMatrix(parent) : mat4(1.0f);
            w.setTransformImmediate(sel, Transform::fromMatrix(glm::inverse(parentWorld) * edited));
            ed.markDirty();
        }
        bool using_ = ImGuizmo::IsUsing();
        if (v.gizmoWasUsing && !using_) ed.endUndoMerge();
        v.gizmoWasUsing = using_;
    } else {
        v.gizmoWasUsing = false;
    }

    // Click to select: on release, and only if the mouse didn't drag (so a click that
    // starts a camera move or misses the gizmo doesn't change the selection). Clicking
    // the same spot again cycles through everything under it, nearest first.
    if (editing && v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt && !ImGuizmo::IsOver() &&
        !ImGuizmo::IsUsing()) {
        ImVec2 m = ImGui::GetMousePos();
        v.pressed = true;
        v.pressPos = {m.x, m.y};
    }
    if (v.pressed && (!editing || ImGuizmo::IsUsing() || v.orbiting)) v.pressed = false;
    if (v.pressed && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        v.pressed = false;
        ImVec2 m = ImGui::GetMousePos();
        vec2 mouse{m.x, m.y};
        if (glm::length(mouse - v.pressPos) < 5.0f) {
            std::vector<Hit> hits = pickAll(ed, pj, mouse);
            std::vector<Entity> stack;
            for (const Hit& h : hits) stack.push_back(h.entity);
            Entity next = stack.empty() ? kNullEntity : stack.front();
            const bool sameSpot = glm::length(mouse - v.pickStackPos) < 4.0f && stack == v.pickStack;
            if (sameSpot && !stack.empty()) {
                auto it = std::find(stack.begin(), stack.end(), ed.selected());
                if (it != stack.end()) next = (it + 1 == stack.end()) ? stack.front() : *(it + 1);
            }
            v.pickStack = std::move(stack);
            v.pickStackPos = mouse;
            ed.select(next);
        }
    }

    // Keyboard: W/E/R gizmo, F focus, Delete.
    if (editing && (v.hovered || v.focused) && !v.flying && !ImGui::GetIO().WantTextInput && !ImGui::GetIO().KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) v.gizmoOperation = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_E, false)) v.gizmoOperation = 1;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) v.gizmoOperation = 2;
        if (ImGui::IsKeyPressed(ImGuiKey_F, false) && ed.isSelectedValid()) ed.focus(ed.selected());
        if (v.focused && ImGui::IsKeyPressed(ImGuiKey_Delete, false) && ed.isSelectedValid()) ed.destroy(ed.selected());
    }

    // Corner hint.
    const char* hint = ed.playing() ? (ed.mode() == Mode::Paused ? "PAUSED  (F5 stop)" : "PLAYING  (click to focus, Shift+F1 release mouse, F5 stop)")
                       : v.gameCamera ? "Game camera preview"
                                      : "RMB + WASD/QE fly (wheel: speed), Alt+LMB orbit, wheel zoom, MMB pan, F focus, W/E/R gizmo";
    ImVec2 tp(pos.x + 10, pos.y + 8);
    dl->AddText(ImVec2(tp.x + 1, tp.y + 1), rgba(0, 0, 0, 0.8f), hint);
    dl->AddText(tp, ed.playing() ? rgba(1.0f, 0.75f, 0.35f, 1.0f) : rgba(1, 1, 1, 0.6f), hint);
    if (editing && v.speedToast > 0.0f) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "Fly speed %.1f m/s", v.moveSpeed);
        ImVec2 ts = ImGui::CalcTextSize(buf);
        ImVec2 c(pos.x + avail.x * 0.5f - ts.x * 0.5f, pos.y + avail.y - ts.y - 16.0f);
        dl->AddRectFilled(ImVec2(c.x - 8, c.y - 4), ImVec2(c.x + ts.x + 8, c.y + ts.y + 4), rgba(0, 0, 0, 0.6f), 4.0f);
        dl->AddText(c, rgba(1, 1, 1, std::min(1.0f, v.speedToast * 2.0f)), buf);
    }
    if (ed.playing()) dl->AddRect(pos, ImVec2(pos.x + avail.x, pos.y + avail.y), rgba(1.0f, 0.6f, 0.2f, 0.8f), 0, 0, 2.0f);
    dl->PopClipRect();

    // Drop a mesh from the Assets panel onto the viewport to create an entity.
    if (editing && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("SD_MESH")) {
            std::string name(static_cast<const char*>(p->Data));
            Entity e = ed.createEntity("empty");
            ed.world().add<MeshRenderer>(e, ed.meshes().get(name), solidMaterial(vec4(0.8f, 0.8f, 0.8f, 1.0f)));
            ed.world().get<Name>(e).value = name;
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::End();
}

} // namespace sd::editor
