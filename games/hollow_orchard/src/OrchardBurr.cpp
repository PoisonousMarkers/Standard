// Burr: Mabry's old grey dog, the only real animal on the hill. For the first days he keeps
// to the Old Grove gate by her grave and won't come near; from the third night he follows
// you (board 03d). Primitives until the models thread's Burr lands (models/burr.glb).
#include "Orchard.h"
#include <algorithm>
#include <cmath>
#include <SDL3/SDL.h>

namespace ho {

namespace {
constexpr uint32_t kCoat = 0x8f9296, kCoatDark = 0x6c6f73, kMuzzle = 0xc9c4b8;
} // namespace

void OrchardScene::buildBurr() {
    m_burrPos = m_gate + vec3(2.2f, 0.0f, 1.8f);
    m_burrPos.y = ground(m_burrPos.x, m_burrPos.z);
    m_burr = world().create(Transform{m_burrPos}, "Burr");
    // The model is Burr sitting; while he walks, the primitive rig below stands in (shown by scale).
    // Rigged Burr (walk, trot, sit, lie, idle) where it exists, else the sitting model with the
    // primitive rig walking for him.
    m_burrModel = placeModel("burr_rigged.glb", vec3(0.0f), 90.0f, 1.0f, "Burr model"); // faces +Z; Burr's frame faces +X
    if (m_burrModel != kNullEntity) {
        m_burrRigged = world().get<ModelRenderer>(m_burrModel).model->skinned();
        if (m_burrRigged) world().add<Animator>(m_burrModel, Animator(world().get<ModelRenderer>(m_burrModel).model, "idle"));
    } else {
        m_burrModel = placeModel("burr.glb", vec3(0.0f), 90.0f, 1.0f, "Burr model");
    }
    if (m_burrModel != kNullEntity) {
        world().setParent(m_burrModel, m_burr, false);
        world().get<ModelRenderer>(m_burrModel).tint = vec4(vec3(0.82f), 1.0f); // grey, not white, under the painted light
    }
    m_burrRig = world().create(Transform{}, "Burr rig");
    world().setParent(m_burrRig, m_burr, false);
    // Facing local +X.
    m_burrBody = part(m_burrRig, m_sphere, {0.0f, 0.5f, 0.0f}, {0.85f, 0.38f, 0.36f}, kCoat, quat(1, 0, 0, 0), 0.95f);
    part(m_burrRig, m_sphere, {-0.05f, 0.62f, 0.0f}, {0.6f, 0.22f, 0.32f}, kCoatDark, quat(1, 0, 0, 0), 0.95f); // back
    m_burrHead = world().create(Transform{{0.42f, 0.72f, 0.0f}}, "Head");
    world().setParent(m_burrHead, m_burrRig, false);
    part(m_burrHead, m_sphere, {0, 0, 0}, {0.3f, 0.26f, 0.24f}, kCoat);
    part(m_burrHead, m_sphere, {0.16f, -0.05f, 0}, {0.2f, 0.13f, 0.14f}, kMuzzle);           // muzzle, grey with age
    part(m_burrHead, m_sphere, {0.26f, -0.03f, 0}, {0.06f, 0.05f, 0.06f}, 0x2a2624, quat(1, 0, 0, 0), 0.3f); // nose
    for (float z : {-0.1f, 0.1f}) {
        part(m_burrHead, m_sphere, {-0.04f, 0.1f, z}, {0.1f, 0.18f, 0.06f}, kCoatDark,
             glm::angleAxis(glm::radians(z > 0 ? 25.0f : -25.0f), vec3(1, 0, 0)));        // soft ears
        part(m_burrHead, m_sphere, {0.11f, 0.05f, z * 0.8f}, vec3(0.04f), 0x1d1a18, quat(1, 0, 0, 0), 0.2f);
    }
    int k = 0;
    for (float x : {-0.28f, 0.26f})
        for (float z : {-0.12f, 0.12f})
            m_burrLegs[k++] = part(m_burrRig, m_cube, {x, 0.2f, z}, {0.09f, 0.42f, 0.09f}, kCoatDark);
    m_burrTail = part(m_burrRig, m_sphere, {-0.46f, 0.6f, 0.0f}, {0.32f, 0.08f, 0.08f}, kCoat,
                      glm::angleAxis(glm::radians(30.0f), vec3(0, 0, 1)));
}

void OrchardScene::updateBurr(float dt) {
    if (m_burr == kNullEntity || !m_body) return;
    const vec3 player = m_body->feet();
    const vec2 toPlayer = vec2(player.x - m_burrPos.x, player.z - m_burrPos.z);
    const float distance = glm::length(toPlayer);
    m_burrMode = flag("burr_adopts") ? BurrMode::Follow : distance < 6.0f ? BurrMode::Wary : BurrMode::Grave;
    if (m_sleeping) m_burrMode = BurrMode::Sleep;
    vec2 target{m_burrPos.x, m_burrPos.z};
    float speedWanted = 0.0f;
    const vec2 home = vec2(m_gate.x + 2.2f, m_gate.z + 1.8f);
    switch (m_burrMode) {
    case BurrMode::Grave: target = home; speedWanted = 1.2f; break;
    case BurrMode::Wary: {
        // Keep his distance, but never stray far from the gate.
        const vec2 away = distance > 0.01f ? -toPlayer / distance : vec2(1, 0);
        target = vec2(m_burrPos.x, m_burrPos.z) + away * (6.5f - distance);
        if (glm::distance(target, home) > 6.0f) target = home + glm::normalize(target - home) * 6.0f;
        speedWanted = 2.2f;
        break;
    }
    case BurrMode::Follow: {
        // A couple of metres behind and to one side, like an old dog who knows the way.
        const vec2 back{std::sin(m_yaw), std::cos(m_yaw)};
        const vec2 side{std::cos(m_yaw), -std::sin(m_yaw)};
        target = vec2(player.x, player.z) + back * 2.0f + side * 1.1f;
        speedWanted = 4.8f;
        break;
    }
    case BurrMode::Sleep: break;
    }
    vec2 pos{m_burrPos.x, m_burrPos.z};
    vec2 to = target - pos;
    const float gap = glm::length(to);
    float speed = gap > 0.6f ? std::min(speedWanted, (gap - 0.4f) * 1.6f) : 0.0f;
    if (m_burrMode == BurrMode::Follow && distance > 14.0f) speed = 6.0f; // catching up
    vec2 step = gap > 1e-3f ? to / gap * speed * dt : vec2(0.0f);
    // Step round trunks and the house.
    for (const TreeSlot& s : m_trees) {
        const vec2 d = pos + step - vec2(s.base.x, s.base.z);
        const float r = 0.7f * s.scale;
        if (glm::dot(d, d) < r * r && glm::dot(d, d) > 1e-6f) step += glm::normalize(d) * (r - glm::length(d));
    }
    pos += step;
    m_burrSpeed += (speed - m_burrSpeed) * std::min(1.0f, dt * 5.0f);
    if (speed > 0.05f && gap > 0.05f) {
        const float want = std::atan2(-to.y, to.x);
        float diff = want - m_burrYaw;
        while (diff > math::kPi) diff -= math::kTau;
        while (diff < -math::kPi) diff += math::kTau;
        m_burrYaw += diff * std::min(1.0f, dt * 6.0f);
    } else if (m_burrMode != BurrMode::Sleep && distance < 30.0f) {
        // He watches you.
        const float want = std::atan2(-toPlayer.y, toPlayer.x);
        float diff = want - m_burrYaw;
        while (diff > math::kPi) diff -= math::kTau;
        while (diff < -math::kPi) diff += math::kTau;
        m_burrYaw += diff * std::min(1.0f, dt * 1.5f);
    }
    m_burrPos = vec3(pos.x, ground(pos.x, pos.y), pos.y);
    m_burrIdle = m_burrSpeed < 0.1f ? m_burrIdle + dt : 0.0f;

    // Pose: walking legs, sitting, lying down; the tail wags when he's pleased.
    Transform& t = world().get<Transform>(m_burr);
    t.position = m_burrPos;
    t.rotation = glm::angleAxis(m_burrYaw, math::kUp);
    const float gait = static_cast<float>(SDL_GetTicks()) * 0.001f * (4.0f + m_burrSpeed * 2.0f);
    const bool sitting = m_burrIdle > 4.0f, lying = m_burrIdle > 25.0f;
    for (int i = 0; i < 4; ++i) {
        Transform& leg = world().get<Transform>(m_burrLegs[i]);
        const float swing = m_burrSpeed > 0.1f ? std::sin(gait + (i == 0 || i == 3 ? 0.0f : math::kPi)) * 0.5f * std::min(1.0f, m_burrSpeed / 2.0f) : 0.0f;
        leg.rotation = glm::angleAxis(swing, vec3(0, 0, 1));
        leg.scale.y = lying ? 0.15f : sitting && i < 2 ? 0.2f : 0.42f;
        leg.position.y = lying ? 0.07f : sitting && i < 2 ? 0.1f : 0.2f;
    }
    world().get<Transform>(m_burrBody).rotation = sitting && !lying ? glm::angleAxis(glm::radians(20.0f), vec3(0, 0, 1)) : quat(1, 0, 0, 0);
    t.position.y -= lying ? 0.3f : sitting ? 0.08f : 0.0f;
    m_burrWag = std::max(0.0f, m_burrWag - dt);
    const float wag = (m_burrWag > 0.0f || (m_burrMode == BurrMode::Follow && m_burrSpeed > 0.5f)) ? std::sin(gait * 3.0f) * 0.6f : 0.0f;
    world().get<Transform>(m_burrTail).rotation = glm::angleAxis(wag, math::kUp) * glm::angleAxis(glm::radians(lying ? 5.0f : 30.0f), vec3(0, 0, 1));
    world().get<Transform>(m_burrHead).position.y = lying ? 0.42f : 0.72f;
    world().get<MeshRenderer>(m_burrBody).visible = m_burrMode != BurrMode::Sleep;
    if (m_burrRigged) {
        // The rigged model does it all: pick the clip from his speed and how long he's been still.
        setShown(m_burrModel, m_burrMode != BurrMode::Sleep);
        world().get<Transform>(m_burrModel).position.y = lying ? 0.3f : sitting ? 0.08f : 0.0f; // undo the rig's sit / lie drop
        world().get<Transform>(m_burrRig).scale = vec3(0.0f);
        Animator& anim = world().get<Animator>(m_burrModel);
        const char* clip = m_burrSpeed > 1.1f ? "trot" : m_burrSpeed > 0.12f ? "walk" : lying ? "lie" : sitting ? "sit" : "idle";
        const bool loop = std::string_view(clip) != "sit" && std::string_view(clip) != "lie"; // settle once and stay down
        if (anim.clip() != clip) anim.play(clip, 0.25f, loop);
        // Feet on the ground: the clips move 0.65 m/s (walk) and 1.55 m/s (trot).
        anim.speed = std::string_view(clip) == "trot" ? std::clamp(m_burrSpeed / 1.55f, 0.7f, 2.2f)
                     : std::string_view(clip) == "walk" ? std::clamp(m_burrSpeed / 0.65f, 0.5f, 1.6f)
                                                        : 1.0f;
    } else if (m_burrModel != kNullEntity) {
        const bool still = m_burrSpeed < 0.15f && m_burrMode != BurrMode::Sleep;
        setShown(m_burrModel, still);
        world().get<Transform>(m_burrModel).position.y = lying ? 0.3f : sitting ? 0.08f : 0.0f; // undo the rig's sit / lie drop
        world().get<Transform>(m_burrRig).scale = vec3(still || m_burrMode == BurrMode::Sleep ? 0.0f : 1.0f);
    }

    // Sounds: paws while he moves, a sigh when he settles, his tags when he gets up.
    Audio& audio = app().audio();
    if (m_burrSpeed > 0.6f && m_burrPaws == kNoVoice)
        m_burrPaws = audio.play3D(sound("burr/burr_paws_loop"), m_burrPos, {.volume = 0.5f, .loop = true, .fadeIn = 0.3f, .maxDistance = 18.0f});
    if (m_burrPaws != kNoVoice) {
        audio.setVoicePosition(m_burrPaws, m_burrPos);
        audio.setVoiceVolume(m_burrPaws, std::clamp(m_burrSpeed / 4.0f, 0.15f, 0.6f));
        if (m_burrSpeed < 0.3f) {
            audio.stop(m_burrPaws, 0.4f);
            m_burrPaws = kNoVoice;
            playReal({sound("burr/burr_tags_shake")}, m_burrPos, 0.35f);
        }
    }
    if (lying && !m_burrSighed && distance < 20.0f) {
        m_burrSighed = true;
        playReal(takes("burr/burr_sigh", 2), m_burrPos, 0.8f);
    }
    if (!lying) m_burrSighed = false;
    m_burrBarkCooldown = std::max(0.0f, m_burrBarkCooldown - dt);
    if (m_burrMode == BurrMode::Follow && distance > 22.0f && m_burrBarkCooldown <= 0.0f) {
        playReal(takes("burr/burr_bark_happy", 2), m_burrPos, 0.8f); // "keep up"
        m_burrBarkCooldown = 20.0f;
    }
}

} // namespace ho
