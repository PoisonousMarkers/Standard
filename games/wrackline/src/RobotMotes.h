#pragma once
// The smoke, embers and sparks that belong to the robots, all of them in one place: a fixed
// number of motes of each kind, and one draw for a kind however many robots there are.
// For the eye only: they have their own random numbers and touch nothing in the world.
#include <Standard.h>
#include <array>
#include <vector>

namespace wl {
using namespace sd;

enum class MoteKind {
    Smoke, // the column over a wreck
    Ember,
    Spark,
    Count
};
inline constexpr size_t kMoteKinds = static_cast<size_t>(MoteKind::Count);

struct Mote {
    vec3 at{0.0f}, speed{0.0f};
    float age = 0.0f, life = 1.0f;
    float size = 0.1f, grown = 0.1f;       // metres across, at the start and at the end
    float turn = 0.0f, spin = 0.0f;        // radians, and radians a second
    vec3 colour{1.0f}, later{1.0f};        // linear, at the start and at the end; more than 1 glows
    float alpha = 1.0f;
    float frame = 0.0f;                    // of the sheet, where its smoke begins
};

class RobotMotes {
public:
    // The most there are of each kind at any time.
    static constexpr std::array<size_t, kMoteKinds> kMost{170, 60, 110};

    void build(Renderer& r); // the pictures; without it nothing is drawn, everything else works
    void add(MoteKind kind, const Mote& m); // when there are too many, instead of the oldest
    void flame(const vec3& foot, float size, float alpha, float seed); // a fire, for this frame only; seed: which moment of it
    void update(float dt);
    void draw(Renderer& r) const;
    void clear();

    size_t count(MoteKind kind) const { return m_motes[static_cast<size_t>(kind)].size(); }
    float random() { // 0..1
        m_seed = m_seed * 1664525u + 1013904223u;
        return static_cast<float>(m_seed >> 8) / 16777216.0f;
    }
    float random(float lo, float hi) { return lo + (hi - lo) * random(); }

private:
    std::array<std::vector<Mote>, kMoteKinds> m_motes;
    std::array<size_t, kMoteKinds> m_next{};
    TextureRef m_smoke, m_fire;
    mutable std::vector<ParticleInstance> m_flames;
    float m_clock = 0.0f;
    bool m_built = false;
    u32 m_seed = 11;
};

} // namespace wl
