#include "input/Input.h"

namespace sd {

void Input::beginFrame() {
    m_prevKeys = m_keys;
    m_prevMouse = m_mouse;
    m_mouseDelta = vec2(0.0f);
    m_wheel = 0.0f;
}

void Input::onKey(Key key, bool down) {
    if (!valid(key)) return;
    if (down && !m_keys[key]) m_latchedPressed[key] = true;
    m_keys[key] = down;
}

void Input::onMouseButton(MouseButton button, bool down) {
    int i = idx(button);
    if (i >= 0 && i < 5) m_mouse[i] = down;
}

void Input::onMouseMove(vec2 position, vec2 delta) {
    m_mousePos = position;
    m_mouseDelta += delta;
}

void Input::onMouseWheel(float dy) { m_wheel += dy; }

void Input::onFocusLost() {
    m_keys.fill(false);
    m_mouse.fill(false);
}

} // namespace sd
