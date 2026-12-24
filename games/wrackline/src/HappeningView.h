#pragma once
// What the happenings of a raid (Happenings.h) add to its ground on the screen: the load that hangs loose on the ropeway
// and falls, and the sled that a convoy pulls with its load on. Both have the same steel frame round them, which stays on
// the case that they become. The machines, the weather and the case itself are drawn as ever.
#include "ContainerView.h"
#include "Happenings.h"

namespace wl {

class RaidGame;

class HappeningView {
public:
    void build(World& world, const Art& art, const LootData& data); // once
    void place(const RaidGame& game, bool jump);                    // every step

private:
    struct Load {
        Entity root = kNullEntity;
        ContainerView view;
        Entity lamp = kNullEntity;
        bool shown = true;
    };
    Load made();
    void box(Load& l, const Container& kind);
    void frame(Load& l, const vec3& size);
    Entity piece(Load& l, const vec3& at, const vec3& size, u32 colour, const quat& turn = quat(1, 0, 0, 0));
    void beam(Load& l, const vec3& from, const vec3& to, float thick, u32 colour);
    void show(Load& l, bool on);
    void put(Load& l, const Transform& to, bool jump);

    World* m_world = nullptr;
    const Art* m_art = nullptr;
    Load m_falls, m_slings, m_rides, m_sled, m_bar;
    std::array<Load, 2> m_down; // the frames of those that are cases by now
    vec3 m_fell{0.0f}; // where the last one came down,
    double m_fellAt = -100.0; // and when, in s of the raid
    float m_yaw = 0.0f;
    float m_middle = 0.5f; // m from the floor of a box to its middle
    float m_hangs = 4.0f; // m from the rope to the floor of what hangs there
};

} // namespace wl
