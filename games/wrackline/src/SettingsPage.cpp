#include "SettingsPage.h"
#include "Fittings.h"
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <nlohmann/json.hpp>

namespace wl {

// --- settings.json ----------------------------------------------------------------------------

namespace {

// Section of movement.json, and what of it the page changes.
const std::pair<const char*, std::vector<std::string>> kKept[] = {
    {"Controls", {"Mouse Sensitivity", "Aiming Sensitivity", "Stick Speed", "Invert Up And Down", "Sprint Is A Toggle", "Crouch Is Held", "Aim Is A Toggle", "Screen Shake", "Hints", "Volume"}},
    {"Camera", {"Field Of View"}},
};

std::string readFile(const std::string& path) { // through SDL, whose paths are UTF-8 on every system
    size_t size = 0;
    char* data = path.empty() ? nullptr : static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
    std::string text = data ? std::string(data, size) : std::string();
    SDL_free(data);
    return text;
}

} // namespace

std::string settingsPath(Application& app) {
    char* pref = SDL_GetPrefPath(app.config().orgName.c_str(), app.config().appName.c_str());
    std::string path = pref ? std::string(pref) + "settings.json" : std::string();
    SDL_free(pref);
    return path;
}

const std::vector<std::string>& settingNames() {
    static const std::vector<std::string> all = [] {
        std::vector<std::string> out;
        for (const auto& [section, names] : kKept) out.insert(out.end(), names.begin(), names.end());
        return out;
    }();
    return all;
}

bool readSettings(Tuning& t, const std::string& text, std::string* error) {
    const Json j = Json::parse(text, nullptr, false, true);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "settings.json is not valid JSON, so it was not applied";
        return false;
    }
    Json ours = Json::object();
    for (const auto& [section, names] : kKept)
        for (const std::string& name : names)
            if (j.contains(section) && j[section].is_object() && j[section].contains(name)) ours[section][name] = j[section][name];
    return parseTuning(t, "movement", ours.dump(), error);
}

std::string writeSettings(Tuning& t, const std::string& before) {
    Json out = Json::parse(before, nullptr, false, true);
    if (!out.is_object()) out = Json::object();
    const Json all = Json::parse(writeTuning(t, "movement"));
    for (const auto& [section, names] : kKept)
        for (const std::string& name : names) {
            if (!out[section].is_object()) out[section] = Json::object();
            out[section][name] = all[section][name];
        }
    return out.dump(2) + "\n";
}

void applyFullscreen(Application& app, bool enabled) {
    if (!app.config().window.hidden && app.config().maxFrames <= 0 && app.window().fullscreen() != enabled)
        app.window().setFullscreen(enabled);
}

std::optional<bool> fullscreenShortcut(Application& app) {
    if (!app.input().pressed(SDL_SCANCODE_F11) || app.config().window.hidden || app.config().maxFrames > 0) return std::nullopt;
    const bool enabled = !app.window().fullscreen();
    applyFullscreen(app, enabled);
    // Keep the player's other choices, even when --quality overrides them for this run.
    const std::string path = settingsPath(app);
    if (!path.empty()) {
        Json out = Json::parse(readFile(path), nullptr, false, true);
        if (!out.is_object()) out = Json::object();
        if (!out["Graphics"].is_object()) out["Graphics"] = Json::object();
        out["Graphics"]["Fullscreen"] = enabled;
        const std::string text = out.dump(2) + "\n";
        if (!SDL_SaveFile(path.c_str(), text.data(), text.size())) SD_WARN("settings not saved: {}", SDL_GetError());
    }
    return enabled;
}

void loadSettings(Application& app, Tuning& t) {
    const std::string text = readFile(settingsPath(app));
    std::string error;
    if (!text.empty() && !readSettings(t, text, &error)) SD_WARN("{}", error);
}

void saveSettings(Application& app, Tuning& t) {
    const std::string path = settingsPath(app);
    if (path.empty()) return;
    const std::string text = writeSettings(t, readFile(path));
    if (!SDL_SaveFile(path.c_str(), text.data(), text.size())) SD_WARN("settings not saved: {}", SDL_GetError());
}

// --- Rows ---------------------------------------------------------------------------------------

namespace {
// The focus ring round a row says which one it is; the page is the same with a mouse, keys and a pad.
void rowLook(UiStyle& s) {
    for (UiVisual* v : {&s.normal, &s.hover, &s.pressed, &s.focused}) {
        v->accent = kCream;
        v->text = kCream;
    }
}
} // namespace

UiNode& SettingsRows::row(const std::string& name, const std::string& hint) {
    UiNode& r = m_parent.add<UiNode>();
    r.row().setAlign(UiAlign::Center).setGap(16.0f);
    UiNode& words = r.add<UiNode>();
    words.setWidth(fill(1.25f)).setGap(0.0f);
    label(words, name, 21.0f, kCream).setWidth(fill());
    if (!hint.empty()) label(words, hint, 17.0f, kSoft).setWidth(fill());
    return r;
}

UiSlider& SettingsRows::slider(const std::string& name, const std::string& hint, float low, float high, float step, int decimals, float now, std::function<void(float)> set) {
    UiSlider& s = row(name, hint).add<UiSlider>(low, high, now, step);
    s.setId("settings/" + name);
    s.setWidth(fill());
    s.decimals = decimals;
    s.style.fontSize = 20.0f;
    rowLook(s.style);
    s.onChange([set = std::move(set), changed = m_changed](float v) {
        set(v);
        if (changed) changed();
    });
    return s;
}

UiToggle& SettingsRows::toggle(const std::string& name, const std::string& hint, bool now, std::function<void(bool)> set) {
    UiNode& r = row(name, hint);
    UiToggle& t = r.add<UiToggle>("", now);
    t.setId("settings/" + name);
    rowLook(t.style);
    for (UiVisual* v : {&t.style.normal, &t.style.hover, &t.style.pressed, &t.style.focused}) {
        v->border = vec4(1.0f, 1.0f, 1.0f, 0.22f); // the track while it is off
        v->text = kInk;                            // the knob
    }
    t.onChange([set = std::move(set), changed = m_changed](float v) {
        set(v >= 0.5f);
        if (changed) changed();
    });
    return t;
}

// --- The page -----------------------------------------------------------------------------------

namespace {
// Keeps the focus: the pages under this one take it back when nobody has it.
struct Cover : UiPanel {
    UiNode* first = nullptr;
    void update(UiContext& ctx, float dt) override {
        UiPanel::update(ctx, dt);
        if (!shown()) return;
        for (const UiNode* n = ctx.focused(); n; n = n->parent())
            if (n == this) return;
        ctx.setFocus(first);
    }
};
} // namespace

struct SettingsPage::Impl {
    UiContext* ui = nullptr;
    Cover* page = nullptr;
    u32 focusedBefore = 0; // a handle: that button may be gone by then
    bool open = false;
};

void SettingsPage::add(std::string sign, std::string name, std::function<void(SettingsRows&)> fillRows) { m_more.push_back({std::move(sign), std::move(name), std::move(fillRows)}); }

void SettingsPage::open(Scene& scene, Tuning& t, SettingsActions actions) {
    if (visible()) return;
    UiContext& ui = scene.ui();
    if (!m || m->ui != &ui) {
        m = std::make_shared<Impl>();
        m->ui = &ui;
        m->page = &ui.root().add<Cover>();
    }
    if (actions.keep) loadSettings(scene.app(), t); // a scene that never read them would write its own over them
    Cover& page = *m->page;
    page.clearChildren();
    page.setIndexInParent(ui.root().children().size()); // over what was added since
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setPadding(UiEdges(0.0f)).setModal(true);
    page.setAlign(UiAlign::Center).setJustify(UiJustify::Center);
    flat(page, vec4(0.02f, 0.025f, 0.03f, 0.72f), 0.0f);
    page.onBack([this] {
        close();
        return true;
    });

    UiPanel& panel = page.add<UiPanel>();
    panel.setWidth(px(1320.0f)).setPadding(UiEdges(30.0f)).setGap(22.0f);
    panelLook(panel);
    fitIn(panel);
    UiNode& head = panel.add<UiNode>();
    plateLook(head);
    head.row().setAlign(UiAlign::Center).setGap(26.0f).setPadding(UiEdges(44.0f, 12.0f));
    vents(head, 48.0f);
    title(head, "Settings", 44.0f, kInk).setWidth(fill());
    seam(head, 62.0f);
    head.add<Lamp>();

    const auto changed = [scene = &scene, tuning = &t, actions] {
        if (actions.changed) actions.changed();
        if (actions.keep) saveSettings(scene->app(), *tuning);
    };
    ControlSettings& c = t.controls;
    std::vector<Part> parts;
    parts.push_back({"controls", "Controls", [&c](SettingsRows& rows) {
                         rows.slider("Look speed", "With the mouse", 0.1f, 3.0f, 0.05f, 2, c.sensitivity, [&c](float v) { c.sensitivity = v; });
                         rows.slider("Aiming speed", "Times both look speeds while you aim", 0.1f, 2.0f, 0.05f, 2, c.aimSensitivity, [&c](float v) { c.aimSensitivity = v; });
                         rows.slider("Stick speed", "Degrees a second on a gamepad", 30.0f, 500.0f, 10.0f, 0, c.stickSpeed, [&c](float v) { c.stickSpeed = v; });
                         rows.toggle("Inverted look", "Up looks down", c.invertY, [&c](bool on) { c.invertY = on; });
                         rows.toggle("Press once to sprint", "Off: hold the key", c.sprintToggle, [&c](bool on) { c.sprintToggle = on; });
                         rows.toggle("Press once to aim", "Off: hold the button", c.aimToggle, [&c](bool on) { c.aimToggle = on; });
                         rows.toggle("Press once to crouch", "Off: hold the key", !c.crouchHold, [&c](bool on) { c.crouchHold = !on; });
                     }});
    parts.push_back({"show", "View and sound", [&c, &t](SettingsRows& rows) {
                         rows.slider("Field of view", "Degrees, top to bottom. Aiming has its own", 50.0f, 70.0f, 1.0f, 0, t.camera.fov, [&t](float v) { t.camera.fov = v; });
                         rows.toggle("Camera shake", "When something heavy falls near you", c.shake, [&c](bool on) { c.shake = on; });
                         rows.toggle("Hints", "In the first raids of a new game", c.hints, [&c](bool on) { c.hints = on; });
                         rows.slider("Volume", "", 0.0f, 1.0f, 0.05f, 0, c.volume, [&c](float v) { c.volume = v; });
                     }});
    parts.insert(parts.end(), m_more.begin(), m_more.end());

    UiNode& columns = panel.add<UiNode>();
    columns.row().setGap(54.0f).setAlign(UiAlign::Start);
    UiNode* column[2];
    size_t rows[2] = {0, 0};
    for (UiNode*& n : column) {
        n = &columns.add<UiNode>();
        n->setWidth(fill()).setGap(26.0f);
    }
    for (const Part& p : parts) {
        const size_t side = rows[1] < rows[0] ? 1 : 0;
        UiNode& part = column[side]->add<UiNode>();
        part.setGap(12.0f);
        section(part, p.sign, p.name, 24.0f);
        SettingsRows list(part, changed);
        p.fill(list);
        rows[side] += part.children().size();
    }

    UiNode& foot = panel.add<UiNode>();
    foot.row().setAlign(UiAlign::Center).setGap(20.0f);
    label(foot, "Every change counts at once and is kept.", 18.0f, kSoft).setWidth(fill());
    SignButton& done = foot.add<SignButton>("Done");
    done.setId("settings/done");
    ceramicLook(done.style);
    done.style.bold = true;
    done.style.fontSize = 24.0f;
    done.focusRing = false;
    done.setPadding(UiEdges(60.0f, 12.0f));
    done.onClick([this] { close(); });

    page.first = column[0]->find("settings/Look speed"); // not in the page: what was cleared is still in there until the next frame
    m->focusedBefore = ui.focused() ? ui.focused()->handle() : 0;
    m->open = true;
    page.show(UiTransition::Fade, 0.12f);
    ui.setFocus(page.first);
}

void SettingsPage::close() {
    if (!visible()) return;
    m->open = false;
    m->page->hide(UiTransition::Fade, 0.10f);
    m->ui->setFocus(m->focusedBefore ? m->ui->byHandle(m->focusedBefore) : nullptr);
}

bool SettingsPage::visible() const { return m && m->open; }

} // namespace wl
