#include "Smoke.h"
#include <algorithm>
#include <limits>

namespace wl {

// Bursts out and slows down towards its full size.
float Cloud::radius() const {
    if (age >= life) return 0.0f;
    const float u = grow > 0.0f ? math::saturate(age / grow) : 1.0f;
    return full * u * (2.0f - u);
}

void Smoke::add(const vec3& at, float width, float grow, float seconds) {
    if (width > 0.0f && seconds > 0.0f) m_clouds.push_back({at, 0.5f * width, std::max(grow, 0.0f), seconds, 0.0f});
}

void Smoke::step(float dt) {
    for (Cloud& c : m_clouds) c.age += dt;
    std::erase_if(m_clouds, [](const Cloud& c) { return c.age >= c.life; });
}

bool Smoke::blocks(const vec3& from, const vec3& to, float seesThrough) const {
    if (m_clouds.empty()) return false;
    const auto inside = [&](const Cloud& c) { return glm::length(to - c.at) < c.radius(); };
    if (glm::length(to - from) > seesThrough && std::any_of(m_clouds.begin(), m_clouds.end(), inside)) return true;
    return through(from, to) > seesThrough;
}

float Smoke::through(const vec3& from, const vec3& to) const {
    const float length = glm::length(to - from);
    if (m_clouds.empty() || length < 1.0e-4f) return 0.0f;
    const vec3 way = (to - from) / length;
    // Along the line from the near end: each time the next stretch of smoke that starts first and is not
    // behind us yet. No list to sort, because this is asked several times per robot per step.
    float gone = 0.0f, smoke = 0.0f;
    while (true) {
        float first = std::numeric_limits<float>::max(), last = 0.0f;
        for (const Cloud& c : m_clouds) {
            const float r = c.radius(), middle = glm::dot(c.at - from, way);
            const vec3 off = from + way * middle - c.at;
            const float left = r * r - glm::dot(off, off);
            if (left <= 0.0f) continue;
            const float half = std::sqrt(left), a = std::max(middle - half, 0.0f), b = std::min(middle + half, length);
            if (b <= a || b <= gone || a >= first) continue;
            first = a;
            last = b;
        }
        if (last <= gone) return smoke;
        smoke += last - std::max(first, gone);
        gone = last;
    }
}

} // namespace wl
