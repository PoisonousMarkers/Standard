#include "TideRetreat.h"
#include <algorithm>

namespace wl {

using namespace sd;

namespace {
constexpr float kThere = 2.0f;     // m from the goal
constexpr float kLookAgain = 2.0f; // s, while stranded
constexpr float kGivesUp = 6.0f;   // s without getting any nearer
float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
} // namespace

const char* retreatName(TideRetreat::State s) {
    switch (s) {
    case TideRetreat::State::Working: return "working";
    case TideRetreat::State::Leaving: return "leaving";
    case TideRetreat::State::Waiting: return "waiting";
    case TideRetreat::State::Stranded: return "stranded";
    }
    return "";
}

TideRetreat::State TideRetreat::look(const vec3& feet, const TideClock& tide, const Navigation& nav, std::span<const vec3> taken) {
    m_sinceLook = m_sinceNearer = 0.0f;
    // The water rises or falls all the way through that time, so its ends are enough.
    const float water = tide.water(), later = tide.chart().height(tide.time() + m_numbers.staysDry);
    const float enough = std::max(water, later) - m_numbers.hull + 0.1f;
    const auto free = [&](const vec3& p) {
        return std::none_of(taken.begin(), taken.end(), [&](const vec3& other) { return flat(p, other) < m_numbers.apart; });
    };
    auto place = nav.nearestHighGround(feet, enough, m_numbers.reach, free);
    // Not worth a move, and no better than standing still: a little higher, or under water too.
    if (!place || (!place->highEnough && (place->point.y < feet.y + 0.3f || water - place->point.y >= m_numbers.hull))) return m_state = State::Stranded;
    m_goal = place->point;
    m_nearest = flat(feet, m_goal);
    ++m_moves;
    return m_state = State::Leaving;
}

TideRetreat::State TideRetreat::step(const vec3& feet, const TideClock& tide, const Navigation& nav, std::span<const vec3> taken, float dt) {
    const float water = tide.water();
    const bool wet = water - feet.y >= m_numbers.hull;
    m_sinceLook += dt;
    switch (m_state) {
    case State::Working:
        if (!wet) {
            m_goal = feet;
            break;
        }
        m_post = feet;
        return look(feet, tide, nav, taken);
    case State::Leaving: {
        const float left = flat(feet, m_goal);
        if (left < kThere) return m_state = State::Waiting;
        m_sinceNearer += dt;
        if (left < m_nearest - 0.5f) m_nearest = left, m_sinceNearer = 0.0f;
        // Its goal flooded before it got there, or it can't get any closer.
        if (water - m_goal.y >= m_numbers.hull || m_sinceNearer > kGivesUp) return look(feet, tide, nav, taken);
        break;
    }
    case State::Waiting:
    case State::Stranded:
        if (water < m_post.y) return m_state = State::Working;
        if (!wet) m_state = State::Waiting;
        else if (m_state == State::Waiting || m_sinceLook > kLookAgain) return look(feet, tide, nav, taken);
        break;
    }
    return m_state;
}

} // namespace wl
