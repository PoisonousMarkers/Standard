#pragma once
// Particle showcase for the sandbox (SD_SANDBOX_SCENE=particles, or key 6 from the
// showcase): every built-in preset on its own pedestal at night (fire, smoke, sparks,
// dust, rain, magic), with bloom and fog.
#include <Standard.h>
#include <functional>
#include <memory>

namespace sd::sandbox {

class ParticleScene : public Scene {
public:
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void renderOverlay(Renderer& renderer) override;

    // Key 1 switches to the scene this makes (the showcase lives in main.cpp).
    std::function<std::unique_ptr<Scene>()> makeShowcase;

private:
    MeshRef m_cube, m_floor;
    Entity m_emitters[6]{};
    Entity m_fireLight = kNullEntity;
    Entity m_magic = kNullEntity;
    FreeCameraController m_freeController;
    bool m_freeCam = false;
    float m_time = 0.0f;
};

} // namespace sd::sandbox
