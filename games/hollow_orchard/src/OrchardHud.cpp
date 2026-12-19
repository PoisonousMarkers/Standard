// Almost no interface (board 09): the date and time top-left, the basket top-right, a
// context prompt only when something can be used, a caption for what you read and study,
// and the tool belt, which fades after a few seconds. Pages (the title, Mabry's note, the
// morning page turn) and the almanac are paper.
#include "Orchard.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>

namespace ho {

namespace {

const vec4 kInk = color::hex(0x3a2a1f, 1.0f);
const vec4 kPencil = color::hex(0x6e6a63, 1.0f);
const vec4 kPaper = color::hex(0xf3e9d2, 0.97f);
const vec4 kCream = color::hex(0xf6efe0, 1.0f);
const vec4 kShade = vec4(0.11f, 0.12f, 0.15f, 0.38f);

void panelStyle(UiNode& n, vec4 background, float radius = 10.0f) {
    n.style.normal.background = background;
    n.style.hover.background = background;
    n.style.radius = radius;
    n.style.shadowColor = vec4(0.0f, 0.0f, 0.0f, background.a > 0.9f ? 0.35f : 0.0f);
    n.style.shadowBlur = 18.0f;
}

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false) {
    UiLabel& l = parent.add<UiLabel>(text);
    l.setFontSize(size).setColor(colour);
    l.style.bold = bold;
    return l;
}

UiButton& paperButton(UiNode& parent, const std::string& text) {
    UiButton& b = parent.add<UiButton>(text);
    b.style.fontSize = 26.0f;
    b.style.radius = 6.0f;
    b.style.normal.background = color::hex(0xe2d3b0, 1.0f);
    b.style.normal.text = kInk;
    b.style.normal.border = color::hex(0x8a7556, 1.0f);
    b.style.normal.borderWidth = 1.5f;
    b.style.hover = b.style.normal;
    b.style.hover.background = color::hex(0xecdfbf, 1.0f);
    b.style.focused = b.style.hover;
    b.style.focused.border = kInk;
    b.style.pressed = b.style.hover;
    b.style.pressed.scale = 0.97f;
    b.setPadding(UiEdges(28.0f, 10.0f));
    return b;
}

std::string clockText(float hours) {
    const int h = static_cast<int>(hours) % 24, m = static_cast<int>((hours - std::floor(hours)) * 60.0f) / 10 * 10;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d:%02d", h, m);
    return buf;
}

} // namespace

void OrchardScene::buildHud() {
    UiContext& u = ui();
    u.setReferenceResolution({1920, 1080}, 0.5f);
    UiTheme theme = UiTheme::dark();
    theme.font = Font::load("fonts/CrimsonText-Regular.ttf");
    theme.bold = Font::load("fonts/CrimsonText-SemiBold.ttf");
    theme.accent = color::hex(0xb87333, 1.0f);
    u.setTheme(theme);
    UiNode& root = u.root();

    // Top-left: season, day, year and the time.
    UiPanel& date = root.add<UiPanel>();
    date.anchorTo(anchor::TopLeft, {28, 24}).setPadding(UiEdges(18.0f, 8.0f));
    panelStyle(date, kShade);
    m_hudDate = &label(date, "", 30.0f, kCream);
    m_hudTop = &date;
    // Top-right: what you carry.
    UiPanel& carry = root.add<UiPanel>();
    carry.anchorTo(anchor::TopRight, {-28, 24}).setPadding(UiEdges(18.0f, 8.0f));
    panelStyle(carry, kShade);
    m_hudBasket = &label(carry, "", 26.0f, kCream);
    m_hudLetters = m_hudBasket;
    // Bottom: caption, prompt, tool belt.
    UiNode& bottom = root.add<UiNode>();
    bottom.anchorTo(anchor::Bottom, {0, -26}).setGap(10.0f).setAlign(UiAlign::Center);
    UiPanel& captionPanel = bottom.add<UiPanel>();
    captionPanel.setPadding(UiEdges(22.0f, 10.0f)).setWidth(px(980.0f));
    panelStyle(captionPanel, kShade);
    m_hudCaption = &label(captionPanel, "", 28.0f, kCream);
    m_hudCaption->setAlign(TextAlign::Center);
    m_hudPrompt = &label(bottom, "", 24.0f, kCream);
    m_hudPrompt->setAlign(TextAlign::Center);
    UiPanel& belt = bottom.add<UiPanel>();
    belt.row().setGap(8.0f).setPadding(UiEdges(10.0f, 6.0f));
    panelStyle(belt, kShade);
    for (const char* name : {"1  Hands", "2  Shears", "3  Can"}) {
        UiLabel& slot = label(belt, name, 24.0f, kCream);
        slot.setPadding(UiEdges(14.0f, 4.0f));
        slot.style.radius = 6.0f;
        m_beltSlots.push_back(&slot);
    }
    m_belt = &belt;

    // The almanac (J): your own notes, in your own voice, and the sketches among them.
    UiPanel& book = root.add<UiPanel>();
    book.anchorTo(anchor::Center).setSize(px(1100.0f), px(800.0f)).setPadding(UiEdges(56.0f, 40.0f)).setGap(14.0f);
    panelStyle(book, kPaper, 4.0f);
    book.setModal(true);
    label(book, "Almanac", 44.0f, kInk, true);
    UiScrollView& scroll = book.add<UiScrollView>();
    scroll.setWidth(fill()).setHeight(fill());
    m_almanacText = &label(scroll, "", 27.0f, kInk);
    m_almanacText->setWidth(fill());
    label(book, "J or Esc to close", 20.0f, kPencil).setAlign(TextAlign::Right);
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
    if (open) {
        std::string text;
        int lastDay = -1;
        for (auto it = m_almanac.rbegin(); it != m_almanac.rend(); ++it) {
            if (it->day != lastDay) {
                Calendar c;
                c.day = it->day;
                char head[64];
                std::snprintf(head, sizeof(head), "%s<b>%s %d, year %d</b>\n", lastDay < 0 ? "" : "\n",
                              std::string(seasonName(c.season())).c_str(), c.dayOfSeason(), c.year());
                text += head;
                lastDay = it->day;
            }
            std::string line = it->text;
            if (it->sketch) {
                // Sketches carry no label or counter: they are just drawn in pencil.
                if (line.rfind("[sketch] ", 0) == 0) line = line.substr(9);
                text += "<color=#6e6a63>    " + line + "</color>\n";
            } else {
                text += line + "\n";
            }
        }
        if (text.empty()) text = "<color=#6e6a63>Nothing written yet.</color>";
        m_almanacText->setText(text);
        m_almanacPanel->show(UiTransition::Fade, 0.2f);
        ui().focusFirst();
        app().window().setRelativeMouse(false);
        playRealUi({sound("ui/ui_almanac_open")}, 0.8f);
    } else {
        m_almanacPanel->hide(UiTransition::Fade, 0.15f);
        playRealUi(takes("sfx/sfx_page_turn", 2), 0.5f);
        if (m_playing && m_opt.shot < 0) app().window().setRelativeMouse(true);
    }
}

void OrchardScene::showPage(std::string title, std::vector<std::string> lines) {
    if (m_page) m_page->remove();
    m_inputLocked = true;
    app().window().setRelativeMouse(false);
    UiPanel& page = ui().root().add<UiPanel>();
    page.anchorTo(anchor::Center).setWidth(px(980.0f)).setPadding(UiEdges(64.0f, 48.0f)).setGap(18.0f);
    panelStyle(page, kPaper, 4.0f);
    page.setModal(true);
    label(page, title, 42.0f, kInk, true);
    for (const std::string& l : lines) label(page, l, 28.0f, kInk).setWidth(fill());
    UiButton& go = paperButton(page, "Continue");
    auto done = [this] {
        if (!m_page) return;
        m_page->hide(UiTransition::Fade, 0.2f);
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
    go.onClick(done);
    page.onBack([done] {
        done();
        return true;
    });
    m_page = &page;
    page.show(UiTransition::Fade, 0.3f);
    ui().focusFirst();
}

void OrchardScene::showNote() {
    // Day 1: Mabry's note on the house door, the shears hanging beside it.
    setFlag("note");
    m_hasShears = true;
    m_tool = Tool::Shears;
    m_beltShown = 5.0f;
    if (m_doorShears != kNullEntity) world().get<MeshRenderer>(m_doorShears).visible = false;
    playRealUi({sound("sfx/sfx_letter_open")}, 0.8f);
    addNote("Took the shears from the house door. There was a note pinned beside them, in Mabry's hand.");
    showPage("A note on the door", {"Whoever you are: the third tree in the row has been let go. Open it up before the buds break.",
                                    "The young one by the trough is always the first to go thirsty. The can is there for it.",
                                    "Burr eats at six. He'll come round. He always does.",
                                    "M. H."});
}

void OrchardScene::showTitle(bool hasSave) {
    m_inputLocked = true;
    app().window().setRelativeMouse(false);
    UiNode& root = ui().root();
    UiPanel& page = root.add<UiPanel>();
    page.anchorTo(anchor::Center, {0, 40}).setWidth(px(760.0f)).setPadding(UiEdges(64.0f, 52.0f)).setGap(16.0f).setAlign(UiAlign::Center);
    panelStyle(page, kPaper, 4.0f);
    page.setModal(true);
    label(page, "Hollow Orchard", 76.0f, kInk, true).setAlign(TextAlign::Center);
    label(page, "Climb the hill. Tend what you find.", 28.0f, kPencil).setAlign(TextAlign::Center);
    UiNode& buttons = page.add<UiNode>();
    buttons.row().setGap(16.0f).setMargin(UiEdges(0.0f, 20.0f, 0.0f, 0.0f));
    if (hasSave) {
        UiButton& cont = paperButton(buttons, "Continue");
        cont.onClick([this] {
            m_inputLocked = false;
            startGame(true);
        });
    }
    UiButton& begin = paperButton(buttons, hasSave ? "Begin again" : "Begin");
    begin.onClick([this] {
        m_inputLocked = false;
        startGame(false);
    });
    UiButton& quit = paperButton(buttons, "Quit");
    quit.onClick([this] { app().quit(); });
    label(page, "WASD walk  ·  mouse look  ·  LMB use  ·  hold RMB inspect  ·  E interact  ·  1-3 tools  ·  J almanac", 20.0f, kPencil)
        .setAlign(TextAlign::Center);
    m_page = &page;
    ui().focusFirst();
}

void OrchardScene::updateHud(float dt) {
    if (!m_hudDate) return;
    const bool show = m_playing && !m_sleeping && (m_opt.shot < 0 || m_opt.shotHud);
    m_hudTop->setVisible(show);
    m_hudBasket->parent()->setVisible(show && (m_basket > 0 || m_hasCan || m_crates > 0));
    char date[128];
    std::snprintf(date, sizeof(date), "%s  ·  Day %d  ·  Year %d      %s", std::string(seasonName(m_cal.season())).c_str(), m_cal.dayOfSeason(),
                  m_cal.year(), clockText(m_cal.clockHours()).c_str());
    m_hudDate->setText(date);
    std::string carry;
    if (m_hasCan) {
        const int marks = static_cast<int>(std::ceil(m_canWater * 4.0f - 0.01f));
        carry += "Can " + std::string(static_cast<size_t>(marks), '|') + std::string(static_cast<size_t>(4 - marks), '.');
    }
    if (m_basket > 0) carry += (carry.empty() ? "" : "     ") + std::string("Basket ") + std::to_string(m_basket) + " / 30";
    if (m_crates > 0) carry += (carry.empty() ? "" : "     ") + std::string("Crates ") + std::to_string(m_crates);
    m_hudBasket->setText(carry);

    // Caption.
    m_captionTime = std::max(0.0f, m_captionTime - dt);
    m_hudCaption->parent()->setVisible(show && m_captionTime > 0.0f && !m_captionText.empty());
    m_hudCaption->setText(m_captionText);

    // Prompt: only when something can be used.
    std::string prompt;
    const bool inReach = m_aimDist <= 2.9f;
    switch (m_aim) {
    case AimThing::Limb:
    case AimThing::Sapling:
        if (m_tool == Tool::Shears && inReach) prompt = m_cutHeld ? "Release to cut" : "Prune  ·  hold LMB";
        else if (m_tool == Tool::Can && inReach) prompt = m_canWater > 0.0f ? "Water  ·  hold LMB" : "The can is empty";
        break;
    case AimThing::Fruit:
        if (m_tool == Tool::Hands && inReach) prompt = "Pick  ·  LMB";
        else if (m_tool == Tool::Can && inReach) prompt = "Water  ·  hold LMB";
        break;
    case AimThing::Door: prompt = !flag("note") ? "Read the note  ·  E" : m_cal.evening() ? "Sleep  ·  E" : ""; break;
    case AimThing::Trough: prompt = m_hasCan ? "Fill the can  ·  E" : "Take the can  ·  E"; break;
    case AimThing::Crate: prompt = m_basket > 0 ? "Empty the basket  ·  E" : ""; break;
    case AimThing::Gate: prompt = "Try the gate  ·  E"; break;
    case AimThing::Burr: prompt = m_burrMode == BurrMode::Follow ? "Pat Burr  ·  E" : ""; break;
    default: break;
    }
    if (m_aim != AimThing::None && m_aim != AimThing::Door && m_aim != AimThing::Trough && m_aim != AimThing::Crate)
        prompt += std::string(prompt.empty() ? "" : "        ") + "Inspect  ·  hold RMB";
    if (m_inspecting) prompt = m_inspectKey.empty() ? "" : m_inspectNoted ? "" : "Studying...";
    m_hudPrompt->setText(prompt);
    m_hudPrompt->setVisible(show && !prompt.empty());

    // Tool belt: fades out a few seconds after the last change.
    m_beltShown = std::max(0.0f, m_beltShown - dt);
    m_belt->setVisible(show && m_beltShown > 0.0f);
    const Tool tools[3] = {Tool::Hands, Tool::Shears, Tool::Can};
    const bool owned[3] = {true, m_hasShears, m_hasCan};
    for (size_t i = 0; i < 3; ++i) {
        UiLabel* s = m_beltSlots[i];
        s->setVisible(owned[i]);
        s->style.normal.background = m_tool == tools[i] ? color::hex(0xb87333, 0.75f) : vec4(0.0f);
    }
}

void OrchardScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(app().window().width(), app().window().height());
    if (m_playing && !m_sleeping && !m_inputLocked && m_opt.shot < 0) {
        // A soft dot in the centre; warmer when it is on something you can use.
        const bool live = m_aim != AimThing::None && m_aimDist < 3.0f;
        const float s = live ? 6.0f : 4.0f;
        ov.rect(size * 0.5f - vec2(s * 0.5f), vec2(s), live ? vec4(1.0f, 0.86f, 0.6f, 0.9f) : vec4(1.0f, 1.0f, 1.0f, 0.55f));
    }
    if (m_dayFade > 0.0f) ov.fullscreenFade(vec4(0.03f, 0.03f, 0.05f, m_dayFade));
}

} // namespace ho
