#pragma once
// Painted storybook look (SD_SANDBOX_SCENE=storybook): a small orchard on a summer afternoon
// (apple trees, a stone cottage, a fence, a deer, a hare and a scarecrow) rendered with
// PostProcess::painterly. The deer and the scarecrow are made things: PaintLayer flakes their
// paint off and shows clean, gridded geometry underneath, which the painterly pass leaves crisp.
// Keys: P painterly on / off, 1-5 paint loss of the deer (0, 0.15, 0.35, 0.6, 1), G seam
// glow, B boil (redrawn wobble), [ ] brush size, F1 free camera, H help, Esc quit.
// SD_STORYBOOK_PAINT=0 starts with the painterly pass off; SD_STORYBOOK_SHOT=1 frames the deer,
// 2 its flank from close by (C steps through the shots).
#include <Standard.h>
#include <functional>
#include <memory>

namespace sd::sandbox {

class StorybookScene : public Scene {
public:
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void renderOverlay(Renderer& renderer) override;

    std::function<std::unique_ptr<Scene>()> makeShowcase;

private:
    Entity part(Entity parent, MeshRef mesh, const vec3& position, const vec3& scale, const vec4& color,
                const quat& rotation = quat(1, 0, 0, 0), float roughness = 0.8f);
    void appleTree(const vec3& base, float size, int seed);
    Entity deer(const vec3& base, float yaw);
    Entity hare(const vec3& base, float yaw);
    void setCamera();

    MeshRef m_cube, m_sphere, m_ground;
    ModelRef m_figure;
    Entity m_deer = kNullEntity;
    Entity m_hare = kNullEntity;
    Entity m_scarecrow = kNullEntity;
    FreeCameraController m_freeController;
    bool m_freeCam = false;
    bool m_help = true;
    int m_shot = 0;
    float m_time = 0.0f;
    float m_painterly = 1.0f;
};

} // namespace sd::sandbox
