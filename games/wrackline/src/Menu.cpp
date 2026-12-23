#include "Hud.h"
#include "Fittings.h"
#include "UiSounds.h"

namespace wl {

namespace {

const char* areaSign(Area a) {
    switch (a) {
    case Area::Course: return "course";
    case Area::Water: return "raids";
    case Area::Range: return "firing";
    case Area::Show: return "show";
    case Area::Raid: return "raid";
    default: return "machine";
    }
}

// The one thing to do here is ceramic, the rest dark glass. With a hint it stands under the text.
SignButton& button(UiNode& parent, const std::string& text, const std::string& icon = {}, bool strong = false, const std::string& hint = {}, float size = 24.0f) {
    SignButton& b = parent.add<SignButton>(hint.empty() && icon.empty() ? text : "");
    if (strong) {
        ceramicLook(b.style);
    } else {
        buttonLook(b.style);
    }
    b.focusRing = false;
    b.style.bold = true;
    b.style.fontSize = size;
    b.setSign(icon);
    b.setPadding(UiEdges(icon.empty() ? 20.0f : 32.0f + 1.15f * size, 10.0f, 16.0f, 10.0f)).setGap(1.0f);
    if (b.text().empty()) label(b, text, size, strong ? kInk : kCream, true);
    if (!hint.empty()) label(b, hint, 18.0f, strong ? kInkSoft : kSoft).setWidth(fill());
    return b;
}
// One of the two places there are, with its picture.
SceneButton& place(UiNode& parent, const std::string& text, const std::string& icon, const std::string& hint, const char* scene, vec2 middle) {
    SceneButton& b = parent.add<SceneButton>(scene, middle);
    b.setSign(icon);
    b.setPadding(UiEdges(92.0f, 16.0f, 24.0f, 16.0f)).setGap(2.0f);
    title(b, text, 34.0f, kCream);
    label(b, hint, 18.0f, kCream).setWidth(px(400.0f)); // where the picture is dark
    return b;
}
void heading(UiNode& parent, const std::string& icon, const std::string& text, float above = 0.0f) { section(parent, icon, text, 21.0f).setMargin(UiEdges(0.0f, above, 0.0f, 0.0f)); }

} // namespace

struct Menu::Impl {
    UiNode* page = nullptr;
    UiContext* ui = nullptr;
    UiSlider *sensitivity = nullptr, *volume = nullptr;
    UiButton* first = nullptr;
    UiNode* side = nullptr; // on the main menu: the controls and settings, when asked for
    UiNode *controls = nullptr, *graphics = nullptr; // one of them shows
    SignButton* toGraphics = nullptr;
    // The main menu's own: one of the three is there at a time.
    UiNode *front = nullptr, *tests = nullptr, *ask = nullptr;
    UiButton *goOn = nullptr, *fresh = nullptr, *toTests = nullptr, *firstTest = nullptr, *keep = nullptr;
    UiLabel *where = nullptr, *error = nullptr;
    MenuGame game;
    const ControlSettings* settings = nullptr;
    MenuActions actions;
    bool open = false;

    // The graphics in place of the controls, or back.
    void turnSide(bool toThem) {
        if (toThem) {
            UiNode& begin = graphicsPage(*graphics, actions.graphics);
            controls->setVisible(false);
            graphics->setVisible(true);
            ui->setFocus(&begin);
        } else {
            const bool was = graphics->visible();
            graphics->setVisible(false);
            controls->setVisible(true);
            if (was) ui->setFocus(toGraphics);
        }
    }
    // One of the main menu's own three in place of the others.
    void turn(UiNode* to) {
        UiNode* from = tests->visible() ? tests : ask->visible() ? ask : front;
        for (UiNode* n : {front, tests, ask}) n->setVisible(n == to);
        first = to == tests ? firstTest : to == ask ? keep : from == tests ? toTests : from == ask || !goOn->visible() ? fresh : goOn;
        ui->setFocus(first);
        if (to == front) first = goOn->visible() ? goOn : fresh;
    }
    void ready() { // the main menu opens
        game = actions.game ? actions.game() : MenuGame{};
        goOn->setVisible(game.there && game.error.empty());
        where->setText(game.where);
        error->setText(game.error);
        error->setVisible(!game.error.empty());
        turn(front);
    }
};

void Menu::build(Scene& scene, bool mainMenu, MenuActions actions, const ControlSettings& settings) {
    UiContext& ui = scene.ui();
    useUiSounds(scene, settings.volume); // for every page of the yard and the raid
    m = std::make_shared<Impl>();
    m->ui = &ui;
    m->settings = &settings;
    m->actions = std::move(actions);
    Impl* self = m.get(); // the callbacks live in the tree; a copy of the shared pointer there would never end
    const auto run = [](const std::function<void()>& f) {
        if (f) f();
    };

    // The page keeps clicks from the game. The main menu has a picture of the Flats; the pause page dims what is behind it.
    UiPanel& page = ui.root().add<UiPanel>();
    m->page = &page;
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setPadding(UiEdges(0.0f)).setModal(true);
    flat(page, vec4(0.02f, 0.025f, 0.03f, mainMenu ? 0.15f : 0.55f), 0.0f);

    UiNode *leftColumn = nullptr, *rightColumn = nullptr;
    if (mainMenu) {
        backdrop(page, "scenes/flats.jpg", {0.62f, 0.5f});
        page.add<Mist>().high = 0.62f;
        page.onBack([self] {
            if (self->side->visible()) {
                self->side->setVisible(false);
                self->ui->setFocus(self->first);
                return true;
            }
            if (self->front->visible()) return false;
            self->turn(self->front);
            return true;
        });
        // The plate of the cover, with everything on it.
        constexpr float kFoot = 92.0f;
        Hull& hull = page.add<Hull>();
        hull.anchorTo(anchor::Left).setSize(px(772.0f), percent(100)).setPadding(UiEdges(0.0f));
        hull.foot = kFoot;
        UiNode& upper = hull.add<UiNode>();
        upper.setHeight(fill()).setPadding(UiEdges(62.0f, 0.0f, 0.0f, 0.0f)).setJustify(UiJustify::Center);
        leftColumn = &upper.add<UiNode>();
        leftColumn->setWidth(px(640.0f)).setGap(10.0f);
        fitIn(*leftColumn);
        UiNode& foot = hull.add<UiNode>();
        foot.setSize(px(640.0f), px(kFoot)).setMargin(UiEdges(62.0f, 0.0f, 0.0f, 0.0f));
        foot.row().setAlign(UiAlign::Center).setGap(22.0f);
        vents(foot, 46.0f);
        label(foot, "Playable demo. Working title.", 20.0f, kInkSoft).setWidth(fill());
        foot.add<Lamp>();
        UiPanel& side = page.add<UiPanel>();
        side.anchorTo(anchor::Right, {-60.0f, 0.0f}).setWidth(px(660.0f)).setPadding(UiEdges(34.0f, 28.0f)).setGap(8.0f);
        panelLook(side);
        side.setVisible(false);
        m->side = rightColumn = &side;

        title(*leftColumn, "WRACKLINE", 109.0f, kInk);
        label(*leftColumn, "Rob the seabed before the sea comes back.", 24.0f, kInkSoft).setMargin(UiEdges(4.0f, -14.0f, 0.0f, 14.0f));
    } else {
        page.setAlign(UiAlign::Center).setJustify(UiJustify::Center);
        page.onBack([self, run] {
            if (self->graphics->visible()) self->turnSide(false);
            else run(self->actions.resume);
            return true;
        });
        UiPanel& panel = page.add<UiPanel>();
        panel.setWidth(px(1280.0f)).setPadding(UiEdges(30.0f)).setGap(20.0f);
        panelLook(panel);
        fitIn(panel);
        UiNode& head = panel.add<UiNode>();
        plateLook(head);
        head.row().setAlign(UiAlign::Center).setGap(26.0f).setPadding(UiEdges(44.0f, 12.0f));
        vents(head, 48.0f);
        title(head, "Paused", 44.0f, kInk);
        label(head, "The game waits until you come back.", 22.0f, kInkSoft).setWidth(fill());
        seam(head, 62.0f);
        head.add<Lamp>();
        UiNode& columns = panel.add<UiNode>();
        columns.row().setGap(44.0f).setAlign(UiAlign::Start);
        leftColumn = &columns.add<UiNode>();
        leftColumn->setWidth(fill(1.15f)).setGap(9.0f);
        rightColumn = &columns.add<UiNode>();
        rightColumn->setWidth(fill(1.0f)).setGap(8.0f);
    }
    UiNode &left = *leftColumn, &right = rightColumn->add<UiNode>();
    right.setGap(8.0f);
    m->controls = &right;
    m->graphics = &rightColumn->add<UiNode>();
    m->graphics->setGap(8.0f).setVisible(false);

    if (!mainMenu) {
        UiNode& row = left.add<UiNode>();
        row.row().setGap(10.0f);
        UiButton& resume = button(row, "Resume", "play", true);
        resume.setWidth(fill());
        resume.onClick([self, run] { run(self->actions.resume); });
        m->first = &resume;
        UiButton& restart = button(row, "Restart area", "restart");
        restart.setWidth(fill());
        restart.onClick([self, run] { run(self->actions.restart); });
        heading(left, "out", "Go to", 6.0f);
    } else {
        const auto part = [&left](float gap) -> UiNode* {
            UiNode& n = left.add<UiNode>();
            n.setGap(gap);
            return &n;
        };
        m->front = part(12.0f);
        m->tests = part(10.0f);
        m->ask = part(12.0f);
        m->tests->setVisible(false);
        m->ask->setVisible(false);

        UiNode& front = *m->front;
        m->error = &label(front, "", 20.0f, kInk, true);
        m->error->setWidth(fill());
        SceneButton& goOn = place(front, "Continue", "play", "", "scenes/ferry.jpg", {0.62f, 0.52f});
        goOn.setId("menu_continue");
        goOn.onClick([self, run] { run(self->actions.goOn); });
        m->where = &label(goOn, "", 20.0f, kCream);
        m->where->setWidth(px(440.0f));
        m->goOn = &goOn;
        SceneButton& fresh = place(front, "New game", "raid", "From the first day in High Staithe, with the free kit and a little money.", "scenes/flats.jpg", {0.66f, 0.52f});
        fresh.setId("menu_new");
        fresh.onClick([self, run] { self->game.there ? self->turn(self->ask) : run(self->actions.newGame); });
        m->fresh = &fresh;

        title(*m->ask, "Start a new game?", 36.0f, kInk);
        label(*m->ask, "There is only one game at a time. The one you have, with all you own in it, is given up.", 21.0f, kInkSoft).setWidth(fill());
        UiButton& keep = button(*m->ask, "Keep the game I have", "staithe", true);
        keep.setId("menu_keep");
        keep.onClick([self] { self->turn(self->front); });
        m->keep = &keep;
        UiButton& sure = button(*m->ask, "Give it up and start a new one", "raid");
        sure.setId("menu_sure");
        sure.onClick([self, run] { run(self->actions.newGame); });

        UiNode& head = m->tests->add<UiNode>();
        head.row().setAlign(UiAlign::Center).setGap(12.0f);
        title(head, "Test areas", 30.0f, kInk);
        head.add<Rule>().colour = kInkSoft;
        label(*m->tests, "One thing at a time. Nothing here touches your game.", 20.0f, kInkSoft).setWidth(fill());
        UiNode& two = m->tests->add<UiNode>();
        two.row().setGap(10.0f);
        const auto page = [&](const char* text, const char* icon, const std::function<void()>& action) {
            if (!action) return;
            UiButton& b = button(two, text, icon, false, "", 23.0f);
            b.setWidth(fill());
            b.onClick([run, action] { run(action); });
            if (!m->firstTest) {
                m->firstTest = &b;
                b.setId("menu_test");
            }
        };
        page("Test raid", "raid", m->actions.raid);
        page("Test town", "staithe", m->actions.home);
    }
    UiNode* pair = nullptr;
    for (int i = 0; i < static_cast<int>(Area::Count); ++i) {
        const auto area = static_cast<Area>(i);
        // Under the raid there is room for their names, two in a row.
        if (mainMenu && i % 2 == 0) {
            pair = &m->tests->add<UiNode>();
            pair->row().setGap(10.0f);
        }
        UiButton& b = button(mainMenu ? *pair : left, areaName(area), areaSign(area), false, mainMenu ? "" : areaHint(area), 23.0f);
        if (mainMenu) b.setWidth(fill());
        b.onClick([self, area] {
            if (self->actions.go) self->actions.go(area);
        });
        if (!m->first) m->first = &b;
        if (mainMenu && !m->firstTest) m->firstTest = &b;
    }
    if (mainMenu) {
        UiButton& back = button(*m->tests, "Back", "menu", false, "", 22.0f);
        back.setId("menu_back");
        back.setMargin(UiEdges(0.0f, 10.0f, 0.0f, 0.0f));
        back.onClick([self] { self->turn(self->front); });
        UiButton& tests = button(*m->front, "Test areas", "course", false, "", 22.0f);
        tests.setId("menu_tests");
        tests.setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
        tests.onClick([self] { self->turn(self->tests); });
        m->toTests = &tests;
        UiNode& row = m->front->add<UiNode>();
        row.row().setGap(10.0f);
        // Each opens its page at the side; pressed again it closes it.
        const auto side = [self](bool graphics) {
            const bool close = self->side->visible() && self->graphics->visible() == graphics;
            self->side->setVisible(!close);
            if (!close) self->turnSide(graphics);
        };
        UiButton& more = button(row, "Controls", "controls", false, "", 22.0f);
        more.setWidth(fill(1.15f));
        more.onClick([side] { side(false); });
        SignButton& graphics = button(row, "Graphics", "settings", false, "", 22.0f);
        graphics.setWidth(fill(1.15f));
        graphics.onClick([side] { side(true); });
        m->toGraphics = &graphics;
        UiButton& quit = button(row, "Quit", "quit", false, "", 22.0f);
        quit.setWidth(fill(0.8f));
        quit.onClick([self, run] { run(self->actions.quit); });
    }

    // Controls: what it does, keyboard and mouse, pad.
    heading(right, "controls", "Controls");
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
        {"Old or new reload", "F6", ""},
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
        label(row, c.keys, 19.0f, kCream).setWidth(fill());
        label(row, c.pad, 19.0f, kCream).setWidth(px(110.0f));
    }

    heading(right, "settings", "Settings", 12.0f);
    const auto slider = [&](const char* name, float lo, float hi, float value, float step, int decimals) -> UiSlider& {
        UiNode& row = right.add<UiNode>();
        row.row().setGap(12.0f).setAlign(UiAlign::Center);
        label(row, name, 19.0f, kSoft).setWidth(px(142.0f));
        UiSlider& s = row.add<UiSlider>(lo, hi, value, step);
        s.setWidth(fill());
        s.decimals = decimals;
        s.style.fontSize = 19.0f;
        s.style.normal.accent = s.style.hover.accent = s.style.pressed.accent = s.style.focused.accent = kCream;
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

    if (!mainMenu) {
        UiNode& foot = rightColumn->add<UiNode>();
        foot.row().setGap(10.0f).setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
        SignButton& graphics = button(foot, "Graphics", "settings", false, "", 20.0f);
        graphics.setWidth(fill(1.1f));
        graphics.onClick([self] { self->turnSide(!self->graphics->visible()); });
        m->toGraphics = &graphics;
        UiButton& back = button(foot, "Main menu", "menu", false, "", 20.0f);
        back.setWidth(fill(1.2f));
        back.onClick([self, run] { run(self->actions.toMenu); });
        UiButton& quit = button(foot, "Quit", "quit", false, "", 20.0f);
        quit.setWidth(fill(0.75f));
        quit.onClick([self, run] { run(self->actions.quit); });
    }

    page.setVisible(false);
}

void Menu::show(bool visible) {
    if (!m || m->open == visible) return;
    m->open = visible;
    if (visible) {
        m->sensitivity->setValue(m->settings->sensitivity);
        m->volume->setValue(m->settings->volume);
        if (m->side) m->side->setVisible(false);
        m->turnSide(false);
        m->page->show(UiTransition::Fade, 0.12f);
        if (m->front) m->ready();
        else m->ui->setFocus(m->first);
    } else {
        m->ui->setFocus(nullptr); // so Space and Enter are the game's again
        m->page->hide(UiTransition::Fade, 0.10f);
    }
}

void Menu::showGraphics(bool visible) {
    if (!m || !m->open) return;
    if (m->side) m->side->setVisible(visible);
    m->turnSide(visible);
}

void Menu::showError(const std::string& text) {
    if (!m || !m->error) return;
    m->error->setText(text);
    m->error->setVisible(!text.empty());
    m->turn(m->front);
}

bool Menu::visible() const { return m && m->open; }

void Menu::update(float) {
    // Arrows, Enter and the pad are the UI's own; it only needs somewhere to start again after
    // a click on empty space took the focus away.
    if (m && m->open && !m->ui->focused()) m->ui->setFocus(m->first);
}

} // namespace wl
