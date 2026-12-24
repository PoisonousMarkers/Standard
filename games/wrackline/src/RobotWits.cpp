// What every robot does with what it knows: it remembers which way you went, looks for you where you could be,
// chooses its ground with the others in mind, and takes cover from what it can't get at. Search.h, Places.h and
// Crew.h do the thinking and know no robot; this is where the robots ask them.
#include "Gantry.h"
#include "Locker.h"
#include "Machine.h"
#include "Places.h"
#include <algorithm>

namespace wl {

namespace {
// PLACEHOLDERS, the design has no numbers for these:
constexpr float kFollows = 1.2f;   // s it thinks you went on the way you went
constexpr float kStops = 1.3f;     // s it looks round at a place
constexpr float kLooksFar = 16.0f, kLooksWide = 100.0f; // m and degrees in which it can tell that nobody is at a place
constexpr float kRemembers = 25.0f; // s it is quicker to notice you after a search
constexpr float kDucks = 4.0f;     // s it stays behind something
constexpr float kTurnsBack = 8.0f; // s in which it draws back to its area
constexpr float kBeyond = 6.0f;    // m over what its gun reaches

float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
} // namespace

Mate Robot::mate() const {
    Mate m;
    m.id = m_id;
    m.at = m_position;
    const Chassis* on = drives();
    m.goal = on && on->going() ? on->target() : m_position;
    m.velocity = on ? yawForward(m_yaw) * on->speed() : m_velocity;
    m.dead = m_dead;
    if (on && !m_dead) m.wants = on->wants(), m.held = on->held();
    if (m_dead) m.velocity = vec3(0.0f);
    m.fights = m_mood == Mood::Hostile;
    m.searches = m_mood == Mood::Searching;
    m.flies = !m_dead && (m_kind == RobotKind::Lark || (m_machine && m_machine->aloft(*this)));
    switch (m_kind) {
    case RobotKind::Bulwark: m.radius = 1.75f, m.weight = 8.0f, m.height = 2.3f; break;
    case RobotKind::Drover:
    case RobotKind::Dummy: m.radius = 1.05f, m.weight = 3.0f, m.height = 1.4f; break;
    case RobotKind::Locker: m.radius = 0.8f, m.weight = 2.0f, m.height = 1.0f; break;
    case RobotKind::Picker: m.radius = 0.5f, m.weight = 1.0f, m.height = 0.6f; break;
    case RobotKind::Lark: m.radius = 0.6f, m.weight = 0.5f, m.height = 0.5f; break;
    case RobotKind::Skua: m.radius = 1.5f, m.weight = 1.5f, m.height = 0.7f; break;
    case RobotKind::Rookery: m.radius = 1.8f, m.weight = 3.0f, m.height = 1.3f; break;
    case RobotKind::Heron: m.radius = m.flies ? 1.6f : 0.7f, m.weight = 2.0f, m.height = 2.0f; break; // its wings are out only in the air
    case RobotKind::Gannet: m.radius = 2.0f, m.weight = 2.0f, m.height = 0.8f; break;
    case RobotKind::Lurcher: m.radius = 0.7f, m.weight = 1.6f, m.height = 1.1f; break;
    case RobotKind::Mantlet: m.radius = 1.2f, m.weight = 7.0f, m.height = 1.7f; break;
    case RobotKind::Bailiff: m.radius = 0.9f, m.weight = 6.0f, m.height = 2.7f; break;
    case RobotKind::Urchin: m.radius = 0.65f, m.weight = 1.8f, m.height = 1.1f; break;
    case RobotKind::Conger: m.radius = 0.5f, m.weight = 1.4f, m.height = 0.5f; break; // its front: the rest of it follows
    default: m.radius = 0.0f, m.weight = 0.0f, m.height = 0.0f; break; // targets, and the Gantry: they go through between its legs
    }
    return m;
}

Zone Robot::range(const RobotContext& c) const {
    Zone z = m_home;
    if (c.chase > 0.0f && m_mood != Mood::Working) {
        // It goes back to what it guards in the end, unless you go on shooting at it.
        const float more = (m_kind == RobotKind::Bulwark ? 0.5f : 1.0f) * c.chase * math::saturate(m_wits.after / kTurnsBack);
        z.min -= vec2(more);
        z.max += vec2(more);
    }
    return z;
}

// --- Remembering ----------------------------------------------------------------------------

void Robot::saw(const RobotContext& c) {
    m_lastSeen = c.player.feet;
    m_wits.way = vec3(c.player.velocity.x, 0.0f, c.player.velocity.z);
    m_unseen = 0.0f;
}

vec3 Robot::guess(RobotContext& c) const {
    const float ran = glm::length(m_wits.way);
    if (ran < 0.8f || !c.nav->hasNavMesh()) return m_lastSeen;
    const vec3 there = m_lastSeen + m_wits.way * std::min(m_unseen, kFollows);
    const NavRayHit wall = c.nav->raycast(m_lastSeen, there);
    return wall ? wall.point : there;
}

std::function<std::optional<vec3>(const vec3&)> Robot::standsFor(RobotContext& c, float inside) const {
    return [this, &c, inside](const vec3& p) -> std::optional<vec3> {
        const vec3 q = within(c, p, inside, m_lastSeen);
        if (flatDistance(p, q) > 2.5f) return {}; // out of its range
        const auto on = c.nav->nearestPoint(q, vec3(1.5f, 3.0f, 1.5f));
        return on && (!c.tide || dry(*on)) ? on : std::nullopt;
    };
}

// --- Searching ------------------------------------------------------------------------------

void Robot::beginSearch(RobotContext& c, int places) {
    Search::Ask ask;
    ask.lost = within(c, guess(c), 1.2f, m_lastSeen); // out of its range: from as near as it may go
    ask.way = m_wits.way;
    ask.from = eye();
    ask.since = m_unseen;
    ask.again = m_wits.began && m_wits.search.begun();
    ask.most = m_wits.after > 0.0f ? places : 1; // after a long hunt it only goes where it lost you
    ask.id = m_id;
    ask.crew = c.crew;
    ask.stands = standsFor(c, 1.2f);
    ask.clear = [&c](const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.05f || !c.physics->raycast(Ray{a, (b - a) / length}, length, kLayerWorld);
    };
    m_wits.search.begin(ask, *c.rng);
    m_wits.began = true;
    m_wits.about = m_lastSeen;
    m_wits.stop = 0.0f;
    m_moving = false;
}

bool Robot::looksForYou(RobotContext& c, float dt, float speed, int places) {
    Wits& w = m_wits;
    w.searched += dt;
    // Whoever has been after you for long has had enough of it sooner.
    if (m_moodTime > c.tuning->robots.searchTime * (w.after > 0.0f ? 1.0f : 0.5f)) return false;
    if (!w.began) beginSearch(c, places);
    w.search.sees(eye(), facing(), kLooksWide, kLooksFar, [&c](const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.05f || !c.physics->raycast(Ray{a, (b - a) / length}, length, kLayerWorld);
    });
    if (w.stop > 0.0f) {
        w.stop -= dt;
        return true;
    }
    const Search::Spot* s = w.search.next(m_position);
    if (!s) {
        if (w.after <= 0.0f) { // it only waits there for a while
            w.stop = kStops;
            return true;
        }
        beginSearch(c, places); // further round
        s = w.search.next(m_position);
        if (!s) return false;
    }
    Chassis& on = *drives();
    const float pace = m_machine || m_kind == RobotKind::Picker ? speed : droverPace(c, speed);
    if (!m_moving || flatDistance(w.goal, s->at) > 0.5f) {
        w.goal = s->at;
        on.go(*c.nav, m_position, s->at, pace, false);
        m_moving = true;
        m_moveTime = 0.0f;
        return true;
    }
    m_moveTime += dt;
    if (arrived() && on.caught(m_position) && flatDistance(m_position, s->at) > 3.0f && m_moveTime < 9.0f) { // on a corner: once more
        on.go(*c.nav, m_position, s->at, pace, false);
        return true;
    }
    const float most = s == w.search.spots().data() ? 20.0f : 9.0f; // s; a shot can be far off
    if (flatDistance(m_position, s->at) < 1.6f || arrived() || m_moveTime > most || on.held() > 2.5f || (m_machine && on.atWater() && m_moveTime > 1.0f)) { // or as near as it comes, or as others or the water let it
        w.search.done();
        m_moving = false;
        w.stop = kStops;
        halt();
    }
    return true;
}

void Robot::givesUp(RobotContext& c) {
    if (m_mood == Mood::Searching) m_wits.wary = kRemembers;
    setMood(c, Mood::Working);
    halt();
}

// --- Fighting -------------------------------------------------------------------------------

namespace {
PlaceAsk askFor(RobotContext& c) {
    PlaceAsk ask;
    ask.crew = c.crew;
    ask.yourHeight = c.player.height;
    ask.clear = [&c](const vec3& a, const vec3& b) {
        const float length = glm::length(b - a);
        return length < 0.05f || !c.physics->raycast(Ray{a, (b - a) / length}, length, kLayerWorld);
    };
    return ask;
}
} // namespace

vec3 Robot::fightingSpot(RobotContext& c) {
    const Numbers n = numbers(c.tuning->robots);
    PlaceAsk ask = askFor(c);
    ask.at = m_position;
    ask.you = m_unseen > 0.0f ? guess(c) : c.player.feet;
    ask.gun = n.gunHeight;
    ask.hull = 0.5f * n.gunHeight;
    ask.near = n.keepFrom;
    ask.far = std::max(std::min(n.keepWithin, n.spots), n.keepFrom + 2.0f);
    ask.yaw = m_yaw;
    ask.id = m_id;
    ask.stands = standsFor(c, 1.5f);
    const auto place = bestPlace(ask, *c.rng);
    // Nothing near you is in its range: as close as it may come.
    const bool inRange = flatDistance(within(c, ask.you, 1.5f), ask.you) < 2.0f;
    if (place && (inRange || place->score > -6.0f)) return place->at;
    return inRange ? m_position : c.nav->nearestPoint(within(c, ask.you, 1.5f)).value_or(m_position);
}

vec3 Robot::huntingSpot(RobotContext& c) {
    const vec3 there = guess(c);
    const float mine = flatDistance(m_position, there);
    const bool taken = std::any_of(c.crew.begin(), c.crew.end(), [&](const Mate& m) {
        return m.id != m_id && !m.dead && !m.flies && m.fights && flatDistance(m.goal, there) < 5.0f && flatDistance(m.at, there) < mine;
    });
    m_wits.hunts = !taken;
    return taken ? fightingSpot(c) : within(c, there, 1.2f, m_lastSeen);
}

void Robot::seesAgain(RobotContext& c, float speed) {
    m_wits.hunts = false;
    m_moveTime = 0.0f;
    m_chassis->go(*c.nav, m_position, fightingSpot(c), droverPace(c, speed), true);
}

bool Robot::laneShut(RobotContext& c, const vec3& from, const vec3& to, float dt) {
    constexpr float kWaits = 1.5f, kGoes = 2.0f; // s, PLACEHOLDERS
    if (!firesThrough(c.crew, m_id, from, to)) {
        m_wits.shut = 0.0f;
        return false;
    }
    m_wits.shut += dt;
    if (m_wits.shut > kWaits) {
        m_wits.shut = 0.0f;
        m_nextBurst = kGoes;
        m_moving = true;
        seesAgain(c, numbers(c.tuning->robots).fight);
    }
    return true;
}

bool Robot::takesCover(RobotContext& c, float dt, bool sees) {
    const Numbers n = numbers(c.tuning->robots);
    Wits& w = m_wits;
    // How near it could come to you, were it to go as far as it may.
    const float gap = flatDistance(range(c).clamp(m_lastSeen, 1.5f), m_lastSeen);
    const bool reaches = gap < n.keepWithin + kBeyond;
    if (w.ducks > 0.0f) {
        w.ducks -= dt;
        if (sees && flatDistance(m_position, c.player.feet) < n.keepWithin) w.ducks = 0.0f; // you came to it
        return w.ducks > 0.0f;
    }
    w.ducks = std::min(w.ducks + dt, 0.0f); // below nothing: there was nothing to go behind a moment ago
    if (reaches || c.chase <= 0.0f) return false;
    if (w.sinceHit > 0.5f) { // it does not come out for someone it can't get at
        if (!sees && !m_moving) halt();
        return !sees;
    }
    return goesBehind(c);
}

bool Robot::goesBehind(RobotContext& c) {
    if (m_wits.ducks < 0.0f) return false;
    const Numbers n = numbers(c.tuning->robots);
    PlaceAsk ask = askFor(c);
    ask.at = m_position;
    ask.you = m_lastSeen;
    ask.gun = n.gunHeight;
    ask.hull = 0.5f * n.gunHeight;
    ask.near = 0.0f;
    ask.far = 1.0e6f;
    ask.yaw = m_yaw;
    ask.hides = true;
    ask.id = m_id;
    ask.stands = [this, &c](const vec3& p) -> std::optional<vec3> {
        const auto on = c.nav->nearestPoint(within(c, p, 1.5f, m_position));
        return on && (!c.tide || dry(*on)) ? on : std::nullopt;
    };
    const auto place = bestPlace(ask, *c.rng, 32);
    if (!place || place->sees) { // there is nothing to go behind
        m_wits.ducks = -1.0f;
        return false;
    }
    m_wits.ducks = kDucks;
    m_dashing = false;
    m_moving = true;
    m_moveTime = 0.0f;
    m_chassis->go(*c.nav, m_position, place->at, droverPace(c, n.dash), true);
    return true;
}

} // namespace wl
