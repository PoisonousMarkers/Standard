#pragma once
// Keyboard and mouse state with per-frame edges (pressed / released).
// Keys are SDL scancodes (physical key positions), e.g. SDL_SCANCODE_W.
#include "core/Types.h"
#include "math/Math.h"
#include <SDL3/SDL_scancode.h>
#include <array>

namespace sd {

using Key = SDL_Scancode;

enum class MouseButton : u8 { Left = 0, Middle = 1, Right = 2, X1 = 3, X2 = 4 };

class Input {
public:
    // Called by the app once per rendered frame, before events are pumped.
    void beginFrame();

    // Event feeding (the platform layer calls these).
    void onKey(Key key, bool down);
    void onMouseButton(MouseButton button, bool down);
    void onMouseMove(vec2 position, vec2 delta);
    void onMouseWheel(float dy);
    void onGamepadButton(int button, bool down); // SDL_GamepadButton (any connected pad)
    void onFocusLost();

    // Queries. "pressed" and "released" are true only on the frame the change happened.
    bool held(Key key) const { return valid(key) && m_keys[key]; }
    bool pressed(Key key) const { return valid(key) && m_keys[key] && !m_prevKeys[key]; }
    bool released(Key key) const { return valid(key) && !m_keys[key] && m_prevKeys[key]; }

    bool held(MouseButton b) const { return m_mouse[idx(b)]; }
    bool pressed(MouseButton b) const { return m_mouse[idx(b)] && !m_prevMouse[idx(b)]; }
    bool released(MouseButton b) const { return !m_mouse[idx(b)] && m_prevMouse[idx(b)]; }

    // Gamepad buttons (SDL_GamepadButton, e.g. SDL_GAMEPAD_BUTTON_SOUTH), from any connected pad.
    bool gamepadHeld(int button) const { return validPad(button) && m_pad[button]; }
    bool gamepadPressed(int button) const { return validPad(button) && m_pad[button] && !m_prevPad[button]; }
    bool gamepadReleased(int button) const { return validPad(button) && !m_pad[button] && m_prevPad[button]; }

    vec2 mousePosition() const { return m_mousePos; }
    vec2 mouseDelta() const { return m_mouseDelta; }
    float wheelDelta() const { return m_wheel; }

    // -1, 0 or +1 from two keys; handy for movement axes.
    float axis(Key negative, Key positive) const {
        return (held(positive) ? 1.0f : 0.0f) - (held(negative) ? 1.0f : 0.0f);
    }

    // Fixed-step support: edges seen during a frame are latched until the next
    // fixed update consumes them, so a quick tap is never missed by the sim.
    bool pressedSinceLastStep(Key key) const { return valid(key) && m_latchedPressed[key]; }
    void consumeStepEdges() { m_latchedPressed.fill(false); }

private:
    static constexpr int kKeyCount = SDL_SCANCODE_COUNT;
    static bool valid(Key k) { return k > SDL_SCANCODE_UNKNOWN && k < kKeyCount; }
    static int idx(MouseButton b) { return static_cast<int>(b); }
    static constexpr int kPadButtons = 32;
    static bool validPad(int b) { return b >= 0 && b < kPadButtons; }

    std::array<bool, kKeyCount> m_keys{};
    std::array<bool, kKeyCount> m_prevKeys{};
    std::array<bool, kKeyCount> m_latchedPressed{};
    std::array<bool, 5> m_mouse{};
    std::array<bool, 5> m_prevMouse{};
    std::array<bool, kPadButtons> m_pad{};
    std::array<bool, kPadButtons> m_prevPad{};
    vec2 m_mousePos{0.0f};
    vec2 m_mouseDelta{0.0f};
    float m_wheel = 0.0f;
};

} // namespace sd
