#include "Crew.h"
#include <algorithm>
#include <array>

namespace wl {

namespace {
// PLACEHOLDERS, the design has no numbers for these:
constexpr float kAhead = 2.2f; // s it looks ahead
constexpr float kRoom = 0.25f; // m it leaves between itself and another

vec2 flat(const vec3& v) { return {v.x, v.z}; }

// s until two discs touch that are `apart` from each other; `closing`: how the first goes, seen from the second.
float touches(const vec2& apart, const vec2& closing, float radius) {
    const float c = glm::dot(apart, apart) - radius * radius, b = glm::dot(apart, closing);
    if (c < 0.0f) return b > 0.0f ? 0.0f : 1.0e9f; // in each other already: only away from it is good
    const float a = glm::dot(closing, closing), d = b * b - a * c;
    if (b <= 0.0f || a < 1.0e-6f || d <= 0.0f) return 1.0e9f;
    return (b - std::sqrt(d)) / a;
}
} // namespace

vec3 keepsClear(std::span<const Mate> crew, int id, const vec3& at, float radius, float weight, const vec3& want, const vec3& now,
                const std::function<bool(const vec3& way)>& open, float eager) {
    const float room = math::lerp(kRoom, 0.03f, math::saturate(eager)), ahead = math::lerp(kAhead, 0.7f, math::saturate(eager));
    const float top = glm::length(flat(want));
    if (top < 0.05f) return want;
    std::array<const Mate*, 12> near{};
    size_t count = 0;
    for (const Mate& m : crew) {
        if (m.id == id || m.flies || std::abs(m.at.y - at.y) > 2.5f || count == near.size()) continue;
        const float reach = radius + m.radius + room + (top + glm::length(flat(m.velocity))) * ahead;
        const vec2 apart = flat(m.at - at);
        if (glm::dot(apart, apart) < reach * reach) near[count++] = &m;
    }
    if (count == 0) return want;
    const auto soonest = [&](const vec2& v) {
        float least = 1.0e9f;
        for (size_t i = 0; i < count; ++i) {
            const Mate& m = *near[i];
            // It does its share of the turning out of the way, and counts on the other for the rest.
            const float share = m.dead || glm::length(flat(m.velocity)) < 0.1f ? 1.0f : math::clamp(m.weight / (weight + m.weight), 0.12f, 1.0f);
            const vec2 mine = flat(now) + (v - flat(now)) / share;
            least = std::min(least, touches(flat(m.at - at), mine - flat(m.velocity), radius + m.radius + room));
        }
        return least;
    };
    if (soonest(flat(want)) > ahead) return want;
    vec2 best(0.0f);
    float least = 1.0e9f;
    constexpr std::array<float, 13> kTurns{0.0f, 8.0f, -8.0f, 20.0f, -20.0f, 40.0f, -40.0f, 60.0f, -60.0f, 85.0f, -85.0f, 120.0f, -120.0f};
    for (const float turn : kTurns)
        for (const float speed : {1.0f, 0.55f}) {
            const vec3 way = glm::angleAxis(math::radians(turn), math::kUp) * want * speed;
            const float meets = soonest(flat(way));
            float cost = glm::length(flat(way - want)) / top + (turn > 0.0f ? 0.06f : 0.0f); // both to their right, when it is all the same
            if (meets < ahead) cost += 1.2f * (1.0f / std::max(meets, 0.1f) - 1.0f / ahead);
            if (cost < least && (turn == 0.0f || !open || open(way))) least = cost, best = flat(way);
        }
    if (const float stands = 1.15f + (soonest(vec2(0.0f)) < 0.5f ? 1.5f : 0.0f); stands < least) best = vec2(0.0f);
    return {best.x, want.y, best.y};
}

const Mate* inTheWay(std::span<const Mate> crew, int id, const vec3& at, float radius, const vec3& way, float ahead) {
    const vec2 w = flat(way);
    const float length = glm::length(w);
    if (length < 1.0e-4f) return nullptr;
    const Mate* best = nullptr;
    float least = ahead;
    for (const Mate& m : crew) {
        if (m.id == id || m.flies || std::abs(m.at.y - at.y) > 2.5f) continue;
        const vec2 to = flat(m.at - at);
        const float along = glm::dot(to, w) / length, across = std::abs(to.x * w.y - to.y * w.x) / length;
        if (along <= 0.0f || across > radius + m.radius) continue;
        if (const float d = along - radius - m.radius; d < least) least = d, best = &m;
    }
    return best;
}

bool givesWay(float weight, int id, const Mate& other) {
    if (other.dead) return true;
    return std::abs(weight - other.weight) > 0.01f ? weight < other.weight : id > other.id;
}

bool firesThrough(std::span<const Mate> crew, int id, const vec3& from, const vec3& to) {
    const vec3 line = to - from;
    const float length = glm::length(line);
    if (length < 0.1f) return false;
    const vec3 way = line / length;
    return std::any_of(crew.begin(), crew.end(), [&](const Mate& m) {
        if (m.id == id || m.dead) return false;
        const vec3 middle = m.at + vec3(0.0f, m.flies ? 0.0f : 0.5f * m.height, 0.0f);
        const float along = glm::dot(middle - from, way);
        if (along < 0.5f || along > length - 0.5f) return false;
        const vec3 off = from + way * along - middle;
        return glm::length(vec2(off.x, off.z)) < m.radius && std::abs(off.y) < 0.5f * m.height + 0.2f;
    });
}

float crowded(std::span<const Mate> crew, int id, const vec3& at, const vec3& gun, const vec3& you, bool flies) {
    constexpr float kTaken = 8.0f, kSameSide = 7.0f, kThrough = 5.0f, kAside = math::kPi * 0.33f; // PLACEHOLDERS
    const auto round = [&](const vec3& p) { return std::atan2(p.x - you.x, p.z - you.z); };
    float points = 0.0f;
    for (const Mate& m : crew) {
        if (m.id == id || m.dead || m.flies != flies) continue;
        const float near = std::min(glm::length(flat(at - m.goal)), glm::length(flat(at - m.at)));
        if (near < m.radius + 2.5f) points += kTaken;
        if (!m.fights) continue;
        const float off = std::abs(std::remainder(round(m.goal) - round(at), math::kTau));
        if (off < kAside) points += kSameSide * (1.0f - off / kAside);
    }
    return points + (firesThrough(crew, id, gun, you + vec3(0.0f, 1.1f, 0.0f)) ? kThrough : 0.0f);
}

} // namespace wl
