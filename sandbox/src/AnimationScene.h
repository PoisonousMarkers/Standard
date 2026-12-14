#pragma once
// Skeletal animation showcase for the sandbox (SD_SANDBOX_SCENE=anim, or key 4 from the
// showcase): skinned glTF figures playing and cross-fading clips, with a light carried
// in one figure's hand.
#include <Standard.h>
#include <functional>
#include <memory>

namespace sd::sandbox {

class AnimationScene : public Scene {
public:
    void onEnter() override;
    void update(float dt) override;
    void renderOverlay(Renderer& renderer) override;

    // Key 1 switches to the scene this makes (the showcase lives in main.cpp).
    std::function<std::unique_ptr<Scene>()> makeShowcase;

private:
    void playOnHero(const char* clip);

    ModelRef m_figure;
    MeshRef m_cube, m_sphere;
    Entity m_hero = kNullEntity;
    Entity m_orb = kNullEntity;
    FreeCameraController m_freeController;
    bool m_freeCam = false;
    float m_fade = 0.3f;
};

} // namespace sd::sandbox
