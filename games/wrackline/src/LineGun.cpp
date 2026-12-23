#include "LineGun.h"
#include "SaveFields.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {
constexpr u32 kSolid = kLayerWorld | kLayerRobotPart;
// How a line hangs and how you hang from it: placeholders, the design has no numbers for these.
constexpr float kAnchor = 1.7f;    // m the anchor stands high
constexpr float kAhead = 0.45f;    // m it stands in front of you
constexpr float kSag = 0.012f;     // of its length, in the middle
constexpr float kHangs = 1.95f, kTucked = 1.1f; // m from the line to your feet: stretched out, and with your legs drawn up
constexpr float kBody = 0.22f;     // m to each side that have to be clear
constexpr float kFrom = 0.3f;      // m along it where you take hold
constexpr float kStep = 0.25f, kFine = 0.05f; // m between two looks for room along it
constexpr float kTakesHold = 0.3f; // s from the ground onto the line
constexpr float kStretches = 2.5f; // m/s your legs come down or up
constexpr float kPicksUp = 0.6f;   // share of the slope that speeds a slide up
constexpr float kBrakes = 6.0f;    // m/s² at the end of it
constexpr float kCreeps = 0.6f;    // m/s it is still going when it gets there
constexpr float kClimbs = 2.15f;   // m from your feet to a ledge at the hook, at most: a high climb
constexpr float kSees = 3.0f;      // times its length that the dot still says something about
constexpr float kLost = 50.0f;     // m: over the outer wall there is no ground

vec3 flat(const vec3& v) { return {v.x, 0.0f, v.z}; }
} // namespace

std::string lineSays(const LineAim& a, float length) {
    char text[64] = "";
    switch (a.on) {
    case LineOn::Nothing: return "Nothing there";
    case LineOn::TooFar: std::snprintf(text, sizeof(text), "Too far, %.0f m", static_cast<double>(length)); return text;
    case LineOn::Slips: return "It won't hold there";
    case LineOn::Plate: return "Strip the plate";
    case LineOn::Wheel: return "Trip it";
    case LineOn::HeavyWheel: return "Too heavy to trip";
    case LineOn::Resting: return "It won't trip again yet";
    case LineOn::Wall: std::snprintf(text, sizeof(text), "Fix a line, %.0f m", static_cast<double>(a.metres)); return text;
    case LineOn::NoWay: return "No way along a line there";
    }
    return text;
}

vec3 FixedLine::at(float metres) const {
    const float all = std::max(length(), 1.0e-3f), u = metres / all;
    return math::lerp(from, to, u) - math::kUp * (4.0f * kSag * all * math::saturate(u) * (1.0f - math::saturate(u)));
}

void LineGun::reset() {
    m_cancelled = m_cancelled || aiming(); // a key still held from before does not take it again
    m_state = State::Away;
    m_time = 0.0f;
    m_jolted = false;
    m_target = {};
    m_lines.clear();
    m_ride.reset();
}

// --- In the hand ------------------------------------------------------------------------------

// Close to a wall the hand can be through it: then it leaves from this side.
vec3 LineGun::leaves(const LineHands& hands) const {
    const vec3 reach = hands.grip - hands.chest;
    const float length = glm::length(reach);
    if (length < 1.0e-4f) return hands.grip;
    const RayHit wall = m_physics->raycast(Ray{hands.chest, reach / length}, length, kLayerWorld);
    return wall ? hands.chest + reach / length * std::max(wall.distance - 0.02f, 0.0f) : hands.grip;
}

LineAim LineGun::meets(const LineHands& hands, const RayHit& hit, const Machine& machine) const {
    LineAim a;
    a.at = hit.point;
    a.normal = hit.normal;
    a.entity = hit.entity;
    a.metres = glm::length(hit.point - hands.grip);
    if (const HitShape* shape = m_world->tryGet<HitShape>(hit.entity)) {
        a.robot = shape->robot;
        a.part = shape->part;
        a.on = machine ? machine(*shape) : LineOn::Slips;
    } else {
        a.on = !stays(hit.entity) ? LineOn::Slips : hands.stands ? LineOn::Wall : LineOn::NoWay;
    }
    return a;
}

LineAim LineGun::aim(const LineHands& hands, const Machine& machine) const {
    LineAim a;
    const RayHit seen = m_physics->raycast(Ray{hands.eye, hands.forward}, kSees * m_t->length, kSolid);
    if (!seen || seen.distance <= 0.0f) return a;
    // From the hand something else can be in the way.
    const vec3 from = leaves(hands), to = seen.point - from;
    const float length = glm::length(to);
    RayHit hit = seen;
    if (length > 0.05f)
        if (const RayHit first = m_physics->raycast(Ray{from, to / length}, length, kSolid); first && length - first.distance > 0.05f) hit = first;
    if (glm::length(hit.point - from) > m_t->length) {
        a.on = LineOn::TooFar;
        a.at = hit.point;
        a.normal = hit.normal;
        a.metres = glm::length(hit.point - from);
        return a;
    }
    a = meets(hands, hit, machine);
    if (a.on == LineOn::Wall && !survey(hands, a)) a.on = LineOn::NoWay;
    return a;
}

std::vector<LineEvent> LineGun::step(const LineInput& in, const LineHands& hands, const Machine& machine, float dt) {
    std::vector<LineEvent> events;
    m_time += dt;
    m_hookBefore = m_hook;
    // What a hook was in has gone or fallen over.
    for (size_t i = 0; i < m_lines.size();) {
        if (stays(m_lines[i].on)) {
            ++i;
            continue;
        }
        events.push_back({LineEvent::Down, m_lines[i].to, m_lines[i].normal});
        m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(i));
        if (m_ride && m_ride->line == static_cast<int>(i)) m_ride.reset();
        else if (m_ride && m_ride->line > static_cast<int>(i)) --m_ride->line;
    }

    if (m_state == State::Reeling && m_time >= m_t->reelIn) m_state = State::Away, m_time = 0.0f;
    if (m_state == State::Flying) fly(hands, machine, dt, events);
    else if (m_state == State::Pulling) pull(in, hands, machine, dt, events);

    const bool starts = m_state == State::Away && in.held && !m_cancelled && m_has;
    if (aiming() || starts) {
        if (in.cancel || !hands.free || !m_has) {
            m_state = State::Away;
            m_cancelled = true;
        } else if (in.held) {
            m_state = State::Aiming;
        } else {
            fire(hands, machine, events);
        }
    } else if (in.cancel) {
        m_cancelled = true;
    }
    if (!in.held) m_cancelled = false;
    m_jolted = false;
    return events;
}

void LineGun::fire(const LineHands& hands, const Machine& machine, std::vector<LineEvent>& events) {
    m_target = aim(hands, machine);
    m_hook = m_hookBefore = leaves(hands);
    const vec3 to = m_target.on == LineOn::Nothing ? hands.forward : m_target.at - m_hook;
    m_way = glm::length(to) > 1.0e-3f ? glm::normalize(to) : hands.forward;
    if (m_target.robot >= 0 && m_world->valid(m_target.entity)) m_local = vec3(glm::inverse(m_world->worldMatrix(m_target.entity)) * vec4(m_target.at, 1.0f));
    m_flown = 0.0f;
    m_state = State::Flying;
    m_time = 0.0f;
    events.push_back({LineEvent::Fired, m_hook, m_way});
}

std::optional<vec3> LineGun::followed() const {
    if (m_target.robot < 0 || !m_world->valid(m_target.entity) || m_world->pendingDestroy(m_target.entity) || !m_world->has<HitShape>(m_target.entity)) return {};
    return vec3(m_world->worldMatrix(m_target.entity) * vec4(m_local, 1.0f));
}

// It goes where the dot was, and after it on a machine that drives on: what the dot said is what happens,
// unless something comes between.
void LineGun::fly(const LineHands& hands, const Machine& machine, float dt, std::vector<LineEvent>& events) {
    if (m_target.on != LineOn::TooFar)
        if (const auto now = followed()) {
            const vec3 to = *now - m_hook;
            if (glm::length(to) > 1.0e-3f) m_way = glm::normalize(to);
        }
    const float far = std::min(m_t->hookSpeed * dt, std::max(m_t->length - m_flown, 0.0f) + 0.05f);
    const RayHit hit = m_physics->raycast(Ray{m_hook, m_way}, far + 0.02f, kSolid);
    if (!hit) {
        m_hook += m_way * far;
        m_flown += far;
        if (m_flown < m_t->length) return;
        events.push_back({LineEvent::Missed, m_hook, -m_way, kNullEntity, -1, -1, "The line was too short"});
        return reel();
    }
    m_hook = hit.point;
    LineAim a = meets(hands, hit, machine);
    LineEvent e{LineEvent::Missed, a.at, a.normal, a.entity, a.robot, a.part};
    std::optional<FixedLine> line;
    if (a.on == LineOn::Wall && !(line = survey(hands, a))) a.on = LineOn::NoWay;
    switch (a.on) {
    case LineOn::Plate:
        m_target = a;
        m_local = vec3(glm::inverse(m_world->worldMatrix(a.entity)) * vec4(a.at, 1.0f));
        m_unseen = 0.0f;
        m_state = State::Pulling;
        m_time = 0.0f;
        e.what = LineEvent::Holds;
        break;
    case LineOn::Wheel:
        e.what = LineEvent::Tripped;
        reel();
        break;
    case LineOn::Wall:
        m_lines.push_back(*line);
        while (static_cast<int>(m_lines.size()) > std::max(m_t->lines, 1)) {
            events.push_back({LineEvent::Down, m_lines.front().to, m_lines.front().normal});
            m_lines.erase(m_lines.begin());
        }
        e.what = LineEvent::Fixed;
        reel();
        break;
    default:
        e.why = a.on == LineOn::NoWay ? "No way along a line there" : a.on == LineOn::HeavyWheel ? "Too heavy to trip" : a.on == LineOn::Resting ? "It won't trip again yet" : "The hook did not hold";
        reel();
    }
    events.push_back(e);
}

void LineGun::pull(const LineInput& in, const LineHands& hands, const Machine& machine, float dt, std::vector<LineEvent>& events) {
    LineEvent e{LineEvent::Loose, m_hook, m_target.normal, m_target.entity, m_target.robot, m_target.part};
    const auto loose = [&](const char* why) {
        e.why = why;
        events.push_back(e);
        reel();
    };
    const auto now = followed();
    const HitShape* shape = now ? m_world->tryGet<HitShape>(m_target.entity) : nullptr;
    if (!shape || !machine || machine(*shape) != LineOn::Plate) return loose(""); // shot off, or it went down
    m_hook = e.at = *now;
    if (in.cancel || !hands.free || !m_has) return loose("");
    if (m_jolted) return loose("The hit made you let go");
    const vec3 to = m_hook - hands.chest;
    const float length = glm::length(to);
    if (glm::length(m_hook - hands.grip) > m_t->length) return loose("The line was too short");
    m_unseen = length > 0.1f && m_physics->raycast(Ray{hands.chest, to / length}, length - 0.05f, kLayerWorld) ? m_unseen + dt : 0.0f;
    if (m_unseen > m_t->lostSight) return loose("Something got in the way of the line");
    if (m_time < m_t->winchTime - 1.0e-4f) return;
    e.what = LineEvent::Stripped;
    e.normal = length > 1.0e-3f ? -to / length : m_target.normal; // the way it comes
    events.push_back(e);
    reel();
}

// --- Lines that hang --------------------------------------------------------------------------

bool LineGun::stays(Entity e) const {
    if (e == kNullEntity || !m_world->valid(e) || m_world->pendingDestroy(e)) return false;
    const RigidBody* body = m_world->tryGet<RigidBody>(e);
    return body && body->type == RigidBody::Type::Static;
}

bool LineGun::room(const FixedLine& line, float at, float hang) const {
    const float high = hang - 0.12f; // the head is a little below the line
    return m_physics->overlapBox(line.at(at) - math::kUp * (0.12f + 0.5f * high), {kBody, 0.5f * high - 0.02f, kBody}, quat(1, 0, 0, 0), kLayerWorld, false).empty();
}

// The walls round a ground stand at the edge of everything: from their tops you could step off it.
bool LineGun::outside(const vec3& p) const {
    for (const vec3& way : {vec3(1, 0, 0), vec3(-1, 0, 0), vec3(0, 0, 1), vec3(0, 0, -1)})
        if (!m_physics->raycast(Ray{p + way * 1.5f + vec3(0, 0.5f, 0), -math::kUp}, kLost, kLayerWorld)) return true;
    return false;
}

std::optional<FixedLine> LineGun::survey(const LineHands& hands, const LineAim& aim) const {
    if (!hands.stands || !stays(aim.entity)) return {};
    const vec3 out = flat(aim.at - hands.feet);
    vec3 foot = hands.feet;
    // In front of you, if there is ground at the same height; at your feet on an edge.
    if (glm::length(out) > 2.0f * kAhead) {
        const vec3 ahead = hands.feet + glm::normalize(out) * kAhead;
        const RayHit under = m_physics->raycast(Ray{ahead + vec3(0, 0.6f, 0), -math::kUp}, 1.0f, kLayerWorld);
        if (under && under.distance > 0.0f && std::abs(under.point.y - hands.feet.y) < 0.35f && !m_physics->raycast(Ray{under.point + vec3(0, 0.05f, 0), math::kUp}, kAnchor, kLayerWorld)) foot = under.point;
    }
    return survey(foot + math::kUp * kAnchor, aim.at, aim.normal, hands.feet, aim.entity);
}

std::optional<FixedLine> LineGun::survey(const vec3& from, const vec3& to, const vec3& normal, const vec3& stood, Entity on) const {
    FixedLine l;
    l.from = from, l.to = to, l.normal = normal, l.stood = stood, l.on = on;
    const float all = l.length();
    if (all < m_t->shortest) return {};
    const vec3 way = (to - from) / all;
    if (m_physics->raycast(Ray{from, way}, all - 0.08f, kLayerWorld)) return {};
    // As far as someone who hangs from it gets.
    l.first = kFrom;
    if (!room(l, l.first, kTucked)) return {};
    l.last = l.first;
    for (const float step : {kStep, kFine})
        while (l.last + step < all && room(l, l.last + step, kTucked)) l.last += step;
    if (l.last - l.first < m_t->shortest) return {};
    // At the hook: up onto what it is in, if that can be reached.
    const vec3 end = l.at(l.last), feet = end - math::kUp * kTucked;
    vec3 into = glm::length(flat(way)) > 0.2f ? glm::normalize(flat(way)) : -flat(normal);
    if (glm::length(into) > 1.0e-3f) {
        into = glm::normalize(into);
        for (const float in : {0.45f, 0.65f, 0.9f}) {
            const vec3 over = end + into * in + math::kUp * (kClimbs - kTucked + 0.05f);
            const RayHit top = m_physics->raycast(Ray{over, -math::kUp}, kClimbs + 0.05f, kLayerWorld);
            if (!top || top.distance <= 0.0f || top.normal.y < 0.7f) continue;
            const vec3 stand = top.point + math::kUp * 0.02f;
            const auto fits = [&](float high) { return m_physics->overlapBox(stand + math::kUp * (0.08f + 0.5f * high), {kBody, 0.5f * high - 0.06f, kBody}, quat(1, 0, 0, 0), kLayerWorld, false).empty(); };
            const bool standing = fits(1.8f);
            if ((!standing && !fits(1.2f)) || outside(top.point)) continue;
            // Nothing over you on the way up.
            if (const float rises = top.point.y - feet.y; rises > 0.05f && m_physics->sphereCast(end - math::kUp * 0.25f, 0.2f, math::kUp, rises, kLayerWorld)) continue;
            l.ledge = true;
            l.crouched = !standing;
            l.top = stand;
            break;
        }
    }
    l.floor = static_cast<bool>(m_physics->raycast(Ray{end, -math::kUp}, kHangs + 0.4f, kLayerWorld));
    return l;
}

std::optional<LineGun::End> LineGun::endInReach(const LineHands& hands) const {
    std::optional<End> best;
    float least = m_t->reach;
    if (m_ride || !hands.stands) return best;
    for (size_t i = 0; i < m_lines.size(); ++i) {
        const FixedLine& l = m_lines[i];
        for (const bool hook : {false, true}) {
            const vec3 hold = l.at(hook ? l.last : l.first), to = hold - hands.chest;
            const float d = glm::length(to);
            const bool there = d < least && (d < 0.1f || !m_physics->raycast(Ray{hands.chest, to / d}, d - 0.05f, kLayerWorld));
            // On top of what the hook is in the line is below the edge: there it goes by where you got off.
            const vec3 place = hook ? l.top : l.stood;
            const bool onTop = (!hook || l.ledge) && std::abs(place.y - hands.feet.y) < 0.5f && glm::length(flat(place - hands.feet)) < least;
            if (!there && !onTop) continue;
            least = std::min(least, there ? d : glm::length(flat(place - hands.feet)));
            best = End{static_cast<int>(i), hook};
        }
    }
    return best;
}

bool LineGun::take(const LineHands& hands) {
    const auto end = endInReach(hands);
    if (!end) return false;
    const FixedLine& l = m_lines[static_cast<size_t>(end->line)];
    Ride r;
    r.line = end->line;
    r.out = !end->hook;
    r.at = end->hook ? l.last : l.first;
    r.hang = kTucked;
    r.from = hands.feet;
    r.slides = slope(l, r) >= m_t->slidesFrom; // the trolley is on before you hang from it
    m_ride = r;
    return true;
}

void LineGun::turnRound() {
    if (!m_ride || m_ride->time < kTakesHold) return;
    m_ride->out = !m_ride->out;
    m_ride->speed = 0.0f;
    m_ride->waits = false;
}

// Degrees it goes down, the way you go.
float LineGun::slope(const FixedLine& l, const Ride& r) {
    const vec3 ahead = l.at(r.at + (r.out ? 0.1f : -0.1f)) - l.at(r.at);
    return math::degrees(std::atan2(-ahead.y, glm::length(flat(ahead))));
}

LineGun::Hanging LineGun::stepRide(float dt) {
    Hanging h;
    if (!m_ride) return h;
    Ride& r = *m_ride;
    const FixedLine& l = m_lines[static_cast<size_t>(r.line)];
    const float before = r.time;
    r.time += dt;
    if (r.time < kTakesHold) { // up onto it
        const float u = r.time / kTakesHold;
        h.feet = math::lerp(r.from, l.at(r.at) - math::kUp * r.hang, u * u * (3.0f - 2.0f * u));
        h.tucked = true;
        return h;
    }
    const float left = std::max(r.out ? l.last - r.at : r.at - l.first, 0.0f);
    const float down = slope(l, r);
    r.slides = down >= m_t->slidesFrom || (r.slides && r.speed > m_t->handOverHand && left > 0.0f);
    if (r.slides) {
        r.speed = math::clamp(r.speed + 9.81f * kPicksUp * std::sin(math::radians(down)) * dt, m_t->handOverHand, m_t->slideSpeed);
        r.speed = std::min(r.speed, std::max(std::sqrt(2.0f * kBrakes * left), kCreeps));
    } else {
        r.speed = math::damp(r.speed, m_t->handOverHand, 8.0f, dt);
    }
    if (before < kTakesHold) r.speed = 0.0f;
    const float goes = std::min(r.speed * dt, left);
    r.at += r.out ? goes : -goes;
    // Stretched out where there is room for it, tucked where there is not and where you get off.
    const float soon = math::clamp(r.at + (r.out ? 0.4f : -0.4f) * r.speed, l.first, l.last);
    const bool climbs = !r.out || l.ledge;
    bool full = !(climbs && left < 1.0f + 0.35f * r.speed);
    for (float at = std::min(r.at, soon); full && at < std::max(r.at, soon) + kStep; at += kStep) full = room(l, std::min(at, l.last), kHangs); // a rail is thin
    r.hang += math::clamp((full ? kHangs : kTucked) - r.hang, -kStretches * dt, kStretches * dt);
    h.feet = l.at(r.at) - math::kUp * r.hang;
    h.tucked = r.hang < 0.5f * (kHangs + kTucked);
    if (left - goes > 1.0e-3f) return h;
    r.speed = 0.0f;
    r.slides = false;
    h.climbs = climbs;
    h.crouched = r.out && l.crouched;
    h.to = r.out ? l.top : l.stood;
    h.arrived = climbs || l.floor;
    r.waits = !h.arrived;
    return h;
}

// --- Stopping and going on --------------------------------------------------------------------

Json LineGun::save() const {
    Json lines = Json::array();
    for (const FixedLine& l : m_lines) lines.push_back({{"from", writePlace(l.from)}, {"to", writePlace(l.to)}, {"normal", writePlace(l.normal)}, {"stood", writePlace(l.stood)}});
    Json j{{"lines", std::move(lines)}};
    if (m_ride) j["ride"] = {{"line", m_ride->line}, {"out", m_ride->out}, {"at", m_ride->at}, {"speed", m_ride->speed}, {"hang", m_ride->hang}, {"slides", m_ride->slides}};
    return j;
}

bool LineGun::load(const Json& j) {
    constexpr size_t kMostLines = 16;
    if (!j.is_object() || !j.contains("lines") || !j["lines"].is_array() || j["lines"].size() > kMostLines) return false;
    std::vector<FixedLine> lines;
    std::vector<int> now; // which it is afterwards, below 0: gone
    for (const Json& n : j["lines"]) {
        FixedLine l;
        FieldReader read{n, true};
        read("from", l.from);
        read("to", l.to);
        read("normal", l.normal);
        read("stood", l.stood);
        if (!read.ok || std::abs(glm::length(l.normal) - 1.0f) > 0.01f || l.length() > 200.0f) return false;
        const RayHit in = m_physics->raycast(Ray{l.to + l.normal * 0.05f, -l.normal}, 0.1f, kLayerWorld);
        const auto fits = in && stays(in.entity) ? survey(l.from, l.to, l.normal, l.stood, in.entity) : std::nullopt;
        now.push_back(fits ? static_cast<int>(lines.size()) : -1);
        if (fits) lines.push_back(*fits);
    }
    std::optional<Ride> ride;
    if (j.contains("ride")) {
        Ride r;
        FieldReader read{j["ride"], true};
        read("line", r.line, 0, static_cast<int>(now.size()) - 1);
        read("out", r.out);
        read("at", r.at);
        read("speed", r.speed, 100.0);
        read("hang", r.hang);
        read("slides", r.slides);
        if (!read.ok || r.speed < 0.0f || r.hang < kTucked - 0.01f || r.hang > kHangs + 0.01f) return false;
        r.time = kTakesHold;
        r.line = now[static_cast<size_t>(r.line)];
        if (r.line >= 0) {
            const FixedLine& l = lines[static_cast<size_t>(r.line)];
            r.at = math::clamp(r.at, l.first, l.last);
            ride = r;
        }
    }
    reset();
    m_lines = std::move(lines);
    m_ride = ride;
    return true;
}

} // namespace wl
