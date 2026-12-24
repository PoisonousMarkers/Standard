#include "Hud.h"
#include "Fittings.h"
#include <algorithm>

namespace wl {

namespace {

const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kAmber = color::hex(0xffa326, 1.0f); // amber: only what is or leads to a weak point
const vec4 kCeramicWhite = color::hex(0xdedad1, 1.0f);
const vec4 kRed = color::hex(0xff5a4a, 1.0f);
const vec4 kCloth = color::hex(0xf0e6c8, 1.0f);
const vec4 kBreath = color::hex(0x9fd3c7, 1.0f); // stamina, and what brings it back
const vec4 kShadow = vec4(0.0f, 0.0f, 0.0f, 0.45f);
constexpr float kMargin = 36.0f; // units from the edge of the screen

vec4 fade(vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }

struct MarkLook {
    vec4 colour;
    float inner, outer, thick, life;
    bool hollow = false, diamond = false, cross = false;
};
MarkLook lookOf(Mark m) {
    switch (m) {
    case Mark::Plate: return {kSoft, 8, 14, 4.5f, 0.16f, true};
    case Mark::PlateBreak: return {kWhite, 11, 27, 4.0f, 0.38f};
    case Mark::Weak: return {kAmber, 8, 18, 5.0f, 0.26f, false, true};
    case Mark::PartBreak: return {kAmber, 11, 27, 4.0f, 0.42f};
    case Mark::Kill: return {kRed, 12, 28, 5.0f, 0.60f, false, false, true};
    default: return {kWhite, 8, 16, 3.0f, 0.18f};
    }
}

} // namespace

vec2 onRing(float angle, float high) {
    const float up = std::min(245.0f * high / 1080.0f, 0.5f * high - 260.0f); // on a low screen it stays under the clock and what is said there
    return {std::sin(angle) * 470.0f * high / 1080.0f, -std::cos(angle) * up};
}

float besideFigure(float angle, vec2 boxFrom, vec2 boxTo, float high) {
    const vec2 room(58.0f, 34.0f); // half of a mark, with its point
    const auto clear = [&](float a) {
        const vec2 p = onRing(a, high);
        return p.x + room.x < boxFrom.x || p.x - room.x > boxTo.x || p.y + room.y < boxFrom.y || p.y - room.y > boxTo.y;
    };
    constexpr float kStep = math::kTau / 240.0f;
    for (int i = 0; i <= 120; ++i)
        for (const float to : {1.0f, -1.0f})
            if (const float a = angle + to * kStep * static_cast<float>(i); clear(a)) return a;
    return angle;
}

struct Hud::Impl {
    struct Canvas;
    struct Flash {
        Mark mark;
        float age = 0.0f;
    };
    struct Hurt {
        float angle, damage, age = 0.0f;
        VestTook vest = kVestNone;
    };
    HudState s;
    Canvas* canvas = nullptr;
    std::vector<Flash> marks;
    std::vector<Hurt> hurts;
    float time = 0.0f, areaTime = 0.0f, noticeTime = 100.0f, downTime = 0.0f, hurtFlash = 0.0f, vestFlash = 0.0f;
    float healthShown = 100.0f, vestShown = 0.0f, staminaShown = 0.0f, noiseShown = 0.0f; // staminaShown: opacity
    bool started = false;
    std::string notice, lastNotice;
};

// One node over the whole screen that draws everything itself: positions follow the aim every
// frame, which the layout system is not for. All helpers take UI units.
struct Hud::Impl::Canvas : UiNode {
    explicit Canvas(Impl& owner) : h(&owner) {
        layout.absolute = true;
        setSize(percent(100), percent(100));
    }
    const char* typeName() const override { return "wrackline_hud"; }

    Impl* h;
    UiContext* c = nullptr;
    UiDrawList* l = nullptr;
    float k = 1.0f, alpha = 1.0f; // pixels per unit, opacity
    vec2 size{0.0f};              // of the screen, units

    enum Side { Left, Middle, Right };
    float text(const std::string& t, vec2 at, float points, vec4 colour, Side side = Left, bool bold = false, float width = 0.0f) {
        TextFormat f;
        f.font = bold ? c->boldFont() : c->font();
        f.bold = c->boldFont();
        f.size = points;
        f.color = colour;
        f.rich = false;
        f.align = side == Middle ? TextAlign::Center : side == Right ? TextAlign::Right : TextAlign::Left;
        const TextLayout laid = layoutText(t, f, width);
        const vec2 p = {at.x - (side == Middle ? 0.5f : side == Right ? 1.0f : 0.0f) * laid.size.x, at.y};
        f.color = vec4(0.0f, 0.0f, 0.0f, 0.55f);
        l->text(layoutText(t, f, width), glm::round((p + vec2(1.0f, 1.5f)) * k), alpha, static_cast<size_t>(-1), k);
        l->text(laid, glm::round(p * k), alpha, static_cast<size_t>(-1), k);
        return laid.size.y;
    }
    vec2 measure(const std::string& t, float points, bool bold = false, float width = 0.0f) {
        TextFormat f;
        f.font = bold ? c->boldFont() : c->font();
        f.size = points;
        f.rich = false;
        return layoutText(t, f, width).size;
    }
    void box(vec2 at, vec2 extent, vec4 colour, float radius = 0.0f) { l->rect(at * k, extent * k, fade(colour, alpha), radius * k); }
    void pane(vec2 at, vec2 extent) { drawPane(*l, {at * k, extent * k}, k, alpha); }
    void bar(vec2 at, vec2 extent, float share, vec4 colour, int parts = 20) { drawGauge(*l, {at * k, extent * k}, share, parts, k, colour, alpha); }
    void image(const TextureRef& t, vec2 at, vec2 extent, vec4 tint = vec4(1.0f)) { drawPicture(*l, t, {at * k, extent * k}, tint, alpha); }
    // UiDrawList::line has hard edges when it is slanted, so three widths are laid over each
    // other: a third, two thirds and all of the colour from the edge inward.
    void stroke(vec2 a, vec2 b, vec4 colour, float thick) {
        const float whole = colour.a * alpha, width = std::max(thick * k, 1.4f);
        a *= k;
        b *= k;
        if (std::abs(a.x - b.x) < 0.01f || std::abs(a.y - b.y) < 0.01f) {
            l->line(a, b, fade(colour, alpha), width);
            return;
        }
        float covered = 0.0f;
        for (int i = 1; i <= 3; ++i) {
            const float want = whole * static_cast<float>(i) / 3.0f, w = width + 1.3f * static_cast<float>(2 - i);
            if (w > 0.1f && covered < 1.0f) l->line(a, b, {colour.r, colour.g, colour.b, (want - covered) / (1.0f - covered)}, w);
            covered = want;
        }
    }
    void outlined(vec2 a, vec2 b, vec4 colour, float thick) { // readable on sky and on shadow
        const vec2 d = glm::normalize(b - a) * 1.25f;
        stroke(a - d, b + d, fade(kShadow, colour.a), thick + 2.5f);
        stroke(a, b, colour, thick);
    }
    // Part of a circle, angles in radians clockwise from straight up. Short straight
    // pieces that overlap by a hair: enough to close the seams, too little to show.
    void arc(vec2 centre, float radius, float from, float to, vec4 colour, float thick) {
        const int n = std::max(2, static_cast<int>(std::ceil(std::abs(to - from) * radius * k / 7.0f)));
        for (int i = 0; i < n; ++i) {
            const float a = math::lerp(from, to, static_cast<float>(i) / static_cast<float>(n));
            const float b = math::lerp(from, to, static_cast<float>(i + 1) / static_cast<float>(n));
            const vec2 p = centre + vec2(std::sin(a), -std::cos(a)) * radius, q = centre + vec2(std::sin(b), -std::cos(b)) * radius;
            const vec2 more = (q - p) * 0.02f;
            stroke(p - more, q + more, colour, thick);
        }
    }

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        if (!h->started) return;
        c = &ctx;
        l = &list;
        k = std::max(ctx.scale(), 1e-3f);
        alpha = paint.opacity;
        size = paint.rect.size / k;
        const vec2 middle = size * 0.5f;
        if (h->s.alive) {
            if (h->s.showAim) aim(middle);
            else if (h->s.gadgetDot) dot(middle, kWhite);
            else if (!h->s.atDot.empty()) lineDot(middle);
            if (h->s.bandage < 1.0f) tending(middle, h->s.bandage, "Bandaging", kCloth);
            else if (h->s.linePulls > 0.0f) pulls(middle);
            else if (h->s.stim < 1.0f) tending(middle, h->s.stim, "Using a stim", kBreath);
            hurtArcs(middle);
            watchers(middle);
            labels();
            if (!h->s.doing.empty()) handsLine();
        }
        body();
        gun();
        if (h->s.gadgets) gadgets();
        if (h->s.lineGun) lineGun();
        place();
        if (h->s.showBoard) board();
        corner();
        noticeLine();
        if (!h->s.alive) down(middle);
    }

    // How far a bandage or a stim is.
    void tending(vec2 middle, float done, const char* what, vec4 colour) {
        arc(middle, 46.0f, 0.0f, math::kTau, fade(kWhite, 0.16f), 4.0f);
        if (done > 0.01f) arc(middle, 46.0f, 0.0f, math::kTau * done, colour, 4.0f);
        text(what, middle + vec2(0.0f, 58.0f), 21.0f, colour, Middle);
    }

    // How far the winch is: a small ring, on whatever is behind it, that leaves the machine to be seen.
    void pulls(vec2 middle) {
        arc(middle, 26.0f, 0.0f, math::kTau, fade(kShadow, 0.55f), 8.0f);
        if (h->s.linePulls > 0.01f) arc(middle, 26.0f, 0.0f, math::kTau * h->s.linePulls, kAmber, 4.5f);
    }

    // Where the line gun's hook would go, and what it would do there.
    void lineDot(vec2 middle) {
        const vec4 colour = h->s.dotWorks ? kAmber : kSoft;
        dot(middle, colour);
        const vec2 e = measure(h->s.atDot, 21.0f);
        pane(middle + vec2(20.0f, -e.y * 0.5f - 6.0f), e + vec2(24.0f, 12.0f));
        text(h->s.atDot, middle + vec2(32.0f, -e.y * 0.5f), 21.0f, h->s.dotWorks ? kWhite : kSoft, Left);
    }

    void dot(vec2 middle, vec4 colour) {
        box(middle - vec2(3.6f), vec2(7.2f), vec4(0, 0, 0, 0.5f), 3.6f);
        box(middle - vec2(2.4f), vec2(4.8f), colour, 2.4f);
    }

    void aim(vec2 middle) {
        const HudState& s = h->s;
        dot(middle, s.onRobot ? kAmber : kWhite);
        const float out = std::max(s.spreadPixels / k, 5.0f);
        const vec4 tick = fade(kWhite, s.blocked ? 0.35f : 0.9f);
        const float length = math::lerp(9.0f, 6.0f, s.aimBlend);
        for (const vec2 d : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)}) outlined(middle + d * out, middle + d * (out + length), tick, 2.0f);
        if (s.blocked) {
            const vec2 at = s.blockedAt / k;
            outlined(at - vec2(8.0f), at + vec2(8.0f), kAmber, 2.5f);
            outlined(at + vec2(-8.0f, 8.0f), at + vec2(8.0f, -8.0f), kAmber, 2.5f);
        }
        if (s.reload < 1.0f || s.swap < 1.0f) { // also where the eyes are, not only in the corner
            const float p = s.reload < 1.0f ? s.reload : s.swap;
            const float r = out + 26.0f;
            arc(middle, r, 0.0f, math::kTau, fade(kWhite, 0.16f), 3.0f);
            if (p > 0.01f) arc(middle, r, 0.0f, math::kTau * p, fade(s.reload < 1.0f ? kCeramicWhite : kWhite, 0.9f), 3.0f);
        }
        for (const Impl::Flash& f : h->marks) {
            const MarkLook m = lookOf(f.mark);
            const float t = f.age / m.life;
            if (t >= 1.0f) continue;
            const float push = m.cross ? 9.0f * t : 2.0f * t; // a kill opens up
            const vec4 colour = fade(m.colour, 1.0f - t * t);
            for (const vec2 d : {vec2(1, 1), vec2(-1, 1), vec2(1, -1), vec2(-1, -1)}) {
                const vec2 u = d * 0.7071f, side = vec2(-u.y, u.x) * (m.thick * 0.5f);
                const vec2 a = middle + u * (m.inner + push), b = middle + u * (m.outer + push);
                if (m.hollow) {
                    stroke(a + side, b + side, colour, 1.4f);
                    stroke(a - side, b - side, colour, 1.4f);
                    stroke(a - side, a + side, colour, 1.4f);
                    stroke(b - side, b + side, colour, 1.4f);
                } else {
                    outlined(a, b, colour, m.thick);
                }
            }
            if (m.diamond)
                for (int i = 0; i < 5; ++i) { // filled, from thin strips
                    const float y = static_cast<float>(i) - 2.0f, w = 5.5f - 2.2f * std::abs(y);
                    stroke(middle + vec2(-w, y * 2.0f), middle + vec2(w, y * 2.0f), colour, 2.1f);
                }
            if (m.cross) arc(middle, m.outer + 12.0f + push, 0.0f, math::kTau, fade(colour, 0.8f), 2.5f);
        }
    }

    // Where a mark for this direction goes, clear of your figure.
    float ringAngle(vec2 middle, float angle) const { return besideFigure(angle, h->s.figureFrom / k - middle, h->s.figureTo / k - middle, size.y); }
    // A piece of the ring around `angle`, `half` units to each side, `out` units outside of it.
    void ring(vec2 middle, float angle, float from, float to, float out, vec4 colour, float thick) {
        const vec2 along = onRing(angle + 0.01f, size.y) - onRing(angle - 0.01f, size.y);
        const float turn = 0.02f / std::max(glm::length(along), 0.01f); // radians for each unit
        const auto at = [&](float units) {
            const vec2 p = onRing(angle + units * turn, size.y);
            return middle + p + glm::normalize(p) * out;
        };
        const int n = std::max(2, static_cast<int>(std::ceil((to - from) * k / 9.0f)));
        for (int i = 0; i < n; ++i) {
            const vec2 p = at(math::lerp(from, to, static_cast<float>(i) / static_cast<float>(n))), q = at(math::lerp(from, to, static_cast<float>(i + 1) / static_cast<float>(n)));
            stroke(p, q, colour, thick); // no overlap: it would show where the colour is faint
        }
    }

    void hurtArcs(vec2 middle) {
        for (const Impl::Hurt& e : h->hurts) {
            const float a = math::saturate((1.4f - e.age) / 0.9f), wide = math::lerp(56.0f, 110.0f, math::saturate(e.damage / 30.0f));
            const float at = ringAngle(middle, e.angle);
            // Red is your health. What the vest took is as pale as the plates of it; of both, the pale one lies outside.
            const bool red = e.vest != kVestAll, pale = e.vest != kVestNone;
            ring(middle, at, -wide - 2.0f, wide + 2.0f, red && pale ? 66.0f : 60.0f, vec4(0, 0, 0, 0.35f * a), red && pale ? 28.0f : 17.0f);
            if (red) ring(middle, at, -wide, wide, 60.0f, fade(kRed, 0.95f * a), 12.0f);
            if (pale) ring(middle, at, -wide, wide, red ? 72.0f : 60.0f, fade(kCeramicWhite, 0.9f * a), 8.0f);
        }
        if (h->hurtFlash > 0.0f) { // edges of the screen
            const vec4 colour = fade(kRed, 0.30f * h->hurtFlash);
            for (int i = 0; i < 6; ++i) {
                const float w = 12.0f * static_cast<float>(i + 1);
                const vec4 part = fade(colour, 0.3f);
                box({0, 0}, {size.x, w}, part);
                box({0, size.y - w}, {size.x, w}, part);
                box({0, 0}, {w, size.y}, part);
                box({size.x - w, 0}, {w, size.y}, part);
            }
        }
    }

    // One mark for each state: three dashes: it searches; a groove that fills: it notices you; a red bar: it hunts
    // you, and with two points it is about to fire. The point says which way.
    void watchers(vec2 middle) {
        const auto danger = [](const HudState::Watcher& w) { return w.mood == Mood::Hostile ? (w.warning ? 3 : 2) : w.mood == Mood::Searching ? 0 : 1; };
        std::vector<const HudState::Watcher*> order;
        for (const HudState::Watcher& w : h->s.watchers)
            if (w.mood != Mood::Working || w.notice > 0.02f) order.push_back(&w);
        std::stable_sort(order.begin(), order.end(), [&](const auto* a, const auto* b) { return danger(*a) > danger(*b); });
        constexpr float kHalf = 46.0f;
        std::vector<vec2> taken;
        for (const HudState::Watcher* o : order) {
            const HudState::Watcher& w = *o;
            const float at = ringAngle(middle, w.angle);
            const vec2 place = onRing(at, size.y);
            // Of several in one direction the worst says it all.
            if (std::any_of(taken.begin(), taken.end(), [&](vec2 t) { return glm::length(t - place) < 2.0f * kHalf + 8.0f; })) continue;
            taken.push_back(place);
            const bool hostile = w.mood == Mood::Hostile, searches = w.mood == Mood::Searching;
            const float pulse = w.warning ? 0.5f + 0.5f * std::sin(h->time * 26.0f) : 0.0f, out = 8.0f * pulse;
            const vec4 colour = hostile ? kRed : kWhite;
            if (searches) {
                for (const float from : {-kHalf, -kHalf + 34.0f, -kHalf + 68.0f}) {
                    ring(middle, at, from - 1.5f, from + 25.5f, out, vec4(0, 0, 0, 0.45f), 10.0f);
                    ring(middle, at, from, from + 24.0f, out, fade(colour, 0.75f), 6.0f);
                }
            } else {
                ring(middle, at, -kHalf - 2.0f, kHalf + 2.0f, out, vec4(0, 0, 0, 0.55f), 12.0f + 4.0f * pulse);
                if (hostile) {
                    ring(middle, at, -kHalf, kHalf, out, colour, 8.0f + 4.0f * pulse);
                } else {
                    const float full = kHalf * math::saturate(w.notice);
                    ring(middle, at, -kHalf, kHalf, out, fade(colour, 0.28f), 7.0f);
                    ring(middle, at, -full, full, out, colour, 7.0f);
                }
            }
            const vec2 d(std::sin(w.angle), -std::cos(w.angle)), side(-d.y, d.x), base = middle + place + glm::normalize(place) * (18.0f + out);
            for (int i = 0; i < (w.warning ? 2 : 1); ++i) {
                // Slim and filled, so that it reads as an arrow whichever way it is turned.
                const vec2 point = base + d * (9.0f + 14.0f * static_cast<float>(i)), tail = point - d * 15.0f;
                const vec4 fill = fade(colour, searches ? 0.75f : 1.0f);
                for (const vec2 from : {tail + side * 7.0f, tail - side * 7.0f}) stroke(from, point + d * 1.5f, vec4(0, 0, 0, 0.5f * fill.a), 6.5f);
                for (const float to : {7.0f, 3.5f, 0.0f, -3.5f, -7.0f}) stroke(tail + side * to, point, fill, 3.4f);
            }
        }
    }

    void labels() {
        for (const HudState::Label& n : h->s.labels) {
            const vec2 at = n.at / k;
            text(n.name, at - vec2(0.0f, 44.0f), 24.0f, kWhite, Middle, true);
            text(n.state, at - vec2(0.0f, 18.0f), 18.0f, n.state == "Display only" ? kCeramicWhite : kSoft, Middle);
            if (n.looked) text(n.more, {size.x * 0.5f, size.y - 150.0f}, 22.0f, kWhite, Middle);
        }
    }

    void body() {
        const HudState& s = h->s;
        const float y = size.y - kMargin;
        const float share = h->healthShown / std::max(s.maxHealth, 1.0f);
        const vec4 colour = share < 0.35f ? kRed : kWhite;
        const bool breath = s.stims >= 0;
        const vec2 bars(breath ? 410.0f : 330.0f, 12.0f), at(kMargin + 16.0f, y - 18.0f);
        const float up = s.maxVest > 0.0f ? 30.0f : 0.0f; // a line more, for the vest
        pane({kMargin, y - 76.0f - up}, {bars.x + 32.0f, 86.0f + up});
        if (up > 0.0f) vest({at.x, y - 98.0f}, bars.x);
        image(sign("health"), {at.x, y - 65.0f}, vec2(28.0f), colour);
        bar(at, bars, share, colour);
        text(number("%.0f", std::ceil(std::max(s.health, 0.0f))), {at.x + 38.0f, y - 69.0f}, 30.0f, colour, Left, true);
        aid({at.x + 108.0f, y - 65.0f}, "bandage", s.bandages, kCloth, s.bandages > 0 && !tended() && s.health < 0.65f * s.maxHealth ? "H" : "");
        if (breath) aid({at.x + 188.0f, y - 65.0f}, "stim", s.stims, kBreath, s.stims > 0 && !tended() && (s.exhausted || s.stamina < 0.35f * s.maxStamina) ? "J" : "");
        if (h->noiseShown > 0.5f) { // how far away you can be heard
            const std::string metres = number("Heard from %.0f m", h->noiseShown);
            text(metres, {at.x + bars.x, y - 62.0f}, 19.0f, h->noiseShown >= 28.0f ? kCeramicWhite : kSoft, Right);
        }
        if (h->staminaShown > 0.01f) {
            const float before = alpha;
            alpha *= h->staminaShown;
            const vec4 tint = s.exhausted ? fade(kRed, 0.75f + 0.25f * std::sin(h->time * 9.0f)) : kBreath;
            bar({at.x, y + 0.5f}, {bars.x, 3.0f}, s.stamina / std::max(s.maxStamina, 1.0f), tint, 1);
            alpha = before;
        }
    }

    bool tended() const { return h->s.bandage < 1.0f || h->s.stim < 1.0f; }

    // One of them, how many are left, and the key once you could do with one.
    void aid(vec2 at, const char* item, int left, vec4 colour, const char* key) {
        const float before = alpha;
        if (left == 0) alpha *= 0.45f;
        if (const TextureRef one = pictureOf(item)) image(one, at - vec2(4.0f, 6.0f), vec2(40.0f));
        else box(at + vec2(0.0f, 5.0f), {30.0f, 20.0f}, colour, 3.0f);
        text(std::to_string(left), at + vec2(38.0f, 1.0f), 24.0f, kWhite, Left, true);
        if (h->s.alive && *key) text(key, at + vec2(60.0f, 4.0f), 19.0f, kCeramicWhite, Left, true);
        alpha = before;
    }

    // The points your vest has left, over the health they stand before. It lights up when it takes a hit.
    void vest(vec2 at, float wide) {
        const HudState& s = h->s;
        const bool gone = s.vest <= 0.0f;
        const vec4 colour = gone ? fade(kRed, 0.55f + 0.45f * h->vestFlash) : glm::mix(kCeramicWhite, kWhite, h->vestFlash);
        image(sign("gear"), at - vec2(0.0f, 1.0f), vec2(26.0f), colour);
        const float high = 8.0f + 5.0f * h->vestFlash;
        bar(at + vec2(38.0f, 12.0f - 0.5f * high), {wide - 38.0f - 46.0f, high}, h->vestShown / s.maxVest, colour, 10);
        text(number("%.0f", std::ceil(s.vest)), at + vec2(wide, -1.0f), 22.0f, colour, Right, true);
    }

    void gun() {
        const HudState& s = h->s;
        if (s.bare && s.swap >= 1.0f) return;
        const vec2 block(286.0f, 112.0f);
        const float right = size.x - kMargin - 16.0f, y = size.y - kMargin;
        const vec2 at(size.x - kMargin - block.x, y + 10.0f - block.y);
        const bool low = s.ammo * 4 <= s.magazine;
        pane(at, block);
        const std::string name = weaponName(s.weapon) + (s.level > 1 ? std::string(" ") + levelName(s.level) : std::string());
        image(pictureOf(weaponItem(s.weapon)), at + vec2(10.0f, 4.0f), {116.0f, 84.0f});
        const std::string all = " / " + std::to_string(s.reserve >= 0 ? s.reserve : s.magazine);
        const float w = measure(all, 24.0f).x;
        text(all, {right, y - 51.0f}, 24.0f, kSoft, Right);
        text(std::to_string(s.ammo), {right - w, y - 69.0f}, 46.0f, s.ammo == 0 ? kRed : low ? kCeramicWhite : kWhite, Right, true);
        text(name, {right, y - 95.0f}, 22.0f, kWhite, Right, true);
        const std::string doing = s.reload < 1.0f ? "Reloading" : s.swap < 1.0f ? "Changing gun" : s.ammo > 0 ? "" : s.reserve == 0 ? "No rounds left" : "Empty: press R to reload";
        if (!doing.empty()) text(doing, {right, y - 128.0f}, 19.0f, s.ammo == 0 && s.reload >= 1.0f ? kRed : kSoft, Right);
        // The magazine, a mark for each round; while the hands are busy, how far they are.
        const vec2 row(at.x + 16.0f, y - 8.0f), long_(block.x - 32.0f, 8.0f);
        if (s.reload < 1.0f || s.swap < 1.0f) bar(row, long_, s.reload < 1.0f ? s.reload : s.swap, s.reload < 1.0f ? kCeramicWhite : kWhite, 1);
        else bar(row, long_, static_cast<float>(s.ammo) / static_cast<float>(std::max(s.magazine, 1)), low ? kCeramicWhite : fade(kWhite, 0.85f), s.magazine <= 48 ? std::max(s.magazine, 1) : 20);
    }

    // A row over the gun: a picture of each, how many are left, and its key.
    void gadgets() {
        const HudState& s = h->s;
        static constexpr const char* kItems[] = {"decoy_bell", "fog_pot", "limpet_charge"}; // by Gadget
        static_assert(std::size(kItems) == kGadgetCount);
        const float wide = 84.0f, before = alpha;
        const vec2 extent(78.0f, 64.0f), first(size.x - kMargin - wide * static_cast<float>(kGadgetCount) + wide - extent.x, size.y - kMargin - 200.0f);
        for (int i = 0; i < kGadgetCount; ++i) {
            const vec2 at = first + vec2(wide * static_cast<float>(i), 0.0f);
            const int left = s.gadgetCounts[static_cast<size_t>(i)];
            const bool chosen = i == s.gadget;
            alpha = before * (left == 0 ? 0.40f : chosen ? 1.0f : 0.85f);
            drawSlice(*l, "slot.png", 28.0f, 0.42f * k, {at * k, extent * k}, vec4(vec3(chosen ? 1.0f : 0.8f), 0.92f * alpha), {0.035f, 0.045f, 0.05f, 0.62f * alpha});
            image(pictureOf(kItems[i]), at + vec2(12.0f, 3.0f), {60.0f, 48.0f});
            text(std::to_string(left), at + extent - vec2(8.0f, 27.0f), 21.0f, kWhite, Right, true);
            text(std::to_string(4 + i), at + vec2(9.0f, 5.0f), 17.0f, chosen ? kCeramicWhite : kSoft, Left, true);
            if (chosen) drawEdge(*l, {at * k, extent * k}, k, fade(s.gadgetAimed ? kCeramicWhite : fade(kWhite, 0.7f), alpha));
        }
        alpha = before;
    }

    // The line gun beside the gadgets: its key, how far it is wound in, and how many lines hang.
    void lineGun() {
        const HudState& s = h->s;
        const float wide = 84.0f, before = alpha;
        const vec2 extent(78.0f, 64.0f), at(size.x - kMargin - wide * static_cast<float>(kGadgetCount) - extent.x, size.y - kMargin - 200.0f);
        alpha = before * (s.lineReady < 1.0f ? 0.55f : 0.85f);
        drawSlice(*l, "slot.png", 28.0f, 0.42f * k, {at * k, extent * k}, vec4(vec3(s.lineAimed ? 1.0f : 0.8f), 0.92f * alpha), {0.035f, 0.045f, 0.05f, 0.62f * alpha});
        image(pictureOf("line_gun"), at + vec2(12.0f, 3.0f), {60.0f, 48.0f});
        text("F", at + vec2(9.0f, 5.0f), 17.0f, s.lineAimed ? kCeramicWhite : kSoft, Left, true);
        if (s.linesUp > 0) text(std::to_string(s.linesUp), at + extent - vec2(8.0f, 27.0f), 21.0f, kWhite, Right, true);
        if (s.lineReady < 1.0f) bar(at + vec2(8.0f, extent.y - 10.0f), {extent.x - 16.0f, 4.0f}, s.lineReady, kCeramicWhite, 1);
        if (s.lineAimed) drawEdge(*l, {at * k, extent * k}, k, fade(kCeramicWhite, alpha));
        alpha = before;
    }

    void handsLine() {
        const vec2 e = measure(h->s.doing, 23.0f);
        const vec2 at((size.x - e.x) * 0.5f, size.y * 0.825f); // under the notices, clear of the ring of those who watch you
        pane(at - vec2(22.0f, 10.0f), e + vec2(44.0f, 20.0f));
        text(h->s.doing, {size.x * 0.5f, at.y}, 23.0f, kWhite, Middle);
    }

    void place() {
        if (h->s.area == Area::Raid) return; // it has its own (RaidHud.h)
        const float t = h->areaTime;
        const float show = std::min(math::saturate(t / 0.3f), math::saturate((7.0f - t) / 1.0f));
        if (show <= 0.0f) return;
        const float before = alpha;
        alpha *= show;
        const std::string name = areaName(h->s.area), hint = areaHint(h->s.area);
        const float width = 560.0f;
        const vec2 a = measure(name, 32.0f, true), b = measure(hint, 21.0f, false, width);
        pane({kMargin, kMargin}, {std::max(a.x, b.x) + 40.0f, a.y + b.y + 36.0f});
        box({kMargin, kMargin + 14.0f}, {4.0f, a.y + b.y + 8.0f}, kCeramicWhite, 2.0f);
        text(name, {kMargin + 20.0f, kMargin + 14.0f}, 32.0f, kWhite, Left, true);
        text(hint, {kMargin + 20.0f, kMargin + 20.0f + a.y}, 21.0f, kSoft, Left, false, width);
        alpha = before;
    }

    void board() {
        const RangeBoard& b = h->s.board;
        const float w = 330.0f, line = 34.0f;
        const vec2 at(size.x - kMargin - w, std::max(kMargin + 110.0f, size.y * 0.5f - 130.0f));
        const std::pair<const char*, std::string> rows[] = {
            {"Damage", b.damage > 0.0f ? number("%.0f", b.damage) : "0"},
            {"Time to kill", b.timeToKill > 0.0f ? number("%.2f s", b.timeToKill) : "none yet"},
            {"Hit rate", b.shots > 0 ? number("%.0f%%", 100.0 * std::min(b.hits, b.shots) / b.shots) + " of " + std::to_string(b.shots) : "no shots yet"},
            {"Distance", b.distance > 0.0f ? number("%.1f m", b.distance) : "0 m"},
            {"Last part", b.part.empty() ? "none yet" : b.part},
        };
        pane(at, {w, 62.0f + line * static_cast<float>(std::size(rows))});
        image(sign("firing"), at + vec2(18.0f, 14.0f), vec2(30.0f), kCeramicWhite);
        text("Firing lane", at + vec2(58.0f, 14.0f), 24.0f, kCeramicWhite, Left, true);
        float y = at.y + 52.0f;
        for (const auto& [name, value] : rows) {
            text(name, {at.x + 20.0f, y}, 21.0f, kSoft);
            text(value, {at.x + w - 20.0f, y}, 21.0f, kWhite, Right, true);
            y += line;
        }
    }

    void corner() {
        const HudState& s = h->s;
        float y = kMargin + (s.area == Area::Raid ? 330.0f : 0.0f); // under the ways out
        if (s.showFps) y += text(number("%.0f fps", s.fps) + number("   %.1f ms", s.frameMs), {size.x - kMargin, y}, 19.0f, kSoft, Right) + 4.0f;
        if (!s.line.empty()) text(s.line, {size.x - kMargin, y}, 19.0f, kSoft, Right);
    }

    void noticeLine() {
        const float show = std::min(math::saturate(h->noticeTime / 0.15f), math::saturate((3.5f - h->noticeTime) / 0.6f));
        if (show <= 0.0f || h->notice.empty()) return;
        const float before = alpha;
        alpha *= show;
        const vec2 e = measure(h->notice, 23.0f, false, 760.0f);
        const vec2 at((size.x - e.x) * 0.5f, size.y * 0.76f);
        pane(at - vec2(22.0f, 10.0f), e + vec2(44.0f, 20.0f));
        text(h->notice, {size.x * 0.5f, at.y}, 23.0f, kWhite, Middle, false, 760.0f);
        alpha = before;
    }

    void down(vec2 middle) {
        const float t = math::saturate(h->downTime / 0.5f);
        const float before = alpha;
        alpha *= t;
        box({0, 0}, size, vec4(0.03f, 0.03f, 0.035f, 0.66f));
        text("You went down", {middle.x, middle.y - 70.0f}, 64.0f, kWhite, Middle, true);
        text("Back to the start of this area in a moment.", {middle.x, middle.y + 20.0f}, 26.0f, kSoft, Middle);
        alpha = before;
    }
};

void applyUiLook(UiContext& ui, const std::filesystem::path& fonts) {
    ui.setReferenceResolution({1920.0f, 1080.0f}, 0.5f);
    UiTheme theme = ui.theme();
    theme.font = Font::load((fonts / "Barlow-Medium.ttf").generic_string());
    theme.bold = Font::load((fonts / "Barlow-SemiBold.ttf").generic_string());
    theme.accent = theme.focusRing = color::hex(0xece9e2, 1.0f); // cream; amber is for weak points
    ui.setTheme(theme);
}

void Hud::build(Scene& scene) {
    m = std::make_shared<Impl>();
    m->canvas = &scene.ui().root().add<Impl::Canvas>(*m);
}

void Hud::mark(Mark k) {
    if (!m || k == Mark::None) return;
    // A shotgun gives several at once: one of each kind is enough.
    std::erase_if(m->marks, [k](const Impl::Flash& f) { return f.mark == k; });
    m->marks.push_back({k});
}

void Hud::hurt(float angle, float damage, VestTook vest) {
    if (!m) return;
    m->hurts.push_back({.angle = angle, .damage = damage, .vest = vest});
    if (m->hurts.size() > 8) m->hurts.erase(m->hurts.begin());
    if (vest != kVestNone) m->vestFlash = 1.0f;
    if (vest != kVestAll) m->hurtFlash = std::min(m->hurtFlash + 0.25f + damage / 40.0f, 1.0f); // the edges of the screen are for health
}

void Hud::update(const HudState& s, float dt) {
    if (!m) return;
    if (!m->started || s.area != m->s.area) m->areaTime = 0.0f;
    if (!m->started) m->healthShown = s.health;
    if (!m->started || s.maxVest != m->s.maxVest) m->vestShown = s.vest; // another one
    m->areaTime += dt;
    m->time += dt;
    m->noticeTime += dt;
    if (!s.notice.empty() && s.notice != m->lastNotice) {
        m->notice = s.notice;
        m->noticeTime = 0.0f;
    }
    m->lastNotice = s.notice;
    if (s.alive && m->started && !m->s.alive) { // back on your feet
        m->hurts.clear();
        m->hurtFlash = m->vestFlash = 0.0f;
        m->areaTime = 0.0f;
    }
    m->downTime = s.alive ? 0.0f : m->downTime + dt;
    m->healthShown = math::damp(m->healthShown, s.health, 14.0f, dt);
    m->vestShown = math::damp(m->vestShown, s.vest, 14.0f, dt);
    m->noiseShown = s.noise > m->noiseShown ? s.noise : math::damp(m->noiseShown, s.noise, 6.0f, dt);
    m->staminaShown = math::saturate(m->staminaShown + (s.stamina < s.maxStamina - 0.5f ? 8.0f : -2.5f) * dt);
    m->hurtFlash = std::max(m->hurtFlash - 2.2f * dt, 0.0f);
    m->vestFlash = std::max(m->vestFlash - 2.2f * dt, 0.0f);
    for (auto& f : m->marks) f.age += dt;
    for (auto& e : m->hurts) e.age += dt;
    std::erase_if(m->marks, [](const Impl::Flash& f) { return f.age >= lookOf(f.mark).life; });
    std::erase_if(m->hurts, [](const Impl::Hurt& e) { return e.age >= 1.4f; });
    m->s = s;
    m->started = true;
}

void Hud::setVisible(bool visible) {
    if (m && m->canvas) m->canvas->setVisible(visible);
}

} // namespace wl
