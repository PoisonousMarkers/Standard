#include "Ears.h"
#include "Fittings.h"
#include "Hud.h"
#include <algorithm>

namespace wl {

namespace {

constexpr float kStays = 3.0f;       // m further than it came in from, so that it doesn't flicker at the edge
constexpr size_t kMostMachines = 4, kMostThings = 2;
constexpr float kMoves = 0.5f;       // m/s nearer or further that count as coming or going
constexpr float kSoundEye = 0.4f;    // s over which that is judged
constexpr float kWayHolds = 0.8f;    // s that a judgement stays at least

const vec4 kMark = color::hex(0xdedad1, 1.0f);
vec4 fade(vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }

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

namespace {

// Strokes are laid from round dots close to each other: the edges of those are smooth at every angle, and the ends
// are round. Colours are solid, because the dots lie over each other.
void dot(UiDrawList& list, vec2 at, vec4 colour, float across, float k) {
    const float r = 0.5f * std::max(across * k, 1.6f);
    list.rect(at * k - vec2(r), vec2(2.0f * r), colour, r);
}
void line(UiDrawList& list, vec2 a, vec2 b, vec4 colour, float thick, float k) {
    const int n = std::max(static_cast<int>(std::ceil(glm::length(b - a) / (0.3f * thick))), 1);
    for (int i = 0; i <= n; ++i) dot(list, glm::mix(a, b, static_cast<float>(i) / static_cast<float>(n)), colour, thick, k);
}
// Part of a circle around `centre`, `half` radians to each side of the way `d`.
void wave(UiDrawList& list, vec2 centre, vec2 d, float radius, float half, vec4 colour, float thick, float k) {
    const float mid = std::atan2(d.x, -d.y);
    const int n = std::max(static_cast<int>(std::ceil(2.0f * half * radius / (0.3f * thick))), 2);
    for (int i = 0; i <= n; ++i) {
        const float a = mid + half * (2.0f * static_cast<float>(i) / static_cast<float>(n) - 1.0f);
        dot(list, centre + vec2(std::sin(a), -std::cos(a)) * radius, colour, thick, k);
    }
}

} // namespace

void drawHeard(UiContext& ctx, UiDrawList& list, const HeardMark& m, vec2 at, vec2 d, float k, float alpha) {
    const vec4 dark(0.02f, 0.03f, 0.03f, 0.40f * alpha), ground(0.035f, 0.045f, 0.05f, 0.6f * alpha);
    if (m.kind != HeardMark::Kind::Machine) { // a sign, and a wave on the side it is on
        const bool core = m.kind == HeardMark::Kind::Core;
        const vec4 colour = fade(core ? kCore : kMark, alpha);
        list.rect((at - vec2(19.0f)) * k, vec2(38.0f) * k, ground, 19.0f * k);
        drawPicture(list, sign(core ? "machine" : "case"), {(at - vec2(13.5f)) * k, vec2(27.0f) * k}, core ? kCore : kMark, alpha);
        for (const bool under : {true, false}) wave(list, at, d, 27.0f, 0.55f, under ? dark : colour, under ? 6.0f : 3.4f, k);
        return;
    }
    // Waves that open towards it: one for a light machine, three strong ones for a heavy one.
    const bool heavy = m.weight == HeardMark::Weight::Heavy, light = m.weight == HeardMark::Weight::Light;
    const int waves = heavy ? 3 : light ? 1 : 2;
    const float thick = heavy ? 4.4f : 3.6f, first = 15.0f, step = 9.5f, core = heavy ? 5.0f : 4.4f;
    const vec2 base = at - d * (0.5f * (first + step * static_cast<float>(waves - 1)));
    const vec4 colour = fade(kMark, alpha);
    for (const bool under : {true, false}) {
        const float edge = under ? 1.8f : 0.0f;
        for (int i = 0; i < waves; ++i) wave(list, base, d, first + step * static_cast<float>(i), 0.72f, under ? dark : colour, thick + 2.0f * edge, k);
        dot(list, base, under ? fade(dark, 2.0f) : colour, 2.0f * (core + edge), k);
    }
    const float say = alpha * m.words;
    if ((m.name.empty() && m.way == 0) || say < 0.01f) return;
    TextFormat f;
    f.font = f.bold = ctx.boldFont();
    f.size = 19.0f;
    f.rich = false;
    f.color = kMark;
    const TextLayout text = layoutText(m.name.empty() ? "" : m.name + " " + std::to_string(m.metres) + " m", f, 0.0f);
    const float arrow = m.way != 0 ? (m.name.empty() ? 14.0f : 22.0f) : 0.0f, wide = text.size.x + arrow;
    const vec2 from = glm::round((at + vec2(-0.5f * wide, 25.0f)) * k);
    list.rect(from - vec2(8.0f, 1.0f) * k, vec2(wide + 16.0f, 25.0f) * k, fade(ground, m.words), 5.0f * k); // as dark as the display's other words lie on
    list.text(text, from, say, static_cast<size_t>(-1), k);
    if (m.way == 0) return;
    // Two points beside it, towards you or away from you.
    const vec2 mid = from / k + vec2(wide - 7.0f, 11.5f), v = -d * static_cast<float>(m.way), side(-v.y, v.x);
    for (const float along : {-3.5f, 3.5f}) {
        const vec2 tip = mid + v * (along + 2.5f);
        for (const float x : {-5.0f, 5.0f}) line(list, tip - v * 5.0f + side * x, tip, fade(kMark, say), 2.3f, k);
    }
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

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        const float k = std::max(ctx.scale(), 1e-3f);
        const vec2 size = paint.rect.size / k, middle = size * 0.5f;
        struct Taken { vec2 at, half; };
        std::vector<Taken> taken;
        const auto place = [&](float angle) { return onRing(besideFigure(angle, h->s.figureFrom / k - middle, h->s.figureTo / k - middle, size.y), size.y); };
        for (const float w : h->s.watchers) taken.push_back({place(w), {62.0f, 40.0f}});
        for (const HeardMark& m : h->marks) {
            const vec3 to = m.at - h->s.feet;
            const float angle = std::atan2(glm::dot(to, yawRight(h->s.yaw)), glm::dot(to, yawForward(h->s.yaw)));
            const vec2 at = place(angle);
            const auto free = [&](const vec2& half) {
                return std::none_of(taken.begin(), taken.end(), [&](const Taken& t) { return std::abs(t.at.x - at.x) < t.half.x + half.x && std::abs(t.at.y - at.y) < t.half.y + half.y; });
            };
            // Where it is crowded a machine goes without its name first, and only then without its mark.
            const vec2 bare(24.0f, 26.0f), named(68.0f, 34.0f);
            const bool says = m.kind == HeardMark::Kind::Machine && (!m.name.empty() || m.way != 0), words = says && free(named), room = words || free(bare);
            Impl::Clear& clear = h->clear.try_emplace({static_cast<int>(m.kind), m.id}, Impl::Clear{room ? 1.0f : 0.0f, words ? 1.0f : 0.0f}).first->second;
            const auto ease = [&](float& v, bool on) { v = math::saturate(v + (on ? h->dt / 0.25f : -h->dt / 0.15f)); };
            ease(clear.mark, room), ease(clear.words, words);
            if (room) taken.push_back({at, words ? named : bare});
            HeardMark drawn = m;
            drawn.words = clear.words;
            if (const float a = paint.opacity * m.shown * clear.mark; a > 0.01f) drawHeard(ctx, list, drawn, middle + at, vec2(std::sin(angle), -std::cos(angle)), k, a);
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
