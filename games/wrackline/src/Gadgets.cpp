#include "Gadgets.h"
#include <algorithm>

namespace wl {

namespace {
constexpr u32 kSolid = kLayerWorld | kLayerRobotPart;
constexpr float kRadius = GadgetThing::kRadius;
constexpr float kGravity = 9.81f;
// How it rolls, waits, rings and beeps: placeholders, the design has no numbers for these.
constexpr float kSkin = 0.002f;     // m it stays clear of what it touches
constexpr float kBounceFrom = 1.2f; // m/s into a surface; slower than that it rolls
constexpr int kBounces = 4;         // and after so many it only rolls
constexpr float kKeeps = 0.55f;     // share of its speed along a surface that a bounce leaves it
constexpr float kRolls = 6.0f;      // m/s it loses every second on the ground: more than the ramps give it back
constexpr float kStill = 0.35f;     // m/s
constexpr float kFlat = 0.8f;       // upright part of the normal of what it can lie on
constexpr float kSlidesOff = 1.5f;  // m/s, from the top of a machine
constexpr float kWaits = 1.0f;      // s from the first touch until it starts working, still rolling or not
constexpr float kSettles = 4.0f;    // s from the first touch until it has to lie still
constexpr float kStroke = 0.5f;     // s from one stroke of the bell to the next
constexpr float kRingsOut = 1.0f;   // s the bell stays after its last stroke
constexpr float kLost = -30.0f;     // m: over the outer wall there is no ground
constexpr float kLooksFor = 0.6f;   // m under a charge whose plate has gone
constexpr float kCatches = 25.0f;   // m/s a motor gains every second
constexpr float kSkids = 0.1f;      // s from one puff behind it to the next
constexpr float kGoesOff = 0.5f;    // m from a machine at which it bursts, PLACEHOLDER: else it would skid through between the wheels
constexpr float kSpent = 2.0f;      // s an emitter lies there after its pulse
constexpr float kTicks[] = {0.0f, 0.3f, 0.55f, 0.75f, 0.875f, 0.95f}; // of the fuse

vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
vec3 ahead(float yaw) { return {-std::sin(yaw), 0.0f, -std::cos(yaw)}; }
} // namespace

const char* gadgetName(Gadget g) {
    switch (g) {
    case Gadget::DecoyBell: return "Decoy bell";
    case Gadget::FogPot: return "Fog pot";
    case Gadget::LimpetCharge: return "Limpet charge";
    case Gadget::RocketMotor: return "Rocket motor";
    case Gadget::PulseEmitter: return "Pulse emitter";
    case Gadget::Tin: return "Tinned food";
    }
    return "";
}

void Gadgets::reset() {
    const int most = std::max(m_t->most, 0);
    const int start[kGadgetCount] = {m_t->bells, m_t->fogPots, m_t->limpets}; // nobody starts with a found thing
    for (size_t i = 0; i < m_counts.size(); ++i) m_counts[i] = std::clamp(start[i], 0, most);
    m_things.clear();
    m_cancelled = m_cancelled || m_aiming; // a key still held from before does not take the next one
    m_aiming = false;
    m_handsLeft = 0.0f;
}

bool Gadgets::give(Gadget g, int n) {
    int& count = m_counts[static_cast<size_t>(g)];
    if (n <= 0 || count >= m_t->most) return false;
    count = std::min(count + n, m_t->most);
    return true;
}

// --- In the hand ----------------------------------------------------------------------------

std::vector<GadgetEvent> Gadgets::step(const GadgetInput& in, const Hands& hands, const std::function<float(const vec3&)>& water, float dt) {
    std::vector<GadgetEvent> events;
    for (GadgetThing& t : m_things) {
        t.previous = t.position;
        if (t.kind == Gadget::LimpetCharge) stepLimpet(t, dt, events);
        else stepThrown(t, water, dt, events);
    }
    std::erase_if(m_things, [&](const GadgetThing& t) {
        return (t.working && t.time >= stays(t.kind) - 1.0e-4f) || t.position.y < kLost;
    });

    m_handsLeft = std::max(m_handsLeft - dt, 0.0f);
    if (in.select >= 0 && in.select < kGadgetCount) m_chosen = static_cast<Gadget>(in.select);
    if (in.cycle) {
        int next = static_cast<int>(m_chosen);
        do next = (next + 1) % kGadgetCount;
        while (next >= kMadeGadgets && count(static_cast<Gadget>(next)) <= 0);
        m_chosen = static_cast<Gadget>(next);
    }

    const bool starts = !m_aiming && in.held && !m_cancelled && m_handsLeft <= 0.0f;
    if (m_aiming || starts) {
        if (in.cancel || !hands.free) {
            m_aiming = false;
            m_cancelled = true;
        } else if (count(m_chosen) <= 0) { // also when you change to one you have none of
            GadgetThing none;
            none.kind = m_chosen;
            none.position = none.previous = hands.grip;
            events.push_back({GadgetEvent::None, none});
            m_aiming = false;
            m_cancelled = true;
        } else if (in.held) {
            m_aiming = true;
        } else {
            m_aiming = false;
            letGo(hands, events);
        }
    } else if (in.cancel) {
        m_cancelled = true;
    }
    if (!in.held) m_cancelled = false;
    return events;
}

float Gadgets::stays(Gadget g) const {
    switch (g) {
    case Gadget::DecoyBell: return m_t->bellTime + kRingsOut;
    case Gadget::FogPot: return m_t->fogTime;
    case Gadget::LimpetCharge: return m_t->limpetFuse;
    case Gadget::RocketMotor: return m_t->motorBurns;
    case Gadget::PulseEmitter: return m_t->pulseDelay + kSpent;
    case Gadget::Tin: return m_t->tinLies;
    }
    return 0.0f;
}

void Gadgets::letGo(const Hands& hands, std::vector<GadgetEvent>& events) {
    GadgetThing t = thrown(hands);
    if (m_chosen == Gadget::LimpetCharge) {
        const Spot s = spot(hands);
        if (!s.found) {
            events.push_back({GadgetEvent::OutOfReach, t});
            return;
        }
        t.position = t.previous = s.at;
        t.normal = s.normal;
        t.velocity = vec3(0.0f);
        t.flying = false;
        t.working = true;
        t.on = s.on;
        t.robot = s.robot;
        t.part = s.part;
        // The boxes are stretched unevenly: a normal goes the other way through the matrix than a point.
        const mat4 on = m_world->worldMatrix(s.on);
        t.localAt = vec3(glm::inverse(on) * vec4(s.at, 1.0f));
        t.localNormal = glm::normalize(glm::transpose(mat3(on)) * s.normal);
    }
    t.id = m_nextId++;
    --m_counts[static_cast<size_t>(m_chosen)];
    m_handsLeft = m_t->handTime;
    m_things.push_back(t);
    events.push_back({m_chosen == Gadget::LimpetCharge ? GadgetEvent::Placed : GadgetEvent::Thrown, t});
    if (m_chosen == Gadget::LimpetCharge) events.push_back({GadgetEvent::Tick, t});
}

// --- Throwing -------------------------------------------------------------------------------

vec3 Gadgets::throwVelocity(const Hands& hands) const {
    const vec3 along = flat(hands.forward);
    const float level = glm::length(along);
    vec3 way = hands.forward;
    if (level > 1.0e-4f) {
        const float up = std::min(std::atan2(hands.forward.y, level) + math::radians(m_t->throwLift), 0.5f * math::kPi);
        way = along / level * std::cos(up) + math::kUp * std::sin(up);
    }
    return way * m_t->throwSpeed + flat(hands.velocity) * m_t->throwCarry;
}

GadgetThing Gadgets::thrown(const Hands& hands) const {
    GadgetThing t;
    t.kind = m_chosen;
    t.position = hands.grip;
    // Close to a wall the hand can be through it: then it leaves from this side.
    const vec3 reach = hands.grip - hands.chest;
    const float length = glm::length(reach);
    if (length > 1.0e-4f)
        if (const RayHit wall = m_physics->sphereCast(hands.chest, kRadius, reach / length, length, kSolid))
            t.position = hands.chest + reach / length * std::max(wall.distance - kSkin, 0.0f);
    t.previous = t.position;
    t.velocity = throwVelocity(hands);
    return t;
}

bool Gadgets::fly(GadgetThing& t, const std::function<float(const vec3&)>& water, float dt) const {
    t.velocity.y -= kGravity * dt;
    float left = dt;
    bool touched = false;
    for (int i = 0; i < 4 && left > 0.0f; ++i) { // a corner takes more than one
        const float speed = glm::length(t.velocity), far = speed * left;
        if (far < 1.0e-6f) break;
        const vec3 way = t.velocity / speed;
        RayHit hit = m_physics->sphereCast(t.position, kRadius, way, far, kSolid);
        // A machine that has driven over it doesn't hold it.
        if (hit && hit.distance <= 0.0f && hit.layer == kLayerRobotPart) hit = m_physics->sphereCast(t.position, kRadius, way, far, kLayerWorld);
        const vec3 to = t.position + way * (hit ? hit.distance : far);
        if (const float surface = water(to); to.y < surface) { // floats
            t.position = math::lerp(t.position, to, math::saturate((t.position.y - surface) / std::max(t.position.y - to.y, 1.0e-4f)));
            t.position.y = surface;
            t.velocity = vec3(0.0f);
            t.normal = math::kUp;
            t.flying = false;
            return true;
        }
        t.position = to;
        if (!hit) break;
        left -= hit.distance / speed;
        const vec3 n = hit.normal;
        const bool machine = hit.layer == kLayerRobotPart;
        if (machine) t.on = hit.entity;
        t.position += n * kSkin;
        t.normal = n;
        const float into = -glm::dot(t.velocity, n);
        if (into > kBounceFrom && t.bounces < kBounces) {
            t.velocity = (t.velocity + n * into) * kKeeps + n * (into * m_t->throwBounce);
            ++t.bounces;
        } else if (into > 0.0f) {
            t.velocity += n * into;
            const float rolls = glm::length(t.velocity);
            if (!touched && rolls > 0.0f) t.velocity *= std::max(1.0f - kRolls * dt / rolls, 0.0f);
        }
        touched = true;
        if (machine && n.y > 0.5f) { // not a place to stay
            const vec3 out = flat(t.position - vec3(m_world->worldMatrix(hit.entity)[3])) + vec3(1.0e-3f, 0, 0);
            const vec3 off = glm::normalize(out);
            t.velocity += off * std::max(kSlidesOff - glm::dot(t.velocity, off), 0.0f);
        } else if (n.y > kFlat && glm::length(t.velocity) < kStill) {
            t.velocity = vec3(0.0f);
            t.flying = false;
            break;
        }
    }
    return touched;
}

void Gadgets::settle(GadgetThing& t, const std::function<float(const vec3&)>& water) const {
    if (const RayHit ground = m_physics->sphereCast(t.position, kRadius, -math::kUp, 100.0f, kLayerWorld)) t.position.y -= std::max(ground.distance - kSkin, 0.0f);
    t.position.y = std::max(t.position.y, water(t.position));
    t.velocity = vec3(0.0f);
    t.normal = math::kUp;
    t.flying = false;
}

std::vector<vec3> Gadgets::path(const Hands& hands, const std::function<float(const vec3&)>& water) const {
    std::vector<vec3> points;
    if (m_chosen == Gadget::LimpetCharge) return points;
    GadgetThing t = thrown(hands);
    points.push_back(t.position);
    for (int i = 0; i < 600 && t.position.y > kLost; ++i) {
        const bool touched = fly(t, water, 1.0f / 60.0f);
        points.push_back(t.position);
        if (touched) break;
    }
    return points;
}

void Gadgets::stepThrown(GadgetThing& t, const std::function<float(const vec3&)>& water, float dt, std::vector<GadgetEvent>& events) const {
    t.air += dt;
    if (t.flying) {
        const int bounces = t.bounces;
        const bool touches = fly(t, water, dt);
        if (touches && t.touched < 0.0f) t.touched = t.air;
        if (t.bounces > bounces) events.push_back({GadgetEvent::Bounced, t});
        if (touches && t.flying && t.air - t.touched > kSettles) settle(t, water);
        if (!t.flying && !t.landed) {
            t.landed = true;
            events.push_back({GadgetEvent::Landed, t});
        }
    } else if (t.position.y > water(t.position) + 0.01f && !m_physics->sphereCast(t.position, kRadius, -math::kUp, 0.05f, kLayerWorld)) {
        t.flying = true; // what it lay on has gone: a crate that was tipped
        t.touched = t.air;
    }
    float before = t.time;
    if (t.working) {
        t.time += dt;
    } else if (t.kind == Gadget::RocketMotor || t.kind == Gadget::PulseEmitter || t.kind == Gadget::Tin) { // at the first touch
        if (t.touched < 0.0f) return;
        t.working = true;
        before = -1.0f;
        if (t.kind == Gadget::RocketMotor) {
            const vec3 along = flat(t.velocity);
            t.way = glm::length(along) > 0.1f ? std::atan2(-along.x, -along.z) : static_cast<float>(t.id);
            events.push_back({GadgetEvent::Lit, t});
        }
        if (t.kind == Gadget::Tin && t.position.y > water(t.position) + 0.01f) events.push_back({GadgetEvent::Clatter, t});
    } else {
        if (t.flying && (t.touched < 0.0f || t.air - t.touched < kWaits)) return;
        t.working = true;
        before = -1.0f;
        events.push_back({t.kind == Gadget::DecoyBell ? GadgetEvent::BellStarts : GadgetEvent::Fog, t});
    }
    if (t.kind == Gadget::RocketMotor) stepMotor(t, water, dt, events);
    if (t.kind == Gadget::PulseEmitter && before < m_t->pulseDelay && t.time >= m_t->pulseDelay) events.push_back({GadgetEvent::Pulse, t});
    if (t.kind != Gadget::DecoyBell) return;
    const float length = m_t->bellTime;
    for (int k = before < 0.0f ? 0 : static_cast<int>(before / kStroke) + 1; static_cast<float>(k) * kStroke <= t.time; ++k)
        if (static_cast<float>(k) * kStroke < length - 1.0e-3f) events.push_back({GadgetEvent::BellStroke, t});
    if (before < length && t.time >= length) events.push_back({GadgetEvent::BellEnds, t});
}

// Nothing holds it straight: it pushes along the ground and swerves, another way each time. In the water it only burns.
void Gadgets::stepMotor(GadgetThing& t, const std::function<float(const vec3&)>& water, float dt, std::vector<GadgetEvent>& events) const {
    const bool met = t.on != kNullEntity || !m_physics->overlapSphere(t.position, kGoesOff, kLayerRobotPart).empty();
    if (met || t.time >= m_t->motorBurns - 1.0e-4f) { // it has come to a machine, or is burnt out
        t.time = std::max(t.time, m_t->motorBurns);
        events.push_back({GadgetEvent::Bursts, t});
        return;
    }
    if (std::floor(t.time / kSkids) > std::floor((t.time - dt) / kSkids)) events.push_back({GadgetEvent::Skids, t});
    if (t.position.y <= water(t.position) + 0.01f) return;
    const float id = static_cast<float>(t.id);
    t.way += math::radians(m_t->motorSwerves) * std::sin(9.0f * t.time + 2.4f * id) * dt;
    const vec3 along = flat(t.velocity), want = ahead(t.way) * m_t->motorSpeed, more = want - along;
    const float gains = glm::length(more), most = kCatches * dt;
    t.velocity += gains > most ? more * (most / gains) : more;
    t.flying = true;
}

// --- The limpet charge ------------------------------------------------------------------------

Gadgets::Spot Gadgets::spot(const Hands& hands) const {
    Spot s;
    const float reach = m_t->limpetReach;
    const RayHit hit = m_physics->raycast(Ray{hands.eye, hands.forward}, reach + glm::length(hands.eye - hands.chest), kSolid);
    if (!hit || hit.distance <= 0.0f) return s;
    const vec3 to = hit.point - hands.chest;
    const float length = glm::length(to);
    if (length > reach) return s;
    if (length > 0.03f && m_physics->raycast(Ray{hands.chest, to / length}, length - 0.03f, kLayerWorld)) return s;
    s.found = true;
    s.at = hit.point;
    s.normal = hit.normal;
    s.on = hit.entity;
    if (const HitShape* shape = m_world->tryGet<HitShape>(hit.entity)) {
        s.robot = shape->robot;
        s.part = shape->part;
    }
    return s;
}

void Gadgets::stepLimpet(GadgetThing& t, float dt, std::vector<GadgetEvent>& events) const {
    const float before = t.time, fuse = m_t->limpetFuse;
    t.time += dt;
    // Shot off or gone: it stays where it was in the world.
    if (t.on != kNullEntity && (!m_world->valid(t.on) || m_world->pendingDestroy(t.on) || (t.robot >= 0 && !m_world->has<HitShape>(t.on)))) t.on = kNullEntity;
    if (t.on != kNullEntity) {
        const mat4 on = m_world->worldMatrix(t.on);
        t.position = vec3(on * vec4(t.localAt, 1.0f));
        t.normal = glm::normalize(glm::transpose(glm::inverse(mat3(on))) * t.localNormal);
    }
    for (const float share : kTicks)
        if (share * fuse > before && share * fuse <= t.time) events.push_back({GadgetEvent::Tick, t});
    if (t.time < fuse - 1.0e-4f) return;
    if (t.on == kNullEntity && t.robot >= 0) { // whatever is bare under it now
        t.robot = t.part = -1;
        constexpr float kFrom = 0.1f;
        if (const RayHit under = m_physics->raycast(Ray{t.position + t.normal * kFrom, -t.normal}, kFrom + kLooksFor, kLayerRobotPart))
            if (const HitShape* shape = m_world->tryGet<HitShape>(under.entity)) {
                t.on = under.entity;
                t.robot = shape->robot;
                t.part = shape->part;
            }
    }
    events.push_back({GadgetEvent::Blast, t});
}

} // namespace wl
