#include "UiScene.h"
#include <SDL3/SDL_video.h>
#include <cmath>
#include <cstring>

namespace sd::sandbox {

namespace {

// A short sine blip with a fast decay, for hover / click sounds (no asset files needed).
SoundRef blip(float hz, float seconds, float volume) {
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = 1;
    spec.freq = 44100;
    const int n = static_cast<int>(seconds * static_cast<float>(spec.freq));
    std::vector<u8> bytes(static_cast<size_t>(n) * sizeof(float));
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(spec.freq);
        const float env = std::exp(-t * 60.0f / seconds * 0.1f) * std::min(1.0f, t * 2000.0f);
        const float v = std::sin(t * hz * 6.2831853f) * env * volume;
        std::memcpy(&bytes[static_cast<size_t>(i) * sizeof(float)], &v, sizeof(float));
    }
    return Audio::fromPcm(spec, std::move(bytes));
}

UiLabel& heading(UiNode& parent, const char* text, float size = 26.0f) {
    auto& l = parent.add<UiLabel>(text);
    l.fontSize = size;
    l.bold = true;
    l.color = vec4(0.62f, 0.70f, 0.95f, 1.0f);
    return l;
}

// "Label ......... widget" row for settings.
UiNode& settingRow(UiNode& parent, const char* label) {
    auto& row = parent.add<UiNode>();
    row.row().setAlign(UiAlign::Center).setGap(24);
    auto& l = row.add<UiLabel>(label);
    l.setWidth(px(280));
    l.wrap = false;
    return row;
}

struct Item {
    const char* name;
    const char* tip;
    vec4 color;
    int count;
};

const Item kItems[] = {
    {"Potion", "<b>Health Potion</b><br>Restores <color=#7dff8a>25 health</color>.", {0.85f, 0.25f, 0.30f, 1}, 3},
    {"Ether", "<b>Ether</b><br>Restores 30 mana.", {0.30f, 0.50f, 0.95f, 1}, 1},
    {"Key", "<b>Rusty Key</b><br>Opens the old gate.<br><color=#ffcc66>Quest item</color>", {0.85f, 0.70f, 0.30f, 1}, 1},
    {"Bomb", "<b>Bomb</b><br>Deals 60 damage in a small area.", {0.35f, 0.35f, 0.40f, 1}, 5},
    {"Herb", "<b>Moon Herb</b><br>An ingredient. Glows faintly.", {0.35f, 0.80f, 0.45f, 1}, 12},
    {"Map", "<b>Map</b><br>Shows the valley.", {0.80f, 0.65f, 0.50f, 1}, 1},
    {"Gem", "<b>Sky Gem</b><br>Sells for <color=#ffd84d>250 gold</color>.", {0.45f, 0.85f, 0.95f, 1}, 2},
};

} // namespace

void UiScene::onEnter() {
    environment.clearColor = color::hex(0x10131f);
    environment.ambient = color::hex(0x2a3050);
    m_cube = app().renderer().createMesh(primitives::cube());
    world().add<PointLightComponent>(world().create(Transform{{2, 3, 4}}), PointLightComponent{vec3(1.0f, 0.9f, 0.8f), 3.0f, 20.0f});
    world().add<PointLightComponent>(world().create(Transform{{-4, 1, 1}}), PointLightComponent{vec3(0.4f, 0.5f, 1.0f), 2.0f, 15.0f});
    for (int i = 0; i < 7; ++i) {
        const float a = static_cast<float>(i) / 7.0f * 6.2831853f;
        Transform t{{std::cos(a) * 3.2f + 2.5f, std::sin(a * 2.0f) * 0.6f, std::sin(a) * 2.0f - 3.0f}};
        t.scale = vec3(0.6f + 0.1f * static_cast<float>(i % 3));
        t.rotation = glm::angleAxis(a, glm::normalize(vec3(0.3f, 1.0f, 0.2f)));
        Entity e = world().create(t);
        const vec4 tint = glm::mix(color::hex(0x5b8fff, 1.0f), color::hex(0xff9e5b, 1.0f), static_cast<float>(i) / 6.0f);
        world().add<MeshRenderer>(e, m_cube, Material{tint});
        m_spinners.push_back(e);
    }
    camera.position = {0, 0.5f, 6};
    camera.lookAt({0, 0, 0});

    UiContext& ctx = ui();
    UiTheme theme = UiTheme::dark();
    theme.button.hoverSound = blip(1900.0f, 0.03f, 0.25f);
    theme.button.clickSound = blip(950.0f, 0.06f, 0.4f);
    theme.listItem.hoverSound = theme.button.hoverSound;
    theme.listItem.clickSound = theme.button.clickSound;
    theme.toggle.clickSound = theme.button.clickSound;
    theme.slider.clickSound = theme.button.clickSound;
    theme.dropdown.clickSound = theme.button.clickSound;
    ctx.setTheme(theme);

    buildMenu();
    buildSettings();
    buildHud();
    buildInventory();
    m_dialogue = &ctx.root().add<UiDialogueBox>();
    m_dialogue->layout.offset = vec2(0.0f, -100.0f); // above the key hints
    m_dialogue->setVisible(false);
    m_dialogue->onChoice([this](int c) { dialogueStep(c); });

    // Esc / B with nothing else to close: pause from the game, otherwise ignore.
    ctx.onBack = [this] {
        if (m_screen == Screen::Game) {
            showScreen(Screen::Menu);
            return true;
        }
        return false;
    };
    showScreen(Screen::Menu);
    ctx.setFocusVisible(true); // menus start ready for keys / gamepad

    // SD_UI_SCREEN=settings|game|inventory|dialogue starts on another screen (for screenshots).
    const char* start = SDL_getenv("SD_UI_SCREEN");
    const std::string screen = start ? start : "";
    if (screen == "settings") showScreen(Screen::Settings);
    if (screen == "game" || screen == "inventory" || screen == "dialogue") showScreen(Screen::Game);
    if (screen == "inventory") toggleInventory();
    if (screen == "dialogue") startDialogue();
}

void UiScene::buildMenu() {
    UiContext& ctx = ui();
    UiNode& menu = ctx.root().add<UiNode>();
    m_menu = &menu;
    menu.setSize(fill(), fill()).anchorTo(anchor::TopLeft);
    menu.setModal(true);

    auto& col = menu.add<UiPanel>();
    col.anchorTo(anchor::Left, vec2(140.0f, 0.0f));
    col.setPadding(UiEdges(56, 52)).setGap(16).setWidth(px(580));
    auto& title = col.add<UiLabel>("STANDARD");
    title.fontSize = 80.0f;
    title.bold = true;
    auto& sub = col.add<UiLabel>("<color=#8ea2ff>Game UI</color> toolkit demo");
    sub.fontSize = 30.0f;
    sub.layout.margin = UiEdges(0, 0, 0, 24);
    col.add<UiButton>("Play").onClick([this] { showScreen(Screen::Game); }).setTooltip("Start a new game");
    col.add<UiButton>("Settings").onClick([this] { showScreen(Screen::Settings); });
    col.add<UiButton>("Quit").onClick([this] { app().quit(); }).setTooltip("Close the sandbox");
    auto& ver = col.add<UiLabel>("v0.1  -  1 returns to the showcase");
    ver.fontSize = 20.0f;
    ver.color = vec4(1, 1, 1, 0.4f);
    ver.layout.margin = UiEdges(0, 20, 0, 0);

    auto& hint = menu.add<UiLabel>(
        "<color=#9aa6c8>Mouse  |  Arrows + Enter, Esc  |  Gamepad: d-pad / stick + A, B</color>");
    hint.fontSize = 22.0f;
    hint.anchorTo(anchor::Bottom, vec2(0.0f, -28.0f));
}

void UiScene::buildSettings() {
    UiContext& ctx = ui();
    Audio& audio = app().audio();
    auto& panel = ctx.root().add<UiPanel>();
    m_settings = &panel;
    panel.anchorTo(anchor::Center).setWidth(px(980)).setPadding(UiEdges(48, 40)).setGap(14);
    panel.setModal(true);
    panel.onBack([this] {
        showScreen(Screen::Menu);
        return true;
    });
    auto& title = panel.add<UiLabel>("Settings");
    title.fontSize = 48.0f;
    title.bold = true;

    heading(panel, "AUDIO");
    struct BusRow {
        const char* name;
        Bus bus;
    };
    for (BusRow b : {BusRow{"Master volume", Bus::Master}, BusRow{"Music", Bus::Music}, BusRow{"Effects", Bus::Sfx}}) {
        auto& row = settingRow(panel, b.name);
        auto& s = row.add<UiSlider>(0.0f, 1.0f, audio.busVolume(b.bus));
        s.setWidth(fill());
        const Bus bus = b.bus;
        s.onChange([&audio, bus](float v) { audio.setBusVolume(bus, v); });
    }

    heading(panel, "DISPLAY").layout.margin = UiEdges(0, 12, 0, 0);
    auto& fsRow = settingRow(panel, "Fullscreen");
    auto& fs = fsRow.add<UiToggle>("", false);
    fs.onChange([this](float v) { SDL_SetWindowFullscreen(app().window().handle(), v > 0.5f); });
    auto& resRow = settingRow(panel, "Resolution");
    auto& res = resRow.add<UiDropdown>(std::vector<std::string>{"1280 x 720", "1600 x 900", "1920 x 1080", "2560 x 1440"}, 0);
    res.setWidth(px(320));
    res.onChange([this](float v) {
        static const ivec2 sizes[] = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}};
        const ivec2 s = sizes[static_cast<int>(v)];
        SDL_SetWindowSize(app().window().handle(), s.x, s.y);
    });

    heading(panel, "CONTROLS").layout.margin = UiEdges(0, 12, 0, 0);
    auto& list = panel.add<UiScrollView>();
    list.setHeight(px(220));
    static const char* controls[][3] = {
        {"Move", "W A S D", "Left stick"},   {"Look", "Mouse", "Right stick"},  {"Jump", "Space", "A"},
        {"Interact / talk", "T", "X"},       {"Inventory", "I", "Y"},           {"Take damage (demo)", "H", "LB"},
        {"Heal (demo)", "J", "RB"},          {"Pause / back", "Esc", "B / Start"}};
    for (auto& c : controls) {
        auto& row = list.add<UiButton>(); // focusable rows so the list scrolls with the d-pad
        row.setStyle(ctx.theme().listItem);
        row.row().setAlign(UiAlign::Center).setGap(16);
        row.layout.padding = UiEdges(14, 6);
        auto& name = row.add<UiLabel>(c[0]);
        name.setWidth(fill());
        name.fontSize = 24.0f;
        for (int k = 1; k <= 2; ++k) {
            auto& cap = row.add<UiPanel>();
            cap.setBlocksInput(false);
            cap.style.radius = 6.0f;
            cap.style.shadowColor = vec4(0.0f);
            cap.style.normal.background = vec4(1, 1, 1, 0.03f);
            cap.style.normal.borderWidth = 1.0f;
            cap.setPadding(UiEdges(10, 2)).setWidth(px(170));
            auto& key = cap.add<UiLabel>(c[k]);
            key.fontSize = 20.0f;
            key.align = TextAlign::Center;
        }
    }

    auto& back = panel.add<UiButton>("Back");
    back.layout.margin = UiEdges(0, 12, 0, 0);
    back.onClick([this] { showScreen(Screen::Menu); });
    panel.layout.align = UiAlign::Stretch;
}

void UiScene::buildHud() {
    UiContext& ctx = ui();
    UiNode& hud = ctx.root().add<UiNode>();
    m_hud = &hud;
    hud.setSize(fill(), fill()).anchorTo(anchor::TopLeft);

    // Health, top-left.
    auto& hp = hud.add<UiPanel>();
    hp.setBlocksInput(false);
    hp.anchorTo(anchor::TopLeft, vec2(32, 32)).setPadding(UiEdges(22, 16)).setGap(8).setWidth(px(420));
    auto& hpRow = hp.add<UiNode>();
    hpRow.row().setJustify(UiJustify::SpaceBetween);
    heading(hpRow, "HEALTH", 22.0f);
    m_healthText = &hpRow.add<UiLabel>("80 / 100");
    m_healthText->fontSize = 22.0f;
    m_health = &hp.add<UiProgressBar>(m_healthValue);
    m_health->setHeight(px(22));
    m_health->fillColor = vec4(0.90f, 0.30f, 0.32f, 1.0f);

    // Objective, top-centre.
    auto& obj = hud.add<UiPanel>();
    obj.setBlocksInput(false);
    obj.anchorTo(anchor::Top, vec2(0, 32)).setPadding(UiEdges(28, 14)).setGap(2);
    obj.layout.align = UiAlign::Center;
    heading(obj, "OBJECTIVE", 18.0f);
    m_objective = &obj.add<UiLabel>("Find the lantern keeper");
    m_objective->fontSize = 28.0f;

    // Minimap placeholder, top-right.
    auto& map = hud.add<UiPanel>();
    map.setBlocksInput(false);
    map.anchorTo(anchor::TopRight, vec2(-32, 32)).setSize(px(260), px(260));
    map.style.radius = 130.0f;
    map.style.normal.background = vec4(0.10f, 0.16f, 0.14f, 0.85f);
    map.style.normal.border = vec4(1, 1, 1, 0.25f);
    map.style.normal.borderWidth = 3.0f;
    auto& n = map.add<UiLabel>("N");
    n.bold = true;
    n.fontSize = 22.0f;
    n.anchorTo(anchor::Top, vec2(0, 10));
    auto& dot = map.add<UiPanel>();
    dot.setBlocksInput(false);
    dot.anchorTo(anchor::Center).setSize(px(18), px(18));
    dot.style.radius = 9.0f;
    dot.style.shadowColor = vec4(0.0f);
    dot.style.normal.background = vec4(1.0f, 0.85f, 0.35f, 1.0f);
    m_minimapDot = &dot;
    auto& poi = map.add<UiPanel>();
    poi.setBlocksInput(false);
    poi.anchorTo(anchor::Center, vec2(60, -40)).setSize(px(12), px(12));
    poi.style.radius = 6.0f;
    poi.style.shadowColor = vec4(0.0f);
    poi.style.normal.background = vec4(0.4f, 0.8f, 1.0f, 1.0f);

    // Hints and status, bottom-left.
    m_status = &hud.add<UiLabel>("");
    m_status->fontSize = 24.0f;
    m_status->anchorTo(anchor::BottomLeft, vec2(36, -76));
    auto& keys = hud.add<UiLabel>(
        "<color=#9aa6c8>T talk   I inventory   H / J damage / heal   Esc pause</color>");
    keys.fontSize = 22.0f;
    keys.anchorTo(anchor::BottomLeft, vec2(36, -36));
}

void UiScene::buildInventory() {
    UiContext& ctx = ui();
    auto& inv = ctx.root().add<UiPanel>();
    m_inventory = &inv;
    inv.anchorTo(anchor::Center).setPadding(UiEdges(40, 32)).setGap(18);
    inv.setModal(true);
    inv.onBack([this] {
        toggleInventory();
        return true;
    });
    auto& top = inv.add<UiNode>();
    top.row().setJustify(UiJustify::SpaceBetween).setAlign(UiAlign::Center);
    auto& title = top.add<UiLabel>("Inventory");
    title.fontSize = 40.0f;
    title.bold = true;
    auto& gold = top.add<UiLabel>("<color=#ffd84d>1,240 gold</color>");
    gold.fontSize = 26.0f;

    auto& grid = inv.add<UiNode>();
    grid.row().setWrap().setGap(12).setWidth(px(6 * 120 + 5 * 12));
    for (int i = 0; i < 18; ++i) {
        auto& slot = grid.add<UiButton>();
        slot.setStyle(ctx.theme().button);
        slot.style.bold = false;
        slot.style.normal.background = vec4(1, 1, 1, 0.02f); // UI blends in linear light: small alphas go far
        slot.style.hover.background = vec4(1, 1, 1, 0.06f);
        slot.style.shadowColor = vec4(0.0f);
        slot.setSize(px(120), px(120)).setPadding(10);
        slot.layout.align = UiAlign::Center;
        slot.layout.justify = UiJustify::Center;
        if (i < static_cast<int>(std::size(kItems))) {
            const Item& it = kItems[i];
            auto& icon = slot.add<UiPanel>();
            icon.setBlocksInput(false);
            icon.setSize(px(58), px(58));
            icon.style.radius = 14.0f;
            icon.style.shadowBlur = 10.0f;
            icon.style.shadowOffset = vec2(0, 4);
            icon.style.normal.background = it.color;
            icon.style.normal.border = vec4(1, 1, 1, 0.35f);
            icon.style.normal.borderWidth = 2.0f;
            auto& name = slot.add<UiLabel>(it.name);
            name.fontSize = 20.0f;
            name.align = TextAlign::Center;
            name.wrap = false;
            if (it.count > 1) {
                auto& count = slot.add<UiLabel>("x" + std::to_string(it.count));
                count.fontSize = 18.0f;
                count.bold = true;
                count.anchorTo(anchor::TopRight, vec2(-2, 0));
            }
            slot.setTooltip(it.tip);
            const std::string itemName = it.name;
            slot.onClick([this, itemName] { m_status->setText("Used: <b>" + itemName + "</b>"); });
        } else {
            slot.setTooltip("Empty slot");
        }
    }
    auto& hint = inv.add<UiLabel>("<color=#9aa6c8>Hover or focus an item for details. Esc / B closes.</color>");
    hint.fontSize = 20.0f;
}

void UiScene::showScreen(Screen s) {
    m_screen = s;
    UiContext& ctx = ui();
    auto set = [](UiNode* n, bool on, UiTransition t) {
        if (on && !n->shown()) n->show(t, 0.25f);
        if (!on && n->shown()) n->hide(UiTransition::Fade, 0.12f);
    };
    set(m_menu, s == Screen::Menu, UiTransition::SlideRight);
    set(m_settings, s == Screen::Settings, UiTransition::Scale);
    set(m_hud, s == Screen::Game, UiTransition::Fade);
    if (s != Screen::Game) {
        m_inventory->setVisible(false);
        m_dialogue->setVisible(false);
    }
    ctx.setFocus(nullptr); // update() focuses the first widget of the new screen
}

void UiScene::setHealth(float h) {
    m_healthValue = std::clamp(h, 0.0f, 1.0f);
    m_health->setValue(m_healthValue);
    m_healthText->setText(std::to_string(static_cast<int>(std::lround(m_healthValue * 100.0f))) + " / 100");
}

void UiScene::toggleInventory() {
    if (m_inventory->shown()) {
        m_inventory->hide(UiTransition::Scale, 0.12f);
        ui().setFocus(nullptr);
    } else {
        m_inventory->show(UiTransition::Scale, 0.2f);
        ui().setFocus(nullptr);
    }
}

static const char* kLines[][2] = {
    {"Lantern Keeper", "Ah, a traveller! The road ahead is dark. Will you help me <color=#ffcc66>relight the lanterns</color>?"},
    {"Lantern Keeper", "Splendid. Take this <b>Rusty Key</b> - it opens the old gate to the east."},
    {"Lantern Keeper", "Pity. Should you change your mind, I'll be here, tending the last flame."},
};

void UiScene::startDialogue() {
    m_dialogueLine = 0;
    m_dialogue->show(UiTransition::SlideUp, 0.25f);
    m_dialogue->say(kLines[0][0], kLines[0][1], {"Of course!", "Not right now."});
}

void UiScene::dialogueStep(int choice) {
    if (m_dialogueLine == 0) {
        m_dialogueLine = choice == 0 ? 1 : 2;
        m_dialogue->say(kLines[m_dialogueLine][0], kLines[m_dialogueLine][1]);
        if (choice == 0) m_objective->setText("Open the old gate to the east");
        return;
    }
    m_dialogue->hide(UiTransition::SlideDown, 0.2f);
    ui().setFocus(nullptr);
}

void UiScene::fixedUpdate(float dt) {
    for (size_t i = 0; i < m_spinners.size(); ++i) {
        auto& t = world().get<Transform>(m_spinners[i]);
        t.rotation = glm::angleAxis(dt * (0.4f + 0.1f * static_cast<float>(i)), glm::normalize(vec3(0.3f, 1.0f, 0.2f))) *
                     t.rotation;
    }
}

void UiScene::update(float dt) {
    m_time += dt;
    Input& in = app().input();
    UiContext& ctx = ui();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase && !dynamic_cast<UiTextInput*>(ctx.focused())) {
        app().setScene(makeShowcase());
        return;
    }
    // Menus always have a focused widget, so keys and gamepads work right away.
    if (!ctx.focused() && m_screen != Screen::Game) ctx.focusFirst();
    if (m_screen == Screen::Game) {
        const bool talking = m_dialogue->shown();
        const bool inventory = m_inventory->shown();
        if (inventory && !ctx.focused()) ctx.focusFirst();
        if (!talking && (in.pressed(SDL_SCANCODE_I) || in.pressed(SDL_GAMEPAD_BUTTON_NORTH))) toggleInventory();
        if (!talking && !inventory && (in.pressed(SDL_SCANCODE_T) || in.pressed(SDL_GAMEPAD_BUTTON_WEST))) startDialogue();
        if (in.pressed(SDL_SCANCODE_H) || in.pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) setHealth(m_healthValue - 0.15f);
        if (in.pressed(SDL_SCANCODE_J) || in.pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) setHealth(m_healthValue + 0.15f);
        if (in.pressed(SDL_GAMEPAD_BUTTON_START)) showScreen(Screen::Menu);
        // The player dot wanders around the minimap.
        m_minimapDot->layout.offset = vec2(std::cos(m_time * 0.7f), std::sin(m_time * 0.9f)) * 50.0f;
    }
}

} // namespace sd::sandbox
