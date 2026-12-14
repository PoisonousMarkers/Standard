#pragma once
// Per-project settings, saved as project.json in the project's root folder (next to
// scenes/, data/...). The editor's Project Settings window edits them; games load
// them at start so the shipped game behaves like Play in the editor:
//
//   sd::ProjectSettings project;
//   project.load(sd::ProjectSettings::pathIn(sd::assets::root()));
//   app.applyProjectSettings(project); // input map, gravity, layers, timestep, render defaults, bus volumes
//   ...
//   if (app().inputMap().pressed("jump", app().input())) ...
//
// Missing files and fields keep their defaults, so a project without project.json
// runs as before.
#include "core/Types.h"
#include "input/InputMap.h"
#include "math/Math.h"
#include "render/RenderSettings.h"
#include <array>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace sd {

struct ProjectSettings {
    static constexpr const char* kFileName = "project.json";
    // Named physics layers: bit i of RigidBody::layer / collidesWith. The first four
    // are the engine's kLayerDefault, kLayerWall, kLayerInteractable, kLayerTrigger.
    static constexpr int kLayerCount = 8;

    // General
    std::string name = "Untitled Project";
    std::string startupScene; // project-relative, e.g. "scenes/main.scene.json"

    // Input: named actions (see input/InputMap.h).
    InputMap input;

    // Physics
    vec3 gravity{0.0f, -9.81f, 0.0f};
    double fixedHz = 60.0; // fixed simulation steps per second
    std::array<std::string, kLayerCount> layerNames{"Default", "Wall", "Interactable", "Trigger", "", "", "", ""};
    // Bit j of layerCollisions[i]: bodies on layer i and layer j may collide (kept symmetric).
    std::array<u32, kLayerCount> layerCollisions = defaultCollisions();

    // Tags the editor offers for entities (EntityTag). Any text works as a tag; this is
    // the project's list, like Unity's Tag Manager.
    std::vector<std::string> tags{"Player", "Enemy", "Pickup", "MainCamera"};

    // Rendering defaults for the game (the editor's Render panel stays per machine).
    RenderSettings render;

    // Audio: linear volume of each mixer bus, in audio/Mixer.h's Bus order (Master,
    // Music, Ambience, Sfx, Voice). The editor's Audio Mixer can save its faders here.
    std::array<float, 5> busVolumes{1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

    bool layersCollide(int a, int b) const;
    void setLayersCollide(int a, int b, bool collide); // sets both [a][b] and [b][a]
    // The matrix for PhysicsWorld::setLayerCollisionMatrix: 32 rows, layers past
    // kLayerCount collide with everything.
    std::array<u32, 32> collisionMatrix() const;

    void toJson(nlohmann::ordered_json& out) const;
    // Fields that are missing keep their current values. Problems go to `errors`.
    void fromJson(const nlohmann::ordered_json& in, std::vector<std::string>* errors = nullptr);
    bool save(const std::string& path) const;
    // False if the file is missing or not JSON (the settings are left as they were).
    bool load(const std::string& path, std::vector<std::string>* errors = nullptr);
    // <projectDir>/project.json
    static std::string pathIn(const std::string& projectDir);

    bool operator==(const ProjectSettings& o) const;

private:
    static std::array<u32, kLayerCount> defaultCollisions() {
        std::array<u32, kLayerCount> m{};
        m.fill((1u << kLayerCount) - 1u);
        return m;
    }
};

} // namespace sd
