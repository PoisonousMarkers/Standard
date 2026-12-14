// Tags and layers of entities (EntityTag / EntityLayer, shown in the inspector header) and
// the entity search used by the hierarchy's search box and the Find Entity palette.
#include "Editor.h"
#include <algorithm>
#include <cctype>

namespace sd::editor {

namespace {
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

// ---------------------------------------------------------------------------
// Tags and layers
// ---------------------------------------------------------------------------

std::string Editor::tagOf(Entity e) {
    const EntityTag* t = world().valid(e) ? world().tryGet<EntityTag>(e) : nullptr;
    return t ? t->value : std::string();
}

int Editor::layerOf(Entity e) {
    const EntityLayer* l = world().valid(e) ? world().tryGet<EntityLayer>(e) : nullptr;
    return l ? std::clamp(l->index, 0, ProjectSettings::kLayerCount - 1) : 0;
}

std::string Editor::layerName(int layer) const {
    if (layer < 0 || layer >= ProjectSettings::kLayerCount) return "Layer " + std::to_string(layer);
    const std::string& n = m_project.layerNames[static_cast<size_t>(layer)];
    return n.empty() ? "Layer " + std::to_string(layer) : n;
}

void Editor::setTag(const std::vector<Entity>& entities, const std::string& tag) {
    World& w = world();
    bool change = false;
    for (Entity e : entities)
        if (w.valid(e) && tagOf(e) != tag) change = true;
    if (!change) return;
    recordUndo(tag.empty() ? "Clear Tag" : "Set Tag " + tag);
    for (Entity e : entities) {
        if (!w.valid(e)) continue;
        if (tag.empty()) w.remove<EntityTag>(e);
        else w.add<EntityTag>(e, EntityTag{tag});
    }
    markDirty();
}

void Editor::setLayer(const std::vector<Entity>& entities, int layer) {
    layer = std::clamp(layer, 0, ProjectSettings::kLayerCount - 1);
    World& w = world();
    bool change = false;
    for (Entity e : entities)
        if (w.valid(e) && layerOf(e) != layer) change = true;
    if (!change) return;
    recordUndo("Set Layer " + layerName(layer));
    for (Entity e : entities) {
        if (!w.valid(e)) continue;
        if (layer == 0) w.remove<EntityLayer>(e);
        else w.add<EntityLayer>(e, EntityLayer{layer});
    }
    markDirty();
}

// ---------------------------------------------------------------------------
// Search
// ---------------------------------------------------------------------------

EntitySearchQuery parseEntitySearch(const std::string& query) {
    EntitySearchQuery q;
    size_t i = 0;
    while (i < query.size()) {
        while (i < query.size() && std::isspace(static_cast<unsigned char>(query[i]))) ++i;
        size_t end = i;
        while (end < query.size() && !std::isspace(static_cast<unsigned char>(query[end]))) ++end;
        if (end > i) {
            std::string term = lower(query.substr(i, end - i));
            auto prefixed = [&](const char* prefix, std::vector<std::string>& into) {
                const size_t n = std::char_traits<char>::length(prefix);
                if (term.compare(0, n, prefix) != 0) return false;
                into.push_back(term.substr(n));
                return true;
            };
            if (!prefixed("t:", q.types) && !prefixed("tag:", q.tags) && !prefixed("layer:", q.layers)) q.words.push_back(term);
        }
        i = end;
    }
    return q;
}

bool entityMatches(Editor& ed, Entity e, const EntitySearchQuery& q) {
    if (q.empty()) return false;
    World& w = ed.world();
    if (!w.valid(e) || w.pendingDestroy(e)) return false;
    if (!q.words.empty()) {
        const std::string name = lower(ed.entityLabel(e));
        for (const std::string& word : q.words)
            if (name.find(word) == std::string::npos) return false;
    }
    for (const std::string& type : q.types) {
        bool any = false;
        for (const ComponentInfo& c : components())
            if (lower(c.name).find(type) != std::string::npos && c.has(w, e)) {
                any = true;
                break;
            }
        if (!any) return false;
    }
    for (const std::string& tag : q.tags) {
        const std::string mine = lower(ed.tagOf(e));
        if (tag.empty() ? mine.empty() : mine != tag) return false; // "tag:" alone: untagged entities
    }
    for (const std::string& layer : q.layers) {
        const int mine = ed.layerOf(e);
        if (layer != std::to_string(mine) && layer != lower(ed.layerName(mine))) return false;
    }
    return true;
}

std::vector<int> searchHighlight(const EntitySearchQuery& q, const std::string& label) {
    std::vector<int> out;
    const std::string l = lower(label);
    for (const std::string& word : q.words) {
        if (word.empty()) continue;
        const size_t at = l.find(word);
        if (at == std::string::npos) continue;
        for (size_t i = at; i < at + word.size(); ++i) out.push_back(static_cast<int>(i));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::vector<Entity> Editor::searchEntities(const std::string& query) {
    const EntitySearchQuery q = parseEntitySearch(query);
    std::vector<Entity> out;
    if (q.empty()) return out;
    for (Entity e : hierarchyOrder())
        if (entityMatches(*this, e, q)) out.push_back(e);
    return out;
}

size_t Editor::selectSearchMatches() {
    const std::vector<Entity> matches = searchEntities(m_hierarchySearch);
    setSelection(matches, matches.empty() ? kNullEntity : matches.front());
    return matches.size();
}

} // namespace sd::editor
