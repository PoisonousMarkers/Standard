#include "SearchView.h"
#include "Containers.h"
#include "Loot.h"

namespace wl {

namespace {

constexpr float kHandsThere = 0.36f; // of the time to open: until then they are on their way
constexpr float kArms = 1.15f;       // m from its side: further off nobody holds it any more

struct HowItOpens {
    const Opening* how = nullptr;
    vec3 half{0.5f};
    float mount = 0.0f;
};
// THE ONE PLACE that says how a container opens. With Loot's own containers: take all three from the case.
HowItOpens howItOpens(const Loot::Case& c) {
    const ContainerKind* k = containerKind(c.piece);
    return k ? HowItOpens{&k->how, 0.5f * k->size, k->mount} : HowItOpens{};
}

} // namespace

SearchView searchView(const Loot& loot, int looking, float alpha) {
    SearchView v;
    const int id = loot.opening() >= 0 ? loot.opening() : looking;
    if (id < 0 || id >= static_cast<int>(loot.cases().size())) return v;
    const Loot::Case& c = loot.cases()[static_cast<size_t>(id)];
    v.id = id;
    v.at = c.spot.position, v.yaw = c.spot.yaw;
    v.openTime = loot.data().rules.openTime;
    if (c.bag) v.kind = SearchView::Kind::Bag, v.half = {0.275f, 0.12f, 0.19f};
    else if (!c.machine.empty()) {
        v.kind = SearchView::Kind::Wreck;
        if (const auto m = loot.data().machines.find(c.machine); m != loot.data().machines.end()) v.half = m->second.half, v.openTime = m->second.openTime;
    } else {
        const HowItOpens h = howItOpens(c);
        v.how = h.how, v.half = h.half, v.mount = h.mount;
    }
    v.opening = loot.opening() == id;
    v.progress = v.opening ? loot.openProgress() : 1.0f;
    v.open = c.lift;
    if (v.opening) { // between two steps
        const float back = (1.0f - alpha) / 60.0f / std::max(v.openTime, 0.1f);
        v.progress = math::saturate(v.progress - back);
        if (v.open < 1.0f && v.open > 0.0f) v.open = std::max(v.open - back / (1.0f - kHandsThere), 0.0f);
    }
    v.searching = !v.opening && loot.searching(c);
    v.find = loot.searchProgress(c);
    v.found = c.searched;
    if (v.searching) v.item = c.holds.slots[static_cast<size_t>(c.searched)].item;
    return v;
}

float partsOpen(float drawn, float progress, float away, float dt) {
    if (away > kArms) return std::max(drawn - dt / 0.35f, 0.0f);
    return std::max(drawn, std::min(drawn + dt / 0.25f, math::saturate((progress - kHandsThere) / (1.0f - kHandsThere))));
}

int SearchView::phase() const {
    if (!opening) return 2;
    return how && !how->parts.empty() && open > how->parts.front().from + 0.02f ? 1 : 0;
}

Stand standBefore(const SearchView& v, const vec3& feet, PhysicsWorld* world, const vec3* stood) {
    const quat turn = glm::angleAxis(v.yaw, math::kUp);
    const vec3 local = v.local(feet), h = v.half;
    Stand s;
    if (v.kind == SearchView::Kind::Case) {
        const Opening none;
        const Opening& how = v.how ? *v.how : none;
        // The hands decide where the middle of the body goes; beside or behind it, over to that corner as far as they reach.
        float x = how.inside.x, room = 0.5f * h.x;
        if (!how.grips.empty()) {
            x = 0.0f;
            for (const Opening::Grip& g : how.grips) x += g.at.x / static_cast<float>(how.grips.size());
            room = how.grips.size() > 1 ? 0.12f : 0.04f;
            // One hand at a door: out of its way, on the side where it comes open.
            const Opening::Part* p = how.grips.front().on >= 0 ? &how.parts[static_cast<size_t>(how.grips.front().on)] : nullptr;
            while (p && p->on >= 0) p = &how.parts[static_cast<size_t>(p->on)];
            const bool swings = p && std::abs(p->axis.y) > 0.7f && p->angle > 0.9f && glm::length(p->slide) < 0.01f;
            if (swings && how.grips.size() == 1) x += (x > p->hinge.x ? 0.13f : -0.13f);
            else if (p && std::abs(p->axis.x) > 0.7f && p->angle > 0.9f && std::abs(local.x) > h.x - 0.1f && local.z > -h.z - 0.35f) room = std::max(h.x - 0.32f, 0.0f); // a lid goes up all along
        }
        const float most = std::max(h.x - 0.10f, 0.0f);
        x = math::clamp(stood ? v.local(*stood).x : math::clamp(local.x, x - room, x + room), -most, most);
        // Close enough to get hold of it, a step back before what comes out, and a step in again for the search. What a
        // drawer holds has come out to you.
        float away = how.stand;
        if (const int phase = v.phase(); phase != 1 && !how.parts.empty()) {
            const Opening::Part& main = how.parts.front();
            const bool drawer = std::abs(main.angle) < 0.1f, door = std::abs(main.axis.y) > 0.7f && !drawer;
            if (phase == 0 && (drawer || door)) away = std::min(away, 0.72f);
            if (phase == 2 && !drawer) away = std::min(away, door ? 0.60f : 0.50f);
        }
        s.at = {x, 0.0f, -h.z - away};
        const vec3 rim(math::lerp(x, math::clamp(x, how.inside.x - 0.8f * how.insideHalf.x, how.inside.x + 0.8f * how.insideHalf.x), 0.7f), 0.0f, -h.z);
        s.work = how.grips.empty() ? how.inside.y : how.grips.front().at.y, s.brace = how.rim.y;
        s.rim = v.point(rim), s.at = v.point(s.at);
        const vec3 to = s.rim - s.at;
        s.facing = std::atan2(-to.x, -to.z);
        s.rim.y = s.at.y = v.at.y;
        return s;
    }
    // The nearest side.
    vec3 n(0.0f), on(0.0f); // out of it, and the place on it
    if (std::abs(local.x) - h.x > std::abs(local.z) - h.z) {
        n.x = local.x < 0.0f ? -1.0f : 1.0f;
        const float room = std::max(h.z - 0.30f, 0.0f);
        on = {h.x * n.x, 0.0f, math::clamp(local.z, -room, room)};
    } else {
        n.z = local.z < 0.0f ? -1.0f : 1.0f;
        const float room = std::max(h.x - 0.30f, 0.0f);
        on = {math::clamp(local.x, -room, room), 0.0f, h.z * n.z};
    }
    n = turn * n;
    s.rim = v.point(on);
    float away = 0.50f;
    if (v.kind == SearchView::Kind::Wreck) { // it is smaller than its box, and no box at all: where its hull really is, and how high
        s.work = math::clamp(0.80f * h.y, 0.16f, 0.80f), s.brace = s.work + 0.04f;
        float in = 0.50f * std::min(h.x, h.z), nearest = 1e9f;
        for (float up = math::clamp(1.9f * h.y, 0.20f, 0.92f); world && up > 0.12f; up -= 0.12f) {
            const RayHit hit = world->raycast(Ray{s.rim + n * 0.5f + vec3(0, up, 0), -n}, 0.5f + std::max(h.x, h.z), kLayerRobotPart | kLayerRobotHull);
            if (!hit || hit.distance > nearest - 0.12f) continue; // lower down only for what stands out further
            nearest = hit.distance, in = nearest - 0.5f;
            s.brace = up, s.work = std::max(up - 0.14f, 0.16f);
        }
        s.rim -= n * in;
        if (s.work > 0.35f) away = 0.54f;
    } else s.work = 0.12f, s.brace = 0.14f, away = 0.42f;
    s.at = s.rim + n * away;
    s.facing = std::atan2(n.x, n.z);
    s.at.y = s.rim.y = v.at.y;
    return s;
}

} // namespace wl
