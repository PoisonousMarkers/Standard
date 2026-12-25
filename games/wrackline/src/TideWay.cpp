#include "TideWay.h"
#include <algorithm>
#include <queue>

namespace wl {

namespace {
constexpr int kSide = 361;
constexpr float kStep = TideGround::kSize / static_cast<float>(kSide - 1); // 2.5 m
constexpr float kSwimDepth = 1.2f; // as PlayerMotor.cpp has it
} // namespace

TideWay::TideWay(const Creeks& creeks, const MovementTuning& move) : m_height(static_cast<size_t>(kSide) * kSide), m_move(move) {
    for (int i = 0; i < kSide * kSide; ++i) {
        const vec3 p = at(i);
        m_height[static_cast<size_t>(i)] = TideGround::height(p.x, p.z, creeks);
    }
}

vec3 TideWay::at(int n) const {
    return {static_cast<float>(n % kSide) * kStep - 0.5f * TideGround::kSize, m_height[static_cast<size_t>(n)], static_cast<float>(n / kSide) * kStep - 0.5f * TideGround::kSize};
}

int TideWay::node(const vec3& p) const {
    const auto index = [](float v) { return std::clamp(static_cast<int>(std::lround((v + 0.5f * TideGround::kSize) / kStep)), 0, kSide - 1); };
    return index(p.z) * kSide + index(p.x);
}

// The steps of PlayerMotor, for `carried` up to 15 kg and a little less with more.
float TideWay::speedIn(float water) const {
    const float load = m_move.carried <= 15.0f ? 1.0f : math::lerp(1.0f, 0.88f, math::saturate((m_move.carried - 15.0f) / 15.0f));
    if (water > kSwimDepth) return m_move.swimSpeed;
    return m_move.jogSpeed * load * (water > 0.7f ? m_move.deepWadeSpeed : water > 0.3f ? m_move.wadeSpeed : 1.0f);
}

WayHome TideWay::home(const vec3& from, double leave, const TideChart& tide, bool swim) const {
    constexpr int kWays[][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}, {2, 1}, {1, 2}, {2, -1}, {1, -2}};
    const int start = node(from), goal = node(TideGround::home());
    std::vector<float> best(m_height.size(), TideChart::kNever);
    std::vector<int> before(m_height.size(), -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    best[static_cast<size_t>(start)] = 0.0f;
    open.push({0.0f, start});
    while (!open.empty()) {
        const auto [t, n] = open.top();
        open.pop();
        if (t > best[static_cast<size_t>(n)]) continue;
        if (n == goal) break;
        const float water = tide.height(leave + static_cast<double>(t));
        const int x = n % kSide, z = n / kSide;
        for (const auto& way : kWays)
            for (const int sign : {1, -1}) {
                const int nx = x + sign * way[0], nz = z + sign * way[1];
                if (nx < 0 || nz < 0 || nx >= kSide || nz >= kSide) continue;
                const int m = nz * kSide + nx;
                const float rise = m_height[static_cast<size_t>(m)] - m_height[static_cast<size_t>(n)];
                const float deep = water - std::min(m_height[static_cast<size_t>(m)], m_height[static_cast<size_t>(n)]);
                if (!swim && deep > kSwimDepth) continue;
                const float across = kStep * std::sqrt(static_cast<float>(way[0] * way[0] + way[1] * way[1]));
                const float arrive = t + std::sqrt(across * across + rise * rise) / speedIn(deep);
                if (arrive >= best[static_cast<size_t>(m)]) continue;
                best[static_cast<size_t>(m)] = arrive;
                before[static_cast<size_t>(m)] = n;
                open.push({arrive, m});
            }
    }
    WayHome way;
    if (best[static_cast<size_t>(goal)] == TideChart::kNever) return way;
    way.arrives = true;
    way.seconds = best[static_cast<size_t>(goal)];
    for (int n = goal; n >= 0; n = before[static_cast<size_t>(n)]) {
        way.path.push_back(at(n));
        way.deepest = std::max(way.deepest, tide.height(leave + static_cast<double>(best[static_cast<size_t>(n)])) - m_height[static_cast<size_t>(n)]);
    }
    std::reverse(way.path.begin(), way.path.end());
    for (size_t i = 1; i < way.path.size(); ++i) way.metres += glm::length(way.path[i] - way.path[i - 1]);
    return way;
}

float TideWay::deepestOn(const std::vector<vec3>& path, double leave, const TideChart& tide) const {
    float deepest = 0.0f;
    double t = leave;
    for (size_t i = 0; i < path.size(); ++i) {
        const float deep = tide.height(t) - path[i].y;
        deepest = std::max(deepest, deep);
        if (i + 1 < path.size()) t += static_cast<double>(glm::length(path[i + 1] - path[i]) / speedIn(deep));
    }
    return deepest;
}

std::optional<double> TideWay::lastCall(const vec3& start, double from, const TideChart& tide, bool swim) const {
    if (!home(start, from, tide, swim).arrives) return std::nullopt;
    double good = from, bad = tide.length();
    while (bad - good > 2.0) {
        const double middle = 0.5 * (good + bad);
        (home(start, middle, tide, swim).arrives ? good : bad) = middle;
    }
    return good;
}

} // namespace wl
