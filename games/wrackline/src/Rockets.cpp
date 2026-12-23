#include "Rockets.h"
#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kLeaves = 0.376f;  // how steeply it leaves its tube: the slope of a raised pod
constexpr float kPiece = 0.25f;    // m, the longest straight piece of its way
constexpr float kTouches = 0.32f;  // m from your middle: it bursts on you

float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
} // namespace

vec3 Rockets::along(const Rocket& r, float s) {
    const float length = std::max(flatDistance(r.from, r.to), 0.01f), u = math::saturate(s / length), cruise = r.kind.height;
    vec3 p = math::lerp(r.from, r.to, u);
    if (r.kind.arc >= 0.0f) return p + vec3(0.0f, 4.0f * r.kind.arc * u * (1.0f - u), 0.0f);
    // Level over the ground, rising to that out of the tube, and down onto the mark at 45 degrees.
    p.y = math::lerp(r.floor, r.to.y, u) + cruise;
    const float under = r.floor + cruise - r.from.y, rise = std::max(2.0f * std::abs(under) / kLeaves, 0.5f);
    if (s < rise) p.y -= under * (1.0f - s / rise) * (1.0f - s / rise);
    p.y = std::min(p.y, r.to.y + length * (1.0f - u));
    return p;
}

// Flies the whole way at once.
void Rockets::foresee(RobotContext& c, Rocket& r) const {
    const float length = flatDistance(r.from, r.to);
    r.lands = r.ground = r.to;
    r.stopped = false;
    float s = 0.0f;
    vec3 from = r.from;
    while (s < length - 1.0e-3f) {
        const float next = std::min(s + kPiece, length);
        const vec3 to = along(r, next), d = to - from;
        if (const RayHit hit = c.physics->raycast(Ray{from, glm::normalize(d)}, glm::length(d), kLayerWorld)) {
            r.lands = hit.point;
            s += (next - s) * math::saturate(hit.distance / glm::length(d));
            r.stopped = flatDistance(hit.point, r.to) > 0.3f;
            break;
        }
        from = to;
        s = next;
    }
    r.due = r.age + s / std::max(r.kind.speed, 0.01f);
    if (!r.stopped) {
        const RayHit slope = c.physics->raycast(Ray{r.to + vec3(0, 0.3f, 0), vec3(0, -1, 0)}, 0.6f, kLayerWorld);
        r.up = slope && slope.normal.y > 0.7f ? slope.normal : math::kUp;
        return;
    }
    r.up = math::kUp;
    // Its mark is at the foot of what stops it.
    const vec3 back = glm::normalize(vec3(r.from.x - r.lands.x, 0.0f, r.from.z - r.lands.z) + vec3(0, 0, 1.0e-5f));
    const RayHit foot = c.physics->raycast(Ray{r.lands + back * 0.06f, vec3(0, -1, 0)}, 6.0f, kLayerWorld);
    r.ground = foot ? foot.point : vec3(r.lands.x, r.floor, r.lands.z);
}

void Rockets::mark(RobotContext& c, int salvo, int number, const vec3& from, const vec3& to, float floor, float due) {
    const LockerTuning& t = c.tuning->locker;
    Rocket r;
    r.salvo = salvo;
    r.number = number;
    r.kind = {t.damage, t.radius, t.mostHits, std::max(t.rocketSpeed, 1.0f), t.rocketHeight, -1.0f};
    r.from = from;
    r.to = to;
    r.floor = floor;
    add(c, r, due);
}

void Rockets::markArc(RobotContext& c, int salvo, int number, const RocketKind& kind, const vec3& from, const vec3& to, float due, float flight) {
    Rocket r;
    r.salvo = salvo;
    r.number = number;
    r.kind = kind;
    r.kind.arc = std::max(kind.arc, 0.0f);
    r.kind.speed = flatDistance(from, to) / std::max(flight, 0.05f);
    r.from = from;
    r.to = to;
    r.floor = to.y;
    r.ends = due + flight;
    add(c, r, due);
}

void Rockets::add(RobotContext& c, Rocket& r, float due) {
    r.position = r.previous = r.from;
    foresee(c, r);
    r.due += due;
    m_all.push_back(r);
}

void Rockets::launch(RobotContext& c, int salvo, int number, const vec3& from) {
    for (Rocket& r : m_all) {
        if (r.salvo != salvo || r.number != number || r.state != Rocket::State::Marked) continue;
        r.state = Rocket::State::Flying;
        r.from = r.position = r.previous = from;
        // Its tube has moved since: it still lands when its mark says.
        if (r.kind.arc >= 0.0f) r.kind.speed = flatDistance(from, r.to) / std::max(r.ends - r.age, 0.05f);
        r.way = glm::normalize(along(r, 0.1f) - from);
        foresee(c, r); // the tube is not quite where it was expected
        if (c.fx) c.fx->push_back({Fx::Rocket, from, r.way, number});
        return;
    }
}

void Rockets::drop(int salvo) {
    std::erase_if(m_all, [&](const Rocket& r) { return r.salvo == salvo && r.state == Rocket::State::Marked; });
}

void Rockets::clear() {
    m_all.clear();
    m_hits.clear();
}

void Rockets::burst(RobotContext& c, Rocket& r, const vec3& at, const vec3& normal, bool onYou) {
    const RocketKind& t = r.kind;
    if (c.fx) c.fx->push_back({Fx::RocketBurst, at, normal, onYou ? 1 : 0, t.radius});
    if (!c.player.alive) return;
    // From the nearest point of you, if nothing solid is between.
    const vec3 feet = c.player.feet, closest = feet + vec3(0.0f, math::clamp(at.y - feet.y, 0.0f, c.player.height), 0.0f);
    if (!onYou) {
        if (glm::length(closest - at) >= t.radius) return;
        const vec3 from = at + normal * 0.08f;
        const auto open = [&](const vec3& to) {
            const float length = glm::length(to - from);
            return length < 0.01f || !c.physics->raycast(Ray{from, (to - from) / length}, length, kLayerWorld);
        };
        if (!open(c.player.chest()) && !open(feet + vec3(0.0f, 0.3f, 0.0f))) return;
    }
    auto tally = std::find_if(m_hits.begin(), m_hits.end(), [&](const Tally& h) { return h.salvo == r.salvo; });
    if (tally == m_hits.end()) tally = m_hits.insert(m_hits.end(), Tally{r.salvo, 0});
    if (++tally->hits <= t.mostHits || t.mostHits <= 0) c.hurtPlayer(t.damage, at);
}

void Rockets::step(RobotContext& c, float dt) {
    std::erase_if(m_all, [&](Rocket& r) {
        r.age += dt;
        if (r.state != Rocket::State::Flying) return false;
        r.previous = r.position;
        const float length = flatDistance(r.from, r.to), end = std::min(r.flown + r.kind.speed * dt, length);
        while (r.flown < end - 1.0e-4f) {
            const float next = std::min(r.flown + kPiece, end);
            const vec3 to = along(r, next), d = to - r.position;
            const float far = std::max(glm::length(d), 1.0e-4f);
            r.way = d / far;
            const RayHit hit = c.physics->raycast(Ray{r.position, r.way}, far, kLayerWorld);
            if (c.player.alive) { // you, upright
                const vec2 flat(d.x, d.z), you(c.player.feet.x - r.position.x, c.player.feet.z - r.position.z);
                const float u = math::saturate(glm::dot(you, flat) / std::max(glm::dot(flat, flat), 1.0e-8f));
                const vec3 at = r.position + d * u;
                const bool touches = glm::length(you - flat * u) < kTouches && at.y > c.player.feet.y && at.y < c.player.feet.y + c.player.height;
                if (touches && (!hit || u * far < hit.distance)) {
                    burst(c, r, at, -r.way, true);
                    return true;
                }
            }
            if (hit) {
                burst(c, r, hit.point, hit.normal, false);
                return true;
            }
            r.position = to;
            r.flown = next;
        }
        if (r.flown < length - 1.0e-3f) return false;
        burst(c, r, r.to, math::kUp, false);
        return true;
    });
    std::erase_if(m_hits, [&](const Tally& h) { return std::none_of(m_all.begin(), m_all.end(), [&](const Rocket& r) { return r.salvo == h.salvo; }); });
}

} // namespace wl
