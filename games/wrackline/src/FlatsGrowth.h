#pragma once
// What grows and lies on the open flats: tussocks, weed, shells and stones, thousands of them, each a small mesh that the
// renderer draws together with all others of its kind. tools/env/growth.py says where they stand (sites/flats.plants) and
// tools/env/plants.py models them (models/env/plant_growth.glb). Only to look at: nothing in the simulation knows of them.
//
// Plants shrink at the end of their reach. Stones and shells settle into the ground.
#include "FlatsLand.h"
#include "render/Model.h"

namespace wl {

class FlatsGrowth {
    static constexpr int kCells = 56, kVariants = 3, kLevels = 4;

public:
    FlatsGrowth(World& world, Renderer& renderer, const FlatsLand& land);
    ~FlatsGrowth();
    FlatsGrowth(const FlatsGrowth&) = delete;
    FlatsGrowth& operator=(const FlatsGrowth&) = delete;

    void update(const vec3& eye, float fovY, float dt, bool still); // radians

    // One kind as the file has it: how far it is seen (m), from where with fewer and fewer blades, how much the wind moves
    // it (radians), and whether it lies on the ground as that slopes or stands upright.
    struct Kind {
        std::string name;
        float reach = 0.0f, from[3] = {}, sway = 0.0f;
        bool lies = false;
        bool grass = false;
        bool rigid = false;
        void fade(Transform& t, float scale, float remaining, float thin, float height) const;
        u8 level(float distance, u8 previous = kLevels) const;
    };
    struct Plant {
        float x = 0.0f, z = 0.0f, yaw = 0.0f, scale = 1.0f, tone = 1.0f; // m from the middle of the map; tone: 0..1
        u8 kind = 0, variant = 0;
    };
    // The file: "WLPL", u32 2, u32 kinds, then for each char[16], 5 floats, u32 lies, u32 many, and then all plants, 8 bytes each:
    // u16 x, u16 z over the map's 900 m, u8 yaw, u8 scale (100 is 1), u8 tone, u8 variant. False: it is not that.
    static bool read(const std::vector<u8>& bytes, std::vector<Kind>& kinds, std::vector<Plant>& plants);

private:
    static constexpr float kCell = FlatsLand::kSize / static_cast<float>(kCells);
    struct Stand {
        vec3 at;
        quat turn;
        float scale, tone;
        u8 kind, variant;
        u8 level = kLevels; // no previous mesh until first seen. Belongs to the plant, not the reused slot.
    };
    struct Slot {
        Entity entity;
        const Mesh* mesh = nullptr;
        float tone = -1.0f;
        bool shown = false;
    };
    void sort(); // the models have come in: which mesh is whose

    World& m_world;
    Renderer& m_renderer;
    ModelRef m_model;
    bool m_sorted = false;
    std::vector<Kind> m_kinds;
    std::vector<MeshRef> m_meshes; // [kind][variant][level]
    Material m_material;
    std::vector<Stand> m_stands;   // by cell
    std::vector<u32> m_first;      // of a cell, and one more
    std::vector<float> m_lowest, m_highest;
    std::vector<Slot> m_slots;
    float m_reach = 0.0f;
    vec3 m_ahead{0.0f, 0.0f, -1.0f}; // where the camera looked in the frame before
    double m_clock = 0.0;
};

} // namespace wl
