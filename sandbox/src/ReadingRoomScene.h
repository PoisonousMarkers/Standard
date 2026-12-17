#pragma once
// Realistic showcase for ray tracing and DLSS (SD_SANDBOX_SCENE=room, or F7 from the showcase):
// a sunlit reading room that the camera tours in slow shots, by day and then by lamplight.
// Turns ray tracing and DLSS on by itself where the GPU has them.
//
// The room is built in code. The furniture is photo-scanned models from polyhaven.com (CC0),
// which are not in the repository: tools/fetch_showcase_assets.py downloads them to
// build/showcase_assets (or point SD_SHOWCASE_ASSETS at a folder). Missing ones are left out.
#include <Standard.h>
#include "RoomMaterials.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sd::sandbox {

class ReadingRoomScene : public Scene {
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
    struct Shot {
        vec3 from, to;             // the camera glides between these
        vec3 lookFrom, lookTo;
        float fov;                 // degrees, vertical
        float focus;               // metres; 0 = what it looks at
        float aperture;
        bool evening;
    };
    // Changes a part's material; returns false to leave the part out.
    using Tweak = std::function<bool(const std::string& part, Material&)>;

    Entity add(const char* name, const MeshData& mesh, const Material& material, vec3 position = vec3(0.0f), float yaw = 0.0f);
    void solid(vec3 center, vec3 size);
    bool prop(const std::string& name, vec3 position, float yawDegrees, float scale = 1.0f, const Tweak& tweak = {});
    bool hasOwn(const std::string& name) const; // one of our own Blender models: blender/<name>.glb
    // A photo-scanned surface where it was downloaded, else the procedural one.
    Material surface(const char* photo, const char* resolution, room::MaterialImages (*procedural)(int), int size);
    void buildShell();
    void buildWindow(float z);
    void buildFireplace();
    void buildBookcase(float x, float width, int seed);
    void buildConsole(vec3 position);
    void furnish();
    void setEvening(bool evening);
    void applyShot(size_t index);

    std::string m_assets; // folder of the downloaded models, relative to the assets folder; "" = none
    std::vector<Shot> m_shots;
    size_t m_shot = 0;
    float m_shotTime = 0.0f;
    bool m_tour = true;
    bool m_frozen = false; // a fixed frame for captures
    bool m_evening = false;
    bool m_showHelp = true;
    bool m_holdZoom = false;   // for captures
    float m_zoom = 0.0f;       // 0 .. 1, walking around
    float m_time = 0.0f;

    Material m_oak, m_walnut, m_marble, m_plaster, m_trim, m_brass, m_rug, m_linen, m_iron;
    std::vector<Entity> m_lamps;   // lights that are on in the evening
    std::vector<float> m_lampPower;
    Entity m_fire = kNullEntity, m_flames = kNullEntity;
    std::vector<std::pair<Entity, float>> m_coals; // and how hot each glows
    FirstPersonController m_player;
    RenderSettings m_baseSettings;
};

} // namespace sd::sandbox
