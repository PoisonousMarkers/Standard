#include "Hud.h"
#include "UiFonts.h"
#include "HudAim.h"
#include "HudBody.h"
#include "HudGear.h"
#include "HudPrompt.h"
#include <algorithm>
#include <cmath>

namespace wl {

using namespace hud;

struct Hud::Impl {
    struct Canvas;
    HudState s;
    HudBody body;
    HudGear gear;
    HudAim aim;
    HudPromptCard prompt;
    Canvas* canvas = nullptr;
    float time = 0.0f, areaTime = 0.0f, noticeTime = 100.0f, downTime = 0.0f;
    bool started = false;
    std::string notice, lastNotice;
};

// One node over the whole screen that draws everything itself: positions follow the aim every
// frame, which the layout system is not for. The parts have files of their own; what is here only shows on the test
// ground or once you are down.
struct Hud::Impl::Canvas : UiNode {
    explicit Canvas(Impl& owner) : h(&owner) {
        layout.absolute = true;
        setSize(percent(100), percent(100));
        setBlocksInput(false);
    }
    const char* typeName() const override { return "wrackline_hud"; }

    Impl* h;
    HudInk ink;
    TextureRef edge = art("fade.png");

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        if (!h->started) return;
        ink.begin(ctx, list, paint, h->time);
        if (!h->s.packOpen) {
            const vec4 tint(0.025f, 0.055f, 0.08f, 0.82f);
            ink.stretched(edge, {0, 0}, {ink.size.x, 235.0f}, tint, {0, 1}, {1, 0});
            ink.stretched(edge, {0, ink.size.y - 222.0f}, {ink.size.x, 222.0f}, tint);
        }
        if (h->s.alive) {
            h->aim.draw(ink);
            labels();
            h->prompt.draw(ink, h->aim.reloadCue() == HudAim::ReloadCue::Prompt);
        }
        const bool raid = h->s.area == Area::Raid;
        const size_t body = list.vertices().size();
        h->body.draw(ink);
        if (raid) ink.anglePanel(body, HudInk::Left);
        if (!h->s.packOpen) { // the page has the weight and all you carry
            const size_t gear = list.vertices().size();
            h->gear.draw(ink);
            if (raid) ink.anglePanel(gear, HudInk::Right);
        }
        place();
        if (h->s.showBoard) board();
        corner();
        noticeLine();
        if (!h->s.alive) down(ink.size * 0.5f);
    }

    void labels() {
        for (const HudState::Label& n : h->s.labels) {
            const vec2 at = n.at / ink.k;
            ink.text(n.name, at - vec2(0.0f, 46.0f), 24.0f, kWhite, HudInk::Middle, HudInk::Bold, 0.0f, true);
            ink.text(n.state, at - vec2(0.0f, 18.0f), kSmall, n.state == "Display only" ? kCeramic : kSoft, HudInk::Middle, HudInk::Plain, 0.0f, true);
            if (n.looked) ink.text(n.more, {ink.size.x * 0.5f, ink.size.y - 150.0f}, 22.0f, kWhite, HudInk::Middle, HudInk::Plain, 0.0f, true);
        }
    }

    void place() {
        if (h->s.area == Area::Raid) return; // it has its own (HudTop.h)
        const float t = h->areaTime, show = std::min(math::saturate(t / 0.3f), math::saturate((7.0f - t) / 1.0f));
        if (show <= 0.0f) return;
        const float before = std::exchange(ink.alpha, ink.alpha * show);
        const std::string name = areaName(h->s.area), hint = areaHint(h->s.area);
        const float width = 560.0f;
        const vec2 a = ink.measure(name, 32.0f, HudInk::Bold), b = ink.measure(hint, 21.0f, HudInk::Plain, width), at(kSideMargin, kTopMargin);
        ink.plate(at, {std::max(a.x, b.x) + 44.0f, a.y + b.y + 34.0f});
        ink.text(name, at + vec2(22.0f, 12.0f), 32.0f, kWhite, HudInk::Left, HudInk::Bold);
        ink.text(hint, at + vec2(22.0f, 18.0f + a.y), 21.0f, kSoft, HudInk::Left, HudInk::Plain, width);
        ink.alpha = before;
    }

    void board() {
        const RangeBoard& b = h->s.board;
        const float w = 330.0f, line = 34.0f;
        const vec2 at(ink.size.x - kSideMargin - w, std::max(kTopMargin + 110.0f, ink.size.y * 0.5f - 130.0f));
        const std::pair<const char*, std::string> rows[] = {
            {"Damage", b.damage > 0.0f ? number("%.0f", b.damage) : "0"},
            {"Time to kill", b.timeToKill > 0.0f ? number("%.2f s", b.timeToKill) : "none yet"},
            {"Hit rate", b.shots > 0 ? number("%.0f%%", 100.0 * std::min(b.hits, b.shots) / b.shots) + " of " + std::to_string(b.shots) : "no shots yet"},
            {"Distance", b.distance > 0.0f ? number("%.1f m", b.distance) : "0 m"},
            {"Last part", b.part.empty() ? "none yet" : b.part},
        };
        ink.plate(at, {w, 62.0f + line * static_cast<float>(std::size(rows))});
        ink.picture(sign("firing"), at + vec2(18.0f, 14.0f), vec2(30.0f), kCeramic);
        ink.text("Firing lane", at + vec2(58.0f, 14.0f), 24.0f, kCeramic, HudInk::Left, HudInk::Bold);
        float y = at.y + 52.0f;
        for (const auto& [name, value] : rows) {
            ink.text(name, {at.x + 20.0f, y}, 21.0f, kSoft);
            ink.text(value, {at.x + w - 20.0f, y}, 21.0f, kWhite, HudInk::Right, HudInk::Bold);
            y += line;
        }
    }

    void corner() {
        const HudState& s = h->s;
        float y = kTopMargin + (s.area == Area::Raid ? 340.0f : 0.0f); // under the ways out
        if (s.showFps) y += ink.text(number("%.0f fps", s.fps) + number("   %.1f ms", s.frameMs), {ink.size.x - kSideMargin, y}, kSmall, kSoft, HudInk::Right, HudInk::Plain, 0.0f, true).y + 4.0f;
        if (!s.line.empty()) ink.text(s.line, {ink.size.x - kSideMargin, y}, kSmall, kSoft, HudInk::Right, HudInk::Plain, 0.0f, true);
    }

    void noticeLine() {
        const float show = std::min(math::saturate(h->noticeTime / 0.15f), math::saturate((3.5f - h->noticeTime) / 0.6f));
        if (show <= 0.0f || h->notice.empty()) return;
        const float before = std::exchange(ink.alpha, ink.alpha * show);
        const vec2 e = ink.measure(h->notice, 23.0f, HudInk::Plain, 760.0f), at((ink.size.x - e.x) * 0.5f, ink.size.y * 0.14f);
        ink.plate(at - vec2(22.0f, 10.0f), e + vec2(44.0f, 20.0f));
        ink.text(h->notice, {ink.size.x * 0.5f, at.y}, 23.0f, kWhite, HudInk::Middle, HudInk::Plain, 760.0f);
        ink.alpha = before;
    }

    void down(vec2 middle) {
        const float before = std::exchange(ink.alpha, ink.alpha * math::saturate(h->downTime / 0.5f));
        ink.box({0, 0}, ink.size, vec4(0.03f, 0.03f, 0.035f, 0.66f));
        ink.text("You went down", {middle.x, middle.y - 70.0f}, 64.0f, kWhite, HudInk::Middle, HudInk::Bold);
        ink.text("Back to the start of this area in a moment.", {middle.x, middle.y + 20.0f}, 26.0f, kSoft, HudInk::Middle);
        ink.alpha = before;
    }
};

HudKeys HudKeys::of(bool pad, int gadget) {
    HudKeys k;
    if (!pad) return k;
    k = {.pad = true, .reload = "X", .bandage = "Down", .stim = "Hold Down", .use = "Hold X", .gadgets = {}};
    if (gadget >= 0 && gadget < kGadgetCount) k.gadgets[static_cast<size_t>(gadget)] = "Right";
    return k;
}

namespace {
int family = uiFontOf("Inter");

void setFonts(UiTheme& theme, const std::filesystem::path& fonts) {
    const UiFamily& f = kUiFamilies[family];
    theme.font = Font::load((fonts / f.plain).generic_string());
    theme.bold = std::string_view(f.plain) == f.bold ? theme.font : Font::load((fonts / f.bold).generic_string());
}
} // namespace

int uiFont() { return family; }

void selectUiFont(int index, UiContext* ui) {
    family = wrapUiFont(index);
    if (!ui) return; // before the first scene
    UiTheme theme = ui->theme();
    setFonts(theme, "fonts");
    ui->setTheme(theme, false); // keep the individual widget styles
}

void applyUiLook(UiContext& ui, const std::filesystem::path& fonts) {
    ui.setReferenceResolution({1920.0f, 1080.0f}, 0.5f, 1.0f); // see uiScale
    UiTheme theme = ui.theme();
    setFonts(theme, fonts);
    theme.accent = theme.focusRing = color::hex(0xece9e2, 1.0f); // cream; amber is for weak points
    ui.setTheme(theme);
}

void Hud::build(Scene& scene) {
    m = std::make_shared<Impl>();
    m->canvas = &scene.ui().root().add<Impl::Canvas>(*m);
}

void Hud::mark(Mark k) {
    if (m && k != Mark::None) m->aim.mark(k);
}

void Hud::took(const HudFind& find) {
    if (m) m->gear.took(find);
}

void Hud::hurt(float angle, float damage, VestTook vest) {
    if (!m) return;
    m->aim.hurt(angle, damage, vest);
    m->body.hurt(damage, vest);
}

void Hud::update(const HudState& s, float dt) {
    if (!m) return;
    const bool again = !m->started || (s.alive && !m->s.alive); // or back on your feet
    if (again) {
        m->body.start(s);
        m->gear.start(s);
        m->aim.start(s);
    }
    if (again || s.area != m->s.area) m->areaTime = 0.0f;
    m->areaTime += dt;
    m->time += dt;
    m->noticeTime += dt;
    if (!s.notice.empty() && s.notice != m->lastNotice) {
        m->notice = s.notice;
        m->noticeTime = 0.0f;
    }
    m->lastNotice = s.notice;
    m->downTime = s.alive ? 0.0f : m->downTime + dt;
    m->body.update(s, dt);
    m->gear.update(s, dt);
    if (!again) m->aim.turned(std::remainder(s.heading - m->s.heading, kTurn));
    m->aim.update(s, dt);
    m->prompt.update(s.prompt, dt);
    m->s = s;
    m->started = true;
}

const HudState& Hud::state() const {
    static const HudState kNone;
    return m ? m->s : kNone;
}

size_t Hud::finds() const { return m ? m->gear.finds() : 0; }

void Hud::setVisible(bool visible) {
    if (m && m->canvas) m->canvas->setVisible(visible);
}

} // namespace wl
