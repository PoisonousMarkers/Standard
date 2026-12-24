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

using hud::fade;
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
        for (const auto& r : sim.robots()) {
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

// The quiet kin of the marks for those who watch you (HudAim): the same plate, thinner, with waves in place of a machine
// and only the outline of a point. More waves are a heavier machine.
void drawHeard(HudInk& ink, const HeardMark& m, vec2 at, vec2 d, float alpha) {
    const float before = std::exchange(ink.alpha, ink.alpha * alpha);
    const bool machine = m.kind == HeardMark::Kind::Machine, core = m.kind == HeardMark::Kind::Core;
    const std::string far = std::to_string(m.metres) + " m";
    const float points = 19.0f, high = 36.0f, icon = machine ? 34.0f : 36.0f;
    const float name = machine && !m.name.empty() ? ink.measure(m.name, points).x + 7.0f + ink.measure(far, points, HudInk::Bold).x + 10.0f : 0.0f, arrow = machine && m.way != 0 ? 20.0f : 0.0f;
    const vec2 e(icon + (name + arrow) * m.words, high), c = at - 0.5f * e;
    const vec4 light = core ? kCore : kMark;
    { // the point: two sides without a filling
        const vec2 a = glm::abs(d), half = 0.5f * e, side(-d.y, d.x);
        const float to = std::min(a.x > 1e-3f ? half.x / a.x : 1e6f, a.y > 1e-3f ? half.y / a.y : 1e6f);
        const vec2 tip = at + d * (to + 19.0f);
        for (const bool under : {true, false})
            for (const float s : {1.0f, -1.0f}) ink.stroke(tip, tip - d * 13.0f + side * (s * 6.0f), under ? vec4(0.02f, 0.025f, 0.03f, 0.6f) : fade(light, 0.9f), under ? 5.0f : 2.2f, 1.0f);
    }
    ink.sliced("hud/aim_tag.png", 40.0f, 0.34f, c, e, vec4(1.0f, 1.0f, 1.0f, 0.82f), {0.05f, 0.06f, 0.07f, 0.8f});
    if (machine) {
        const int waves = m.weight == HeardMark::Weight::Heavy ? 3 : m.weight == HeardMark::Weight::Light ? 1 : 2;
        const vec2 from = c + vec2(17.0f - 3.0f * static_cast<float>(waves), 0.5f * high);
        ink.box(from - vec2(2.4f), vec2(4.8f), light, 2.4f);
        for (int i = 0; i < waves; ++i) ink.arc(from, 7.0f + 5.2f * static_cast<float>(i), 0.25f * hud::kTurn - 0.75f, 0.25f * hud::kTurn + 0.75f, light, 2.4f);
        const float say = std::exchange(ink.alpha, ink.alpha * m.words);
        if (m.words > 0.5f) { // while there is room for it
            ink.alpha = say * (2.0f * m.words - 1.0f);
            float x = c.x + icon;
            if (!m.name.empty()) {
                x += ink.line(m.name, {x, at.y}, points, light).x + 7.0f;
                x += ink.line(far, {x, at.y}, points, light, HudInk::Left, HudInk::Bold).x + 10.0f;
            }
            if (m.way != 0) // two points: up, it comes closer; down, it goes
                for (const float y : {-5.0f, 3.0f}) ink.chevron({x + 4.0f, at.y + (m.way > 0 ? y - 1.0f : y + 4.0f)}, m.way > 0 ? 0.0f : 0.5f * hud::kTurn, 5.0f, light, 2.2f);
        }
        ink.alpha = say;
    } else ink.picture(sign(core ? "machine" : "case"), c + 0.5f * e - vec2(12.5f), vec2(25.0f), light);
    ink.alpha = before;
}

struct EarsView::Impl {
    struct Canvas;
    State s;
    std::vector<HeardMark> marks;
    struct Clear { float mark, words; };
    std::map<std::pair<int, int>, Clear> clear; // 0..1: nothing that matters more is in the same place
    Canvas* canvas = nullptr;
    float dt = 0.0f;
};

struct EarsView::Impl::Canvas : UiNode {
    explicit Canvas(Impl& owner) : h(&owner) {
        layout.absolute = true;
        setSize(percent(100), percent(100));
    }
    const char* typeName() const override { return "ears"; }
    Impl* h;
    HudInk ink;

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        const float k = std::max(ctx.scale(), 1e-3f);
        ink.begin(ctx, list, paint, 0.0f);
        const vec2 size = ink.size, middle = size * 0.5f;
        struct Taken { vec2 at, half; };
        std::vector<Taken> taken;
        const auto place = [&](float angle) { return onRing(besideFigure(angle, h->s.figureFrom / k - middle, h->s.figureTo / k - middle, size.y), size.y); };
        for (const float w : h->s.watchers) taken.push_back({place(w), {66.0f, 44.0f}});
        for (const HeardMark& m : h->marks) {
            const vec3 to = m.at - h->s.feet;
            const float angle = std::atan2(glm::dot(to, yawRight(h->s.yaw)), glm::dot(to, yawForward(h->s.yaw)));
            const vec2 at = place(angle);
            const auto free = [&](const vec2& half) {
                return std::none_of(taken.begin(), taken.end(), [&](const Taken& t) { return std::abs(t.at.x - at.x) < t.half.x + half.x && std::abs(t.at.y - at.y) < t.half.y + half.y; });
            };
            // Where it is crowded a machine goes without its name first, and only then without its mark.
            const vec2 bare(34.0f, 34.0f), named(86.0f, 34.0f);
            const bool says = m.kind == HeardMark::Kind::Machine && (!m.name.empty() || m.way != 0), words = says && free(named), room = words || free(bare);
            Impl::Clear& clear = h->clear.try_emplace({static_cast<int>(m.kind), m.id}, Impl::Clear{room ? 1.0f : 0.0f, words ? 1.0f : 0.0f}).first->second;
            const auto ease = [&](float& v, bool on) { v = math::saturate(v + (on ? h->dt / 0.25f : -h->dt / 0.15f)); };
            ease(clear.mark, room), ease(clear.words, words);
            if (room) taken.push_back({at, words ? named : bare});
            HeardMark drawn = m;
            drawn.words = clear.words;
            if (const float a = m.shown * clear.mark; a > 0.01f) drawHeard(ink, drawn, middle + at, vec2(std::sin(angle), -std::cos(angle)), a);
        }
        h->dt = 0.0f;
    }
};

void EarsView::build(Scene& scene) {
    m = std::make_shared<Impl>();
    m->canvas = &scene.ui().root().add<Impl::Canvas>(*m);
}
void EarsView::setVisible(bool visible) {
    if (m) m->canvas->setVisible(visible);
}
void EarsView::update(const State& s, float dt) {
    if (!m) return;
    m->s = s;
    m->marks = s.marks ? *s.marks : std::vector<HeardMark>{};
    m->dt += dt;
    std::erase_if(m->clear, [&](const auto& c) { return std::none_of(m->marks.begin(), m->marks.end(), [&](const HeardMark& k) { return static_cast<int>(k.kind) == c.first.first && k.id == c.first.second; }); });
}

} // namespace wl
