// Almost no interface (board 09), and what there is belongs to the hill: paper, wood and
// leather with small painted pictures (OrchardUi). The date and a little window with the sun
// crossing it top-left, what you carry top-right, a prompt only when something can be used, a
// strip of paper for what you read and notice, and the tool belt, which slips away after a
// few seconds. The pages (title, Mabry's note, the morning) and the almanac are paper too.
#include "Orchard.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ho {

namespace {

using ink::kCream;
using ink::kFaded;
using ink::kInk;
using ink::kPencil;

constexpr vec2 kWindow{150.0f, 62.0f}; // the little window on the hill beside the date
constexpr vec2 kBook{1300.0f, 840.0f};

std::string clockText(float hours) {
    const int h = static_cast<int>(hours) % 24, m = static_cast<int>((hours - std::floor(hours)) * 60.0f) / 10 * 10;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d:%02d", h, m);
    return buf;
}

std::string dayText(const Calendar& c) { return std::string(seasonName(c.season())) + ", day " + std::to_string(c.dayOfSeason()); }

std::string seasonPicture(Season s) {
    constexpr std::array<const char*, 4> names{"season_spring", "season_summer", "season_autumn", "season_winter"};
    return names[static_cast<size_t>(s)];
}

// The sky in the little window, by the hour.
vec4 skyColour(float hour) {
    struct Key {
        float hour;
        vec4 colour;
    };
    static const std::array<Key, 8> keys{{{5.0f, color::hex(0xeec3b4, 1.0f)},
                                          {7.5f, color::hex(0xf6e3c2, 1.0f)},
                                          {11.0f, color::hex(0xb9d8e2, 1.0f)},
                                          {15.5f, color::hex(0xcfe0d8, 1.0f)},
                                          {17.0f, color::hex(0xf5dfae, 1.0f)},
                                          {19.0f, color::hex(0xf0b27a, 1.0f)},
                                          {20.5f, color::hex(0x8f7a99, 1.0f)},
                                          {22.0f, color::hex(0x3e4a6a, 1.0f)}}};
    if (hour <= keys.front().hour) return keys.front().colour;
    for (size_t i = 1; i < keys.size(); ++i)
        if (hour < keys[i].hour)
            return glm::mix(keys[i - 1].colour, keys[i].colour, (hour - keys[i - 1].hour) / (keys[i].hour - keys[i - 1].hour));
    return keys.back().colour;
}

// Fades a node in or out when it should change.
void reveal(UiNode& n, bool on, UiTransition t = UiTransition::Fade) {
    if (on == n.shown()) return;
    if (on) n.show(t, 0.25f);
    else n.hide(t, 0.35f);
}

void setText(UiLabel& l, std::string text) {
    if (l.text() != text) l.setText(std::move(text));
}

UiNode& rowOf(UiNode& parent, float gap) {
    UiNode& r = parent.add<UiNode>();
    r.row().setGap(gap).setAlign(UiAlign::Center);
    return r;
}

} // namespace

void OrchardScene::buildHud() {
    UiContext& u = ui();
    u.setReferenceResolution({1920, 1080}, 1.0f);
    m_art.load(app().renderer());
    u.setTheme(m_art.theme(sound("ui/ui_hover"), sound("ui/ui_click_01")));
    UiNode& root = u.root();
    HudNodes& h = m_hud;

    // The dark of a night's sleep. A node, not a screen fade, so the morning page lies on it.
    h.night = &root.add<UiNode>();
    h.night->anchorTo(anchor::TopLeft).setSize(percent(100.0f), percent(100.0f));

    // A soft dot in the centre.
    h.reticle = &root.add<UiNode>();
    h.reticle->anchorTo(anchor::Center);

    // Top-left: the season, the date, and the hill with the sun going over it.
    h.date = &root.add<UiNode>();
    m_art.dress(*h.date, Skin::Tag);
    h.date->anchorTo(anchor::TopLeft, {44, 20}).row().setGap(22.0f).setAlign(UiAlign::Center);
    h.date->layout.padding.left = 74.0f;
    h.season = &m_art.draw(*h.date, "season_spring", {92, 92});
    h.season->anchorTo(anchor::Left, {-100, 0});
    UiNode& words = h.date->add<UiNode>();
    h.day = &m_art.write(words, Hand::Bold, "", 28.0f);
    h.time = &m_art.write(words, Hand::Print, "", 21.0f, kFaded);
    h.day->wrap = h.time->wrap = false;
    h.sky = &h.date->add<UiNode>();
    h.sky->setSize(px(kWindow.x), px(kWindow.y));
    h.sky->style.radius = 14.0f;
    h.sun = &m_art.draw(*h.sky, "sun", {34, 34});
    h.moon = &m_art.draw(*h.sky, "moon", {28, 28});
    m_art.draw(*h.sky, "day_hills", {kWindow.x, 41}).anchorTo(anchor::Bottom);
    UiNode& frame = h.sky->add<UiNode>();
    frame.anchorTo(anchor::TopLeft).setSize(percent(100.0f), percent(100.0f));
    frame.style.radius = 14.0f;
    for (UiVisual* v : {&frame.style.normal, &frame.style.hover}) {
        v->border = kInk;
        v->borderWidth = 2.5f;
    }

    // Top-right: the can and its water, the basket, the crates.
    h.carry = &root.add<UiNode>();
    m_art.dress(*h.carry, Skin::Tag);
    h.carry->anchorTo(anchor::TopRight, {-24, 20}).row().setGap(26.0f).setAlign(UiAlign::Center);
    h.can = &rowOf(*h.carry, 3.0f);
    m_art.draw(*h.can, "tool_can", {52, 52}).setMargin(UiEdges(0.0f, 0.0f, 6.0f, 0.0f));
    for (UiImage*& d : h.drops) d = &m_art.draw(*h.can, "drop", {22, 22});
    h.basket = &rowOf(*h.carry, 10.0f);
    m_art.draw(*h.basket, "basket", {52, 52});
    h.basketCount = &m_art.write(*h.basket, Hand::Bold, "", 28.0f);
    h.crates = &rowOf(*h.carry, 10.0f);
    m_art.draw(*h.crates, "crate", {52, 52});
    h.crateCount = &m_art.write(*h.crates, Hand::Bold, "", 28.0f);
    h.basketCount->wrap = h.crateCount->wrap = false;

    // Under the middle: the caption and the prompts, clear of the belt.
    UiNode& middle = root.add<UiNode>();
    middle.anchorTo(anchor::Bottom, {0, -186}).setGap(12.0f).setAlign(UiAlign::Center);
    h.caption = &middle.add<UiNode>();
    m_art.dress(*h.caption, Skin::Strip);
    h.caption->layout.maxSize.x = 1040.0f;
    h.captionText = &m_art.write(*h.caption, Hand::Voice, "", 29.0f);
    h.captionText->setAlign(TextAlign::Center);
    h.caption->setVisible(false);
    h.prompts = &middle.add<UiNode>();
    m_art.dress(*h.prompts, Skin::Tag);
    h.prompts->row().setGap(34.0f).setAlign(UiAlign::Center).setPadding(UiEdges(28.0f, 16.0f, 28.0f, 20.0f));
    for (HudNodes::Prompt& p : h.prompt) {
        p.box = &rowOf(*h.prompts, 10.0f);
        p.mouse = &m_art.draw(*p.box, "mouse_left", {38, 38});
        p.key = &m_art.key(*p.box, "E");
        p.text = &m_art.write(*p.box, Hand::Print, "", 25.0f);
        p.text->wrap = false;
    }
    h.prompts->setVisible(false);

    // The tool belt.
    h.belt = &root.add<UiNode>();
    m_art.dress(*h.belt, Skin::Belt);
    h.belt->anchorTo(anchor::Bottom, {0, -14}).row().setGap(14.0f);
    const std::array<std::pair<const char*, const char*>, 3> tools{
        {{"tool_hands", "Hands"}, {"tool_shears", "Shears"}, {"tool_can", "Can"}}};
    for (size_t i = 0; i < tools.size(); ++i) {
        HudNodes::Slot& s = h.slots[i];
        s.box = &h.belt->add<UiNode>();
        s.box->setAlign(UiAlign::Center).setGap(2.0f);
        UiNode& pocket = s.box->add<UiNode>();
        m_art.dress(pocket, Skin::Pocket);
        pocket.setSize(px(88.0f), px(84.0f));
        s.patch = &pocket.add<UiNode>();
        m_art.dress(*s.patch, Skin::Patch);
        s.patch->anchorTo(anchor::Center).setSize(px(92.0f), px(92.0f));
        s.icon = &m_art.draw(pocket, tools[i].first, {66, 66});
        s.icon->anchorTo(anchor::Center);
        s.name = &m_art.write(*s.box, Hand::Bold, std::to_string(i + 1) + "  " + tools[i].second, 20.0f, kCream);
        s.name->wrap = false;
    }

    // The almanac (J): an open book. Today on the left; on the right your own notes, in your
    // own hand, and the sketches among them.
    UiPanel& book = root.add<UiPanel>();
    m_art.dress(book, Skin::Page);
    book.style.image = m_art.picture("book");
    book.style.imageSlice = vec4(0.0f);
    book.anchorTo(anchor::Center).setSize(px(kBook.x), px(kBook.y)).setPadding(UiEdges(0.0f));
    book.setModal(true);
    UiNode& left = book.add<UiNode>();
    left.anchorTo(anchor::TopLeft, {96, 74}).setSize(px(480.0f), px(690.0f)).setGap(8.0f).setAlign(UiAlign::Center);
    m_art.write(left, Hand::Title, "Almanac", 64.0f);
    m_art.draw(left, "sprig", {360, 54});
    h.bookSeason = &m_art.draw(left, "season_spring", {104, 104});
    h.bookSeason->setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
    h.bookDate = &m_art.write(left, Hand::Yours, "", 32.0f);
    h.bookDate->setAlign(TextAlign::Center);
    m_art.draw(left, "pressed_flower", {168, 269}).anchorTo(anchor::BottomLeft, {24, 0});
    h.bookBurr = &left.add<UiNode>();
    h.bookBurr->anchorTo(anchor::BottomRight, {-36, -26}).setAlign(UiAlign::Center).setGap(4.0f);
    m_art.draw(*h.bookBurr, "burr", {124, 124});
    m_art.write(*h.bookBurr, Hand::Yours, "Burr", 30.0f);
    UiNode& right = book.add<UiNode>();
    right.anchorTo(anchor::TopRight, {-90, 84}).setSize(px(500.0f), px(690.0f)).setGap(12.0f);
    h.bookNotes = &right.add<UiScrollView>();
    h.bookNotes->setWidth(fill()).setHeight(fill()).setGap(8.0f).setPadding(UiEdges(0.0f, 0.0f, 18.0f, 0.0f));
    UiNode& close = rowOf(right, 10.0f);
    close.setJustify(UiJustify::End);
    m_art.key(close, "J");
    m_art.write(close, Hand::Print, "Close", 22.0f, kFaded).wrap = false;
    book.onBack([this] {
        openAlmanac(false);
        return true;
    });
    book.setVisible(false);
    m_almanacPanel = &book;
}

void OrchardScene::openAlmanac(bool open) {
    if (!m_almanacPanel) return;
    m_inputLocked = open;
    if (!open) {
        m_almanacPanel->hide(UiTransition::SlideDown, 0.18f);
        playRealUi(takes("sfx/sfx_page_turn", 2), 0.5f);
        if (m_playing && m_opt.shot < 0) app().window().setRelativeMouse(true);
        return;
    }
    m_hud.bookSeason->texture = m_art.picture(seasonPicture(m_cal.season()));
    m_hud.bookDate->setText(dayText(m_cal) + "\nYear " + std::to_string(m_cal.year()));
    m_hud.bookBurr->setVisible(m_burrMode == BurrMode::Follow || m_burrMode == BurrMode::Sleep);

    // Newest day first.
    UiScrollView& notes = *m_hud.bookNotes;
    notes.clearChildren();
    notes.setScroll(0.0f);
    int lastDay = -1;
    for (auto it = m_almanac.rbegin(); it != m_almanac.rend(); ++it) {
        if (it->day != lastDay) {
            Calendar c;
            c.day = it->day;
            UiNode& head = rowOf(notes, 10.0f);
            head.setMargin(UiEdges(0.0f, lastDay < 0 ? 0.0f : 16.0f, 0.0f, 0.0f));
            m_art.draw(head, seasonPicture(c.season()), {40, 40});
            m_art.write(head, Hand::Bold, dayText(c) + ", year " + std::to_string(c.year()), 25.0f).wrap = false;
            lastDay = it->day;
        }
        std::string line = it->text;
        if (it->sketch) {
            // Sketches carry no label or counter: they are just drawn in pencil.
            if (line.rfind("[sketch] ", 0) == 0) line = line.substr(9);
            const char* drawing = line.find("hand flat") != std::string::npos   ? "sketch_hand"
                                  : line.find("a bird on it") != std::string::npos ? "sketch_bird"
                                  : line.find("skep") != std::string::npos         ? "sketch_skep"
                                                                                   : nullptr;
            UiNode& sketch = notes.add<UiNode>();
            sketch.setAlign(UiAlign::Center).setMargin(UiEdges(0.0f, 6.0f));
            if (drawing) m_art.draw(sketch, drawing, {294, 182}).tint = vec4(0.66f, 0.62f, 0.58f, 1.0f);
            m_art.write(sketch, Hand::Yours, line, 21.0f, kPencil).setAlign(TextAlign::Center);
        } else {
            m_art.write(notes, Hand::Yours, line, 26.0f);
        }
    }
    if (m_almanac.empty()) m_art.write(notes, Hand::Yours, "Nothing written yet.", 26.0f, kPencil);
    m_almanacPanel->show(UiTransition::SlideUp, 0.25f);
    ui().focusFirst();
    app().window().setRelativeMouse(false);
    playRealUi({sound("ui/ui_almanac_open")}, 0.8f);
}

UiPanel& OrchardScene::openPage(float width) {
    if (m_page) m_page->remove();
    m_inputLocked = true;
    app().window().setRelativeMouse(false);
    UiPanel& page = ui().root().add<UiPanel>();
    m_art.dress(page, Skin::Page);
    page.anchorTo(anchor::Center).setWidth(px(width)).setGap(16.0f).setAlign(UiAlign::Center);
    page.setModal(true);
    m_page = &page;
    return page;
}

void OrchardScene::finishPage(UiPanel& page, const std::string& go) {
    UiButton& button = m_art.button(page, go);
    button.setMargin(UiEdges(0.0f, 12.0f, 0.0f, 0.0f));
    auto done = [this] {
        if (!m_page) return;
        m_page->remove();
        m_page = nullptr;
        m_inputLocked = false;
        if (m_playing && m_opt.shot < 0) app().window().setRelativeMouse(true);
        if (m_pageDone) {
            auto fn = std::move(m_pageDone);
            m_pageDone = nullptr;
            fn();
        }
    };
    button.onClick(done);
    page.onBack([done] {
        done();
        return true;
    });
    page.show(UiTransition::SlideUp, 0.35f);
    ui().focusFirst();
}

// The morning: what the night changed, under the season's picture.
void OrchardScene::showPage(std::string title, std::vector<std::string> lines) {
    UiPanel& page = openPage(900.0f);
    m_art.draw(page, seasonPicture(m_cal.season()), {108, 108});
    m_art.write(page, Hand::Title, title, 44.0f).setAlign(TextAlign::Center);
    m_art.draw(page, "sprig", {360, 54});
    for (const std::string& l : lines) m_art.write(page, Hand::Yours, l, 29.0f).setAlign(TextAlign::Center).setWidth(fill());
    if (m_burrMode == BurrMode::Follow || m_burrMode == BurrMode::Sleep)
        m_art.draw(page, "burr", {104, 104}).anchorTo(anchor::BottomRight, {-4, 0});
    finishPage(page, "Start the day");
}

void OrchardScene::showNote() {
    // Day 1: Mabry's note on the house door, the shears hanging beside it.
    setFlag("note");
    m_hasShears = true;
    m_tool = Tool::Shears;
    m_beltShown = 5.0f;
    setShown(m_doorShears, false);
    playRealUi({sound("sfx/sfx_letter_open")}, 0.8f);
    addNote("Took the shears from the house door. There was a note pinned beside them, in Mabry's hand.");
    UiPanel& page = openPage(860.0f);
    page.setGap(18.0f);
    m_art.draw(page, "tack", {44, 48}).anchorTo(anchor::Top, {0, -46});
    for (const char* l : {"Whoever you are: the third tree in the row has been let go. Open it up before the buds break.",
                          "The young one by the trough is always the first to go thirsty. The can is there for it.",
                          "Burr eats at six. He'll come round. He always does."})
        m_art.write(page, Hand::Mabry, l, 39.0f).setWidth(fill());
    m_art.write(page, Hand::Mabry, "M. H.", 46.0f).setAlign(TextAlign::Right).setWidth(fill());
    finishPage(page, "Take the shears");
}

void OrchardScene::showTitle(bool hasSave) {
    m_inputLocked = true;
    app().window().setRelativeMouse(false);
    while (m_cal.clockHours() < 18.0f) m_cal.seconds += 1.0f; // evening light; starting or loading a game sets the clock
    // The page lies between two boughs in blossom, with the hill behind it.
    UiPanel& screen = ui().root().add<UiPanel>();
    screen.style = UiStyle{};
    screen.anchorTo(anchor::TopLeft).setSize(percent(100.0f), percent(100.0f));
    screen.setModal(true);
    UiPanel& page = screen.add<UiPanel>();
    m_art.dress(page, Skin::Page);
    page.anchorTo(anchor::Center, {0, 40}).setWidth(px(1020.0f)).setGap(12.0f).setAlign(UiAlign::Center);
    m_art.draw(screen, "branch_left", {780, 537}).anchorTo(anchor::TopLeft);
    m_art.draw(screen, "branch_right", {560, 455}).anchorTo(anchor::TopRight);
    m_art.write(page, Hand::Title, "Hollow Orchard", 96.0f).setAlign(TextAlign::Center).setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
    m_art.write(page, Hand::Voice, "Climb the hill. Tend what you find.", 31.0f, kFaded).setAlign(TextAlign::Center);
    m_art.draw(page, "sprig", {420, 63});
    UiNode& buttons = rowOf(page, 14.0f);
    if (hasSave) {
        m_art.button(buttons, "Continue").onClick([this] {
            m_inputLocked = false;
            startGame(true);
        });
    }
    m_art.button(buttons, hasSave ? "Begin again" : "Begin").onClick([this] {
        m_inputLocked = false;
        startGame(false);
    });
    m_art.button(buttons, "Settings").onClick([this] { openMenu(MenuPage::Settings); });
    m_art.button(buttons, "Quit").onClick([this] { app().quit(); });

    const auto helpRow = [&](float above) -> UiNode& {
        UiNode& r = rowOf(page, 26.0f);
        r.setMargin(UiEdges(0.0f, above, 0.0f, 0.0f));
        return r;
    };
    const auto hint = [&](UiNode& to, const char* mouse, const char* key, const char* what) {
        UiNode& r = rowOf(to, 8.0f);
        if (mouse) m_art.draw(r, mouse, {36, 36});
        if (key) m_art.key(r, key);
        m_art.write(r, Hand::Print, what, 21.0f, kFaded).wrap = false;
    };
    UiNode& hands = helpRow(18.0f);
    hint(hands, nullptr, "W A S D", "walk");
    hint(hands, "mouse_left", nullptr, "use");
    hint(hands, "mouse_right", nullptr, "hold to look closer");
    UiNode& keys = helpRow(0.0f);
    hint(keys, nullptr, "E", "interact");
    hint(keys, nullptr, "1-3", "tools");
    hint(keys, nullptr, "J", "almanac");
    hint(keys, nullptr, "Esc", "menu");
    m_page = &screen;
    ui().focusFirst();
}

void OrchardScene::updateHud(float dt) {
    HudNodes& h = m_hud;
    if (!h.date) return;
    // Fit 16:9: wider windows follow the height, narrower ones the width, so nothing runs off.
    const vec2 window(app().window().width(), app().window().height());
    if (!ui().captured()) m_uiScale = m_settings.interfaceScale(); // not under a slider being dragged
    ui().setReferenceResolution(vec2(1920, 1080) / m_uiScale, window.x * 9.0f > window.y * 16.0f ? 1.0f : 0.0f);
    const bool show = m_playing && !m_sleeping && (m_opt.shot < 0 || m_opt.shotHud);

    h.night->setVisible(m_dayFade > 0.0f);
    h.night->style.normal.background = h.night->style.hover.background = vec4(0.085f, 0.065f, 0.095f, m_dayFade);

    // The dot is warmer when it is on something you can use.
    const bool live = m_aim != AimThing::None && m_aimDist < 3.0f;
    h.reticle->setVisible(show && !m_inputLocked && m_opt.shot < 0);
    h.reticle->setSize(px(live ? 11.0f : 8.0f), px(live ? 11.0f : 8.0f));
    h.reticle->style.radius = 5.5f;
    h.reticle->style.normal.background = live ? color::hex(0xffdf9c, 0.95f) : color::hex(0xfdf6e6, 0.6f);
    h.reticle->style.normal.border = color::hex(0x3a2a1f, live ? 0.7f : 0.3f);
    h.reticle->style.normal.borderWidth = 1.5f;

    // The date and the window on the hill.
    const float hour = m_cal.clockHours();
    h.date->setVisible(show && !app().debugOverlayVisible()); // the F3 stats go in the same corner
    h.season->texture = m_art.picture(seasonPicture(m_cal.season()));
    setText(*h.day, dayText(m_cal));
    setText(*h.time, "Year " + std::to_string(m_cal.year()) + "  ·  " + clockText(hour));
    h.sky->style.normal.background = h.sky->style.hover.background = skyColour(hour);
    const float across = (hour - 5.0f) / 16.0f; // the sun is up from dawn to nightfall
    h.sun->setVisible(across < 1.0f);
    h.sun->anchorTo(anchor::TopLeft, {8.0f + across * (kWindow.x - 50.0f), 32.0f - 30.0f * std::sin(across * glm::pi<float>())});
    h.moon->setVisible(across >= 1.0f);
    h.moon->anchorTo(anchor::TopLeft, {24.0f + (across - 1.0f) * 260.0f, 5.0f});

    // What you carry.
    h.carry->setVisible(show && (m_basket > 0 || m_hasCan || m_crates > 0));
    h.can->setVisible(m_hasCan);
    const int marks = static_cast<int>(std::ceil(m_canWater * 4.0f - 0.01f));
    for (int i = 0; i < 4; ++i) h.drops[static_cast<size_t>(i)]->texture = m_art.picture(i < marks ? "drop" : "drop_empty");
    h.basket->setVisible(m_basket > 0);
    setText(*h.basketCount, std::to_string(m_basket) + "<size=70%> of 30</size>");
    h.crates->setVisible(m_crates > 0);
    setText(*h.crateCount, std::to_string(m_crates));

    // The caption. Its words stay while the paper fades.
    m_captionTime = std::max(0.0f, m_captionTime - dt);
    const bool speaking = m_captionTime > 0.0f && !m_captionText.empty();
    if (speaking) setText(*h.captionText, m_captionText);
    if (show) reveal(*h.caption, speaking);
    else h.caption->setVisible(false);

    // Prompts: only when something can be used.
    struct Offer {
        const char* mouse = nullptr;
        const char* text = nullptr;
    };
    Offer use, look;
    const bool inReach = m_aimDist <= 2.9f;
    constexpr const char* kLeft = "mouse_left";
    switch (m_aim) {
    case AimThing::Limb:
    case AimThing::Sapling:
        if (m_tool == Tool::Shears && inReach) use = {kLeft, m_cutHeld ? "Release to cut" : "Hold to prune"};
        else if (m_tool == Tool::Can && inReach) use = m_canWater > 0.0f ? Offer{kLeft, "Hold to water"} : Offer{"drop_empty", "The can is empty"};
        break;
    case AimThing::Fruit:
        if (m_tool == Tool::Hands && inReach) use = {kLeft, "Pick"};
        else if (m_tool == Tool::Can && inReach) use = {kLeft, "Hold to water"};
        break;
    case AimThing::Door: use.text = !flag("note") ? "Read the note" : m_cal.evening() ? "Sleep" : nullptr; break;
    case AimThing::Trough: use.text = m_hasCan ? "Fill the can" : "Take the can"; break;
    case AimThing::Crate: use.text = m_basket > 0 ? "Empty the basket" : nullptr; break;
    case AimThing::Gate: use.text = "Try the gate"; break;
    case AimThing::Burr: use.text = m_burrMode == BurrMode::Follow ? "Pat Burr" : nullptr; break;
    default: break;
    }
    if (m_aim != AimThing::None && m_aim != AimThing::Door && m_aim != AimThing::Trough && m_aim != AimThing::Crate)
        look = {"mouse_right", "Hold to look closer"};
    if (m_inspecting) {
        use = {};
        look = {"mouse_right", m_inspectKey.empty() || m_inspectNoted ? nullptr : "Studying..."};
    }
    const std::array<Offer, 2> offers{use, look};
    for (size_t i = 0; i < offers.size(); ++i) {
        const HudNodes::Prompt& p = h.prompt[i];
        p.box->setVisible(offers[i].text != nullptr);
        if (!offers[i].text) continue;
        p.mouse->setVisible(offers[i].mouse != nullptr);
        p.key->setVisible(offers[i].mouse == nullptr); // everything else is E
        if (offers[i].mouse) p.mouse->texture = m_art.picture(offers[i].mouse);
        setText(*p.text, offers[i].text);
    }
    h.prompts->setVisible(show && (use.text || look.text));

    // Tool belt: slips away a few seconds after the last change.
    m_beltShown = std::max(0.0f, m_beltShown - dt);
    if (show) reveal(*h.belt, m_beltShown > 0.0f, UiTransition::SlideDown);
    else h.belt->setVisible(false);
    const std::array<Tool, 3> tools{Tool::Hands, Tool::Shears, Tool::Can};
    const std::array<bool, 3> owned{true, m_hasShears, m_hasCan};
    for (size_t i = 0; i < 3; ++i) {
        const HudNodes::Slot& s = h.slots[i];
        const bool held = m_tool == tools[i];
        s.box->setVisible(owned[i]);
        s.patch->setVisible(held);
        s.icon->scale = held ? 1.12f : 0.95f;
        s.name->opacity = held ? 1.0f : 0.75f;
    }
}

} // namespace ho
