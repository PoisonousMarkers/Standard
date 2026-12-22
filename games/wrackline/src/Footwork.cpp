#include "Footwork.h"
#include <algorithm>

namespace wl {

namespace {
float wrap(float a) {
    while (a > math::kPi) a -= math::kTau;
    while (a < -math::kPi) a += math::kTau;
    return a;
}
float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}
vec3 ahead(float yaw) { return {-std::sin(yaw), 0.0f, -std::cos(yaw)}; }
vec3 aside(float yaw) { return {std::cos(yaw), 0.0f, -std::sin(yaw)}; }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }

float stepLength(float speed) { return 0.55f + 0.18f * speed; } // as in PlayerMotor
// How far the body goes while one foot stands: what a leg can reach, not what the step is long.
float contact(float speed, float crouch) { return 0.66f + 0.040f * speed + 0.10f * crouch; }
constexpr float kFront = 0.37f; // share of it that is ahead of the hips
} // namespace

Footwork::Floor Footwork::floorAt(const Gait& g, const vec3& p) const {
    Floor f{g.feet.y, math::kUp};
    if (!g.world) return f;
    const RayHit hit = g.world->raycast(Ray{vec3(p.x, g.feet.y + 0.5f, p.z), vec3(0, -1, 0)}, 0.95f, kLayerDefault);
    // Off an edge, or against something tall: as if the floor went on.
    if (!hit || hit.distance <= 0.0f || hit.normal.y < 0.6f) return f;
    return {hit.point.y, hit.normal};
}

Footwork::Floor Footwork::floorUnder(const Gait& g, const vec3& p, float heading) const {
    Floor f = floorAt(g, p);
    if (!g.world) return f;
    for (const float along : {kBallAhead, -kHeelBehind}) {
        const vec3 off = ahead(heading) * along;
        const Floor other = floorAt(g, p + off);
        if (other.y > f.y - (f.up.x * off.x + f.up.z * off.z) / f.up.y + 0.03f) f = {other.y, math::kUp};
    }
    return f;
}

vec3 Footwork::restAt(const Gait& g, int side, float yaw) const {
    const float out = side ? 1.0f : -1.0f;
    const bool back = side == (g.lead > 0.0f ? 1 : 0);
    return flat(g.feet) + aside(yaw) * (out * (0.125f + 0.03f * g.crouch)) + ahead(yaw) * (back ? -0.07f - 0.17f * g.crouch : 0.07f + 0.15f * g.crouch);
}

// On its way from `at`, going `speed`, to rest at `to` in `left` seconds: one step further. From rest it
// starts and ends without a jerk, and when the goal or the time changes on the way it just bends.
static void swing(float& at, float& speed, float to, float left, float dt) {
    if (left <= dt) {
        at = to, speed = 0.0f;
        return;
    }
    const float u = dt / left, way = to - at, go = speed * left, u2 = u * u;
    const float a = 3.0f * way - 2.0f * go, b = go - 2.0f * way;
    at += (go * u + a * u2 + b * u2 * u);
    speed = (go + 2.0f * a * u + 3.0f * b * u2) / left;
}

void Footwork::lift(Foot& f, float left) {
    f.swinging = true;
    f.now.standing = false;
    f.speed = vec3(0.0f);
    f.rise = 0.0f;
    f.floor = f.now.at.y;
    f.turn = 0.0f;
    f.left = left;
    f.high = 0.0f;
    f.u = 0.0f;
}

void Footwork::settle(const Gait& g, float dt) {
    const vec3 v = flat(g.velocity);
    const float speed = glm::length(v), reach = contact(speed, g.crouch), cycle = 2.0f * stepLength(speed);
    const vec3 way = v / std::max(speed, 1.0f);
    for (int s = 0; s < 2; ++s) {
        Foot& f = m_feet[static_cast<size_t>(s)];
        const vec3 before = f.now.at, going = f.swinging ? f.speed + vec3(0, f.rise, 0) : vec3(0.0f);
        const float t = m_phase + 0.5f * static_cast<float>(s), place = t - std::floor(t);
        f.at = place;
        vec3 at = restAt(g, s, m_hips);
        const bool behind = m_going && place >= m_share; // about to be lifted
        if (m_going) at = flat(g.feet) + aside(m_hips) * ((s ? 1.0f : -1.0f) * 0.08f) + way * (behind ? reach * (kFront - 1.0f) : kFront * reach - cycle * place);
        if (!g.onFeet && g.spread != vec2(0.0f)) at = flat(g.feet) + g.way * g.spread[s] + aside(m_hips) * (s ? 0.10f : -0.10f);
        const Floor floor = g.onFeet ? floorUnder(g, at, m_hips) : Floor{g.feet.y, math::kUp};
        at.y = floor.y;
        // Taken off the floor in the middle of a step: it comes along, it doesn't jump.
        if (m_fresh || g.onFeet) {
            f.rest = f.restSpeed = vec3(0.0f);
        } else if (m_wasOnFeet) {
            f.restSpeed = going - g.velocity;
            f.rest = before + going * dt - at;
        } else { // a spring without overshoot
            constexpr float quick = 14.0f;
            const vec3 pull = f.restSpeed + quick * f.rest;
            const float gone = std::exp(-quick * dt);
            f.rest = (f.rest + pull * dt) * gone;
            f.restSpeed = (f.restSpeed - quick * pull * dt) * gone;
        }
        f.now.at = at + f.rest;
        f.ground = floor.y;
        f.now.up = floor.up;
        f.now.heading = m_fresh || g.onFeet ? m_hips : f.now.heading + wrap(m_hips - f.now.heading) * (1.0f - std::exp(-12.0f * dt));
        f.now.heel = m_fresh ? 0.0f : math::damp(f.now.heel, 0.0f, 18.0f, dt);
        f.now.standing = true;
        f.swinging = false;
        f.u = 1.0f;
        f.speed = vec3(0.0f);
    }
}

void Footwork::step(const Gait& g, const MotionTuning& t, float dt) {
    const vec3 v = flat(g.velocity);
    const float speed = glm::length(v);
    // Put somewhere else, not walked there: the feet come along.
    if (glm::length(g.feet - m_body) > 1.0f + 2.0f * glm::length(g.velocity) * dt) m_fresh = true;
    m_body = g.feet;
    if (m_fresh) {
        m_hips = m_stand = m_look = g.look;
        m_going = false;
        m_offset = m_drop = m_dropSpeed = m_moving = m_still = 0.0f;
    }
    const float turning = m_fresh || dt <= 0.0f ? 0.0f : wrap(g.look - m_look) / dt;
    m_look = g.look;

    // --- Going somewhere, or not ---
    const bool wasGoing = m_going;
    m_going = g.onFeet && speed > (m_going ? 0.45f : 0.6f);
    m_share = math::clamp(contact(speed, g.crouch) / (2.0f * stepLength(speed)), 0.24f, 0.60f);
    float motor = g.stride / math::kTau;
    // The steps start with the foot that is ready for it, and find back to the body's own count slowly.
    m_offset -= math::clamp(m_offset, -0.30f * dt, 0.30f * dt) * (m_going ? 1.0f : 0.0f);
    if (m_going && !wasGoing) {
        int first = 0;
        float place = m_share;
        if (m_feet[0].swinging || m_feet[1].swinging) {
            first = m_feet[0].swinging ? 0 : 1; // one is on its way: it goes on
            const Foot& on = m_feet[static_cast<size_t>(first)];
            place = 1.0f - math::clamp(on.left * speed / (2.0f * stepLength(speed)), 0.05f, 1.0f - m_share);
        } else {
            // The one further back along the way.
            first = glm::dot(m_feet[0].now.at - m_feet[1].now.at, v) < 0.0f ? 0 : 1;
        }
        m_offset = place - 0.5f * static_cast<float>(first) - motor;
        m_offset -= std::round(m_offset);
    }
    const bool landed = g.onFeet && !m_wasOnFeet && g.fell;
    if (landed || (g.onFeet && m_spread)) { // down from a jump, up from a slide or a roll: the leading leg, the right one, takes it
        m_offset = 0.5f - motor;
        m_offset -= std::round(m_offset);
    }
    m_spread = !g.onFeet && g.spread != vec2(0.0f);
    m_phase = motor + m_offset;
    m_phase -= std::floor(m_phase);
    // The feet may start their count anew; hips and arms swing over to it.
    const float late = m_offset - m_late;
    m_late += (late - std::round(late)) * (m_moving < 0.05f ? 1.0f : 1.0f - std::exp(-9.0f * dt));
    m_sway = motor + m_late;
    m_sway -= std::floor(m_sway);
    m_moving = math::damp(m_moving, m_going ? 1.0f : 0.0f, m_going ? 14.0f : 9.0f, dt);

    if (m_fresh || !g.onFeet || landed) {
        if (!m_fresh) m_hips = m_stand = g.travel;
        settle(g, dt);
        m_wasOnFeet = g.onFeet;
        m_still = 0.0f;
        m_fresh = false;
        m_drop = math::damp(m_drop, 0.0f, 12.0f, dt);
        m_slope = math::damp(m_slope, 0.0f, 8.0f, dt);
        return;
    }

    m_wasOnFeet = true;

    // --- Standing: turn on the spot by stepping round ---
    m_still = m_going ? 0.0f : m_still + dt;
    const float off = wrap(g.look - m_stand);
    if (m_going) {
        m_stand = g.travel;
    } else {
        const float allowed = math::radians(t.footTurn) * (1.0f - 0.35f * g.aim);
        const bool idle = std::abs(turning) < 0.2f && m_still > 0.7f; // stood a while a little twisted: straighten up
        if (!wasGoing && (std::abs(off) > allowed || (idle && std::abs(off) > 0.26f))) m_stand = wrap(g.look + math::clamp(turning * 0.5f * t.stepTime, -0.5f, 0.5f));
        else if (wasGoing) m_stand = wrap(m_stand + math::clamp(off, -allowed, allowed) * 0.5f);
    }

    const float cycleTime = 2.0f * stepLength(speed) / std::max(speed, 0.3f);
    const vec3 way = v / std::max(speed, 1.0f);
    const float hurry = 1.0f + 0.8f * math::saturate((std::abs(off) - 0.8f) / 1.2f);
    for (int s = 0; s < 2; ++s) {
        Foot &f = m_feet[static_cast<size_t>(s)], &other = m_feet[static_cast<size_t>(1 - s)];
        const float out = s ? 1.0f : -1.0f;
        const float ph = m_phase + 0.5f * static_cast<float>(s), place = ph - std::floor(ph);
        f.at = place;
        const float far = glm::length(flat(f.now.at) - flat(g.feet)); // from under the body

        if (!f.swinging) {
            if (m_going) {
                // Its time is up, or the body has got away from it.
                const bool behind = glm::dot(flat(f.now.at) - flat(g.feet), v) < 0.0f;
                if ((place >= m_share && place < 0.90f) || (far > 0.60f && behind) || far > 0.75f) lift(f, (1.0f - (place < 0.85f ? place : 0.5f)) * cycleTime);
            } else {
                // One foot at a time, the worse one first; hurried when the view runs away from them.
                const vec3 miss = restAt(g, s, m_stand) - flat(f.now.at), missOther = restAt(g, 1 - s, m_stand) - flat(other.now.at);
                const float turn = std::abs(wrap(m_stand - f.now.heading)), need = glm::length(miss) + 0.3f * turn;
                const float needOther = glm::length(missOther) + 0.3f * std::abs(wrap(m_stand - other.now.heading)) + (out * off < 0.0f || (off == 0.0f && s == 0) ? 0.0f : 0.01f);
                const bool free = !other.swinging || (other.u > 0.6f && std::abs(off) > 1.0f);
                if (free && need > 0.10f && (other.swinging || need >= needOther)) lift(f, t.stepTime / hurry);
            }
            if (!f.swinging) f.now.at.y = math::damp(f.now.at.y, f.ground, 25.0f, dt);
        } else if (m_going != wasGoing) {
            f.left = m_going ? std::max((1.0f - place) * cycleTime, 0.12f) : math::clamp(f.left, std::min(0.16f, t.stepTime), t.stepTime);
        }
        if (f.swinging) {
            // It comes down when its place in the two steps comes round, which is sooner when you speed up.
            if (m_going && place > 0.5f) f.left = math::damp(f.left, (1.0f - place) * cycleTime, 30.0f, dt);
            const float left = f.left;
            float after = std::max(left - dt, 0.0f);
            // Where the body will be then, and the foot from there.
            const float width = math::lerp(0.085f, 0.055f, g.sprint) + 0.03f * g.crouch;
            const vec3 there = m_going ? flat(g.feet) + v * after + way * (kFront * contact(speed, g.crouch)) + aside(g.travel) * (out * width)
                                       : restAt(g, s, m_stand) + v * std::min(after, 0.1f);
            // A leg is only so quick: better a little late than thrown.
            const float quickest = 1.3f * glm::length(there - flat(f.now.at)) / (9.0f + speed);
            const float rest = std::max(left, quickest > 1.5f * dt ? quickest : 0.0f);
            after = std::max(rest - dt, 0.0f);
            const Floor to = floorUnder(g, there, f.now.heading);
            // Coming to a stand it is there before it is down, so that it doesn't skim over the floor.
            const float across = m_going ? rest : std::max({f.u < 0.8f ? rest * (0.8f - f.u) / (1.0f - f.u) : 0.0f, std::min(quickest, rest), 0.05f});
            swing(f.now.at.x, f.speed.x, there.x, across, dt);
            swing(f.now.at.z, f.speed.z, there.z, across, dt);
            swing(f.floor, f.rise, to.y, to.y > f.floor ? std::max(0.6f * rest, dt) : rest, dt); // up early, down late
            f.u = rest <= dt ? 1.0f : f.u + (1.0f - f.u) * dt / rest;
            f.left = after;
            const float high = m_going ? (0.07f + 0.042f * speed + 0.06f * g.sprint) * (1.0f - 0.35f * g.crouch) * (1.0f - 0.45f * math::saturate(m_slope / 0.26f)) : 0.04f + 0.10f * math::saturate(glm::length(there - flat(f.now.at)));
            f.high = f.high <= 0.0f ? high : m_going ? math::damp(f.high, high, 12.0f, dt) : std::max(f.high, 0.0f);
            const float bow = std::sin(math::kPi * std::pow(f.u, m_going ? 0.80f : 1.0f));
            f.now.at.y = f.floor + f.high * bow * bow;
            f.now.up = to.up;
            swing(f.now.heading, f.turn, f.now.heading + wrap((m_going ? g.travel : m_stand) - f.now.heading), left, dt);
            if (f.u >= 1.0f) {
                f.swinging = false;
                f.now.standing = true;
                f.now.heading = wrap(f.now.heading);
                f.now.at.y = f.ground = to.y;
            }
        }
        // The heel comes up at the end of a stand and stays up as the leg folds behind; the toes a little before it lands.
        const float run = math::saturate((speed - 1.0f) / 3.4f) * m_moving;
        float heel = 0.0f;
        if (m_going && !f.swinging) heel = place > 0.9f ? 0.0f : (0.35f + 0.35f * run) * smooth((place / m_share - 0.45f) / 0.55f); // above that it is just down, a little early
        else if (f.swinging && m_going) heel = (0.35f + 0.75f * run) * (1.0f - smooth((f.u - 0.15f) / 0.6f)) - (0.22f - 0.12f * run) * smooth((f.u - 0.7f) / 0.25f);
        else if (f.swinging) heel = 0.30f * std::sin(math::kPi * f.u);
        else if (s == (g.lead > 0.0f ? 1 : 0)) heel = 0.8f * g.crouch * (1.0f - m_moving);
        f.now.heel = math::damp(f.now.heel, heel, 30.0f, dt);
    }

    // --- Hips ---
    const float a = m_feet[0].now.heading, middle = a + 0.5f * wrap(m_feet[1].now.heading - a);
    const float standing = middle + math::clamp(wrap(g.look - middle), -1.6f, 1.6f) * 0.35f;
    m_hips = m_going ? g.travel : wrap(standing);

    // The lower foot has to reach the floor.
    float low = 0.0f;
    for (const Foot& f : m_feet)
        if (!f.swinging) low = std::min(low, f.now.at.y - g.feet.y);
    low = std::max(low, -0.22f) * (m_going ? 0.6f : 1.0f);
    m_dropSpeed += (18.0f * 18.0f * (low - m_drop) - 2.0f * 18.0f * m_dropSpeed) * std::min(dt, 0.03f);
    m_drop += m_dropSpeed * std::min(dt, 0.03f);
    const vec3 up = floorAt(g, g.feet).up;
    m_slope = math::damp(m_slope, speed > 0.5f ? std::atan2(-glm::dot(flat(up), v / speed), up.y) : 0.0f, 8.0f, dt);
}

} // namespace wl
