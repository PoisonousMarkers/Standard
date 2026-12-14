#include "debug/FreeCamera.h"
#include "platform/Window.h"
#include <cmath>

namespace sd {

void FreeCameraController::syncFrom(const Camera& cam) {
    vec3 f = cam.forward();
    m_yaw = std::atan2(-f.x, -f.z);
    m_pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
}

void FreeCameraController::update(Camera& cam, const Input& input, Window& window, float dt) {
    bool looking = input.held(MouseButton::Right);
    if (looking != window.relativeMouse()) window.setRelativeMouse(looking);
    if (looking) {
        vec2 d = input.mouseDelta();
        m_yaw -= d.x * lookSensitivity;
        m_pitch -= d.y * lookSensitivity;
        m_pitch = math::clamp(m_pitch, -1.55f, 1.55f);
    }
    cam.rotation = math::fromYawPitch(m_yaw, m_pitch);

    vec3 move{input.axis(SDL_SCANCODE_A, SDL_SCANCODE_D), input.axis(SDL_SCANCODE_Q, SDL_SCANCODE_E),
              input.axis(SDL_SCANCODE_S, SDL_SCANCODE_W)};
    if (glm::dot(move, move) > 0.0f) {
        float speed = moveSpeed * (input.held(SDL_SCANCODE_LSHIFT) ? fastMultiplier : 1.0f);
        vec3 dir = cam.right() * move.x + math::kUp * move.y + cam.forward() * move.z;
        cam.position += glm::normalize(dir) * speed * dt;
    }
}

} // namespace sd
