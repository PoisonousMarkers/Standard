#include "input/Input.h"
#include <algorithm>
#include <cmath>

namespace sd {

void Input::beginFrame() {
    m_prevKeys = m_keys;
    m_prevMouse = m_mouse;
    for (size_t i = 0; i < m_mouse.size(); ++i)
        if (m_releaseNext[i]) m_mouse[i] = m_releaseNext[i] = false;
    for (const Key k : m_keysUpNext) m_keys[k] = false;
    m_keysUpNext.clear();
    m_mouseDelta = vec2(0.0f);
    m_wheel = 0.0f;
    m_mouseBlocked = false;
    m_eatenKeys.fill(false);
    m_text.clear();
    m_padsAdded = 0;
    m_padsRemoved = 0;
    for (Pad& p : m_pads) {
        p.prev = p.buttons;
        for (size_t i = 0; i < p.buttons.size(); ++i)
            if (p.releaseNext[i]) p.buttons[i] = p.releaseNext[i] = false;
        p.eaten.fill(false);
    }
}

void Input::onKey(Key key, bool down) {
    if (!valid(key)) return;
    if (down && !m_keys[key]) m_latchedPressed[key] = true;
    // Down and up within one frame stays down until the next, like a click (onMouseButton).
    std::erase(m_keysUpNext, key);
    if (!down && m_keys[key] && !m_prevKeys[key]) m_keysUpNext.push_back(key);
    else m_keys[key] = down;
    m_lastDevice = InputDevice::KeyboardMouse;
}

void Input::onMouseButton(MouseButton button, bool down) {
    const auto i = static_cast<size_t>(idx(button));
    if (i < m_mouse.size()) {
        if (down && !m_mouse[i]) m_latchedMouse[i] = true;
        // Pressed and released within one frame (a quick click, or a slow frame): keep it down
        // until the next frame, so there is a press to see and then a release.
        m_releaseNext[i] = !down && m_mouse[i] && !m_prevMouse[i];
        if (!m_releaseNext[i]) m_mouse[i] = down;
    }
    m_lastDevice = InputDevice::KeyboardMouse;
}

void Input::onMouseMove(vec2 position, vec2 delta) {
    m_mousePos = position;
    m_mouseDelta += delta;
    if (delta.x != 0.0f || delta.y != 0.0f) m_lastDevice = InputDevice::KeyboardMouse;
}

void Input::onMouseWheel(float dy) { m_wheel += dy; }

void Input::onFocusLost() {
    // The player let go of no key or button, so none reads as released (a mouse drag does end).
    m_keys.fill(false);
    m_prevKeys.fill(false);
    m_keysUpNext.clear();
    m_mouse.fill(false);
    m_releaseNext.fill(false);
    for (Pad& p : m_pads) {
        p.buttons.fill(false);
        p.prev.fill(false);
        p.releaseNext.fill(false);
    }
}

void Input::onTextInput(std::string_view utf8) { m_text += utf8; }

Input::Pad* Input::findPad(u32 id) {
    for (Pad& p : m_pads)
        if (p.id == id) return &p;
    return nullptr;
}

void Input::onGamepadAdded(u32 id) {
    if (findPad(id)) return;
    Pad p;
    p.id = id;
    m_pads.push_back(p);
    ++m_padsAdded;
}

void Input::onGamepadRemoved(u32 id) {
    auto it = std::find_if(m_pads.begin(), m_pads.end(), [id](const Pad& p) { return p.id == id; });
    if (it == m_pads.end()) return;
    m_pads.erase(it);
    ++m_padsRemoved;
}

void Input::onGamepadButton(u32 id, GamepadButton button, bool down) {
    if (!valid(button)) return;
    Pad* p = findPad(id);
    if (!p) { // events can arrive before (or without) the added event
        onGamepadAdded(id);
        p = findPad(id);
    }
    const auto b = static_cast<size_t>(button);
    if (down && !p->buttons[b]) p->latched[b] = true;
    p->releaseNext[b] = !down && p->buttons[b] && !p->prev[b];
    if (!p->releaseNext[b]) p->buttons[b] = down;
    m_lastDevice = InputDevice::Gamepad;
}

void Input::onGamepadAxis(u32 id, GamepadAxis axis, float value) {
    if (axis <= SDL_GAMEPAD_AXIS_INVALID || axis >= kPadAxes) return;
    Pad* p = findPad(id);
    if (!p) {
        onGamepadAdded(id);
        p = findPad(id);
    }
    p->axes[static_cast<size_t>(axis)] = std::clamp(value, -1.0f, 1.0f);
    if (std::fabs(value) > 0.5f) m_lastDevice = InputDevice::Gamepad;
}

bool Input::held(GamepadButton b, int pad) const {
    if (!valid(b)) return false;
    const auto i = static_cast<size_t>(b);
    for (int k = 0; k < gamepadCount(); ++k)
        if ((pad < 0 || pad == k) && m_pads[static_cast<size_t>(k)].buttons[i]) return true;
    return false;
}

bool Input::pressed(GamepadButton b, int pad) const {
    if (!valid(b)) return false;
    const auto i = static_cast<size_t>(b);
    for (int k = 0; k < gamepadCount(); ++k) {
        const Pad& p = m_pads[static_cast<size_t>(k)];
        if ((pad < 0 || pad == k) && p.buttons[i] && !p.prev[i] && !p.eaten[i]) return true;
    }
    return false;
}

bool Input::released(GamepadButton b, int pad) const {
    if (!valid(b)) return false;
    const auto i = static_cast<size_t>(b);
    for (int k = 0; k < gamepadCount(); ++k) {
        const Pad& p = m_pads[static_cast<size_t>(k)];
        if ((pad < 0 || pad == k) && !p.buttons[i] && p.prev[i]) return true;
    }
    return false;
}

bool Input::pressedSinceLastStep(GamepadButton b, int pad) const {
    if (!valid(b)) return false;
    const auto i = static_cast<size_t>(b);
    for (int k = 0; k < gamepadCount(); ++k)
        if ((pad < 0 || pad == k) && m_pads[static_cast<size_t>(k)].latched[i]) return true;
    return false;
}

float Input::axis(GamepadAxis a, int pad) const {
    if (a <= SDL_GAMEPAD_AXIS_INVALID || a >= kPadAxes) return 0.0f;
    const auto i = static_cast<size_t>(a);
    float best = 0.0f;
    for (int k = 0; k < gamepadCount(); ++k) {
        if (pad >= 0 && pad != k) continue;
        const float v = m_pads[static_cast<size_t>(k)].axes[i];
        if (std::fabs(v) > std::fabs(best)) best = v;
    }
    const float dz = std::clamp(gamepadDeadZone, 0.0f, 0.95f);
    const float mag = std::fabs(best);
    if (mag <= dz) return 0.0f;
    return std::copysign((mag - dz) / (1.0f - dz), best);
}

void Input::consumePress(Key key) {
    if (!valid(key)) return;
    m_eatenKeys[key] = true;
    m_latchedPressed[key] = false;
}

void Input::consumePress(GamepadButton b) {
    if (!valid(b)) return;
    const auto i = static_cast<size_t>(b);
    for (Pad& p : m_pads) {
        if (p.buttons[i] && !p.prev[i]) {
            p.eaten[i] = true;
            p.latched[i] = false;
        }
    }
}

void Input::consumeStepEdges() {
    m_latchedPressed.fill(false);
    m_latchedMouse.fill(false);
    for (Pad& p : m_pads) p.latched.fill(false);
}

} // namespace sd
