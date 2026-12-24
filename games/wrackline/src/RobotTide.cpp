// What robots know of the coast: the slope they stand on, and the sea. When water reaches the hull
// of one that drives, it leaves for high ground, whatever it was doing, waits there until its post
// is dry again, and goes back to its round. TideRetreat.h decides that; this is how a robot does it.
#include "Gantry.h"
#include "Locker.h"
#include "Machine.h"
#include <algorithm>

namespace wl {

namespace {
// PLACEHOLDERS, the design has no numbers for these:
constexpr float kHolds = 6.0f;  // m from its place on high ground it still goes, to fight
constexpr float kSpares = 0.25f; // m: it does not drive into water that comes closer to its hull than this

float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
} // namespace

// --- The ground -----------------------------------------------------------------------------

float RobotContext::groundAt(const vec3& p, float otherwise) const {
    if (ground) return ground(p);
    if (!tide) return otherwise; // the yard: level, and nobody asks
    constexpr float kTop = 100.0f, kDeep = 200.0f;
    const std::vector<RayHit> all = physics->raycastAll(Ray{{p.x, kTop, p.z}, vec3(0, -1, 0)}, kTop + kDeep, kLayerWorld);
    float lowest = 1.0e9f;
    for (const RayHit& hit : all) lowest = std::min(lowest, hit.point.y);
    return all.empty() ? otherwise : std::round(lowest * 1000.0f) / 1000.0f; // to the millimetre: level ground is quite level
}

vec3 RobotContext::onSlope(const vec3& p, const vec3& from) const {
    if (p.x == from.x && p.z == from.z) return p;
    constexpr float kNone = -1.0e9f;
    const float here = groundAt(from, kNone), there = groundAt(p, kNone);
    if (here == kNone || there == kNone) return p;
    // Steeper than any hill: that is the top of a wall.
    const float rise = there - here;
    return std::abs(rise) > 0.7f * flatDistance(p, from) ? p : vec3(p.x, p.y + rise, p.z);
}

// --- The tide -------------------------------------------------------------------------------

bool Robot::retreats() const { return (m_chassis && m_kind != RobotKind::Dummy) || (m_machine && m_machine->hull() > 0.0f); }

float Robot::hullHeight() const {
    if (m_machine) return m_machine->hull();
    switch (m_kind) {
    case RobotKind::Picker: return kPickerHull;
    case RobotKind::Bulwark: return kBulwarkHull;
    case RobotKind::Locker: return Locker::kHull;
    default: return kDroverHull;
    }
}

TideRetreat::State Robot::tideState() const {
    const TideRetreat::State s = m_tide.state();
    // It would leave, if it still could.
    return s == TideRetreat::State::Leaving && m_kind == RobotKind::Bulwark && !bulwarkDrives() ? TideRetreat::State::Stranded : s;
}

TideRetreat::State Robot::stepTide(RobotContext& c, float dt) {
    using State = TideRetreat::State;
    if (!c.tide || !retreats()) return State::Working;
    if (const float early = c.tuning->robots.leavesEarly; early != m_tide.numbers().early) { // turned while the game runs
        RetreatNumbers n = m_tide.numbers();
        n.early = early;
        TideRetreat next(n);
        next.load(m_tide.save());
        m_tide = next;
    }
    std::vector<vec3> others;
    for (const RobotContext::Taken& t : c.taken)
        if (t.robot != m_id) others.push_back(t.at);
    const State before = m_tide.state(), now = m_tide.step(m_position, *c.tide, *c.nav, others, dt);
    const auto mine = std::find_if(c.taken.begin(), c.taken.end(), [&](const RobotContext::Taken& t) { return t.robot == m_id; });
    if (mine == c.taken.end()) c.taken.push_back({m_id, m_tide.goal()});
    else mine->at = m_tide.goal();
    if (now == State::Leaving && before != now) breaksOff(c);
    m_wet = c.water();
    if (const float early = m_tide.numbers().early; early > 0.0f) m_wet = std::max(m_wet, c.tide->chart().height(c.tide->time() + early));
    if (m_chassis) m_chassis->wade(now == State::Leaving ? -1.0e9f : m_wet - hullHeight() + kSpares);
    return tideState();
}

void Robot::breaksOff(RobotContext& c) {
    m_dashing = m_moving = m_ramming = false;
    m_ramWarn = m_ramRest = 0.0f;
    m_searchStop = 0;
    if (m_kind == RobotKind::Bulwark || m_kind == RobotKind::Picker) m_warn = 0.0f; // they stand still to fire
    if (m_kind == RobotKind::Picker) pickerDoes(Rush::Weave);
    if (m_locker) m_locker->breaksOff(*this, c);
    if (m_machine) m_machine->breaksOff(*this, c);
    halt();
}

vec3 Robot::within(RobotContext& c, const vec3& p, float inside, const vec3& from) const {
    if (stranded()) return m_position;
    vec3 q = range(c).clamp(p, inside);
    if (waits()) {
        const vec3& at = m_tide.goal(); // its home may be somewhere else altogether
        q = {math::clamp(p.x, at.x - kHolds, at.x + kHolds), p.y, math::clamp(p.z, at.z - kHolds, at.z + kHolds)};
    }
    return c.onSlope(q, from);
}

void Robot::nextStop(RobotContext& c) {
    const float lowest = c.tide ? m_wet - hullHeight() + kSpares : -1.0e9f;
    for (size_t i = 0; i < m_route.size(); ++i) {
        m_leg = (m_leg + 1) % m_route.size();
        if (m_route[m_leg].y >= lowest) return;
    }
    if (!m_route.empty()) m_leg = (m_leg + 1) % m_route.size(); // all of them: it will have to leave soon
}

void Robot::startWithTide(RobotContext& c) {
    if (m_gantry) m_gantry->startWithTide(*this, c); // it does the opposite
    Navigation* nav = c.navFor(m_kind);
    if (!c.tide || !nav || m_dead || !retreats()) return;
    std::vector<vec3> others;
    for (const RobotContext::Taken& t : c.taken)
        if (t.robot != m_id) others.push_back(t.at);
    // It left before its ground went under.
    const float level = nav->floodLevel();
    nav->setFloodLevel(-1.0e30f);
    TideRetreat rule(m_tide.numbers());
    if (rule.step(m_position, *c.tide, *nav, others, 0.0f) == TideRetreat::State::Leaving) {
        m_position = rule.goal();
        m_tide = rule;
        c.taken.push_back({m_id, m_tide.goal()});
        poseNow(c);
        c.physics->sync();
    }
    nav->setFloodLevel(level);
}

} // namespace wl
