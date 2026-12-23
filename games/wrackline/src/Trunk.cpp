#include "Trunk.h"
#include <algorithm>

namespace wl {

namespace {
float wrap(float a) { return a - math::kTau * std::round(a / math::kTau); }
float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}
float bump(float t, float a, float b, float c, float d) { return smooth((t - a) / (b - a)) * (1.0f - smooth((t - c) / (d - c))); }

// -1..1, the same for the same number.
float scatter(int n, int what) {
    uint32_t h = static_cast<uint32_t>(n) * 0x9e3779b1u ^ static_cast<uint32_t>(what) * 0x85ebca77u;
    h ^= h >> 15, h *= 0x2c1b3c6du, h ^= h >> 12, h *= 0x297a2d39u, h ^= h >> 15;
    return static_cast<float>(h & 0xffffffu) / 8388607.5f - 1.0f;
}
float glide(float at, int what) {
    const float whole = std::floor(at);
    const int n = static_cast<int>(whole);
    return math::lerp(scatter(n, what), scatter(n + 1, what), smooth(at - whole));
}
// Bends softly towards a limit.
float within(float v, float most) { return most * std::tanh(v / most); }
} // namespace

float Weight::to(float target, float quick, float damping, float dt) {
    const int steps = std::max(1, static_cast<int>(std::ceil(dt * std::max(120.0f, 2.5f * quick)))); // a stiff one swings up by itself in long steps
    const float h = dt / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        speed += (quick * quick * (target - at) - 2.0f * damping * quick * speed) * h;
        at += speed * h;
    }
    return at;
}

float Trunk::random(int what) {
    m_draw += 1.0f;
    return scatter(static_cast<int>(m_draw), 100 + what);
}
float Trunk::vary(int what) const { return glide(m_steps, what); }
float Trunk::wander(int what, float often) const { return glide(m_clock * often, 40 + what); }

const TrunkPose& Trunk::step(const TrunkInput& in, const MotionTuning& t, float dt) {
    if (in.fresh) {
        *this = Trunk{};
        m_phase = in.phase, m_yaw = in.yaw, m_lastShot = in.sinceShot;
    }
    m_clock += dt;
    float on = in.phase - m_phase;
    on -= std::round(on);
    m_phase = in.phase;
    m_steps += 2.0f * on;
    if (in.walk > 0.05f && !m_walking) m_walks += 1.0f, m_steps = 64.0f * m_walks + 2.0f * in.phase; // each way starts with steps of its own
    m_walking = in.walk > 0.05f;

    TrunkPose& o = m_out;
    o = {};
    const float pi = math::kPi, tau = math::kTau;
    const float steady = 1.0f - 0.45f * in.aim, upright = 1.0f - in.crouch;
    const float runs = math::saturate((0.50f - in.share) / 0.14f); // 0 a walk, 1 a run: both feet leave the floor

    // --- The steps ---
    // Each part has its own moment in the step, and the later it is the further up the spine it sits.
    const float each = 1.0f + 0.05f * vary(0), jog = in.effort * each, level = jog / (1.0f + 0.35f * in.sprint); // a sprint has quicker steps, not deeper ones
    const float cycle = tau * in.phase + 0.10f * vary(1); // the feet keep the time, the body is never quite on it
    const float late = math::radians(math::lerp(86.0f, 66.0f, runs));
    const float hipsYaw = cycle + 0.25f;
    o.pelvis.y = -in.forwards * jog * (0.175f * std::cos(hipsYaw) + 0.016f * std::cos(2.0f * hipsYaw + 0.8f));
    o.chest.y = -in.forwards * jog * (1.0f + 0.06f * vary(2)) * (0.215f * std::cos(hipsYaw - late) + 0.022f * std::cos(2.0f * hipsYaw - 1.9f));
    o.head.y = -in.forwards * jog * 0.045f * std::cos(hipsYaw - late - 0.7f);
    // Over the leg that stands: that side of the hips up, the shoulders the other way, the weight across.
    const float stands = cycle - pi * in.share;
    o.pelvis.z = -level * (0.092f * std::cos(stands) + 0.012f * std::cos(3.0f * stands + 0.6f));
    o.chest.z = jog * (1.0f + 0.06f * vary(3)) * 0.150f * std::cos(stands - 0.55f);
    o.head.z = jog * 0.030f * std::cos(stands - 1.0f);
    o.across = -level * 0.027f * std::cos(stands - 0.15f);
    o.give.x += level * 0.014f * std::cos(stands - 0.35f); // the back bends against it, the head stays nearer the middle
    // Down fast into the step, up out of it with a push; walking, up over the leg that stands.
    const float drops = 2.0f * (cycle - pi * (in.share + 0.5f)), walks = 2.0f * (cycle - 0.5f * pi);
    const float fall = std::cos(drops + 0.42f * (1.0f - std::cos(drops)));
    const float bounce = in.effort / (1.0f + 0.35f * in.sprint) * (1.0f + 0.07f * vary(4)) * t.bounce;
    o.height += in.walk * (-0.035f - 0.030f * std::min(std::hypot(in.ahead, in.across) / 4.4f, 1.5f)) * (1.0f - 0.5f * in.crouch);
    o.height += bounce * math::lerp(0.015f * std::cos(walks), 0.026f * fall, runs);
    o.give.y -= bounce * math::lerp(0.002f, 0.011f + 0.004f * in.sprint, runs) * std::cos(drops - 0.60f); // the spine takes part of it up, so the head stays quieter than the hips
    o.ahead += in.forwards * in.effort * runs * 0.010f * std::cos(drops - 2.2f);
    const float nods = std::cos(drops - pi - 0.75f); // folds a little after the foot takes the weight
    o.chest.x += jog * math::lerp(0.012f, 0.034f, runs) * nods;
    o.pelvis.x += jog * math::lerp(0.008f, 0.022f, runs) * std::cos(drops - 0.6f);
    o.head.x += -jog * 0.014f * std::cos(drops - pi - 1.5f); // the eyes stay on what they look at

    // --- Leaning into the way ---
    // The hips go first, the chest comes after them: in a start it is left behind, in a stop it carries on.
    const float feet = std::max(in.ground, 0.55f * in.air);
    const float fast = in.ahead > 0.0f ? 0.215f * std::pow(in.ahead / 4.4f, 1.2f) : 0.004f * in.ahead;
    const float lean = feet * (fast + 0.060f * in.sprint) * (1.0f - 0.45f * in.aim) * (1.0f - 0.22f * (1.0f - in.loose) * (1.0f - in.sprint));
    if (in.fresh) m_hipLean.put(lean), m_chestLean.put(lean);
    m_hipLean.to(lean, 15.0f, 0.90f, dt);
    m_chestLean.to(lean, 9.0f, 0.80f, dt);
    const float push = 0.017f * t.lean * feet;
    m_hipPush.to(push * (in.gain.x > 0.0f ? in.gain.x : 0.30f * in.gain.x), 15.0f, 0.75f, dt);
    m_chestPush.to(std::max(m_hipPush.at, 0.0f), 12.0f, 0.55f, dt);
    m_carry.speed -= 0.62f * t.lean * feet * in.gain.x * dt; // what its own weight does to it
    m_carry.to(0.0f, 14.0f, 0.55f, dt);
    m_headCarry.to(m_carry.at, 17.0f, 0.50f, dt);
    // Slowing down hard the feet get ahead and the back goes on over them, then it comes up again.
    m_brace.to(-0.0165f * t.lean * std::min(in.gain.x, 0.0f) * in.ground, 11.0f, 0.95f, dt);
    const float slope = 0.60f * in.slope * in.walk * in.forwards;
    const float hipForward = m_hipLean.at + m_hipPush.at + slope, chestForward = m_chestLean.at + m_chestPush.at + slope;
    const float brace = m_brace.at;
    o.pelvis.x += 0.55f * hipForward - 0.20f * m_carry.at;
    o.chest.x += 1.15f * chestForward + m_carry.at;
    o.head.x += 0.32f * m_chestLean.at + 0.25f * m_chestPush.at + 0.75f * m_headCarry.at;
    o.chest.x += 0.95f * brace, o.head.x += 0.22f * brace;
    o.ahead += 0.10f * hipForward + 0.06f * in.sprint * in.ground - 0.16f * m_chestPush.at;
    // Sideways the same: into a curve, and over to where you go.
    const float tip = 0.022f * in.across * in.walk + 0.020f * t.lean * feet * in.gain.y;
    m_hipSide.to(tip, 13.0f, 0.80f, dt);
    m_chestSide.to(tip, 9.0f, 0.68f, dt);
    m_headSide.to(m_chestSide.at, 15.0f, 0.70f, dt);
    o.pelvis.z -= 0.55f * m_hipSide.at;
    o.chest.z -= 1.05f * m_chestSide.at;
    o.head.z -= 0.40f * m_headSide.at;
    // A hard start, stop or turn is taken low.
    m_sit.to(-0.0024f * glm::length(in.gain) * feet - 0.012f * std::min(std::abs(in.turning) / 4.0f, 1.0f) * in.still, 10.0f, 0.70f, dt);
    o.height += m_sit.at * (1.0f - 0.7f * in.crouch);

    // Where it stands, it stands over its feet, wherever they are.
    const float halts = in.ground * smooth(1.35f - std::hypot(in.ahead, in.across) / 1.2f);
    m_overAcross.to(halts * within(in.feet.x, 0.24f), 14.0f, 0.90f, dt), m_overAhead.to(halts * (within(in.feet.y, 0.24f) + 0.022f), 14.0f, 0.90f, dt);
    o.across += m_overAcross.at, o.ahead += m_overAhead.at;

    // --- Breath ---
    m_tired = math::saturate(m_tired + (in.sprint > 0.5f ? dt / 7.0f : -m_tired * dt / 11.0f));
    m_breath += dt * math::lerp(16.0f, 36.0f, m_tired) / 60.0f;
    m_breath -= std::floor(m_breath);
    const float breath = (m_breath < 0.41f ? smooth(m_breath / 0.41f) : 1.0f - smooth((m_breath - 0.41f) / 0.52f)) - 0.5f;
    const float air = breath * (1.0f + 1.1f * m_tired) * math::lerp(0.45f, 1.0f, in.still) * (1.0f - 0.70f * in.aim) * std::max(in.ground, 0.3f);
    o.give.y += 0.012f * air;
    o.chest.x -= 0.030f * air;
    o.head.x += 0.010f * air;

    // --- Standing ---
    const float ease = in.still * in.loose * in.ground * upright * (1.0f - in.aim);
    m_rest.to(ease, ease > m_rest.at ? 4.5f : 10.0f, 1.0f, dt);
    const float rest = o.rest = math::saturate(m_rest.at);
    if (rest > 0.4f) {
        // The weight goes from one leg to the other now and then.
        if ((m_shiftIn -= dt) <= 0.0f) m_leg = -m_leg, m_shiftIn = 22.0f + 7.5f * random(0);
        if ((m_lookIn -= dt) <= 0.0f) {
            m_looking = !m_looking;
            m_lookIn = m_looking ? 1.7f + 0.8f * random(1) : 4.5f + 2.2f * random(2);
            m_lookYaw = m_looking ? 0.19f * random(3) : 0.0f, m_lookPitch = m_looking ? 0.05f * random(4) : 0.0f;
        }
        // The gun gets a better hold.
        if ((m_settleIn -= dt) <= 0.0f) m_settleIn = 7.5f + 3.5f * random(5), m_settleYaw = 0.05f * random(6), m_settlePitch = 0.035f * random(7);
    } else {
        m_shiftIn = std::max(m_shiftIn, 9.0f), m_lookIn = std::max(m_lookIn, 1.5f);
        m_looking = false;
        m_lookYaw = m_lookPitch = m_settleYaw = m_settlePitch = 0.0f;
        m_leg = in.side < 0.0f ? -1.0f : 1.0f; // the one further back takes it first
    }
    m_over.to(m_leg * rest, 3.6f, 0.85f, dt);
    m_chestOver.to(m_over.at, 5.0f, 0.75f, dt);
    const float over = m_over.at;
    const float quiet = in.still * in.ground * (1.0f - 0.8f * in.aim);
    o.across += 0.042f * over + quiet * 0.007f * wander(0, 0.45f);
    o.ahead += quiet * 0.007f * wander(1, 0.38f);
    o.pelvis.z += 0.080f * over;
    o.pelvis.y += 0.07f * over + quiet * 0.014f * wander(2, 0.33f);
    o.chest.z += -0.055f * m_chestOver.at + quiet * 0.012f * wander(3, 0.40f);
    o.chest.y += -0.06f * m_chestOver.at + quiet * 0.020f * wander(4, 0.36f);
    o.chest.x += 0.035f * rest + quiet * 0.012f * wander(5, 0.42f);
    o.head.z += 0.020f * m_chestOver.at;
    const float glance = in.loose * in.still;
    m_glance.to(m_lookYaw, 8.0f, 0.85f, dt), m_nod.to(m_lookPitch, 7.0f, 0.9f, dt), m_chestGlance.to(m_glance.at, 4.0f, 0.9f, dt);
    m_settle.to(m_settleYaw, 7.0f, 0.6f, dt), m_settleNod.to(m_settlePitch, 6.0f, 0.55f, dt);
    o.head.y += glance * (m_glance.at + 0.015f * wander(6, 0.7f));
    o.head.x += glance * (m_nod.at + 0.012f * wander(7, 0.6f));
    o.chest.y += glance * (0.30f * m_chestGlance.at + m_settle.at);
    o.chest.x += glance * m_settleNod.at;
    o.height += 0.008f * rest;
    // The gun is up: a little lower and over it.
    const float ready = in.ground * upright * (1.0f - in.loose) * (1.0f - in.sprint);
    o.height -= (0.006f * ready + 0.006f * in.aim * in.ground * upright);
    o.chest.x += 0.030f * ready + 0.075f * in.aim * in.ground;
    o.pelvis.x += 0.030f * ready + 0.130f * in.aim * in.ground;
    o.ahead -= 0.058f * in.aim * in.ground * upright; // the shoulder stays where the gun is, the hips go back under it

    // --- Crouched ---
    o.chest.x += 0.24f * in.crouch * in.ground;
    o.pelvis.x += 0.13f * in.crouch * in.ground;
    o.ahead -= 0.09f * in.crouch * in.ground;

    // --- Off the ground and down again ---
    // Bent over the knee that drives up as it leaves the floor, open at the top, folded again over the legs that reach for the ground.
    const float high = math::clamp(in.rise / 5.0f, -1.3f, 1.0f);
    const float fold = in.air * (high > 0.0f ? 1.00f * high * high - 0.24f : 0.95f * high * high - 0.24f);
    m_fold.to(fold, 17.0f, 0.75f, dt);
    m_headFold.to(m_fold.at, 13.0f, 0.65f, dt);
    o.chest.x += 1.1f * m_fold.at;
    o.pelvis.x += 0.75f * m_fold.at;
    o.head.x += 0.25f * m_headFold.at + 0.24f * in.air * math::saturate(-high); // looks where it will land
    // The hips turn with the leg that drives and later with the one that comes through, the shoulders against them.
    const float driven = in.air * in.knee * math::lerp(0.26f, -0.10f, smooth(1.25f * in.leap)), against = in.air * in.knee * math::lerp(-0.30f, 0.16f, smooth(1.25f * in.leap - 0.18f));
    m_leapHips.to(driven, 16.0f, 0.80f, dt), m_leapChest.to(against, 12.0f, 0.75f, dt);
    o.pelvis.y += m_leapHips.at, o.chest.y += m_leapChest.at;
    o.pelvis.z += 0.35f * m_leapHips.at, o.chest.z -= 0.25f * m_leapHips.at;
    // The hips take a landing first, then the back, then the head.
    m_land.to(-in.dip * in.ground, 21.0f, 0.60f, dt);
    m_chestLand.to(m_land.at, 15.0f, 0.60f, dt);
    m_headLand.to(m_chestLand.at, 14.0f, 0.55f, dt);
    o.height += 2.4f * in.dip * in.ground;
    o.pelvis.x += 1.6f * m_land.at;
    o.chest.x += 4.2f * m_chestLand.at;
    o.head.x += 2.8f * m_headLand.at;
    o.ahead -= 0.35f * m_land.at;

    // --- A shot ---
    // Into the shoulder, through the chest, and the head last.
    if (in.sinceShot < m_lastShot - 1e-4f && in.sinceShot < 0.05f + dt) { // not when another gun with an older shot comes up
        // In the order of WeaponId.
        static constexpr float kStrength[] = {0.90f, 2.3f, 0.6f, 0.95f, 0.45f, 1.0f, 2.0f, 1.8f, 0.80f, 1.6f, 2.7f, 0.5f};
        const float hit = kStrength[std::clamp(in.weapon, 0, 11)] * (1.0f + 0.25f * random(8)) * (1.0f - 0.25f * in.aim);
        m_shot.speed += hit;
    }
    m_lastShot = in.sinceShot;
    m_shot.to(0.0f, 24.0f, 0.55f, dt);
    m_headShot.to(m_shot.at, 26.0f, 0.45f, dt);
    o.chest.x -= 1.3f * m_shot.at;
    o.chest.y -= 1.5f * in.side * m_shot.at;
    o.give.z += 0.42f * m_shot.at;
    o.head.x -= 0.65f * m_headShot.at;
    o.head.z += 0.5f * in.side * m_headShot.at;
    o.pelvis.x -= 0.25f * m_shot.at;

    // --- The head in a turn ---
    // It follows the look a moment late; not when it looks down the gun.
    m_yaw = in.yaw;
    m_headYaw.at = in.yaw - wrap(in.yaw - m_headYaw.at);
    if (in.fresh) m_headYaw.put(in.yaw);
    m_headYaw.to(in.yaw, math::lerp(38.0f, 110.0f, std::max(in.aim, 0.5f * (1.0f - in.loose))), 0.90f, dt);
    o.head.y += wrap(m_headYaw.at - in.yaw);
    return o;
}

quat Dangling::step(const vec3& at, const quat& turn, const Nature& n, bool fresh, float dt) {
    m_pushed = vec3(0.0f);
    if (fresh || m_seen == 0) {
        m_swing = {};
        m_seen = 1;
    } else if (dt > 1e-5f) {
        const vec3 speed = (at - m_at) / dt;
        quat by = turn * glm::inverse(m_turn);
        if (by.w < 0.0f) by = -by;
        const vec3 spin = 2.0f * vec3(by.x, by.y, by.z) / dt;
        // Put somewhere else, or seen for the first time: no push.
        if (m_seen > 1 && glm::length(speed - m_speed) < 8.0f) {
            m_pushed = speed - m_speed;
            const vec3 gained = glm::inverse(turn) * m_pushed, turned = glm::inverse(turn) * (spin - m_spin);
            m_swing[0].speed += n.push.x * gained.y + n.push.z * gained.z - n.turn * turned.x;
            m_swing[1].speed -= n.turn * turned.y;
            m_swing[2].speed -= n.push.y * gained.x + n.turn * turned.z;
        }
        m_speed = speed, m_spin = spin;
        m_seen = 2;
    }
    m_at = at, m_turn = turn;
    vec3 a(0.0f);
    for (int i = 0; i < 3; ++i) a[i] = within(m_swing[static_cast<size_t>(i)].to(0.0f, n.quick, n.damping, dt), n.most);
    return glm::angleAxis(a.y, vec3(0, 1, 0)) * glm::angleAxis(a.x, vec3(1, 0, 0)) * glm::angleAxis(a.z, vec3(0, 0, 1));
}

ThighSlide thighSlide(float since, float quick, float up, float give) {
    ThighSlide r;
    const float settled = smooth(since / 0.50f), late = smooth(1.15f * (1.0f - quick));
    // Down hard and far back; then it sinks onto that hip and turns on it, and sits up little by little as the way runs out.
    r.hips = 0.262f - 0.016f * settled - 0.034f * give;
    r.behind = 0.05f - 0.03f * late;
    r.out = 0.05f;
    r.seat = 0.84f - 0.12f * settled - 0.16f * late;
    r.seatOver = 0.20f + 0.18f * settled + 0.06f * late;
    r.open = 0.06f + 0.20f * settled + 0.26f * late;
    r.back = 0.82f - 0.10f * settled - 0.26f * late - 0.26f * give;
    r.over = 0.10f + 0.16f * settled + 0.12f * late;
    r.leadHeel = -0.56f + 0.24f * late;
    const float toes = -r.leadHeel;
    r.lead = {0.08f + 0.06f * late, 0.092f * std::cos(toes) + 0.062f * std::sin(toes), 0.79f - 0.14f * late};
    r.folded = {-0.03f + 0.02f * late, 0.065f, 0.17f - 0.03f * late};
    r.leadKnee = {0.15f, 1.0f, 0.2f};
    r.foldedKnee = {1.0f, 0.05f, 0.75f};
    r.foldedHeel = 0.3f;
    r.lies = 1.0f;
    if (up <= 0.0f) return r;
    // Up again: the long leg comes flat, the back swings forward over it, and the folded foot gets its toes down and pushes.
    const float u = up, first = smooth(1.4f * u);
    r.hips = math::lerp(r.hips, 0.62f, u);
    r.behind = math::lerp(r.behind, -0.04f, first);
    r.out = math::lerp(r.out, 0.0f, u);
    r.seat = math::lerp(r.seat, -0.22f, first), r.seatOver = math::lerp(r.seatOver, 0.06f, first), r.open = math::lerp(r.open, 0.10f, u);
    r.back = math::lerp(r.back, -0.40f, first), r.over = math::lerp(r.over, 0.05f, first);
    r.lead = math::lerp(r.lead, vec3(0.09f, 0.09f, 0.30f), first), r.leadHeel = math::lerp(r.leadHeel, 0.0f, first);
    r.folded = math::lerp(r.folded, vec3(0.10f, 0.19f, -0.38f), u), r.foldedHeel = math::lerp(r.foldedHeel, 1.0f, u);
    r.foldedKnee = math::lerp(r.foldedKnee, vec3(0.35f, 0.1f, 1.0f), first);
    r.lies = 1.0f - smooth(1.8f * u);
    return r;
}

ShoulderRoll shoulderRoll(float q, bool backwards) {
    ShoulderRoll r;
    q = math::saturate(q);
    r.tuck = bump(q, 0.0f, 0.18f, 0.74f, 1.0f);
    // Gets going at once, goes round evenly, runs out on the foot.
    const float u = math::saturate(q / 0.97f), through = math::lerp(smooth(u), u, 0.60f * smooth(4.0f * u) * smooth(5.0f * (1.0f - u)));
    const float dive = backwards ? 0.0f : bump(q, 0.0f, 0.12f, 0.20f, 0.42f), rises = smooth((q - 0.57f) / 0.32f);
    r.over = math::kTau * through;
    r.tilt = 0.66f * bump(through, 0.10f, 0.36f, 0.70f, 0.97f);
    r.lead = backwards ? 0.0f : 0.50f * bump(through, 0.03f, 0.26f, 0.45f, 0.80f);
    r.curl = math::lerp(math::lerp(1.10f, 1.05f, dive), 0.45f, smooth((q - 0.58f) / 0.34f));
    r.hips = math::lerp(math::lerp(0.30f, 0.80f, dive), 0.66f, rises);
    r.bow = math::lerp(0.25f, -0.15f, dive);
    r.up = rises;
    r.touch = smooth(q / 0.10f) * (1.0f - smooth((q - 0.92f) / 0.08f));
    const auto pushes = [&](float out, float leg, float behind) { return vec3(out, -leg * std::cos(r.over - behind), leg * std::sin(r.over - behind)); };
    // The feet stay on the ground behind it in the dive, so the hips go over high; drawn in unevenly; at the end the right one takes the ground and the left stays folded.
    r.foot[0] = math::lerp(math::lerp(vec3(-0.12f, -0.36f, 0.10f), pushes(-0.10f, 0.86f, 0.70f), dive), vec3(-0.11f, -0.50f, -0.30f), rises);
    r.foot[1] = math::lerp(math::lerp(vec3(0.13f, -0.42f, 0.32f), pushes(0.10f, 0.76f, 0.90f), dive), vec3(0.11f, -0.68f, 0.24f), rises);
    return r;
}

} // namespace wl
