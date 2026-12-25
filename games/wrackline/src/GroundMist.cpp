#include "GroundMist.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kCell = 21.0f;            // m: at most one patch in each square
constexpr float kFar = 105.0f;            // m from the eye
constexpr float kShare = 0.42f;           // of the squares that have one
constexpr float kAbove = 0.9f, kBelow = 1.6f; // m over and under the sea: the ground where it can lie
constexpr float kLasts = 46.0f;           // s that a patch takes to come, drift by and go
constexpr float kAlpha = 0.34f;
const vec3 kDrift{0.42f, 0.0f, 0.17f};    // m/s: slower than the smoke, close to the ground

float chance(int x, int z, int salt) { // 0..1, the same for the same place
    u32 h = static_cast<u32>(x) * 374761393u + static_cast<u32>(z) * 668265263u + static_cast<u32>(salt) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}
} // namespace

void GroundMist::draw(Renderer& renderer, const Sim& sim, double seconds, float thick) {
    const Field* field = sim.field();
    if (!field || !field->ground || thick <= 0.01f || m_detail < 0.3f) return;
    if (!m_picture) m_picture = renderer.loadTexture("fx/fx_gas_mist.png", false);
    if (!m_picture) return;
    const Camera& cam = renderer.camera();
    const vec3 eye = cam.position, ahead = cam.forward(), right = cam.right();
    m_all.clear();
    AABB bounds{vec3(1.0e9f), vec3(-1.0e9f)};
    const int reach = static_cast<int>(kFar / kCell) + 1, cx = static_cast<int>(std::floor(eye.x / kCell)), cz = static_cast<int>(std::floor(eye.z / kCell));
    for (int x = cx - reach; x <= cx + reach; ++x) {
        for (int z = cz - reach; z <= cz + reach; ++z) {
            // A patch lives as long as it takes to drift past; then its square draws lots again.
            const double turns = seconds / kLasts + chance(x, z, 1);
            const float u = static_cast<float>(turns - std::floor(turns));
            const int turn = static_cast<int>(std::floor(turns));
            if (chance(x, z, 2 + turn) > kShare) continue;
            vec3 at((static_cast<float>(x) + chance(x, z, 101 + turn)) * kCell, 0.0f, (static_cast<float>(z) + chance(x, z, 202 + turn)) * kCell);
            at += kDrift * (kLasts * (u - 0.5f));
            const float away = glm::length(vec2(at.x - eye.x, at.z - eye.z)), deep = glm::dot(at - eye, ahead);
            if (away > kFar || deep < 2.0f) continue;
            const float sea = sim.waterAt(at), ground = field->ground(at);
            if (ground > sea + kAbove || ground < sea - kBelow || (field->hard && field->hard(at))) continue;
            const float edge = math::saturate((sea + kAbove - ground) / 0.4f) * math::saturate((ground - sea + kBelow) / 0.6f);
            const float near = glm::smoothstep(5.0f, 16.0f, away), far = 1.0f - glm::smoothstep(0.65f * kFar, kFar, away);
            const float comes = std::sin(math::kPi * u);
            const float alpha = kAlpha * thick * edge * near * far * comes * comes * math::lerp(0.6f, 1.0f, chance(x, z, 303 + turn));
            if (alpha < 0.012f) continue;
            const float high = math::lerp(1.5f, 2.9f, chance(x, z, 404 + turn)), wide = math::lerp(13.0f, 24.0f, chance(x, z, 505 + turn));
            at.y = std::max(sea, ground) + 0.30f * high;
            // The long side lies across the view: the "speed" is what draws it out (ParticleRenderMode::Stretched).
            m_all.push_back({vec4(at, high), vec4(0.80f, 0.81f, 0.82f, alpha), vec4(right * (wide - high), 0.0f), vec4(std::floor(3.99f * chance(x, z, 606 + turn)), 0.0f, 0.0f, chance(x, z, 707 + turn) < 0.5f ? 1.0f : 0.0f)});
            bounds.min = glm::min(bounds.min, at - vec3(0.5f * wide));
            bounds.max = glm::max(bounds.max, at + vec3(0.5f * wide));
        }
    }
    if (m_all.empty() || !renderer.inView(bounds)) return;
    std::stable_sort(m_all.begin(), m_all.end(), [&](const ParticleInstance& a, const ParticleInstance& b) {
        return glm::dot(vec3(a.positionSize), ahead) > glm::dot(vec3(b.positionSize), ahead);
    });
    ParticleDrawParams look;
    look.blend = ParticleBlend::Alpha;
    look.mode = ParticleRenderMode::Stretched;
    look.stretch = 1.0f;
    look.gas = true;
    look.lit = 1.0f;
    look.texture = m_picture;
    look.flipbookColumns = look.flipbookRows = 2;
    look.softness = 1.6f;
    look.bounds = bounds;
    renderer.drawParticles(m_all, look);
}

} // namespace wl
