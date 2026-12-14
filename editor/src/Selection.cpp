// Selection: the set of selected entities, the commands that act on all of them
// (delete, duplicate, group, move in the hierarchy) and the editor-only hidden /
// locked flags.
#include "Editor.h"
#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <limits>
#include <unordered_map>

namespace sd::editor {

namespace {

bool contains(const std::vector<Entity>& list, Entity e) { return std::find(list.begin(), list.end(), e) != list.end(); }

bool alive(World& w, Entity e) { return e != kNullEntity && w.valid(e) && !w.pendingDestroy(e); }

u32 entityId(Entity e) { return static_cast<u32>(entt::to_integral(e)); }

// Local render bounds, if the entity draws something.
bool localBounds(World& w, Entity e, AABB& out) {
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

void grow(AABB& box, const vec3& p, bool& any) {
    if (!any) box = {p, p};
    else box = {glm::min(box.min, p), glm::max(box.max, p)};
    any = true;
}

} // namespace

// ---------------------------------------------------------------------------
// Selection set
// ---------------------------------------------------------------------------

bool Editor::isSelectedValid() { return alive(world(), m_selected); }

bool Editor::isSelected(Entity e) const { return contains(m_selection, e); }

void Editor::select(Entity e) {
    m_selection.clear();
    if (e != kNullEntity) m_selection.push_back(e);
    m_selected = e;
    m_rangeAnchor = e;
    ++m_selectionSerial;
}

void Editor::clearSelection() { select(kNullEntity); }

void Editor::setSelection(const std::vector<Entity>& entities, Entity active) {
    m_selection.clear();
    for (Entity e : entities)
        if (e != kNullEntity && !contains(m_selection, e)) m_selection.push_back(e);
    if (m_selection.empty()) active = kNullEntity;
    else if (!contains(m_selection, active)) active = m_selection.back();
    m_selected = active;
    m_rangeAnchor = active;
    ++m_selectionSerial;
}

void Editor::addToSelection(Entity e) {
    if (e == kNullEntity) return;
    if (!contains(m_selection, e)) m_selection.push_back(e);
    m_selected = e;
    m_rangeAnchor = e;
    ++m_selectionSerial;
}

void Editor::removeFromSelection(Entity e) {
    auto it = std::find(m_selection.begin(), m_selection.end(), e);
    if (it == m_selection.end()) return;
    m_selection.erase(it);
    if (m_selected == e) m_selected = m_selection.empty() ? kNullEntity : m_selection.back();
    ++m_selectionSerial;
}

void Editor::toggleSelect(Entity e) {
    if (e == kNullEntity) return;
    if (isSelected(e)) {
        removeFromSelection(e);
        m_rangeAnchor = e;
    } else {
        addToSelection(e);
    }
}

void Editor::selectRange(Entity to, const std::vector<Entity>* order, bool additive) {
    if (to == kNullEntity) return;
    std::vector<Entity> all;
    if (!order) {
        all = hierarchyOrder();
        order = &all;
    }
    Entity anchor = m_rangeAnchor;
    auto a = std::find(order->begin(), order->end(), anchor);
    auto b = std::find(order->begin(), order->end(), to);
    if (a == order->end() || b == order->end()) { // no usable anchor: behaves like a plain click
        if (additive) addToSelection(to);
        else select(to);
        return;
    }
    if (b < a) std::swap(a, b);
    std::vector<Entity> next = additive ? m_selection : std::vector<Entity>{};
    for (auto it = a; it <= b; ++it)
        if (!contains(next, *it)) next.push_back(*it);
    setSelection(next, to);
    m_rangeAnchor = anchor; // further Shift+clicks pivot around the same row
}

std::vector<Entity> Editor::hierarchyOrder() {
    World& w = world();
    // Children of every entity, built once (World::children scans the whole world each call).
    std::unordered_map<Entity, std::vector<Entity>> kids;
    std::vector<Entity> roots;
    for (Entity e : w.view<Transform>()) {
        if (w.pendingDestroy(e)) continue;
        Entity p = w.parent(e);
        if (p == kNullEntity) roots.push_back(e);
        else kids[p].push_back(e);
    }
    auto sortSiblings = [&](std::vector<Entity>& list) {
        auto key = [&](Entity e) {
            const SiblingIndex* s = w.tryGet<SiblingIndex>(e);
            return std::pair<int, u32>(s ? s->value : std::numeric_limits<int>::max(), entityId(e));
        };
        std::sort(list.begin(), list.end(), [&](Entity a, Entity b) { return key(a) < key(b); });
    };
    sortSiblings(roots);
    std::vector<Entity> out;
    std::vector<Entity> stack(roots.rbegin(), roots.rend());
    while (!stack.empty() && out.size() < 1000000) {
        Entity e = stack.back();
        stack.pop_back();
        out.push_back(e);
        if (auto it = kids.find(e); it != kids.end()) {
            sortSiblings(it->second);
            stack.insert(stack.end(), it->second.rbegin(), it->second.rend());
        }
    }
    return out;
}

void Editor::selectAll() { setSelection(hierarchyOrder(), isSelectedValid() ? m_selected : kNullEntity); }

void Editor::selectChildren() {
    World& w = world();
    std::vector<Entity> next = m_selection;
    for (Entity e : hierarchyOrder())
        if (!contains(next, e) && std::any_of(m_selection.begin(), m_selection.end(), [&](Entity s) { return w.isAncestor(s, e); }))
            next.push_back(e);
    setSelection(next, m_selected);
}

std::vector<Entity> Editor::selectionRoots() {
    World& w = world();
    std::vector<Entity> out;
    for (Entity e : hierarchyOrder()) {
        if (!isSelected(e)) continue;
        bool under = false;
        for (Entity s : m_selection)
            if (s != e && alive(w, s) && w.isAncestor(s, e)) under = true;
        if (!under) out.push_back(e);
    }
    return out;
}

void Editor::pruneSelection() {
    World& w = world();
    const size_t before = m_selection.size();
    std::erase_if(m_selection, [&](Entity e) { return !alive(w, e); });
    if (m_selection.size() != before || (m_selected != kNullEntity && !contains(m_selection, m_selected))) {
        if (!contains(m_selection, m_selected)) m_selected = m_selection.empty() ? kNullEntity : m_selection.back();
        ++m_selectionSerial;
    }
    if (m_rangeAnchor != kNullEntity && !alive(w, m_rangeAnchor)) m_rangeAnchor = m_selected;
    if (m_hiddenApplied.empty()) { // never between applyHidden(true) and (false)
        std::erase_if(m_hidden, [&](Entity e) { return !alive(w, e); });
        std::erase_if(m_locked, [&](Entity e) { return !alive(w, e); });
    }
}

bool Editor::entityWorldBounds(Entity e, AABB& out) {
    World& w = world();
    if (!alive(w, e)) return false;
    mat4 m = w.worldMatrix(e);
    AABB local;
    if (!localBounds(w, e, local)) {
        out = AABB::fromCenterHalf(vec3(m[3]), vec3(0.25f));
        return true;
    }
    bool any = false;
    for (int i = 0; i < 8; ++i) {
        vec3 p{(i & 1) ? local.max.x : local.min.x, (i & 2) ? local.max.y : local.min.y, (i & 4) ? local.max.z : local.min.z};
        grow(out, vec3(m * vec4(p, 1.0f)), any);
    }
    return true;
}

bool Editor::selectionBounds(AABB& out) {
    bool any = false;
    for (Entity e : m_selection) {
        AABB b;
        if (!entityWorldBounds(e, b)) continue;
        grow(out, b.min, any);
        grow(out, b.max, any);
    }
    return any;
}

// ---------------------------------------------------------------------------
// Hidden / locked
// ---------------------------------------------------------------------------

bool Editor::isHidden(Entity e) {
    if (m_hidden.empty()) return false;
    World& w = world();
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        if (m_hidden.count(e)) return true;
        e = w.parent(e);
    }
    return false;
}

bool Editor::isLocked(Entity e) {
    if (m_locked.empty()) return false;
    World& w = world();
    for (int depth = 0; depth < 1024 && e != kNullEntity; ++depth) {
        if (m_locked.count(e)) return true;
        e = w.parent(e);
    }
    return false;
}

void Editor::setHidden(Entity e, bool hidden) {
    if (hidden && world().valid(e)) m_hidden.insert(e);
    else m_hidden.erase(e);
}

void Editor::setLocked(Entity e, bool locked) {
    if (locked && world().valid(e)) m_locked.insert(e);
    else m_locked.erase(e);
}

void Editor::applyHidden(bool hide) {
    World& w = world();
    if (!hide) {
        for (auto [e, bits] : m_hiddenApplied) {
            if (!w.valid(e)) continue;
            if (bits & 1)
                if (auto* mr = w.tryGet<MeshRenderer>(e)) mr->visible = true;
            if (bits & 2)
                if (auto* mr = w.tryGet<ModelRenderer>(e)) mr->visible = true;
            if (bits & 4)
                if (auto* l = w.tryGet<PointLightComponent>(e)) l->enabled = true;
        }
        m_hiddenApplied.clear();
        return;
    }
    if (!m_hiddenApplied.empty() || m_hidden.empty() || playing()) return;
    for (Entity e : w.view<Transform>()) {
        if (!isHidden(e)) continue;
        int bits = 0;
        if (auto* mr = w.tryGet<MeshRenderer>(e); mr && mr->visible) {
            mr->visible = false;
            bits |= 1;
        }
        if (auto* mr = w.tryGet<ModelRenderer>(e); mr && mr->visible) {
            mr->visible = false;
            bits |= 2;
        }
        if (auto* l = w.tryGet<PointLightComponent>(e); l && l->enabled) {
            l->enabled = false;
            bits |= 4;
        }
        if (bits) m_hiddenApplied.emplace_back(e, bits);
    }
}

// ---------------------------------------------------------------------------
// Commands on the whole selection
// ---------------------------------------------------------------------------

void Editor::copySelection() {
    std::vector<Entity> roots = selectionRoots();
    if (roots.empty()) return;
    m_clipboard = entitiesToString(world(), roots, serializeContext());
    SDL_SetClipboardText(m_clipboard.c_str());
}

std::vector<Entity> Editor::duplicateSelection() {
    World& w = world();
    std::vector<Entity> roots = selectionRoots();
    if (roots.empty()) return {};
    recordUndo(roots.size() == 1 ? "Duplicate" : "Duplicate " + std::to_string(roots.size()) + " entities");
    SerializeContext ctx = serializeContext();
    SceneResult r = instantiate(w, entitiesToJson(w, roots, ctx), ctx);
    if (!r || r.roots.empty()) {
        SD_ERROR("Duplicate failed: {}", r.error);
        return {};
    }
    // The copies come back in id order of their originals: find the active one's copy.
    std::vector<Entity> byId = roots;
    std::sort(byId.begin(), byId.end(), [](Entity a, Entity b) { return entityId(a) < entityId(b); });
    Entity active = r.roots.back();
    if (byId.size() == r.roots.size())
        for (size_t i = 0; i < byId.size(); ++i)
            if (byId[i] == m_selected) active = r.roots[i];
    for (Entity copy : r.roots)
        if (auto* n = w.tryGet<Name>(copy)) n->value += " (copy)";
    setSelection(r.roots, active);
    markDirty();
    return r.roots;
}

void Editor::deleteSelection() {
    World& w = world();
    std::vector<Entity> roots = selectionRoots();
    if (roots.empty()) return;
    recordUndo(roots.size() == 1 ? "Delete " + entityLabel(roots.front()) : "Delete " + std::to_string(roots.size()) + " entities");
    for (Entity e : roots) w.destroyWithChildren(e);
    clearSelection();
    markDirty();
}

Entity Editor::groupSelection() {
    World& w = world();
    std::vector<Entity> roots = selectionRoots();
    if (roots.empty()) return kNullEntity;
    recordUndo("Group");
    // Under the parent the entities share, or at the top if they come from different places.
    Entity parent = w.parent(roots.front());
    for (Entity e : roots)
        if (w.parent(e) != parent) parent = kNullEntity;
    AABB bounds;
    bool any = false;
    for (Entity e : roots) {
        AABB b;
        if (!entityWorldBounds(e, b)) continue;
        grow(bounds, b.min, any);
        grow(bounds, b.max, any);
    }
    Transform t;
    t.position = any ? bounds.center() : vec3(0.0f);
    Entity group = w.create(t, "Group");
    if (parent != kNullEntity) w.setParent(group, parent, true);
    for (Entity e : roots) w.setParent(e, group, true);
    select(group);
    markDirty();
    return group;
}

bool Editor::moveEntities(const std::vector<Entity>& entities, Entity newParent, Entity before) {
    World& w = world();
    if (newParent != kNullEntity && !alive(w, newParent)) return false;
    // In hierarchy order, without entities that travel with a moved ancestor or would make a cycle.
    std::vector<Entity> moved;
    for (Entity e : hierarchyOrder()) {
        if (!contains(entities, e)) continue;
        if (e == newParent || (newParent != kNullEntity && w.isAncestor(e, newParent))) continue;
        bool under = false;
        for (Entity other : entities)
            if (other != e && alive(w, other) && w.isAncestor(other, e)) under = true;
        if (!under) moved.push_back(e);
    }
    if (contains(moved, before)) before = kNullEntity;
    if (before != kNullEntity && (!alive(w, before) || w.parent(before) != newParent)) before = kNullEntity;
    if (moved.empty()) return false;

    recordUndo(moved.size() == 1 ? "Move " + entityLabel(moved.front()) : "Move " + std::to_string(moved.size()) + " entities");
    for (Entity e : moved)
        if (w.parent(e) != newParent) w.setParent(e, newParent, true);
    // Each goes right in front of `before` (so they keep their order), or to the end.
    for (Entity e : moved) {
        std::vector<Entity> siblings = newParent != kNullEntity ? w.children(newParent) : w.roots();
        siblings.erase(std::remove(siblings.begin(), siblings.end(), e), siblings.end());
        auto at = before != kNullEntity ? std::find(siblings.begin(), siblings.end(), before) : siblings.end();
        w.setSiblingIndex(e, static_cast<int>(at - siblings.begin()));
    }
    markDirty();
    return true;
}

} // namespace sd::editor
