#include "RaidHud.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {

const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kSoft = color::hex(0xb9c2c6, 1.0f), kAmber = color::hex(0xffa326, 1.0f);
const vec4 kRed = color::hex(0xff6a5a, 1.0f), kGreen = color::hex(0x8fd6a0, 1.0f), kInk = color::hex(0x14181a, 1.0f);
const vec4 kBack = vec4(0.035f, 0.045f, 0.05f, 0.68f), kTrack = vec4(1.0f, 1.0f, 1.0f, 0.16f);
constexpr float kMargin = 36.0f; // units from the edge of the screen
constexpr float kSmall = 21.0f, kLine = 28.0f; // the smallest text and its line height
constexpr float kSays = 7.0f; // seconds a line stays

vec4 fade(vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }
std::string metres(float d) { return std::to_string(static_cast<int>(std::lround(d))) + " m"; }

} // namespace

struct RaidHud::Impl {
    struct Canvas;
    struct Line {
        std::string text;
        float age = 0.0f;
    };
    struct Hurt {
        float angle, damage, age = 0.0f;
    };
    RaidHudState s;
    Canvas* canvas = nullptr;
    std::vector<Line> lines;
    std::vector<Hurt> hurts;
    float hurtFlash = 0.0f, healthShown = 100.0f, staminaShown = 0.0f; // staminaShown: opacity
    bool started = false;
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
    void bar(vec2 at, vec2 extent, float share, vec4 colour) {
        box(at, extent, kBack, extent.y * 0.5f);
        box(at, extent, kTrack, extent.y * 0.5f);
        const float w = extent.x * math::saturate(share);
        if (w > 0.5f) box(at, {std::max(w, extent.y), extent.y}, colour, extent.y * 0.5f);
    }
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
        hurt();
        if (!h->s.ending.empty()) {
            box({0, 0}, size, vec4(0.03f, 0.03f, 0.035f, 0.35f));
            text(h->s.ending, {size.x * 0.5f, size.y * 0.5f - 60.0f}, 64.0f, kWhite, Middle, true);
            return;
        }
        const float bottom = place();
        if (h->s.lostPack) lostPack(bottom + 12.0f);
        clock();
        exits();
        body();
        things();
        middle();
    }

    void hurt() {
        const vec2 centre = size * 0.5f;
        for (const Impl::Hurt& e : h->hurts) {
            const float a = math::saturate((1.4f - e.age) / 0.9f), wide = math::lerp(0.20f, 0.42f, math::saturate(e.damage / 30.0f));
            arc(centre, 232.0f, e.angle - wide, e.angle + wide, fade(kRed, 0.9f * a), 9.0f);
        }
        if (h->hurtFlash <= 0.0f) return;
        const vec4 part = fade(kRed, 0.09f * h->hurtFlash);
        for (int i = 0; i < 6; ++i) { // the edges of the screen
            const float w = 12.0f * static_cast<float>(i + 1);
            box({0, 0}, {size.x, w}, part);
            box({0, size.y - w}, {size.x, w}, part);
            box({0, 0}, {w, size.y}, part);
            box({size.x - w, 0}, {w, size.y}, part);
        }
    }

    void clock() {
        const RaidHudState& s = h->s;
        const vec2 a = measure(s.left, 46.0f, true), b = measure(s.phase, kSmall);
        const float w = std::max({a.x, b.x, 300.0f}) + 48.0f, x = size.x * 0.5f;
        box({x - 0.5f * w, kMargin}, {w, 104.0f}, kBack, 8.0f);
        text(s.left, {x, kMargin + 8.0f}, 46.0f, s.hurry ? kAmber : kWhite, Middle, true);
        text(s.phase, {x, kMargin + 66.0f}, kSmall, kSoft, Middle);
    }

    float place() {
        const RaidHudState& s = h->s;
        const float w = std::max({measure(s.place, 26.0f, true).x, measure(s.water, kSmall).x, measure(s.floods, kSmall).x, 300.0f}) + 40.0f;
        const float high = 24.0f + 36.0f + 2.0f * kLine;
        box({kMargin, kMargin}, {w, high}, kBack, 8.0f);
        text(s.place, {kMargin + 20.0f, kMargin + 12.0f}, 26.0f, kWhite, Left, true);
        text(s.water, {kMargin + 20.0f, kMargin + 48.0f}, kSmall, kWhite);
        text(s.floods, {kMargin + 20.0f, kMargin + 48.0f + kLine}, kSmall, s.floodsSoon ? kAmber : kSoft);
        return kMargin + high;
    }

    void lostPack(float y) {
        const RaidHudState& s = h->s;
        box({kMargin, y}, {340.0f, 80.0f}, kBack, 8.0f);
        // An arrow that points at it: up is straight ahead.
        const vec2 at(kMargin + 42.0f, y + 40.0f), d(std::sin(s.packAngle), -std::cos(s.packAngle)), side(-d.y, d.x);
        stroke(at - d * 20.0f, at + d * 18.0f, kAmber, 5.0f);
        stroke(at + d * 22.0f, at + d * 5.0f + side * 13.0f, kAmber, 5.0f);
        stroke(at + d * 22.0f, at + d * 5.0f - side * 13.0f, kAmber, 5.0f);
        text("Your lost pack, " + metres(s.packDistance), {kMargin + 80.0f, y + 12.0f}, 23.0f, kWhite, Left, true);
        text("Marked on your map", {kMargin + 80.0f, y + 43.0f}, kSmall, kSoft);
    }

    void exits() {
        const RaidHudState& s = h->s;
        float name = 0.0f, status = 0.0f;
        for (const RaidHudState::Exit& e : s.exits) {
            name = std::max(name, measure(e.name, kSmall).x);
            status = std::max(status, measure(e.status, kSmall).x);
        }
        status = std::max(status, 190.0f); // so the box keeps its width while numbers run
        const float w = 20.0f + name + 24.0f + status + 24.0f + 64.0f + 20.0f, x = size.x - kMargin - w;
        box({x, kMargin}, {w, 58.0f + kLine * static_cast<float>(s.exits.size())}, kBack, 8.0f);
        text("Ways out", {x + 20.0f, kMargin + 12.0f}, 23.0f, kAmber, Left, true);
        float y = kMargin + 46.0f;
        for (const RaidHudState::Exit& e : s.exits) {
            text(e.name, {x + 20.0f, y}, kSmall, e.open || e.now ? kWhite : kSoft);
            text(e.status, {x + 44.0f + name, y}, kSmall, e.now ? kAmber : e.open ? kGreen : kSoft);
            text(metres(e.distance), {x + w - 20.0f, y}, kSmall, e.open || e.now ? kWhite : kSoft, Right);
            y += kLine;
        }
    }

    void body() {
        const RaidHudState& s = h->s;
        const float x = kMargin + 16.0f, y = size.y - kMargin - 18.0f, share = h->healthShown / std::max(s.maxHealth, 1.0f);
        const vec4 colour = share < 0.35f ? kRed : kWhite;
        box({kMargin, y - 60.0f}, {352.0f, 78.0f}, kBack, 8.0f);
        bar({x, y - 12.0f}, {320.0f, 12.0f}, share, colour);
        text("Health", {x, y - 44.0f}, kSmall, kSoft);
        text(std::to_string(static_cast<int>(std::ceil(std::max(s.health, 0.0f)))), {x + 320.0f, y - 54.0f}, 30.0f, colour, Right, true);
        if (h->staminaShown <= 0.01f) return;
        const float before = alpha;
        alpha *= h->staminaShown;
        bar({x, y + 4.0f}, {320.0f, 6.0f}, s.stamina / std::max(s.maxStamina, 1.0f), color::hex(0x9fd3c7, 1.0f));
        alpha = before;
    }

    void things() {
        const std::vector<RaidHudState::Thing>& all = h->s.things;
        constexpr size_t kMost = 14;
        const size_t shown = all.size() > kMost ? kMost - 1 : all.size();
        const std::string more = shown < all.size() ? "and " + std::to_string(all.size() - shown) + " more" : "";
        float w = 200.0f;
        for (size_t i = 0; i < shown; ++i) w = std::max(w, measure(all[i].name + (all[i].found ? ", found" : ""), kSmall).x);
        const size_t rows = std::max<size_t>(shown + (more.empty() ? 0 : 1), 1);
        const float high = 58.0f + kLine * static_cast<float>(rows), x = size.x - kMargin - w - 40.0f;
        float y = size.y - kMargin - high;
        box({x, y}, {w + 40.0f, high}, kBack, 8.0f);
        text("You carry", {x + 20.0f, y + 12.0f}, 23.0f, kAmber, Left, true);
        y += 46.0f;
        for (size_t i = 0; i < shown; ++i, y += kLine) {
            text(all[i].name, {x + 20.0f, y}, kSmall, kWhite);
            if (all[i].found) text(", found", {x + 20.0f + measure(all[i].name, kSmall).x, y}, kSmall, kSoft);
        }
        if (all.empty()) text("Nothing", {x + 20.0f, y}, kSmall, kSoft);
        if (!more.empty()) text(more, {x + 20.0f, y}, kSmall, kSoft);
    }

    void middle() {
        const RaidHudState& s = h->s;
        const float x = size.x * 0.5f, before = alpha;
        float y = kMargin + 120.0f;
        for (const Impl::Line& line : h->lines) {
            alpha = before * std::min(math::saturate(line.age / 0.15f), math::saturate((kSays - line.age) / 0.8f));
            const vec2 e = measure(line.text, 23.0f);
            box({x - 0.5f * e.x - 18.0f, y}, {e.x + 36.0f, 38.0f}, kBack, 8.0f);
            text(line.text, {x, y + 5.0f}, 23.0f, kWhite, Middle);
            y += 44.0f;
        }
        alpha = before;
        if (!s.error.empty()) {
            const vec2 e = measure(s.error, 23.0f, false, 860.0f);
            const float top = size.y * 0.70f - e.y;
            box({x - 0.5f * e.x - 22.0f, top - 10.0f}, e + vec2(44.0f, 20.0f), kBack, 8.0f);
            text(s.error, {x, top}, 23.0f, kRed, Middle, false, 860.0f);
        }
        if (!s.prompt.empty()) {
            const float key = s.canUse ? 46.0f : 0.0f;
            const vec2 e = measure(s.prompt, 27.0f, true);
            const float w = e.x + key, top = size.y * 0.76f, from = x - 0.5f * w;
            box({from - 20.0f, top}, {w + 40.0f, 54.0f}, kBack, 8.0f);
            if (s.canUse) {
                box({from, top + 11.0f}, {32.0f, 32.0f}, kAmber, 6.0f);
                const vec2 letter = measure("E", 23.0f, true);
                TextFormat f = format(23.0f, true);
                f.color = kInk;
                l->text(layoutText("E", f, 0.0f), glm::round(vec2(from + 16.0f - 0.5f * letter.x, top + 27.0f - 0.5f * letter.y) * k), alpha, static_cast<size_t>(-1), k);
            }
            text(s.prompt, {from + key, top + 27.0f - 0.5f * e.y}, 27.0f, s.canUse ? kWhite : kSoft, Left, true);
        }
        const std::string keys = "Only for trying things out:  T  one minute ahead,  K  hurts you by 50";
        const float w = measure(keys, kSmall).x + 36.0f;
        box({x - 0.5f * w, size.y - kMargin - 28.0f}, {w, 34.0f}, kBack, 8.0f);
        text(keys, {x, size.y - kMargin - 24.0f}, kSmall, kSoft, Middle);
    }
};

void RaidHud::build(Scene& scene) {
    m = std::make_shared<Impl>();
    m->canvas = &scene.ui().root().add<Impl::Canvas>(*m);
}

void RaidHud::say(const std::string& line) {
    if (!m || line.empty()) return;
    std::erase_if(m->lines, [&](const Impl::Line& l) { return l.text == line; });
    m->lines.push_back({line});
    if (m->lines.size() > 4) m->lines.erase(m->lines.begin());
}

void RaidHud::hurt(float angle, float damage) {
    if (!m) return;
    m->hurts.push_back({angle, damage});
    if (m->hurts.size() > 8) m->hurts.erase(m->hurts.begin());
    m->hurtFlash = std::min(m->hurtFlash + 0.25f + damage / 40.0f, 1.0f);
}

void RaidHud::clear() {
    m->lines.clear();
    m->hurts.clear();
    m->hurtFlash = 0.0f;
    m->started = false;
}

void RaidHud::update(const RaidHudState& s, float dt) {
    if (!m) return;
    if (!m->started) m->healthShown = s.health;
    m->healthShown = math::damp(m->healthShown, s.health, 14.0f, dt);
    m->staminaShown = math::saturate(m->staminaShown + (s.stamina < s.maxStamina - 0.5f ? 8.0f : -2.5f) * dt);
    m->hurtFlash = std::max(m->hurtFlash - 2.2f * dt, 0.0f);
    for (auto& e : m->lines) e.age += dt;
    for (auto& e : m->hurts) e.age += dt;
    std::erase_if(m->lines, [](const Impl::Line& l) { return l.age >= kSays; });
    std::erase_if(m->hurts, [](const Impl::Hurt& e) { return e.age >= 1.4f; });
    m->s = s;
    m->started = true;
}

void RaidHud::setVisible(bool visible) {
    if (m && m->canvas) m->canvas->setVisible(visible);
}

// --- Pages ------------------------------------------------------------------------------------

namespace {

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false) {
    UiLabel& l = parent.add<UiLabel>(text);
    l.setFontSize(size).setColor(colour);
    l.style.bold = bold;
    l.rich = false;
    return l;
}

// The look of the yard's menu (Menu.cpp). A big line and, if there is one, a small one under it.
UiButton& button(UiNode& parent, const std::string& text, const std::string& hint, bool strong = false, bool marked = false) {
    UiButton& b = parent.add<UiButton>("");
    UiStyle& s = b.style;
    s.radius = 6.0f;
    s.shadowColor = vec4(0.0f);
    s.normal.background = strong ? kAmber : vec4(1.0f, 1.0f, 1.0f, marked ? 0.09f : 0.035f);
    s.normal.border = marked ? kAmber : vec4(1.0f, 1.0f, 1.0f, strong ? 0.0f : 0.05f);
    s.normal.borderWidth = marked ? 2.0f : 1.0f;
    s.normal.scale = 1.0f;
    s.normal.offset = vec2(0.0f);
    s.hover = s.normal;
    s.hover.background = strong ? color::hex(0xffb74f, 1.0f) : vec4(1.0f, 1.0f, 1.0f, 0.12f);
    s.hover.border = kAmber;
    s.focused = s.hover;
    s.pressed = s.hover;
    s.pressed.scale = 0.985f;
    b.setPadding(UiEdges(18.0f, 10.0f)).setGap(2.0f);
    label(b, text, 24.0f, strong ? kInk : kWhite, true);
    if (!hint.empty()) label(b, hint, 20.0f, strong ? kInk : kSoft).setWidth(fill());
    return b;
}

std::string joined(const std::vector<std::string>& lines) {
    std::string all;
    for (const std::string& l : lines) all += (all.empty() ? "" : ", ") + l;
    return all;
}

void controls(UiNode& parent) {
    label(parent, "Controls", kSmall, kAmber, true);
    struct Control {
        const char *what, *keys, *pad;
    };
    static constexpr Control kControls[] = {
        {"Move, look", "W A S D, mouse", "Sticks"}, {"Sprint", "Left Shift", "L3"},   {"Jump, climb", "Space", "A"},    {"Crouch, slide", "Left Ctrl or C", "B"},
        {"Roll", "Left Alt", "RB"},                 {"Use", "E", "X"},                {"Swap shoulder", "Q", "D-pad up"}, {"Pause", "Esc", "Start"},
    };
    UiNode& list = parent.add<UiNode>();
    list.setGap(6.0f);
    for (const Control& c : kControls) {
        UiNode& row = list.add<UiNode>();
        row.row().setGap(12.0f);
        label(row, c.what, 20.0f, kSoft).setWidth(px(196.0f));
        label(row, c.keys, 20.0f, kWhite).setWidth(fill());
        label(row, c.pad, 20.0f, kWhite).setWidth(px(100.0f));
    }
    label(parent, "Only for trying things out: T jumps one minute ahead, K hurts you by 50.", 20.0f, kSoft).setWidth(fill());
}

} // namespace

struct RaidPages::Impl {
    UiContext* ui = nullptr;
    UiPanel* page = nullptr;
    UiButton* first = nullptr;
    RaidPageActions actions;
    bool open = false, pausing = false;

    UiPanel& begin(const std::string& title, const std::string& line, const std::string& error, float width) {
        page->clearChildren();
        first = nullptr;
        UiPanel& panel = page->add<UiPanel>();
        panel.setWidth(px(width)).setPadding(UiEdges(44.0f, 32.0f)).setGap(20.0f);
        panel.style.normal.background = panel.style.hover.background = vec4(0.055f, 0.066f, 0.072f, 0.94f);
        panel.style.normal.border = panel.style.hover.border = vec4(1.0f, 1.0f, 1.0f, 0.03f);
        panel.style.radius = 10.0f;
        UiNode& head = panel.add<UiNode>();
        head.setGap(4.0f);
        label(head, title, 48.0f, kWhite, true);
        if (!line.empty()) label(head, line, 22.0f, kSoft).setWidth(fill());
        if (!error.empty()) label(head, error, 22.0f, kRed, true).setWidth(fill());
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

void RaidPages::build(Scene& scene, RaidPageActions actions) {
    m = std::make_shared<Impl>();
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
        if (self->pausing) self->actions.resume();
        return self->pausing;
    });
    page.setVisible(false);
}

void RaidPages::start(const RaidStartInfo& info, bool keepFocus) {
    Impl* self = m.get();
    m->pausing = false;
    UiPanel& panel = m->begin("WRACKLINE", "A raid on a grey test ground. Working title.", info.error, 1280.0f);
    auto [left, right] = Impl::columns(panel, 1.25f, 1.0f);
    UiButton* focus = nullptr;
    if (info.goOn > 0) {
        const std::string number = std::to_string(info.goOn);
        label(*left, "Raid " + number + " is not over", kSmall, kAmber, true);
        focus = &button(*left, "Go on with raid " + number, info.where, true);
        focus->onClick([self] { self->actions.goOn(); });
    } else {
        label(*left, "Difficulty", kSmall, kAmber, true);
        for (size_t i = 0; i < kDifficulties; ++i) {
            const auto d = static_cast<Difficulty>(i);
            UiButton& b = button(*left, info.difficulties[i].first + (d == info.chosen ? ", chosen" : ""), info.difficulties[i].second, false, d == info.chosen);
            b.onClick([self, d] { self->actions.choose(d); });
            if (keepFocus && d == info.chosen) focus = &b;
        }
        label(*left, "Set out with", kSmall, kAmber, true).setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
        UiButton& free = button(*left, "Free kit", joined(info.freeKit) + ". Always there, never lost.", true);
        free.onClick([self] { self->actions.setOut(false); });
        if (!focus) focus = &free;
        UiButton& own = button(*left, "Your own things", info.own.empty() ? "There is nothing at home." : joined(info.own));
        own.onClick([self] { self->actions.setOut(true); });
        own.style.disabled = own.style.normal;
        own.style.disabled.background = vec4(1.0f, 1.0f, 1.0f, 0.015f);
        own.setEnabled(!info.own.empty());
        if (info.own.empty()) own.opacity = 0.55f;
    }
    if (!info.pack.empty()) {
        label(*right, "A lost pack waits on the wrack line", kSmall, kAmber, true);
        label(*right, joined(info.pack) + ". It is there in the next raid only.", 20.0f, kWhite).setWidth(fill()).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 12.0f));
    }
    controls(*right);
    UiButton& quit = button(*right, "Quit", "");
    quit.setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
    quit.onClick([self] { self->actions.quit(); });
    m->show(*focus);
}

void RaidPages::pause(const std::string& error) {
    Impl* self = m.get();
    m->pausing = true;
    UiPanel& panel = m->begin("Paused", error.empty() ? "The clock and the sea stand still. The raid is saved." : "The clock and the sea stand still.", error, 1080.0f);
    auto [left, right] = Impl::columns(panel, 1.0f, 1.15f);
    UiButton& on = button(*left, "Go on", "", true);
    on.onClick([self] { self->actions.resume(); });
    button(*left, "Save and go to the start page", "").onClick([self] { self->actions.toStart(); });
    button(*left, "Save and quit", "").onClick([self] { self->actions.saveAndQuit(); });
    controls(*right);
    m->show(on);
}

void RaidPages::end(const RaidEndInfo& info) {
    Impl* self = m.get();
    m->pausing = false;
    UiPanel& panel = m->begin(info.title, "", info.error, 960.0f);
    UiNode& facts = panel.add<UiNode>();
    facts.setGap(6.0f);
    for (const auto& [name, value] : info.facts) {
        UiNode& row = facts.add<UiNode>();
        row.row().setGap(12.0f);
        label(row, name, 22.0f, kSoft).setWidth(px(150.0f));
        label(row, value, 22.0f, kWhite).setWidth(fill());
    }
    auto [home, lost] = Impl::columns(panel, 1.0f, 1.0f);
    const auto list = [](UiNode& at, const char* head, const std::vector<std::string>& lines) {
        at.setGap(5.0f);
        label(at, head, kSmall, kAmber, true);
        // Two columns of a full pack are as much as fits the page.
        for (size_t i = 0; i < lines.size() && i < 12; ++i) label(at, lines[i], 22.0f, kWhite).setWidth(fill());
        if (lines.size() > 12) label(at, "and " + std::to_string(lines.size() - 12) + " more", 22.0f, kSoft);
        if (lines.empty()) label(at, "Nothing", 22.0f, kSoft);
    };
    list(*home, "Came home", info.home);
    list(*lost, "Lost", info.lost);
    if (!info.notes.empty()) {
        UiNode& notes = panel.add<UiNode>();
        notes.setGap(6.0f);
        for (const std::string& n : info.notes) label(notes, n, 22.0f, kSoft).setWidth(fill());
    }
    UiButton& on = button(panel, "To the start page", "", true);
    on.onClick([self] { self->actions.toStart(); });
    m->show(on);
}

void RaidPages::close() {
    if (!m->open) return;
    m->open = m->pausing = false;
    m->first = nullptr;
    m->ui->setFocus(nullptr); // so Space and Enter are the game's again
    m->page->hide(UiTransition::Fade, 0.10f);
}

void RaidPages::update() {
    if (m && m->open && !m->ui->focused()) m->ui->setFocus(m->first);
}

} // namespace wl
