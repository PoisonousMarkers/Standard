#pragma once
// A container as it is seen: its body, the parts that move, the pale tag on one that nobody has opened, its lamp, and
// what lies in it. The model of its kind (assets/models/props/<id>.glb), or boxes made from its numbers. Loot has one
// for each of its boxes; it only draws, and what is solid is Loot's.
//
//   view.build(world, art, kind, root);       // root: at its spot, on the floor, turned as it stands
//   view.dress(world, kind, lift, sealed);    // when it moves: 0 shut .. 1 open
//   view.glint(world, eye, forward);          // every step: the tag throws light back
//   view.fill(world, art, data, kind, holds, searched); // every step while it is open
#include "Containers.h"
#include "Pack.h"

namespace wl {

struct Art;
struct Prop;

class ContainerView {
public:
    static constexpr int kMost = 6;          // things that are shown in one
    static constexpr float kTagGone = 0.15f; // of the opening: then the tag is off

    void build(World& world, const Art& art, const Container& kind, Entity root);
    void dress(World& world, const Container& kind, float lift, bool sealed);
    void glint(World& world, const vec3& eye, const vec3& way);
    void light(World& world, bool on); // that of its lamp; the engine has only so many
    // What has turned up and is still there, one of each stack. The first `searched` slots have been looked through.
    void fill(World& world, const Art& art, const LootData& data, const Container& kind, const Store& holds, int searched);

    struct Thing {
        int slot = 0;
        std::string item;
        std::vector<std::string> mods;
        Entity entity = kNullEntity;
    };
    const std::vector<Thing>& things() const { return m_things; }
    const std::vector<Lying>& lying() const { return m_lying; } // where, one for each of them, in the model's space
    Entity part(size_t i) const { return i < m_parts.size() ? m_parts[i] : kNullEntity; } // as in Opening::parts
    bool tagged() const { return m_tagged; }

private:
    void fromModel(World& world, const Container& kind, const Prop& model);
    void standIn(World& world, const Art& art, const Container& kind);
    void add(World& world, Entity on, const MeshRef& mesh, const Material& material, const Transform& where, const std::string& name);

    Entity m_root = kNullEntity, m_glow = kNullEntity;
    std::vector<Entity> m_parts, m_tag, m_lamp;
    std::vector<Thing> m_things;
    std::vector<Lying> m_lying;
    vec3 m_tagAt{0.0f}, m_lampAt{0.0f}; // in the model's space
    bool m_tagged = true;
};

} // namespace wl
