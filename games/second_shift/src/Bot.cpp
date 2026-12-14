#include "Bot.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <queue>

using namespace sd;

namespace shift {

// ----- NavGrid ---------------------------------------------------------------------------

void NavGrid::build(const World& world, float bodyRadius) {
    m_x0 = -10.0f;
    m_z0 = -16.0f;
    m_step = 0.2f;
    m_nx = static_cast<int>(20.0f / m_step);
    m_nz = static_cast<int>((44.0f - m_z0) / m_step);
    m_blocked.assign(static_cast<size_t>(m_nx * m_nz), 0);
    const u32 mask = kLayerWall | kLayerDefault;
    for (int z = 0; z < m_nz; ++z)
        for (int x = 0; x < m_nx; ++x) {
            vec3 c = centerOf(x, z);
            bool hit = !world.overlapSphere(Sphere{c + vec3(0, 0.45f, 0), bodyRadius}, mask, false).empty() ||
                       !world.overlapSphere(Sphere{c + vec3(0, 1.0f, 0), bodyRadius}, mask, false).empty();
            m_blocked[static_cast<size_t>(z * m_nx + x)] = hit ? 1 : 0;
        }
}

NavGrid::Cell NavGrid::cellOf(vec3 p) const {
    return {static_cast<int>(std::floor((p.x - m_x0) / m_step)), static_cast<int>(std::floor((p.z - m_z0) / m_step))};
}
vec3 NavGrid::centerOf(int x, int z) const {
    return {m_x0 + (static_cast<float>(x) + 0.5f) * m_step, 0.0f, m_z0 + (static_cast<float>(z) + 0.5f) * m_step};
}
bool NavGrid::free(vec3 p) const {
    Cell c = cellOf(p);
    return freeCell(c.x, c.z);
}

bool NavGrid::lineFree(vec3 a, vec3 b) const {
    vec3 d = b - a;
    d.y = 0.0f;
    float len = glm::length(d);
    int n = std::max(1, static_cast<int>(len / (m_step * 0.5f)));
    for (int i = 0; i <= n; ++i)
        if (!free(a + d * (static_cast<float>(i) / static_cast<float>(n)))) return false;
    return true;
}

bool NavGrid::route(vec3 from, vec3 target, float reach, std::vector<vec3>& out) const {
    out.clear();
    Cell s = cellOf(from);
    if (!inside(s.x, s.z)) return false;
    // Start from the nearest free cell (the body may graze a wall at rest).
    if (!freeCell(s.x, s.z)) {
        bool found = false;
        for (int r = 1; r <= 3 && !found; ++r)
            for (int dz = -r; dz <= r && !found; ++dz)
                for (int dx = -r; dx <= r && !found; ++dx)
                    if (freeCell(s.x + dx, s.z + dz)) s = {s.x + dx, s.z + dz}, found = true;
        if (!found) return false;
    }
    auto goal = [&](int x, int z) {
        vec3 c = centerOf(x, z);
        vec3 d = c - target;
        d.y = 0.0f;
        return glm::length(d) <= reach;
    };
    auto h = [&](int x, int z) {
        vec3 d = centerOf(x, z) - target;
        d.y = 0.0f;
        return std::max(0.0f, glm::length(d) - reach);
    };
    const size_t n = static_cast<size_t>(m_nx * m_nz);
    std::vector<float> g(n, 1e30f);
    std::vector<int> from_(n, -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    int start = s.z * m_nx + s.x;
    g[static_cast<size_t>(start)] = 0.0f;
    open.push({h(s.x, s.z), start});
    int end = -1;
    static const int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, kDz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty()) {
        auto [f, idx] = open.top();
        open.pop();
        int x = idx % m_nx, z = idx / m_nx;
        if (f - h(x, z) > g[static_cast<size_t>(idx)] + 1e-4f) continue;
        if (goal(x, z)) {
            end = idx;
            break;
        }
        for (int k = 0; k < 8; ++k) {
            int nx = x + kDx[k], nz = z + kDz[k];
            if (!freeCell(nx, nz)) continue;
            if (k >= 4 && (!freeCell(x + kDx[k], z) || !freeCell(x, z + kDz[k]))) continue; // no corner cutting
            float cost = g[static_cast<size_t>(idx)] + (k < 4 ? 1.0f : 1.41421f) * m_step;
            int ni = nz * m_nx + nx;
            if (cost < g[static_cast<size_t>(ni)]) {
                g[static_cast<size_t>(ni)] = cost;
                from_[static_cast<size_t>(ni)] = idx;
                open.push({cost + h(nx, nz), ni});
            }
        }
    }
    if (end < 0) return false;
    std::vector<vec3> cells;
    for (int i = end; i >= 0; i = from_[static_cast<size_t>(i)]) cells.push_back(centerOf(i % m_nx, i / m_nx));
    std::reverse(cells.begin(), cells.end());
    // Keep a waypoint only where the straight line from the last kept one stops being free.
    vec3 anchor = from;
    for (size_t i = 1; i < cells.size(); ++i)
        if (!lineFree(anchor, cells[i])) {
            out.push_back(cells[i - 1]);
            anchor = cells[i - 1];
        }
    out.push_back(cells.back());
    return true;
}

// ----- the shift bot -------------------------------------------------------------------------

namespace {

class HeadlessHost : public GameplayHost {
public:
    std::function<bool(const std::string&, const Action&)> onHook;
    std::vector<std::string> looks;
    void look(const std::string& text) override { looks.push_back(text); }
    void say(const NpcDef&, const DialogueNode&, std::function<void()> done) override { done(); }
    void sound(const std::string&, float, float) override {}
    bool hook(const std::string& name, const Action& a) override { return onHook ? onHook(name, a) : false; }
};

std::string fmt(vec3 p) {
    char buf[48];
    std::snprintf(buf, sizeof buf, "(%.1f, %.1f)", p.x, p.z);
    return buf;
}

// When there is no route, say which doorway on the plan's way is physically blocked, and by what.
std::string blockedDoorway(const Plan& plan, World& world, const NavGrid& nav, const std::string& from, const std::string& to) {
    // Breadth-first over open doors, as the director's graph sees the house.
    std::map<std::string, std::pair<std::string, std::string>> prev{{from, {"", ""}}};
    std::vector<std::string> queue{from};
    for (size_t i = 0; i < queue.size(); ++i)
        for (const EdgeDef& e : edges()) {
            if (!plan.doorOpen(e.id)) continue;
            const std::string* n = e.a == queue[i] ? &e.b : e.b == queue[i] ? &e.a : nullptr;
            if (n && !prev.count(*n)) prev[*n] = {queue[i], e.id}, queue.push_back(*n);
        }
    if (!prev.count(to)) return "";
    for (std::string r = to; r != from; r = prev[r].first) {
        const EdgeDef* e = findEdge(prev[r].second);
        vec3 n = e->alongX ? vec3(0, 0, 1) : vec3(1, 0, 0);
        for (float side : {-0.5f, 0.5f}) {
            vec3 p = e->mid + n * side;
            if (nav.free(p)) continue;
            // The nearest solid thing to that side of the doorway.
            std::string what = "something";
            float best = 1e9f;
            for (auto [ent, c] : world.view<Collider>().each()) {
                if (!c.enabled || !(c.layer & kLayerDefault)) continue;
                const Name* nm = world.tryGet<Name>(ent);
                if (!nm) continue;
                float d = glm::length(vec3(world.worldMatrix(ent)[3]) - p - vec3(0, 0.5f, 0));
                if (d < best) best = d, what = nm->value;
            }
            if (what.size() > 6 && what.substr(what.size() - 6) == "_solid") what.resize(what.size() - 6);
            return "the doorway " + e->id + " is blocked on the " + roomAt(p) + " side by " + what;
        }
    }
    return "";
}

} // namespace

BotReport runShiftBot(const Plan& plan) {
    BotReport report;
    World world;
    Tweens tweens;
    BuiltHouse house = buildHouse(world, plan, BuildOptions{});
    GameData data = makeGameData(plan);
    HeadlessHost host;
    GameplaySystem play(host);
    play.begin(world, tweens, data);
    GameState& state = play.state();

    bool ended = false, turnedBack = false;
    const Plan late = plan.afterLamp();
    host.onHook = [&](const std::string& name, const Action& a) {
        if (name == "took") {
            for (int i = 0; i < static_cast<int>(state.slots().size()); ++i)
                if (state.slots()[static_cast<size_t>(i)] == a.text) state.select(i);
            return true;
        }
        if (name == "lampFed") {
            for (const std::string& e : plan.late.seal) setDoor(world, house, e, false);
            for (const std::string& e : plan.late.open) setDoor(world, house, e, true);
            if (plan.late.moveKeeper) placeKeeper(world, house, late.keeper);
            return true;
        }
        if (name == "endVisit") return ended = true;
        if (name == "turnBack") return turnedBack = true;
        return name == "read" || name == "talked";
    };

    FirstPersonController body;
    body.walkSpeed = 2.4f;
    body.runMultiplier = 1.0f;
    body.setPosition(house.start);
    body.setYawPitch(house.startYaw, 0.0f);
    Input input;
    NavGrid nav;
    nav.build(world);
    const float dt = 1.0f / 60.0f;
    auto say = [&](const std::string& s) { report.log.push_back(s); };
    auto fail = [&](const std::string& s) {
        report.failure = s;
        say("FAILED: " + s);
        play.end();
        return report;
    };
    auto bad = [&](const std::string& s) {
        report.failure = s;
        say("FAILED: " + s);
        return false;
    };
    auto step = [&] {
        body.fixedUpdate(world, input, dt);
        tweens.update(dt);
        play.update(dt, body.feet() + vec3(0, 0.5f, 0));
        report.simSeconds += dt;
    };

    // Walk a route with the real controller: face the next waypoint, hold W.
    auto walk = [&](const std::vector<vec3>& path, float limitSeconds, std::string& why) {
        size_t i = 0;
        float t = 0.0f, stuck = 0.0f;
        vec3 last = body.feet();
        while (i < path.size()) {
            vec3 d = path[i] - body.feet();
            d.y = 0.0f;
            float tol = i + 1 == path.size() ? 0.15f : 0.3f;
            if (glm::length(d) < tol) {
                ++i;
                continue;
            }
            body.setYawPitch(std::atan2(-d.x, -d.z), 0.0f);
            input.onKey(SDL_SCANCODE_W, true);
            step();
            report.pathMetres += glm::length(body.feet() - last);
            stuck = glm::length(body.feet() - last) < 0.004f ? stuck + dt : 0.0f;
            last = body.feet();
            t += dt;
            if (stuck > 2.0f) {
                why = "stuck at " + fmt(body.feet()) + " on the way to " + fmt(path[i]);
                input.onKey(SDL_SCANCODE_W, false);
                return false;
            }
            if (t > limitSeconds) {
                why = "ran out of time at " + fmt(body.feet());
                input.onKey(SDL_SCANCODE_W, false);
                return false;
            }
        }
        input.onKey(SDL_SCANCODE_W, false);
        for (int k = 0; k < 20; ++k) step(); // come to rest
        return true;
    };

    // Go within reach of an interactable, aim at it, and use it through the real probe and rules.
    auto useThing = [&](const std::string& id, float reach) -> bool {
        Entity e = play.findEntity(id);
        if (e == kNullEntity) return bad("the house has no " + id);
        vec3 target = vec3(world.worldMatrix(e)[3]);
        std::vector<vec3> path;
        if (!nav.route(body.feet(), target, reach, path)) {
            std::string where = blockedDoorway(state.get("lamp_fed") ? plan.afterLamp() : plan, world, nav, roomAt(body.feet()), roomAt(target));
            return bad("no walkable route from " + roomAt(body.feet()) + " " + fmt(body.feet()) + " to " + id + " in " + roomAt(target) +
                       (where.empty() ? "" : ": " + where));
        }
        std::string why;
        if (!walk(path, 120.0f, why)) return bad("walking to " + id + ": " + why);
        body.lookAt(target);
        RayHit hit = body.probe(world, InteractionProbe{2.2f, kLayerInteractable, kLayerWall});
        Entity under = hit ? play.clickable(hit.entity) : kNullEntity;
        if (under != e) {
            const Name* n = under != kNullEntity ? world.tryGet<Name>(under) : nullptr;
            return bad("standing at " + fmt(body.feet()) + " the cursor is on " + (n ? n->value : std::string("nothing")) + ", not " + id);
        }
        play.interact(e);
        for (int k = 0; k < 30; ++k) step();
        say("used " + id + " from " + roomAt(body.feet()) + " " + fmt(body.feet()));
        return true;
    };

    say("start on the causeway " + fmt(body.feet()));
    const Prop* can = plan.findProp("oil_can");
    if (!can) return fail("the plan has no oil_can");
    if (!useThing("oil_can", 0.9f)) return report;
    if (!state.has("can_full")) return fail("picking up the oil can did not give can_full");
    if (!useThing(kLampId, 1.5f)) return report;
    if (!state.get("lamp_fed")) return fail("using the oil can on the Lamp did not feed it");
    if (!plan.late.empty()) {
        nav.build(world); // doors changed behind the bot
        say("the house changed behind it (after_lamp)");
    }
    std::vector<vec3> path;
    vec3 exit{0.0f, 0.0f, kExitZ + 2.0f};
    if (!nav.route(body.feet(), exit, 0.5f, path)) {
        std::string where = blockedDoorway(late, world, nav, "lamp", "porch");
        return fail("no walkable route from the Lamp back out to the causeway" + (where.empty() ? "" : ": " + where));
    }
    std::string why;
    if (!walk(path, 160.0f, why)) return fail("walking out: " + why);
    for (int k = 0; k < 30 && !ended; ++k) step();
    if (!ended) return fail("reached the causeway but the visit did not end");
    if (turnedBack) say("note: the turn-back trigger fired on the way out");
    char buf[96];
    std::snprintf(buf, sizeof buf, "finished the shift: %.0f s simulated, %.0f m walked", report.simSeconds, report.pathMetres);
    say(buf);
    report.ok = true;
    play.end();
    return report;
}

} // namespace shift
