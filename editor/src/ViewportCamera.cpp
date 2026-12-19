// Viewport camera tools: fixed view directions and the orthographic projection,
// smooth camera moves, bookmarks, the game camera, drop to floor, and the view's
// shading / render toggles. The mouse and keyboard side lives in Viewport.cpp.
#include "Editor.h"
#include "LightingTools.h"
#include <algorithm>
#include <cmath>

namespace sd::editor {

namespace {

// Orthographic views keep the camera this far behind the focus point, so the whole
// scene in front of the focus (and well behind it) is inside the near / far range.
constexpr float kOrthoDistance = 200.0f;

float wrapAngle(float a) { return std::remainder(a, math::kTau); }

float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}

// Yaw / pitch (as fromYawPitch takes them) that look along `forward`.
void yawPitchFrom(const vec3& forward, float& yaw, float& pitch) {
    const vec3 f = glm::normalize(forward);
    pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
    if (std::abs(f.y) < 0.9999f) yaw = std::atan2(-f.x, -f.z);
}

float tanHalf(const Camera& c) { return std::tan(math::clamp(c.fovY, 0.05f, 3.0f) * 0.5f); }

// Ray against an oriented box (local bounds under a world matrix). World distance and normal.
bool rayVsBox(const mat4& m, AABB b, const Ray& ray, float& dist, vec3& normal) {
    const mat4 inv = glm::inverse(m);
    const vec3 o = vec3(inv * vec4(ray.origin, 1.0f));
    vec3 d = vec3(inv * vec4(ray.direction, 0.0f));
    const float len = glm::length(d);
    if (len < 1e-8f) return false;
    d /= len;
    for (int i = 0; i < 3; ++i)
        if (b.max[i] - b.min[i] < 0.02f) { // flat meshes (planes) get a little thickness
            b.min[i] -= 0.01f;
            b.max[i] += 0.01f;
        }
    auto hit = geom::raycast(Ray{o, d}, b);
    if (!hit) return false;
    const vec3 local = o + d * *hit;
    // The face the ray entered through: the axis where the hit is closest to a side.
    int axis = 0;
    float best = 1e30f, sign = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float size = std::max(b.max[i] - b.min[i], 1e-6f);
        const float toMin = std::abs(local[i] - b.min[i]) / size, toMax = std::abs(local[i] - b.max[i]) / size;
        if (toMin < best) best = toMin, axis = i, sign = -1.0f;
        if (toMax < best) best = toMax, axis = i, sign = 1.0f;
    }
    vec3 n{0.0f};
    n[axis] = sign;
    normal = glm::normalize(glm::transpose(glm::mat3(inv)) * n);
    if (glm::dot(normal, ray.direction) > 0.0f) normal = -normal;
    dist = glm::length(vec3(m * vec4(local, 1.0f)) - ray.origin);
    return true;
}

} // namespace

const char* viewAxisName(ViewAxis axis) {
    switch (axis) {
    case ViewAxis::Perspective: return "Perspective";
    case ViewAxis::Top: return "Top";
    case ViewAxis::Bottom: return "Bottom";
    case ViewAxis::Front: return "Front";
    case ViewAxis::Back: return "Back";
    case ViewAxis::Left: return "Left";
    case ViewAxis::Right: return "Right";
    case ViewAxis::User: return "User";
    }
    return "";
}

const char* viewShadingName(ViewShading shading) {
    static const char* names[] = {"Lit",    "Unlit", "Wireframe", "Lighting Only", "Normals",    "Depth",
                                  "Roughness", "Metallic", "Ambient Occlusion", "Shadows", "Reflections",
                                  "Light Complexity", "Probe Influence"};
    const int i = static_cast<int>(shading);
    return i >= 0 && i < static_cast<int>(ViewShading::Count) ? names[i] : "";
}

// ---------------------------------------------------------------------------
// View direction, projection and camera moves
// ---------------------------------------------------------------------------

vec3 Editor::viewFocus() {
    const Camera& cam = m_view.camera;
    if (AABB b; selectionBounds(b)) return b.center();
    if (cam.orthographic) return cam.position + cam.forward() * kOrthoDistance;
    // What is in the middle of the view, else a point 10 m ahead.
    RayHit hit = raycastScene(Ray{cam.position, cam.forward()}, {}, 200.0f);
    const float dist = hit ? math::clamp(hit.distance, 2.0f, 200.0f) : 10.0f;
    return cam.position + cam.forward() * dist;
}

void Editor::startCameraMove(const vec3& focus, float dist, float yaw, float pitch, bool ortho, bool animate) {
    ViewportState& v = m_view;
    Camera& cam = v.camera;
    ViewportState::CameraMove& m = v.move;
    // Where the camera is now, in the same terms.
    m.fromOrtho = cam.orthographic;
    if (cam.orthographic) {
        m.fromFocus = cam.position + cam.forward() * kOrthoDistance;
        m.fromDist = cam.orthoSize / tanHalf(cam);
    } else {
        m.fromDist = std::max(0.1f, glm::length(focus - cam.position));
        m.fromFocus = cam.position + cam.forward() * m.fromDist;
    }
    m.fromYaw = v.yaw;
    m.fromPitch = v.pitch;
    m.toFocus = focus;
    m.toDist = std::max(0.1f, dist);
    m.toYaw = m.fromYaw + wrapAngle(yaw - m.fromYaw); // the short way round
    m.toPitch = pitch;
    m.toOrtho = ortho;
    m.time = 0.0f;
    m.active = true;
    v.flying = v.orbiting = false;
    if (!animate) finishCameraMove();
    else updateCameraMove(0.0f);
}

void Editor::updateCameraMove(float dt) {
    ViewportState& v = m_view;
    ViewportState::CameraMove& m = v.move;
    if (!m.active) return;
    m.time += dt;
    const float t = m.duration > 0.0f ? smooth(m.time / m.duration) : 1.0f;
    const bool done = m.time >= m.duration;
    Camera& cam = v.camera;
    v.yaw = done ? wrapAngle(m.toYaw) : glm::mix(m.fromYaw, m.toYaw, t);
    v.pitch = done ? m.toPitch : glm::mix(m.fromPitch, m.toPitch, t);
    cam.rotation = math::fromYawPitch(v.yaw, v.pitch);
    const vec3 focus = glm::mix(m.fromFocus, m.toFocus, t);
    const float dist = glm::mix(m.fromDist, m.toDist, t);
    // Perspective while turning, unless both ends are orthographic; an orthographic
    // view starts at the end of the move.
    const bool ortho = done ? m.toOrtho : (m.fromOrtho && m.toOrtho);
    cam.orthographic = ortho;
    if (ortho) {
        cam.orthoSize = dist * tanHalf(cam);
        cam.position = focus - cam.forward() * kOrthoDistance;
    } else {
        cam.position = focus - cam.forward() * dist;
    }
    v.pivot = focus;
    if (done) m.active = false;
}

void Editor::finishCameraMove() {
    if (!m_view.move.active) return;
    m_view.move.time = m_view.move.duration;
    updateCameraMove(0.0f);
}

void Editor::setViewAxis(ViewAxis axis, bool animate) {
    ViewportState& v = m_view;
    finishCameraMove();
    const float half = math::kPi * 0.5f;
    float yaw = v.yaw, pitch = v.pitch;
    switch (axis) {
    case ViewAxis::Top: yaw = 0.0f, pitch = -half; break;
    case ViewAxis::Bottom: yaw = 0.0f, pitch = half; break;
    case ViewAxis::Front: yaw = 0.0f, pitch = 0.0f; break;    // looks along -Z
    case ViewAxis::Back: yaw = math::kPi, pitch = 0.0f; break; // looks along +Z
    case ViewAxis::Right: yaw = half, pitch = 0.0f; break;     // from +X, looks along -X
    case ViewAxis::Left: yaw = -half, pitch = 0.0f; break;     // from -X, looks along +X
    case ViewAxis::Perspective:
    case ViewAxis::User:
        // Leaving a straight-down view: tilt a little so the perspective view has a horizon.
        if (std::abs(pitch) > 1.5f) pitch = pitch < 0.0f ? -0.9f : 0.9f;
        break;
    }
    const Camera& cam = v.camera;
    const vec3 focus = viewFocus();
    const float dist = cam.orthographic ? cam.orthoSize / tanHalf(cam) : std::max(1.0f, glm::length(focus - cam.position));
    const bool ortho = axis != ViewAxis::Perspective && (axis != ViewAxis::User || cam.orthographic);
    v.viewAxis = axis;
    startCameraMove(focus, dist, yaw, pitch, ortho, animate);
}

void Editor::setOrthographic(bool ortho, bool animate) {
    ViewportState& v = m_view;
    finishCameraMove();
    if (v.camera.orthographic == ortho) return;
    const Camera& cam = v.camera;
    const vec3 focus = viewFocus();
    const float dist = cam.orthographic ? cam.orthoSize / tanHalf(cam) : std::max(1.0f, glm::length(focus - cam.position));
    // Orthographic keeps the direction's name (Top...); perspective is just "Perspective".
    if (!ortho) v.viewAxis = ViewAxis::Perspective;
    else if (v.viewAxis == ViewAxis::Perspective) v.viewAxis = ViewAxis::User;
    startCameraMove(focus, dist, v.yaw, v.pitch, ortho, animate);
}

// ---------------------------------------------------------------------------
// Bookmarks
// ---------------------------------------------------------------------------

std::string Editor::bookmarkKey() const { return m_scenePath; }

bool Editor::hasBookmark(int slot) const {
    if (slot < 1 || slot > 9) return false;
    auto it = m_prefs.bookmarks.find(bookmarkKey());
    return it != m_prefs.bookmarks.end() && it->second[static_cast<size_t>(slot - 1)].set;
}

void Editor::storeBookmark(int slot) {
    if (slot < 1 || slot > 9) return;
    finishCameraMove();
    const Camera& cam = m_view.camera;
    CameraBookmark b;
    b.set = true;
    for (int i = 0; i < 3; ++i) b.position[i] = cam.position[i];
    b.yaw = m_view.yaw;
    b.pitch = m_view.pitch;
    b.orthographic = cam.orthographic;
    b.orthoSize = cam.orthoSize;
    b.viewAxis = static_cast<int>(m_view.viewAxis);
    m_prefs.bookmarks[bookmarkKey()][static_cast<size_t>(slot - 1)] = b;
    savePrefs();
    notify("Saved camera bookmark " + std::to_string(slot), NotifyKind::Success);
}

bool Editor::recallBookmark(int slot, bool animate) {
    if (!hasBookmark(slot)) return false;
    finishCameraMove();
    const CameraBookmark b = m_prefs.bookmarks[bookmarkKey()][static_cast<size_t>(slot - 1)];
    const quat rot = math::fromYawPitch(b.yaw, b.pitch);
    const vec3 fwd = rot * math::kForward, pos{b.position[0], b.position[1], b.position[2]};
    const float dist = b.orthographic ? b.orthoSize / tanHalf(m_view.camera) : 10.0f;
    const vec3 focus = pos + fwd * (b.orthographic ? kOrthoDistance : dist);
    m_view.viewAxis = static_cast<ViewAxis>(std::clamp(b.viewAxis, 0, static_cast<int>(ViewAxis::User)));
    startCameraMove(focus, dist, b.yaw, b.pitch, b.orthographic, animate);
    return true;
}

// ---------------------------------------------------------------------------
// Game camera
// ---------------------------------------------------------------------------

void Editor::alignGameCameraWithView() {
    if (playing()) return;
    finishCameraMove();
    recordUndo("Align Game Camera with View");
    Camera& game = m_settings.camera;
    const Camera& view = m_view.camera;
    game.rotation = view.rotation;
    // An orthographic view is far behind what it shows: put the game camera where the
    // same view would be in perspective.
    game.position = view.orthographic ? view.position + view.forward() * (kOrthoDistance - view.orthoSize / tanHalf(game))
                                      : view.position;
    markDirty();
    notify("Game camera aligned with the view", NotifyKind::Success);
}

void Editor::alignViewWithGameCamera(bool animate) {
    finishCameraMove();
    const Camera& game = m_settings.camera;
    float yaw = m_view.yaw, pitch = m_view.pitch;
    yawPitchFrom(game.forward(), yaw, pitch);
    const float dist = 10.0f;
    m_view.viewAxis = ViewAxis::Perspective;
    startCameraMove(game.position + game.forward() * dist, dist, yaw, pitch, false, animate);
}

// ---------------------------------------------------------------------------
// Ray queries and drop to floor
// ---------------------------------------------------------------------------

RayHit Editor::raycastScene(const Ray& ray, const std::vector<Entity>& ignore, float maxDistance) {
    World& w = world();
    auto ignored = [&](Entity e) {
        for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
            if (std::find(ignore.begin(), ignore.end(), e) != ignore.end()) return true;
            e = w.parent(e);
        }
        return false;
    };
    RayHit best;
    best.distance = maxDistance;
    auto consider = [&](Entity e, float dist, const vec3& normal) {
        if (dist < 0.0f || dist >= best.distance) return;
        best.entity = e;
        best.distance = dist;
        best.normal = normal;
        best.point = ray.origin + ray.direction * dist;
    };
    auto skip = [&](Entity e) { return w.pendingDestroy(e) || isHidden(e) || ignored(e); };
    for (auto [e, t, mr] : w.view<Transform, MeshRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.mesh || skip(e)) continue;
        float d;
        vec3 n;
        if (rayVsBox(w.worldMatrix(e), mr.mesh->bounds(), ray, d, n)) consider(e, d, n);
    }
    for (auto [e, t, mr] : w.view<Transform, ModelRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.model || skip(e)) continue;
        float d;
        vec3 n;
        if (rayVsBox(w.worldMatrix(e), mr.model->bounds, ray, d, n)) consider(e, d, n);
    }
    for (auto [e, c] : w.view<Collider>().each()) {
        if (!c.enabled || c.isTrigger || skip(e)) continue;
        float d;
        vec3 n;
        if (rayVsBox(mat4(1.0f), w.colliderBounds(e), ray, d, n)) consider(e, d, n);
    }
    if (best.entity == kNullEntity) best.distance = 0.0f;
    return best;
}

bool Editor::dropSelectionToFloor() {
    if (playing()) return false;
    World& w = world();
    const std::vector<Entity> roots = selectionRoots();
    if (roots.empty()) return false;
    // Bounds of a root with everything under it.
    auto treeBounds = [&](Entity root, AABB& out) {
        bool any = false;
        std::vector<Entity> stack{root};
        while (!stack.empty()) {
            Entity e = stack.back();
            stack.pop_back();
            AABB b;
            if (entityWorldBounds(e, b)) {
                if (!any) out = b;
                else out = AABB{glm::min(out.min, b.min), glm::max(out.max, b.max)};
                any = true;
            }
            for (Entity c : w.children(e)) stack.push_back(c);
        }
        return any;
    };
    bool recorded = false;
    int moved = 0;
    for (Entity root : roots) {
        AABB b;
        if (!treeBounds(root, b)) continue;
        const vec3 bottom{b.center().x, b.min.y, b.center().z};
        // Start just above the bottom so a surface the entity already rests on is found.
        const Ray ray{bottom + vec3(0.0f, 0.01f, 0.0f), vec3(0.0f, -1.0f, 0.0f)};
        RayHit hit = raycastScene(ray, {root});
        float drop = 0.0f;
        if (hit) drop = bottom.y - hit.point.y;
        else if (bottom.y > 0.0f) drop = bottom.y; // nothing below: the grid plane
        if (drop <= 1e-4f) continue;
        if (!recorded) {
            recordUndo("Drop to Floor");
            recorded = true;
        }
        Transform t = w.get<Transform>(root);
        const Entity parent = w.parent(root);
        const vec3 worldPos = vec3(w.worldMatrix(root)[3]) - vec3(0.0f, drop, 0.0f);
        t.position = parent != kNullEntity ? vec3(glm::inverse(w.worldMatrix(parent)) * vec4(worldPos, 1.0f)) : worldPos;
        w.setTransformImmediate(root, t);
        ++moved;
    }
    if (moved) markDirty();
    return moved > 0;
}

// ---------------------------------------------------------------------------
// Shading and render toggles for the editor's own draw
// ---------------------------------------------------------------------------

void Editor::applyViewRender(Renderer& renderer, Environment& env) {
    const ViewportState& v = m_view;
    RenderSettings& rs = renderer.settings();
    m_userRenderSettings = rs;
    if (lightingBaking()) return; // a bake captures the scene as it is: no editor view toggles
    using D = RenderSettings::Debug;
    switch (v.shading) {
    case ViewShading::Lit: break;
    case ViewShading::Unlit: rs.debugView = D::Albedo; break;
    case ViewShading::Wireframe:
        rs.debugView = D::Albedo;
        rs.wireframe = true;
        rs.antiAliasing = AntiAliasing::None; // crisp, steady lines
        break;
    case ViewShading::LightingOnly: rs.debugView = D::Lighting; break;
    case ViewShading::Normals: rs.debugView = D::Normals; break;
    case ViewShading::Depth: rs.debugView = D::Depth; break;
    case ViewShading::Roughness: rs.debugView = D::Roughness; break;
    case ViewShading::Metallic: rs.debugView = D::Metallic; break;
    case ViewShading::AO: rs.debugView = D::AO; break;
    case ViewShading::Shadows: rs.debugView = D::Shadows; break;
    case ViewShading::Reflections: rs.debugView = D::Reflections; break;
    case ViewShading::LightComplexity: rs.debugView = D::LightComplexity; break;
    case ViewShading::ProbeInfluence: rs.debugView = D::ProbeInfluence; break;
    case ViewShading::Count: break;
    }
    if (v.shading != ViewShading::Lit && v.shading != ViewShading::LightingOnly) {
        // Buffer views show plain values: no lens effects on top.
        rs.bloom = rs.filmGrain = rs.vignette = rs.chromaticAberration = rs.motionBlur = rs.depthOfField = false;
        rs.painterly = false;
    }
    if (!v.showShadows) rs.shadows = rs.sunShadows = rs.contactShadows = rs.volumetricShadows = false;
    if (!v.showPost) {
        rs.bloom = rs.motionBlur = rs.depthOfField = rs.filmGrain = rs.vignette = rs.chromaticAberration = rs.colorGrading = false;
        rs.painterly = false;
    }
    if (!v.showPainterly) rs.painterly = false;
    if (!v.showFog) env.fog = false;
    if (v.camera.orthographic && !v.gameCamera) {
        // The screen-space effects and fog assume a perspective camera (and the
        // orthographic camera sits far behind what it shows).
        rs.ssao = rs.ssr = rs.contactShadows = rs.volumetricFog = false;
        env.fog = false;
        env.reflections = false;
    }
    if (v.workLight) {
        // A sun over the camera's shoulder plus some fill, so dark scenes can be worked on.
        const Camera& cam = v.gameCamera ? m_settings.camera : v.camera;
        env.sun = true;
        env.sunDirection = glm::normalize(cam.forward() - cam.up() * 0.6f + cam.right() * 0.3f);
        env.sunColor = vec3(1.0f);
        env.sunIntensity = 2.5f;
        env.sunShadows = true;
        env.sunVolumetric = 0.0f;
        env.ambient = glm::max(env.ambient, vec3(0.35f));
        env.ambientIntensity = std::max(env.ambientIntensity, 1.0f);
    }
}

void Editor::restoreViewRender() {
    if (!m_userRenderSettings) return;
    m_app->renderer().settings() = *m_userRenderSettings;
    m_userRenderSettings.reset();
}

} // namespace sd::editor
