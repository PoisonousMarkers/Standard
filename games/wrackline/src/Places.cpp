#include "Places.h"
#include <algorithm>

namespace wl {

namespace {
// PLACEHOLDERS, the design has no numbers for these. Points:
constexpr float kShot = 6.0f, kCover = 2.5f, kHidden = 8.0f, kFriend = 3.0f, kTaken = 4.0f, kSameSide = 5.0f;
constexpr float kAside = math::kPi * 0.33f; // radians round you between two machines, better more

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
} // namespace

Place judge(const PlaceAsk& ask, const vec3& p) {
    Place out;
    out.at = p;
    const float d = flatDistance(p, ask.you), way = flatDistance(p, ask.at);
    const vec3 eye = ask.you + vec3(0.0f, ask.yourHeight - 0.15f, 0.0f), chest = ask.you + vec3(0.0f, 0.65f * ask.yourHeight, 0.0f);
    out.sees = ask.clear(p + vec3(0.0f, ask.gun, 0.0f), chest);
    out.covered = !ask.clear(eye, p + vec3(0.0f, ask.hull, 0.0f));
    float score = 0.0f;
    if (ask.hides) {
        score += (out.sees ? 0.0f : 0.5f * kHidden) + (out.covered ? 0.5f * kHidden : 0.0f);
        score -= 0.35f * way;
    } else {
        score += out.sees ? kShot : 0.0f;
        if (out.sees && out.covered) score += kCover;
        score -= std::abs(way - ask.way) * 0.25f;
        if (way < 0.55f * ask.way) score -= (0.55f * ask.way - way) * 1.5f; // a shuffle is not a new place
        if (out.sees && firesThrough(ask.crew, ask.id, p + vec3(0.0f, ask.gun, 0.0f), chest)) score -= kFriend;
    }
    if (d < ask.near) score -= (ask.near - d) * 1.5f;
    if (d > ask.far) score -= d - ask.far;
    score -= 1.6f * std::abs(std::sin(wrap(yawTo(p - ask.at) - ask.yaw)));
    if (way > ask.muchWay) score -= way - ask.muchWay;
    const float mine = yawTo(p - ask.you);
    for (const Mate& m : ask.crew) {
        if (m.id == ask.id || m.dead) continue;
        if (!m.flies && std::min(flatDistance(p, m.goal), flatDistance(p, m.at)) < m.radius + 2.5f) score -= kTaken;
        if (!m.fights || m.flies || ask.hides) continue;
        // Not on the side where another one stands or is going to.
        const float off = std::abs(wrap(yawTo(m.goal - ask.you) - mine));
        if (off < kAside) score -= kSameSide * (1.0f - off / kAside);
    }
    out.score = score;
    return out;
}

std::optional<Place> bestPlace(const PlaceAsk& ask, std::mt19937& rng, int tries) {
    std::optional<Place> best;
    const auto random = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    const float here = std::atan2(ask.at.z - ask.you.z, ask.at.x - ask.you.x);
    for (int i = 0; i < tries; ++i) {
        // Half of them round you, on its own side more than behind you; half of them round itself.
        vec3 p;
        if (i % 2 == 0 && !ask.hides) {
            const float a = here + random(-2.2f, 2.2f), r = random(ask.near + 1.0f, std::max(ask.far, ask.near + 2.0f));
            p = ask.you + vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        } else {
            const float a = random(0.0f, math::kTau), r = random(ask.hides ? 1.0f : 4.0f, ask.hides ? 22.0f : 16.0f);
            p = ask.at + vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        }
        const auto on = ask.stands(p);
        if (!on) continue;
        const Place one = judge(ask, *on);
        if (!best || one.score > best->score) best = one;
    }
    return best;
}

} // namespace wl
