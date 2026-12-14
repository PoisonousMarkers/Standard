// Viewport: shows the rendered scene, flies the editor camera, picks entities,
// and draws the grid, light icons, selection box and the transform gizmo.
#include "Editor.h"
#include <imgui.h>
#include <ImGuizmo.h> // after imgui.h
#include <limits>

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

Entity pick(Editor& ed, const Projector& pj, vec2 mouse) {
    World& w = ed.world();
    Ray ray = pj.ray(mouse);
    Entity best = kNullEntity;
    float bestT = std::numeric_limits<float>::max();
    for (auto [e, t, mr] : w.view<Transform, MeshRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.mesh || w.pendingDestroy(e)) continue;
        mat4 m = w.worldMatrix(e);
        mat4 inv = glm::inverse(m);
        vec3 o = vec3(inv * vec4(ray.origin, 1.0f));
        vec3 d = vec3(inv * vec4(ray.direction, 0.0f));
        float len = glm::length(d);
        if (len < 1e-8f) continue;
        AABB b = mr.mesh->bounds();
        // Flat meshes (planes) get a little thickness so they can be clicked.
        for (int i = 0; i < 3; ++i)
            if (b.max[i] - b.min[i] < 0.02f) {
                b.min[i] -= 0.01f;
                b.max[i] += 0.01f;
            }
        if (auto hit = geom::raycast(Ray{o, d / len}, b)) {
            vec3 local = o + d / len * *hit;
            float worldT = glm::length(vec3(m * vec4(local, 1.0f)) - ray.origin);
            if (worldT < bestT) {
                bestT = worldT;
                best = e;
            }
        }
    }
    // Lights and empties: click near their icon.
    for (auto [e, t] : w.view<Transform>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || w.has<MeshRenderer>(e)) continue;
        vec3 p = vec3(w.worldMatrix(e)[3]);
        ImVec2 s;
        if (!pj.project(p, s)) continue;
        float dx = s.x - mouse.x, dy = s.y - mouse.y;
        if (dx * dx + dy * dy < 12.0f * 12.0f) {
            float dist = glm::length(p - ray.origin);
            if (dist < bestT) {
                bestT = dist;
                best = e;
            }
        }
    }
    return best;
}

} // namespace

void Editor::updateViewportCamera(float dt) {
    ViewportState& v = m_view;
    ImGuiIO& io = ImGui::GetIO();
    Camera& cam = v.camera;

    if (m_focusRequest != kNullEntity) {
        World& w = world();
        if (w.valid(m_focusRequest)) {
            mat4 m = w.worldMatrix(m_focusRequest);
            vec3 center = vec3(m[3]);
            float radius = 1.0f;
            if (auto* mr = w.tryGet<MeshRenderer>(m_focusRequest); mr && mr->mesh) {
                AABB b = mr->mesh->bounds();
                center = vec3(m * vec4(b.center(), 1.0f));
                vec3 ext = vec3(m * vec4(b.halfExtents(), 0.0f));
                radius = std::max(0.5f, glm::length(ext));
            }
            cam.position = center - cam.forward() * (radius * 2.5f + 1.0f);
        }
        m_focusRequest = kNullEntity;
    }

    // Playing: the game's camera drives the view.
    if (playing()) {
        v.flying = false;
        return;
    }

    if (v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) v.flying = true;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) v.flying = false;

    if (v.flying) {
        ImGui::SetWindowFocus(kViewportWindow);
        v.yaw -= io.MouseDelta.x * 0.0035f;
        v.pitch -= io.MouseDelta.y * 0.0035f;
        v.pitch = math::clamp(v.pitch, -1.55f, 1.55f);
        if (io.MouseWheel != 0.0f) v.moveSpeed = math::clamp(v.moveSpeed * (io.MouseWheel > 0 ? 1.2f : 1.0f / 1.2f), 0.5f, 200.0f);
        vec3 move{0.0f};
        if (ImGui::IsKeyDown(ImGuiKey_W)) move.z += 1;
        if (ImGui::IsKeyDown(ImGuiKey_S)) move.z -= 1;
        if (ImGui::IsKeyDown(ImGuiKey_D)) move.x += 1;
        if (ImGui::IsKeyDown(ImGuiKey_A)) move.x -= 1;
        if (ImGui::IsKeyDown(ImGuiKey_E)) move.y += 1;
        if (ImGui::IsKeyDown(ImGuiKey_Q)) move.y -= 1;
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        if (glm::dot(move, move) > 0.0f) {
            float speed = v.moveSpeed * (io.KeyShift ? 4.0f : 1.0f);
            vec3 dir = cam.right() * move.x + math::kUp * move.y + cam.forward() * move.z;
            cam.position += glm::normalize(dir) * speed * dt;
        }
    } else if (v.hovered) {
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        // Wheel dollies, middle mouse pans.
        if (io.MouseWheel != 0.0f) cam.position += cam.forward() * io.MouseWheel * std::max(1.0f, v.moveSpeed * 0.15f);
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            float k = 0.01f * std::max(1.0f, v.moveSpeed * 0.25f);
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

    if (v.showIcons) {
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

    // Selection outline, light radius and gizmo.
    if (ed.isSelectedValid()) {
        Entity sel = ed.selected();
        mat4 model = w.worldMatrix(sel);
        if (auto* mr = w.tryGet<MeshRenderer>(sel); mr && mr->mesh) drawBox(pj, dl, model, mr->mesh->bounds(), rgba(1.0f, 0.62f, 0.2f, 0.9f));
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

    // Click to select (not when the click lands on the gizmo).
    if (editing && v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing()) {
        ImVec2 m = ImGui::GetMousePos();
        ed.select(pick(ed, pj, {m.x, m.y}));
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
    const char* hint = ed.playing() ? (ed.mode() == Mode::Paused ? "PAUSED  (F5 stop)" : "PLAYING  (click to focus, F5 stop)")
                       : v.gameCamera ? "Game camera preview"
                                      : "RMB + WASD/QE fly, wheel zoom, MMB pan, F focus, W/E/R gizmo";
    ImVec2 tp(pos.x + 10, pos.y + 8);
    dl->AddText(ImVec2(tp.x + 1, tp.y + 1), rgba(0, 0, 0, 0.8f), hint);
    dl->AddText(tp, ed.playing() ? rgba(1.0f, 0.75f, 0.35f, 1.0f) : rgba(1, 1, 1, 0.6f), hint);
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
