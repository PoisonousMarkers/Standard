#include "RobotMotes.h"
#include <algorithm>

namespace wl {

namespace {
// How a kind moves and looks. The puffs in the sheet fill a little under half of their frame.
struct Habit {
    float gravity, drag; // m/s² down; the share of its speed it loses in a second
    float in, out;       // of its life: when it is all there, and when it starts to go
    ParticleBlend blend;
    ParticleRenderMode mode;
    float softness, lit;
    bool puffs;
};
constexpr std::array<Habit, kMoteKinds> kHabits{{
    {0.15f, 2.2f, 0.12f, 0.35f, ParticleBlend::Alpha, ParticleRenderMode::Billboard, 0.25f, 0.9f, true},
    {9.81f, 0.4f, 0.05f, 0.60f, ParticleBlend::Alpha, ParticleRenderMode::Billboard, 0.05f, 0.9f, false},
    {-0.10f, 0.35f, 0.10f, 0.30f, ParticleBlend::Alpha, ParticleRenderMode::Billboard, 0.40f, 0.85f, true},
    {-0.90f, 0.9f, 0.05f, 0.50f, ParticleBlend::Additive, ParticleRenderMode::Billboard, 0.0f, 0.0f, false},
    {9.81f, 0.8f, 0.0f, 0.55f, ParticleBlend::Additive, ParticleRenderMode::Stretched, 0.0f, 0.0f, false},
}};
const vec3 kWind{0.55f, 0.0f, 0.22f}; // m/s, as the yard's and the raid's fog drifts; only smoke is light enough
} // namespace

void RobotMotes::build(Renderer& r) {
    m_smoke = r.loadTexture("fx/fx_smoke_sheet.png");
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

void RobotMotes::update(float dt) {
    if (dt <= 0.0f) return;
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
            all.push_back({vec4(m.at, size), vec4(math::lerp(m.colour, m.later, u), a), vec4(m.speed, m.turn), vec4(m.frame, 0, 0, 0)});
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
            look.flipbookColumns = look.flipbookRows = 4;
        }
        r.drawParticles(all, look);
    }
}

void RobotMotes::clear() {
    for (auto& all : m_motes) all.clear();
    m_next = {};
}

} // namespace wl
