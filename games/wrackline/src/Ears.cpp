#include "Ears.h"
#include "Hud.h"
#include "HudInk.h"
#include <algorithm>
#include <utility>

namespace wl {

namespace {

constexpr float kStays = 3.0f;       // m further than it came in from, so that it doesn't flicker at the edge
constexpr size_t kMostMachines = 4, kMostThings = 2;
constexpr float kMoves = 0.5f;       // m/s nearer or further that count as coming or going
constexpr float kSoundEye = 0.4f;    // s over which that is judged
constexpr float kWayHolds = 0.8f;    // s that a judgement stays at least

const vec4 kMark = color::hex(0xdedad1, 1.0f);

} // namespace

Ears::Heard& Ears::heard(HeardMark::Kind kind, int id, const vec3& at) {
    const auto [it, fresh] = m_all.try_emplace({static_cast<int>(kind), id});
    Heard& h = it->second;
    if (fresh) h.mark.kind = kind, h.mark.id = id, h.last = at;
    return h;
}

void Ears::update(const RaidGame& game, const SkillEffects& can, const SkillRules& rules, float dt) {
    const Sim& sim = game.sim();
    const vec3 feet = sim.motor().feet();
    for (auto& [key, h] : m_all) h.now = false;
    const auto within = [&](HeardMark::Kind kind, int id, const vec3& at, float reach) {
        const auto was = m_all.find({static_cast<int>(kind), id});
        const float away = glm::distance(at, feet);
        return reach > 0.0f && away < reach + (was != m_all.end() && was->second.mark.shown > 0.0f ? kStays : 0.0f);
    };
    // Only the nearest few: this one is further away than those that are there already.
    const auto nearest = [&](HeardMark::Kind kind, size_t most) {
        std::vector<Heard*> all;
        for (auto& [key, h] : m_all)
            if (h.now && h.mark.kind == kind) all.push_back(&h);
        std::stable_sort(all.begin(), all.end(), [](const Heard* a, const Heard* b) {
            const auto far = [](const Heard* h) { return h->mark.distance - (h->mark.shown > 0.0f ? kStays : 0.0f); };
            return far(a) < far(b);
        });
        for (size_t i = most; i < all.size(); ++i) all[i]->now = false;
    };

    if (sim.alive()) {
        const auto& robots = sim.robots();
        const bool fight = std::any_of(robots.begin(), robots.end(), [](const auto& r) { return !r->dead() && r->mood() == Mood::Hostile; });
        for (const auto& r : robots) {
            if (fight) break;
            const float carries = soundCarries(rules, r->kind());
            if (r->dead() || carries <= 0.0f || r->mood() != Mood::Working || r->notice() >= 0.05f) continue;
            const vec3 at = r->position();
            if (!within(HeardMark::Kind::Machine, r->id(), at, std::min(can.hearsMachines, carries))) continue;
            Heard& h = heard(HeardMark::Kind::Machine, r->id(), at);
            HeardMark& m = h.mark;
            m.weight = can.tellsWeight <= 0.0f ? HeardMark::Weight::Unknown : heavyMachine(r->kind()) ? HeardMark::Weight::Heavy : HeardMark::Weight::Light;
            m.name = can.tellsName > 0.0f ? robotName(r->kind()) : "";
            // Its own going, not yours.
            if (dt > 0.0f) h.closing = math::damp(h.closing, (glm::distance(h.last, feet) - glm::distance(at, feet)) / dt, 1.0f / kSoundEye, dt);
            h.held += dt;
            const int way = can.tellsWay <= 0.0f ? 0 : h.closing > kMoves ? 1 : h.closing < -kMoves ? -1 : 0;
            if (way != m.way && h.held > kWayHolds) m.way = way, h.held = 0.0f;
            m.at = h.last = at;
            m.distance = glm::distance(at, feet);
            if (std::abs(m.distance - static_cast<float>(m.metres)) > 3.2f) m.metres = std::max(5 * static_cast<int>(std::lround(m.distance / 5.0f)), 5);
            h.now = true;
        }
        const auto& cases = game.loot().cases();
        for (size_t i = 0; i < cases.size(); ++i) {
            const Loot::Case& c = cases[i];
            const bool core = !c.machine.empty() && game.loot().holdsCore(c);
            if (!core && !(c.supply && c.sealed)) continue;
            const HeardMark::Kind kind = core ? HeardMark::Kind::Core : HeardMark::Kind::Case;
            const int id = static_cast<int>(i);
            if (!within(kind, id, c.spot.position, core ? can.hearsCores : can.hearsCases)) continue;
            Heard& h = heard(kind, id, c.spot.position);
            h.mark.at = c.spot.position;
            h.mark.distance = glm::distance(h.mark.at, feet);
            h.now = true;
        }
    }
    nearest(HeardMark::Kind::Machine, kMostMachines);
    nearest(HeardMark::Kind::Case, kMostThings);
    nearest(HeardMark::Kind::Core, kMostThings);

    m_marks.clear();
    for (auto it = m_all.begin(); it != m_all.end();) {
        Heard& h = it->second;
        h.mark.shown = math::saturate(h.mark.shown + (h.now ? dt / 0.35f : -dt / 0.5f));
        if (!h.now && h.mark.shown <= 0.0f) {
            it = m_all.erase(it);
            continue;
        }
        m_marks.push_back(h.mark);
        ++it;
    }
    std::stable_sort(m_marks.begin(), m_marks.end(), [](const HeardMark& a, const HeardMark& b) { return a.distance < b.distance; });
}

// --- On the screen ----------------------------------------------------------------------------

// Small and pale, standing on `at`: strokes for a machine, more of them for a heavier one; a square for a container; a violet
// point for a core.
void drawHeard(HudInk& ink, const HeardMark& m, vec2 at, float alpha) {
    const float before = std::exchange(ink.alpha, ink.alpha * alpha);
    const auto lay = [&](vec2 from, vec2 size, vec4 colour, float round) {
        ink.box(from - vec2(1.6f), size + vec2(3.2f), {0.02f, 0.025f, 0.03f, 0.8f}, round + 1.0f);
        ink.box(from, size, colour, round);
    };
    if (m.kind == HeardMark::Kind::Machine) {
        const int strokes = m.weight == HeardMark::Weight::Heavy ? 3 : m.weight == HeardMark::Weight::Light ? 1 : 2;
        const float wide = 2.6f, step = 5.0f, x = at.x - 0.5f * (step * static_cast<float>(strokes - 1) + wide);
        for (const bool under : {true, false})
            for (int i = 0; i < strokes; ++i) {
                const vec2 from(x + step * static_cast<float>(i), at.y - 9.0f);
                if (under) ink.box(from - vec2(1.6f), vec2(wide + 3.2f, 12.2f), {0.02f, 0.025f, 0.03f, 0.8f}, 1.0f);
                else ink.box(from, {wide, 9.0f}, kMark, 0.5f);
            }
    } else if (m.kind == HeardMark::Kind::Core) lay(at - vec2(4.0f, 8.5f), vec2(8.0f), kCore, 4.0f);
    else lay(at - vec2(4.0f, 8.5f), vec2(8.0f), kMark, 1.0f);
    ink.alpha = before;
}

// "Drover 25 m", and two points: up, it comes closer; down, it goes.
float heardWidth(HudInk& ink, const HeardMark& m, float points) {
    return ink.measure(m.name, points).x + 7.0f + ink.measure(std::to_string(m.metres) + " m", points, HudInk::Bold).x + (m.way != 0 ? 20.0f : 0.0f);
}
void sayHeard(HudInk& ink, const HeardMark& m, vec2 at, float points) {
    at.x += ink.line(m.name, at, points, kMark).x + 7.0f;
    at.x += ink.line(std::to_string(m.metres) + " m", at, points, kMark, HudInk::Left, HudInk::Bold).x + 10.0f;
    if (m.way != 0)
        for (const float y : {-5.0f, 3.0f}) ink.chevron({at.x + 4.0f, at.y + (m.way > 0 ? y - 1.0f : y + 4.0f)}, m.way > 0 ? 0.0f : 0.5f * hud::kTurn, 5.0f, kMark, 2.2f);
}

} // namespace wl
