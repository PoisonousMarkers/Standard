#include "TideRetreat.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>

namespace wl {

using namespace sd;

namespace {
constexpr float kThere = 1.0f;     // m from the goal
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

// Ground its hull stays dry on for long enough. The water rises or falls all the way through that
// time, so its ends are enough to look at.
float TideRetreat::highEnough(const TideClock& tide) const {
    return std::max(tide.water(), tide.chart().height(tide.time() + m_numbers.staysDry)) - m_numbers.hull + 0.1f;
}

TideRetreat::State TideRetreat::look(const vec3& feet, const TideClock& tide, const Navigation& nav, std::span<const vec3> taken) {
    m_sinceLook = m_sinceNearer = 0.0f;
    const float water = tide.water(), enough = highEnough(tide);
    const auto free = [&](const vec3& p) {
        // Not where it already is: it would arrive at once, still wet.
        return flat(p, feet) > 2.0f * kThere && std::none_of(taken.begin(), taken.end(), [&](const vec3& other) { return flat(p, other) < m_numbers.apart; });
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
    const float ahead = m_numbers.early > 0.0f ? tide.chart().height(tide.time() + m_numbers.early) : water;
    m_sinceLook += dt;
    switch (m_state) {
    case State::Working:
        if (!wet && ahead - feet.y < m_numbers.hull) {
            m_goal = feet;
            break;
        }
        m_post = feet;
        return look(feet, tide, nav, taken);
    case State::Leaving: {
        const float left = flat(feet, m_goal);
        m_sinceNearer += dt;
        // There, or as near as it gets (something stands in the way) and high enough already.
        if (left < kThere || (m_sinceNearer > 0.5f * kGivesUp && left < m_numbers.apart && feet.y >= highEnough(tide))) return m_state = State::Waiting;
        if (left < m_nearest - 0.5f) m_nearest = left, m_sinceNearer = 0.0f;
        // Its goal flooded before it got there, or it can't get any closer.
        if (water - m_goal.y >= m_numbers.hull || m_sinceNearer > kGivesUp) return look(feet, tide, nav, taken);
        break;
    }
    case State::Waiting:
    case State::Stranded:
        if (water < m_post.y && ahead - m_post.y < m_numbers.hull) return m_state = State::Working;
        if (!wet && ahead - feet.y < m_numbers.hull) m_state = State::Waiting;
        else if (m_state == State::Waiting || m_sinceLook > kLookAgain) return look(feet, tide, nav, taken);
        break;
    }
    return m_state;
}

nlohmann::ordered_json TideRetreat::save() const {
    const auto place = [](const vec3& p) { return nlohmann::ordered_json::array({p.x, p.y, p.z}); };
    return {{"state", retreatName(m_state)}, {"goal", place(m_goal)}, {"post", place(m_post)}, {"since", {m_sinceLook, m_nearest, m_sinceNearer}}, {"moves", m_moves}};
}

bool TideRetreat::load(const nlohmann::ordered_json& data) {
    const auto three = [&](const char* key, vec3& out) {
        if (!data.contains(key) || !data[key].is_array() || data[key].size() != 3) return false;
        for (int i = 0; i < 3; ++i) {
            const auto& n = data[key][static_cast<size_t>(i)];
            if (!n.is_number() || !std::isfinite(n.get<float>())) return false;
            out[i] = n.get<float>();
        }
        return true;
    };
    vec3 goal, post, since;
    if (!data.is_object() || !three("goal", goal) || !three("post", post) || !three("since", since)) return false;
    if (!data.contains("state") || !data["state"].is_string() || !data.contains("moves") || !data["moves"].is_number_integer()) return false;
    for (const State s : {State::Working, State::Leaving, State::Waiting, State::Stranded})
        if (data["state"].get<std::string>() == retreatName(s)) {
            m_state = s;
            m_goal = goal;
            m_post = post;
            m_sinceLook = since.x;
            m_nearest = since.y;
            m_sinceNearer = since.z;
            m_moves = data["moves"].get<int>();
            return true;
        }
    return false;
}

} // namespace wl
