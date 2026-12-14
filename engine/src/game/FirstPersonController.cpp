#include "game/FirstPersonController.h"
#include "core/Profile.h"
#include "platform/Window.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {
constexpr float kFeetClearance = 0.05f; // keeps the lower sphere off the floor
constexpr float kBodyHeight = 1.0f;
} // namespace

void FirstPersonController::setPosition(const vec3& feet) {
    m_feet = feet;
    m_prevFeet = feet;
    m_velocity = vec3(0.0f);
}

void FirstPersonController::setYawPitch(float yaw, float pitch) {
    m_yaw = yaw;
    m_pitch = math::clamp(pitch, -pitchLimit, pitchLimit);
}

void FirstPersonController::lookAt(const vec3& target) {
    vec3 d = target - eyePosition();
    float len = glm::length(d);
    if (len < 1e-5f) return;
    d /= len;
    float pitch = std::asin(math::clamp(d.y, -1.0f, 1.0f));
    // Straight up/down has no heading; keep the current yaw.
    float yaw = (std::abs(d.x) + std::abs(d.z)) > 1e-5f ? std::atan2(-d.x, -d.z) : m_yaw;
    setYawPitch(yaw, pitch);
}

vec3 FirstPersonController::forward() const { return math::fromYawPitch(m_yaw, m_pitch) * math::kForward; }

void FirstPersonController::look(vec2 mouseDelta) {
    if (m_locked) return;
    m_yaw -= mouseDelta.x * lookSensitivity;
    m_yaw = std::remainder(m_yaw, math::kTau); // keep it in [-pi, pi]
    m_pitch = math::clamp(m_pitch - mouseDelta.y * lookSensitivity, -pitchLimit, pitchLimit);
}

void FirstPersonController::update(const Input& input, Window& window, float dt) {
    (void)dt;
    bool capture = captureMouse && !m_locked;
    bool wasCaptured = window.relativeMouse();
    if (capture != wasCaptured) window.setRelativeMouse(capture);
    // Skip the frame on which capture starts: its delta is the cursor warp.
    if (!captureMouse || wasCaptured) look(input.mouseDelta());
}

void FirstPersonController::applyToCamera(Camera& cam, float alpha) const {
    cam.position = math::lerp(m_prevFeet, m_feet, alpha) + vec3(0.0f, eyeHeight, 0.0f);
    cam.rotation = math::fromYawPitch(m_yaw, m_pitch);
}

RayHit FirstPersonController::probe(const World& world, const InteractionProbe& probe) const {
    RayHit hit = world.raycast(viewRay(), probe.maxDistance, probe.interactMask | probe.blockMask);
    if (hit && (hit.layer & probe.interactMask) != 0) return hit;
    return {};
}

void FirstPersonController::gatherObstacles(const World& world, float reach) {
    m_obstacles.clear();
    float top = std::max(kBodyHeight, radius + kFeetClearance) + radius;
    AABB area{m_feet - vec3(reach, 0.0f, reach), m_feet + vec3(reach, top, reach)};
    world.forEachCollider([&](Entity e, const Collider& c) {
        if (!c.enabled || c.isTrigger || (c.layer & collisionMask) == 0 || world.pendingDestroy(e)) return;
        AABB bounds = world.colliderBounds(e, c);
        if (geom::overlaps(area, bounds)) m_obstacles.push_back({bounds, c.shape == Collider::Shape::Sphere});
    });
}

void FirstPersonController::resolveCollisions() {
    const float heights[2] = {radius + kFeetClearance, kBodyHeight};
    for (int iter = 0; iter < slideIterations; ++iter) {
        bool touched = false;
        for (const Obstacle& o : m_obstacles) {
            for (float h : heights) {
                Sphere body{m_feet + vec3(0.0f, h, 0.0f), radius};
                auto c = o.sphere ? geom::contact(body, Sphere{o.box.center(), o.box.halfExtents().x})
                                  : geom::contact(body, o.box);
                if (!c) continue;
                // Only ever push horizontally; contacts from above/below are ignored.
                vec3 push{c->normal.x, 0.0f, c->normal.z};
                float len = glm::length(push);
                if (len < 1e-3f) continue;
                m_feet += push * c->depth;
                m_velocity = geom::slide(m_velocity, push / len);
                touched = true;
            }
        }
        if (!touched) break;
    }
}

void FirstPersonController::fixedUpdate(World& world, const Input& input, float dt) {
    SD_PROFILE_SCOPE("FPS controller");
    m_prevFeet = m_feet;

    vec3 target{0.0f};
    if (!m_locked && !m_movementLocked) {
        float strafe = input.axis(SDL_SCANCODE_A, SDL_SCANCODE_D);
        float ahead = input.axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
        vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
        vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
        vec3 dir = right * strafe + fwd * ahead;
        if (glm::dot(dir, dir) > 0.0f) {
            float speed = walkSpeed * (input.held(SDL_SCANCODE_LSHIFT) ? runMultiplier : 1.0f);
            target = glm::normalize(dir) * speed;
        }
    }
    m_velocity = math::damp(m_velocity, target, acceleration, dt);
    m_velocity.y = 0.0f;
    if (glm::dot(m_velocity, m_velocity) < 1e-8f) m_velocity = vec3(0.0f);

    // Substep so one move never exceeds half the radius (no tunnelling through thin walls).
    float distance = glm::length(m_velocity) * dt;
    float maxStep = std::max(radius * 0.5f, 1e-3f);
    int steps = std::clamp(static_cast<int>(std::ceil(distance / maxStep)), 1, 64);

    gatherObstacles(world, distance + radius + 0.1f);
    if (m_obstacles.empty()) {
        m_feet += m_velocity * dt;
        return;
    }
    float stepDt = dt / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        m_feet += m_velocity * stepDt;
        resolveCollisions();
    }
}

} // namespace sd
