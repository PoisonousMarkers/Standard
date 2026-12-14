#pragma once
// Fly-through debug camera. Hold right mouse to look; WASD to move, Q/E down/up,
// Shift for speed.
#include "input/Input.h"
#include "render/Camera.h"

namespace sd {

class Window;

class FreeCameraController {
public:
    float moveSpeed = 6.0f;
    float fastMultiplier = 4.0f;
    float lookSensitivity = 0.0025f;

    void syncFrom(const Camera& cam); // take yaw/pitch from an existing camera
    void update(Camera& cam, const Input& input, Window& window, float dt);

private:
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
};

} // namespace sd
