#pragma once
// The settings: one page over whatever is open, for every scene that has a UI and a Tuning. It changes the tuning at
// once and keeps the choices in settings.json in the player's folder, which wins over movement.json.
//
//   m_settings.open(*this, m_tuning);   // in a yard or a raid: openSettings(), which also sets the volume
//
// The scene has to call useArt and applyUiLook before, as for its other pages.
#include "Tuning.h"
#include <memory>
#include <optional>

namespace wl {

// --- settings.json ----------------------------------------------------------------------------
void applyFullscreen(Application& app, bool enabled);
std::optional<bool> fullscreenShortcut(Application& app); // new mode on F11, empty otherwise
void loadSettings(Application& app, Tuning& t);
void saveSettings(Application& app, Tuning& t);
std::string settingsPath(Application& app); // empty: there is no such folder
// The same as text. Only what the page changes is read and written: what else is in the file stays in it.
bool readSettings(Tuning& t, const std::string& text, std::string* error = nullptr);
std::string writeSettings(Tuning& t, const std::string& before = {});
const std::vector<std::string>& settingNames(); // as in movement.json: the live panel leaves them out

// --- The page ---------------------------------------------------------------------------------
// The rows of one part of it. What `get` gives is shown; `set` is called when the player moves it.
class SettingsRows {
public:
    SettingsRows(UiNode& parent, std::function<void()> changed) : m_parent(parent), m_changed(std::move(changed)) {}
    UiSlider& slider(const std::string& name, const std::string& hint, float low, float high, float step, int decimals, float now, std::function<void(float)> set);
    UiToggle& toggle(const std::string& name, const std::string& hint, bool now, std::function<void(bool)> set);

private:
    UiNode& row(const std::string& name, const std::string& hint);
    UiNode& m_parent;
    std::function<void()> m_changed;
};

struct SettingsActions {
    std::function<void()> changed; // after every change: the volume, say, has to be given to the sounds
    bool keep = true;              // no: settings.json is neither read nor written (self-tests, screenshots)
};

class SettingsPage {
public:
    // One more part, under the shorter of the two columns; before the page is opened. For the picture's settings.
    void add(std::string sign, std::string name, std::function<void(SettingsRows&)> fill);

    // `t` must outlive the page. Esc, B or Done closes it, and what was chosen before has the focus again.
    void open(Scene& scene, Tuning& t, SettingsActions actions = {});
    void close();
    bool visible() const;

private:
    struct Impl;
    std::shared_ptr<Impl> m;
    struct Part {
        std::string sign, name;
        std::function<void(SettingsRows&)> fill;
    };
    std::vector<Part> m_more;
};

} // namespace wl
