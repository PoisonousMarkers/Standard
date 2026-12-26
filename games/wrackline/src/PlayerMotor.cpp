#include "PlayerMotor.h"
#include "Steps.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kRadius = 0.3f;
constexpr float kGravity = 9.81f;
// A 25% faster takeoff and its square in gravity preserve the apex at 80% of the airtime.
constexpr float kPlayerGravityScale = 1.25f * 1.25f;
constexpr float kPlayerGravity = kGravity * kPlayerGravityScale;
constexpr float kSwimDepth = 1.2f;  // deeper than this you swim
constexpr float kFloatDepth = 1.3f; // how far the feet hang under the surface

vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
// From a to b while t goes 0..1, starting and ending at the given slopes.
float glide(float a, float b, float slopeA, float slopeB, float t) {
    const float u = t * t, w = u * t;
    return (2.0f * w - 3.0f * u + 1.0f) * a + (w - 2.0f * u + t) * slopeA + (3.0f * u - 2.0f * w) * b + (w - u) * slopeB;
}

CharacterSettings bodySettings(const MovementTuning& t, Entity e) {
    CharacterSettings s;
    s.radius = kRadius;
    s.height = t.standHeight;
    s.acceleration = t.acceleration;
    s.airControl = t.airControl;
    s.jumpSpeed = t.jumpSpeed;
    s.gravityScale = kPlayerGravityScale;
    s.layer = kLayerPlayer;
    s.collidesWith = kLayerWorld | kLayerRobotHull;
    s.entity = e;
    return s;
}
} // namespace

const char* moveStateName(MoveState s) {
    switch (s) {
    case MoveState::Ground: return "On foot";
    case MoveState::Air: return "In the air";
    case MoveState::Slide: return "Sliding";
    case MoveState::Climb: return "Climbing";
    case MoveState::Roll: return "Rolling";
    case MoveState::Swim: return "Swimming";
    case MoveState::Hang: return "On a line";
    }
    return "";
}

PlayerMotor::PlayerMotor(PhysicsWorld& physics, const vec3& feet, Entity entity, const MovementTuning& tuning)
    : m_physics(&physics), m_t(&tuning), m_entity(entity), m_body(physics, feet, bodySettings(tuning, entity)) {
    teleport(feet);
}

void PlayerMotor::teleport(const vec3& feet) {
    m_body.setFeet(feet);
    m_body.setVelocity(vec3(0.0f));
    m_velocity = m_prevVelocity = vec3(0.0f);
    m_state = MoveState::Air;
    m_peakY = m_supportY = feet.y;
    m_stamina = m_t->staminaMax;
    m_exhausted = m_sprinting = m_wantCrouch = false;
    m_jumpBuffer = m_crouchBuffer = m_rollBuffer = 0.0f;
    m_airTime = m_sinceGround = 0.0f;
    m_accel = m_drag = vec3(0.0f);
    m_turn = 0.0f;
    stand();
}

void PlayerMotor::hangAt(const vec3& feet, bool tucked) {
    if (m_state != MoveState::Hang) {
        m_state = MoveState::Hang;
        m_sprinting = m_wantCrouch = false;
        m_jumpBuffer = m_crouchBuffer = m_rollBuffer = 0.0f;
    }
    m_hang = feet;
    if (tucked) crouch();
    else if (m_crouched) stand();
}

void PlayerMotor::letGo() {
    if (m_state != MoveState::Hang) return;
    m_state = MoveState::Air;
    m_peakY = m_supportY = m_body.feet().y;
    m_airTime = 0.0f;
    m_sinceGround = 1.0f; // no jump from the line
    m_body.setVelocity(m_velocity);
}

bool PlayerMotor::climbOff(const vec3& top, bool crouched) {
    const float height = top.y - m_body.feet().y;
    if (m_state != MoveState::Hang || height > m_t->mantleMax) return false;
    MotorEvents ev;
    startClimb({true, top, std::max(height, 0.0f), crouched}, ev);
    // From a line you may get off further in, and hang close to the wall already: not into it, or the view goes in too.
    if (const RayHit wall = m_physics->sphereCast(m_climbFrom + vec3(0.0f, 0.9f, 0.0f), 0.1f, m_climbDir, m_climbNear + 0.2f, kLayerWorld)) m_climbNear = std::min(m_climbNear, std::max(wall.distance - 0.12f, 0.0f));
    return true;
}

float PlayerMotor::loadFactor() const {
    const float kg = carried();
    return kg <= 15.0f ? 1.0f : math::lerp(1.0f, 0.88f, math::saturate((kg - 15.0f) / 15.0f));
}

void PlayerMotor::applyTuning(float gravityScale) {
    CharacterSettings s = bodySettings(*m_t, m_entity);
    s.gravityScale *= gravityScale;
    m_body.setMovement(s);
}

void PlayerMotor::spend(float cost) {
    if (cost <= 0.0f) return;
    m_stamina = std::max(m_stamina - cost, 0.0f);
    m_sinceStamina = 0.0f;
    if (m_stamina <= 0.0f) m_exhausted = true;
}

void PlayerMotor::stand() {
    if (m_body.setHeight(m_t->standHeight)) m_crouched = false;
}

void PlayerMotor::crouch() {
    m_body.setHeight(m_t->crouchHeight);
    m_crouched = true;
}

bool PlayerMotor::roomAt(const vec3& feet, float height) const {
    // A box a little slimmer than the body, lifted off the surface it stands on.
    const float lift = 0.08f, r = kRadius * 0.75f;
    const vec3 half(r, 0.5f * (height - lift) - 0.02f, r);
    return m_physics->overlapBox(feet + vec3(0.0f, lift + half.y, 0.0f), half, quat(1, 0, 0, 0), kLayerWorld, false).empty();
}

PlayerMotor::Ledge PlayerMotor::findLedge(const vec3& dir) const {
    Ledge best;
    const vec3 feet = m_body.feet();
    const bool air = m_state == MoveState::Air || m_state == MoveState::Swim;
    const float low = air ? 0.12f : m_t->mantleMin - 0.04f; // in the air a ledge can be at any height
    const float high = m_t->mantleMax + 0.03f;
    // Something has to be in the way: probe forward at a few heights.
    float wall = 1.0e9f;
    vec3 wallNormal(0.0f);
    for (float h = low + 0.02f; h <= high; h += 0.18f) {
        const RayHit hit = m_physics->raycast(Ray{feet + vec3(0.0f, h, 0.0f), dir}, kRadius + 0.42f, kLayerWorld);
        if (hit && hit.distance > 0.0f && hit.distance < wall && std::abs(hit.normal.y) < 0.35f) {
            wall = hit.distance;
            wallNormal = hit.normal;
        }
    }
    if (wall > 1.0e8f || glm::dot(dir, -wallNormal) < 0.55f) return best; // nothing, or only brushing past it
    // Look down onto the top, a little way in from the face. A ray that starts inside the wall
    // reports distance 0, so walls that are too tall fall out here.
    for (const float in : {0.06f, 0.25f}) {
        const vec3 over = feet + dir * (wall + in) + vec3(0.0f, high + 0.02f, 0.0f);
        const RayHit top = m_physics->raycast(Ray{over, vec3(0.0f, -1.0f, 0.0f)}, high - low + 0.04f, kLayerWorld);
        if (!top || top.distance <= 0.0f || top.normal.y < 0.7f) continue;
        const float height = top.point.y - feet.y;
        // A jump doesn't make a wall climbable: measured from the ground you left, too.
        if (height < low || height > high || top.point.y - m_supportY > high) continue;
        const vec3 stand(feet.x + dir.x * (wall + kRadius * 0.9f), top.point.y + 0.02f, feet.z + dir.z * (wall + kRadius * 0.9f));
        const bool standing = roomAt(stand, m_t->standHeight);
        if (!standing && !roomAt(stand, m_t->crouchHeight)) continue;
        // Nothing over the head on the way up.
        const float bodyTop = m_crouched || !standing ? m_t->crouchHeight : m_t->standHeight;
        const vec3 head = feet + vec3(0.0f, bodyTop - 0.25f, 0.0f);
        if (m_physics->sphereCast(head, kRadius * 0.7f, vec3(0.0f, 1.0f, 0.0f), std::max(height, 0.01f), kLayerWorld)) continue;
        best = {true, stand, height, !standing};
        return best;
    }
    return best;
}

void PlayerMotor::startClimb(const Ledge& ledge, MotorEvents& ev) {
    m_state = MoveState::Climb;
    m_climbHigh = ledge.height > m_t->mantleLowMax + 0.02f;
    m_climbDuration = std::max(m_climbHigh ? m_t->mantleHighTime : m_t->mantleLowTime, 0.05f);
    m_climbTime = 0.0f;
    m_climbFrom = m_body.feet();
    m_climbTo = ledge.top;
    m_climbDir = glm::normalize(flat(ledge.top - m_climbFrom) + vec3(0.0f, 0.0f, 1.0e-5f));
    m_climbEdge = m_climbTo - m_climbDir * (kRadius * 0.9f) - vec3(0.0f, 0.02f, 0.0f); // as findLedge set the feet behind it
    m_climbSpeed = std::max(glm::dot(m_velocity, m_climbDir), 0.0f);
    const float way = glm::length(flat(m_climbTo - m_climbFrom));
    m_climbNear = std::min(std::max(way - 0.75f * kRadius, 0.0f), 0.45f * way);
    m_climbExitSpeed = m_climbHigh ? 1.5f : horizontalSpeed() * m_t->mantleKeepSpeed; // a high one ends in a step forward
    m_climbCrouch = ledge.crouchOnly;
    m_sprinting = false;
    m_jumpBuffer = 0.0f;
    crouch(); // tuck the legs: a shorter body on the way over
    if (m_climbHigh) spend(m_t->mantleHighCost);
    ev.climbStarted = true;
    ev.noise = std::max(ev.noise, m_climbHigh ? m_t->noiseMantleHigh : m_t->noiseMantleLow);
}

void PlayerMotor::stepClimb(float dt, MotorEvents& ev) {
    (void)ev;
    m_climbTime += dt;
    const float t = math::saturate(m_climbTime / m_climbDuration);
    // The run carries on into the wall while the hands take over, then up, and out at speed.
    const float way = glm::length(flat(m_climbTo - m_climbFrom)), T = m_climbDuration;
    const float near = m_climbNear, at = 0.45f, crawl = 0.5f * way / T;
    const float over = t < at ? glide(0.0f, near, std::min(m_climbSpeed * T * at, 3.0f * near), crawl * T * at, t / at)
                              : glide(near, way, crawl * T * (1.0f - at), std::min(m_climbExitSpeed * T * (1.0f - at), 3.0f * (way - near)), (t - at) / (1.0f - at));
    const float up = glide(m_climbFrom.y, m_climbTo.y, 1.2f * (m_climbTo.y - m_climbFrom.y), 0.0f, math::saturate(t / 0.72f));
    vec3 p = m_climbFrom + m_climbDir * over;
    p.y = up;
    m_velocity = (p - m_body.feet()) / dt;
    m_body.moveFeet(p);
    if (t < 1.0f) return;
    m_velocity = m_climbDir * m_climbExitSpeed;
    m_body.setVelocity(m_velocity);
    m_state = MoveState::Ground;
    m_supportY = m_peakY = p.y;
    m_sinceGround = m_airTime = 0.0f;
    m_wantCrouch = m_climbCrouch;
}

vec3 PlayerMotor::steer(const vec3& target, float dt) {
    vec3 v = flat(m_body.velocity());
    const float speed = glm::length(v), want = glm::length(target);
    vec3 aim = target;
    float turn = 0.0f;
    if (speed > 0.5f && want > 0.5f) {
        // A turn swings the way you go round and keeps the speed. Turning right back is a stop and a start.
        const float angle = std::atan2(v.z * target.x - v.x * target.z, glm::dot(v, target)); // about +Y
        const float share = math::saturate((2.6f - std::abs(angle)) / 0.6f);
        turn = angle * m_t->turning * share;
        aim = math::lerp(target, v * (want / speed), share);
    }
    m_turn = math::damp(m_turn, turn, 4.0f * m_t->turning, dt);
    const quat swing = glm::angleAxis(m_turn * dt, math::kUp);
    v = swing * v;
    m_accel = swing * m_accel;
    aim = swing * aim;
    // The push itself builds up and lets go over a few steps, so no start or stop has a hard edge.
    const float sharp = m_sprinting && want > speed && speed > 0.95f * m_t->jogSpeed ? m_t->sprintBuild : 0.75f * m_t->acceleration;
    m_accel = math::damp(m_accel, (aim - v) * sharp, 4.0f * sharp, dt);
    return v + m_accel * dt;
}

void PlayerMotor::jump(MotorEvents& ev) {
    // Half a step of gravity on top, so the height is the design's v*v / 2g at 60 steps a second.
    vec3 v = m_velocity;
    v.y = m_t->jumpSpeed + 0.5f * kPlayerGravity / 60.0f;
    m_body.setVelocity(v);
    m_velocity = v;
    m_state = MoveState::Air;
    m_peakY = m_body.feet().y;
    m_airTime = 0.0f;
    m_sinceGround = 1.0f; // no second jump out of the late-jump window
    m_jumpBuffer = 0.0f;
    spend(m_t->jumpCost);
    ev.jumped = true;
    ev.noise = std::max(ev.noise, m_t->noiseJump);
}

void PlayerMotor::land(MotorEvents& ev) {
    // The controller reports the ground a little before the feet reach it: measure to the ground.
    float groundY = m_body.feet().y;
    if (const RayHit g = m_physics->raycast(Ray{m_body.feet() + vec3(0.0f, 0.3f, 0.0f), vec3(0, -1, 0)}, 0.8f, kLayerWorld))
        groundY = std::min(groundY, g.point.y);
    const float fell = m_peakY - groundY;
    ev.landed = m_airTime > 0.12f;
    // Keep hearing range and camera kick calibrated to drop height across jump tuning.
    ev.landSpeed = std::sqrt(std::max(2.0f * kGravity * fell, 0.0f));
    if (fell > m_t->fallSafe) {
        ev.fallDamage = (fell - m_t->fallSafe) * m_t->fallDamage;
        if (m_waterDepth >= 1.5f) ev.fallDamage *= 0.5f;
    }
    if (ev.landed) ev.noise = std::max(ev.noise, soles() * m_t->noiseJump * math::clamp(ev.landSpeed / 5.0f, 0.4f, 2.0f));
}

void PlayerMotor::stepSlide(const PlayerInput& in, const vec3& wish, float dt, MotorEvents& ev) {
    (void)in;
    const vec3 n = m_body.groundNormal();
    // Slope along the slide: positive is downhill.
    const float downhill = n.y > 0.2f ? math::degrees(std::atan2(glm::dot(flat(n), m_slideDir), n.y)) : 0.0f;
    float slowing = (m_t->slideSpeed - m_t->slideEndSpeed) / std::max(m_t->slideTime, 0.05f);
    if (downhill >= m_t->slideKeepSlope) slowing = -kGravity * std::sin(math::radians(downhill)) * 0.35f; // picks up again
    else if (downhill < -2.0f) slowing *= 1.0f - downhill / 8.0f;
    m_slideSpeed = std::min(m_slideSpeed - slowing * dt, std::max(m_t->slideSpeed * 1.15f, m_t->slideSpeed));
    // Steering turns the slide, it doesn't push it.
    if (glm::length(wish) > 0.2f) {
        const vec3 w = glm::normalize(wish);
        const float angle = std::atan2(m_slideDir.z * w.x - m_slideDir.x * w.z, glm::dot(m_slideDir, w));
        const float turn = math::clamp(angle, -math::radians(m_t->slideSteer) * dt, math::radians(m_t->slideSteer) * dt);
        m_slideDir = glm::normalize(glm::angleAxis(turn, math::kUp) * m_slideDir);
    }
    // A push off the back foot, not a jolt.
    m_slideTime += dt;
    const float before = math::lerp(m_slideFrom, m_slideSpeed, 1.0f - std::exp(-34.0f * m_slideTime));
    const vec3 v = m_slideDir * before;
    m_body.setVelocity(vec3(v.x, m_body.velocity().y, v.z));
    m_body.fixedUpdate(v, false, dt);
    const vec3 moved = (m_body.feet() - m_body.interpolatedFeet(0.0f)) / dt;
    m_velocity = moved;
    if (glm::length(flat(moved)) < before * 0.5f) m_slideSpeed = 0.0f; // ran into something
    m_unsupported = m_body.onGround() ? 0.0f : m_unsupported + dt;
    ev.noise = std::max(ev.noise, soles() * m_t->noiseSlide);
    if (m_unsupported > 0.1f) {
        m_state = MoveState::Air;
        m_peakY = m_body.feet().y;
        m_airTime = 0.0f;
        m_sinceGround = 0.0f;
        m_body.setVelocity(vec3(v.x, m_body.velocity().y, v.z));
    } else if (m_slideSpeed <= m_t->slideEndSpeed) {
        m_state = MoveState::Ground;
    }
}

// A rising tide can pin the swimmer above a doorway. Only look below after pushing
// against it, and leave reachable ledges for the normal climb.
void PlayerMotor::swimUnder(const vec3& dir) {
    const vec3 feet = m_body.feet();
    const float half = 0.5f * m_body.settings().height;
    // In open water a high quay is no reason to dive.
    if (!m_physics->raycast(Ray{feet + math::kUp * half, math::kUp}, 30.0f, kLayerWorld)) return;
    const float reach = 2.0f * kRadius;
    const auto blocked = [&](float y) {
        return m_physics->capsuleCast({feet.x, y + half, feet.z}, kRadius, half - kRadius, quat(1, 0, 0, 0), dir, reach, kLayerWorld);
    };
    if (!blocked(feet.y) || findLedge(dir).found) return;
    const RayHit floor = m_physics->raycast(Ray{feet + math::kUp * kRadius, -math::kUp}, 30.0f, kLayerWorld);
    if (!floor) return;
    for (float y = feet.y - kRadius * 0.5f; y > floor.point.y; y -= kRadius * 0.5f) {
        if (blocked(y)) continue;
        m_swimUnder = feet + dir * reach;
        m_swimUnder.y = std::max(y - 0.1f, floor.point.y + 0.03f);
        m_diving = true;
        return;
    }
}

void PlayerMotor::stepSwim(const PlayerInput& in, const vec3& wish, const Footing& footing, float dt, MotorEvents& ev) {
    applyTuning(0.0f);
    const float over = std::max(carried() - 15.0f, 0.0f);
    const float speed = std::max(m_t->swimSpeed - 0.2f * over / 10.0f, 0.4f);
    const vec3 target = wish * speed;
    // Hang at the surface, higher where the floor comes up so the feet find it.
    const vec3 feet = m_body.feet();
    float depth = kFloatDepth;
    const bool moving = glm::length(wish) > 0.1f;
    const bool up = in.jumpHeld || in.jumpPressed;
    const vec3 dir = moving ? glm::normalize(wish) : vec3(0.0f);
    for (const vec3& p : {feet, feet + dir * 0.45f}) {
        const vec3 from(p.x, footing.waterSurface + 0.1f, p.z);
        if (const RayHit floor = m_physics->raycast(Ray{from, vec3(0, -1, 0)}, 2.0f, kLayerWorld)) {
            // A ray starting inside a wall sees no floor. Only lift for a climb there.
            if (floor.distance > 0.0f || up) depth = std::min(depth, std::max(floor.distance - 0.1f - 0.03f, 0.2f));
        }
    }
    if (up || glm::dot(m_swimUnder - feet, dir) <= 0.0f) m_diving = false;
    if (m_diving) depth = std::max(depth, footing.waterSurface - m_swimUnder.y);
    const float rise = math::clamp((footing.waterSurface - depth - feet.y) * 5.0f, -2.0f, 2.0f);
    vec3 v = m_body.velocity();
    v.y = math::damp(v.y, rise, 8.0f, dt);
    const vec3 h = math::damp(flat(v), target, 4.0f, dt);
    m_body.setVelocity({h.x, v.y, h.z});
    m_body.fixedUpdate(h, false, dt);
    m_velocity = m_body.velocity();
    const float advance = glm::dot(m_body.feet() - feet, dir);
    if (moving && !up && !m_diving && advance < 0.1f * glm::length(target) * dt) {
        m_swimBlocked += dt;
        if (m_swimBlocked >= 0.4f) { // PLACEHOLDER: delay before trying to pass under a lintel
            swimUnder(dir);
            m_swimBlocked = 0.0f;
        }
    } else m_swimBlocked = 0.0f;
    if (moving) ev.noise = std::max(ev.noise, m_t->noiseSwim);
    m_strideDistance += horizontalSpeed() * dt;
    if (m_strideDistance > 1.4f) {
        m_strideDistance = 0.0f;
        ev.stroke = true;
    }
    m_peakY = m_supportY = std::max(m_body.feet().y, footing.waterSurface - 0.6f); // climb out measured from the surface
}

float PlayerMotor::soles() const { return m_quiet && m_waterDepth <= 0.3f ? m_t->quietBoots : 1.0f; } // no boot makes water quieter

float PlayerMotor::walkNoise(float aimBlend) const {
    if (m_silt) return m_t->noiseSilt;
    if (m_waterDepth > 0.3f) return m_t->noiseWade;
    float n = m_sprinting ? m_t->noiseSprint : m_crouched ? m_t->noiseCrouch : aimBlend > 0.5f ? m_t->noiseAim : m_t->noiseJog;
    n *= soles();
    if (m_waterDepth > 0.02f) n += m_t->noiseSplash;
    return n;
}

MotorEvents PlayerMotor::step(const PlayerInput& in, const Footing& footing, float aimBlend, bool firing, float dt) {
    MotorEvents ev;
    applyTuning();
    if (m_state != MoveState::Ground) {
        m_accel = vec3(0.0f);
        m_turn = 0.0f;
    }
    const vec3 feetBefore = m_body.feet();
    m_silt = footing.silt;
    m_waterDepth = std::max(footing.waterSurface - feetBefore.y, 0.0f);
    m_prevCrouchBlend = m_crouchBlend;
    m_prevVelocity = m_velocity;

    // Remembered presses.
    auto remember = [&](float& timer, bool pressed) { timer = pressed ? m_t->bufferTime + dt * 0.5f : std::max(timer - dt, 0.0f); };
    remember(m_jumpBuffer, in.jumpPressed);
    remember(m_crouchBuffer, in.crouchPressed);
    remember(m_rollBuffer, in.rollPressed);

    const float wishLength = std::min(glm::length(in.move), 1.0f);
    const vec2 move = wishLength > 1.0e-3f ? glm::normalize(in.move) * wishLength : vec2(0.0f);
    const vec3 wish = yawRight(in.yaw) * move.x + yawForward(in.yaw) * move.y;
    const vec3 wishDir = wishLength > 1.0e-3f ? glm::normalize(wish) : vec3(0.0f);

    const bool heavy = carried() > 30.0f, tooHeavy = carried() > 45.0f;
    const bool shallow = m_waterDepth <= 0.3f;

    const bool climbing = m_state == MoveState::Climb; // its last step is a whole step too
    if (climbing) {
        stepClimb(dt, ev);
    } else if (m_state == MoveState::Hang) {
        m_jumpBuffer = m_crouchBuffer = m_rollBuffer = 0.0f; // nothing of it waits until you are off the line
        m_velocity = (m_hang - m_body.feet()) / dt;
        m_body.moveFeet(m_hang);
        m_peakY = m_supportY = m_hang.y;
    } else if (m_state == MoveState::Swim) {
        if (m_waterDepth < kSwimDepth - 0.05f && m_body.onGround()) {
            m_state = MoveState::Ground;
        } else {
            if ((in.jumpHeld || in.jumpPressed) && wishLength > 0.3f)
                if (const Ledge ledge = findLedge(wishDir); ledge.found) startClimb(ledge, ev);
            if (m_state == MoveState::Swim) stepSwim(in, wish, footing, dt, ev);
        }
    }

    const bool walking = !climbing && (m_state == MoveState::Ground || m_state == MoveState::Air || m_state == MoveState::Slide ||
                                       m_state == MoveState::Roll);
    if (walking && m_waterDepth > kSwimDepth + 0.02f) {
        if (m_state == MoveState::Air) land(ev);
        m_state = MoveState::Swim;
        m_swimBlocked = 0.0f;
        m_diving = false;
        m_sprinting = false;
        m_wantCrouch = false;
        stand();
        ev.landed = ev.landed || feetBefore.y < m_supportY - 0.3f;
        stepSwim(in, wish, footing, dt, ev);
    } else if (walking) {
        // --- Sprint ---
        const float facing = wishLength > 0.1f ? glm::degrees(std::acos(math::clamp(move.y / std::max(glm::length(move), 1e-4f), -1.0f, 1.0f))) : 180.0f;
        const bool maySprint = in.sprint && facing <= m_t->sprintCone && wishLength > 0.5f && !firing && aimBlend <= 0.0f && !in.aim &&
                               !m_exhausted && !tooHeavy && shallow && !m_silt && !in.walkOnly && m_state != MoveState::Roll;
        if (m_state == MoveState::Ground) {
            if (maySprint && m_wantCrouch && !in.crouchPressed && m_crouchBuffer <= 0.0f) m_wantCrouch = false; // sprinting gets you up
            m_sprinting = maySprint && (!m_crouched || roomAt(feetBefore, m_t->standHeight));
        } else if (m_state == MoveState::Air) {
            m_sprinting = m_sprinting && maySprint;
        } else {
            m_sprinting = false;
        }

        // --- Crouch, or slide out of a sprint ---
        if (in.holdToCrouch && !in.crouchHeld && m_crouchBuffer <= 0.0f && m_state != MoveState::Slide) m_wantCrouch = false;
        if (m_crouchBuffer > 0.0f && m_state != MoveState::Air && m_state != MoveState::Roll) { // remembered to the end of a roll
            const bool fast = m_sprinting || (horizontalSpeed() > m_t->jogSpeed + 0.8f && m_state == MoveState::Ground);
            if (m_state == MoveState::Slide) {
                m_state = MoveState::Ground; // a second press stands up
                m_wantCrouch = false;
            } else if (fast && m_state == MoveState::Ground && !heavy && shallow && !m_silt && !m_exhausted && wishLength > 0.1f) {
                m_state = MoveState::Slide;
                m_slideDir = glm::normalize(flat(m_velocity) + wishDir * 0.01f);
                m_slideSpeed = std::max(m_t->slideSpeed, horizontalSpeed());
                m_slideFrom = horizontalSpeed();
                m_slideTime = 0.0f;
                m_unsupported = 0.0f;
                m_wantCrouch = true;
                m_sprinting = false;
                spend(m_t->slideCost);
                ev.slideStarted = true;
            } else if (m_state == MoveState::Ground) {
                m_wantCrouch = in.holdToCrouch || !m_wantCrouch;
            }
            m_crouchBuffer = 0.0f;
        }

        // --- Roll ---
        const float freeOfWater = 0.7f;
        if (m_rollBuffer > 0.0f && (m_state == MoveState::Ground || m_state == MoveState::Slide) && !m_exhausted &&
            m_waterDepth <= freeOfWater && !tooHeavy) {
            m_state = MoveState::Roll;
            m_rollDir = wishLength > 0.1f ? wishDir : -yawForward(in.yaw);
            m_rollTime = 0.0f;
            // It takes up the speed you had and hands back the one you will want.
            const vec3 now = flat(m_velocity);
            m_rollIn = math::clamp(glm::dot(now, m_rollDir), 0.0f, m_t->slideSpeed);
            m_rollAcross = now - m_rollDir * glm::dot(now, m_rollDir);
            m_rollOut = wishLength > 0.1f ? (in.sprint && facing <= m_t->sprintCone ? m_t->sprintSpeed : m_t->jogSpeed) : 0.4f * m_t->jogSpeed;
            m_rollBuffer = 0.0f;
            m_sprinting = false;
            m_wantCrouch = false;
            spend(m_t->rollCost);
            ev.rolled = true;
            ev.noise = std::max(ev.noise, m_t->noiseRoll);
        }

        // --- Climb and jump ---
        const bool wantsUp = m_jumpBuffer > 0.0f || (m_state == MoveState::Air && in.jumpHeld);
        if (wantsUp && wishLength > 0.3f && m_state != MoveState::Roll) {
            if (const Ledge ledge = findLedge(wishDir); ledge.found && !(m_exhausted && !m_t->freeClimb && ledge.height > m_t->mantleLowMax)) startClimb(ledge, ev);
        }
        if (m_state != MoveState::Climb && m_jumpBuffer > 0.0f && !tooHeavy) {
            const bool onFeet = m_state == MoveState::Ground || m_state == MoveState::Slide;
            const bool late = m_state == MoveState::Air && m_sinceGround <= m_t->coyoteTime + dt * 0.5f;
            if ((onFeet || late) && (!m_crouched || roomAt(feetBefore, m_t->standHeight))) {
                m_wantCrouch = false;
                jump(ev);
            }
        }

        // --- Move ---
        if (m_state == MoveState::Climb) {
            stepClimb(dt, ev);
        } else if (m_state == MoveState::Slide) {
            crouch();
            stepSlide(in, wish, dt, ev);
            if (m_state == MoveState::Ground) m_wantCrouch = !in.sprint; // still holding sprint: up and running
        } else {
            if (m_state == MoveState::Roll) {
                crouch(); // tucked in: fits wherever a crouch does
                const float duration = std::max(m_t->rollTime, 0.05f), most = 2.5f * m_t->rollDistance;
                const auto at = [&](float t) {
                    return glide(0.0f, m_t->rollDistance, std::min(m_rollIn * duration, most), std::min(m_rollOut * duration, most), t);
                };
                const float t0 = math::saturate(m_rollTime / duration), t1 = math::saturate((m_rollTime + dt) / duration);
                const vec3 v = m_rollDir * ((at(t1) - at(t0)) / dt) + m_rollAcross;
                m_rollAcross = math::damp(m_rollAcross, vec3(0.0f), 14.0f, dt);
                m_rollTime += dt;
                m_body.setVelocity(vec3(v.x, m_body.velocity().y, v.z));
                m_body.fixedUpdate(v, false, dt);
                if (m_rollTime >= duration - 1.0e-4f) {
                    m_state = MoveState::Ground;
                    m_wantCrouch = in.holdToCrouch && in.crouchHeld;
                }
            } else {
                if (m_wantCrouch) crouch();
                else if (m_crouched) stand();
                // Wanted speed: backwards is slower, blended in as you turn away.
                float speed = m_t->jogSpeed;
                if (m_sprinting) speed = heavy ? std::min(m_t->sprintSpeed, 5.4f) : m_t->sprintSpeed;
                else if (m_crouched) speed = m_t->crouchSpeed;
                else {
                    if (move.y < 0.0f) speed = math::lerp(m_t->jogSpeed, m_t->backSpeed, -move.y / std::max(wishLength, 1e-4f));
                    speed = math::lerp(speed, std::min(speed, m_t->aimSpeed), in.walkOnly ? 1.0f : aimBlend);
                }
                speed *= loadFactor();
                if (m_silt) speed *= m_t->siltSpeed;
                else if (m_waterDepth > 0.7f) speed *= m_t->deepWadeSpeed;
                else if (m_waterDepth > 0.3f) speed *= m_t->wadeSpeed;
                vec3 target = wish * speed;
                if (m_state == MoveState::Air) {
                    // Speed carries through the air: steering bends it, letting go keeps it.
                    const vec3 now = flat(m_body.velocity());
                    if (wishLength < 0.1f) target = now;
                    else target = wishDir * std::max(speed * wishLength, glm::dot(now, wishDir));
                }
                if (m_state == MoveState::Ground) {
                    target = steer(target + flat(m_drag), dt);
                    m_body.setVelocity(vec3(target.x, m_body.velocity().y, target.z));
                }
                m_body.fixedUpdate(target, false, dt);
            }
            m_velocity = m_body.velocity();
            if (m_body.onGround() && !ev.jumped) {
                if (m_state == MoveState::Air) {
                    m_state = MoveState::Ground;
                    land(ev);
                    m_peakY = m_body.feet().y;
                }
                m_velocity.y = 0.0f;
                m_supportY = m_body.feet().y;
                // Rolling over an edge counts from the top of it: the peak lags behind on the way down.
                m_peakHold = m_supportY >= m_peakY ? 0.12f : m_peakHold - dt;
                m_peakY = std::max(m_supportY, m_peakHold > 0.0f ? m_peakY : m_peakY - 3.0f * dt);
                m_sinceGround = m_airTime = 0.0f;
            } else if (m_state == MoveState::Ground) {
                m_state = MoveState::Air;
                m_airTime = 0.0f;
            }
        }
        if (m_state == MoveState::Air) {
            m_peakY = std::max(m_peakY, m_body.feet().y);
            m_airTime += dt;
            m_sinceGround += dt;
        }
    }

    m_drag = vec3(0.0f);

    // Pushing against a wall is not walking: no steps, no noise, no sprint.
    if (m_state == MoveState::Ground) {
        const float travelled = glm::length(flat(m_body.feet() - feetBefore)) / dt, speed = horizontalSpeed();
        if (speed > 0.1f && travelled < 0.6f * speed) m_velocity *= travelled / speed;
        m_sprinting = m_sprinting && horizontalSpeed() > 0.5f * m_t->jogSpeed;
    }

    if (m_sprinting && m_state == MoveState::Ground) spend(m_t->sprintCost * dt);
    m_sinceSprint = m_sprinting || m_state == MoveState::Roll ? 0.0f : m_sinceSprint + dt; // after either the gun has to come up again

    // Stamina.
    m_stamina = std::min(m_stamina, m_t->staminaMax);
    m_sinceStamina += dt;
    if (m_sinceStamina > m_t->staminaDelay) m_stamina = std::min(m_stamina + m_t->staminaRefill * dt, m_t->staminaMax);
    if (m_exhausted && m_stamina >= std::min(m_t->staminaUnblock, m_t->staminaMax)) m_exhausted = false;

    // Visual height of the body.
    const float to = m_crouched && m_state != MoveState::Climb ? 1.0f : m_crouched ? 0.6f : 0.0f;
    const float rate = dt / std::max(m_t->crouchTime, 0.01f);
    m_crouchBlend = m_crouchBlend < to ? std::min(m_crouchBlend + rate, to) : std::max(m_crouchBlend - rate, to);

    // Footsteps.
    m_strideStep = 0.0f;
    if (m_state == MoveState::Ground && horizontalSpeed() > 0.4f) {
        const float speed = horizontalSpeed();
        const float strideLength = stepLength(speed, glm::dot(flat(m_velocity), yawForward(in.yaw)) / speed);
        m_strideDistance += speed * dt;
        m_strideStep = math::kPi * speed * dt / strideLength;
        m_stride += m_strideStep;
        if (m_stride > math::kTau) m_stride -= math::kTau;
        if (!m_lifted && m_strideDistance >= steps::liftAt(speed) * strideLength) ev.footLift = m_lifted = true;
        if (m_strideDistance >= strideLength) {
            m_strideDistance = 0.0f;
            m_lifted = false;
            ev.footstep = true;
            ev.noise = std::max(ev.noise, walkNoise(in.walkOnly || in.softly ? 1.0f : aimBlend));
        }
    }
    return ev;
}

} // namespace wl
