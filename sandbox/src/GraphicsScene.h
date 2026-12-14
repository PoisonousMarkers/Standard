#pragma once
// Graphics showcase scene for the sandbox (SD_SANDBOX_SCENE=gfx, or key 3).
#include <Standard.h>

namespace sd::sandbox {

class GraphicsScene : public Scene {
public:
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;

private:
    void makeMaterial(Material& out, const char* kind);
    MeshRef tiledBox(vec3 size, float tile);
    void applyShot(int shot);
    void updateBench();

    FirstPersonController m_player;
    RenderSettings m_baseSettings;
    Entity m_lanternLight = kNullEntity;
    Entity m_flame = kNullEntity;
    float m_time = 0.0f;
    bool m_fixedShot = false;
    bool m_showHelp = true;
    bool m_spin = false;
    bool m_bench = false;
    int m_benchPreset = 0;
    int m_benchFrames = 0;
    u64 m_benchStart = 0;
};

} // namespace sd::sandbox
