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

// Between -1 and 1, another one for every step and every `what`.
float chance(int step, int what) {
    uint32_t x = static_cast<uint32_t>(step) * 2654435761u + static_cast<uint32_t>(what) * 40503u;
    x = (x ^ (x >> 15)) * 2246822519u;
    x ^= x >> 13;
    return static_cast<float>(x % 2001u) / 1000.0f - 1.0f;
}
constexpr float kStopping = 13.0f;    // a body that lets go of the keys goes on for its speed over this, metres
constexpr float kBrakeAhead = 0.36f;  // metres from under the body, the foot that takes it
constexpr float kDown = 0.075f;       // s it takes from half way to the floor
constexpr float kStays = 0.95f;       // s it stays out there; the other one comes up behind it
constexpr float kLegsStop = 60.0f;    // m/s^2 the legs slow down at most; braking from a sprint takes 45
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
    // Follow a continuous slope. At a lip, support the whole boot on the highest
    // contact, including a kerb that catches only the toe or one edge.
    const vec3 front = ahead(heading), edge = aside(heading) * 0.045f;
    float top = f.y;
    bool stepped = false;
    for (const vec3& off : {front * kBallAhead, front * kTipAhead, -front * kHeelBehind, edge, -edge}) {
        const Floor other = floorAt(g, p + off);
        top = std::max(top, other.y);
        const float plane = f.y - glm::dot(f.up, off) / f.up.y;
        if (other.y > plane + 0.012f) stepped = true;
    }
    return stepped ? Floor{top, math::kUp} : f;
}

vec3 Footwork::restAt(const Gait& g, int side, float yaw) const {
    const float out = side ? 1.0f : -1.0f;
    return flat(g.feet) + aside(yaw) * (out * (0.134f + 0.021f * g.crouch)) + ahead(yaw) * ((side != m_front ? -0.115f - 0.125f * g.crouch : 0.115f + 0.105f * g.crouch) - 0.05f * g.aim * (1.0f - g.crouch));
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

Footwork::Stride Footwork::strideOf(const Gait& g) const {
    Stride r;
    const vec3 v = flat(g.velocity);
    const float speed = glm::length(v);
    r.way = v / std::max(speed, 1.0f);
    const vec3 dir = speed > 0.05f ? v / speed : ahead(g.travel);
    const float along = glm::dot(dir, ahead(g.travel)), across = glm::dot(dir, aside(g.travel));
    r.back = smooth((0.35f - along) / 0.7f);
    r.aside = smooth((std::abs(across) - 0.25f) / 0.55f);
    r.step = g.shorter * stepLength(speed, glm::dot(dir, ahead(g.look)));
    // What a leg can reach, not what the step is long. Backwards and sideways that is less.
    r.reach = std::min((0.86f + 0.018f * speed + 0.07f * (1.0f - math::saturate((speed - 2.4f) / 1.5f))) * (1.0f - 0.20f * std::max(r.back, 0.8f * r.aside)) * (1.0f - 0.18f * r.back) * (1.0f - 0.10f * g.aim), 1.2f * r.step);
    r.front = math::lerp(0.37f - 0.045f * math::saturate((speed - 2.0f) / 2.4f), 0.42f, std::max(r.back, r.aside));
    r.heading = g.travel - 0.5f * along * across;
    // Side by side over the way; going sideways the leading foot stays ahead of the other one, and
    // they pass one before the other.
    const float width = math::lerp(0.085f, 0.055f, g.sprint) + 0.03f * g.crouch + 0.004f * r.back;
    const vec3 beside(-dir.z, 0.0f, dir.x);
    const float clear = math::lerp(width, 0.135f, r.aside);
    r.off = beside * (clear * math::clamp(3.0f * along, -1.0f, 1.0f)) + dir * (0.13f * across * r.aside);
    return r;
}

void Footwork::lift(Foot& f, float left) {
    ++m_steps;
    f.longer = chance(m_steps, 0), f.wider = chance(m_steps, 1), f.higher = chance(m_steps, 2);
    f.swinging = true;
    f.now.standing = false;
    f.speed = vec3(0.0f);
    f.rise = 0.0f;
    f.floor = f.now.at.y;
    f.turn = 0.0f;
    f.left = left;
    f.high = 0.0f;
    f.u = 0.0f;
    f.aimed = false;
    f.stay = 0.0f;
}

void Footwork::settle(const Gait& g, float dt) {
    const vec3 way = m_go.way;
    const float reach = m_go.reach, cycle = 2.0f * m_go.step;
    for (int s = 0; s < 2; ++s) {
        Foot& f = m_feet[static_cast<size_t>(s)];
        const vec3 before = f.now.at, going = f.swinging ? f.speed + vec3(0, f.rise, 0) : vec3(0.0f);
        const float t = m_phase + 0.5f * static_cast<float>(s), place = t - std::floor(t);
        f.at = place;
        vec3 at = restAt(g, s, m_hips);
        const bool behind = m_going && place >= m_share; // about to be lifted
        if (m_going) at = flat(g.feet) + m_go.off * (s ? 1.0f : -1.0f) + way * (behind ? reach * (m_go.front - 1.0f) : m_go.front * reach - cycle * place);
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
    // Without terrain the floor is the plane through the feet. When the runner stands still
    // on a moving deck the contacts and the target of a last step travel with that plane.
    if (!m_fresh && !g.world && g.onFeet && m_wasOnFeet) {
        const vec3 delta = g.feet - m_body;
        const vec3 carried = speed < 0.001f ? delta : vec3(0.0f, delta.y, 0.0f);
        for (Foot& f : m_feet) {
            f.now.at += carried;
            f.goal += carried;
            f.ground += carried.y;
            f.floor += carried.y;
        }
    }
    m_body = g.feet;
    if (m_fresh) {
        m_hips = m_stand = m_look = g.look;
        m_going = false;
        m_offset = m_drop = m_dropSpeed = m_moving = m_still = 0.0f;
    }
    const float turning = m_fresh || dt <= 0.0f ? 0.0f : wrap(g.look - m_look) / dt;
    m_look = g.look;

    // A wall stops the body from one picture to the next, but not the legs: how a step looks goes by their pace.
    // Where the feet go is up to the body. Whatever slows down by itself has the same pace as its legs.
    const float before = m_fresh || !m_wasOnFeet || !g.onFeet ? 0.0f : glm::length(m_velocity);
    const float pace = std::max(speed, before - kLegsStop * dt);
    // A foot in the air goes along with the body. What the body loses faster than legs slow down, the foot loses too:
    // with all of its speed it would shoot through under hips that stand, and throw the knee up. It is never pushed back.
    if (const float lost = m_speed - speed - kLegsStop * dt; before > 0.0f && lost > 0.0f) {
        const vec3 on = m_velocity / before;
        for (Foot& f : m_feet)
            if (f.swinging && !f.aimed) f.speed -= on * math::clamp(glm::dot(f.speed, on), 0.0f, lost);
    }
    m_speed = speed;

    // Into a new direction it is pushed from the side: the feet come down further out on the other one.
    {
        vec3 push = m_fresh || !m_wasOnFeet || dt <= 0.0f ? vec3(0.0f) : (v - m_velocity) / dt;
        if (speed > 0.3f) push -= v * (glm::dot(push, v) / (speed * speed));
        m_velocity = pace <= speed ? v : speed > 0.05f ? v * (pace / speed) : m_velocity * (pace / before);
        m_pushed = m_fresh ? vec3(0.0f) : math::damp(m_pushed, push * std::min(speed / 2.0f, 1.0f), 13.0f, dt);
    }

    // --- Going somewhere, or not ---
    const bool wasGoing = m_going;
    m_going = g.onFeet && speed > (m_going ? 0.45f : 0.6f);
    {
        const float back = m_go.back, aside = m_go.aside; // turning round in a run takes a moment
        m_go = strideOf(g);
        if (wasGoing) m_go.back = math::damp(back, m_go.back, 16.0f, dt), m_go.aside = math::damp(aside, m_go.aside, 16.0f, dt);
    }
    {
        Gait legs = g;
        legs.velocity = m_velocity;
        const Stride paced = pace > speed ? strideOf(legs) : m_go;
        m_share = math::clamp(paced.reach / (2.0f * paced.step), 0.24f, 0.60f);
    }
    float motor = g.stride / math::kTau;
    // The steps start with the foot that is ready for it, and keep that lead on the body's own count. That
    // count goes on from wherever the last walk ended, so finding back to it would change the steps by chance.
    if (m_going && !wasGoing) {
        int first = 0;
        float place = std::max(m_share, 0.55f); // a short first step
        if (m_feet[0].swinging || m_feet[1].swinging) {
            first = m_feet[0].swinging ? 0 : 1; // one is on its way: it goes on
            const Foot& on = m_feet[static_cast<size_t>(first)];
            // Only just lifted, or still behind the other one, it may as well make the whole first step. Well
            // ahead it comes down, and the other one makes it.
            const float past = glm::dot(on.now.at - m_feet[static_cast<size_t>(1 - first)].now.at, v) / speed;
            place = math::lerp(place, 1.0f - math::clamp(on.left * speed / (2.0f * m_go.step), 0.05f, 1.0f - m_share), std::max(smooth(on.u) * smooth(past / 0.20f + 1.0f), smooth(10.0f * past - 1.0f)));
        } else {
            // The one behind comes through. To the side it is the one on that side, or the legs would cross.
            const float ahead0 = glm::dot(m_feet[0].now.at - m_feet[1].now.at, v) / speed;
            const float across = glm::dot(v, aside(m_hips)) / speed;
            first = std::abs(across) > 0.3f && std::abs(ahead0) < 0.45f ? (across > 0.0f ? 1 : 0) : ahead0 > 0.0f ? 1 : 0;
        }
        m_offset = place - 0.5f * static_cast<float>(first) - motor;
        m_offset -= std::round(m_offset);
    }
    const bool landed = g.onFeet && !m_wasOnFeet && g.fell;
    if (landed || (g.onFeet && m_spread)) { // down from a jump, up from a slide or a roll: the leading leg takes it
        m_offset = (g.first ? 0.5f : 0.0f) - motor;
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

    // The one that is furthest behind and still stands pushes the body off.
    if (!m_fresh && m_wasOnFeet && !g.onFeet) {
        const auto behind = [&](int s) { return -glm::dot(m_feet[static_cast<size_t>(s)].now.at - g.feet, m_go.way) - (m_feet[static_cast<size_t>(s)].swinging ? 0.5f : 0.0f); };
        m_back = behind(0) > behind(1) ? 0 : 1;
        if (speed < 0.5f) m_back = g.lead > 0.0f ? 1 : 0;
    }
    // The knees take a landing: the body goes on down as fast as it came, softly to a stop, and up again.
    if (!g.onFeet) m_fall = std::max(-g.rise, 0.0f);
    if (landed && !m_fresh) { // from higher up deeper and slower
        const float fall = math::clamp(m_fall, 0.0f, 9.5f), deep = 0.0360f * std::pow(fall, 1.14f) * (1.0f - 0.65f * g.crouch);
        m_sinkQuick = 1.0f / (0.070f + 0.006f * fall), m_riseQuick = 10.0f - 0.45f * fall;
        m_sinkSpeed = -2.718f * deep * m_sinkQuick;
    }
    if (m_fresh || !g.onFeet) m_sinkSpeed = 0.0f;
    m_was = m_fresh ? 0.0f : std::max(speed, math::damp(m_was, speed, 5.0f, dt));
    m_sinceStop = !m_going && wasGoing && g.onFeet ? 0.0f : std::min(m_sinceStop + dt, 9.0f);
    m_sinceGo = m_going && !wasGoing && !landed ? 0.0f : std::min(m_sinceGo + dt, 9.0f);
    if (m_fresh || !g.onFeet) m_brake = 0.0f, m_sinceGo = 9.0f;
    if (m_sinceStop == 0.0f) {
        m_brake = math::clamp((m_was - 1.6f) / 2.8f, 0.0f, 1.6f);
        // The one that is ahead takes it: it stands there already, or comes down there.
        const auto lead = [&](int s) { return glm::dot(flat(m_feet[static_cast<size_t>(s)].now.at) - restAt(g, s, m_hips), m_brakeWay); };
        const bool inAir = m_feet[0].swinging || m_feet[1].swinging;
        m_brakeFoot = lead(0) > lead(1) ? 0 : 1;
        if (inAir && lead(m_brakeFoot) < 0.12f) m_brakeFoot = m_feet[0].swinging ? 0 : 1;
        const bool lands = m_feet[static_cast<size_t>(m_brakeFoot)].swinging;
        m_brakeAt = math::clamp(lead(m_brakeFoot), lands ? (kBrakeAhead - 0.125f) * std::min(m_brake, 1.0f) : 0.0f, 0.30f);
    } else if (m_going && speed > 0.5f) m_brakeWay = v / speed;
    // Sinks into the first step and onto the last one.
    {
        const auto once = [](float t, float in, float out) { return t < in ? smooth(t / in) : 1.0f - smooth((t - in) / out); };
        const float give = -0.070f * m_moving * m_go.back * (1.0f - g.crouch) - (1.0f - 0.7f * g.crouch) * (0.055f * once(m_sinceGo, 0.07f, 0.22f) * (m_going ? 1.0f : 0.0f) + 0.105f * m_brake * once(m_sinceStop + 0.06f, 0.14f, 0.40f));
        const int parts = std::max(1, static_cast<int>(std::ceil(dt * 120.0f)));
        const float h = dt / static_cast<float>(parts);
        for (int i = 0; i < parts; ++i) {
            m_giveSpeed += (22.0f * 22.0f * (give - m_give) - 2.0f * 22.0f * m_giveSpeed) * h;
            m_give += m_giveSpeed * h;
            const float quick = m_sinkSpeed < 0.0f ? m_sinkQuick : m_riseQuick;
            m_sinkSpeed += (-quick * quick * m_sink - 2.0f * quick * m_sinkSpeed) * h;
            m_sink += m_sinkSpeed * h;
        }
        if (m_fresh) m_give = m_giveSpeed = m_sink = m_sinkSpeed = 0.0f;
    }

    if (m_fresh) m_front = g.lead > 0.0f ? 0 : 1;
    if (m_fresh || !g.onFeet || landed) {
        if (!m_fresh) m_hips = m_stand = g.travel;
        settle(g, dt);
        if (landed && m_going) { // one foot takes it, the other is on its way through already
            Foot& f = m_feet[static_cast<size_t>(1 - g.first)];
            lift(f, m_go.step / std::max(speed, 0.3f));
            f.now.at = flat(g.feet) - m_go.way * 0.12f + m_go.off * (g.first ? -1.0f : 1.0f) + vec3(0, f.floor, 0);
            f.speed = v;
            f.u = 0.42f;
        }
        m_wasOnFeet = g.onFeet;
        m_still = 0.0f;
        m_fresh = false;
        m_drop = math::damp(m_drop, 0.0f, 12.0f, dt);
        m_slope = math::damp(m_slope, 0.0f, 8.0f, dt);
        return;
    }

    m_wasOnFeet = true;

    // The foot that took the end of the run stays the one in front. Behind a gun it is the one on the other side of it.
    if (m_sinceStop == 0.0f) m_front = m_brakeFoot;
    const bool stays = !g.before && !m_going && m_brake > 0.0f && m_sinceStop <= kStays;
    if ((g.aim > 0.3f || g.crouch > 0.3f) && !stays) m_front = g.lead > 0.0f ? 0 : 1;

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

    const float cycleTime = 2.0f * m_go.step / std::max(speed, 0.3f);
    const vec3 way = m_go.way;
    // The end of a run: a foot out ahead, and there it stays; it only comes in when the body has long come to rest.
    const float out0 = stays ? m_brakeAt : 0.0f;
    const auto rest = [&](int s) { return restAt(g, s, m_stand) + m_brakeWay * (s == m_brakeFoot ? out0 : 0.5f * out0); };
    const float hurry = 1.0f + 0.8f * math::saturate((std::abs(off) - 0.8f) / 1.2f);
    const bool brakes = m_was > speed + 1.0f; // slows down hard
    float early = 0.0f;                       // of the two steps, that a foot was down before its time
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
                if ((place >= m_share && place < 0.90f) || (far > 0.60f && behind) || far > 0.69f) lift(f, (1.0f - (place < 0.85f ? place : 0.5f)) * cycleTime);
            } else {
                // One foot at a time, the worse one first; hurried when the view runs away from them.
                const vec3 miss = rest(s) - flat(f.now.at), missOther = rest(1 - s) - flat(other.now.at);
                const float turn = std::abs(wrap(m_stand - f.now.heading)), need = glm::length(miss) + 0.3f * turn;
                const float needOther = glm::length(missOther) + 0.3f * std::abs(wrap(m_stand - other.now.heading)) + (out * off < 0.0f || (off == 0.0f && s == 0) ? 0.0f : 0.01f);
                const bool free = !other.swinging || (other.u > 0.6f && std::abs(off) > 1.0f);
                if (free && need > math::lerp(s == m_front ? 0.16f : 0.20f, 0.10f, std::max(g.aim, math::saturate(std::abs(off) / 0.3f))) && // nobody shuffles to put them right
                     (other.swinging || need >= needOther)) lift(f, t.stepTime / hurry);
            }
            if (!f.swinging) f.now.at.y = math::damp(f.now.at.y, f.ground, 25.0f, dt);
        } else if (m_going != wasGoing) {
            f.left = m_going ? std::max((1.0f - place) * cycleTime, 0.12f) : s == m_brakeFoot && m_brake > 0.0f ? std::min(f.left, 0.05f) : math::clamp(f.left, std::min(0.16f, t.stepTime), t.stepTime);
        }
        if (f.swinging) {
            // It comes down when its place in the two steps comes round, which is sooner when you speed up.
            // In a hard stop it doesn't wait for the slowing count: it is needed down there.
            if (m_going && place > 0.5f && !(brakes && f.left < (1.0f - place) * cycleTime)) f.left = math::damp(f.left, (1.0f - place) * cycleTime, 30.0f, dt);
            if (m_going && brakes && place > 0.5f && f.u > 0.45f) f.left = std::min(f.left, kDown * (1.0f - f.u) / 0.55f + 0.015f);
            const float left = f.left;
            float after = std::max(left - dt, 0.0f);
            // Where the body will be then, and the foot from there.
            vec3 there = m_going ? flat(g.feet) + v * after + way * (m_go.front * m_go.reach + 0.025f * f.longer * m_go.step) + m_go.off * (out * (1.0f + 0.12f * f.wider))
                                       : rest(s) + v * std::min(after, 0.1f);
            // It is going to stop: well ahead of where that will be, to lean against.
            if (m_going && place > 0.5f && m_go.back < 0.5f) {
                const float hard = smooth((m_was - speed - 0.8f) / 1.0f);
                there = math::lerp(there, flat(g.feet) + v / kStopping + m_brakeWay * kBrakeAhead + m_go.off * (1.3f * out), hard);
            }
            if (m_going) {
                const vec3 beside = aside(m_hips);
                const float away = -0.013f * glm::dot(m_pushed, beside); // to the right
                there += beside * (0.17f * std::tanh(away / 0.17f) * (away * out > 0.0f ? 1.0f : 0.35f)); // the outer one most
            }
            // The last moment it goes for a place on the floor, whatever the body does.
            if (m_going && left < 0.05f) {
                if (!f.aimed) f.goal = there, f.aimed = true;
                there = f.goal;
            } else f.aimed = false;
            // A leg is only so quick: better a little late than thrown.
            const float yetTo = glm::length(there - flat(f.now.at)), quickest = math::lerp(1.9f, 1.3f, math::saturate(speed)) * yetTo / (9.0f + speed);
            const float due = std::max({left, quickest > 0.6f * dt ? quickest : 0.0f, f.aimed && left < 0.05f ? 0.0045f * glm::length(f.speed) : 0.0f});
            after = std::max(due - dt, 0.0f);
            const Floor to = floorUnder(g, there, f.now.heading);
            // Coming to a stand it is there before it is down, so that it doesn't skim over the floor.
            const float slow = std::max(m_go.back, 1.0f - math::saturate((speed - 2.0f) / 2.4f)); // a low foot comes up and down more steeply, it doesn't skim
            const float by = m_going ? 1.0f - 0.12f * slow : 0.8f; // of the swing
            const float across = std::max({f.u < by ? due * (by - f.u) / (1.0f - f.u) : 0.0f, std::min(quickest, due), std::min(0.05f, m_going ? due : 0.05f)});
            if (due <= dt && m_going) f.now.at += flat(there - f.now.at) * std::min(1.0f, 1.5f * dt / std::max(yetTo, 1e-4f)); // down where it is, not pulled to where it should be
            else {
                swing(f.now.at.x, f.speed.x, there.x, across, dt);
                swing(f.now.at.z, f.speed.z, there.z, across, dt);
            }
            // The body may turn round and run away from it: it is never further off than a leg goes.
            const vec3 from = flat(f.now.at) - flat(g.feet);
            if (const float off = glm::length(from); off > 0.62f) f.now.at += from * ((0.62f + 0.06f * std::tanh((off - 0.62f) / 0.06f)) / off - 1.0f);
            swing(f.floor, f.rise, to.y, to.y > f.floor ? std::max(0.6f * due, dt) : due, dt); // up early, down late
            f.u = due <= dt ? 1.0f : f.u + (1.0f - f.u) * dt / due;
            f.left = after;
            // Going forward it is high while it is still behind, and low as it comes ahead. Backwards and sideways it stays low.
            const float lifted = math::lerp(0.045f + 0.150f * smooth((speed - 1.8f) / 2.8f) + 0.163f * g.sprint, 0.05f + 0.006f * speed, std::max(m_go.back, 0.6f * m_go.aside));
            const float high = m_going ? lifted * (1.0f + 0.05f * f.higher) * (1.0f + 0.35f * g.crouch * (1.0f - m_go.back)) * (1.0f - 0.35f * math::saturate(m_slope / 0.26f)) : 0.04f + 0.10f * math::saturate(glm::length(there - flat(f.now.at)));
            f.high = f.high <= 0.0f ? high : m_going ? math::damp(f.high, high, 12.0f, dt) : std::max(f.high, 0.0f);
            // The form of the swing goes by the pace, or a foot in the air would change its height at once in a sudden stop.
            const bool strides = m_going || (pace > speed && pace > 0.45f);
            const float calm = std::max(m_go.back, 1.0f - math::saturate((pace - 2.0f) / 2.4f));
            const float bow = std::sin(math::kPi * std::pow(f.u, strides ? math::lerp(0.60f, 0.76f, calm) : 1.0f));
            float shape = std::pow(bow, strides ? math::lerp(2.0f, 1.25f, calm) : 2.0f);
            // In a run the heel goes up behind, comes through under a knee that is up as well, and then drops: it doesn't
            // glide in over the floor. In a sprint it goes to the height of the seat and stays up longer.
            const float run = strides ? (1.0f - calm) * (1.0f - 0.6f * m_go.aside) : 0.0f;
            if (run > 0.0f) {
                const float from = math::lerp(0.30f, 0.36f, g.sprint), x = math::saturate((f.u - from) / (1.0f - from));
                const float drop = 1.0f - 0.20f * smooth(x / 0.45f) - 0.80f * std::pow(x, math::lerp(2.7f, 2.3f, g.sprint));
                shape = math::lerp(shape, smooth(f.u / from) * std::max(drop, 0.0f), run);
            }
            // With a good way to go yet it stays up: the body may have turned round under it.
            f.stay = math::damp(f.stay, 0.07f * smooth(f.u / 0.3f) * smooth(yetTo / 0.6f - 0.15f), 25.0f, dt);
            const float yet = f.stay * (f.u >= 1.0f ? 0.0f : 1.0f);
            f.now.at.y = f.floor + std::max(f.high * shape, yet);
            f.now.up = to.up;
            swing(f.now.heading, f.turn, f.now.heading + wrap((m_going ? m_go.heading : m_stand) - f.now.heading), left, dt);
            if (f.u >= 1.0f) {
                f.swinging = false;
                f.now.standing = true;
                f.now.heading = wrap(f.now.heading);
                // A last turn or a long stride can put the foot short of its goal.
                // Keep the contact where it actually landed for the entire stance.
                const Floor here = floorUnder(g, f.now.at, f.now.heading);
                f.now.up = here.up;
                f.now.at.y = f.ground = here.y;
                if (brakes && m_going && place > 0.5f && place < 0.97f) early = 1.0f - place;
            } else if (g.world) {
                // The boot may cross a higher step on its way down to a lower one.
                const Floor here = floorUnder(g, f.now.at, f.now.heading);
                if (here.y > f.now.at.y) {
                    f.floor += here.y - f.now.at.y; // continue the swing from the raised position
                    f.rise = std::max(0.0f, f.rise);
                    f.now.at.y = here.y;
                    f.now.up = here.up;
                }
            }
        }
        // Forward: down on the heel, or nearly flat when fast; over the ball at the end of a stand, and the boot
        // hangs behind until the leg comes through. Backwards: down on the toes, off with the whole sole.
        const float run = math::saturate((speed - 1.0f) / 3.4f) * m_moving, low = 1.0f - 0.35f * m_go.aside;
        const float strike = math::lerp(0.26f, 0.24f, run) * (1.0f - 0.8f * g.sprint), part = place / m_share;
        float heel = 0.0f;
        if (m_going && !f.swinging) {
            const float forward = place > 0.9f ? 0.0f : low * math::lerp(0.75f, 0.95f, run) * smooth((part - 0.45f) / 0.55f) - strike * (1.0f - smooth(part / 0.22f));
            const float backward = place > 0.9f ? 0.35f : 0.35f * (1.0f - smooth(part / 0.45f)) - 0.10f * smooth((part - 0.75f) / 0.25f);
            heel = math::lerp(forward, backward, m_go.back);
        } else if (f.swinging && m_going) {
            const float forward = low * math::lerp(0.75f, 1.25f + 0.06f * g.sprint, run) * (1.0f - smooth((f.u - 0.14f) / 0.52f)) - strike * smooth((f.u - 0.55f) / 0.30f);
            heel = math::lerp(forward, 0.10f + 0.28f * smooth((f.u - 0.35f) / 0.55f), m_go.back);
        } else if (f.swinging) heel = s == m_brakeFoot && out0 > 0.05f ? -0.22f * smooth(2.0f * f.u) : 0.30f * std::sin(math::kPi * f.u);
        else if (s != m_front) heel = 0.8f * g.crouch * (1.0f - m_moving);
        f.now.heel = math::damp(f.now.heel, heel, 34.0f, dt);
    }

    m_offset += early, m_offset -= std::round(m_offset); // the count goes on from there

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
