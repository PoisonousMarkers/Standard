#pragma once
// Machines and guns built from separate parts (SD_SANDBOX_SCENE=machines): a small stand-in
// machine with a turning turret, status lamp, weak point and plates that break off, a crowd of
// them further away in simpler versions, and a gun whose parts can be swapped, with what that does
// to its numbers. The models are boxes from tools/make_part_models.py.
#include <Standard.h>
#include <vector>

namespace sd::sandbox {

class MachineScene : public Scene {
public:
    void onEnter() override;
    void update(float dt) override;
    void renderOverlay(Renderer& renderer) override;

private:
    enum class Mood { Working, Searching, Attacking };

    struct GunNumbers {
        float damage = 22.0f, spread = 2.0f, range = 60.0f, recoil = 1.0f, timeToAim = 0.2f, reload = 2.0f, heardFrom = 160.0f, weight = 3.4f;
        int magazine = 28;
    };

    Entity addRover(const Transform& at);
    void show(ModelParts& parts, Mood mood, float time) const;
    void breakNext(bool thrown);
    void swap(int step);
    void refit();

    ModelRef m_rover, m_gunModel;
    MeshRef m_cube;
    std::vector<Entity> m_crowd;
    std::vector<Entity> m_loose;
    Entity m_hero = kNullEntity, m_gun = kNullEntity;
    Mood m_mood = Mood::Working;
    float m_time = 0.0f;

    LoadoutCatalogue m_catalogue;
    Loadout m_loadout{"carbine", {}};
    GunNumbers m_numbers;
    const ComponentInfo* m_info = nullptr;
    int m_slot = 0;
    std::string m_message;

    FreeCameraController m_freeController;
    bool m_freeCam = false;
};

} // namespace sd::sandbox
