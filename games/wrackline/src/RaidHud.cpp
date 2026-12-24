#include "RaidHud.h"
#include "Fittings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {

const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kAmber = color::hex(0xffb454, 1.0f), kRed = color::hex(0xff6a5a, 1.0f), kGreen = color::hex(0x8fd6a0, 1.0f);
constexpr float kMargin = 36.0f; // units from the edge of the screen
constexpr float kGoalWide = 412.0f;
constexpr float kSmall = 21.0f, kLine = 28.0f; // the smallest text and its line height
constexpr float kSays = 5.5f, kSaysLeast = 2.6f; // seconds a line stays; and when others wait
constexpr size_t kMostLines = 4;

vec4 fade(vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }
std::string metres(float d) { return std::to_string(static_cast<int>(std::lround(d))) + " m"; }
std::string shareText(float share) { return std::to_string(static_cast<int>(std::lround(share * 100.0f))) + "%"; }

} // namespace

std::vector<size_t> nearestExits(const std::vector<RaidHudState::Exit>& exits, const std::vector<size_t>& before) {
    constexpr size_t kShown = 2;
    constexpr float kClearly = 8.0f; // metres
    std::vector<size_t> found;
    for (size_t i = 0; i < exits.size(); ++i)
        if (exits[i].now || exits[i].open) found.push_back(i);
    const auto far = [&](size_t i) { return exits[i].distance - (std::find(before.begin(), before.end(), i) != before.end() ? kClearly : 0.0f); };
    std::stable_sort(found.begin(), found.end(), [&](size_t a, size_t b) { return exits[a].now != exits[b].now ? exits[a].now : far(a) < far(b); });
    if (found.size() > kShown) found.resize(kShown);
    // Two that were shown keep their rows until one is clearly nearer.
    if (found.size() == 2 && before.size() == 2 && found[0] == before[1] && found[1] == before[0] && exits[found[0]].now == exits[found[1]].now &&
        exits[found[1]].distance - exits[found[0]].distance < kClearly)
        std::swap(found[0], found[1]);
    if (found.empty()) {
        size_t next = exits.size();
        for (size_t i = 0; i < exits.size(); ++i)
            if (exits[i].opens > 0.0 && exits[i].opens < kNever && (next == exits.size() || exits[i].opens < exits[next].opens)) next = i;
        if (next < exits.size()) found.push_back(next);
    }
    return found;
}

void RaidSays::say(const std::string& line, const std::string& subject, bool now) {
    if (line.empty()) return;
    const auto same = [&](const Line& l) { return l.text == line || (!subject.empty() && l.subject == subject); };
    const bool shows = !m_lines.empty() && same(m_lines.front());
    std::erase_if(m_lines, same);
    m_lines.insert(shows || now ? m_lines.begin() : m_lines.end(), {line, subject});
    if (m_lines.size() > kMostLines) m_lines.erase(m_lines.begin() + 1); // the oldest that waits
}

float RaidSays::stays() const { return m_lines.size() > 1 ? kSaysLeast : kSays; }

void RaidSays::update(float dt) {
    if (m_lines.empty()) return;
    m_lines.front().age += dt;
    if (m_lines.front().age >= stays()) m_lines.erase(m_lines.begin());
}

const std::string& RaidSays::line() const {
    static const std::string kNone;
    return m_lines.empty() ? kNone : m_lines.front().text;
}

float RaidSays::shown() const {
    if (m_lines.empty()) return 0.0f;
    const float age = m_lines.front().age;
    return std::min(math::saturate(age / 0.15f), math::saturate((stays() - age) / 0.5f));
}

struct RaidHud::Impl {
    struct Canvas;
    RaidHudState s;
    Canvas* canvas = nullptr;
    RaidSays says;
    std::vector<size_t> near; // the ways out that show
    std::string hint;          // the one on the screen: it goes before the next comes
    float hinted = 0.0f;       // its opacity
    bool started = false, tests = true;
};

// One node over the whole screen that draws everything itself. All helpers take UI units.
struct RaidHud::Impl::Canvas : UiNode {
    explicit Canvas(Impl& owner) : h(&owner) {
        layout.absolute = true;
        setSize(percent(100), percent(100));
    }
    const char* typeName() const override { return "wrackline_raid_hud"; }

    Impl* h;
    UiContext* c = nullptr;
    UiDrawList* l = nullptr;
    float k = 1.0f, alpha = 1.0f; // pixels per unit, opacity
    vec2 size{0.0f};              // of the screen, units

    enum Side { Left, Middle, Right };
    TextFormat format(float points, bool bold, Side side = Left) {
        TextFormat f;
        f.font = bold ? c->boldFont() : c->font();
        f.bold = c->boldFont();
        f.size = points;
        f.rich = false;
        f.align = side == Middle ? TextAlign::Center : side == Right ? TextAlign::Right : TextAlign::Left;
        return f;
    }
    vec2 measure(const std::string& t, float points, bool bold = false, float width = 0.0f) { return layoutText(t, format(points, bold), width).size; }
    void text(const std::string& t, vec2 at, float points, vec4 colour, Side side = Left, bool bold = false, float width = 0.0f) {
        TextFormat f = format(points, bold, side);
        f.color = vec4(0.0f, 0.0f, 0.0f, 0.55f);
        const TextLayout shadow = layoutText(t, f, width);
        f.color = colour;
        const vec2 p = {at.x - (side == Middle ? 0.5f : side == Right ? 1.0f : 0.0f) * shadow.size.x, at.y};
        l->text(shadow, glm::round((p + vec2(1.0f, 1.5f)) * k), alpha, static_cast<size_t>(-1), k);
        l->text(layoutText(t, f, width), glm::round(p * k), alpha, static_cast<size_t>(-1), k);
    }
    void box(vec2 at, vec2 extent, vec4 colour, float radius = 0.0f) { l->rect(at * k, extent * k, fade(colour, alpha), radius * k); }
    void pane(vec2 at, vec2 extent) { drawPane(*l, {at * k, extent * k}, k, alpha); }
    void image(const TextureRef& t, vec2 at, vec2 extent, vec4 tint = vec4(1.0f)) { drawPicture(*l, t, {at * k, extent * k}, tint, alpha); }
    void stroke(vec2 a, vec2 b, vec4 colour, float thick) { l->line(a * k, b * k, fade(colour, alpha), std::max(thick * k, 1.4f)); }
    // Part of a circle, angles in radians clockwise from straight up.
    void arc(vec2 centre, float radius, float from, float to, vec4 colour, float thick) {
        const int n = std::max(2, static_cast<int>(std::ceil(std::abs(to - from) * radius * k / 7.0f)));
        const auto at = [&](int i) {
            const float a = math::lerp(from, to, static_cast<float>(i) / static_cast<float>(n));
            return centre + vec2(std::sin(a), -std::cos(a)) * radius;
        };
        for (int i = 0; i < n; ++i) stroke(at(i), at(i + 1), colour, thick);
    }

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        if (!h->started) return;
        c = &ctx;
        l = &list;
        k = std::max(ctx.scale(), 1e-3f);
        alpha = paint.opacity;
        size = paint.rect.size / k;
        if (!h->s.ending.empty()) {
            box({0, 0}, size, vec4(0.03f, 0.03f, 0.035f, 0.35f));
            text(h->s.ending, {size.x * 0.5f, size.y * 0.5f - 60.0f}, 64.0f, kWhite, Middle, true);
            return;
        }
        float left = place() + 12.0f;
        if (!h->s.goal.empty()) left += goal(left) + 12.0f;
        if (h->s.lostPack) lostPack(left), left += 92.0f;
        for (const RaidHudState::News& n : h->s.news) news(n, left), left += 92.0f;
        if (h->s.mark && !h->s.packOpen) mark(left);
        clock();
        if (!h->s.packOpen) exits();
        middle();
        hint();
    }

    // What a hint says, with its keys drawn as keys: over the place where the use key says what it does.
    void hint() {
        if (h->hint.empty() || h->hinted <= 0.0f) return;
        constexpr float kPoints = 25.0f, kRow = 40.0f, kMost = 780.0f, kSpace = 7.0f;
        struct Word {
            std::string text;
            bool key = false, joins = false; // joins: no space before it
            float wide = 0.0f;
        };
        std::vector<std::vector<Word>> rows(1);
        std::vector<float> wide(1, 0.0f);
        const std::string& t = h->hint;
        for (size_t at = 0; at < t.size();) {
            if (t[at] == ' ') {
                ++at;
                continue;
            }
            Word w;
            w.key = t[at] == '[';
            w.joins = at > 0 && t[at - 1] == ']';
            const size_t end = w.key ? std::min(t.find(']', at), t.size()) : std::min(t.find_first_of(" [", at), t.size());
            w.text = t.substr(at + (w.key ? 1 : 0), end - at - (w.key ? 1 : 0));
            at = end + (w.key ? 1 : 0);
            w.wide = w.key ? std::max(measure(w.text, 21.0f, true).x + 16.0f, 30.0f) : measure(w.text, kPoints).x;
            const float space = rows.back().empty() || w.joins ? 0.0f : kSpace;
            if (!rows.back().empty() && !w.joins && wide.back() + space + w.wide > kMost) rows.emplace_back(), wide.push_back(0.0f);
            wide.back() += (rows.back().empty() ? 0.0f : space) + w.wide;
            rows.back().push_back(std::move(w));
        }
        const float before = alpha, w = *std::max_element(wide.begin(), wide.end()) + 48.0f, high = kRow * static_cast<float>(rows.size()) + 14.0f;
        const float x = 0.5f * size.x, y = h->s.packOpen ? size.y - kMargin - high : size.y * 0.76f - 16.0f - high;
        alpha = before * h->hinted;
        pane({x - 0.5f * w, y}, {w, high});
        box({x - 0.5f * w, y + 8.0f}, {4.0f, high - 16.0f}, kCream, 2.0f);
        for (size_t r = 0; r < rows.size(); ++r) {
            float from = x - 0.5f * wide[r];
            const float middle = y + 7.0f + kRow * (static_cast<float>(r) + 0.5f);
            for (size_t i = 0; i < rows[r].size(); ++i) {
                const Word& one = rows[r][i];
                if (i > 0 && !one.joins) from += kSpace;
                if (one.key) key(one.text, {from, middle - 15.0f});
                else text(one.text, {from, middle - 0.5f * measure(one.text, kPoints).y}, kPoints, kWhite);
                from += one.wide;
            }
        }
        alpha = before;
    }

    void clock() {
        const RaidHudState& s = h->s;
        const std::string under = s.all ? s.phase + ", " + s.clock : s.phase;
        const vec2 a = measure(s.left, 46.0f, true), b = measure(under, kSmall);
        const float w = std::max({a.x, b.x, 250.0f}) + 30.0f, x = size.x * 0.5f;
        pane({x - 0.5f * w, kMargin}, {w, 112.0f});
        text(s.left, {x, kMargin + 6.0f}, 46.0f, kWhite, Middle, true);
        text(under, {x, kMargin + 62.0f}, kSmall, s.hurry ? kWhite : kSoft, Middle);
        // The time that is left, by minutes as good as.
        drawGauge(*l, {vec2(x - 0.5f * w + 18.0f, kMargin + 95.0f) * k, vec2(w - 36.0f, 6.0f) * k}, s.leftShare, 25, k, s.hurry ? kWhite : kSoft, alpha);
    }

    // A tide staff: the sea, and you on your ground beside it.
    void staff(vec2 at, float high) {
        constexpr float kLow = -9.0f, kHigh = 7.0f; // m: the deepest channel and the highest wall
        const RaidHudState& s = h->s;
        const float wide = 22.0f;
        const auto y = [&](float m) { return at.y + high * (1.0f - math::saturate((m - kLow) / (kHigh - kLow))); };
        const vec4 sea = color::hex(0x6f9fa3, 1.0f);
        box(at, {wide, high}, vec4(0.0f, 0.0f, 0.0f, 0.45f));
        const float top = y(s.waterAt);
        box({at.x, top}, {wide, at.y + high - top}, fade(sea, 0.62f));
        box({at.x, top - 1.0f}, {wide, 2.5f}, kWhite);
        for (int m = static_cast<int>(kLow); m <= static_cast<int>(kHigh); ++m) box({at.x, y(static_cast<float>(m))}, {m % 5 == 0 ? 12.0f : 6.0f, 1.2f}, fade(kWhite, 0.55f));
        const float you = y(s.groundAt);
        for (int i = 0; i < 7; ++i) box({at.x + wide + 3.0f + static_cast<float>(i), you - static_cast<float>(i)}, {1.4f, 2.0f * static_cast<float>(i) + 1.0f}, kPlayer);
    }

    float place() {
        const RaidHudState& s = h->s;
        const float in = 66.0f;
        const float w = std::max({measure(s.place, 26.0f, true).x, s.all ? measure(s.water, kSmall).x : 0.0f, measure(s.floods, kSmall).x, 236.0f}) + in + 20.0f;
        const float high = 24.0f + 36.0f + (s.all ? 2.0f : 1.0f) * kLine;
        pane({kMargin, kMargin}, {w, high});
        staff({kMargin + 16.0f, kMargin + 13.0f}, high - 26.0f);
        text(s.place, {kMargin + in, kMargin + 12.0f}, 26.0f, kWhite, Left, true);
        text(s.floods, {kMargin + in, kMargin + 48.0f}, kSmall, s.floodsSoon ? kWhite : kSoft);
        if (s.all) text(s.water, {kMargin + in, kMargin + 48.0f + kLine}, kSmall, kSoft);
        return kMargin + high;
    }

    // What to do now, in one of the first raids. Gives how high it is.
    float goal(float y) {
        const RaidHudState& s = h->s;
        constexpr float kIn = 20.0f, kWide = kGoalWide - 2.0f * kIn;
        const vec2 line = measure(s.goal, 23.0f, true, kWide);
        float wide = kWide; // as narrow as it goes in as many rows, so that no word is left alone in the last
        while (wide > 0.5f * kWide && measure(s.goal, 23.0f, true, wide - 6.0f).y <= line.y + 0.5f) wide -= 6.0f;
        const std::string far = s.mark ? metres(s.markDistance) : std::string();
        const float high = line.y + 54.0f;
        pane({kMargin, y}, {kGoalWide, high});
        diamond({kMargin + kIn + 7.0f, y + 25.0f}, 7.0f);
        text(s.goalOf, {kMargin + kIn + 24.0f, y + 11.0f}, kSmall, kSoft);
        text(far, {kMargin + kIn + kWide, y + 11.0f}, kSmall, kSoft, Right);
        text(s.goal, {kMargin + kIn, y + 40.0f}, 23.0f, kWhite, Left, true, wide);
        return high;
    }

    void diamond(vec2 at, float r) {
        const auto fill = [&](float size, vec4 colour) { // from strips
            const int n = std::max(3, static_cast<int>(std::ceil(2.0f * size * k)));
            for (int i = 0; i < n; ++i) {
                const float y = size * (2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n) - 1.0f), w = size - std::abs(y);
                box({at.x - w, at.y + y - size / static_cast<float>(n)}, {2.0f * w, 2.0f * size / static_cast<float>(n)}, colour);
            }
        };
        fill(r + 3.5f, vec4(0.0f, 0.0f, 0.0f, 0.75f));
        fill(r, kCream);
    }

    // The same sign over the place itself, or at the edge of the screen on the side where it is.
    void mark(float panes) { // where the panes on the left end
        const RaidHudState& s = h->s;
        const float side = 60.0f, top = 250.0f, foot = 250.0f; // clear of the panes above and of what you carry below
        vec2 at = s.markAt * size;
        const bool out = !s.markAhead || at.x < side || at.x > size.x - side;
        if (out) at = {(s.markAhead ? at.x : s.markAt.x * size.x) < 0.5f * size.x ? side : size.x - side, 0.5f * size.y};
        at.y = math::clamp(at.y, at.x < kMargin + kGoalWide + 50.0f ? std::max(top, panes + 14.0f) : top, size.y - foot);
        const vec2 off = at - 0.5f * size;
        if (std::abs(off.x) < 40.0f && off.y > -64.0f && off.y < 40.0f) at.y = 0.5f * size.y - 64.0f; // over what you aim at, never on it
        diamond(at, 10.5f);
        if (out) { // which way
            const float way = at.x < 0.5f * size.x ? -1.0f : 1.0f;
            stroke(at + vec2(way * 18.0f, -9.0f), at + vec2(way * 27.0f, 0.0f), kCream, 3.0f);
            stroke(at + vec2(way * 18.0f, 9.0f), at + vec2(way * 27.0f, 0.0f), kCream, 3.0f);
        }
        if (s.markDistance > 6.0f) { // on a plate: there is pale concrete and sky behind it
            const std::string far = metres(s.markDistance);
            const vec2 e = measure(far, kSmall, true);
            box({at.x - 0.5f * e.x - 8.0f, at.y + 18.0f}, {e.x + 16.0f, e.y + 2.0f}, vec4(0.03f, 0.04f, 0.045f, 0.72f), 5.0f);
            text(far, {at.x, at.y + 19.0f}, kSmall, kWhite, Middle, true);
        }
    }

    // An arrow that points at something: up is straight ahead.
    void arrow(vec2 at, float angle, vec4 colour, float thick = 5.0f) {
        const vec2 d(std::sin(angle), -std::cos(angle)), side(-d.y, d.x);
        stroke(at - d * 20.0f, at + d * 18.0f, colour, thick);
        stroke(at + d * 22.0f, at + d * 5.0f + side * 13.0f, colour, thick);
        stroke(at + d * 22.0f, at + d * 5.0f - side * 13.0f, colour, thick);
    }

    // One that has been told: a clock's hand while it is awaited, an arrow to it when it is somewhere.
    void news(const RaidHudState::News& n, float y) {
        const std::string far = n.distance >= 0.0f ? metres(n.distance) : "";
        const float in = 80.0f, right = std::max(measure(n.when, 23.0f, true).x, 74.0f);
        const float w = std::max({in + measure(n.head, 23.0f, true).x + 24.0f + right + 18.0f, in + measure(n.line, kSmall).x + (far.empty() ? 0.0f : 24.0f + measure(far, kSmall).x) + 18.0f, 340.0f});
        const vec4 light = n.danger ? kAmber : n.on ? kPlayer : kWhite;
        pane({kMargin, y}, {w, 80.0f});
        box({kMargin, y + 10.0f}, {4.0f, 60.0f}, light);
        const vec2 at(kMargin + 42.0f, y + 40.0f);
        if (n.distance >= 0.0f) arrow(at, n.angle, light);
        else {
            arc(at, 17.0f, 0.0f, math::kTau, light, 3.5f);
            stroke(at, at + vec2(0.0f, -11.0f), light, 3.5f);
            stroke(at, at + vec2(8.0f, 4.0f), light, 3.5f);
        }
        text(n.head, {kMargin + in, y + 12.0f}, 23.0f, kWhite, Left, true);
        text(n.when, {kMargin + w - 18.0f, y + 12.0f}, 23.0f, light, Right, true);
        text(n.line, {kMargin + in, y + 43.0f}, kSmall, kSoft);
        if (!far.empty()) text(far, {kMargin + w - 18.0f, y + 43.0f}, kSmall, kSoft, Right);
    }

    void lostPack(float y) {
        const RaidHudState& s = h->s;
        pane({kMargin, y}, {340.0f, 80.0f});
        arrow({kMargin + 42.0f, y + 40.0f}, s.packAngle, kWhite);
        text("Your lost pack, " + metres(s.packDistance), {kMargin + 80.0f, y + 12.0f}, 23.0f, kWhite, Left, true);
        text("Under the orange beam", {kMargin + 80.0f, y + 43.0f}, kSmall, kSoft);
    }

    // A key as it is on the keyboard, 32 high and as wide as its letters need.
    float key(const std::string& name, vec2 at) {
        const vec2 letter = measure(name, 21.0f, true);
        const float w = std::max(letter.x + 16.0f, 30.0f);
        drawSlice(*l, "chip.png", 16.0f, 0.5f * k, {at * k, vec2(w, 30.0f) * k}, vec4(1.0f, 1.0f, 1.0f, alpha), fade(kCeramic, alpha));
        TextFormat f = format(21.0f, true);
        f.color = kInk;
        l->text(layoutText(name, f, 0.0f), glm::round(vec2(at.x + 0.5f * (w - letter.x), at.y + 15.0f - 0.5f * letter.y) * k), alpha, static_cast<size_t>(-1), k);
        return w;
    }

    void exits() {
        const RaidHudState& s = h->s;
        std::vector<size_t> rows = h->near;
        if (s.all) {
            rows.resize(s.exits.size());
            for (size_t i = 0; i < rows.size(); ++i) rows[i] = i;
        }
        float name = 0.0f, status = 190.0f; // so the box keeps its width while numbers run
        for (const size_t i : rows) {
            name = std::max(name, measure(s.exits[i].name, kSmall).x);
            status = std::max(status, measure(s.exits[i].status, kSmall).x);
        }
        const float in = 44.0f, w = std::max(in + name + 24.0f + status + 24.0f + 64.0f + 20.0f, 440.0f), x = size.x - kMargin - w;
        pane({x, kMargin}, {w, 58.0f + kLine * static_cast<float>(rows.size())});
        image(sign("out"), {x + 15.0f, kMargin + 12.0f}, vec2(28.0f), kPlayer);
        text(s.all ? "Ways out" : "Nearest ways out", {x + 52.0f, kMargin + 12.0f}, 23.0f, kPlayer, Left, true);
        if (!s.all && s.exits.size() > rows.size()) {
            const std::string more = "all " + std::to_string(s.exits.size());
            const float wide = measure(more, kSmall).x, letters = std::max(measure(s.allKey, 21.0f, true).x + 16.0f, 30.0f);
            text(more, {x + w - 20.0f, kMargin + 13.0f}, kSmall, kSoft, Right);
            key(s.allKey, {x + w - 28.0f - wide - letters, kMargin + 11.0f});
        }
        float y = kMargin + 48.0f;
        for (const size_t i : rows) {
            const RaidHudState::Exit& e = s.exits[i];
            const vec4 light = e.now ? kPlayer : e.open ? kGreen : kSoft; // its sign, lit when it can be used
            constexpr const char* kSigns[] = {"exit_gate", "exit_skip", "exit_boat", "exit_hatch"}; // as ExitKind
            image(sign(kSigns[static_cast<size_t>(e.kind)]), {x + 14.0f, y + 1.0f}, vec2(24.0f), fade(light, e.now || e.open ? 1.0f : 0.5f));
            text(e.name, {x + in, y}, kSmall, e.open || e.now ? kWhite : kSoft);
            text(e.status, {x + in + 24.0f + name, y}, kSmall, e.now ? kPlayer : e.open ? kGreen : kSoft);
            text(metres(e.distance), {x + w - 20.0f, y}, kSmall, e.open || e.now ? kWhite : kSoft, Right);
            y += kLine;
        }
    }

    void middle() {
        const RaidHudState& s = h->s;
        const float x = size.x * 0.5f, before = alpha;
        if (const std::string& line = h->says.line(); !line.empty()) {
            alpha = before * h->says.shown();
            const float y = kMargin + 120.0f;
            const vec2 e = measure(line, 23.0f);
            pane({x - 0.5f * e.x - 18.0f, y}, {e.x + 36.0f, 38.0f});
            text(line, {x, y + 5.0f}, 23.0f, kWhite, Middle);
        }
        alpha = before;
        if (!s.error.empty()) {
            const vec2 e = measure(s.error, 23.0f, false, 860.0f);
            const float top = size.y * 0.70f - e.y;
            pane({x - 0.5f * e.x - 22.0f, top - 10.0f}, e + vec2(44.0f, 20.0f));
            text(s.error, {x, top}, 23.0f, kRed, Middle, false, 860.0f);
        }
        if (!s.prompt.empty()) {
            const float key = s.canUse ? 46.0f : 0.0f;
            const vec2 e = measure(s.prompt, 27.0f, true);
            const float w = e.x + key, top = size.y * 0.76f, from = x - 0.5f * w;
            pane({from - 20.0f, top}, {w + 40.0f, 54.0f});
            if (s.canUse) {
                drawSlice(*l, "chip.png", 16.0f, 0.5f * k, {vec2(from, top + 11.0f) * k, vec2(32.0f) * k}, vec4(1.0f, 1.0f, 1.0f, alpha), fade(kCeramic, alpha));
                const vec2 letter = measure("E", 23.0f, true);
                TextFormat f = format(23.0f, true);
                f.color = kInk;
                l->text(layoutText("E", f, 0.0f), glm::round(vec2(from + 16.0f - 0.5f * letter.x, top + 27.0f - 0.5f * letter.y) * k), alpha, static_cast<size_t>(-1), k);
            }
            text(s.prompt, {from + key, top + 27.0f - 0.5f * e.y}, 27.0f, s.canUse ? kWhite : kSoft, Left, true);
        }
        if (s.packOpen || !h->tests) return;
        const std::string keys = "Only for trying things out:  T  one minute ahead,  K  hurts you by 50";
        const float w = measure(keys, kSmall).x + 36.0f;
        pane({x - 0.5f * w, size.y - kMargin - 28.0f}, {w, 34.0f});
        text(keys, {x, size.y - kMargin - 24.0f}, kSmall, kSoft, Middle);
    }
};

void RaidHud::build(Scene& scene, bool tests) {
    m = std::make_shared<Impl>();
    m->tests = tests;
    m->canvas = &scene.ui().root().add<Impl::Canvas>(*m);
}

void RaidHud::say(const std::string& line, const std::string& subject, bool now) {
    if (m) m->says.say(line, subject, now);
}

void RaidHud::clear() {
    m->says.clear();
    m->near.clear();
    m->hint.clear();
    m->started = false;
}

void RaidHud::update(const RaidHudState& s, float dt) {
    if (!m) return;
    m->says.update(dt);
    m->near = nearestExits(s.exits, m->near);
    const bool same = m->hint == s.hint;
    if (!same && m->hinted <= 0.0f) m->hint = s.hint;
    m->hinted = math::saturate(m->hinted + (m->hint == s.hint && !s.hint.empty() ? dt / 0.2f : -dt / 0.25f));
    m->s = s;
    m->started = true;
}

size_t RaidHud::waysShown() const { return !m ? 0 : m->s.all ? m->s.exits.size() : m->near.size(); }

void RaidHud::setVisible(bool visible) {
    if (m && m->canvas) m->canvas->setVisible(visible);
}

// --- Pages ------------------------------------------------------------------------------------

// What a setting changes, from its numbers.
std::string difficultyText(const DifficultyRules& d) {
    char line[128];
    const char* notice = d.noticeTime == 1.0f ? "Machines notice you as usual." : d.noticeTime > 1.0f ? "Machines notice you later." : "Machines notice you sooner.";
    std::snprintf(line, sizeof(line), "%g minutes. %s damage. %s\n", static_cast<double>(d.minutes), d.damageTaken == 1.0f ? "Normal" : shareText(d.damageTaken).c_str(), notice);
    switch (d.whenDown) {
    case WhenDown::KeepAllButLoot: return std::string(line) + "Go down and you lose only what you found.";
    case WhenDown::OneRaidToFetch: return std::string(line) + "Go down and your pack waits on the wrack line for one raid.";
    default: return std::string(line) + "Go down and your pack is gone for good.";
    }
}

namespace {

// A big line and, if there is one, a small one under it. The one thing to do is ceramic; `marked` is the choice made.
SignButton& button(UiNode& parent, const std::string& text, const std::string& hint, const std::string& icon = {}, bool strong = false, bool marked = false) {
    SignButton& b = parent.add<SignButton>();
    if (strong) ceramicLook(b.style);
    else buttonLook(b.style);
    if (marked) markedLook(b.style);
    b.focusRing = false;
    b.style.fontSize = 28.0f;
    b.setSign(icon);
    b.setPadding(UiEdges(b.icon ? 62.0f : 18.0f, 10.0f, 18.0f, 10.0f)).setGap(2.0f);
    label(b, text, 24.0f, strong ? kInk : kWhite, true);
    if (!hint.empty()) label(b, hint, 20.0f, strong ? kInkSoft : kSoft).setWidth(fill());
    return b;
}
UiNode& heading(UiNode& parent, const std::string& icon, const std::string& text) { return section(parent, icon, text, 22.0f); }

// The pictures of what is in a list, small, as many as fit in a line.
void pictures(UiNode& parent, const std::vector<PackCarried::Line>& lines, size_t most) {
    if (lines.empty() || !pictureOf(lines.front().item)) return;
    UiNode& row = parent.add<UiNode>();
    row.row().setGap(6.0f).setMargin(UiEdges(0.0f, 6.0f, 0.0f, 0.0f));
    for (size_t i = 0; i < lines.size() && i < most; ++i) {
        UiNode& tray = row.add<UiNode>();
        wellLook(tray);
        tray.setPadding(3.0f);
        picture(tray, pictureOf(lines[i].item), vec2(58.0f));
    }
}

std::string joined(const std::vector<PackCarried::Line>& lines) {
    std::string all;
    for (const PackCarried::Line& l : lines) all += (all.empty() ? "" : ", ") + l.text;
    return all;
}

constexpr float kWhat = 146.0f; // the first column of the lists on the right

// All of them, or only those that are named.
void controls(UiNode& parent, bool tests, const std::vector<std::string>& only = {}) {
    heading(parent, "controls", only.empty() ? "Controls" : "Keys to know").setMargin(UiEdges(0.0f, only.empty() ? 0.0f : 10.0f, 0.0f, 0.0f));
    struct Control {
        const char *what, *keys, *pad;
    };
    static constexpr Control kControls[] = {
        {"Move, look", "W A S D, mouse", "Sticks"}, {"Sprint", "Left Shift", "L3"},   {"Jump, climb", "Space", "A"},    {"Crouch, slide", "Left Ctrl or C", "B"},
        {"Roll", "Left Alt", "RB"},                 {"Aim, fire", "Right, left mouse", "LT, RT"}, {"Reload", "R", "X"},
        {"Change gun", "1 2 3 or wheel", "Y"},      {"Gun parts", "G", "View, then X on a gun"},   {"Bandage", "H", "D-pad down"},     {"Stim", "J", "Hold D-pad down"},
        {"Throw or place", "Hold 4 5 6, let go", "Hold D-pad right"}, {"Line gun", "Hold F, let go", "Hold R3"},
        {"Open, search", "E", "X"},         {"Pick up, use", "E", "Hold X"},      {"Your pack", "Tab", "View"},        {"Map", "M", "Hold View"},        {"All ways out", "Hold V", "Hold LB"}, {"Swap shoulder", "Q", "D-pad up"}, {"Pause", "Esc", "Start"},
    };
    UiNode& list = parent.add<UiNode>();
    list.setGap(4.0f);
    for (const Control& c : kControls) {
        if (!only.empty() && std::find(only.begin(), only.end(), c.what) == only.end()) continue;
        UiNode& row = list.add<UiNode>();
        row.row().setGap(12.0f);
        label(row, c.what, 20.0f, kSoft).setWidth(px(kWhat));
        label(row, c.keys, 20.0f, kWhite).setWidth(fill());
        label(row, c.pad, 20.0f, kWhite).setWidth(px(200.0f)); // "View, then X on a gun" in one line
    }
    if (tests) label(parent, "Only for trying things out: T jumps one minute, K hurts you.", 20.0f, kSoft).setWidth(fill());
}

} // namespace

struct RaidPages::Impl {
    std::string about;
    UiContext* ui = nullptr;
    UiPanel* page = nullptr;
    UiButton* first = nullptr;
    RaidPageActions actions;
    UiNode* bar = nullptr; // of arrive()
    bool open = false;
    std::function<void()> back; // Esc or B; none: they do nothing

    enum class Behind { Game, Flats, Ferry, Sunk }; // a picture, or the raid itself
    UiPanel& begin(const std::string& title, const std::string& line, const std::string& error, float width, Behind behind = Behind::Game) {
        page->clearChildren();
        first = nullptr;
        bar = nullptr;
        back = {};
        const bool sunk = behind == Behind::Sunk;
        if (behind != Behind::Game) {
            backdrop(*page, sunk ? "scenes/sunk.jpg" : behind == Behind::Ferry ? "scenes/ferry.jpg" : "scenes/flats.jpg", {behind == Behind::Flats ? 0.62f : 0.0f, 0.5f});
            Mist& mist = page->add<Mist>();
            mist.high = sunk ? 0.4f : 0.62f;
            if (sunk) mist.strength = 0.18f; // silt in the water
            if (behind == Behind::Flats) shade(*page, 0.75f);
        }
        // Beside the picture's own subject, where there is room for both.
        const bool beside = (behind == Behind::Ferry || sunk) && ui->size().x > width + 520.0f;
        page->setAlign(beside ? UiAlign::End : UiAlign::Center).setJustify(UiJustify::Center).setPadding(beside ? UiEdges(0.0f, 0.0f, 60.0f, 0.0f) : UiEdges(0.0f));
        UiPanel& panel = page->add<UiPanel>();
        panel.setWidth(px(width)).setPadding(UiEdges(30.0f)).setGap(20.0f);
        panelLook(panel);
        fitIn(panel);
        UiNode& head = panel.add<UiNode>();
        head.row().setAlign(UiAlign::Center).setGap(20.0f).setPadding(UiEdges(44.0f, 14.0f));
        if (sunk) { // no light on this one
            darkLook(head.style);
            roundel(head, "raids", 50.0f);
            wl::title(head, title, 46.0f, kCream);
            label(head, line, 20.0f, kSoft).setWidth(fill());
            head.add<Lamp>().on = false;
        } else {
            plateLook(head);
            vents(head, 50.0f);
            wl::title(head, title, 46.0f, kInk);
            label(head, line, 20.0f, kInkSoft).setWidth(fill());
            seam(head, 66.0f);
            head.add<Lamp>();
        }
        if (!error.empty()) label(panel, error, 22.0f, kRed, true).setWidth(fill());
        return panel;
    }
    void show(UiButton& focus) {
        first = &focus;
        ui->setFocus(first);
        if (!open) page->show(UiTransition::Fade, 0.12f);
        open = true;
    }
    static std::pair<UiNode*, UiNode*> columns(UiNode& panel, float left, float right) {
        UiNode& row = panel.add<UiNode>();
        row.row().setGap(48.0f).setAlign(UiAlign::Start);
        UiNode& a = row.add<UiNode>();
        a.setWidth(fill(left)).setGap(10.0f);
        UiNode& b = row.add<UiNode>();
        b.setWidth(fill(right)).setGap(10.0f);
        return {&a, &b};
    }
};

void RaidPages::build(Scene& scene, RaidPageActions actions, const std::string& about) {
    m = std::make_shared<Impl>();
    m->about = about;
    m->ui = &scene.ui();
    m->actions = std::move(actions);
    Impl* self = m.get();
    // The page dims what is behind it and keeps clicks from the game.
    UiPanel& page = scene.ui().root().add<UiPanel>();
    m->page = &page;
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setAlign(UiAlign::Center).setJustify(UiJustify::Center).setPadding(UiEdges(0.0f));
    page.style.normal.background = page.style.hover.background = vec4(0.02f, 0.025f, 0.03f, 0.35f);
    page.style.normal.border = page.style.hover.border = vec4(0.0f);
    page.style.shadowColor = vec4(0.0f);
    page.style.radius = 0.0f;
    page.setModal(true);
    page.onBack([self] {
        const auto back = self->back; // it may well close the page
        if (back) back();
        return back != nullptr;
    });
    page.setVisible(false);
}

void RaidPages::start(const RaidStartInfo& info, bool keepFocus) {
    Impl* self = m.get();
    UiPanel& panel = m->begin("WRACKLINE", "A raid on " + m->about + ": get in at low water, find things, and get out before the sea is back.", info.error, 1460.0f, Impl::Behind::Flats);
    auto [left, right] = Impl::columns(panel, 1.25f, 1.0f);
    UiButton* focus = nullptr;
    if (info.goOn > 0) {
        const std::string number = std::to_string(info.goOn);
        heading(*left, "raid", "Raid " + number + " is not over");
        focus = &button(*left, "Go on with raid " + number, info.where, "play", true);
        focus->onClick([self] { self->actions.goOn(); });
    } else {
        heading(*left, "raids", "Difficulty");
        for (size_t i = 0; i < kDifficulties; ++i) {
            const auto d = static_cast<Difficulty>(i);
            UiButton& b = button(*left, info.difficulties[i].first + (d == info.chosen ? ", chosen" : ""), info.difficulties[i].second, "", false, d == info.chosen);
            b.onClick([self, d] { self->actions.choose(d); });
            if (keepFocus && d == info.chosen) focus = &b;
        }
        heading(*left, "kit", "Set out with").setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
        UiButton& free = button(*left, "Free kit", joined(info.freeKit) + ". Always there, never lost.", "raid", true);
        pictures(free, info.freeKit, 9);
        free.onClick([self] { self->actions.setOut(false); });
        if (!focus) focus = &free;
        UiButton& own = button(*left, "Your own things", info.own.empty() ? "There is nothing at home to take along." : joined(info.own) + (info.stays > 0 ? ". What does not fit, or is not for the way, stays at home." : "."), "pack");
        pictures(own, info.own, 9);
        own.onClick([self] { self->actions.setOut(true); });
        own.style.disabled = own.style.normal;
        own.setEnabled(!info.own.empty());
        if (info.own.empty()) own.opacity = 0.55f;
    }
    if (!info.pack.empty()) {
        heading(*right, "pack", "A lost pack waits on the wrack line");
        label(*right, joined(info.pack) + ". It is there in the next raid only.", 20.0f, kWhite).setWidth(fill()).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 12.0f));
    }
    controls(*right, true);
    UiNode& foot = right->add<UiNode>();
    foot.row().setGap(10.0f).setMargin(UiEdges(0.0f, 10.0f, 0.0f, 0.0f));
    UiButton& yard = button(foot, "To the test yard", "", "firing");
    yard.setWidth(fill());
    yard.onClick([self] { self->actions.toYard(); });
    UiButton& quit = button(foot, "Quit", "", "quit");
    quit.setWidth(fill());
    quit.onClick([self] { self->actions.quit(); });
    m->show(*focus);
}

void RaidPages::arrive(const std::string& tide, const std::string& goal) {
    UiPanel& page = *m->page;
    page.clearChildren();
    m->first = nullptr;
    m->back = {};
    backdrop(page, "scenes/flats.jpg", {0.62f, 0.5f});
    page.add<Mist>().high = 0.62f;
    shade(page, 0.75f);
    page.setAlign(UiAlign::Start).setJustify(UiJustify::End).setPadding(UiEdges(90.0f, 0.0f, 0.0f, 84.0f)); // down where it is dark
    UiNode& words = page.add<UiNode>();
    words.setGap(12.0f).setWidth(px(760.0f));
    std::string name = m->about;
    if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    wl::title(words, name, 72.0f, kCream);
    // A first raid has no difficulty to choose, so it names none.
    label(words, goal.empty() ? tide + ". The water is off the ground. Get out before the sea is back." : goal + ".", 24.0f, kCream).setWidth(fill());
    UiNode& groove = words.add<UiNode>();
    groove.setWidth(px(460.0f)).setHeight(px(5.0f));
    groove.style.normal.background = {vec3(kSoft), 0.25f};
    m->bar = &groove.add<UiNode>();
    m->bar->setWidth(percent(0)).setHeight(px(5.0f));
    m->bar->style.normal.background = kPlayer;
    m->ui->setFocus(nullptr);
    if (!m->open) page.show(UiTransition::Fade, 0.12f);
    m->open = true;
}
void RaidPages::arriving(float share) {
    if (m->bar) m->bar->setWidth(percent(100.0f * math::saturate(share)));
}

void RaidPages::pause(const std::string& error, bool graphics) {
    Impl* self = m.get();
    UiPanel& panel = m->begin("Paused", error.empty() ? "The clock and the sea stand still. The raid is saved." : "The clock and the sea stand still.", error, 1220.0f);
    m->back = m->actions.resume;
    auto [left, right] = Impl::columns(panel, 1.0f, 1.15f);
    UiButton& on = button(*left, "Go on", "", "play", true);
    on.onClick([self] { self->actions.resume(); });
    button(*left, m->actions.real ? "Save and go to the main menu" : "Save and go to the start page", "", "menu").onClick([self] { self->actions.toStart(); });
    UiNode *keys = &right->add<UiNode>(), *settings = &right->add<UiNode>();
    keys->setGap(10.0f);
    controls(*keys, !m->actions.real);
    settings->setGap(8.0f).setVisible(false);
    UiButton& turn = button(*left, "Graphics", "", "settings");
    turn.onClick([self, keys, settings] {
        const bool there = !settings->visible();
        if (there) self->ui->setFocus(&graphicsPage(*settings, self->actions.graphics));
        settings->setVisible(there);
        keys->setVisible(!there);
    });
    if (m->actions.settings) button(*left, "Settings", "", "settings").onClick([self] { self->actions.settings(); });
    button(*left, "Save and quit", "", "quit").onClick([self] { self->actions.saveAndQuit(); });
    m->show(on);
    if (graphics) turn.click();
}

namespace {

using EndThing = RaidEndInfo::Thing;

i64 worthOf(const std::vector<EndThing>& things) {
    i64 all = 0;
    for (const EndThing& t : things) all += t.worth;
    return all;
}

// A thing with its picture, how many, and what they bring.
void thing(UiNode& parent, const EndThing& t, const std::string& coins, bool dim) {
    UiNode& at = parent.add<UiNode>();
    at.setWidth(px(124.0f)).setGap(2.0f).setAlign(UiAlign::Center);
    UiNode& tray = at.add<UiNode>();
    wellLook(tray);
    tray.setWidth(percent(100)).setHeight(px(76.0f)).setAlign(UiAlign::Center).setJustify(UiJustify::Center);
    picture(tray, pictureOf(t.item), vec2(92.0f, 70.0f)).opacity = dim ? 0.6f : 1.0f;
    if (t.count > 1) label(tray, "x" + std::to_string(t.count), 19.0f, kWhite, true).anchorTo(anchor::TopLeft, vec2(7.0f, 3.0f));
    OneLine& name = at.add<OneLine>();
    name.setAlign(TextAlign::Center).setFontSize(18.0f).setColor(kWhite).setWidth(percent(100));
    name.say(t.name, t.name);
    if (t.worth > 0) label(at, std::to_string(t.worth) + " " + coins, 17.0f, kSoft);
}

// How far a skill is, and in blue what this raid brought it.
struct SkillBar : UiNode {
    float share = 0.0f, was = 0.0f;
    const char* typeName() const override { return "skill_bar"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        const vec2 at = glm::round(p.rect.pos), size = glm::round(p.rect.size);
        const float now = std::round(size.x * math::saturate(share)), before = std::round(size.x * math::saturate(was)), r = 2.0f * p.scale;
        list.rect(at, size, {0.0f, 0.0f, 0.0f, 0.55f * p.opacity}, r, 1.0f, {vec3(kSoft), 0.35f * p.opacity});
        if (now > 0.5f) list.rect(at, {now, size.y}, {vec3(kPlayer), p.opacity}, r);
        if (before > 0.5f) list.rect(at, {before, size.y}, {vec3(kCream), p.opacity}, r);
    }
};

// What is worth most comes first.
void things(UiNode& parent, const char* icon, const std::string& head, std::vector<EndThing> list, size_t most, const std::string& coins, bool sum, bool dim = false) {
    if (list.empty()) return;
    std::stable_sort(list.begin(), list.end(), [](const EndThing& a, const EndThing& b) { return a.worth > b.worth; });
    UiNode& top = heading(parent, icon, head);
    if (const i64 all = worthOf(list); sum && all > 0) label(top, std::to_string(all) + " " + coins, 21.0f, kWhite, true);
    UiNode& grid = parent.add<UiNode>();
    grid.row().setWrap().setGap(10.0f).setAlign(UiAlign::Start).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 8.0f));
    const size_t shown = list.size() > most ? most - 1 : list.size();
    for (size_t i = 0; i < shown; ++i) thing(grid, list[i], coins, dim);
    if (shown < list.size()) {
        UiNode& more = grid.add<UiNode>();
        wellLook(more);
        more.setWidth(px(124.0f)).setHeight(px(76.0f)).setAlign(UiAlign::Center).setJustify(UiJustify::Center);
        label(more, "+" + std::to_string(list.size() - shown), 26.0f, kSoft, true);
    }
}

} // namespace

void RaidPages::end(const RaidEndInfo& info) {
    Impl* self = m.get();
    UiPanel& panel = m->begin(info.title, "", info.error, 1230.0f, info.out ? Impl::Behind::Ferry : Impl::Behind::Sunk);
    if (!info.first.empty()) { // what it was about comes before what it was worth
        UiNode& plate = panel.add<UiNode>();
        plateLook(plate);
        plate.row().setAlign(UiAlign::Center).setGap(18.0f).setPadding(UiEdges(18.0f, 12.0f));
        roundel(plate, info.goal ? "staithe" : "restart", 46.0f);
        UiNode& says = plate.add<UiNode>();
        says.setWidth(fill()).setGap(2.0f);
        label(says, info.first, 25.0f, kInk, true).setWidth(fill());
        if (!info.reward.empty()) label(says, info.reward, 21.0f, kInk).setWidth(fill());
        if (!info.next.empty()) label(says, info.next, 21.0f, kInkSoft).setWidth(fill());
    }
    auto [left, right] = Impl::columns(panel, 0.62f, 1.0f);

    // How it went, at one look.
    const std::vector<EndThing>& counts = info.out ? info.found : info.lost;
    if (const i64 worth = worthOf(counts); worth > 0) {
        UiNode& sum = left->add<UiNode>();
        sum.setGap(0.0f);
        label(sum, info.out ? "What you found is worth" : "What you lost was worth", 21.0f, kSoft);
        label(sum, std::to_string(worth) + " " + info.coins, 52.0f, info.out ? kPlayer : kWhite, true);
    } else {
        // A page of the register is worth nothing to a trader, and is still a find.
        const bool none = counts.empty();
        label(*left, info.out ? (none ? "You found nothing this time" : "You found nothing to sell") : none ? "You lost nothing" : "You lost nothing of worth", 26.0f, kWhite, true).setWidth(fill());
    }
    const auto best = std::max_element(counts.begin(), counts.end(), [](const EndThing& a, const EndThing& b) { return a.worth * b.count < b.worth * a.count; }); // one of them
    // In a first raid what you went for may have no price; bolts are no best find beside it.
    const bool beyond = !info.first.empty() && std::any_of(counts.begin(), counts.end(), [](const EndThing& t) { return t.worth <= 0; });
    if (best != counts.end() && best->worth > 0 && !beyond) {
        UiNode& card = left->add<UiNode>();
        plateLook(card);
        card.row().setAlign(UiAlign::Center).setGap(16.0f).setPadding(UiEdges(14.0f)).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 8.0f));
        UiNode& tray = card.add<UiNode>();
        wellLook(tray);
        tray.setPadding(4.0f);
        picture(tray, pictureOf(best->item), vec2(112.0f, 92.0f));
        UiNode& says = card.add<UiNode>();
        says.setWidth(fill()).setGap(2.0f);
        label(says, info.out ? "Best find" : "Worst loss", 19.0f, kInkSoft);
        label(says, best->name, 25.0f, kInk, true).setWidth(fill());
        label(says, (best->count > 1 ? "x" + std::to_string(best->count) + ", " : "") + std::to_string(best->worth) + " " + info.coins, 20.0f, kInk);
    }
    heading(*left, "raid", "The raid").setMargin(UiEdges(0.0f, beyond ? 10.0f : 0.0f, 0.0f, 0.0f));
    UiNode& facts = left->add<UiNode>();
    facts.setGap(6.0f);
    for (const auto& [name, value] : info.facts) {
        UiNode& row = facts.add<UiNode>();
        row.row().setGap(12.0f);
        label(row, name, 21.0f, kSoft).setWidth(px(112.0f));
        label(row, value, 21.0f, kWhite).setWidth(fill());
    }

    if (!info.skills.empty()) { // what you did, not what you carried: going down takes none of it
        heading(*left, "skills", "Your skills").setMargin(UiEdges(0.0f, 10.0f, 0.0f, 0.0f));
        for (const RaidEndInfo::Skill& s : info.skills) {
            UiNode& row = left->add<UiNode>();
            row.row().setAlign(UiAlign::Center).setGap(12.0f);
            picture(row, sign(s.sign), vec2(30.0f), s.up ? kPlayer : kWhite);
            UiNode& says = row.add<UiNode>();
            says.setWidth(fill()).setGap(3.0f);
            UiNode& words = says.add<UiNode>();
            words.row().setGap(10.0f);
            label(words, s.name, 20.0f, kWhite, true).wrap = false;
            OneLine& line = words.add<OneLine>();
            line.setFontSize(20.0f).setColor(s.up ? kPlayer : kSoft).setWidth(fill());
            line.say(s.line, s.line);
            label(words, s.got, 20.0f, kWhite, true).wrap = false;
            if (s.up) { // what is new matters more than how far the one after it is
                label(says, s.does, 19.0f, kWhite);
                continue;
            }
            SkillBar& bar = says.add<SkillBar>();
            bar.share = s.share, bar.was = s.was;
            bar.setHeight(px(7.0f)).setWidth(percent(100));
        }
        left->add<UiNode>().setHeight(px(8.0f));
    }

    things(*right, "raids", "Lost", info.lost, 15, info.coins, false, true);
    things(*right, "out", "Found", info.found, 10, info.coins, !info.out);
    things(*right, "staithe", info.out ? "Brought back" : "Still yours", info.own, 10, info.coins, false);
    if (info.lost.empty() && info.found.empty() && info.own.empty()) label(*right, "You came home with empty hands.", 22.0f, kSoft);

    // What it means for the next one.
    const auto line = [&](const char* icon, const std::string& text, bool strong) {
        UiNode& row = panel.add<UiNode>();
        wellLook(row);
        row.row().setAlign(UiAlign::Center).setGap(14.0f).setPadding(UiEdges(14.0f, 8.0f));
        roundel(row, icon, 34.0f);
        label(row, text, 21.0f, strong ? kWhite : kSoft, strong).setWidth(fill());
    };
    if (!info.pack.empty()) line("pack", info.pack, true);
    for (const std::string& c : info.contracts) line("contracts", c, true);
    if (!info.notes.empty()) {
        UiNode& notes = panel.add<UiNode>();
        notes.setGap(4.0f);
        for (const std::string& n : info.notes) label(notes, n, 20.0f, kSoft).setWidth(fill());
    }
    UiButton& on = button(panel, m->actions.real ? "To High Staithe" : "To the start page", "", m->actions.real ? "staithe" : "menu", true);
    on.onClick([self] { self->actions.real ? self->actions.toTown() : self->actions.toStart(); });
    m->show(on);
}

void RaidPages::out(const RaidOutInfo& info, RaidOutFocus from) {
    Impl* self = m.get();
    const bool first = !info.first.empty();
    UiPanel& panel = m->begin(first ? info.first : "Raid " + std::to_string(info.raid), first ? "Raid " + std::to_string(info.number) + " of the first four" : "Go in at low water, find things, and get out before the sea is back.",
                              info.error, first ? 1300.0f : 1500.0f, Impl::Behind::Flats);
    m->back = m->actions.toTown;
    auto [left, right] = Impl::columns(panel, 1.2f, 1.0f);
    UiButton* focus = nullptr;
    if (first) {
        label(*left, info.about, 25.0f, kWhite).setWidth(fill()).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 8.0f));
        heading(*left, "raid", "What to do");
        for (size_t i = 0; i < info.goals.size(); ++i) {
            UiNode& row = left->add<UiNode>();
            row.row();
            if (info.goals.size() > 1) label(row, std::to_string(i + 1) + ".", 22.0f, kSoft).setWidth(px(28.0f)); // so the lines begin below each other
            label(row, info.goals[i], 22.0f, kWhite).setWidth(fill());
        }
    } else {
        heading(*left, "raids", "Difficulty");
    }
    for (size_t i = 0; i < kDifficulties && !first; ++i) {
        const auto d = static_cast<Difficulty>(i);
        UiButton& b = button(*left, info.difficulties[i].first + (d == info.chosen ? ", chosen" : ""), info.difficulties[i].second, "", false, d == info.chosen);
        b.setId("out_difficulty_" + std::to_string(i));
        b.onClick([self, d] { self->actions.choose(d); });
        if (from == RaidOutFocus::Difficulty && d == info.chosen) focus = &b;
    }
    heading(*left, "kit", info.lent ? "The town lends you" : info.freeKit ? "You take the free kit" : "You take").setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
    label(*left, joined(info.take) + (info.lent ? ". What is yours stays safe at home." : info.freeKit ? ". Never lost. Pack your own things on the page Storage." : "."), 20.0f, kWhite).setWidth(fill());
    pictures(*left, info.take, 11);
    if (!info.load.empty()) label(*left, info.load, 20.0f, kSoft).setWidth(fill());
    if (!info.boats.empty()) {
        heading(*left, "out", "A boat waits for you at").setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
        UiNode& row = left->add<UiNode>();
        row.row().setGap(10.0f);
        for (size_t i = 0; i < info.boats.size(); ++i) {
            const std::string& name = info.boats[i]; // "Boat, Cable Halls"
            const size_t comma = name.find(", ");
            const bool on = name == info.boat;
            UiButton& b = button(row, comma == std::string::npos ? name : name.substr(comma + 2), "", "", false, on);
            b.setWidth(fill());
            b.setId("out_boat_" + std::to_string(i));
            b.onClick([self, name] { self->actions.boat(name); });
            if (from == RaidOutFocus::Boat && on) focus = &b;
        }
    }
    UiNode& foot = left->add<UiNode>();
    foot.row().setGap(10.0f).setMargin(UiEdges(0.0f, 10.0f, 0.0f, 0.0f));
    UiButton& go = button(foot, "Go out", "", "raid", true);
    go.setWidth(fill(1.3f));
    go.setId("out_go");
    go.onClick([self] { self->actions.goOut(); });
    UiButton& back = button(foot, "Not yet", "", "staithe");
    back.setWidth(fill());
    back.setId("out_back");
    back.onClick([self] { self->actions.toTown(); });
    if (!info.patrols.empty()) { // there is room for it here; the other side is full on a day when much happens
        heading(*left, "machine", "Heavy machines").setMargin(UiEdges(0.0f, 18.0f, 0.0f, 0.0f));
        label(*left, info.patrols, 20.0f, kWhite).setWidth(fill());
    }

    if (m->actions.chart) {
        UiButton& chart = button(*right, "Study the map", "The ways out, the sea and your own marks. Key M.", "map");
        chart.setId("out_chart");
        chart.setMargin(UiEdges(0.0f, 0.0f, 0.0f, 6.0f));
        chart.onClick([self] { self->actions.chart(); });
    }
    if (!info.pack.empty()) {
        heading(*right, "pack", "A lost pack waits on the wrack line");
        label(*right, joined(info.pack) + ". " + info.packNote, 20.0f, kWhite).setWidth(fill()).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 10.0f));
    }
    if (first) {
        heading(*right, "clock", "Out there");
        UiNode& rows = right->add<UiNode>();
        rows.setGap(4.0f);
        for (const auto& [what, much] : info.expect) {
            UiNode& row = rows.add<UiNode>();
            row.row().setGap(12.0f);
            label(row, what, 20.0f, kSoft).setWidth(px(kWhat));
            label(row, much, 20.0f, kWhite).setWidth(fill());
        }
        controls(*right, false, info.keys);
        // For good, so it asks once more: the same button, pressed again.
        UiButton& skip = button(*right, "Skip the first raids", "You know the game already. All raids are the usual ones from now on.", "out");
        skip.setMargin(UiEdges(0.0f, 10.0f, 0.0f, 0.0f));
        skip.setId("out_skip");
        skip.onClick([self, &skip, sure = std::make_shared<bool>(false)] { // shared: a click runs a copy of this
            if (std::exchange(*sure, true)) return self->actions.skipFirst();
            skip.children().front()->setText("Press again to skip them for good");
        });
        return m->show(go);
    }
    if (!info.word.empty()) {
        heading(*right, "contracts", "Word from the flats");
        UiNode& word = right->add<UiNode>();
        word.setGap(3.0f).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 8.0f));
        for (const std::string& w : info.word) label(word, w, 20.0f, kWhite).setWidth(fill());
    }
    heading(*right, "clock", "Forecast");
    if (info.forecast.empty()) label(*right, "Nobody knows more than the tide table. A Radio room would tell you when each way out opens and when the sea is back.", 20.0f, kSoft).setWidth(fill());
    UiNode& times = right->add<UiNode>();
    times.setGap(3.0f);
    for (const auto& [what, when] : info.forecast) {
        UiNode& row = times.add<UiNode>();
        row.row().setGap(12.0f);
        label(row, what, 20.0f, when.empty() ? kCream : kSoft, when.empty()).setWidth(when.empty() ? fill() : px(250.0f));
        if (!when.empty()) label(row, when, 20.0f, kWhite).setWidth(fill());
    }
    m->show(focus ? *focus : go);
}

bool RaidPages::visible() const { return m && m->open; }

void RaidPages::close() {
    if (!m->open) return;
    m->open = false;
    m->first = nullptr;
    m->ui->setFocus(nullptr); // so Space and Enter are the game's again
    m->page->hide(UiTransition::Fade, 0.10f);
}

void RaidPages::update() {
    if (m && m->open && !m->ui->focused()) m->ui->setFocus(m->first);
}

} // namespace wl
