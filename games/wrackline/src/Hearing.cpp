#include "Hearing.h"
#include <algorithm>

namespace wl {

const char* soundName(Sound) { return ""; }
void Hearing::clear() { m_next.clear(), m_now.clear(); }
float Hearing::distance(Sound) const { return 0.0f; }
float Hearing::length(Sound) const { return 0.0f; }
void Hearing::make(Sound kind, const vec3& at, float metres) { m_next.push_back({at, metres, kind == Sound::Gunfire, kind}); }
int Hearing::start(Sound, const vec3&, float) { return 0; }
void Hearing::stop(int) {}
bool Hearing::sounding(int) const { return false; }
void Hearing::broke(const vec3&) {}
void Hearing::step(RobotContext&, const Robots&, const std::function<bool(const Robot&)>&, float) {
    m_now = std::move(m_next);
    m_next.clear();
}
std::vector<Noise> Hearing::heardBy(const Robot&) const { return m_now; }
float Hearing::loudest() const {
    float most = 0.0f;
    for (const Noise& n : m_now) most = std::max(most, n.radius);
    return most;
}
bool Robot::attend(RobotContext&, const vec3&, float) { return false; }
bool Robot::hears() const { return false; }

} // namespace wl
