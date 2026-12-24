// What the line gun does to a machine: a plate that is pulled off comes off as if it had been shot off, and
// one that is caught by a wheel falls over it.
#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
// Placeholders, all of them only how it looks.
constexpr float kFalls = 0.28f;  // s until it lies
constexpr float kGetsUp = 0.6f;  // s of its time on the ground in which it gets up again
constexpr float kLevel = 0.85f;  // it does not lie quite level: how far the other legs give way
const vec3 kLamp = color::hex(0xffa040);
} // namespace

Robot::Hold Robot::holds(int part) const {
    if (m_dead || part < 0 || part >= static_cast<int>(m_body.parts.size()) || lost(part)) return Hold::Nothing;
    if (m_body.parts[static_cast<size_t>(part)].kind == PartKind::Plate) return Hold::Plate;
    if (m_gantry || std::find(m_wheelParts.begin(), m_wheelParts.end(), part) == m_wheelParts.end()) return Hold::Nothing;
    return m_kind == RobotKind::Drover || m_kind == RobotKind::Picker || m_kind == RobotKind::Dummy ? Hold::Wheel : Hold::HeavyWheel;
}

float Robot::stripDamage(int part) const {
    if (holds(part) != Hold::Plate) return 0.0f;
    const BodyPart& p = m_body.parts[static_cast<size_t>(part)];
    const auto tiles = std::count_if(m_tiles.begin(), m_tiles.end(), [&](const Tile& t) { return t.part == part; });
    constexpr float kSure = 0.01f;
    if (tiles <= 1) return p.health + kSure;
    // As much as leaves one fewer (bulwarkSheds).
    const float all = static_cast<float>(m_tilesOf[static_cast<size_t>(part)]);
    return std::max(p.health - p.maxHealth * static_cast<float>(tiles - 1) / all, 0.0f) + kSure;
}

void Robot::feels(RobotContext& c) {
    if (m_dead || m_mood == Mood::Hostile) return;
    if (m_kind == RobotKind::Picker) {
        m_lastSeen = c.player.feet;
        setMood(c, Mood::Hostile);
        pickerDoes(Rush::Weave);
    } else if (m_kind == RobotKind::Lark && !m_crippled && (m_mood == Mood::Working || m_mood == Mood::Curious)) {
        larkStarts(c);
    } else if (m_kind == RobotKind::Drover || m_kind == RobotKind::Bulwark || m_locker || m_gantry || m_machine) {
        m_lastSeen = c.player.feet;
        setMood(c, exposure(c, 360.0f, 200.0f) > 0.0f ? Mood::Hostile : Mood::Searching);
    }
}

bool Robot::trip(RobotContext& c, float seconds, float rest) {
    if (m_dead || !m_chassis || !tripsAgain() || seconds <= 0.0f) return false;
    if (m_kind != RobotKind::Drover && m_kind != RobotKind::Picker && m_kind != RobotKind::Dummy) return false;
    feels(c);
    breaksOff(c);
    m_warn = 0.0f;
    m_shotsLeft = 0;
    m_lies = seconds;
    m_tripRest = rest;
    m_chassis->kick(-1.6f, m_id % 2 ? 0.8f : -0.8f, 0.0f); // over its nose
    emit(c, Fx::RobotFall, m_position);
    return true;
}

// A leg that has given way does not come up again by itself: one that is shot where it lies stays down.
void Robot::buckles(size_t leg, float amount) { m_chassis->buckle(leg, std::max(m_chassis->legs()[leg].buckle, amount)); }

void Robot::stepLies(RobotContext& c, float dt) {
    m_clock += dt;
    m_lies = std::max(m_lies - dt, 0.0f);
    halt();
    for (size_t i = 0; i < m_chassis->legs().size(); ++i) {
        const float most = i % 3 == 0 ? 1.0f : kLevel, now = m_chassis->legs()[i].buckle;
        m_chassis->buckle(i, m_lies < kGetsUp ? std::min(now, most * m_lies / kGetsUp) : std::min(now + dt / kFalls, most));
    }
    m_louvreTime = 0.1f; // the radiator behind them is bare; a Picker's battery always is
    status(c, kLamp, std::fmod(m_clock, 0.24f) < 0.12f ? 5.0f : 0.5f);
    if (m_kind == RobotKind::Picker) pickerPose(c, dt);
    else droverPose(c, dt);
}

} // namespace wl
