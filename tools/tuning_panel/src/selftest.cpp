// "gameplay: tuning-panel": opens the panel over an empty scene with real key and mouse events,
// clicks a slider, and checks what is changed, saved, loaded and reset.
#include "TuningPanel.h"
#include "core/Log.h"
#include "app/Scene.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

using namespace sd;

namespace {

struct Values {
    float speed = 2.0f;
    float written = 1.0f; // a field the "game" owns
    bool on = false;
    vec3 place{1.0f, 2.0f, 3.0f}; // no range
};

const ComponentInfo& valuesInfo() {
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "Values";
        ComponentBuilder<Values>(i).field("On", &Values::on).field("Place", &Values::place).field("Written", &Values::written).field("Speed", &Values::speed, {.min = 0, .max = 10});
        return i;
    }();
    return info;
}

bool g_ok = true;
void check(bool ok, const char* what) {
    SD_INFO("Tuning panel selftest: {} {}", ok ? "ok    " : "FAILED", what);
    g_ok = g_ok && ok;
}

class TestScene final : public Scene {
public:
    Values values, preview;
    TuningPanel* panel = nullptr;
    std::string file;
    bool second = false;

    void update(float) override {
        const SDL_WindowID window = SDL_GetWindowID(app().window().handle());
        const auto key = [&](SDL_Scancode code) {
            SDL_Event e{};
            e.type = SDL_EVENT_KEY_DOWN;
            e.key.windowID = window;
            e.key.scancode = code;
            e.key.down = true;
            SDL_PushEvent(&e);
            e.type = SDL_EVENT_KEY_UP;
            e.key.down = false;
            SDL_PushEvent(&e);
        };
        const auto move = [&](float x, float y) {
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.windowID = window;
            e.motion.x = x;
            e.motion.y = y;
            SDL_PushEvent(&e);
        };
        const auto button = [&](bool down, float x, float y) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
            e.button.windowID = window;
            e.button.button = SDL_BUTTON_LEFT;
            e.button.down = down;
            e.button.x = x;
            e.button.y = y;
            SDL_PushEvent(&e);
        };
        ++m_frame;
        if (second) { // a new start with the file of the first
            if (m_frame != 3) return;
            check(values.speed == 9.0f, "the next start puts the saved value back");
            check(preview.speed == 2.0f, "a session-only preview ignores saved settings");
            check(values.written == 5.0f, "a field that was left out keeps the game's value");
            app().quit();
            return;
        }
        switch (m_frame) {
        case 2:
            app().window().setRelativeMouse(true); // as a first-person game has it
            check(!panel->visible(), "the panel starts closed");
            key(SDL_SCANCODE_F1);
            break;
        case 5:
            check(panel->hasMouse() && !app().window().relativeMouse(), "F1 opens it and frees the mouse");
            move(600.0f, 300.0f);
            break;
        case 7: button(true, 600.0f, 300.0f); break;
        case 8: button(false, 600.0f, 300.0f); break;
        case 10:
            check(panel->visible() && !panel->hasMouse() && app().window().relativeMouse(), "a click on the game gives the mouse back and leaves the panel up");
            key(SDL_SCANCODE_F1);
            break;
        case 12: check(panel->hasMouse(), "F1 goes back to the sliders"); break;
        default:
            if (m_frame <= 12) break;
            if (values.speed == 2.0f) { // click up the value column until the last row, the slider, is hit
                const int n = m_frame - 13;
                const float y = 500.0f - 8.0f * static_cast<float>(n / 5);
                if (n % 5 == 0) move(kColumn, y);
                if (n % 5 == 2) button(true, kColumn, y);
                if (n % 5 == 4) button(false, kColumn, y);
                if (y > 100.0f) break;
            }
            if (m_changedAt == 0) {
                button(false, kColumn, 110.0f);
                check(values.speed != 2.0f, "clicking a slider changes the value at once");
                m_changedAt = SDL_GetTicks();
            }
            if (SDL_GetTicks() - m_changedAt < 1500) break; // well after the save delay
            if (m_closedAt == 0) {
                std::ifstream in(std::filesystem::path(std::u8string(file.begin(), file.end())));
                const Json j = Json::parse(in, nullptr, false);
                check(j.is_object() && j.contains("Feel") && j["Feel"].size() == 1 && j["Feel"].contains("Speed"), "only the changed value is saved");
                key(SDL_SCANCODE_F1);
                m_closedAt = m_frame;
            } else if (m_frame == m_closedAt + 3) {
                check(!panel->visible() && app().window().relativeMouse(), "F1 closes it and gives the mouse back");
                app().quit();
            }
            break;
        }
    }

private:
    static constexpr float kColumn = 280.0f; // across the first section's sliders
    int m_frame = 0, m_closedAt = 0;
    Uint64 m_changedAt = 0;
};

int runOnce(int argc, char** argv, const std::string& file, bool second) {
    AppConfig cfg;
    cfg.window.title = "Tuning panel selftest";
    cfg.window.width = 800;
    cfg.window.height = 600;
    cfg.srgbSwapchain = false;
    cfg.appName = "TuningPanel-selftest";
    Application app(cfg, argc, argv);
    auto scene = std::make_unique<TestScene>();
    TestScene* s = scene.get();
    s->file = file;
    s->second = second;
    if (second) s->values.written = 5.0f;
    auto panel = std::make_unique<TuningPanel>(TuningPanel::Config{.file = file});
    panel->add({.name = "Feel", .info = &valuesInfo(), .object = [s] { return &s->values; }, .except = {"Written"}, .open = true});
    if (second) panel->add({.name = "Preview", .info = &valuesInfo(), .object = [s] { return &s->preview; }, .sessionOnly = true});
    s->panel = panel.get();
    app.setScene(std::move(scene));
    app.attachLayer(std::move(panel));
    return app.run();
}

} // namespace

int main(int argc, char** argv) {
    char* pref = SDL_GetPrefPath("Standard", "TuningPanel-selftest");
    const std::string file = std::string(pref ? pref : "") + "tuning.json";
    SDL_free(pref);
    const std::filesystem::path path(std::u8string(file.begin(), file.end()));
    std::error_code ec;
    std::filesystem::remove(path, ec);
    int code = runOnce(argc, argv, file, false);
    std::ofstream(path) << R"({"Feel": {"Speed": 9, "Written": 7}, "Preview": {"Speed": 8}})";
    if (code == 0) code = runOnce(argc, argv, file, true);
    std::filesystem::remove(path, ec);
    return code != 0 ? code : g_ok ? 0 : 1;
}
