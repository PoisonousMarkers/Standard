#pragma once
// Picture looks remain available for scripted comparisons. The live keys preview UI fonts.
#include <app/Application.h>
#include <functional>
#include <memory>
#include <render/RenderSettings.h>
#include <string>

namespace wl {

using namespace sd;

struct PictureLook {
    const char* name; // as shown
    const char* what; // one line about it
    void (*on)(PostProcess& p); // over what the scene wants, every frame afresh; nullptr: as it is
};

int pictureLooks();                    // how many
const PictureLook& pictureLook(int i); // 0 is the game's own
// By number, from 1 as shown, or by name in any case; -1 if there is none.
int pictureLookOf(const std::string& given);

class LookSwitch : public AppLayer {
public:
    explicit LookSwitch(int first = 0, bool told = true) : m_at(first), m_told(told) {}
    void onAttach(Application& app) override;
    void onDetach() override;
    void onFrame(float dt) override;

    int at() const { return m_at; }
    std::function<void(PostProcess&)> preview; // F1 changes only the renderer's copy, after the scene sets its look
    void show(int i); // with its name
    void startFonts(int first, bool remember, bool named);
    // For comparing: once the scene has stood for `settle` frames, a picture of it in every look, then the end.
    void takeAll(std::string folder, int settle = 30) { m_folder = std::move(folder), m_wait = settle, m_at = 0; }

    static constexpr SDL_Scancode kNext = SDL_SCANCODE_L, kBack = SDL_SCANCODE_O; // kNext held: the game's own. Not with Shift: you run with that
    static constexpr float kHold = 0.6f, kShown = 3.2f;  // s

private:
    class Card;
    Application* m_app = nullptr;
    int m_at = 0;
    std::string m_fontFile;
    bool m_fontCard = false;
    void changeFont(int i);
    bool m_told = true;    // the name is shown at all
    float m_held = 0.0f;
    float m_since = 1e6f;  // since it was changed
    bool m_down = false, m_backDown = false;
    std::string m_folder;  // takeAll
    int m_wait = 0;        // frames to the next picture
    void takeNext();
};

} // namespace wl
