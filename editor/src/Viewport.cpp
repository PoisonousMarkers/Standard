// Viewport: shows the rendered scene, flies the editor camera, picks entities,
// and draws the grid, light icons, selection box and the transform gizmo.
#include "Editor.h"
#include "AnimationPreview.h"
#include "AudioTools.h"
#include "FluidTools.h"
#include "NavigationTools.h"
#include "LightingTools.h"
#include "SnapTools.h"
#include "TimelinePanel.h"
#include "TerrainTools.h"
#include "GameplayWidgets.h"
#include "ParticleWidgets.h"
#include "physics/PhysicsComponents.h"
#include "Theme.h"
#include "ViewportOverlay.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <imgui.h>
#include <ImGuizmo.h> // after imgui.h
#include <cfloat>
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

// The grid: on the ground (y = 0) in perspective views, in the plane facing the camera
// in orthographic ones. Its spacing follows the camera height (or the orthographic view
// size): 1 m cells close up, then 10 m, then 100 m, cross-fading between them; every
// tenth line is stronger and the lines through the origin show the axis colours.
// In perspective it fades out with distance, so it never ends in a hard edge.
void drawGrid(const Projector& pj, ImDrawList* dl, const Camera& cam, float cellSize, float fadeScale, float aspect) {
    const vec3 fwd = cam.forward();
    int k = 1; // plane normal axis
    if (cam.orthographic) {
        const vec3 a = glm::abs(fwd);
        k = a.x > a.y && a.x > a.z ? 0 : (a.y >= a.z ? 1 : 2);
    }
    const int u = (k + 1) % 3, w = (k + 2) % 3;
    const float base = std::max(cellSize, 0.001f);

    float scale, extent;
    vec3 center = cam.position;
    if (cam.orthographic) {
        scale = cam.orthoSize / (base * 8.0f);
        extent = cam.orthoSize * std::max(aspect, 1.0f) * 1.6f / std::max(std::abs(fwd[k]), 0.2f);
        if (std::abs(fwd[k]) > 1e-4f) center = cam.position - fwd * (cam.position[k] / fwd[k]);
    } else {
        scale = std::max(std::abs(cam.position[k]), 0.5f) / (base * 3.0f);
        extent = 0.0f; // set below from the step
    }
    const float lv = std::max(0.0f, std::log10(std::max(scale, 1e-6f)));
    const float level = std::floor(lv), frac = lv - level;
    const float step = base * std::pow(10.0f, level), major = step * 10.0f;
    const float fadeDist = (std::abs(cam.position[k]) * 6.0f + step * 30.0f) * std::max(fadeScale, 0.05f);
    if (!cam.orthographic) extent = fadeDist;
    const int n = std::min(250, static_cast<int>(std::ceil(extent / step)));
    center[k] = 0.0f;
    const float cu = std::floor(center[u] / major) * major, cw = std::floor(center[w] / major) * major;
    const vec3 axisColor[3] = {{0.92f, 0.33f, 0.33f}, {0.45f, 0.82f, 0.32f}, {0.35f, 0.52f, 0.95f}};

    // One grid line along axis `along` at coordinate `at` on the other plane axis.
    auto gridLine = [&](int along, int across, float at, float alongCenter) {
        const bool axis = std::abs(at) < step * 0.01f;
        const bool isMajor = std::abs(std::remainder(at, major)) < step * 0.01f;
        float alpha = axis ? 0.75f : isMajor ? 0.17f : 0.075f * (1.0f - frac);
        if (alpha < 0.004f) return;
        vec3 color = axis ? axisColor[along] : vec3(1.0f);
        vec3 a{0.0f}, b{0.0f};
        a[across] = b[across] = at;
        a[along] = alongCenter - extent;
        b[along] = alongCenter + extent;
        if (cam.orthographic) {
            pj.line(dl, a, b, rgba(color.r, color.g, color.b, alpha), axis ? 1.5f : 1.0f);
            return;
        }
        // Perspective: short pieces, each faded by its distance from the camera.
        const int pieces = 16;
        for (int i = 0; i < pieces; ++i) {
            const vec3 p0 = glm::mix(a, b, static_cast<float>(i) / pieces), p1 = glm::mix(a, b, static_cast<float>(i + 1) / pieces);
            const float d = glm::length((p0 + p1) * 0.5f - cam.position);
            const float fade = 1.0f - glm::smoothstep(fadeDist * 0.3f, fadeDist, d);
            if (fade <= 0.01f) continue;
            pj.line(dl, p0, p1, rgba(color.r, color.g, color.b, alpha * fade), axis ? 1.5f : 1.0f);
        }
    };
    for (int i = -n; i <= n; ++i) {
        gridLine(w, u, cu + static_cast<float>(i) * step, cw); // lines along w, spaced along u
        gridLine(u, w, cw + static_cast<float>(i) * step, cu); // lines along u, spaced along w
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

vec3 anyPerpendicular(const vec3& v) {
    return std::abs(v.x) < 0.9f ? glm::normalize(glm::cross(v, vec3(1, 0, 0))) : glm::normalize(glm::cross(v, vec3(0, 1, 0)));
}

// The colour an emitter's icon gets: its early-life colour, brightened.
vec3 emitterIconColor(const ParticleEmitter& em) {
    vec3 c = vec3(em.colorOverLife.evaluate(0.15f));
    const float m = std::max(c.r, std::max(c.g, c.b));
    c = m > 0.05f ? c / m : vec3(1.0f, 0.62f, 0.25f);
    return glm::mix(c, vec3(1.0f), 0.15f);
}

// Where a selected emitter spawns particles (ParticleEmitter::shape) and which way they go.
void drawEmitterShape(const Projector& pj, ImDrawList* dl, World& w, Entity e, const ParticleEmitter& em) {
    const mat4 m = w.worldMatrix(e);
    const Transform wt = Transform::fromMatrix(m);
    const float scale = std::max({std::abs(wt.scale.x), std::abs(wt.scale.y), std::abs(wt.scale.z), 1e-4f});
    const vec3 origin = wt.position;
    const vec3 dir = glm::length(em.direction) > 1e-6f ? glm::normalize(wt.rotation * em.direction) : wt.rotation * vec3(0, 1, 0);
    const vec3 u = anyPerpendicular(dir), v = glm::cross(dir, u);
    const vec3 ic = emitterIconColor(em);
    const ImU32 color = rgba(ic.r, ic.g, ic.b, 0.7f), faint = rgba(ic.r, ic.g, ic.b, 0.35f);
    const float angle = math::radians(std::clamp(em.angle, 0.0f, 89.0f));
    const float len = 1.0f * scale;
    auto spread = [&](float baseRadius) { // cone of directions from a base disc
        const float top = baseRadius + std::tan(angle) * len;
        if (baseRadius > 1e-4f) drawCircle(pj, dl, origin, baseRadius, u, v, color);
        drawCircle(pj, dl, origin + dir * len, top, u, v, faint);
        for (int i = 0; i < 4; ++i) {
            const float a = static_cast<float>(i) * math::kPi * 0.5f;
            const vec3 side = u * std::cos(a) + v * std::sin(a);
            pj.line(dl, origin + side * baseRadius, origin + dir * len + side * top, faint);
        }
    };
    switch (em.shape) {
    case EmitterShape::Point:
        if (em.angle >= 179.0f) {
            drawCircle(pj, dl, origin, 0.25f * scale, u, v, faint);
            drawCircle(pj, dl, origin, 0.25f * scale, dir, u, faint);
        } else {
            spread(0.0f);
        }
        break;
    case EmitterShape::Sphere: {
        const float r = std::max(em.radius, 0.0f) * scale;
        drawCircle(pj, dl, origin, r, u, v, color);
        drawCircle(pj, dl, origin, r, dir, u, color);
        drawCircle(pj, dl, origin, r, dir, v, color);
        break;
    }
    case EmitterShape::Box: {
        const vec3 h = glm::abs(em.boxSize) * 0.5f;
        drawBox(pj, dl, m, AABB{-h, h}, color);
        break;
    }
    case EmitterShape::Cone: spread(std::max(em.radius, 0.0f) * scale); break;
    }
    // Direction arrow.
    const vec3 tip = origin + dir * len * 0.6f;
    pj.line(dl, origin, tip, color, 1.5f);
    pj.line(dl, tip, tip - dir * 0.12f * scale + u * 0.06f * scale, color, 1.5f);
    pj.line(dl, tip, tip - dir * 0.12f * scale - u * 0.06f * scale, color, 1.5f);
}

// A selected entity's PhysicsJoint: anchor, axis, limits and what it connects to.
void drawJointGizmo(const Projector& pj, ImDrawList* dl, Editor& ed, Entity e, const PhysicsJoint& j, float ui) {
    World& w = ed.world();
    const mat4 m = w.worldMatrix(e);
    const quat rot = Transform::fromMatrix(m).rotation;
    const vec3 anchor = vec3(m * vec4(j.anchor, 1.0f));
    const ImU32 orange = rgba(1.0f, 0.55f, 0.1f, 0.95f), cyan = rgba(0.2f, 0.95f, 1.0f, 0.95f), cyanFaint = rgba(0.2f, 0.95f, 1.0f, 0.4f);
    const bool otherValid = j.other != kNullEntity && w.valid(j.other) && w.has<Transform>(j.other);

    // What it is attached to: the other anchor (Distance) or the other body, dashed.
    vec3 other = anchor;
    if (j.type == PhysicsJoint::Type::Distance) other = otherValid ? vec3(w.worldMatrix(j.other) * vec4(j.otherAnchor, 1.0f)) : j.otherAnchor;
    else if (otherValid) other = vec3(w.worldMatrix(j.other)[3]);
    if (glm::length(other - anchor) > 1e-3f) {
        const int dashes = 12;
        for (int i = 0; i < dashes; i += 2)
            pj.line(dl, glm::mix(anchor, other, static_cast<float>(i) / dashes), glm::mix(anchor, other, static_cast<float>(i + 1) / dashes), orange, 1.5f);
        if (ImVec2 so; pj.project(other, so)) dl->AddCircle(so, 4.0f * ui, orange, 12, 1.5f);
    }

    const bool hasAxis = j.type == PhysicsJoint::Type::Hinge || j.type == PhysicsJoint::Type::Slider || j.type == PhysicsJoint::Type::Cone;
    if (hasAxis) {
        const vec3 axis = rot * (glm::length(j.axis) > 1e-6f ? glm::normalize(j.axis) : vec3(0, 1, 0));
        const vec3 u = anyPerpendicular(axis), v = glm::cross(axis, u);
        const vec3 tip = anchor + axis * 0.7f;
        pj.line(dl, anchor - axis * 0.4f, anchor, cyanFaint, 2.0f);
        pj.line(dl, anchor, tip, cyan, 2.0f);
        pj.line(dl, tip, tip - axis * 0.14f + u * 0.07f, cyan, 2.0f);
        pj.line(dl, tip, tip - axis * 0.14f - u * 0.07f, cyan, 2.0f);
        if (j.type == PhysicsJoint::Type::Hinge) {
            drawCircle(pj, dl, anchor, 0.3f, u, v, cyanFaint);
        } else if (j.type == PhysicsJoint::Type::Cone) {
            const float a = math::radians(std::clamp(j.coneAngle, 0.0f, 89.0f));
            const float r = std::tan(a) * 0.5f;
            drawCircle(pj, dl, anchor + axis * 0.5f, r, u, v, cyanFaint);
            for (int i = 0; i < 4; ++i) {
                const float t = static_cast<float>(i) * math::kPi * 0.5f;
                pj.line(dl, anchor, anchor + axis * 0.5f + (u * std::cos(t) + v * std::sin(t)) * r, cyanFaint);
            }
        } else if (j.type == PhysicsJoint::Type::Slider && j.limited) {
            const ImU32 yellow = rgba(1.0f, 0.85f, 0.2f, 0.9f);
            const vec3 lo = anchor + axis * std::min(j.minLimit, 0.0f), hi = anchor + axis * std::max(j.maxLimit, 0.0f);
            pj.line(dl, lo, hi, yellow, 2.0f);
            for (const vec3& p : {lo, hi}) pj.line(dl, p - u * 0.08f, p + u * 0.08f, yellow, 2.0f);
        }
    }

    // The anchor itself, and a label.
    ImVec2 sa;
    if (!pj.project(anchor, sa)) return;
    const float r = 5.5f * ui;
    const ImVec2 diamond[4] = {ImVec2(sa.x, sa.y - r), ImVec2(sa.x + r, sa.y), ImVec2(sa.x, sa.y + r), ImVec2(sa.x - r, sa.y)};
    dl->AddConvexPolyFilled(diamond, 4, orange);
    dl->AddPolyline(diamond, 4, rgba(0.05f, 0.05f, 0.06f, 0.9f), ImDrawFlags_Closed, 1.0f);
    static const char* kTypes[] = {"Fixed", "Hinge", "Slider", "Distance", "Point", "Cone"};
    const int ti = std::clamp(static_cast<int>(j.type), 0, 5);
    char text[96];
    std::snprintf(text, sizeof(text), ICON_FA_LINK " %s %s %s%s", kTypes[ti], "\xe2\x86\x92",
                  otherValid ? ed.entityLabel(j.other).c_str() : "world", j.broken ? " (broken)" : "");
    const ImVec2 tp(sa.x - ImGui::CalcTextSize(text).x - 9.0f * ui, sa.y + 6.0f * ui); // below left: clear of the gizmo's arrows
    dl->AddText(ImVec2(tp.x + 1, tp.y + 1), rgba(0, 0, 0, 0.8f), text);
    dl->AddText(tp, orange, text);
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
// selectable: leave out what a click can't select (hidden and locked entities).
std::vector<Hit> pickAll(Editor& ed, const Projector& pj, vec2 mouse, bool selectable = true) {
    World& w = ed.world();
    Ray ray = pj.ray(mouse);
    std::vector<Hit> hits;
    auto skip = [&](Entity e) { return w.pendingDestroy(e) || ed.isHidden(e) || (selectable && ed.isLocked(e)); };
    for (auto [e, t, mr] : w.view<Transform, MeshRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.mesh || skip(e)) continue;
        if (auto d = hitBounds(w.worldMatrix(e), mr.mesh->bounds(), ray)) hits.push_back({e, *d});
    }
    for (auto [e, t, mr] : w.view<Transform, ModelRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.model || skip(e)) continue;
        if (auto d = hitBounds(w.worldMatrix(e), mr.model->bounds, ray)) hits.push_back({e, *d});
    }
    for (auto [e, t] : w.view<Transform>().each()) {
        (void)t;
        // Empties, lights, particle emitters and audio sources (even on a mesh) are picked by their icon.
        if (skip(e) || ((w.has<MeshRenderer>(e) || w.has<ModelRenderer>(e)) && !w.has<ParticleEmitter>(e) && !w.has<AudioSource>(e))) continue;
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

// Does the segment a-b touch the rectangle? (Liang-Barsky clip.)
bool segmentTouchesRect(vec2 a, vec2 b, vec2 rmin, vec2 rmax) {
    float t0 = 0.0f, t1 = 1.0f;
    const vec2 d = b - a;
    for (int axis = 0; axis < 2; ++axis) {
        if (std::abs(d[axis]) < 1e-6f) {
            if (a[axis] < rmin[axis] || a[axis] > rmax[axis]) return false;
            continue;
        }
        float ta = (rmin[axis] - a[axis]) / d[axis], tb = (rmax[axis] - a[axis]) / d[axis];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    return true;
}

// Box select: entities whose bounding box, as drawn on screen, has an edge that
// touches the rectangle; lights and empties by their position. Not selected:
// something so big that the whole rectangle lies inside one of its faces (the floor
// under a drag), and plain parents that only hold other entities (their children
// are what the box is after).
std::vector<Entity> marqueeHits(Editor& ed, const Projector& pj, vec2 rmin, vec2 rmax) {
    World& w = ed.world();
    std::vector<Entity> parents;
    for (auto [e, p] : w.view<Parent>().each())
        if (!w.pendingDestroy(e)) parents.push_back(p.value);
    std::vector<Entity> out;
    for (auto [e, t] : w.view<Transform>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || ed.isHidden(e) || ed.isLocked(e)) continue;
        if (auto* mr = w.tryGet<MeshRenderer>(e); mr && !mr->visible) continue;
        if (auto* mr = w.tryGet<ModelRenderer>(e); mr && !mr->visible) continue;
        mat4 m = w.worldMatrix(e);
        AABB b;
        const bool boxed = entityBounds(w, e, b);
        if (!boxed && !w.has<PointLightComponent>(e) && std::find(parents.begin(), parents.end(), e) != parents.end()) continue;
        vec2 corners[8];
        bool allVisible = boxed;
        for (int i = 0; allVisible && i < 8; ++i) {
            vec3 p{(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
            ImVec2 s;
            if (pj.project(vec3(m * vec4(p, 1.0f)), s)) corners[i] = {s.x, s.y};
            else allVisible = false; // partly behind the camera: fall back to its centre
        }
        if (allVisible) {
            const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            bool touches = false;
            for (auto& edge : edges)
                if (segmentTouchesRect(corners[edge[0]], corners[edge[1]], rmin, rmax)) touches = true;
            if (touches) out.push_back(e);
            continue;
        }
        vec3 center = boxed ? vec3(m * vec4(b.center(), 1.0f)) : vec3(m[3]);
        ImVec2 s;
        if (pj.project(center, s) && s.x >= rmin.x && s.x <= rmax.x && s.y >= rmin.y && s.y <= rmax.y) out.push_back(e);
    }
    std::sort(out.begin(), out.end(), [](Entity a, Entity b) { return entt::to_integral(a) < entt::to_integral(b); });
    return out;
}

vec3 axisScale(const mat4& m) { return {glm::length(vec3(m[0])), glm::length(vec3(m[1])), glm::length(vec3(m[2]))}; }

// Applies one gizmo step (the gizmo's matrix went from `from` to `to`) to every
// entity in `roots`: moved and rotated around the gizmo's position, or scaled away
// from it along the gizmo's axes.
void applyGizmo(World& w, const std::vector<Entity>& roots, ImGuizmo::OPERATION op, const mat4& from, const mat4& to) {
    auto parentWorld = [&](Entity e) {
        Entity parent = w.parent(e);
        return parent != kNullEntity ? w.worldMatrix(parent) : mat4(1.0f);
    };
    if (op != ImGuizmo::SCALE) {
        const mat4 delta = to * glm::inverse(from);
        for (Entity e : roots) {
            const Transform old = w.get<Transform>(e);
            Transform t = Transform::fromMatrix(glm::inverse(parentWorld(e)) * delta * w.worldMatrix(e));
            t.scale = old.scale; // decomposing would let it drift
            if (op == ImGuizmo::TRANSLATE) t.rotation = old.rotation;
            w.setTransformImmediate(e, t);
        }
        return;
    }
    const vec3 s0 = axisScale(from), s1 = axisScale(to);
    vec3 ratio{1.0f};
    for (int i = 0; i < 3; ++i)
        if (s0[i] > 1e-6f) ratio[i] = s1[i] / s0[i];
    mat3 basis{1.0f};
    for (int i = 0; i < 3; ++i)
        if (s0[i] > 1e-6f) basis[i] = vec3(from[i]) / s0[i];
    const vec3 pivot = vec3(from[3]);
    for (Entity e : roots) {
        Transform t = w.get<Transform>(e);
        const vec3 at = vec3(w.worldMatrix(e)[3]);
        const vec3 moved = pivot + basis * (ratio * (glm::transpose(basis) * (at - pivot)));
        t.position = vec3(glm::inverse(parentWorld(e)) * vec4(moved, 1.0f));
        t.scale *= ratio;
        w.setTransformImmediate(e, t);
    }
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
    const float tanHalf = std::tan(cam.fovY * 0.5f);

    // Frame one entity (focus) or everything selected (focusSelection), smoothly.
    if (m_focusRequest != kNullEntity || m_focusSelection) {
        AABB b;
        if (m_focusRequest != kNullEntity ? entityWorldBounds(m_focusRequest, b) : selectionBounds(b)) {
            const float radius = std::max(0.75f, glm::length(b.halfExtents()));
            const float dist = cam.orthographic ? radius * 1.3f / tanHalf : radius * 2.0f + 1.0f;
            finishCameraMove();
            startCameraMove(b.center(), dist, v.yaw, v.pitch, cam.orthographic, !playing());
        }
    }
    m_focusRequest = kNullEntity;
    m_focusSelection = false;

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

    // A view switch, bookmark or framing in progress owns the camera.
    if (v.move.active) {
        updateCameraMove(dt);
        v.flying = v.orbiting = false;
        setCaptured(false);
        return;
    }

    // The point the camera orbits and zooms toward: the selection, else what is ahead.
    auto updatePivot = [&] {
        AABB b;
        if (selectionBounds(b)) v.pivot = b.center();
        else v.pivot = cam.position + cam.forward() * (cam.orthographic ? 200.0f : 10.0f);
    };

    const bool canStart = v.hovered && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing();
    if (canStart && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        v.flying = true;
        // Flying is a perspective thing (like Blender's auto-perspective): leave the
        // orthographic view where it is, seen in perspective.
        if (cam.orthographic) {
            const vec3 focus = cam.position + cam.forward() * 200.0f;
            const float dist = cam.orthoSize / tanHalf;
            cam.orthographic = false;
            cam.position = focus - cam.forward() * dist;
            v.viewAxis = ViewAxis::Perspective;
        }
    }
    if (canStart && io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        v.orbiting = true;
        updatePivot();
        if (v.viewAxis != ViewAxis::Perspective) v.viewAxis = cam.orthographic ? ViewAxis::User : ViewAxis::Perspective;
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
        v.pitch = math::clamp(v.pitch, -1.5707f, 1.5707f);
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        cam.position = v.pivot - cam.forward() * dist;
    } else if (v.hovered) {
        terrainToolWheel(*this); // Ctrl / Shift + wheel belong to the terrain brush while its tool is on
        cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
        Projector pj;
        pj.view = cam.view();
        pj.proj = cam.projection(v.size.x / std::max(v.size.y, 1.0f));
        pj.viewProj = pj.proj * pj.view;
        pj.origin = v.origin;
        pj.size = v.size;
        if (io.MouseWheel != 0.0f && cam.orthographic) {
            // Orthographic zoom changes the view size, keeping the point under the cursor in place.
            const float factor = std::pow(0.85f, io.MouseWheel * (io.KeyShift ? 3.0f : 1.0f));
            const float size = math::clamp(cam.orthoSize * factor, 0.05f, 2000.0f);
            const Ray ray = pj.ray({io.MousePos.x, io.MousePos.y});
            const vec3 center = pj.ray(v.origin + v.size * 0.5f).origin;
            cam.position += (ray.origin - center) * (1.0f - size / cam.orthoSize);
            cam.orthoSize = size;
        } else if (io.MouseWheel != 0.0f) {
            // Wheel zooms toward what's under the cursor, by a share of the distance to it,
            // so it is fine near small props and still quick across a big level.
            Ray ray = pj.ray({io.MousePos.x, io.MousePos.y});
            std::vector<Hit> hits = pickAll(*this, pj, {io.MousePos.x, io.MousePos.y}, false);
            float dist = hits.empty() ? glm::length(v.pivot - cam.position) : hits.front().distance;
            dist = math::clamp(dist, 0.5f, 500.0f);
            float step = std::min(dist * 0.2f, dist - 0.2f) * (io.KeyShift ? 3.0f : 1.0f);
            cam.position += ray.direction * io.MouseWheel * std::max(step, 0.05f);
        }
        // Middle mouse pans; the speed matches the distance to the pivot (or the
        // orthographic view size) so the scene stays under the cursor.
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) updatePivot();
            float k;
            if (cam.orthographic) {
                k = 2.0f * cam.orthoSize / std::max(v.size.y, 1.0f);
            } else {
                float dist = math::clamp(glm::length(v.pivot - cam.position), 1.0f, 500.0f);
                k = 2.0f * dist * tanHalf / std::max(v.size.y, 1.0f);
            }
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

    drawSceneTabs(ed); // open scenes, one tab each (SceneTabs.cpp)
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + 1.0f);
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
    const bool editing = !ed.playing();

    // Drop a mesh from the Assets panel onto the viewport to create an entity.
    if (editing && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("SD_MESH")) {
            std::string name(static_cast<const char*>(p->Data));
            Entity e = ed.createEntity("empty");
            ed.world().add<MeshRenderer>(e, ed.meshes().get(name), solidMaterial(vec4(0.8f, 0.8f, 0.8f, 1.0f)));
            ed.world().get<Name>(e).value = name;
        }
        viewportAssetDrop(ed); // prefabs and models from the asset browser (Prefabs.cpp)
        ImGui::EndDragDropTarget();
    }

    // In play mode a click into the viewport gives the game the keyboard.
    if (ed.playing() && v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ImGui::SetWindowFocus();
    if (!ed.selection().empty() || !editing) v.gameCameraSelected = false;

    // The camera the image was rendered with.
    const Scene* scene = ed.app().scene();
    const Camera* timelineCam = timelineViewCamera(ed);
    const Camera& cam = ed.playing() ? scene->camera : timelineCam ? *timelineCam : (v.gameCamera ? ed.settings().camera : v.camera);
    const float aspect = v.size.x / v.size.y;
    Projector pj;
    pj.view = cam.view();
    pj.proj = cam.projection(aspect);
    pj.viewProj = pj.proj * pj.view;
    pj.origin = v.origin;
    pj.size = v.size;
    const float ui = ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain;

    // Overlays (toolbar, axis gizmo, stats) go on a second draw channel, above the
    // scene helpers drawn below; the mouse over them isn't the viewport's.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    bool overOverlay = false;
    float statsTop = pos.y + 8.0f * ui;
    if (editing && avail.x > 200.0f && avail.y > 120.0f) {
        overOverlay = drawViewportToolbar(ed, pos, avail);
        const float radius = std::round(34.0f * ui);
        const ImVec2 center(pos.x + avail.x - radius - 20.0f * ui, pos.y + radius + 20.0f * ui);
        if (drawAxisGizmo(ed, dl, center, radius, pj.view)) overOverlay = true;
        statsTop = center.y + radius + 18.0f * ui;
    }
    if (v.showStats && avail.x > 200.0f) drawViewportStats(ed, dl, ImVec2(pos.x + avail.x - 10.0f * ui, statsTop));
    if (editing && avail.x > 320.0f && avail.y > 200.0f &&
        drawParticlePreviewPanel(ed, ImVec2(pos.x + avail.x - 10.0f * ui, pos.y + avail.y - 10.0f * ui)))
        overOverlay = true;
    // The animation preview's panel, above the particle one when both show.
    if (editing && avail.x > 340.0f && avail.y > 260.0f &&
        drawAnimationPreviewPanel(ed, ImVec2(pos.x + avail.x - 10.0f * ui,
                                             pos.y + avail.y - 10.0f * ui - (previewEmitters(ed).empty() && !v.simulateParticles ? 0.0f : 100.0f * ui))))
        overOverlay = true;
    dl->ChannelsSetCurrent(0);
    if (overOverlay) v.hovered = false;

    dl->PushClipRect(pos, ImVec2(pos.x + avail.x, pos.y + avail.y), true);

    World& w = ed.world();
    if (editing && v.showGrid) drawGrid(pj, dl, cam, v.gridSize, v.gridFade, aspect);

    if (editing && v.showIcons) {
        const float r = 9.0f * v.iconScale * ui;
        for (auto [e, t, light] : w.view<Transform, PointLightComponent>().each()) {
            (void)t;
            if (w.pendingDestroy(e) || ed.isHidden(e)) continue;
            ImVec2 s;
            if (!pj.project(vec3(w.worldMatrix(e)[3]), s)) continue;
            const float a = light.enabled ? 1.0f : 0.4f;
            dl->AddCircleFilled(s, r, rgba(0.07f, 0.08f, 0.10f, 0.78f * a), 20);
            dl->AddCircle(s, r, rgba(light.color.r, light.color.g, light.color.b, 0.9f * a), 20, 1.5f);
            ImFont* font = ImGui::GetFont();
            const float fs = r * 1.25f;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, ICON_FA_LIGHTBULB);
            dl->AddText(font, fs, ImVec2(s.x - ts.x * 0.5f, s.y - ts.y * 0.5f), rgba(light.color.r, light.color.g, light.color.b, a),
                        ICON_FA_LIGHTBULB);
        }
    }

    // Particle emitters: an icon (clickable, like lights) in the colour of their particles.
    if (editing && v.showEmitterIcons) {
        const float r = 9.0f * v.iconScale * ui;
        for (auto [e, t, em] : w.view<Transform, ParticleEmitter>().each()) {
            (void)t;
            if (w.pendingDestroy(e) || ed.isHidden(e)) continue;
            ImVec2 s;
            if (!pj.project(vec3(w.worldMatrix(e)[3]), s)) continue;
            if (v.showIcons && w.has<PointLightComponent>(e)) s.x += r * 2.3f; // beside the light's icon
            const vec3 c = emitterIconColor(em);
            const float a = em.autoPlay || ed.isSelected(e) ? 1.0f : 0.55f;
            dl->AddCircleFilled(s, r, rgba(0.07f, 0.08f, 0.10f, 0.8f * a), 20);
            dl->AddCircle(s, r, rgba(c.r, c.g, c.b, 0.9f * a), 20, 1.5f);
            ImFont* font = ImGui::GetFont();
            const float fs = r * 1.2f;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, ICON_FA_FIRE_FLAME_CURVED);
            dl->AddText(font, fs, ImVec2(s.x - ts.x * 0.5f, s.y - ts.y * 0.5f), rgba(c.r, c.g, c.b, a), ICON_FA_FIRE_FLAME_CURVED);
        }
        for (Entity e : ed.selection())
            if (w.valid(e) && !w.pendingDestroy(e) && !ed.isHidden(e))
                if (const ParticleEmitter* em = w.tryGet<ParticleEmitter>(e)) drawEmitterShape(pj, dl, w, e, *em);
    }
    // Joints of the selection.
    if (v.showJoints)
        for (Entity e : ed.selection())
            if (w.valid(e) && !w.pendingDestroy(e) && w.has<Transform>(e))
                if (const PhysicsJoint* j = w.tryGet<PhysicsJoint>(e)) drawJointGizmo(pj, dl, ed, e, *j, ui);

    // Audio sources, listeners and reverb zones (AudioTools.cpp); the navmesh test path's markers.
    const GizmoProjector gp{[&](const vec3& p, ImVec2& out) { return pj.project(p, out); },
                            [&](const vec3& a, const vec3& b, ImU32 c, float t) { pj.line(dl, a, b, c, t); }};
    if (editing && v.showAudio) drawAudioGizmos(ed, dl, gp, 9.0f * v.iconScale * ui);
    if (editing && v.showFluids) drawFluidGizmos(ed, dl, gp, 9.0f * v.iconScale * ui); // FluidTools.cpp
    if (editing) drawNavPathOverlay(ed, dl, gp, pos);
    if (editing) drawTerrainToolOverlay(ed, dl, gp); // the brush circle (TerrainTools.cpp)

    // Bones of the selected skinned models (and the animation preview's), over everything.
    if (editing && v.showBones) {
        std::vector<std::pair<vec3, vec3>> bones;
        skeletonSegments(ed, bones);
        const ImU32 boneColor = rgba(0.55f, 0.95f, 1.0f, 0.9f), jointColor = rgba(1.0f, 1.0f, 1.0f, 0.95f);
        for (const auto& [a, b] : bones) {
            if (a != b) pj.line(dl, a, b, boneColor, 2.0f * ui);
            ImVec2 sp;
            if (pj.project(b, sp)) {
                dl->AddCircleFilled(sp, 3.0f * ui, rgba(0.05f, 0.06f, 0.08f, 0.85f), 10);
                dl->AddCircleFilled(sp, 2.0f * ui, jointColor, 10);
            }
        }
    }

    // The scene's game camera: frustum and icon (click the icon to move it with the gizmo).
    ImVec2 gameCamIcon(-1e9f, -1e9f);
    if (editing && v.showCameraIcons && !v.gameCamera) {
        const Camera& gc = ed.settings().camera;
        const ImU32 color = v.gameCameraSelected ? rgba(1.0f, 0.62f, 0.2f, 0.95f) : rgba(0.85f, 0.88f, 0.95f, 0.65f);
        const float len = 1.4f;
        const float hh = gc.orthographic ? gc.orthoSize * 0.15f : std::tan(gc.fovY * 0.5f) * len, hw = hh * aspect;
        const vec3 p = gc.position, f = gc.forward(), rt = gc.right(), up = gc.up();
        const vec3 c = p + f * len;
        const vec3 corners[4] = {c - rt * hw - up * hh, c + rt * hw - up * hh, c + rt * hw + up * hh, c - rt * hw + up * hh};
        const float th = v.gameCameraSelected ? 2.0f : 1.25f;
        for (int i = 0; i < 4; ++i) {
            pj.line(dl, gc.orthographic ? p + (corners[i] - c) : p, corners[i], color, th);
            pj.line(dl, corners[i], corners[(i + 1) % 4], color, th);
        }
        // "Up" marker over the top edge, as cameras are drawn in Unity / Godot.
        pj.line(dl, corners[3] + rt * (hw * 0.4f), c + up * (hh * 1.5f), color, th);
        pj.line(dl, corners[2] - rt * (hw * 0.4f), c + up * (hh * 1.5f), color, th);
        ImVec2 s;
        if (pj.project(p, s)) {
            const float r = 10.0f * v.iconScale * ui;
            dl->AddCircleFilled(s, r, rgba(0.07f, 0.08f, 0.10f, 0.82f), 20);
            dl->AddCircle(s, r, color, 20, v.gameCameraSelected ? 2.0f : 1.5f);
            ImFont* font = ImGui::GetFont();
            const float fs = r * 1.0f;
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, ICON_FA_VIDEO);
            dl->AddText(font, fs, ImVec2(s.x - ts.x * 0.5f, s.y - ts.y * 0.5f), color, ICON_FA_VIDEO);
            gameCamIcon = s;
        }
    }

    if (editing && v.showVolumes) {
        drawGameplayGizmos(ed, dl,
                           {[&](const vec3& p, ImVec2& out) { return pj.project(p, out); },
                            [&](const vec3& a, const vec3& b, ImU32 c, float t) { pj.line(dl, a, b, c, t); }});
    }

    // Hover: a faint box around what a click would select.
    v.hoverEntity = kNullEntity;
    if (editing && v.hovered && !v.flying && !v.orbiting && !v.marquee && !ImGuizmo::IsUsing()) {
        ImVec2 m = ImGui::GetMousePos();
        std::vector<Hit> hits = pickAll(ed, pj, {m.x, m.y});
        if (!hits.empty()) v.hoverEntity = hits.front().entity;
        AABB b;
        if (v.showOutline && v.hoverEntity != kNullEntity && !ed.isSelected(v.hoverEntity) && entityBounds(w, v.hoverEntity, b))
            drawBox(pj, dl, w.worldMatrix(v.hoverEntity), b, rgba(1.0f, 1.0f, 1.0f, 0.25f));
    }

    // Selection outlines: the active entity brighter than the rest.
    for (Entity e : ed.selection()) {
        if (!v.showOutline) break;
        if (!w.valid(e) || w.pendingDestroy(e) || ed.isHidden(e)) continue;
        const bool active = e == ed.selected();
        const ImU32 color = active ? rgba(1.0f, 0.62f, 0.2f, 0.95f) : rgba(1.0f, 0.74f, 0.42f, 0.55f);
        mat4 model = w.worldMatrix(e);
        AABB b;
        if (entityBounds(w, e, b)) {
            drawBox(pj, dl, model, b, color);
        } else if (ImVec2 s; pj.project(vec3(model[3]), s)) {
            dl->AddCircle(s, 12.0f * v.iconScale * ui, color, 0, active ? 2.0f : 1.5f); // lights and empties: a ring around the icon
        }
    }

    ImGuiIO& io = ImGui::GetIO();
    ImGuizmo::SetOrthographic(cam.orthographic);
    ImGuizmo::SetDrawlist(dl);
    ImGuizmo::SetRect(pos.x, pos.y, avail.x, avail.y);

    // Lighting gizmos (LightingTools.cpp): light range / cone / intensity handles and probe
    // boxes. A hovered or dragged handle takes the click from the transform gizmo and selection.
    const bool lightingBusy =
        editing && drawLightingGizmos(ed, dl, gp, [&](ImVec2 m) { return pj.ray({m.x, m.y}); }, cam,
                                      v.hovered && !v.flying && !v.orbiting && !v.marquee && !(v.gizmoWasUsing && ImGuizmo::IsUsing()), ui);
    ImGuizmo::Enable(!lightingBusy);

    bool gizmoShown = false;
    if (ed.isSelectedValid()) {
        Entity sel = ed.selected();
        mat4 model = w.worldMatrix(sel);

        ImGuizmo::OPERATION op = v.gizmoOperation == 0 ? ImGuizmo::TRANSLATE : v.gizmoOperation == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        ImGuizmo::MODE mode = (v.gizmoLocal || op == ImGuizmo::SCALE) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
        vec3 snap{0.0f};
        if (v.snap != io.KeyCtrl) { // Ctrl inverts the snap toggle while dragging
            float s = op == ImGuizmo::TRANSLATE ? v.snapTranslate : op == ImGuizmo::ROTATE ? v.snapRotateDeg : v.snapScale;
            snap = vec3(s);
            if (op == ImGuizmo::TRANSLATE && v.snapPerAxis) snap = v.snapAxis; // ImGuizmo snaps each axis by its own step
        }

        // The gizmo moves every selected entity that has no selected ancestor (children
        // follow their parent). It sits on the active entity's pivot, or at the centre of
        // the selection. While it is dragged it keeps its own matrix, and each frame's
        // change is applied to the entities.
        std::vector<Entity> roots = ed.selectionRoots();
        const bool single = !v.gizmoCenter && roots.size() == 1 && roots.front() == sel;
        mat4 gizmo = model;
        if (AABB b; v.gizmoCenter && ed.selectionBounds(b)) {
            Transform at;
            at.position = b.center();
            if (mode == ImGuizmo::LOCAL) at.rotation = Transform::fromMatrix(model).rotation;
            gizmo = at.matrix();
        }
        if (v.gizmoWasUsing && !single) gizmo = v.gizmoMatrix;
        mat4 edited = gizmo;
        bool snapping = snap.x > 0.0f;
        const bool changed = ImGuizmo::Manipulate(glm::value_ptr(pj.view), glm::value_ptr(pj.proj), op, mode, glm::value_ptr(edited),
                                                  nullptr, snapping ? glm::value_ptr(snap) : nullptr);
        const bool usingNow = ImGuizmo::IsUsing();
        if (usingNow && !v.gizmoWasUsing) v.surfaceStartRotation = Transform::fromMatrix(model).rotation;
        // Snap to surface (toggle, or Ctrl+Shift while dragging): the selection follows the
        // cursor over other entities' surfaces, its bounds resting on them.
        const bool surface = op == ImGuizmo::TRANSLATE && usingNow && (v.surfaceSnap || (io.KeyCtrl && io.KeyShift));
        // Vertex snap (hold V while moving): the selection's vertex nearest the cursor when the
        // snap starts is carried onto the vertex under the cursor (SnapTools.cpp).
        const bool vertexSnap = editing && op == ImGuizmo::TRANSLATE && usingNow && !surface && ImGui::IsKeyDown(ImGuiKey_V) && !io.WantTextInput;
        const ProjectFn projectFn = [&](const vec3& p, ImVec2& out) { return pj.project(p, out); };
        if (!vertexSnap) v.vertexSnapHasSource = v.vertexSnapHasTarget = false;
        if (vertexSnap) {
            edited = gizmo;
            const ImVec2 m = ImGui::GetMousePos();
            if (!v.vertexSnapHasSource) {
                vec3 src;
                if (nearestOnScreen(snapVerticesOf(ed, roots), projectFn, m, src)) {
                    v.vertexSnapSource = vec3(glm::inverse(model) * vec4(src, 1.0f)); // kept relative to the active entity
                    v.vertexSnapHasSource = true;
                }
            }
            vec3 target;
            v.vertexSnapHasTarget = v.vertexSnapHasSource && vertexUnderCursor(ed, projectFn, m, 60.0f * ui, roots, target);
            if (v.vertexSnapHasTarget) {
                v.vertexSnapTarget = target;
                const vec3 source = vec3(model * vec4(v.vertexSnapSource, 1.0f));
                const vec3 offset = target - source;
                if (glm::length(offset) > 1e-6f) {
                    moveSelectionBy(ed, offset, "Move", "gizmo");
                    edited = glm::translate(mat4(1.0f), offset) * gizmo;
                }
            }
        } else if (surface) {
            edited = gizmo;
            const ImVec2 m = ImGui::GetMousePos();
            const RayHit hit = ed.raycastScene(pj.ray({m.x, m.y}), roots);
            AABB b;
            if (hit && ed.selectionBounds(b)) {
                const vec3 at = vec3(gizmo[3]);
                const vec3 n = glm::normalize(hit.normal);
                // How far the gizmo sits in front of the selection's side that faces the surface.
                const float lift = glm::dot(at - b.center(), n) + glm::dot(glm::abs(n), b.halfExtents());
                const vec3 target = hit.point + n * std::max(lift, 0.0f);
                ed.recordUndo("Move", "gizmo");
                if (single) {
                    Transform wt = Transform::fromMatrix(model);
                    wt.position = target;
                    if (v.surfaceAlign) wt.rotation = glm::normalize(glm::rotation(math::kUp, n) * v.surfaceStartRotation);
                    Entity parent = w.parent(sel);
                    mat4 parentWorld = parent != kNullEntity ? w.worldMatrix(parent) : mat4(1.0f);
                    Transform local = Transform::fromMatrix(glm::inverse(parentWorld) * wt.matrix());
                    local.scale = w.get<Transform>(sel).scale;
                    w.setTransformImmediate(sel, local);
                    edited = wt.matrix();
                } else {
                    edited = glm::translate(mat4(1.0f), target - at) * gizmo;
                    applyGizmo(w, roots, ImGuizmo::TRANSLATE, gizmo, edited);
                }
                ed.markDirty();
            }
        } else if (changed) {
            if (!v.gizmoWasUsing) ed.recordUndo(op == ImGuizmo::TRANSLATE ? "Move" : op == ImGuizmo::ROTATE ? "Rotate" : "Scale", "gizmo");
            if (single) {
                Entity parent = w.parent(sel);
                mat4 parentWorld = parent != kNullEntity ? w.worldMatrix(parent) : mat4(1.0f);
                w.setTransformImmediate(sel, Transform::fromMatrix(glm::inverse(parentWorld) * edited));
            } else {
                applyGizmo(w, roots, op, gizmo, edited);
            }
            ed.markDirty();
        }
        gizmoShown = true;
        if (v.gizmoWasUsing && !usingNow) ed.endUndoMerge();
        v.gizmoWasUsing = usingNow;
        v.gizmoMatrix = edited;
    } else if (editing && v.gameCameraSelected) {
        // The game camera has the gizmo (move / rotate; scale doesn't apply).
        Camera& gc = ed.settings().camera;
        ImGuizmo::OPERATION op = v.gizmoOperation == 1 ? ImGuizmo::ROTATE : ImGuizmo::TRANSLATE;
        mat4 m = glm::translate(mat4(1.0f), gc.position) * glm::mat4_cast(gc.rotation);
        if (ImGuizmo::Manipulate(glm::value_ptr(pj.view), glm::value_ptr(pj.proj), op, v.gizmoLocal ? ImGuizmo::LOCAL : ImGuizmo::WORLD,
                                 glm::value_ptr(m))) {
            ed.recordUndo(op == ImGuizmo::ROTATE ? "Rotate Game Camera" : "Move Game Camera", "gizmo");
            gc.position = vec3(m[3]);
            gc.rotation = glm::normalize(glm::quat_cast(mat3(glm::normalize(vec3(m[0])), glm::normalize(vec3(m[1])), glm::normalize(vec3(m[2])))));
            ed.markDirty();
        }
        gizmoShown = true;
        const bool usingNow = ImGuizmo::IsUsing();
        if (v.gizmoWasUsing && !usingNow) ed.endUndoMerge();
        v.gizmoWasUsing = usingNow;
    } else {
        v.gizmoWasUsing = false;
    }

    // Vertex snap feedback: with V held, the selection's vertex nearest the cursor (or the one
    // being snapped) as a square, and the target vertex under the cursor.
    if (editing && ed.isSelectedValid() && (v.hovered || v.vertexSnapHasSource) && ImGui::IsKeyDown(ImGuiKey_V) && !io.WantTextInput &&
        v.gizmoOperation == 0) {
        const ProjectFn projectFn = [&](const vec3& p, ImVec2& out) { return pj.project(p, out); };
        const ImVec2 m = ImGui::GetMousePos();
        vec3 src;
        bool haveSrc = false;
        if (v.vertexSnapHasSource) {
            src = vec3(w.worldMatrix(ed.selected()) * vec4(v.vertexSnapSource, 1.0f));
            haveSrc = true;
        } else {
            haveSrc = nearestOnScreen(snapVerticesOf(ed, ed.selectionRoots()), projectFn, m, src);
        }
        const float r = 5.0f * ui;
        if (ImVec2 sp; haveSrc && pj.project(src, sp)) {
            dl->AddRectFilled(ImVec2(sp.x - r, sp.y - r), ImVec2(sp.x + r, sp.y + r), rgba(1.0f, 0.62f, 0.2f, 0.35f));
            dl->AddRect(ImVec2(sp.x - r, sp.y - r), ImVec2(sp.x + r, sp.y + r), rgba(1.0f, 0.62f, 0.2f, 1.0f), 0.0f, 0, 2.0f * ui);
        }
        if (ImVec2 tp; v.vertexSnapHasTarget && pj.project(v.vertexSnapTarget, tp)) {
            dl->AddCircle(tp, r * 1.8f, rgba(0.35f, 0.95f, 0.55f, 1.0f), 16, 2.0f * ui);
            dl->AddCircleFilled(tp, 2.5f * ui, rgba(0.35f, 0.95f, 0.55f, 1.0f), 10);
        }
        const char* tip = v.vertexSnapHasSource ? "Vertex snap" : "Vertex snap: drag the move gizmo";
        const ImVec2 ts = ImGui::CalcTextSize(tip);
        // Above the cursor: the gizmo's own drag readout sits below it.
        const ImVec2 tl(m.x + 14.0f * ui, m.y - 18.0f * ui - ts.y);
        dl->AddRectFilled(tl, ImVec2(tl.x + 8.0f * ui + ts.x, tl.y + 4.0f * ui + ts.y), rgba(0.05f, 0.06f, 0.07f, 0.75f), 3.0f * ui);
        dl->AddText(ImVec2(tl.x + 4.0f * ui, tl.y + 2.0f * ui), rgba(1.0f, 0.85f, 0.6f, 1.0f), tip);
    }

    // Navmesh test path tool: clicks place the path's ends instead of selecting.
    bool pathClick = false, pathEsc = false;
    if (editing && v.navPathTool) {
        if (v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt && !(gizmoShown && (ImGuizmo::IsOver() || ImGuizmo::IsUsing()))) {
            const ImVec2 m = ImGui::GetMousePos();
            navPathToolClick(ed, pj.ray({m.x, m.y}), io.KeyShift);
            pathClick = true;
        }
        if ((v.hovered || v.focused) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            v.navPathTool = false;
            pathEsc = true;
        }
    }

    // Left mouse on the viewport. A click selects on release (Ctrl / Shift toggles;
    // clicking the same spot again cycles through everything under it, nearest
    // first; empty space clears). A drag draws a box and selects what it touches
    // (Ctrl / Shift adds). Alt+drag orbits and a press on the gizmo belongs to it.
    ImGuizmo::Enable(true);
    const bool onGizmo = (gizmoShown && (ImGuizmo::IsOver() || ImGuizmo::IsUsing())) || lightingBusy;
    // Terrain tool (TerrainTools.cpp): while it is on, the left button paints instead of selecting.
    const bool terrainClick = editing && terrainToolViewport(ed, pj.ray({io.MousePos.x, io.MousePos.y}),
                                                             v.hovered && !io.KeyAlt && !onGizmo && !v.flying && !v.orbiting);
    if (editing && v.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyAlt && !onGizmo && !pathClick && !terrainClick) {
        ImVec2 m = ImGui::GetMousePos();
        v.pressed = true;
        v.marquee = false;
        v.pressPos = {m.x, m.y};
    }
    if (v.pressed && (!editing || (gizmoShown && ImGuizmo::IsUsing()) || v.orbiting || ImGui::IsKeyPressed(ImGuiKey_Escape) ||
                      (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left))))
        v.pressed = v.marquee = false;
    if (v.pressed) {
        ImVec2 m = ImGui::GetMousePos();
        vec2 mouse{m.x, m.y};
        const bool additive = io.KeyCtrl || io.KeyShift;
        if (!v.marquee && glm::length(mouse - v.pressPos) >= 5.0f) v.marquee = true;
        std::vector<Entity> boxed;
        if (v.marquee) {
            vec2 rmin = glm::max(glm::min(mouse, v.pressPos), v.origin);
            vec2 rmax = glm::min(glm::max(mouse, v.pressPos), v.origin + v.size);
            boxed = marqueeHits(ed, pj, rmin, rmax);
            for (Entity e : boxed) {
                AABB b;
                if (ed.isSelected(e)) continue;
                if (entityBounds(w, e, b)) drawBox(pj, dl, w.worldMatrix(e), b, rgba(0.55f, 0.78f, 1.0f, 0.75f));
                else if (ImVec2 s; pj.project(vec3(w.worldMatrix(e)[3]), s)) dl->AddCircle(s, 11.0f, rgba(0.55f, 0.78f, 1.0f, 0.75f), 0, 1.5f);
            }
            dl->AddRectFilled(ImVec2(rmin.x, rmin.y), ImVec2(rmax.x, rmax.y), rgba(0.35f, 0.60f, 1.0f, 0.13f));
            dl->AddRect(ImVec2(rmin.x, rmin.y), ImVec2(rmax.x, rmax.y), rgba(0.50f, 0.72f, 1.0f, 0.90f));
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            const float iconDx = mouse.x - gameCamIcon.x, iconDy = mouse.y - gameCamIcon.y;
            const float iconR = 12.0f * v.iconScale * ui;
            if (v.marquee) {
                if (additive) {
                    std::vector<Entity> next = ed.selection();
                    next.insert(next.end(), boxed.begin(), boxed.end());
                    ed.setSelection(next, ed.isSelectedValid() ? ed.selected() : kNullEntity);
                } else {
                    ed.setSelection(boxed);
                }
            } else if (!additive && iconDx * iconDx + iconDy * iconDy <= iconR * iconR) {
                ed.clearSelection();
                v.gameCameraSelected = true; // the game camera's icon
            } else {
                std::vector<Hit> hits = pickAll(ed, pj, mouse);
                std::vector<Entity> stack;
                for (const Hit& h : hits) stack.push_back(h.entity);
                if (additive) {
                    if (!stack.empty()) ed.toggleSelect(stack.front());
                } else {
                    Entity next = stack.empty() ? kNullEntity : stack.front();
                    const bool sameSpot = glm::length(mouse - v.pickStackPos) < 4.0f && stack == v.pickStack;
                    if (sameSpot && !stack.empty()) {
                        auto it = std::find(stack.begin(), stack.end(), ed.selected());
                        if (it != stack.end()) next = (it + 1 == stack.end()) ? stack.front() : *(it + 1);
                    }
                    ed.select(next);
                    v.gameCameraSelected = false;
                }
                v.pickStack = std::move(stack);
                v.pickStackPos = mouse;
            }
            v.pressed = v.marquee = false;
        }
    }

    // Keyboard: W/E/R gizmo, F focus, Delete, Ctrl+A, Esc, numpad views, bookmarks.
    if (editing && (v.hovered || v.focused) && !v.flying && !io.WantTextInput) {
        if (!io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_W, false)) v.gizmoOperation = 0;
            if (ImGui::IsKeyPressed(ImGuiKey_E, false)) v.gizmoOperation = 1;
            if (ImGui::IsKeyPressed(ImGuiKey_R, false)) v.gizmoOperation = 2;
            if (ImGui::IsKeyPressed(ImGuiKey_F, false) && ed.isSelectedValid()) ed.focusSelection();
            if (v.focused && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) ed.deleteSelection();
            if (v.focused && !v.pressed && !pathEsc && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                ed.clearSelection();
                v.gameCameraSelected = false;
            }
        } else if (v.focused && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            ed.selectAll();
        }
        // Numpad views (Blender / Godot): 1 front, 3 right, 7 top; Ctrl for the opposite side; 5 orthographic.
        const bool opposite = io.KeyCtrl;
        if (ImGui::IsKeyPressed(ImGuiKey_Keypad1, false)) ed.setViewAxis(opposite ? ViewAxis::Back : ViewAxis::Front);
        if (ImGui::IsKeyPressed(ImGuiKey_Keypad3, false)) ed.setViewAxis(opposite ? ViewAxis::Left : ViewAxis::Right);
        if (ImGui::IsKeyPressed(ImGuiKey_Keypad7, false)) ed.setViewAxis(opposite ? ViewAxis::Bottom : ViewAxis::Top);
        if (ImGui::IsKeyPressed(ImGuiKey_Keypad5, false)) ed.setOrthographic(!v.camera.orthographic);
        // Camera bookmarks on the top-row digits: Ctrl+N stores, N recalls.
        if (!io.KeyAlt && !io.KeyShift) {
            for (int i = 1; i <= 9; ++i) {
                if (!ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + (i - 1)), false)) continue;
                if (io.KeyCtrl) ed.storeBookmark(i);
                else if (!ed.recallBookmark(i)) ed.notify("Camera bookmark " + std::to_string(i) + " is empty (Ctrl+" + std::to_string(i) + " saves one)");
            }
        }
    }

    // Status text: play mode, game camera preview, selection count.
    const char* hint = ed.playing() ? (ed.mode() == Mode::Paused ? "PAUSED  (F5 stop)" : "PLAYING  (click to focus, Shift+F1 release mouse, F5 stop)")
                       : v.gameCamera ? ICON_FA_VIDEO "  Game camera preview"
                                      : nullptr;
    if (hint) {
        ImVec2 tp(pos.x + 10, editing ? pos.y + avail.y - ImGui::GetTextLineHeight() - 10.0f : pos.y + 8);
        dl->AddText(ImVec2(tp.x + 1, tp.y + 1), rgba(0, 0, 0, 0.8f), hint);
        dl->AddText(tp, ed.playing() ? rgba(1.0f, 0.75f, 0.35f, 1.0f) : rgba(1, 1, 1, 0.75f), hint);
    } else if (editing && (ed.selection().size() > 1 || v.gameCameraSelected)) {
        char text[64];
        if (v.gameCameraSelected) std::snprintf(text, sizeof(text), ICON_FA_VIDEO "  Game camera");
        else std::snprintf(text, sizeof(text), "%zu selected", ed.selection().size());
        const ImVec2 ts = ImGui::CalcTextSize(text);
        const ImVec2 a(pos.x + 10.0f * ui, pos.y + avail.y - ts.y - 16.0f * ui);
        dl->AddRectFilled(ImVec2(a.x - 6.0f * ui, a.y - 3.0f * ui), ImVec2(a.x + ts.x + 6.0f * ui, a.y + ts.y + 3.0f * ui),
                          rgba(0.05f, 0.06f, 0.07f, 0.7f), 4.0f * ui);
        dl->AddText(a, rgba(1.0f, 0.74f, 0.42f, 0.95f), text);
    }
    if (editing && v.speedToast > 0.0f) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "Fly speed %.1f m/s", v.moveSpeed);
        ImVec2 ts = ImGui::CalcTextSize(buf);
        ImVec2 c(pos.x + avail.x * 0.5f - ts.x * 0.5f, pos.y + avail.y - ts.y - 16.0f);
        dl->AddRectFilled(ImVec2(c.x - 8, c.y - 4), ImVec2(c.x + ts.x + 8, c.y + ts.y + 4), rgba(0, 0, 0, 0.6f), 4.0f);
        dl->AddText(c, rgba(1, 1, 1, std::min(1.0f, v.speedToast * 2.0f)), buf);
    }
    if (ed.playing()) {
        // Play mode frame in the preferences' tint colour (amber while paused), fading inwards.
        const EditorPrefs& prefs = ed.prefs();
        const bool paused = ed.mode() == Mode::Paused;
        const ImVec4 pc = theme::palette().pause;
        const vec3 c = paused ? vec3(pc.x, pc.y, pc.z)
                              : prefs.playModeTint ? vec3(prefs.playTint[0], prefs.playTint[1], prefs.playTint[2]) : vec3(1.0f, 0.6f, 0.2f);
        const float alphas[] = {0.9f, 0.35f, 0.15f, 0.06f};
        for (int i = 0; i < 4; ++i) {
            const float inset = (static_cast<float>(i) + 0.5f) * 1.5f * ui;
            dl->AddRect(ImVec2(pos.x + inset, pos.y + inset), ImVec2(pos.x + avail.x - inset, pos.y + avail.y - inset), rgba(c.r, c.g, c.b, alphas[i]),
                        0, 0, 1.5f * ui);
        }
        // Frame counter and speed under the hint (top-left).
        char info[64];
        if (ed.timeScale() != 1.0f)
            std::snprintf(info, sizeof(info), "Frame %llu   %gx", static_cast<unsigned long long>(ed.playFrame()), ed.timeScale());
        else std::snprintf(info, sizeof(info), "Frame %llu", static_cast<unsigned long long>(ed.playFrame()));
        const ImVec2 ip(pos.x + 10.0f, pos.y + 8.0f + ImGui::GetTextLineHeightWithSpacing());
        dl->AddText(ImVec2(ip.x + 1, ip.y + 1), rgba(0, 0, 0, 0.8f), info);
        dl->AddText(ip, rgba(1, 1, 1, 0.7f), info);
    }
    dl->PopClipRect();
    dl->ChannelsMerge();
    ImGui::End();
}

} // namespace sd::editor
