#include "RaidHud.h"
#include "Fittings.h"
#include "Hud.h"
#include "HudHint.h"
#include "HudTop.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

using hud::kRed, hud::kSmall, hud::kWhite;

namespace {

constexpr float kSays = 5.5f, kSaysLeast = 2.6f; // seconds a line stays; and when others wait
constexpr size_t kMostLines = 4;

std::string shareText(float share) { return std::to_string(static_cast<int>(std::lround(share * 100.0f))) + "%"; }

} // namespace

std::vector<RaidHudState::Busy> busyWith(const HudState& s) {
    std::vector<RaidHudState::Busy> out;
    if (s.screen.y <= 0.0f) return out;
    const float k = uiScale(s.screen);
    const auto add = [&](vec2 from, vec2 to) { out.push_back({from, to}); };
    if (s.prompt.at) { // the card lies to the right of the thing, near the right edge to its left
        const vec2 at = *s.prompt.at;
        const float side = at.x > 0.74f * s.screen.x ? -1.0f : 1.0f, a = at.x - side * 40.0f * k, b = at.x + side * 370.0f * k;
        add({std::min(a, b), at.y - 52.0f * k}, {std::max(a, b), at.y + 52.0f * k});
    }
    return out;
}

void tellBody(RaidHudState& r, const HudState& s) {
    r.aim = s.aimBlend;
    r.body = s.health + s.vest;
    r.busy = busyWith(s);
    r.figure = {s.figureFrom, s.figureTo};
}

std::string wayName(const std::string& name) {
    const size_t comma = name.find(", ");
    if (comma == std::string::npos) return name;
    const std::string place = name.substr(comma + 2);
    const bool plain = place.starts_with("the ") || place.starts_with("Pumphouse") || place.find('\'') != std::string::npos;
    return name.substr(0, comma) + (plain ? " at " : " at the ") + place;
}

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
    HudTop top;
    HudHint hint;
    Canvas* canvas = nullptr;
    RaidSays says;
    std::vector<size_t> near; // the ways out that show
    float time = 0.0f;
    bool started = false, tests = true;
};

// One node over the whole screen that draws everything itself.
struct RaidHud::Impl::Canvas : UiNode {
    explicit Canvas(Impl& owner) : h(&owner) {
        layout.absolute = true;
        setSize(percent(100), percent(100));
        setBlocksInput(false);
    }
    const char* typeName() const override { return "wrackline_raid_hud"; }

    Impl* h;
    HudInk ink;

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        if (!h->started) return;
        ink.begin(ctx, list, paint, h->time);
        const vec2 middle = ink.size * 0.5f;
        if (!h->s.ending.empty()) {
            ink.box({0, 0}, ink.size, vec4(0.03f, 0.03f, 0.035f, 0.35f));
            ink.text(h->s.ending, {middle.x, middle.y - 60.0f}, 64.0f, kWhite, HudInk::Middle, HudInk::Bold);
            return;
        }
        h->top.draw(ink, h->says);
        if (!h->s.error.empty()) {
            const vec2 e = ink.measure(h->s.error, 23.0f, HudInk::Plain, 860.0f);
            const float top = ink.size.y * 0.70f - e.y;
            ink.plate({middle.x - 0.5f * e.x - 22.0f, top - 10.0f}, e + vec2(44.0f, 20.0f));
            ink.text(h->s.error, {middle.x, top}, 23.0f, kWhite, HudInk::Middle, HudInk::Plain, 860.0f);
        }
        h->hint.draw(ink);
        if (h->s.packOpen || !h->tests) return;
        ink.text("Only for trying things out:  T  one minute ahead,  K  hurts you by 50", {middle.x, ink.size.y - 28.0f}, kSmall, kSoft, HudInk::Middle, HudInk::Plain, 0.0f, true);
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

void RaidHud::update(const RaidHudState& told, float dt) {
    if (!m) return;
    RaidHudState s = told;
    if (!s.task && !s.goal.empty()) {
        RaidHudState::Spot where{s.markAngle ? *s.markAngle : (s.markAt.x < 0.5f ? -1.0f : 1.0f) * (s.markAhead ? 0.9f : 2.0f), s.markDistance, 0.0f, {}};
        if (s.markAhead) where.at = s.markAt * told.screen;
        s.task = RaidHudState::Task{s.goalOf.empty() ? "To do" : s.goalOf, s.goal, "", 0, 0, s.mark ? std::optional(where) : std::nullopt, false, s.markAngle.has_value()};
    }
    m->says.update(dt);
    m->near = nearestExits(s.exits, m->near);
    if (!m->started) m->top.start(s);
    m->top.update(s, m->near, dt);
    std::vector<HudHint::Box> busy;
    for (const RaidHudState::Busy& b : s.busy) busy.push_back({b.from, b.to});
    m->hint.update(s.hint, s.packOpen, busy, dt);
    m->time += dt;
    m->s = std::move(s);
    m->started = true;
}

size_t RaidHud::waysShown() const { return m && m->started ? m->top.waysShown() : 0; }

const RaidHudState& RaidHud::state() const {
    static const RaidHudState kNone;
    return m ? m->s : kNone;
}

void RaidHud::setVisible(bool visible) {
    if (m && m->canvas) m->canvas->setVisible(visible);
}

// --- Pages ------------------------------------------------------------------------------------

// What a setting changes, from its numbers.
std::string difficultyText(const DifficultyRules& d, bool dry) {
    char line[128];
    const char* notice = d.noticeTime == 1.0f ? "Machines notice you as usual." : d.noticeTime > 1.0f ? "Machines notice you later." : "Machines notice you sooner.";
    std::snprintf(line, sizeof(line), "%g minutes. %s damage. %s\n", static_cast<double>(d.minutes), d.damageTaken == 1.0f ? "Normal" : shareText(d.damageTaken).c_str(), notice);
    switch (d.whenDown) {
    case WhenDown::KeepAllButLoot: return std::string(line) + "Go down and you lose only what you found.";
    case WhenDown::OneRaidToFetch: return std::string(line) + (dry ? "Your pack waits where you fell for one raid." : "Go down and your pack waits on the wrack line for one raid.");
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
        {"Roll", "Left Alt", "RB"}, {"Kick", "X", "LB + RB"},                 {"Aim, fire", "Right, left mouse", "LT, RT"}, {"Reload", "R", "X"},
        {"Change gun", "1 2 3 or wheel", "Y"},      {"Gun parts", "G", "View, then X on a gun"},   {"Bandage", "H", "D-pad down"},     {"Stim", "J", "Hold D-pad down"},
        {"Throw or place", "Hold 4 5 6, let go", "Hold D-pad right"},
        {"Open, search", "E", "X"},         {"Pick up, use", "E", "Hold X"},      {"Your pack", "Tab", "View"},        {"Map", "M", "Hold View"},        {"Exit guide", "Hold V", "Hold LB"}, {"Swap shoulder", "Q", "D-pad up"}, {"Pause", "Esc", "Start"},
        {"UI font", "L, O back", "None"},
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
            backdrop(*page, actions.dry ? "map/uplands.jpg" : sunk ? "scenes/sunk.jpg" : behind == Behind::Ferry ? "scenes/ferry.jpg" : "scenes/flats.jpg", {behind == Behind::Flats ? 0.62f : 0.0f, 0.5f});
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
    UiPanel& panel = m->begin("WRACKLINE", m->actions.dry ? "Uplands   /   Recover the lab archive and escape before lockdown." : "A raid on " + m->about + ": get in at low water, find things, and get out before the sea is back.", info.error, 1460.0f, Impl::Behind::Flats);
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
        heading(*right, "pack", m->actions.dry ? "Lost pack" : "A lost pack waits on the wrack line");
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
    backdrop(page, m->actions.dry ? "map/uplands.jpg" : "scenes/flats.jpg", {0.62f, 0.5f});
    page.add<Mist>().high = 0.62f;
    shade(page, 0.75f);
    page.setAlign(UiAlign::Start).setJustify(UiJustify::End).setPadding(UiEdges(90.0f, 0.0f, 0.0f, 84.0f)); // down where it is dark
    UiNode& words = page.add<UiNode>();
    words.setGap(12.0f).setWidth(px(760.0f));
    std::string name = m->about;
    if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    wl::title(words, name, 72.0f, kCream);
    // A first raid has no difficulty to choose, so it names none.
    label(words, m->actions.dry ? "Recover the Field Lab archive before lockdown." : goal.empty() ? tide + ". The water is off the ground. Get out before the sea is back." : goal + ".", 24.0f, kCream).setWidth(fill());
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
    UiPanel& panel = m->begin("Paused", m->actions.dry ? "Perimeter countdown paused." : error.empty() ? "The clock and the sea stand still. The raid is saved." : "The clock and the sea stand still.", error, 1220.0f);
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
    if (!info.guns.empty()) line("kit", info.guns, true);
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
    m->actions.dry = info.uplands;
    if (info.first.empty()) {
        // The charts are the buttons. Leave their entire printed extent visible, including the key.
        UiPanel& page = *m->page;
        page.clearChildren();
        m->first = nullptr;
        m->bar = nullptr;
        m->back = m->actions.toTown;
        page.setPadding(UiEdges(0.0f)).setAlign(UiAlign::Center).setJustify(UiJustify::Center);
        UiNode& desk = page.add<UiNode>();
        desk.setSize(percent(100), percent(100)).setPadding(UiEdges(50.0f, 32.0f)).setGap(18.0f);
        desk.style.normal.background = desk.style.hover.background = color::hex(0x10191e, 0.98f);
        UiNode& header = desk.add<UiNode>();
        header.row().setAlign(UiAlign::Center).setGap(22.0f);
        wl::title(header, "Choose a destination", 44.0f, kWhite);
        header.add<UiNode>().setWidth(fill());
        // Keep the workshop intelligence available without covering either chart by default.
        if (!info.forecast.empty() || !info.word.empty() || !info.patrols.empty()) {
            std::string report;
            for (const auto& line : info.word) report += line + "\n";
            for (const auto& [name, time] : info.forecast) report += name + (time.empty() ? "" : "   " + time) + "\n";
            report += info.patrols;
            label(header, info.uplands ? "Gate times" : "Field report", 21.0f, kSoft)
                .setTooltip(report).setBlocksInput(true);
        }
        label(header, "RAID  " + std::to_string(info.raid), 22.0f, kSoft, true);
        if (!info.error.empty()) label(desk, info.error, 22.0f, kRed, true).setWidth(fill());

        UiNode& maps = desk.add<UiNode>();
        maps.setHeight(fill()).setGap(22.0f);
        const bool portrait = m->ui->size().x < m->ui->size().y;
        if (!portrait) maps.row();
        UiButton* focus = nullptr;
        for (bool hills : {false, true}) {
            const bool selected = hills == info.uplands;
            UiButton& tile = maps.add<UiButton>();
            tile.setId(hills ? "out_uplands" : "out_flats");
            tile.setSize(fill(), fill()).setPadding(UiEdges(12.0f)).setGap(10.0f);
            tile.style.image = {};
            flat(tile, color::hex(0x1a272e, 1.0f), 4.0f);
            tile.style.normal.border = color::hex(0x3a4a53, 1.0f);
            tile.style.normal.borderWidth = 1.0f;
            tile.style.hover = tile.style.normal;
            tile.style.hover.background = color::hex(0x273b46, 1.0f);
            tile.style.pressed = tile.style.focused = tile.style.hover;
            tile.style.focused.border = kCream;
            tile.style.focused.borderWidth = 3.0f;
            if (selected) {
                tile.style.normal.border = tile.style.hover.border = tile.style.focused.border = kPlayer;
                tile.style.normal.borderWidth = tile.style.hover.borderWidth = tile.style.focused.borderWidth = 4.0f;
            }
            UiNode& band = tile.add<UiNode>();
            band.row().setAlign(UiAlign::Center).setPadding(UiEdges(8.0f, 3.0f)).setGap(10.0f);
            label(band, hills ? "Uplands" : "Long Flats", 32.0f, kWhite, true);
            band.add<UiNode>().setWidth(fill());
            if (selected) label(band, "SELECTED", 19.0f, kPlayer, true);
            Picture& chart = picture(tile, art(hills ? "map/uplands.jpg" : "map/flats.jpg"), vec2(0.0f));
            chart.setSize(fill(), fill());
            if (!selected) chart.tint = vec4(0.74f, 0.78f, 0.80f, 1.0f);
            label(tile, hills ? "Recover the lab archive and escape before lockdown."
                              : "Salvage the coast and escape the rising tide.", 22.0f, kCream).setWidth(fill());
            tile.onClick([self, selected, hills] {
                if (!selected && self->actions.destination) self->actions.destination(hills);
            });
            if (selected && from == RaidOutFocus::Destination) focus = &tile;
        }

        if (!info.uplands && !info.boats.empty()) {
            UiNode& row = desk.add<UiNode>();
            row.row().setGap(12.0f).setAlign(UiAlign::Center);
            label(row, "Boat pickup", 21.0f, kSoft);
            for (size_t i = 0; i < info.boats.size(); ++i) {
                const auto& name = info.boats[i];
                const auto comma = name.find(", ");
                const bool on = name == info.boat;
                UiButton& b = button(row, comma == std::string::npos ? name : name.substr(comma + 2), "", "", false, on);
                b.setWidth(fill()).setId("out_boat_" + std::to_string(i));
                b.onClick([self, name] { self->actions.boat(name); });
                if (from == RaidOutFocus::Boat && on) focus = &b;
            }
        }
        if (!info.pack.empty()) label(desk, "Lost pack    " + info.packNote, 20.0f, kCream).setWidth(fill());
        UiNode& foot = desk.add<UiNode>();
        foot.row().setGap(18.0f).setAlign(UiAlign::Center);
        UiButton& back = button(foot, "Back", "", "staithe");
        back.setId("out_back");
        back.onClick([self] { self->actions.toTown(); });
        label(foot, (info.freeKit ? "Free kit    " : "") + info.load, 21.0f, kSoft).setWidth(fill());
        UiButton& go = button(foot, info.uplands ? "Deploy to Uplands" : "Deploy to Long Flats", "", "raid", true);
        go.setId("out_go");
        go.onClick([self] { self->actions.goOut(); });
        return m->show(focus ? *focus : go);
    }

    // The introductory raids have a fixed location and their own objectives.
    UiPanel& panel = m->begin(info.first, "Raid " + std::to_string(info.number) + " of the first four",
                              info.error, 1300.0f, Impl::Behind::Flats);
    m->back = m->actions.toTown;
    auto [left, right] = Impl::columns(panel, 1.2f, 1.0f);
    label(*left, info.about, 25.0f, kWhite).setWidth(fill()).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 8.0f));
    heading(*left, "raid", "What to do");
    for (size_t i = 0; i < info.goals.size(); ++i) {
        UiNode& row = left->add<UiNode>();
        row.row();
        if (info.goals.size() > 1) label(row, std::to_string(i + 1) + ".", 22.0f, kSoft).setWidth(px(28.0f)); // so the lines begin below each other
        label(row, info.goals[i], 22.0f, kWhite).setWidth(fill());
    }
    heading(*left, "kit", info.lent ? "The town lends you" : info.freeKit ? "You take the free kit" : "You take").setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
    label(*left, joined(info.take) + (info.lent ? ". What is yours stays safe at home." : info.freeKit ? ". Never lost. Pack your own things on the page Storage." : "."), 20.0f, kWhite).setWidth(fill());
    pictures(*left, info.take, 11);
    if (!info.load.empty()) label(*left, info.load, 20.0f, kSoft).setWidth(fill());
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
