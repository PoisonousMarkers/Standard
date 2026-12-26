#pragma once
// A panel of live sliders over a running game, for finding the values that feel right.
//
//   auto panel = std::make_unique<TuningPanel>(TuningPanel::Config{.file = prefPath + "tuning.json"});
//   panel->add({.name = "Movement", .info = &tuningInfo(), .object = [&] { return &g_tuning; }});
//   panel->add({.name = "Look", .info = &postProcessInfo(), .object = [&] { return &scene->environment.post; }});
//   app.attachLayer(std::move(panel));      // cfg.srgbSwapchain = false: ImGui draws to the swapchain
//
// Any struct described with ComponentBuilder can be a section (Reflection.h), and so can the
// engine's own PostProcess, Environment and RenderSettings (SettingsReflection.h). The key (F1)
// opens the panel and frees the mouse; a click on the game gives the mouse back to it and leaves
// the panel up, so a value can be changed and tried without closing anything.
//
// Values that differ from the game's own are saved to `file` as they change and put back at the
// next start. Copy puts the same JSON on the clipboard.
#include "app/Application.h"
#include "scene/Reflection.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sd {

struct TuningSection {
    // Heading, and the key in the file. Sections added one after the other with the same name
    // share both (their field names must differ).
    std::string name;
    const ComponentInfo* info = nullptr;
    // Where the values are now; asked every frame, so it may be null (hidden) for a while. A new
    // address is taken for a new object with the game's own values.
    std::function<void*()> object = {};
    std::vector<std::string> only = {};   // these fields, in this order; empty = all of them
    std::vector<std::string> except = {}; // left out: fields the game itself writes every frame
    bool open = false;                    // unfolded at the start
    bool sessionOnly = false;             // live preview: include in clipboard, never read or write to disk
};

class TuningPanel final : public AppLayer {
public:
    struct Config {
        std::string file = {}; // UTF-8 path; empty = nothing is loaded or saved
        SDL_Scancode key = SDL_SCANCODE_F1;
        bool visible = false; // open at the start
        // Whether the game would have the mouse captured now (playing, not in a menu). Needed by
        // a game that opens menus while the panel is up; without it, what the mouse was when the
        // panel took it counts.
        std::function<bool()> gameWantsMouse = {};
    };

    explicit TuningPanel(Config config);
    ~TuningPanel() override;

    void add(TuningSection section);

    bool visible() const { return m_visible; }
    // The pointer is on the panel (it frees and recaptures the mouse itself).
    bool hasMouse() const { return m_visible && m_hasMouse; }

    void onAttach(Application& app) override;
    void onDetach() override;
    bool onEvent(SDL_Event& event) override;
    void onFrame(float dt) override;

private:
    struct Section;
    void bindSections();
    void takeMouse();
    void giveMouseBack();
    bool drawHeading(const Section& section);
    void drawSection(Section& section);
    void resetAll();
    std::string changedJson(bool forFile = false) const;
    void load();
    void save();

    Config m_config;
    Application* m_app = nullptr;
    std::vector<std::unique_ptr<Section>> m_sections;
    void* m_context = nullptr; // ImGuiContext
    std::string m_filter;
    std::string m_message; // last thing done, shown under the buttons
    float m_scale = 1.0f;
    float m_saveIn = 0.0f; // seconds until the changes are written; 0 = nothing to write
    bool m_visible = false;
    bool m_hasMouse = false;    // the pointer belongs to the panel
    bool m_gameWantsMouse = false; // the game had it captured, and gets it back
};

} // namespace sd
