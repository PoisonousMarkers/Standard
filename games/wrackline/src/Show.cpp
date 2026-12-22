#include "Show.h"

namespace wl {

void Show::build(World& world, const Art& art) {
    struct Place {
        ModelRef model;
        const char *name, *state, *more;
        vec3 at; // on this spot, whatever the model's own origin
        float yaw;
    };
    const float across = 0.5f * math::kPi;
    const Stands& s = kStands;
    const Place places[] = {
        {art.lark, "Lark", "Fights", "Flies and fights in the mixed arena.", s.lark, 0.0f},
        {art.picker, "Picker", "Fights", "Drives and fights in the mixed arena.", s.picker, 0.0f},
        {art.locker, "Locker", "Display only", "The model stands still here. Its fight and its movements are not made yet.", s.locker, 0.0f},
        {art.drover, "Drover", "Fights", "Fights in the Drover pen and in the mixed arena.", s.drover, 0.0f},
        {art.bulwark, "Bulwark", "Fights", "Fights on the Bulwark ground.", s.bulwark, 0.0f},
        {art.gantry, "Gantry", "Display only", "The model stands still here. Its fight and its movements are not made yet.", s.gantry, 0.0f},
        {art.player, "Wracker", "Player", "The sealed suit: the player's model in this demo.", s.player, 0.0f},
        {art.guns[0], "Halyard", "In your hands", "The rifle you carry, key 1.", s.halyard, across},
        {art.guns[1], "Scupper", "In your hands", "The shotgun you carry, key 2.", s.scupper, across},
        {art.guns[2], "Bodkin", "In your hands", "The pistol you carry, key 3.", s.bodkin, across},
    };
    for (const Place& p : places) {
        if (!p.model || p.model->parts.empty()) continue;
        const AABB& all = p.model->bounds;
        const Transform stand{p.at - vec3(0.0f, all.min.y, 0.0f), glm::angleAxis(p.yaw, math::kUp)};
        const Entity e = world.create(stand, p.name);
        world.add<RobotModel>(e).set(p.model); // no bone bound: it keeps the pose of the file
        // Solid, a box for each mesh, so you can walk under the Gantry but not through its legs.
        for (const ModelPart& part : p.model->parts) {
            const AABB& b = part.mesh->bounds();
            const Entity solid = world.create(Transform{stand.position + stand.rotation * b.center(), stand.rotation});
            world.add<RigidBody>(solid, RigidBody::fixed(kLayerWorld));
            world.add<CollisionShape>(solid, CollisionShape::box(glm::max((b.max - b.min) * 0.5f, vec3(0.01f))));
        }
        m_exhibits.push_back({e, p.name, p.state, p.more, p.at + vec3(0.0f, all.max.y - all.min.y + 0.18f, 0.0f)});
    }
}

} // namespace wl
