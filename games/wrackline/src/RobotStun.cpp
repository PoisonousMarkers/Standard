// What the pulse of an emitter does to a machine, all kinds in one place. It breaks off what it was doing to you. Then a
// small one stands still for a moment and a bigger one does everything slower: its whole mind and body get less time
// than there is. After that it minds no other pulse for a while (GadgetTuning.h has the numbers).
//
//   stands still   Lark (it hangs there and sinks a little), Picker, Lurcher, Urchin
//   slow           Drover, Bulwark, Locker, Skua, Rookery and its drones, Heron, Mantlet, Bailiff, Gannet, Conger.
//                  Those of them that fly would fall out of the sky if they stood still.
//   nothing        the Gantry: fourteen metres of it are too much for one emitter. And what is no machine with a mind
//                  of its own: the boards, the plate on the rack and the still Drover of the firing lane.
// One that is falling or dead already goes on with that.
#include "Machine.h"
#include "Tide.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kEases = 5.0f;   // a second, PLACEHOLDER: how fast its pace changes
constexpr float kStandsBelow = 0.08f; // slower than this it stands
constexpr float kSparks = 0.3f;  // s from one spark to the next, PLACEHOLDER
constexpr float kSinks = 0.5f;   // m/s, PLACEHOLDER: a Lark that has stopped
constexpr float kSinksTo = 1.5f; // m over the ground
} // namespace

bool Robot::stops(RobotKind k) { return k == RobotKind::Lark || k == RobotKind::Picker || k == RobotKind::Lurcher || k == RobotKind::Urchin; }

bool Robot::minds(RobotKind k) {
    return k != RobotKind::Gantry && k != RobotKind::Board && k != RobotKind::RackPlate && k != RobotKind::Dummy;
}

bool Robot::stun(RobotContext& c) {
    const GadgetTuning& t = c.tuning->gadgets;
    const bool falls = m_machine ? m_machine->plunges(*this) : m_kind == RobotKind::Lark && m_crippled;
    if (m_dead || falls || !minds(m_kind) || m_stun.rest > 0.0f) return false;
    breaksOff(c);
    m_warn = m_charge = 0.0f;
    m_shotsLeft = 0;
    m_railLocked = false;
    if (m_kind == RobotKind::Lark && m_pass != Pass::Circle) {
        larkPass(Pass::Circle);
        m_sinceDive = 0.0f;
    }
    m_stun.left = stops(m_kind) ? t.stunStops : t.stunSlows;
    m_stun.rest = std::max(t.stunRest, m_stun.left);
    m_stun.spark = 0.0f;
    return true;
}

float Robot::stunStep(RobotContext& c, float dt) {
    const GadgetTuning& t = c.tuning->gadgets;
    const bool on = m_stun.left > 0.0f, still = stops(m_kind);
    m_stun.left = std::max(m_stun.left - dt, 0.0f);
    m_stun.rest = std::max(m_stun.rest - dt, 0.0f);
    if (m_crippled && (m_kind == RobotKind::Lark || (m_machine && m_machine->plunges(*this)))) { // shot down in the middle of it
        m_stun.left = 0.0f;
        m_stun.pace = 1.0f;
        return dt;
    }
    const float to = !on ? 1.0f : still ? 0.0f : t.stunPace;
    m_stun.pace += math::clamp(to - m_stun.pace, -kEases * dt, kEases * dt);
    if (m_stun.rest <= 0.0f) m_stun.pace = 1.0f;
    if (on && (m_stun.spark -= dt) <= 0.0f && !m_pieces.empty()) { // here and there on it
        m_stun.spark = kSparks;
        const Piece& p = m_pieces[static_cast<size_t>(m_stun.left * 37.0f) % m_pieces.size()];
        if (c.world->valid(p.entity)) {
            const vec3 at(c.world->worldMatrix(p.entity)[3]), out = at - m_position + vec3(0, 0.01f, 0);
            emit(c, Fx::StunSpark, at, glm::normalize(out));
        }
    }
    if (m_stun.pace >= kStandsBelow) return dt * m_stun.pace;

    // It stands: nothing of its own runs on, but the lamp flickers.
    status(c, color::hex(0xcfe2ff), std::fmod(m_stun.left, 0.31f) < 0.07f ? 5.0f : 0.0f);
    halt();
    if (m_kind == RobotKind::Lark) {
        const float lowest = std::max(c.groundAt(m_position, 0.0f), c.water()) + kSinksTo;
        m_velocity = vec3(0.0f, m_position.y > lowest ? -kSinks : 0.0f, 0.0f);
        m_position += m_velocity * dt;
        larkPose(c, dt);
    }
    return 0.0f;
}

} // namespace wl
