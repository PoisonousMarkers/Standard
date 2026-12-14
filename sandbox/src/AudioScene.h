#pragma once
// 3D audio showcase for the sandbox (SD_SANDBOX_SCENE=audio, or key 8 from the
// showcase): looping AudioSource emitters (campfire, wind chimes, a humming
// generator behind a wall for occlusion), a drone circling fast for doppler, and a
// cave with a ReverbZone and dripping water inside. F claps (a random sound group)
// at your feet: try it in the cave. The HUD shows the buses, voices and reverb.
// Sounds come from tools/make_sandbox_sounds.py.
#include <Standard.h>
#include <functional>
#include <memory>

namespace sd::sandbox {

class AudioScene : public Scene {
public:
    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;

    // Key 1 switches to the scene this makes (the showcase lives in main.cpp).
    std::function<std::unique_ptr<Scene>()> makeShowcase;

private:
    Entity addBlock(const vec3& centre, const vec3& size, const vec4& tint);
    Entity addEmitter(const char* name, const vec3& position, const AudioSource& source, const vec4& tint, float size);

    MeshRef m_cube;
    MeshRef m_sphere;
    std::unique_ptr<CharacterController> m_player;
    Entity m_ears = kNullEntity;
    Entity m_drone = kNullEntity;
    SoundGroup m_claps;
    float m_droneAngle = 0.0f;
    float m_yaw = 0.0f, m_pitch = -0.08f;
    float m_master = 1.0f;
    bool m_showMarkers = true;
};

} // namespace sd::sandbox
