// The line gun in the simulation: what its hook does to a machine, and you on a line that hangs.
#include "Sim.h"
#include <algorithm>

namespace wl {

LineHands Sim::lineHands() const {
    LineHands h;
    static_cast<Hands&>(h) = hands();
    h.free = h.free && !m_gadgets.busy();
    h.feet = m_motor->feet();
    h.stands = m_motor->state() == MoveState::Ground && m_motor->waterDepth() < 0.7f;
    return h;
}

LineOn Sim::lineOn(const HitShape& shape) const {
    for (const auto& r : m_robots) {
        if (r->id() != shape.robot) continue;
        switch (r->holds(shape.part)) {
        case Robot::Hold::Plate: return LineOn::Plate;
        case Robot::Hold::Wheel: return r->tripsAgain() ? LineOn::Wheel : LineOn::Resting;
        case Robot::Hold::HeavyWheel: return LineOn::HeavyWheel;
        case Robot::Hold::Nothing: break;
        }
    }
    return LineOn::Slips;
}

LineAim Sim::lineAim() const {
    return m_line.aim(lineHands(), [this](const HitShape& s) { return lineOn(s); });
}

// Before the body moves: what the hands can't do now, and where a line has you.
void Sim::stepLineHands(PlayerInput& in, float dt) {
    m_lineUpBefore = m_lineUp;
    m_lineUp = math::clamp(m_lineUp + (m_line.busy() ? dt : -dt) * kLineUp / 0.24f, 0.0f, kLineUp);
    if (!m_gadgetsOn) return;
    if (m_line.busy()) {
        lineInput.cancel |= in.reloadPressed || in.selectWeapon >= 0 || in.cycleWeapon != 0;
        in.fireHeld = in.firePressed = in.reloadPressed = in.aim = false; // a change of gun goes on
    }
    if (m_line.pulling()) {
        in.sprint = false;
        in.walkOnly = true;
        if (const Robot* r = find(m_line.robot()); r && r->heavy()) { // it pulls too
            const vec3 to = m_line.hook() - m_motor->feet(), along(to.x, 0.0f, to.z);
            if (glm::length(along) > 3.0f) m_motor->drag(glm::normalize(along) * m_t.lineGun.drags);
        }
    }
    if (!m_line.riding()) {
        m_motor->letGo(); // only if it hangs: the line has come down
        return;
    }
    if (!alive() || in.jumpPressed || waterAt(m_motor->feet()) - m_motor->feet().y > 1.0f) {
        m_line.letGo();
        m_motor->letGo();
        in.jumpPressed = false;
        return;
    }
    const LineGun::Hanging h = m_line.stepRide(dt);
    if (h.arrived) {
        m_line.letGo();
        if (h.climbs && m_motor->climbOff(h.to, h.crouched)) emit(Fx::Climb, h.to);
        else m_motor->letGo();
        return;
    }
    m_motor->hangAt(h.feet, h.tucked);
    if (const auto* ride = m_line.riding(); ride->slides && ride->speed > 0.0f) m_hearing.make(Sound::Body, h.feet, m_t.lineGun.slideNoise * math::saturate(ride->speed / std::max(m_t.lineGun.slideSpeed, 0.1f)));
}

void Sim::stepLine(float dt) {
    const LineInput in = std::exchange(lineInput, LineInput{.held = lineInput.held});
    if (!m_gadgetsOn) return;
    if (in.held && !m_lineAsked && !m_line.has() && alive()) notice = "You have no line gun in your Tool slot";
    m_lineAsked = in.held;
    for (const LineEvent& e : m_line.step(in, lineHands(), [this](const HitShape& s) { return lineOn(s); }, dt)) {
        Robot* r = find(e.robot);
        if (*e.why) notice = e.why;
        switch (e.what) {
        case LineEvent::Fired:
            emit(Fx::LineFire, e.at, e.normal);
            m_hearing.make(Sound::Body, m_motor->feet(), m_t.lineGun.noise); // not a shot: it is no fight
            break;
        case LineEvent::Holds:
            emit(Fx::LineHit, e.at, e.normal);
            if (r) r->feels(m_context);
            break;
        case LineEvent::Stripped:
            emit(Fx::LineTear, e.at, e.normal);
            if (r && !r->dead()) struck(*r, e.entity, e.part, r->stripDamage(e.part), e.at, -e.normal);
            break;
        case LineEvent::Tripped:
            emit(Fx::LineHit, e.at, e.normal);
            if (r) r->trip(m_context, m_t.lineGun.tripTime, m_t.lineGun.tripRest);
            break;
        case LineEvent::Fixed: emit(Fx::LineHit, e.at, e.normal); break;
        case LineEvent::Loose:
        case LineEvent::Missed:
        case LineEvent::Down: emit(Fx::LineLoose, e.at, e.normal); break;
        }
    }
}

// The use key, where a line has something for it: its end takes you, and on the way you turn round.
bool Sim::useLine() {
    if (m_line.riding()) {
        m_line.turnRound();
        return true;
    }
    const LineHands h = lineHands();
    if (!h.free || m_line.busy() || !m_line.take(h)) return false;
    emit(Fx::Climb, h.feet);
    return true;
}

} // namespace wl
