#pragma once
#include "core/Types.h"
#include <string>

struct SDL_Window;

namespace sd {

struct WindowDesc {
    std::string title = "Standard";
    int width = 1280;
    int height = 720;
    bool resizable = true;
    bool hidden = false;
};

class Window {
public:
    explicit Window(const WindowDesc& desc);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    SDL_Window* handle() const { return m_window; }
    int width() const;           // size in pixels
    int height() const;
    float aspect() const;
    bool minimized() const;
    void setTitle(const std::string& title);
    void setRelativeMouse(bool enabled); // hide cursor and report raw deltas (FPS-style)
    bool relativeMouse() const;
    void setFullscreen(bool enabled); // borderless, at the desktop's resolution
    bool fullscreen() const;

private:
    SDL_Window* m_window = nullptr;
};

} // namespace sd
