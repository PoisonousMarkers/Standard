// Found things that are thrown as they are: what the burst of a rocket motor and the pulse of an emitter do. How
// they fly and when they go off is in Gadgets.cpp, what a machine does with a stun in RobotStun.cpp.
#include "Sim.h"
#include <algorithm>
#include <map>

namespace wl {

void Sim::motorBursts(const GadgetThing& t) {
    const GadgetTuning& g = m_t.gadgets;
    const float reach = std::max(g.motorReach, 0.1f);
    emit(Fx::RocketBurst, t.position, t.normal, 0, reach);
    m_hearing.make(Sound::Blast, t.position);
    const vec3 from = t.position + t.normal * 0.1f;
    const auto left = [&](float metres) { return math::saturate(1.0f - metres / reach); };

    // Of each machine only the plate or part it meets first; what stands between keeps it off.
    struct Meets { Entity shape = kNullEntity; int part = -1; float far = 1.0e9f; vec3 at{0.0f}; };
    std::map<int, Meets> meets;
    const auto met = [&](Entity e, float far, const vec3& at) {
        const HitShape* shape = m_world.tryGet<HitShape>(e);
        if (!shape) return;
        Meets& m = meets[shape->robot];
        if (far < m.far) m = {e, shape->part, far, at};
    };
    if (t.on != kNullEntity && m_world.valid(t.on)) met(t.on, 0.0f, t.position);
    for (const Entity e : m_physics.overlapSphere(t.position, reach, kLayerRobotPart)) {
        const vec3 to = vec3(m_world.worldMatrix(e)[3]) - from;
        const float length = glm::length(to);
        if (length < 0.01f) met(e, 0.0f, from);
        else if (const RayHit hit = m_physics.raycast(Ray{from, to / length}, std::min(length, reach), kLayerWorld | kLayerRobotPart); hit && hit.layer == kLayerRobotPart) met(hit.entity, hit.distance, hit.point);
    }
    for (const auto& [id, m] : meets) {
        Robot* r = find(id);
        if (!r || r->dead()) continue;
        if (r->firstHitAt < 0.0f) r->firstHitAt = m_time;
        const vec3 way = m.at - t.position;
        const HitResult h = r->hit(m_context, m.shape, m.part, g.motorDamage * left(m.far), g.motorPlates, m.at, glm::length(way) > 0.01f ? glm::normalize(way) : -t.normal);
        marks.push_back(markOf(h));
    }

    // You are no better off than they are: from the nearest point of you, if nothing solid is between.
    const vec3 feet = m_motor->feet(), chest = m_context.player.height * vec3(0.0f, 0.65f, 0.0f) + feet;
    const vec3 closest = feet + vec3(0.0f, math::clamp(t.position.y - feet.y, 0.0f, m_context.player.height), 0.0f);
    const auto open = [&](const vec3& to) {
        const float length = glm::length(to - from);
        return length < 0.01f || !m_physics.raycast(Ray{from, (to - from) / length}, length, kLayerWorld);
    };
    if (const float far = glm::length(closest - t.position); far < reach && (open(chest) || open(feet + vec3(0.0f, 0.3f, 0.0f)))) hurt(g.motorHurts * left(far), t.position);
}

void Sim::emitterPulses(const GadgetThing& t) {
    const GadgetTuning& g = m_t.gadgets;
    // Water carries it, as long as it is not deep. What lies in it reaches everything that stands in it.
    const auto shallow = [&](const vec3& p, float depth) { return depth > 0.05f && depth <= g.pulseWetDepth && waterAt(p) > -1.0e8f; };
    const float surface = waterAt(t.position);
    const RayHit bottom = m_physics.raycast(Ray{t.position + vec3(0, 0.1f, 0), -math::kUp}, g.pulseWetDepth + 1.0f, kLayerWorld);
    const bool wet = t.position.y <= surface + 0.1f && bottom && shallow(t.position, surface - bottom.point.y);
    emit(Fx::EmitterPulse, t.position, t.normal, wet ? 1 : 0, wet ? g.pulseWetReach : g.pulseReach);
    const auto within = [&](const vec3& p) { return glm::length(vec2(p.x - t.position.x, p.z - t.position.z)) < g.pulseWetReach; };

    std::vector<int> reached;
    for (const Entity e : m_physics.overlapSphere(t.position, g.pulseReach, kLayerRobotPart)) // walls are nothing to it
        if (const HitShape* shape = m_world.tryGet<HitShape>(e)) reached.push_back(shape->robot);
    for (const auto& r : m_robots) {
        const vec3 at = r->position();
        if (std::find(reached.begin(), reached.end(), r->id()) != reached.end() || (wet && within(at) && shallow(at, waterAt(at) - at.y))) r->stun(m_context);
    }
    if (const vec3 feet = m_motor->feet(); wet && within(feet) && shallow(feet, m_motor->waterDepth())) hurt(g.pulseHurts, t.position);
}

} // namespace wl
