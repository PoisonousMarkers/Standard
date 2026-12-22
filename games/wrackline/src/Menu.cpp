#include "Hud.h"

namespace wl {

namespace {

const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kSoft = color::hex(0xaeb7bb, 1.0f), kAmber = color::hex(0xffa326, 1.0f);
const vec4 kInk = color::hex(0x14181a, 1.0f);

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false) {
    UiLabel& l = parent.add<UiLabel>(text);
    l.setFontSize(size).setColor(colour);
    l.style.bold = bold;
    return l;
}

void buttonLook(UiButton& b, bool strong) {
    UiStyle& s = b.style;
    s.radius = 6.0f;
    s.shadowColor = vec4(0.0f);
    s.normal.background = strong ? kAmber : vec4(1.0f, 1.0f, 1.0f, 0.035f);
    s.normal.text = strong ? kInk : kWhite;
    s.normal.border = vec4(1.0f, 1.0f, 1.0f, strong ? 0.0f : 0.05f);
    s.normal.borderWidth = 1.0f;
    s.normal.scale = 1.0f;
    s.normal.offset = vec2(0.0f);
    s.hover = s.normal;
    s.hover.background = strong ? color::hex(0xffb74f, 1.0f) : vec4(1.0f, 1.0f, 1.0f, 0.08f);
    s.hover.border = kAmber;
    s.focused = s.hover;
    s.pressed = s.hover;
    s.pressed.scale = 0.985f;
}

UiButton& button(UiNode& parent, const std::string& text, bool strong = false) {
    UiButton& b = parent.add<UiButton>(text);
    buttonLook(b, strong);
    b.style.fontSize = 24.0f;
    b.style.bold = true;
    b.setPadding(UiEdges(20.0f, 11.0f));
    return b;
}

} // namespace

struct Menu::Impl {
    UiNode* page = nullptr;
    UiContext* ui = nullptr;
    UiSlider *sensitivity = nullptr, *volume = nullptr;
    UiButton* first = nullptr;
    const ControlSettings* settings = nullptr;
    MenuActions actions;
    bool open = false;
};

void Menu::build(Scene& scene, bool mainMenu, MenuActions actions, const ControlSettings& settings) {
    UiContext& ui = scene.ui();
    m = std::make_shared<Impl>();
    m->ui = &ui;
    m->settings = &settings;
    m->actions = std::move(actions);
    Impl* self = m.get(); // the callbacks live in the tree; a copy of the shared pointer there would never end
    const auto run = [](const std::function<void()>& f) {
        if (f) f();
    };

    // The page dims what is behind it and keeps clicks from the game.
    UiPanel& page = ui.root().add<UiPanel>();
    m->page = &page;
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setAlign(UiAlign::Center).setJustify(UiJustify::Center).setPadding(UiEdges(0.0f));
    page.style.normal.background = page.style.hover.background = vec4(0.02f, 0.025f, 0.03f, mainMenu ? 0.15f : 0.5f);
    page.style.normal.border = page.style.hover.border = vec4(0.0f);
    page.style.shadowColor = vec4(0.0f);
    page.style.radius = 0.0f;
    page.setModal(true);
    if (!mainMenu)
        page.onBack([self, run] {
            run(self->actions.resume);
            return true;
        });

    UiPanel& panel = page.add<UiPanel>();
    panel.setWidth(px(1240.0f)).setPadding(UiEdges(44.0f, 34.0f)).setGap(20.0f);
    panel.style.normal.background = panel.style.hover.background = vec4(0.055f, 0.066f, 0.072f, 0.93f);
    panel.style.normal.border = panel.style.hover.border = vec4(1.0f, 1.0f, 1.0f, 0.03f);
    panel.style.radius = 10.0f;

    UiNode& head = panel.add<UiNode>();
    head.setGap(2.0f);
    label(head, mainMenu ? "WRACKLINE" : "Paused", mainMenu ? 64.0f : 48.0f, kWhite, true);
    label(head, mainMenu ? "Playable demo. Working title." : "The game waits until you come back.", 23.0f, kSoft);

    UiNode& columns = panel.add<UiNode>();
    columns.row().setGap(48.0f).setAlign(UiAlign::Start);
    UiNode& left = columns.add<UiNode>();
    left.setWidth(fill(1.15f)).setGap(10.0f);
    UiNode& right = columns.add<UiNode>();
    right.setWidth(fill(1.0f)).setGap(8.0f);

    if (!mainMenu) {
        UiNode& row = left.add<UiNode>();
        row.row().setGap(10.0f);
        UiButton& resume = button(row, "Resume", true);
        resume.setWidth(fill());
        resume.onClick([self, run] { run(self->actions.resume); });
        m->first = &resume;
        UiButton& restart = button(row, "Restart area");
        restart.setWidth(fill());
        restart.onClick([self, run] { run(self->actions.restart); });
        label(left, "Go to", 21.0f, kAmber, true).setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
    } else {
        UiButton& raid = button(left, "", true);
        raid.setPadding(UiEdges(18.0f, 11.0f)).setGap(1.0f);
        label(raid, "Raid", 28.0f, kInk, true);
        label(raid, "Out onto the Flats while the tide is low: find things, and get out before the water is back.", 18.0f, kInk).setWidth(fill());
        raid.onClick([self, run] { run(self->actions.raid); });
        m->first = &raid;
        label(left, "Or try one thing at a time in", 21.0f, kAmber, true).setMargin(UiEdges(0.0f, 6.0f, 0.0f, 0.0f));
    }
    UiNode* pair = nullptr;
    for (int i = 0; i < static_cast<int>(Area::Count); ++i) {
        const auto area = static_cast<Area>(i);
        // Under the raid there is room for their names, two in a row.
        if (mainMenu && i % 2 == 0) {
            pair = &left.add<UiNode>();
            pair->row().setGap(10.0f);
        }
        UiButton& b = (mainMenu ? *pair : left).add<UiButton>("");
        buttonLook(b, false);
        b.setPadding(UiEdges(18.0f, 9.0f)).setGap(1.0f);
        label(b, std::to_string(i + 1) + "   " + areaName(area), 24.0f, kWhite, true);
        if (mainMenu) b.setWidth(fill());
        else label(b, areaHint(area), 18.0f, kSoft).setWidth(fill());
        b.onClick([self, area] {
            if (self->actions.go) self->actions.go(area);
        });
        if (!m->first) m->first = &b;
    }

    // Controls: what it does, keyboard and mouse, pad.
    label(right, "Controls", 21.0f, kAmber, true);
    struct Control {
        const char *what, *keys, *pad;
    };
    static constexpr Control kControls[] = {
        {"Move, look", "W A S D, mouse", "Sticks"},
        {"Sprint", "Left Shift", "L3"},
        {"Jump, climb", "Space (hold to climb)", "A"},
        {"Crouch, slide", "Left Ctrl or C", "B"},
        {"Roll", "Left Alt", "RB"},
        {"Aim, fire", "Right, left mouse", "LT, RT"},
        {"Reload", "R", "X"},
        {"Use a bandage", "H", "D-pad down"},
        {"Change gun", "1 2 3 or wheel", "Y"},
        {"Swap shoulder", "Q", "D-pad up"},
        {"Gun parts", "G", "D-pad left"},
        {"Restart area", "F5", ""},
        {"Old or new movement", "F4", ""},
        {"Pause", "Esc", "Start"},
    };
    UiNode& list = right.add<UiNode>();
    list.setGap(7.0f);
    std::vector<Control> controls(std::begin(kControls), std::end(kControls));
    if (m->actions.gadgets) {
        // With the other things in your hands, before the two that are not about playing.
        const Control more[] = {{"Throw or place", "Hold 4 5 6, let go", "Hold D-pad right"}, {"Pick a gadget", "4 5 6", "D-pad left"}, {"Cut, tip", "E", "Hold X"}};
        controls.insert(controls.end() - 2, std::begin(more), std::end(more));
        list.setGap(4.0f);
    }
    if (m->actions.panel) controls.push_back({"Live sliders", "F1", ""});
    for (const Control& c : controls) {
        UiNode& row = list.add<UiNode>();
        row.row().setGap(12.0f);
        label(row, c.what, 19.0f, kSoft).setWidth(px(142.0f));
        label(row, c.keys, 19.0f, kWhite).setWidth(fill());
        label(row, c.pad, 19.0f, kWhite).setWidth(px(110.0f));
    }

    label(right, "Settings", 21.0f, kAmber, true).setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
    const auto slider = [&](const char* name, float lo, float hi, float value, float step, int decimals) -> UiSlider& {
        UiNode& row = right.add<UiNode>();
        row.row().setGap(12.0f).setAlign(UiAlign::Center);
        label(row, name, 19.0f, kSoft).setWidth(px(142.0f));
        UiSlider& s = row.add<UiSlider>(lo, hi, value, step);
        s.setWidth(fill());
        s.decimals = decimals;
        s.style.fontSize = 19.0f;
        s.style.normal.accent = s.style.hover.accent = s.style.pressed.accent = s.style.focused.accent = kAmber;
        return s;
    };
    UiSlider& sensitivity = slider("Look speed", 0.1f, 3.0f, settings.sensitivity, 0.05f, 2);
    sensitivity.onChange([self, run](float v) {
        if (self->actions.sensitivity) self->actions.sensitivity(v);
        run(self->actions.changed);
    });
    UiSlider& volume = slider("Volume", 0.0f, 1.0f, settings.volume, 0.05f, 0);
    volume.onChange([self, run](float v) {
        if (self->actions.volume) self->actions.volume(v);
        run(self->actions.changed);
    });
    m->sensitivity = &sensitivity;
    m->volume = &volume;

    UiNode& foot = right.add<UiNode>();
    foot.row().setGap(10.0f).setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
    if (!mainMenu) {
        UiButton& back = button(foot, "Main menu");
        back.setWidth(fill());
        back.onClick([self, run] { run(self->actions.toMenu); });
    }
    UiButton& quit = button(foot, "Quit");
    quit.setWidth(fill());
    quit.onClick([self, run] { run(self->actions.quit); });

    page.setVisible(false);
}

void Menu::show(bool visible) {
    if (!m || m->open == visible) return;
    m->open = visible;
    if (visible) {
        m->sensitivity->setValue(m->settings->sensitivity);
        m->volume->setValue(m->settings->volume);
        m->page->show(UiTransition::Fade, 0.12f);
        m->ui->setFocus(m->first);
    } else {
        m->ui->setFocus(nullptr); // so Space and Enter are the game's again
        m->page->hide(UiTransition::Fade, 0.10f);
    }
}

bool Menu::visible() const { return m && m->open; }

void Menu::update(float) {
    // Arrows, Enter and the pad are the UI's own; it only needs somewhere to start again after
    // a click on empty space took the focus away.
    if (m && m->open && !m->ui->focused()) m->ui->setFocus(m->first);
}

} // namespace wl
