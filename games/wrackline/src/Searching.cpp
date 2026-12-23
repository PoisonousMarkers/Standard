#include "Searching.h"
#include "Loot.h"
#include "PlayerModel.h"

namespace wl {

namespace {

constexpr float kFurthest = 1.10f;           // metres the drawn figure steps away from the body
constexpr float kAway = 0.54f, kAwayLow = 0.48f; // metres the hips stay from what it works at
constexpr float kLetGo = 1.12f;              // radians the lid is up when it goes over by itself

float wrap(float a) {
    while (a > math::kPi) a -= math::kTau;
    while (a < -math::kPi) a += math::kTau;
    return a;
}
float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}
vec3 normal(const vec3& v, const vec3& otherwise) {
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : otherwise;
}
// Between -1 and 1, another one for every thing and every `what`.
float chance(int n, int what) {
    uint32_t x = static_cast<uint32_t>(n + 17) * 2654435761u + static_cast<uint32_t>(what) * 40503u;
    x = (x ^ (x >> 15)) * 2246822519u;
    x ^= x >> 13;
    return static_cast<float>(x % 2001u) / 1000.0f - 1.0f;
}
HandShape mix(const HandShape& a, const HandShape& b, float t) { return {math::lerp(a.grip, b.grip, t), math::lerp(a.index, b.index, t), math::lerp(a.thumb, b.thumb, t)}; }

const HandShape kOpen{0.14f, 0.10f, 0.12f}, kHook{0.52f, 0.50f, 0.30f}, kHeld{0.60f, 0.52f, 0.60f}, kFlat{0.08f, 0.06f, 0.15f}, kRest{0.36f, 0.30f, 0.30f};

} // namespace

SearchView searchView(const World& world, const Loot& loot, int looking, float alpha) {
    SearchView v;
    const int id = loot.opening() >= 0 ? loot.opening() : looking;
    if (id < 0 || id >= static_cast<int>(loot.cases().size())) return v;
    const Loot::Case& c = loot.cases()[static_cast<size_t>(id)];
    v.id = id;
    v.at = c.spot.position, v.yaw = c.spot.yaw;
    v.kind = c.bag ? SearchView::Kind::Bag : c.machine.empty() ? SearchView::Kind::Case : SearchView::Kind::Wreck;
    v.half = c.bag ? vec3(0.275f, 0.18f, 0.19f) : vec3(0.6f, 0.4f, 0.4f);
    v.openTime = loot.data().rules.openTime;
    if (const auto m = loot.data().machines.find(c.machine); m != loot.data().machines.end()) v.half = m->second.half, v.openTime = m->second.openTime;
    v.opening = loot.opening() == id;
    v.open = v.opening ? loot.openProgress() : 1.0f;
    v.searching = !v.opening && loot.searching(c);
    v.find = loot.searchProgress(c);
    v.found = c.searched;
    v.hasLid = c.lid != kNullEntity;
    if (v.hasLid) v.lid = world.interpolatedWorldMatrix(c.lid, alpha);
    return v;
}

// --- Where it stands --------------------------------------------------------------------------

float Searching::lidUp() const {
    if (!m_v.hasLid) return 0.0f;
    const vec3 back = vec3(m_v.lid[2]); // the lid's own Z
    return std::asin(math::clamp(-back.y / std::max(glm::length(back), 1e-4f), -1.0f, 1.0f));
}

vec3 Searching::edgePoint(float along, vec3* inward) const {
    const float wide = m_v.half.x, deep = 2.0f * m_v.half.z - 0.01f, a = std::abs(along), out = along < 0.0f ? -1.0f : 1.0f;
    const float round = math::saturate((a - wide + 0.06f) / 0.12f); // the hands turn a corner softly
    if (inward) *inward = normal(math::lerp(vec3(0, 0, 1), vec3(-out, 0, 0), round), vec3(0, 0, 1));
    return {std::min(a, wide) * out, 0.0f, -deep + math::clamp(a - wide, 0.0f, deep - 0.12f)};
}

float Searching::nearestEdge(const vec3& world) const {
    const vec3 p = glm::inverse(glm::angleAxis(m_v.yaw, math::kUp)) * (world - m_v.at) - vec3(0.0f, 0.0f, m_v.half.z);
    const float most = m_v.half.x + 2.0f * m_v.half.z - 0.13f;
    float best = 0.0f, least = 1e9f;
    for (int i = 0; i <= 80; ++i) {
        const float along = math::lerp(-most, most, static_cast<float>(i) / 80.0f);
        const vec3 e = edgePoint(along, nullptr);
        const float d = glm::length(vec2(e.x - p.x, e.z - p.z)) + 0.25f * math::saturate((e.z + 0.45f) / 0.4f); // near its hinge a lid is heavy
        if (d < least) least = d, best = along;
    }
    return best;
}

void Searching::approach(const PlayerPose& p) {
    const quat turn = glm::angleAxis(m_v.yaw, math::kUp);
    const vec3 local = glm::inverse(turn) * (p.feet - m_v.at), h = m_v.half;
    const bool low = m_v.kind != SearchView::Kind::Case;
    vec3 n(0.0f), on(0.0f); // out of the side it is at, and the place on it
    // The nearest side; a case has nothing to hold on to at the back.
    const float px = std::abs(local.x) - h.x, pz = std::abs(local.z) - h.z;
    const bool back = m_v.kind == SearchView::Kind::Case && local.z > h.z - 0.1f;
    if (back || px > pz) n.x = local.x < 0.0f ? -1.0f : 1.0f;
    else n.z = local.z < 0.0f ? -1.0f : 1.0f;
    const float room = 0.30f;
    on = n.x != 0.0f ? vec3(h.x * n.x, 0.0f, math::clamp(local.z, -h.z + 0.18f, m_v.kind == SearchView::Kind::Case ? -0.02f : std::max(h.z - room, 0.0f)))
                     : vec3(math::clamp(local.x, -std::max(h.x - room, 0.0f), std::max(h.x - room, 0.0f)), 0.0f, h.z * n.z);
    if (n.x != 0.0f && m_v.kind != SearchView::Kind::Case) on.z = math::clamp(local.z, -std::max(h.z - room, 0.0f), std::max(h.z - room, 0.0f));
    float away = low ? kAwayLow : kAway;
    if (back) { // round its corner: the lid comes over to this side
        on.z = 0.05f, away = 0.69f;
        n = glm::normalize(vec3(n.x, 0.0f, 0.8f * math::saturate((local.z - 0.2f) / 0.6f)));
    }
    n = turn * n;
    m_rim = m_v.at + turn * on;
    if (m_v.kind == SearchView::Kind::Wreck) { // it is smaller than its box, and no box at all: where its hull really is, and how high
        m_work = math::clamp(0.80f * h.y, 0.16f, 0.80f), m_brace = m_work + 0.04f;
        float in = 0.50f * std::min(h.x, h.z), nearest = 1e9f;
        for (float up = math::clamp(1.9f * h.y, 0.20f, 0.92f); m_world && up > 0.12f; up -= 0.12f) {
            const RayHit hit = m_world->raycast(Ray{m_rim + n * 0.5f + vec3(0, up, 0), -n}, 0.5f + std::max(h.x, h.z), kLayerRobotPart | kLayerRobotHull);
            if (!hit || hit.distance > nearest - 0.12f) continue; // lower down only for what stands out further
            nearest = hit.distance, in = nearest - 0.5f;
            m_brace = up, m_work = std::max(up - 0.14f, 0.16f);
        }
        m_rim -= n * in;
        if (m_work > 0.35f) away = kAway;
    }
    m_behind = back;
    const vec3 wish = m_rim + n * away - p.feet, way(wish.x, 0.0f, wish.z);
    const float far = glm::length(way);
    m_short = std::max(far - kFurthest, 0.0f);
    m_stand = p.feet + (far > kFurthest ? way * (kFurthest / far) : way);
    const vec3 to = m_rim - n * 0.12f - m_stand;
    m_facing = std::atan2(-to.x, -to.z);
}

vec3 Searching::spot(float right, float up, float ahead) const { return vec3(m_rim.x, m_v.at.y + up, m_rim.z) + yawRight(m_facing) * right + yawForward(m_facing) * ahead; }

// --- The hands --------------------------------------------------------------------------------

// Under the lip of the lid, wherever that is now: the fingers hook in under it, and as it goes over the hand turns round and pushes.
Searching::Aim Searching::lidAim(int s) const {
    const float out = s ? 1.0f : -1.0f, up = lidUp();
    vec3 in;
    const vec3 e = edgePoint(m_hands[static_cast<size_t>(s)].along, &in);
    const vec3 aside = normal(glm::cross(vec3(0, 1, 0), in), vec3(1, 0, 0)) * (glm::dot(mat3(m_v.lid) * glm::cross(vec3(0, 1, 0), in), yawRight(m_facing)) > 0.0f ? -out : out); // towards the other hand
    const float over = math::lerp(0.35f, 2.0f, smooth(up / kLetGo));
    const vec3 under = 0.87f * in - vec3(0.0f, 0.5f, 0.0f);
    Aim a;
    a.at.at = vec3(m_v.lid * vec4(e - in * 0.010f - vec3(0.0f, 0.004f, 0.0f), 1.0f));
    a.at.fingers = normal(mat3(m_v.lid) * (under * std::cos(over) + aside * std::sin(over)), vec3(0, 1, 0));
    a.at.palm = normal(mat3(m_v.lid) * (0.87f * vec3(0, 1, 0) + 0.5f * in), vec3(0, 1, 0));
    a.at.free = 0.35f;
    a.shape = mix(kHook, kFlat, smooth((up - 0.7f) / 0.4f));
    a.task = 1;
    a.quick = 17.0f;
    return a;
}

// A wreck: one hand holds on to the hull, the other one gets hold of a plate, pulls until it gives, and pushes it aside.
Searching::Aim Searching::plateAim(int s) const {
    const bool pulls = (s == 1) == (m_side > 0.0f);
    const float out = s ? 1.0f : -1.0f, t = m_v.open;
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing);
    Aim a;
    a.quick = 15.0f;
    if (!pulls) {
        a.at = {spot(0.27f * out, m_brace, 0.0f), normal(vec3(0, 0.8f, 0) - right * (0.5f * out) + ahead * 0.3f, math::kUp), normal(ahead - vec3(0, 0.35f, 0), ahead), 0.4f};
        a.shape = kFlat;
        a.task = 40;
        return a;
    }
    const float tugs = std::max(std::round(m_v.openTime / 0.34f), 2.0f), gives = 0.70f;
    const float u = math::saturate(t / gives) * tugs, tug = u < 0.6f ? 0.0f : smooth((u - std::floor(u)) / 0.35f) * (1.0f - smooth((u - std::floor(u) - 0.45f) / 0.5f));
    const float off = smooth((t - gives) / 0.18f);
    a.at = {spot(0.10f * out + 0.24f * out * off, m_work - 0.02f + 0.02f * tug + 0.05f * off, -0.015f - 0.035f * tug - 0.20f * off), normal(ahead * 0.5f - vec3(0, 0.3f, 0) - right * (0.75f * out), ahead),
            normal(ahead * 0.55f - right * (0.35f * out) + vec3(0, 0.6f, 0), ahead), 0.4f};
    a.shape = mix(kHook, kHeld, tug);
    a.task = 41;
    return a;
}

// Things turn up one after another: one hand looks for the next, the other one puts the last one aside or holds on.
Searching::Aim Searching::insideAim(int s) const {
    const bool wreck = m_v.kind == SearchView::Kind::Wreck;
    const float out = s ? 1.0f : -1.0f;
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing), up = math::kUp;
    const float rim = wreck ? m_brace : m_v.kind == SearchView::Kind::Bag ? 2.0f * m_v.half.y : 0.585f;
    const float floor = wreck ? m_work - 0.10f : m_v.kind == SearchView::Kind::Bag ? 0.20f : 0.36f;
    const auto turn = [](int n) { return (n + (n + 2) / 5 + 1) & 1; }; // whose it is; now and then the same hand twice
    // With nothing more to come it only moves something now and then.
    const bool idle = !m_v.searching;
    const float beat = 1.9f;
    const int slow = static_cast<int>(m_done / beat);
    const int n = idle ? m_n + 1 + slow : m_n;
    const float f = idle ? math::saturate((m_done - beat * static_cast<float>(slow)) / beat) : m_v.find;
    const int free = m_side > 0.0f ? 0 : 1; // looking in: this one rests on the edge
    Aim a;
    a.quick = idle ? 7.0f : 15.0f;
    // At work the fingers never quite hold still.
    const float busy = idle ? 0.35f : 1.0f, q = m_clock * (idle ? 2.6f : 9.0f) + 2.0f * out;
    const vec3 fumble = (right * (0.016f * std::sin(q)) + up * (0.014f * std::sin(1.7f * q + 1.0f)) + ahead * (0.014f * std::sin(1.3f * q))) * busy;
    const auto hold = [&] {
        if (wreck) a.at = {spot(0.30f * out, rim, 0.0f), normal(up * 0.8f - right * (0.5f * out) + ahead * 0.3f, up), normal(ahead - up * 0.35f, ahead), 0.4f}, a.shape = kFlat;
        else a.at = {spot((m_v.kind == SearchView::Kind::Bag ? 0.20f : 0.30f) * out, rim + 0.012f, 0.005f), normal(ahead - right * (0.45f * out) - up * 0.15f, ahead), normal(-up - right * (0.25f * out), -up), 0.15f}, a.shape = {0.42f, 0.40f, 0.35f};
        a.task = 60;
    };
    if (idle ? s != free : turn(n) == s) {
        const float r = chance(n, 1), t = chance(n, 2), d = chance(n, 3);
        if (f < 0.60f || idle) {
            a.at.at = spot(0.10f * out + 0.13f * r, floor + 0.07f * d, wreck ? 0.10f + 0.03f * t : 0.20f + 0.09f * t) + fumble;
            a.shape = mix(kOpen, kHeld, idle ? 0.35f : smooth((f - 0.38f) / 0.2f));
            a.task = 100 + 4 * n;
        } else {
            a.at.at = wreck ? spot(0.14f * out + 0.05f * r, floor + 0.16f + 0.04f * d, -0.17f) : spot(0.11f * out + 0.06f * r, rim + 0.13f + 0.05f * d, 0.12f + 0.05f * t);
            a.shape = kHeld;
            a.task = 101 + 4 * n;
        }
        a.at.palm = normal(right * (-0.75f * out) - up * (0.55f + 0.3f * d) + ahead * 0.15f, -up);
        a.at.fingers = normal(ahead * 0.7f - up * 0.7f, ahead);
        a.at.free = 0.85f;
    } else if (idle) hold();
    else if (n > 0 && turn(n - 1) == s && m_sinceFound < 0.30f) { // away with the last one
        const float r = chance(n - 1, 4);
        a.at = {wreck ? spot(0.30f * out, floor - 0.04f + 0.05f * r, -0.13f) : spot((0.27f + 0.05f * r) * out, floor + 0.10f, 0.13f), normal(ahead * 0.7f - up * 0.6f, ahead), normal(right * (0.45f * out) - up * 0.8f, -up), 0.85f};
        a.shape = kOpen;
        a.task = 102 + 4 * n;
    } else if ((n % 3) == 1 || wreck) hold();
    else { // moves something out of the other one's way
        const float r = chance(n, 5), t = chance(n, 6);
        a.at = {spot(0.21f * out + 0.05f * r, floor + 0.07f + 0.05f * t, 0.16f + 0.06f * r) + fumble, normal(ahead * 0.7f - up * 0.6f, ahead), normal(right * (-0.4f * out) - up * 0.8f, -up), 0.85f};
        a.shape = kRest;
        a.task = 103 + 4 * n;
    }
    return a;
}

Grasp Searching::grasp(int s, const vec3& shoulder, float length) {
    Hand& h = m_hands[static_cast<size_t>(s)];
    if (m_active) {
        const bool lid = m_v.opening && m_v.hasLid;
        Aim a = lid && !m_letGo ? lidAim(s) : lid || !m_v.opening ? insideAim(s) : plateAim(s);
        h.onLid = lid && !m_letGo;
        const float dt = m_dt;
        // Out of reach: as far as the arm goes, and no further.
        const vec3 d = a.at.at - shoulder;
        const float far = glm::length(d), most = 0.97f * length;
        if (h.onLid) h.edge = vec3(m_v.lid * vec4(edgePoint(h.along, nullptr), 1.0f));
        if (far > most) {
            a.at.at = shoulder + d * (most / far);
            m_reach = std::max(m_reach, far - most);
        }
        if (h.fresh) h.last = a.at.at, h.speed = vec3(0.0f), h.palm = a.at.palm, h.fingers = a.at.fingers, h.shape = a.shape, h.task = a.task;
        if (h.task != a.task) {
            for (int i = 0; i < 3; ++i) h.off[static_cast<size_t>(i)].at = h.last[i] - a.at.at[i], h.off[static_cast<size_t>(i)].speed = h.speed[i];
            h.task = a.task;
        }
        if (h.fresh)
            for (Weight& w : h.off) w.put(0.0f);
        vec3 now = a.at.at;
        for (int i = 0; i < 3; ++i) now[i] += h.off[static_cast<size_t>(i)].to(0.0f, a.quick, 1.0f, dt);
        if (dt > 1e-5f && !h.fresh) {
            h.speed = (now - h.last) / dt;
            if (const float v = glm::length(h.speed); v > 4.0f) h.speed *= 4.0f / v;
        }
        h.last = now;
        const float turn = 1.0f - std::exp(-(h.onLid ? 26.0f : 14.0f) * dt);
        h.palm = normal(math::lerp(h.palm, a.at.palm, turn), a.at.palm);
        h.fingers = normal(math::lerp(h.fingers, a.at.fingers, turn), a.at.fingers);
        h.free = h.fresh ? a.at.free : math::damp(h.free, a.at.free, 12.0f, dt);
        h.shape = mix(h.shape, a.shape, 1.0f - std::exp(-20.0f * dt));
        h.fresh = false;
        h.from = now - shoulder;
    } else h.last = shoulder + h.from, h.onLid = false; // it comes along while it lets go
    return {h.last, h.fingers, h.palm, h.free};
}

// --- The body ---------------------------------------------------------------------------------

PlayerPose Searching::begin(const PlayerPose& p, float dt) {
    if (m_fresh && p.search.id >= 0) { // seen for the first time in the middle of it: there already
        m_fresh = false, m_yawWas = p.yaw;
        for (int i = 0; i < 90; ++i) begin(p, 1.0f / 60.0f);
        for (Weight* w : {&m_stepTo[0], &m_stepTo[1], &m_step[0], &m_step[1]}) w->speed = 0.0f;
        m_stride = 0.0f;
    }
    PlayerPose q = p;
    m_dt = dt;
    m_clock += dt;
    m_world = p.world;
    const bool can = p.motion.fluid && p.alive && p.state == MoveState::Ground && p.search.id >= 0;
    const float speed = glm::length(vec2(p.velocity.x, p.velocity.z));
    m_still = speed > 0.6f ? 0.0f : m_still + dt;
    const bool was = m_active;
    m_active = can && m_still > 0.02f;
    if (m_active) {
        const bool other = !was || m_v.id != p.search.id;
        m_v = p.search;
        m_side = p.side < 0.0f ? -1.0f : 1.0f;
        if (other) {
            approach(p);
            m_since = 0.0f, m_done = 0.0f, m_n = 0, m_sinceFound = 9.0f, m_foundWas = m_v.found;
            m_letGo = m_loose = false;
            for (const int s : {0, 1}) {
                Hand& h = m_hands[static_cast<size_t>(s)];
                h.along = m_v.hasLid ? nearestEdge(m_stand + yawRight(m_facing) * (s ? 0.27f : -0.27f) + yawForward(m_facing) * 0.35f) : 0.0f;
                if (h.on.at < 0.02f) h.fresh = true;
                h.task = -1;
            }
        }
        m_since += dt, m_sinceFound += dt;
        if (m_v.found != m_foundWas) m_foundWas = m_v.found, ++m_n, m_sinceFound = 0.0f;
        m_done = m_v.opening || m_v.searching ? 0.0f : m_done + dt;
    }

    // --- What it should look like ---
    const float up = m_active ? lidUp() : 0.0f;
    float low = 0.0f, bend = 0.0f, ahead = 0.0f, across = 0.0f, twist = 0.0f, roll = 0.0f, quick = 9.0f;
    vec3 look = m_rim;
    if (m_active) {
        if (m_v.opening && m_v.hasLid) {
            if (up > kLetGo || (m_reach > 0.10f && up > 0.6f)) m_letGo = true;
            vec3 e(0.0f);
            for (const Hand& h : m_hands) e += 0.5f * vec3(m_v.lid * vec4(edgePoint(h.along, nullptr), 1.0f));
            m_work = e.y - m_v.at.y;
            look = e;
            const float gone = std::max(glm::dot(e - m_rim, yawForward(m_facing)), 0.0f);
            low = 0.50f + (0.58f - m_work) * 1.25f, bend = 0.72f + (0.58f - m_work) * 0.55f + 0.25f * gone, ahead = 0.05f + 0.35f * gone;
            if (up > 0.02f && !m_loose) m_loose = true, m_heave.speed += 1.0f; // it breaks loose
            quick = 11.0f;
        } else if (m_v.kind == SearchView::Kind::Wreck) {
            low = 0.62f + (0.58f - m_work) * 1.2f, bend = 0.62f + (0.58f - m_work) * 0.5f;
            look = spot(0.0f, m_work, 0.05f);
        } else {
            m_work = m_v.kind == SearchView::Kind::Bag ? 0.25f : 0.44f;
            low = m_work < 0.3f ? 1.0f : 0.76f, bend = 0.78f, ahead = 0.12f;
            look = spot(0.0f, m_work, 0.18f);
        }
        if (!m_v.opening) { // towards the hand that is at work
            const Hand &l = m_hands[0], &r = m_hands[1];
            const float at = (l.task >= 100 ? 1.0f : 0.0f) - (r.task >= 100 ? 1.0f : 0.0f), n = static_cast<float>(m_v.searching);
            across = -0.050f * at * n + 0.012f * std::sin(0.8f * m_clock), twist = -0.20f * at, roll = 0.09f * at;
            const vec3 mean = l.task >= 100 && r.task < 100 ? l.last : r.task >= 100 && l.task < 100 ? r.last : 0.5f * (l.last + r.last);
            look = math::lerp(look, mean, 0.7f);
            bend += 0.05f * chance(m_n, 8) * n, low += 0.05f * chance(m_n, 9) * n;
            if (!m_v.searching) bend -= 0.14f; // it rests
        } else if (m_v.kind == SearchView::Kind::Wreck) { // leans back into the pull
            const float back = m_hands[m_side > 0.0f ? 1 : 0].task == 41 ? glm::dot(m_rim - m_hands[m_side > 0.0f ? 1 : 0].last, yawForward(m_facing)) : 0.0f;
            const float pull = math::clamp(back / 0.2f, 0.0f, 1.0f);
            bend -= 0.22f * pull, ahead -= 0.10f * pull, twist = -0.25f * pull * m_side;
        }
        ahead += std::min(0.7f * m_short, 0.20f), bend += std::min(0.6f * m_short, 0.2f);
        if (m_behind) low *= 0.5f; // its corner is before the knees
        low = math::clamp(low, 0.02f, 1.0f), bend = math::clamp(bend, 0.15f, 1.05f);
    }
    m_reach = 0.0f;

    // --- And how it gets there ---
    const bool away = !m_active, hurry = away && (speed > 0.6f || p.aim > 0.0f || p.sinceShot < 0.2f);
    if (away) quick = 11.0f;
    const vec3 to = m_active ? m_stand - p.feet : vec3(0.0f);
    const float pace = !away ? 13.5f : hurry ? 9.0f : 5.5f;
    for (const int i : {0, 1}) m_step[static_cast<size_t>(i)].to(m_stepTo[static_cast<size_t>(i)].to(i ? to.z : to.x, away ? 13.0f : 26.0f, 1.0f, dt), pace, 1.0f, dt);
    m_on.to(m_active ? 1.0f : 0.0f, 13.0f, 1.0f, dt);
    const float on = math::saturate(m_on.at);
    if (!m_fresh) m_turn.at -= on * wrap(p.yaw - m_yawWas); // it stays where it is while you look about
    m_yawWas = p.yaw, m_fresh = false;
    m_turn.to(m_active ? m_turn.at + wrap(wrap(m_facing - p.yaw) - m_turn.at) : 0.0f, away ? 12.0f : 11.0f, 1.0f, dt);
    m_lowTo.to(low, 30.0f, 1.0f, dt), m_bendTo.to(bend, 30.0f, 1.0f, dt); // it sets off softly
    m_low.to(m_lowTo.at, 1.15f * quick, 0.9f, dt), m_bend.to(m_bendTo.at, 1.15f * quick, 0.9f, dt), m_ahead.to(ahead, quick, 1.0f, dt);
    m_across.to(across, 6.0f, 0.9f, dt), m_twist.to(twist, 8.0f, 0.9f, dt), m_roll.to(roll, 8.0f, 0.9f, dt);
    m_heave.to(0.0f, 14.0f, 0.45f, dt);
    for (const int s : {0, 1}) {
        const bool trigger = (s == 1) == (m_side > 0.0f);
        m_hands[static_cast<size_t>(s)].on.to(m_active && (!trigger || m_since > 0.07f) ? 1.0f : 0.0f, m_active ? 18.0f : 12.0f, 1.0f, dt); // the one with the gun brings that away first
    }
    const vec3 aside(m_step[0].at, 0.0f, m_step[1].at), going(m_step[0].speed, 0.0f, m_step[1].speed);
    if (on < 1e-3f && glm::length(aside) < 1e-4f && glm::length(going) < 1e-3f && !m_active) {
        if (m_stride == 0.0f) return q;
    }
    q.feet += aside;
    q.velocity += going;
    q.yaw = p.yaw + m_turn.at;
    const float extra = glm::length(vec2(q.velocity.x, q.velocity.z));
    m_stride = std::fmod(m_stride + math::kPi * std::max(extra - speed, 0.0f) * dt / stepLength(extra, glm::dot(q.velocity, yawForward(q.yaw)) / std::max(extra, 0.1f)), math::kTau);
    q.stride += m_stride;
    q.crouch = math::saturate(p.crouch + (1.0f - p.crouch) * m_low.at);
    q.pitch = p.pitch * (1.0f - on);
    if (m_active) q.gunLowered = true, q.sprinting = false, q.load.active = false, q.reload = q.change = 1.0f, q.aim = 0.0f;

    // The head looks at the hands.
    const vec3 eye = q.feet + yawForward(q.yaw) * (0.10f + 0.62f * std::sin(m_bend.at)) + vec3(0, math::lerp(1.0f, 0.5f, q.crouch) + 0.66f * std::cos(m_bend.at), 0), d = look - eye;
    const float flat = glm::length(vec2(d.x, d.z));
    m_nod.to(m_active ? math::clamp(std::atan2(-d.y, std::max(flat, 0.12f)), 0.0f, 1.05f) : 0.0f, away ? 11.0f : 9.0f, 1.0f, dt);
    m_glance.to(m_active && flat > 0.1f ? math::clamp(wrap(std::atan2(-d.x, -d.z) - q.yaw), -0.5f, 0.5f) : 0.0f, 8.0f, 1.0f, dt);
    return q;
}

void Searching::trunk(TrunkPose& body) const {
    const float on = math::saturate(m_on.at);
    body.head *= 1.0f - on;
    body.rest *= 1.0f - on;
    body.pelvis.x += 0.42f * m_bend.at - 0.10f * m_heave.at;
    body.chest.x += m_bend.at - 0.6f * m_heave.at;
    body.head += vec3(m_nod.at, m_glance.at, -0.4f * m_roll.at);
    body.chest.y += m_twist.at + 0.30f * m_side * on; // square to it
    body.chest.z += m_roll.at;
    body.ahead += m_ahead.at;
    body.across += m_across.at;
    body.height += 0.25f * m_heave.at;
}

} // namespace wl
