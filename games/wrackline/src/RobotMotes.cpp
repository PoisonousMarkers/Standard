#include "RobotMotes.h"
#include <algorithm>

namespace wl {

namespace {
// How a kind moves and looks. The puffs in the sheet fill two thirds of their frame.
struct Habit {
    float gravity, drag; // m/s² down; the share of its speed it loses in a second
    float in, out;       // of its life: when it is all there, and when it starts to go
    ParticleBlend blend;
    ParticleRenderMode mode;
    float softness, lit;
    bool puffs;
};
constexpr std::array<Habit, kMoteKinds> kHabits{{
    {-0.10f, 0.35f, 0.10f, 0.30f, ParticleBlend::Alpha, ParticleRenderMode::Billboard, 0.45f, 1.0f, true},
    {-0.90f, 0.9f, 0.05f, 0.50f, ParticleBlend::Additive, ParticleRenderMode::Billboard, 0.0f, 0.0f, false},
    {9.81f, 0.8f, 0.0f, 0.55f, ParticleBlend::Additive, ParticleRenderMode::Stretched, 0.0f, 0.0f, false},
}};
constexpr float kFlameFrames = 32.0f, kFlameRate = 24.0f, kFlameGlow = 11.0f; // pictures, pictures a second, HDR
constexpr int kAcross = 8; // pictures of rolling smoke in the sheet, each way
constexpr float kFrames = 64.0f;
const vec3 kWind{0.55f, 0.0f, 0.22f}; // m/s, as the yard's and the raid's fog drifts; only smoke is light enough
} // namespace

void RobotMotes::build(Renderer& r) {
    m_smoke = r.loadTexture("fx/fx_gas_smoke.png", false);
    m_fire = r.loadTexture("fx/fx_gas_flame.png", false);
    m_built = true;
}

void RobotMotes::add(MoteKind kind, const Mote& m) {
    const auto k = static_cast<size_t>(kind);
    std::vector<Mote>& all = m_motes[k];
    if (all.size() < kMost[k]) {
        all.push_back(m);
        return;
    }
    m_next[k] = (m_next[k] + 1) % all.size();
    all[m_next[k]] = m;
}

void RobotMotes::flame(const vec3& foot, float size, float alpha, float seed) {
    if (alpha <= 0.01f) return;
    const float at = std::fmod(m_clock * kFlameRate + seed * kFlameFrames, kFlameFrames), whole = std::floor(at);
    m_flames.push_back({vec4(foot, size), vec4(0.05f, 0.05f, 0.05f, alpha), vec4(0.0f), vec4(whole, std::fmod(whole + 1.0f, kFlameFrames), at - whole, seed > 0.5f ? 1.0f : 0.0f)});
}

void RobotMotes::update(float dt) {
    m_flames.clear(); // whoever burns says so again
    if (dt <= 0.0f) return;
    m_clock = std::fmod(m_clock + dt, 1000.0f * kFlameFrames / kFlameRate);
    for (size_t k = 0; k < kMoteKinds; ++k) {
        const Habit& h = kHabits[k];
        for (Mote& m : m_motes[k]) {
            m.age += dt;
            m.speed.y -= h.gravity * dt;
            const vec3 with = k == static_cast<size_t>(MoteKind::Smoke) ? kWind * math::saturate(m.age / 2.0f) : vec3(0.0f);
            const float kept = std::exp(-h.drag * dt);
            m.speed = vec3(with.x + (m.speed.x - with.x) * kept, m.speed.y * (k == static_cast<size_t>(MoteKind::Smoke) ? 1.0f : kept), with.z + (m.speed.z - with.z) * kept);
            m.at += m.speed * dt;
            m.turn += m.spin * dt;
        }
        std::erase_if(m_motes[k], [](const Mote& m) { return m.age >= m.life; });
    }
}

void RobotMotes::draw(Renderer& r) const {
    if (!m_built) return;
    const Camera& cam = r.camera();
    const vec3 ahead = cam.forward();
    std::vector<ParticleInstance> all;
    if (!m_flames.empty()) {
        AABB bounds{vec3(1.0e9f), vec3(-1.0e9f)};
        for (const ParticleInstance& f : m_flames) {
            bounds.min = glm::min(bounds.min, vec3(f.positionSize) - vec3(f.positionSize.w));
            bounds.max = glm::max(bounds.max, vec3(f.positionSize) + vec3(f.positionSize.w));
        }
        if (r.inView(bounds)) {
            std::stable_sort(m_flames.begin(), m_flames.end(), [&](const ParticleInstance& a, const ParticleInstance& b) {
                return glm::dot(vec3(a.positionSize), ahead) > glm::dot(vec3(b.positionSize), ahead);
            });
            ParticleDrawParams look;
            look.blend = ParticleBlend::Alpha;
            look.mode = ParticleRenderMode::Upright;
            look.pivot = {0.0f, -0.86f};
            look.softness = 0.08f;
            look.lit = 1.0f;
            look.gas = look.blendFrames = true;
            look.glow = kFlameGlow;
            look.texture = m_fire;
            look.flipbookColumns = 8;
            look.flipbookRows = 4;
            look.bounds = bounds;
            r.drawParticles(m_flames, look);
        }
    }
    for (size_t k = 0; k < kMoteKinds; ++k) {
        const Habit& h = kHabits[k];
        all.clear();
        AABB bounds{vec3(1.0e9f), vec3(-1.0e9f)};
        for (const Mote& m : m_motes[k]) {
            const float u = m.age / m.life;
            float a = m.alpha * std::min(h.in > 0.0f ? math::saturate(u / h.in) : 1.0f, math::saturate((1.0f - u) / (1.0f - h.out)));
            const float away = glm::dot(m.at - cam.position, ahead), size = math::lerp(m.size, m.grown, std::sqrt(u));
            if (h.puffs) a *= glm::smoothstep(0.2f, 1.5f, away); // not a grey picture when you walk through it
            if (a < 0.004f || away < -size) continue;
            const float frame = m.frame + u * (kFrames - 1.0f - m.frame), whole = std::floor(frame);
            all.push_back({vec4(m.at, size), vec4(math::lerp(m.colour, m.later, u), a), vec4(m.speed, m.turn), vec4(whole, whole + 1.0f, frame - whole, m.spin < 0.0f ? 1.0f : 0.0f)});
            bounds.min = glm::min(bounds.min, m.at - vec3(size));
            bounds.max = glm::max(bounds.max, m.at + vec3(size));
        }
        if (all.empty() || !r.inView(bounds)) continue;
        if (h.blend == ParticleBlend::Alpha)
            std::stable_sort(all.begin(), all.end(), [&](const ParticleInstance& a, const ParticleInstance& b) {
                return glm::dot(vec3(a.positionSize), ahead) > glm::dot(vec3(b.positionSize), ahead);
            });
        ParticleDrawParams look;
        look.blend = h.blend;
        look.mode = h.mode;
        look.stretch = 0.03f;
        look.softness = h.softness;
        look.lit = h.lit;
        look.bounds = bounds;
        if (h.puffs) {
            look.texture = m_smoke;
            look.gas = look.blendFrames = true;
            look.flipbookColumns = look.flipbookRows = kAcross;
        }
        r.drawParticles(all, look);
    }
}

void RobotMotes::clear() {
    for (auto& all : m_motes) all.clear();
    m_next = {};
    m_flames.clear();
}

} // namespace wl
