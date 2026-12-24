#include "RoomDaylight.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

constexpr float kCell = 1.9f;        // m between two points, about
constexpr float kOffWall = 0.35f;    // m that the outermost points stand in from the walls
constexpr int kRays = 72;            // from each point, all round
constexpr float kFar = 90.0f;        // m: what is not hit by then is open
constexpr float kGroundLight = 0.24f; // brightness of wet ground and walls outside, the sky's being 1
constexpr float kWalls = 0.42f;      // share of the light that walls inside throw back; lighter than they are, for all the bounces after the last
constexpr int kBounces = 3;

vec3 look(int i, float turn) {
    const float y = 1.0f - (2.0f * static_cast<float>(i) + 1.0f) / static_cast<float>(kRays);
    const float a = static_cast<float>(i) * 2.39996323f + turn, r = std::sqrt(1.0f - y * y);
    return {std::cos(a) * r, y, std::sin(a) * r};
}

} // namespace

RoomDaylight::RoomDaylight(const AABB& room) : m_room(room) {
    const vec3 size = room.max - room.min;
    for (int a = 0; a < 3; ++a) m_counts[a] = std::clamp(static_cast<int>(std::ceil(size[a] / kCell)) + 1, 2, Environment::kMaxRoomPoints[a]);
    m_points.resize(static_cast<size_t>(m_counts.x) * m_counts.y * m_counts.z);
}

vec3 RoomDaylight::place(int i) const {
    const vec3 inset = glm::min(vec3(kOffWall), (m_room.max - m_room.min) * 0.25f);
    const vec3 share = vec3(ivec3(i % m_counts.x, i / m_counts.x % m_counts.y, i / (m_counts.x * m_counts.y))) / vec3(m_counts - 1);
    return glm::mix(m_room.min + inset, m_room.max - inset, share);
}

vec2 RoomDaylight::seen(const std::vector<Point>& grid, const vec3& at, const vec3& normal) const {
    const vec3 g = glm::clamp((at - m_room.min) / (m_room.max - m_room.min), 0.0f, 1.0f) * vec3(m_counts - 1);
    const ivec3 base = glm::min(ivec3(g), m_counts - 2);
    const vec3 f = g - vec3(base);
    float light = 0.0f, known = 0.0f;
    for (int c = 0; c < 8; ++c) {
        const ivec3 o(c & 1, (c >> 1) & 1, c >> 2), p = base + o;
        const Point& q = grid[static_cast<size_t>((p.z * m_counts.y + p.y) * m_counts.x + p.x)];
        if (q.solid) continue;
        const float w = (o.x ? f.x : 1.0f - f.x) * (o.y ? f.y : 1.0f - f.y) * (o.z ? f.z : 1.0f - f.z);
        light += w * std::max(q.sum + 2.0f * glm::dot(q.side, normal), 0.05f * q.sum);
        known += w;
    }
    return {light, known};
}

bool RoomDaylight::work(PhysicsWorld& physics, int rays) {
    if (light) return true;
    const int points = static_cast<int>(m_points.size());
    const AABB near{m_room.min - 0.4f, m_room.max + 0.4f};
    for (int left = rays > 0 ? rays : INT32_MAX; m_next < points && left > 0; ++m_next, left -= kRays) {
        Point& p = m_points[static_cast<size_t>(m_next)];
        const vec3 from = place(m_next);
        const float turn = glm::fract(static_cast<float>(m_next) * 0.618034f) * math::kTau;
        int inside = 0;
        for (int i = 0; i < kRays; ++i) {
            const vec3 d = look(i, turn);
            const RayHit hit = physics.raycast(Ray{from, d}, kFar, kLayerWorld);
            float bright;
            if (!hit) bright = d.y > 0.0f ? 1.0f : kGroundLight;
            else if (hit.distance < 0.01f) {
                ++inside;
                continue;
            } else if (near.contains(hit.point)) {
                m_bounces.push_back({static_cast<u32>(m_next), hit.point, d, hit.normal});
                continue;
            } else bright = kGroundLight * (0.55f + 0.45f * std::max(hit.normal.y, 0.0f));
            p.sum += bright / static_cast<float>(kRays);
            p.side += d * bright / static_cast<float>(kRays);
        }
        p.solid = inside > kRays / 3;
    }
    if (m_next < points) return false;
    finish();
    return true;
}

void RoomDaylight::finish() {
    // What the walls throw back, and again.
    const std::vector<Point> direct = m_points;
    for (int n = 0; n < kBounces; ++n) {
        std::vector<Point> next = direct;
        for (const Bounce& b : m_bounces) {
            const vec2 there = seen(m_points, b.at + b.normal * 0.3f, b.normal);
            const float bright = there.y > 0.0f ? kWalls * there.x / there.y / static_cast<float>(kRays) : 0.0f;
            next[b.point].sum += bright;
            next[b.point].side += b.direction * bright;
        }
        m_points = std::move(next);
    }
    // A little smoothing hides that the rays are few; points in walls take what is round them.
    const auto at = [&](ivec3 p) -> const Point& { return m_points[static_cast<size_t>((p.z * m_counts.y + p.y) * m_counts.x + p.x)]; };
    auto out = std::make_shared<Environment::RoomDaylight>();
    out->counts = m_counts;
    out->points.reserve(m_points.size() * 4);
    for (int z = 0; z < m_counts.z; ++z)
        for (int y = 0; y < m_counts.y; ++y)
            for (int x = 0; x < m_counts.x; ++x) {
                float sum = 0.0f, weight = 0.0f;
                vec3 side(0.0f);
                for (int c = 0; c < 27; ++c) {
                    const ivec3 o(c % 3 - 1, c / 3 % 3 - 1, c / 9 - 1), p = ivec3(x, y, z) + o;
                    if (glm::any(glm::lessThan(p, ivec3(0))) || glm::any(glm::greaterThanEqual(p, m_counts)) || at(p).solid) continue;
                    const float w = 1.0f / static_cast<float>(1 << (2 * (std::abs(o.x) + std::abs(o.y) + std::abs(o.z))));
                    sum += w * at(p).sum;
                    side += w * at(p).side;
                    weight += w;
                }
                if (weight > 0.0f) sum /= weight, side /= weight;
                const vec3 way = sum > 1.0e-5f ? glm::clamp(side / sum, -1.0f, 1.0f) : vec3(0.0f);
                for (int a = 0; a < 3; ++a) out->points.push_back(static_cast<u8>(std::lround((way[a] * 0.5f + 0.5f) * 255.0f)));
                out->points.push_back(static_cast<u8>(std::lround(std::sqrt(math::saturate(sum)) * 255.0f)));
            }
    light = std::move(out);
    m_points = {};
    m_bounces = {};
}

} // namespace wl
