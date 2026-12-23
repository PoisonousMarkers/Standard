#pragma once
// Keyboard, mouse and gamepad state with per-frame edges (pressed / released).
// Keys are SDL scancodes (physical key positions), e.g. SDL_SCANCODE_W.
// Gamepads use SDL's standard layout (SDL_GAMEPAD_BUTTON_SOUTH is A on Xbox, Cross on
// PlayStation); pads are numbered 0.. in connection order, and pad -1 means "any pad".
#include "core/Types.h"
#include "math/Math.h"
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

using Key = SDL_Scancode;

enum class MouseButton : u8 { Left = 0, Middle = 1, Right = 2, X1 = 3, X2 = 4 };

using GamepadButton = SDL_GamepadButton; // SDL_GAMEPAD_BUTTON_SOUTH, _DPAD_UP, _START, ...
using GamepadAxis = SDL_GamepadAxis;     // SDL_GAMEPAD_AXIS_LEFTX, ..., _LEFT_TRIGGER

/// The device the player touched last (UIs show focus highlights only for Keyboard / Gamepad).
enum class InputDevice : u8 { KeyboardMouse, Gamepad };

class Input {
public:
    // Called by the app once per rendered frame, before events are pumped.
    void beginFrame();

    // Event feeding (the platform layer calls these).
    void onKey(Key key, bool down);
    void onMouseButton(MouseButton button, bool down);
    void onMouseMove(vec2 position, vec2 delta);
    void onMouseWheel(float dy);
    void onFocusLost();
    void onTextInput(std::string_view utf8); // typed text (SDL_EVENT_TEXT_INPUT)
    // Gamepads, by SDL joystick instance id. Axis values are -1..1 (triggers 0..1).
    void onGamepadAdded(u32 id);
    void onGamepadRemoved(u32 id);
    void onGamepadButton(u32 id, GamepadButton button, bool down);
    void onGamepadAxis(u32 id, GamepadAxis axis, float value);

    // Queries. "pressed" and "released" are true only on the frame the change happened.
    bool held(Key key) const { return valid(key) && m_keys[key]; }
    bool pressed(Key key) const { return valid(key) && m_keys[key] && !m_prevKeys[key] && !m_eatenKeys[key]; }
    bool released(Key key) const { return valid(key) && !m_keys[key] && m_prevKeys[key]; }

    bool held(MouseButton b) const { return !m_mouseBlocked && rawHeld(b); }
    bool pressed(MouseButton b) const { return !m_mouseBlocked && rawPressed(b); }
    bool released(MouseButton b) const { return !m_mouseBlocked && rawReleased(b); }

    // Gamepad buttons (SDL_GamepadButton, e.g. SDL_GAMEPAD_BUTTON_SOUTH), from any connected pad.
    // (InputMap uses these int forms; they map onto the per-pad API below.)
    bool gamepadHeld(int button) const { return held(static_cast<GamepadButton>(button)); }
    bool gamepadPressed(int button) const { return pressed(static_cast<GamepadButton>(button)); }
    bool gamepadReleased(int button) const { return released(static_cast<GamepadButton>(button)); }

    vec2 mousePosition() const { return m_mousePos; }
    vec2 mouseDelta() const { return m_mouseDelta * m_mouseScale; }
    /// The player's mouse speed: mouseDelta() is multiplied by this (negative y flips up and down).
    void setMouseScale(vec2 scale) { m_mouseScale = scale; }
    vec2 mouseScale() const { return m_mouseScale; }
    float wheelDelta() const { return m_mouseBlocked ? 0.0f : m_wheel; }

    // -1, 0 or +1 from two keys; handy for movement axes.
    float axis(Key negative, Key positive) const {
        return (held(positive) ? 1.0f : 0.0f) - (held(negative) ? 1.0f : 0.0f);
    }

    // --- Gamepads ---
    int gamepadCount() const { return static_cast<int>(m_pads.size()); }
    bool gamepadConnected(int pad = 0) const { return pad >= 0 && pad < gamepadCount(); }
    /// SDL joystick instance id of a pad (0 if not connected).
    u32 gamepadId(int pad) const { return gamepadConnected(pad) ? m_pads[static_cast<size_t>(pad)].id : 0; }
    /// Pads connected / disconnected this frame (for "controller connected" toasts).
    int gamepadsAddedThisFrame() const { return m_padsAdded; }
    int gamepadsRemovedThisFrame() const { return m_padsRemoved; }
    bool held(GamepadButton b, int pad = -1) const;
    bool pressed(GamepadButton b, int pad = -1) const;
    bool released(GamepadButton b, int pad = -1) const;
    bool pressedSinceLastStep(GamepadButton b, int pad = -1) const;
    /// Axis value with the dead zone applied and the rest rescaled to 0..1 (sticks
    /// -1..1, +Y down as SDL reports it; triggers 0..1). With pad -1 the largest
    /// magnitude of any pad.
    float axis(GamepadAxis a, int pad = -1) const;
    vec2 leftStick(int pad = -1) const { return {axis(SDL_GAMEPAD_AXIS_LEFTX, pad), axis(SDL_GAMEPAD_AXIS_LEFTY, pad)}; }
    vec2 rightStick(int pad = -1) const { return {axis(SDL_GAMEPAD_AXIS_RIGHTX, pad), axis(SDL_GAMEPAD_AXIS_RIGHTY, pad)}; }
    float leftTrigger(int pad = -1) const { return axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, pad); }
    float rightTrigger(int pad = -1) const { return axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, pad); }
    float gamepadDeadZone = 0.2f;

    InputDevice lastDevice() const { return m_lastDevice; }

    // --- Text ---
    /// UTF-8 text typed this frame (only while text input is wanted, see below).
    const std::string& textInput() const { return m_text; }
    /// A text field asks for typed text (and the on-screen keyboard where there is
    /// one); the Application starts or stops SDL text input to match.
    void setTextInputWanted(bool on) { m_wantText = on; }
    bool textInputWanted() const { return m_wantText; }

    // --- Consumption (UI) ---
    /// Hides the mouse buttons and wheel from gameplay for this frame: held / pressed
    /// / released read false and wheelDelta 0. The UI calls it while the cursor is over
    /// a widget or dragging one. Read the true state with the raw* queries.
    void blockMouse() { m_mouseBlocked = true; }
    bool mouseBlocked() const { return m_mouseBlocked; }
    /// Eats this frame's press of a key or gamepad button (pressed and
    /// pressedSinceLastStep read false; held still works), e.g. Enter that clicked a button.
    void consumePress(Key key);
    void consumePress(GamepadButton b);
    bool rawHeld(MouseButton b) const { return m_mouse[idx(b)]; }
    bool rawPressed(MouseButton b) const { return m_mouse[idx(b)] && !m_prevMouse[idx(b)]; }
    bool rawReleased(MouseButton b) const { return !m_mouse[idx(b)] && m_prevMouse[idx(b)]; }
    float rawWheelDelta() const { return m_wheel; }

    // Fixed-step support: edges seen during a frame are latched until the next
    // fixed update consumes them, so a quick tap is never missed by the sim.
    bool pressedSinceLastStep(Key key) const { return valid(key) && m_latchedPressed[key]; }
    /// False while the UI has the mouse (blockMouse), like held and pressed.
    bool pressedSinceLastStep(MouseButton b) const { return !m_mouseBlocked && m_latchedMouse[idx(b)]; }
    /// Ends the fixed step: clears the latched presses of keys, mouse and gamepad buttons.
    void consumeStepEdges();

private:
    static constexpr int kKeyCount = SDL_SCANCODE_COUNT;
    static bool valid(Key k) { return k > SDL_SCANCODE_UNKNOWN && k < kKeyCount; }
    static int idx(MouseButton b) { return static_cast<int>(b); }

    std::array<bool, kKeyCount> m_keys{};
    std::array<bool, kKeyCount> m_prevKeys{};
    std::array<bool, kKeyCount> m_latchedPressed{};
    std::vector<Key> m_keysUpNext; // released in the frame they were pressed: go up next frame
    std::array<bool, 5> m_mouse{};
    std::array<bool, 5> m_prevMouse{};
    std::array<bool, 5> m_latchedMouse{};
    std::array<bool, 5> m_releaseNext{}; // released in the frame it was pressed: goes up next frame
    vec2 m_mousePos{0.0f};
    vec2 m_mouseDelta{0.0f};
    vec2 m_mouseScale{1.0f};
    float m_wheel = 0.0f;
    bool m_mouseBlocked = false;

    static constexpr int kPadButtons = SDL_GAMEPAD_BUTTON_COUNT;
    static constexpr int kPadAxes = SDL_GAMEPAD_AXIS_COUNT;
    struct Pad {
        u32 id = 0;
        std::array<bool, kPadButtons> buttons{};
        std::array<bool, kPadButtons> prev{};
        std::array<bool, kPadButtons> latched{};
        std::array<bool, kPadButtons> releaseNext{}; // as for the mouse
        std::array<bool, kPadButtons> eaten{}; // consumePress this frame
        std::array<float, kPadAxes> axes{};
    };
    static bool valid(GamepadButton b) { return b > SDL_GAMEPAD_BUTTON_INVALID && b < kPadButtons; }
    Pad* findPad(u32 id);
    std::vector<Pad> m_pads;
    int m_padsAdded = 0;
    int m_padsRemoved = 0;
    std::array<bool, kKeyCount> m_eatenKeys{};
    InputDevice m_lastDevice = InputDevice::KeyboardMouse;
    std::string m_text;
    bool m_wantText = false;
};

} // namespace sd
