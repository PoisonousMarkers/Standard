#include "Search.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
// PLACEHOLDERS, the design has no numbers for these:
constexpr float kRuns = 4.5f;   // m/s you may have run since
constexpr float kApart = 5.0f;  // m between two places
constexpr float kHead = 0.9f;   // m over the ground: someone who crouches there

float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
vec3 up(const vec3& p) { return p + vec3(0.0f, kHead, 0.0f); }
} // namespace

void Search::begin(const Ask& ask, std::mt19937& rng) {
    const std::vector<Spot> before = ask.again ? m_spots : std::vector<Spot>{};
    m_spots.clear();
    m_going = -1;
    if (!ask.again) m_spots.push_back({ask.stands ? ask.stands(ask.lost).value_or(ask.lost) : ask.lost});
    if (!ask.stands || !ask.clear) return;

    const float ran = glm::length(flat(ask.way));
    const vec3 way = ran > 0.8f ? flat(ask.way) / ran : vec3(0.0f);
    const float far = math::clamp(5.0f + kRuns * ask.since, 7.0f, std::max(ask.reach, 7.0f));
    struct Guess {
        vec3 at;
        float score;
    };
    std::vector<Guess> all;
    const float turned = std::uniform_real_distribution<float>(0.0f, math::kTau)(rng);
    constexpr int kRound = 12;
    for (int ring = 1; ring <= 4; ++ring) {
        const float r = far * static_cast<float>(ring) / 4.0f;
        for (int i = 0; i < kRound; ++i) {
            const float a = turned + math::kTau * (static_cast<float>(i) + 0.5f * static_cast<float>(ring % 2)) / static_cast<float>(kRound);
            const vec3 to(std::cos(a), 0.0f, std::sin(a));
            const auto on = ask.stands(ask.lost + to * r);
            if (!on || flatDistance(*on, ask.lost) < 2.5f) continue;
            if (std::any_of(before.begin(), before.end(), [&](const Spot& s) { return flatDistance(s.at, *on) < kApart; })) continue;
            float score = -0.6f * flatDistance(*on, ask.lost) / far;
            if (!ask.clear(ask.from, up(*on))) score += 2.0f;               // it would see you there
            score += 2.0f * glm::dot(glm::normalize(flat(*on - ask.lost)), way); // that is where you went
            int walls = 0;                                                  // something to sit behind
            for (int k = 0; k < 6; ++k) {
                const float b = math::kTau * static_cast<float>(k) / 6.0f;
                walls += !ask.clear(up(*on), up(*on) + vec3(std::cos(b), 0.0f, std::sin(b)) * 1.8f);
            }
            score += 0.5f * static_cast<float>(std::min(walls, 4));
            for (const Mate& m : ask.crew)                                  // another one looks there
                if (m.id != ask.id && !m.dead && m.searches && std::min(flatDistance(m.at, *on), flatDistance(m.goal, *on)) < 1.2f * kApart) score -= 2.5f;
            all.push_back({*on, score});
        }
    }
    while (static_cast<int>(m_spots.size()) < std::min(ask.most, static_cast<int>(kMost)) && !all.empty()) {
        const auto best = std::max_element(all.begin(), all.end(), [](const Guess& a, const Guess& b) { return a.score < b.score; });
        const vec3 at = best->at;
        if (best->score < -1.5f) break;
        m_spots.push_back({at});
        std::erase_if(all, [&](const Guess& g) { return flatDistance(g.at, at) < kApart; });
        for (Guess& g : all)
            if (flatDistance(g.at, at) < 2.0f * kApart && ask.clear(up(at), up(g.at))) g.score -= 1.0f; // seen from there anyway
    }
}

const Search::Spot* Search::next(const vec3& from) {
    if (m_going >= 0 && m_going < static_cast<int>(m_spots.size()) && !m_spots[static_cast<size_t>(m_going)].done) return &m_spots[static_cast<size_t>(m_going)];
    m_going = -1;
    float least = 1.0e9f;
    for (size_t i = 0; i < m_spots.size(); ++i) {
        const float cost = i == 0 ? -1.0f : flatDistance(m_spots[i].at, from) + 3.0f * static_cast<float>(i);
        if (!m_spots[i].done && cost < least) least = cost, m_going = static_cast<int>(i);
    }
    return m_going < 0 ? nullptr : &m_spots[static_cast<size_t>(m_going)];
}

void Search::done() {
    if (m_going >= 0 && m_going < static_cast<int>(m_spots.size())) m_spots[static_cast<size_t>(m_going)].done = true;
    m_going = -1;
}

void Search::sees(const vec3& eye, const vec3& facing, float cone, float range, const std::function<bool(const vec3&, const vec3&)>& clear) {
    const float edge = std::cos(math::radians(0.5f * cone));
    for (size_t i = 1; i < m_spots.size(); ++i) { // where it lost you it goes itself
        Spot& s = m_spots[i];
        if (s.done) continue;
        const vec3 to = flat(s.at - eye);
        const float d = glm::length(to);
        if (d > range || (d > 0.5f && glm::dot(to / d, facing) < edge)) continue;
        s.done = clear(eye, up(s.at));
    }
}

Json Search::save() const {
    Json j = Json::object();
    j["going"] = m_going;
    j["spots"] = Json::array();
    for (const Spot& s : m_spots) j["spots"].push_back({{"at", writePlace(s.at)}, {"done", s.done}});
    return j;
}

bool Search::load(const Json& j) {
    if (!j.is_object() || !j.contains("spots") || !j["spots"].is_array() || j["spots"].size() > kMost) return false;
    Search n;
    FieldReader r{j, true};
    r("going", n.m_going, -1, static_cast<int>(kMost));
    if (!r.ok) return false;
    for (const Json& one : j["spots"]) {
        Spot s;
        FieldReader f{one, true};
        f("at", s.at);
        f("done", s.done);
        if (!f.ok) return false;
        n.m_spots.push_back(s);
    }
    *this = std::move(n);
    return true;
}

} // namespace wl
