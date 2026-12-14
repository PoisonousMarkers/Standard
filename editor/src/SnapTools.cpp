// Vertex snapping and grid placement (see SnapTools.h).
#include "SnapTools.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace sd::editor {

namespace {

void boxCorners(const mat4& m, const AABB& b, std::vector<vec3>& out) {
    for (int i = 0; i < 8; ++i) {
        const vec3 p{(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
        out.push_back(vec3(m * vec4(p, 1.0f)));
    }
}

// Merges points closer than a millimetre (a cube's 24 vertices are 8 corners).
void dedupe(std::vector<vec3>& pts, size_t maxPoints) {
    std::unordered_set<u64> seen;
    std::vector<vec3> out;
    out.reserve(pts.size());
    for (const vec3& p : pts) {
        const auto q = [](float v) { return static_cast<u64>(static_cast<i64>(std::llround(v * 1000.0f)) & 0x1fffff); };
        const u64 key = q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
        if (seen.insert(key).second) out.push_back(p);
    }
    if (out.size() > maxPoints && maxPoints > 0) {
        std::vector<vec3> sampled;
        sampled.reserve(maxPoints);
        for (size_t i = 0; i < maxPoints; ++i) sampled.push_back(out[i * out.size() / maxPoints]);
        out = std::move(sampled);
    }
    pts = std::move(out);
}

void collect(World& w, Entity e, std::vector<Entity>& out) {
    if (!w.valid(e) || w.pendingDestroy(e)) return;
    out.push_back(e);
    for (Entity c : w.children(e)) collect(w, c, out);
}

// Window rectangle of a world box (false if it is behind the camera).
bool screenRect(const ProjectFn& project, const mat4& m, const AABB& b, ImVec2& lo, ImVec2& hi) {
    lo = ImVec2(FLT_MAX, FLT_MAX);
    hi = ImVec2(-FLT_MAX, -FLT_MAX);
    std::vector<vec3> c;
    boxCorners(m, b, c);
    int shown = 0;
    for (const vec3& p : c) {
        ImVec2 s;
        if (!project(p, s)) continue;
        ++shown;
        lo = ImVec2(std::min(lo.x, s.x), std::min(lo.y, s.y));
        hi = ImVec2(std::max(hi.x, s.x), std::max(hi.y, s.y));
    }
    return shown > 0;
}

} // namespace

std::vector<vec3> snapVertices(Editor& ed, Entity e, size_t maxPoints) {
    World& w = ed.world();
    std::vector<vec3> pts;
    if (!w.valid(e) || !w.has<Transform>(e)) return pts;
    const mat4 m = w.worldMatrix(e);
    if (const MeshRenderer* mr = w.tryGet<MeshRenderer>(e); mr && mr->mesh) {
        const std::string name = ed.meshes().nameOf(mr->mesh.get());
        if (const MeshData* data = name.empty() ? nullptr : ed.meshes().data(name)) {
            pts.reserve(data->vertices.size());
            for (const Vertex& v : data->vertices) pts.push_back(vec3(m * vec4(v.position, 1.0f)));
        } else {
            boxCorners(m, mr->mesh->bounds(), pts); // no CPU copy: the bounds' corners
        }
    }
    if (const ModelRenderer* mr = w.tryGet<ModelRenderer>(e); mr && mr->model) {
        // Models keep no CPU vertices: each part's bounds corners.
        for (const ModelPart& part : mr->model->parts)
            if (part.mesh) boxCorners(m * part.transform, part.mesh->bounds(), pts);
        if (mr->model->parts.empty()) boxCorners(m, mr->model->bounds, pts);
    }
    if (pts.empty() && !w.has<MeshRenderer>(e) && !w.has<ModelRenderer>(e)) pts.push_back(vec3(m[3])); // empties: their pivot
    dedupe(pts, maxPoints);
    return pts;
}

std::vector<vec3> snapVerticesOf(Editor& ed, const std::vector<Entity>& entities) {
    std::vector<Entity> all;
    for (Entity e : entities) collect(ed.world(), e, all);
    std::vector<vec3> pts;
    for (Entity e : all) {
        const std::vector<vec3> v = snapVertices(ed, e);
        pts.insert(pts.end(), v.begin(), v.end());
    }
    return pts;
}

void moveSelectionBy(Editor& ed, const vec3& offset, const std::string& label, const std::string& mergeKey) {
    if (ed.playing() || glm::length(offset) < 1e-7f) return;
    World& w = ed.world();
    const std::vector<Entity> roots = ed.selectionRoots();
    if (roots.empty()) return;
    ed.recordUndo(label, mergeKey);
    for (Entity e : roots) {
        if (!w.valid(e) || !w.has<Transform>(e)) continue;
        Transform t = w.get<Transform>(e);
        const Entity parent = w.parent(e);
        // The world offset in the parent's space.
        const vec3 local = parent != kNullEntity ? vec3(glm::inverse(w.worldMatrix(parent)) * vec4(offset, 0.0f)) : offset;
        t.position += local;
        w.setTransformImmediate(e, t);
    }
    ed.markDirty();
}

std::optional<vec3> snapSelectionVertex(Editor& ed, const vec3& sourceNear, const vec3& targetNear) {
    World& w = ed.world();
    const std::vector<Entity> roots = ed.selectionRoots();
    if (roots.empty()) return std::nullopt;
    const std::vector<vec3> own = snapVerticesOf(ed, roots);
    std::vector<Entity> mine;
    for (Entity e : roots) collect(w, e, mine);
    const std::unordered_set<Entity> skip(mine.begin(), mine.end());
    auto nearest = [](const std::vector<vec3>& pts, const vec3& to, vec3& out) {
        float best = FLT_MAX;
        for (const vec3& p : pts)
            if (const float d = glm::distance(p, to); d < best) {
                best = d;
                out = p;
            }
        return best < FLT_MAX;
    };
    vec3 source, target;
    if (!nearest(own, sourceNear, source)) return std::nullopt;
    std::vector<vec3> others;
    for (auto [e, t] : w.view<Transform>().each()) {
        (void)t;
        if (skip.count(e) || w.pendingDestroy(e) || ed.isHidden(e)) continue;
        if (!w.has<MeshRenderer>(e) && !w.has<ModelRenderer>(e)) continue;
        const std::vector<vec3> v = snapVertices(ed, e);
        others.insert(others.end(), v.begin(), v.end());
    }
    if (!nearest(others, targetNear, target)) return std::nullopt;
    const vec3 offset = target - source;
    moveSelectionBy(ed, offset, "Vertex Snap");
    return offset;
}

bool nearestOnScreen(const std::vector<vec3>& points, const ProjectFn& project, ImVec2 mouse, vec3& out) {
    float best = FLT_MAX;
    for (const vec3& p : points) {
        ImVec2 s;
        if (!project(p, s)) continue;
        const float d = (s.x - mouse.x) * (s.x - mouse.x) + (s.y - mouse.y) * (s.y - mouse.y);
        if (d < best) {
            best = d;
            out = p;
        }
    }
    return best < FLT_MAX;
}

bool vertexUnderCursor(Editor& ed, const ProjectFn& project, ImVec2 mouse, float radius, const std::vector<Entity>& ignore, vec3& out) {
    World& w = ed.world();
    std::vector<Entity> mine;
    for (Entity e : ignore) collect(w, e, mine);
    const std::unordered_set<Entity> skip(mine.begin(), mine.end());
    float best = radius * radius;
    bool found = false;
    for (auto [e, t] : w.view<Transform>().each()) {
        (void)t;
        if (skip.count(e) || w.pendingDestroy(e) || ed.isHidden(e)) continue;
        const MeshRenderer* mesh = w.tryGet<MeshRenderer>(e);
        const ModelRenderer* model = w.tryGet<ModelRenderer>(e);
        AABB b;
        if (mesh && mesh->mesh && mesh->visible) b = mesh->mesh->bounds();
        else if (model && model->model && model->visible) b = model->model->bounds;
        else continue;
        // Only objects whose screen box (grown by the radius) holds the cursor.
        ImVec2 lo, hi;
        if (!screenRect(project, w.worldMatrix(e), b, lo, hi)) continue;
        if (mouse.x < lo.x - radius || mouse.x > hi.x + radius || mouse.y < lo.y - radius || mouse.y > hi.y + radius) continue;
        for (const vec3& p : snapVertices(ed, e)) {
            ImVec2 s;
            if (!project(p, s)) continue;
            const float d = (s.x - mouse.x) * (s.x - mouse.x) + (s.y - mouse.y) * (s.y - mouse.y);
            if (d < best) {
                best = d;
                out = p;
                found = true;
            }
        }
    }
    return found;
}

vec3 gridIncrements(Editor& ed) {
    const Editor::ViewportState& v = ed.viewport();
    const vec3 inc = v.snapPerAxis ? v.snapAxis : vec3(v.snapTranslate);
    return glm::max(inc, vec3(1e-4f));
}

int snapSelectionToGrid(Editor& ed) {
    if (ed.playing()) return 0;
    World& w = ed.world();
    const vec3 inc = gridIncrements(ed);
    struct Move {
        Entity e;
        Transform t;
    };
    std::vector<Move> moves;
    for (Entity e : ed.selectionRoots()) {
        if (!w.valid(e) || !w.has<Transform>(e)) continue;
        const vec3 world = vec3(w.worldMatrix(e)[3]);
        const vec3 snapped = glm::round(world / inc) * inc;
        if (glm::length(snapped - world) < 1e-6f) continue;
        Transform t = w.get<Transform>(e);
        const Entity parent = w.parent(e);
        t.position += parent != kNullEntity ? vec3(glm::inverse(w.worldMatrix(parent)) * vec4(snapped - world, 0.0f)) : snapped - world;
        moves.push_back({e, t});
    }
    if (moves.empty()) {
        ed.notify("The selection is already on the grid", NotifyKind::Info);
        return 0;
    }
    ed.recordUndo("Snap to Grid");
    for (const Move& m : moves) w.setTransformImmediate(m.e, m.t);
    ed.markDirty();
    char msg[96];
    std::snprintf(msg, sizeof(msg), "Snapped %zu object%s to the grid (%.3g, %.3g, %.3g m)", moves.size(), moves.size() == 1 ? "" : "s",
                  static_cast<double>(inc.x), static_cast<double>(inc.y), static_cast<double>(inc.z));
    ed.notify(msg, NotifyKind::Success);
    return static_cast<int>(moves.size());
}

} // namespace sd::editor
