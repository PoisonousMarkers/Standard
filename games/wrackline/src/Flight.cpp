#include "Flight.h"
#include "PlayerMotor.h"
#include "physics/PhysicsWorld.h"
#include <algorithm>
#include <array>

namespace wl {

namespace {
float clearFor(PhysicsWorld& physics, const vec3& at, const vec3& way, float radius, float far) {
    const RayHit hit = physics.sphereCast(at, radius, way, far, kLayerWorld);
    return hit ? hit.distance : far;
}
} // namespace

vec3 offOthers(std::span<const Mate> crew, int id, const vec3& at, const vec3& now, float radius, float ahead) {
    vec3 push(0.0f);
    for (const Mate& m : crew) {
        if (m.id == id || !m.flies || m.dead) continue;
        // Where they come closest, of now and until then.
        const vec3 off = at - m.at, closing = now - m.velocity;
        const float fast = glm::dot(closing, closing), when = fast > 0.01f ? math::clamp(-glm::dot(off, closing) / fast, 0.0f, ahead) : 0.0f;
        const vec3 then = off + closing * when;
        const float d = glm::length(then), room = 2.2f + radius + m.radius;
        if (d < room) push += (d > 0.05f ? then / d : vec3(id < m.id ? 1.0f : -1.0f, 0.0f, 0.0f)) * (3.0f * (1.0f - d / room));
    }
    return push;
}

vec3 fliesRound(PhysicsWorld& physics, const FlightAsk& ask) {
    vec3 want = ask.want;
    // Off the others in the air first: two in one place look like one.
    want += offOthers(ask.crew, ask.id, ask.at, ask.now, ask.radius, 0.0f);
    const float speed = glm::length(want);
    if (speed < 0.15f) return want;
    const vec3 way = want / speed;
    const float far = std::max(speed * ask.ahead, 1.2f);
    const float straight = clearFor(physics, ask.at, way, ask.radius, far);
    if (straight >= far) return want;

    const vec3 going = glm::length(ask.now) > 0.5f ? glm::normalize(ask.now) : way;
    const vec3 level = glm::length(vec2(way.x, way.z)) > 0.05f ? glm::normalize(vec3(way.x, 0.0f, way.z)) : glm::normalize(vec3(going.x, 0.0f, going.z) + vec3(0, 0, 1.0e-3f));
    vec3 best = way;
    float most = -1.0e9f, room = straight;
    for (const float rise : {0.0f, 28.0f, 60.0f, -25.0f})
        for (const float turn : {0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f, 115.0f, -115.0f}) {
            const vec3 side = glm::angleAxis(math::radians(turn), math::kUp) * level;
            const float up = math::radians(rise) + (std::abs(turn) < 1.0f ? 0.0f : std::asin(math::clamp(way.y, -1.0f, 1.0f)) * 0.5f);
            const vec3 to = side * std::cos(up) + math::kUp * std::sin(up);
            const float free = clearFor(physics, ask.at, to, ask.radius, far);
            const float score = 2.2f * free / far + glm::dot(to, way) + 0.45f * glm::dot(to, going); // and it stays with the way it took before
            if (score > most) most = score, best = to, room = free;
        }
    return best * std::min(speed, std::max(room / std::max(ask.ahead * 0.6f, 0.1f), 0.4f));
}

vec3 offWalls(PhysicsWorld& physics, const vec3& at, float radius) {
    vec3 off(0.0f);
    constexpr std::array<vec3, 6> kWays{vec3(1, 0, 0), vec3(-1, 0, 0), vec3(0, 0, 1), vec3(0, 0, -1), vec3(0, 1, 0), vec3(0, -1, 0)};
    for (const vec3& way : kWays)
        if (const RayHit hit = physics.raycast(Ray{at, way}, radius, kLayerWorld)) off -= way * (radius - hit.distance);
    return off;
}

} // namespace wl
