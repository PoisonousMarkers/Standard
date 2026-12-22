#include "platform/Window.h"
#include "core/Log.h"
#include <SDL3/SDL.h>
#include <stdexcept>

namespace sd {

Window::Window(const WindowDesc& desc) {
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (desc.hidden) flags |= SDL_WINDOW_HIDDEN;
    m_window = SDL_CreateWindow(desc.title.c_str(), desc.width, desc.height, flags);
    if (!m_window) {
        SD_ERROR("SDL_CreateWindow failed: {}", SDL_GetError());
        throw std::runtime_error("Failed to create window");
    }
}

Window::~Window() {
    if (m_window) SDL_DestroyWindow(m_window);
}

int Window::width() const {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    return w;
}

int Window::height() const {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    return h;
}

float Window::aspect() const {
    int h = height();
    return h > 0 ? static_cast<float>(width()) / static_cast<float>(h) : 1.0f;
}

bool Window::minimized() const { return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_MINIMIZED) != 0; }

void Window::setTitle(const std::string& title) { SDL_SetWindowTitle(m_window, title.c_str()); }

void Window::setRelativeMouse(bool enabled) { SDL_SetWindowRelativeMouseMode(m_window, enabled); }

bool Window::relativeMouse() const { return SDL_GetWindowRelativeMouseMode(m_window); }

void Window::setFullscreen(bool enabled) {
    if (!SDL_SetWindowFullscreen(m_window, enabled)) SD_WARN("Could not change to {}: {}", enabled ? "full screen" : "a window", SDL_GetError());
}

bool Window::fullscreen() const { return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_FULLSCREEN) != 0; }

} // namespace sd
