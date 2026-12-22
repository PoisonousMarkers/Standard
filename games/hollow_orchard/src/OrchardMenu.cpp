// The menu (Esc, or Start on a pad) and the settings page. The day waits while either is open.
// Settings take hold as they are moved and are written to settings.json when the page closes.
#include "Orchard.h"
#include "rhi/GpuDevice.h"
#include <cmath>
#include <fstream>
#include <sstream>

namespace ho {

namespace {

using ink::kFaded;
using ink::kInk;

std::string percentText(float v) { return std::to_string(std::lround(v * 100.0f)) + "%"; }

// A heading and the rows under it.
UiNode& section(OrchardUi& art, UiNode& column, const char* name) {
    UiNode& s = column.add<UiNode>();
    s.setWidth(percent(100.0f)).setGap(6.0f);
    art.write(s, Hand::Bold, name, 28.0f).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 4.0f));
    return s;
}

struct Range {
    float min, max, step;
};

// Name, slider, and the value in words.
void slider(OrchardUi& art, UiNode& to, const char* name, Range range, float value, std::function<std::string(float)> words,
            std::function<void(float)> set) {
    UiNode& row = to.add<UiNode>();
    row.row().setWidth(percent(100.0f)).setGap(10.0f).setAlign(UiAlign::Center);
    art.write(row, Hand::Print, name, 23.0f).setWidth(px(180.0f));
    UiSlider& s = row.add<UiSlider>(range.min, range.max, value, range.step);
    s.showValue = false;
    s.setWidth(px(230.0f));
    InkLabel& shown = art.write(row, Hand::Print, words(value), 21.0f, kFaded);
    shown.wrap = false;
    s.onChange([&shown, words = std::move(words), set = std::move(set)](float v) {
        shown.setText(words(v));
        set(v);
    });
}

void toggle(UiNode& to, const char* name, bool on, std::function<void(bool)> set) {
    UiToggle& t = to.add<UiToggle>(name, on);
    t.setWidth(percent(100.0f)).setPadding(UiEdges(0.0f, 6.0f, 14.0f, 6.0f));
    t.onChange([set = std::move(set)](float v) { set(v > 0.5f); });
}

} // namespace

void OrchardScene::openMenu(MenuPage which) {
    if (m_menu) m_menu->remove();
    m_menu = nullptr;
    m_menuPage = which;
    if (which == MenuPage::None) {
        playRealUi(takes("sfx/sfx_page_turn", 2), 0.4f);
        if (m_page) { // back to the title page
            ui().focusFirst();
            return;
        }
        m_inputLocked = false;
        if (m_opt.shot < 0) app().window().setRelativeMouse(true);
        return;
    }
    m_inputLocked = true;
    app().window().setRelativeMouse(false);
    // The hill dims behind the page.
    UiPanel& screen = ui().root().add<UiPanel>();
    screen.style = UiStyle{};
    for (UiVisual* v : {&screen.style.normal, &screen.style.hover}) v->background = vec4(0.085f, 0.065f, 0.095f, 0.45f);
    screen.anchorTo(anchor::TopLeft).setSize(percent(100.0f), percent(100.0f));
    screen.setModal(true);
    screen.onBack([this] {
        closeMenuPage();
        return true;
    });
    m_menu = &screen;
    UiPanel& page = screen.add<UiPanel>();
    m_art.dress(page, Skin::Page);
    page.anchorTo(anchor::Center).setGap(14.0f).setAlign(UiAlign::Center);
    if (which == MenuPage::Menu) fillMenu(page);
    else fillSettings(page);
    page.show(UiTransition::SlideUp, 0.2f);
    ui().focusFirst();
    playRealUi(takes("sfx/sfx_page_turn", 2), 0.4f);
}

// Esc, B or the button at the foot: settings go back to where they were opened from.
void OrchardScene::closeMenuPage() {
    const bool fromMenu = m_menuPage == MenuPage::Settings && m_playing;
    if (m_menuPage == MenuPage::Settings) saveSettings();
    openMenu(fromMenu ? MenuPage::Menu : MenuPage::None);
}

void OrchardScene::fillMenu(UiPanel& page) {
    page.setWidth(px(600.0f));
    m_art.draw(page, "burr", {112, 112});
    m_art.write(page, Hand::Title, "A short rest", 56.0f).setAlign(TextAlign::Center);
    m_art.write(page, Hand::Voice, "The day waits for you.", 26.0f, kFaded).setAlign(TextAlign::Center);
    m_art.draw(page, "sprig", {360, 54});
    const auto choice = [&](const char* text, std::function<void()> go) {
        m_art.button(page, text).setWidth(px(360.0f)).onClick(std::move(go));
    };
    choice("Back to the hill", [this] { openMenu(MenuPage::None); });
    choice("Settings", [this] { openMenu(MenuPage::Settings); });
    // Leaving either way saves (onExit). The title page starts the scene afresh.
    choice("Title page", [this] {
        Options opt = m_opt;
        opt.noTitle = opt.newGame = false;
        opt.startDay = -1;
        opt.startHour = -1.0f;
        app().setScene(std::make_unique<OrchardScene>(opt));
    });
    choice("Save and quit", [this] { app().quit(); });
}

void OrchardScene::fillSettings(UiPanel& page) {
    m_settings.fullScreen = app().window().fullscreen(); // the system may have changed it
    PlayerSettings& s = m_settings;
    page.setWidth(px(1240.0f));
    m_art.write(page, Hand::Title, "Settings", 56.0f).setAlign(TextAlign::Center);
    m_art.draw(page, "sprig", {360, 54});
    UiNode& columns = page.add<UiNode>();
    columns.row().setWidth(percent(100.0f)).setGap(56.0f);
    const auto column = [&]() -> UiNode& {
        UiNode& c = columns.add<UiNode>();
        c.setWidth(px(520.0f)).setGap(22.0f);
        return c;
    };
    UiNode& left = column();
    UiNode& right = column();
    const auto apply = [this] { applySettings(); };

    UiNode& sound = section(m_art, left, "Sound");
    const auto level = [&](const char* name, float& v) {
        slider(m_art, sound, name, {0.0f, 1.0f, 0.05f}, v, percentText, [&v, apply](float to) {
            v = to;
            apply();
        });
    };
    level("Everything", s.everything);
    level("Music", s.music);
    level("Wind and birds", s.nature);
    level("Tools and steps", s.effects);

    UiNode& screen = section(m_art, right, "Screen");
    const auto words = [](std::array<const char*, 4> names) {
        return [names](float v) { return std::string(names[static_cast<size_t>(std::lround(v))]); };
    };
    slider(m_art, screen, "Picture", {0.0f, 3.0f, 1.0f}, static_cast<float>(s.quality), words({"Low", "Medium", "High", "Ultra"}),
           [&s, apply](float v) {
               s.quality = static_cast<int>(std::lround(v));
               apply();
           });
    slider(m_art, screen, "Interface size", {0.0f, 3.0f, 1.0f}, static_cast<float>(s.interfaceSize),
           words({"Small", "Normal", "Large", "Largest"}), [&s](float v) { s.interfaceSize = static_cast<int>(std::lround(v)); });
    toggle(screen, "Full screen", s.fullScreen, [&s, apply](bool on) {
        s.fullScreen = on;
        apply();
    });
    toggle(screen, "V-sync", s.vsync, [&s, apply](bool on) {
        s.vsync = on;
        apply();
    });

    UiNode& looking = section(m_art, left, "Looking around");
    slider(m_art, looking, "Mouse speed", {0.2f, 3.0f, 0.1f}, s.mouseSpeed, percentText, [&s, apply](float v) {
        s.mouseSpeed = v;
        apply();
    });
    slider(m_art, looking, "Width of view", {50.0f, 90.0f, 5.0f}, s.viewAngle,
           [](float v) { return std::to_string(std::lround(v)) + "°"; }, [&s](float v) { s.viewAngle = v; });
    toggle(looking, "Flip the mouse up and down", s.flipMouse, [&s, apply](bool on) {
        s.flipMouse = on;
        apply();
    });

    UiNode& keys = section(m_art, right, "Keys");
    keys.setGap(10.0f);
    const auto pair = [&](const char* key, const char* what, const char* key2, const char* what2) {
        UiNode& row = keys.add<UiNode>();
        row.row().setGap(12.0f);
        for (const auto& [k, w] : {std::pair{key, what}, std::pair{key2, what2}}) {
            UiNode& one = row.add<UiNode>();
            one.row().setWidth(px(250.0f)).setGap(10.0f).setAlign(UiAlign::Center);
            m_art.key(one, k);
            m_art.write(one, Hand::Print, w, 21.0f, kFaded).wrap = false;
        }
    };
    pair("W A S D", "walk", "Shift", "hurry");
    pair("E", "interact", "J", "almanac");
    pair("1-3", "tools", "Esc", "this menu");

    UiNode& foot = page.add<UiNode>();
    foot.row().setGap(16.0f).setMargin(UiEdges(0.0f, 10.0f, 0.0f, 0.0f));
    m_art.button(foot, "Done").onClick([this] { closeMenuPage(); });
    m_art.button(foot, "Reset all").onClick([this] {
        m_settings = PlayerSettings{};
        applySettings();
        openMenu(MenuPage::Settings);
    });
}

// --- Keeping and applying ------------------------------------------------------------------

void OrchardScene::applySettings() {
    const PlayerSettings& s = m_settings;
    Audio& audio = app().audio();
    audio.setBusVolume(Bus::Master, s.everything * s.everything);
    audio.setBusVolume(Bus::Ambience, s.nature * s.nature);
    audio.setBusVolume(Bus::Sfx, s.effects * s.effects);
    audio.setBusVolume(Bus::Voice, s.effects * s.effects); // pages and buttons; updateAudio sets the music
    app().input().setMouseScale(vec2(s.mouseSpeed, s.flipMouse ? -s.mouseSpeed : s.mouseSpeed));
    if (app().window().fullscreen() != s.fullScreen) app().window().setFullscreen(s.fullScreen);
    // These two only when they change: the F1 panel and the command line have a say in them too.
    if (m_opt.vsyncInUse != s.vsync) app().gpu().setVsync(s.vsync);
    m_opt.vsyncInUse = s.vsync;
    if (m_opt.qualityInUse != s.quality) {
        m_opt.qualityInUse = s.quality;
        RenderSettings& now = app().renderer().settings();
        RenderSettings next = RenderSettings::forQuality(static_cast<Quality>(s.quality));
        next.depthOfField = now.depthOfField;
        next.antiAliasing = now.antiAliasing;
        next.dlssMode = now.dlssMode;
        next.rayTracing = now.rayTracing;
        next.rtSamples = now.rtSamples;
        next.rtBounces = now.rtBounces;
        next.rayReconstruction = now.rayReconstruction;
        now = next;
    }
}

void OrchardScene::loadSettings() {
    if (m_opt.selftest || m_opt.shot >= 0) return; // the same on every machine
    std::ifstream in(settingsPath(), std::ios::binary);
    if (in) {
        std::ostringstream text;
        text << in.rdbuf();
        m_settings = m_savedSettings = PlayerSettings::fromJson(text.str());
    }
    applySettings();
}

void OrchardScene::saveSettings() {
    if (m_settings == m_savedSettings || m_opt.selftest || m_opt.shot >= 0) return;
    std::ofstream out(settingsPath(), std::ios::binary | std::ios::trunc);
    out << m_settings.toJson();
    if (out) m_savedSettings = m_settings;
    else SD_WARN("Hollow Orchard: could not write {}", settingsPath());
}

} // namespace ho
