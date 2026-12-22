#include "Chassis.h"
#include <algorithm>
#include <numeric>

namespace wl {

namespace {
float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float angleOf(const vec2& v) { return std::atan2(v.y, v.x); } // of (y, z): what a turn about X adds to
// What is only a stone under a wheel is no slope.
float slope(float angle) { return angle * math::saturate((std::abs(angle) - 0.01f) / 0.02f); }
} // namespace

void Chassis::build(World& world, Entity root, const ChassisSpec& spec) {
    m_spec = spec;
    const auto node = [&](Entity parent, const vec3& at, const std::string& name) {
        const Entity e = world.create(Transform{at}, name);
        world.setParent(e, parent, false);
        return e;
    };
    m_hull = node(root, spec.hull, "hull");
    for (const ChassisSpec::Wheel& w : spec.wheels) {
        Leg leg;
        const std::string end = w.name;
        leg.right = w.hub.x > 0.0f;
        leg.arm = node(m_hull, w.hip - spec.hull, "arm_" + end);
        leg.shin = node(leg.arm, w.knee - w.hip, "shin_" + end);
        leg.hub = node(leg.shin, w.hub - w.knee, "hub_" + end);
        leg.wheel = node(leg.hub, vec3(0.0f), "wheel_" + end);
        m_legs.push_back(leg);
    }
}

int Chassis::lost() const {
    return static_cast<int>(std::count_if(m_legs.begin(), m_legs.end(), [](const Leg& l) { return l.lost; }));
}

float Chassis::sunk() const {
    float all = 0.0f;
    for (const Leg& l : m_legs) all += l.buckle / static_cast<float>(m_legs.size());
    return all;
}

void Chassis::go(const Navigation& nav, const vec3& from, const vec3& to, float speed, bool reverse) {
    m_topSpeed = std::max(speed, 0.0f);
    m_reverse = reverse;
    if (going() && glm::length(to - m_target) < 0.3f && m_sincePath < 1.0f) return;
    const bool fresh = !going() || glm::length(to - m_target) > 1.0f;
    m_target = to;
    m_sincePath = 0.0f;
    m_path = nav.findPath(from, to, true);
    m_corner = 1;
    if (m_path.size() < 2) m_path.clear();
    // The shortest way touches every corner it passes; it swings a little wide of them instead.
    for (size_t i = 1; i + 1 < m_path.size(); ++i) {
        const vec3 in = m_path[i] - m_path[i - 1], out = m_path[i + 1] - m_path[i];
        if (glm::length(in) < 0.05f || glm::length(out) < 0.05f) continue;
        const vec3 wide = glm::normalize(in) - glm::normalize(out);
        const float bend = glm::length(wide);
        if (bend < 0.05f) continue;
        if (const auto on = nav.nearestPoint(m_path[i] + wide * (0.45f * std::min(bend, 1.0f) / bend), vec3(0.6f, 1.0f, 0.6f))) m_path[i] = *on;
    }
    if (fresh) m_stuck = 0.0f;
}

void Chassis::stop() { m_path.clear(); }

void Chassis::drive(const Navigation& nav, vec3& position, float& yaw, float turnRate, float acceleration, float dt) {
    const vec3 from = position;
    m_sincePath += dt;
    float wantSpeed = 0.0f, wantTurn = m_turnOnly;
    m_turnOnly = 0.0f;
    // Corners already reached.
    const auto to = [&](size_t i) { return vec3(m_path[i].x - position.x, 0.0f, m_path[i].z - position.z); };
    while (going() && glm::length(to(m_corner)) < (m_corner + 1 < m_path.size() ? 0.5f : 0.35f))
        if (++m_corner >= m_path.size()) m_path.clear();
    if (going()) {
        const vec3 d = to(m_corner);
        const float ahead = wrap(std::atan2(-d.x, -d.z) - yaw);
        // Which end leads: decided when it matters, and kept unless the other is much better.
        if (!m_reverse) m_backwards = false;
        else if (std::abs(ahead) > (m_backwards ? 1.3f : 1.85f)) m_backwards = true;
        else m_backwards = false;
        const float off = m_backwards ? wrap(ahead + math::kPi) : ahead;
        wantTurn = math::clamp(off * 5.0f, -turnRate, turnRate);
        float left = glm::length(d);
        for (size_t i = m_corner + 1; i < m_path.size(); ++i) left += glm::length(m_path[i] - m_path[i - 1]);
        // Slows down for the end, and turns before it drives.
        const float aligned = math::saturate((1.0f - std::abs(off)) / 0.75f);
        wantSpeed = std::min(m_topSpeed, std::sqrt(2.0f * 0.7f * acceleration * left)) * aligned;
        // A corner tighter than it can turn at this speed.
        if (std::abs(off) > 0.15f) wantSpeed = std::min(wantSpeed, std::max(0.5f * glm::length(d) * turnRate / std::sin(std::min(std::abs(off), 1.57f)), 0.3f));
        if (m_scrape != 0.0f) { // glancing off a wall: ease off and turn along it
            wantTurn = math::clamp(m_scrape * 6.0f, -turnRate, turnRate);
            wantSpeed = std::min(wantSpeed, 0.6f);
        }
        if (m_backwards) wantSpeed = -wantSpeed;
    }
    m_scrape = 0.0f;
    m_atWater = false;
    const float before = m_speed;
    const float gain = (std::abs(wantSpeed) < std::abs(m_speed) || wantSpeed * m_speed < 0.0f ? 1.6f : 1.0f) * acceleration * dt;
    m_speed += math::clamp(wantSpeed - m_speed, -gain, gain);
    m_turning += math::clamp(wantTurn - m_turning, -m_spec.steering * dt, m_spec.steering * dt);
    yaw = wrap(yaw + m_turning * dt);
    if (std::abs(m_speed) > 1.0e-3f && nav.hasNavMesh()) {
        const vec3 next = position + yawForward(yaw) * (m_speed * dt);
        // Stays on the navmesh: along a wall it scrapes past, straight into one it stops.
        const auto on = nav.nearestPoint(next, vec3(1.0f, 1.5f, 1.0f));
        if (on && position.y < m_lowest && m_lean.x * m_speed < -0.03f * std::abs(m_speed)) { // down into the water: no
            m_atWater = true;
            m_speed *= 0.8f;
            m_stuck += dt;
        } else if (on) {
            const vec3 moved(on->x - position.x, 0.0f, on->z - position.z);
            const float got = glm::length(moved), asked = std::abs(m_speed) * dt;
            const float across = glm::dot(moved, glm::cross(yawForward(yaw), math::kUp));
            m_scrape = std::abs(across) > 0.12f * dt ? wrap(yawTo(moved) + (m_speed < 0.0f ? math::kPi : 0.0f) - yaw) : 0.0f;
            if (std::abs(across) > 0.25f * dt) m_speed *= 0.86f;
            if (got < 0.4f * asked) {
                m_speed *= 0.8f;
                m_stuck += dt;
            } else {
                m_stuck = 0.0f;
            }
            position.x = on->x;
            position.z = on->z;
        }
        if (m_stuck > 0.8f) {
            m_stuck = 0.0f;
            stop();
        }
    }
    m_rolled = glm::dot(position - from, yawForward(yaw)) / dt;
    m_gain = (m_speed - before) / dt;
}

void Chassis::pose(World& world, PhysicsWorld& physics, vec3& position, float yaw, float dt) {
    const quat turn = glm::angleAxis(yaw, math::kUp);
    // The ground under every wheel.
    float mean = 0.0f, front = 0.0f, back = 0.0f, left = 0.0f, right = 0.0f, nFront = 0.0f, nLeft = 0.0f;
    size_t sloping = 0;
    for (size_t i = 0; i < m_legs.size(); ++i) {
        const vec3 hub = m_spec.wheels[i].hub;
        const vec3 from = position + turn * vec3(hub.x, 0.0f, hub.z) + vec3(0.0f, 0.6f + rises(hub), 0.0f);
        RayHit g = physics.raycast(Ray{from, vec3(0, -1, 0)}, 1.4f, kLayerWorld);
        if (!g && leans()) g = physics.raycast(Ray{from + vec3(0.0f, 1.5f, 0.0f), vec3(0, -1, 0)}, 4.5f, kLayerWorld); // the slope changes
        if (g && g.normal.y > 0.7f && g.normal.y < 0.9999f) ++sloping;
        const float y = g ? g.point.y : position.y;
        m_legs[i].ground = y;
        mean += y / static_cast<float>(m_legs.size());
        if (hub.z < 0.0f) front += y, nFront += 1.0f;
        else back += y;
        if (hub.x < 0.0f) left += y, nLeft += 1.0f;
        else right += y;
    }
    const float n = static_cast<float>(m_legs.size());
    if (leans()) { // turning on a slope it leans the other way; the hull must not lag behind that either
        const vec2 turned = vec2(-m_lean.y, m_lean.x) * m_turning * dt;
        m_lean += turned;
        m_pitch.at += turned.x;
        m_roll.at += turned.y;
    }
    if (leans()) position.y += m_rolled * dt * std::tan(m_lean.x); // up and down hill it must not lag behind
    position.y = math::damp(position.y, mean, 14.0f, dt);

    // The hull: with the slope, back when it pulls away, down on a corner that lost its wheel.
    const float length = std::abs(m_spec.wheels.back().hub.z - m_spec.wheels.front().hub.z), width = 2.0f * std::abs(m_spec.wheels.front().hub.x);
    const vec2 ground(std::atan2(front / std::max(nFront, 1.0f) - back / std::max(n - nFront, 1.0f), length),
                      std::atan2(right / std::max(n - nLeft, 1.0f) - left / std::max(nLeft, 1.0f), width));
    // With a wheel up on something flat the hull tilts, but the ground does not slope.
    const vec2 lean = 2 * sloping > m_legs.size() ? vec2(slope(ground.x), slope(ground.y)) : vec2(0.0f);
    if (m_stands) {
        m_lean = math::damp(m_lean, lean, 10.0f, dt);
        if (lean == vec2(0.0f) && glm::length(m_lean) < 1.0e-4f) m_lean = lean;
    } else if (dt > 0.0f) { // built on a slope
        m_lean = lean;
        m_pitch.at += lean.x;
        m_roll.at += lean.y;
        m_stands = true;
    }
    float pitch = ground.x + math::clamp(m_gain * 0.011f, -0.075f, 0.075f);
    float roll = ground.y + math::clamp(m_speed * m_turning * 0.008f, -0.05f, 0.05f);
    for (size_t i = 0; i < m_legs.size(); ++i) {
        if (!m_legs[i].lost) continue;
        pitch += m_spec.wheels[i].hub.z < 0.0f ? -0.055f : 0.055f;
        roll += m_spec.wheels[i].hub.x < 0.0f ? 0.065f : -0.065f;
    }
    // A leg that gives way takes its corner down.
    const float down = sunk();
    float nose = 0.0f, side = 0.0f;
    for (size_t i = 0; i < m_legs.size(); ++i) {
        const float drop = (m_legs[i].buckle - down) * m_spec.foldTo * 2.0f / n;
        nose += m_spec.wheels[i].hub.z < 0.0f ? -drop : drop;
        side += m_spec.wheels[i].hub.x < 0.0f ? drop : -drop;
    }
    // On its belly it lies as the ground does.
    pitch = m_lean.x + (pitch - m_lean.x) * (1.0f - down) + std::atan2(nose, length);
    roll = m_lean.y + (roll - m_lean.y) * (1.0f - down) + std::atan2(side, width);
    const float quick = down > 0.0f ? 2.2f : 1.0f; // it falls faster than it sways
    m_height.to(-settle - down * m_spec.foldTo - 0.02f * static_cast<float>(lost()) * (1.0f - down), 11.0f * quick, 0.75f, dt);
    m_pitch.to(pitch, 10.0f * quick, 0.45f, dt);
    m_roll.to(roll, 10.0f * quick, 0.5f, dt);
    const quat leaning = this->lean();
    Transform& hull = world.get<Transform>(m_hull);
    hull.position = leaning * (m_spec.hull + vec3(0.0f, m_height.at, 0.0f));
    hull.rotation = glm::angleAxis(m_pitch.at, math::kRight) * glm::angleAxis(m_roll.at, vec3(0, 0, 1));
    const quat hullBack = glm::inverse(hull.rotation);

    for (size_t i = 0; i < m_legs.size(); ++i) {
        const ChassisSpec::Wheel& w = m_spec.wheels[i];
        Leg& leg = m_legs[i];
        // Where the hub goes, seen from the hull: on the ground, as far as the suspension reaches.
        float y = w.hub.y + math::clamp(leg.ground - position.y - rises(w.hub), -m_spec.travelDown, m_spec.travelUp);
        if (leg.lost) y = w.hub.y - m_spec.wheelRadius + 0.07f;
        const vec3 hub = hullBack * (leaning * vec3(w.hub.x, y, w.hub.z) - hull.position) - (w.hip - m_spec.hull);
        const vec2 arm(w.knee.y - w.hip.y, w.knee.z - w.hip.z), shin(w.hub.y - w.knee.y, w.hub.z - w.knee.z), rest = arm + shin;
        const float a = glm::length(arm), b = glm::length(shin);
        const float least = std::abs(a - b) + 0.01f;
        vec2 want(hub.y, hub.z);
        // Too close to fold up further: the wheel slides out along the ground instead of into it.
        if (glm::length(want) < least && std::abs(want.x) < least) want.y = std::copysign(std::sqrt(least * least - want.x * want.x), want.y);
        const float reach = math::clamp(glm::length(want), least, a + b - 0.003f);
        // Two links to a point; the knee stays on the side it is on in the model.
        const float bend = wrap(angleOf(arm) - angleOf(rest)) > 0.0f ? 1.0f : -1.0f;
        const float armAt = angleOf(want) + bend * std::acos(math::clamp((a * a + reach * reach - b * b) / (2.0f * a * reach), -1.0f, 1.0f));
        const vec2 knee = a * vec2(std::cos(armAt), std::sin(armAt));
        const float shinAt = angleOf(want * (reach / std::max(glm::length(want), 1.0e-4f)) - knee);
        const float armTurn = wrap(armAt - angleOf(arm)), shinTurn = wrap(shinAt - angleOf(shin) - armTurn);
        world.get<Transform>(leg.arm).rotation = glm::angleAxis(armTurn, math::kRight);
        world.get<Transform>(leg.shin).rotation = glm::angleAxis(shinTurn, math::kRight);
        // Its side's share of driving and turning. Rolling forward turns the top toward -Z.
        const float ground = m_rolled + m_turning * w.hub.x;
        leg.spin = wrap(leg.spin - ground / m_spec.wheelRadius * dt);
        world.get<Transform>(leg.wheel).rotation = glm::angleAxis(leg.spin - armTurn - shinTurn, math::kRight);
    }
}

void Chassis::step(World& world, PhysicsWorld& physics, const Navigation& nav, vec3& position, float& yaw, float turnRate, float acceleration, float dt) {
    if (sunk() > 0.0f) stop();
    if (dt <= 0.0f) return settleIn(world, physics, position, yaw);
    drive(nav, position, yaw, turnRate, acceleration, dt);
    pose(world, physics, position, yaw, dt);
}

} // namespace wl
