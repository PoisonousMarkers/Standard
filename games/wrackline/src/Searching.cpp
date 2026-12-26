#include "Searching.h"
#include "PlayerModel.h"
#include "Props.h"

namespace wl {

namespace {

float wrap(float a) {
    while (a > math::kPi) a -= math::kTau;
    while (a < -math::kPi) a += math::kTau;
    return a;
}
float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}
float bump(float t, float a, float b, float c, float d) { return smooth((t - a) / (b - a)) * (1.0f - smooth((t - c) / (d - c))); }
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

const HandShape kOpen{0.14f, 0.10f, 0.12f}, kHook{0.52f, 0.50f, 0.30f}, kHeld{0.62f, 0.56f, 0.60f}, kFlat{0.08f, 0.06f, 0.15f}, kRest{0.30f, 0.26f, 0.25f};

// A hand's way of lying as one turn, and back.
quat turnOf(const Grasp& g) {
    const vec3 x = normal(g.palm, vec3(1, 0, 0)), y = normal(g.fingers - x * glm::dot(g.fingers, x), normal(glm::cross(x, vec3(0, 0, 1)), vec3(0, 1, 0)));
    return glm::normalize(glm::quat_cast(mat3(x, y, glm::cross(x, y))));
}
// How low the hips go and how far the back bends for hands at this height over the floor.
float along(const float (&key)[7], float height) {
    static constexpr float kAt[7] = {0.10f, 0.35f, 0.60f, 0.85f, 1.05f, 1.25f, 1.50f};
    int i = 0;
    while (i < 5 && height > kAt[i + 1]) ++i;
    return math::lerp(key[i], key[i + 1], math::saturate((height - kAt[i]) / (kAt[i + 1] - kAt[i])));
}
constexpr float kLow[7] = {1.0f, 0.90f, 0.58f, 0.24f, 0.10f, 0.05f, 0.02f}, kBend[7] = {1.00f, 0.92f, 0.74f, 0.52f, 0.30f, 0.14f, 0.06f};

} // namespace

void Searching::build(World& world, const Art& art) { m_scene = &world, m_art = &art; }

vec3 Searching::spot(float right, float up, float ahead) const { return vec3(m_stand.rim.x, m_v.at.y + up, m_stand.rim.z) + yawRight(m_facing) * right + yawForward(m_facing) * ahead; }

// --- Who takes what ---------------------------------------------------------------------------

float Searching::when(int part, float amount) const {
    const Opening::Part& p = m_v.how->parts[static_cast<size_t>(part)];
    float low = p.from, high = p.to;
    for (int i = 0; i < 12; ++i) (m_v.how->amount(part, 0.5f * (low + high)) < amount ? low : high) = 0.5f * (low + high);
    return 0.5f * (low + high);
}

void Searching::plan(const PlayerPose& p) {
    m_holds.clear();
    m_main = -1, m_door = Door::None, m_fromTop = true;
    m_first = m_side > 0.0f ? 1 : 0;
    if (!m_v.how) return;
    const Opening& o = *m_v.how;
    for (size_t i = 0; i < o.parts.size(); ++i) // of those on the body the one that is still on its way at the end
        if (o.parts[i].on < 0 && (m_main < 0 || o.parts[i].to > o.parts[static_cast<size_t>(m_main)].to + 0.01f)) m_main = static_cast<int>(i);
    const vec3 stand = m_v.local(m_stand.at);
    if (m_main >= 0) {
        const Opening::Part& part = o.parts[static_cast<size_t>(m_main)];
        const bool slides = glm::length(part.slide) > 0.1f;
        m_door = slides && std::abs(part.angle) < 0.1f ? Door::Drawer : slides ? Door::Shoved : std::abs(part.axis.y) > 0.7f ? Door::Swings : Door::Lid;
        m_fromTop = m_door != Door::Swings;
    }
    const auto dirOf = [&](const vec3& at, int part) { // where the part takes it first
        if (part < 0) return vec3(0.0f);
        const Opening::Part& q = o.parts[static_cast<size_t>(part)];
        const float t = math::lerp(q.from, q.to, 0.2f);
        return normal(vec3(o.pose(part, t) * vec4(at, 1.0f)) - vec3(o.pose(part, q.from) * vec4(at, 1.0f)), vec3(0, 0, -1));
    };
    const auto add = [&](int hand, int part, const vec3& at, const vec3& along, const vec3& off, float from, float to, Way how) {
        m_holds.push_back({hand, part, at, normal(along, vec3(1, 0, 0)), normal(off, vec3(0, 0, -1)), dirOf(at, part), from, to, how});
    };
    // A lid goes up all along its edge: the hands take it where they are.
    const auto slid = [&](vec3 at, const vec3& along, int hand) {
        const float out = hand ? -1.0f : 1.0f; // the right hand is at -X
        const float from = (at.x - stand.x) * out, to = math::clamp(from, 0.17f, 0.36f), most = m_v.half.x - 0.05f;
        if (std::abs(along.x) < 0.7f) return at;
        const float x = math::clamp(stand.x + out * to, -most, most);
        return at + along * ((x - at.x) / along.x);
    };
    bool taken[2] = {false, false};
    for (const Opening::Grip& g : o.grips) {
        int hand = g.hand, under = g.on;
        while (under >= 0 && o.parts[static_cast<size_t>(under)].on >= 0) under = o.parts[static_cast<size_t>(under)].on;
        const bool swings = under == m_main && m_door == Door::Swings, lifts = g.on == m_main && m_door == Door::Lid;
        if (hand < 0) hand = swings ? (g.at.x > o.parts[static_cast<size_t>(m_main)].hinge.x ? 0 : 1) : g.at.x > stand.x + 0.03f ? 0 : 1; // at a door the one that isn't at the hinge
        const vec3 at = lifts ? slid(g.at, g.along, hand) : g.at;
        const vec3 way = dirOf(at, g.on);
        const Way how = lifts ? Way::Lift : glm::dot(way, normal(g.off, vec3(0, 0, -1))) < -0.4f ? Way::Flat : Way::Hook;
        float to = g.to;
        if (swings && o.grips.size() == 1) to = std::min(to, when(m_main, 0.52f)); // then the other one has its edge
        else if (swings) to = std::min(to, when(under, 0.62f));
        if (lifts) to = std::min(to, when(m_main, 0.80f));
        if (m_door == Door::Drawer) to = 1.0f;
        add(hand, g.on, at, g.along, g.off, g.from, to, how);
        taken[hand] = true;
        if (swings) m_first = hand;
    }
    if (m_holds.empty() || (taken[0] && taken[1] && m_door != Door::Shoved)) return;
    // The other hand.
    const int other = taken[0] ? 1 : 0;
    const float out = other ? -1.0f : 1.0f;
    const Opening::Part& part = o.parts[static_cast<size_t>(std::max(m_main, 0))];
    const Hold first = m_holds.front();
    if (m_door == Door::Lid) add(other, m_main, slid(first.at, first.along, other), first.along, first.off, part.from, when(m_main, 0.80f), Way::Lift);
    else if (m_door == Door::Swings) {
        // It holds on to the box while the first one pulls, then has the edge of the door and pushes it to its stop.
        const float reach = first.at.x - part.hinge.x, wide = reach < 0.0f ? -1.0f : 1.0f;
        const float y = math::clamp(o.rim.y, 0.45f, 1.35f);
        const float t = when(m_main, 0.36f);
        if (m_v.mount > 0.5f) add(other, -1, {(m_v.half.x) * out, y - 0.05f, -0.4f * m_v.half.z}, {0, 1, 0}, {out, 0, 0}, 0.0f, t, Way::Flat);
        else add(other, -1, {o.rim.x, y + 0.04f, -m_v.half.z - 0.01f}, {0, 1, 0}, {0, 0, -1}, 0.0f, t, Way::Flat);
        add(other, m_main, {first.at.x + 0.045f * wide, first.at.y + 0.06f, part.hinge.z + 0.02f}, {0, 1, 0}, {wide, 0, 0}, when(m_main, 0.50f), 1.0f, Way::Edge);
    } else if (m_door == Door::Drawer) add(other, -1, {std::abs(o.rim.x) * out, o.rim.y, o.rim.z}, {1, 0, 0}, {0, 1, 0}, 0.0f, 1.0f, Way::Flat);
    else if (m_door == Door::Shoved) { // both shove it; the other hand lies on it all along
        const int left = first.hand == 1 ? 0 : 1;
        const float x = left ? -1.0f : 1.0f;
        add(left, m_main, {0.42f * m_v.half.x * x, o.rim.y + 0.005f, -0.45f * m_v.half.z}, {1, 0, 0}, {0, 1, 0}, 0.0f, part.falls < 1.0f ? when(m_main, 0.99f) : 1.0f, Way::Flat);
    }
    (void)p;
}

// --- The hands --------------------------------------------------------------------------------

Grasp Searching::graspOf(const Hold& h) const {
    const float t = m_v.open, out = h.hand ? 1.0f : -1.0f;
    const quat turn = glm::angleAxis(m_v.yaw, math::kUp), back = glm::inverse(turn);
    const mat4 moved = m_v.how->pose(h.part, t);
    const mat3 spin(moved);
    const vec3 into = -h.off, ahead = back * yawForward(m_facing), aside = back * yawRight(m_facing) * -out; // aside: towards the other hand
    vec3 at = h.at, palm, fingers;
    float free = 0.35f;
    switch (h.how) {
    case Way::Lift: {
        // Under the lip; as it goes over the hand turns round and pushes.
        const float over = math::lerp(0.35f, 2.0f, smooth(m_v.how->amount(h.part, t) / 0.85f));
        const vec3 under = 0.87f * into - vec3(0.0f, 0.5f, 0.0f);
        fingers = under * std::cos(over) + aside * std::sin(over);
        palm = 0.87f * vec3(0, 1, 0) + 0.5f * into;
        break;
    }
    case Way::Flat: {
        palm = into;
        const vec3 f = std::abs(into.y) > 0.7f ? ahead * 0.85f + aside * 0.4f : vec3(0, 0.8f, 0) + ahead * 0.5f + aside * 0.25f;
        fingers = f - into * glm::dot(f, into);
        free = 0.25f;
        break;
    }
    case Way::Edge: // round the edge of a door from behind
        palm = -0.55f * h.off - vec3(0, 0, 0.75f), fingers = vec3(0, 0.1f, 0) + 0.9f * vec3(-h.off.x, 0, 0) * 0.6f + vec3(0, 0.75f, 0.0f);
        free = 0.55f;
        break;
    default: {
        // The fingers close round the bar: from below what goes up or comes out, else from the side it goes to.
        vec3 v = glm::cross(into, h.along);
        const vec3 likes = std::abs(h.along.y) > 0.7f ? aside + 0.4f * h.way : vec3(0, 1, 0) * (h.way.y < -0.4f ? -1.0f : 1.0f);
        if (glm::dot(v, likes) < 0.0f) v = -v;
        palm = 0.50f * into + 0.86f * v, fingers = 0.86f * into - 0.50f * v;
        free = 0.45f;
    }
    }
    // The hand goes with the part, but a wrist lets some of the turn slip.
    const vec3 world(m_v.point(vec3(moved * vec4(at, 1.0f))));
    return {world, normal(turn * (spin * normal(fingers, ahead)), ahead), normal(turn * (spin * normal(palm, ahead)), ahead), free};
}

Searching::Aim Searching::openAim(int s) {
    const float lead = 0.20f / std::max(m_v.openTime, 0.2f) / 0.73f;
    const Hold *mine = nullptr, *before = nullptr;
    int index = 0, i = 0;
    for (const Hold& h : m_holds) {
        if (h.hand == s) {
            if (m_v.open < h.to && !mine) mine = &h, index = i;
            else if (!mine) before = &h;
        }
        ++i;
    }
    if (mine && m_v.open < mine->from - lead && before) return rimAim(s); // nothing to do for a moment
    if (!mine) {
        if (m_door != Door::None && s == m_first) { // over what is coming open, ready to go in
            Aim a = insideAim(s);
            return a;
        }
        return rimAim(s);
    }
    Aim a;
    a.at = graspOf(*mine);
    a.task = 10 + index;
    a.shape = mine->how == Way::Flat ? kFlat : mine->how == Way::Lift ? mix(kHook, kFlat, smooth((m_v.how->amount(mine->part, m_v.open) - 0.6f) / 0.3f)) : mine->how == Way::Edge ? kRest : kHeld;
    a.grabs = mine->how != Way::Flat;
    a.time = m_since < 0.12f ? 0.25f : 0.19f;
    a.round = -yawForward(m_facing) * 0.04f + vec3(0, 0.03f, 0);
    return a;
}

// On the edge, holding on.
Searching::Aim Searching::rimAim(int s) const {
    const float out = s ? 1.0f : -1.0f;
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing), up = math::kUp;
    Aim a;
    a.task = 61, a.time = 0.22f, a.round = up * 0.05f;
    if (m_v.kind == SearchView::Kind::Wreck) {
        a.at = {spot(0.29f * out, m_stand.brace, 0.0f), normal(up * 0.8f - right * (0.5f * out) + ahead * 0.3f, up), normal(ahead - up * 0.35f, ahead), 0.4f};
        a.shape = kFlat;
        return a;
    }
    if (m_v.kind == SearchView::Kind::Bag) {
        a.at = {spot(0.17f * out, 0.155f, 0.10f), normal(ahead - right * (0.6f * out) - up * 0.1f, ahead), -up, 0.25f};
        a.shape = kRest;
        return a;
    }
    const Opening& o = *m_v.how;
    const vec3 stand = m_v.local(m_stand.at);
    vec3 p = o.rim;
    if (m_fromTop) {
        // The edge goes on to both sides: before the shoulder of this hand.
        const float x = stand.x - 0.27f * out, most = m_v.half.x - 0.04f;
        p.x = m_door == Door::Shoved ? 0.6f * m_v.half.x * -out : math::clamp(x, -most, most);
        if (m_door == Door::Shoved) p.z *= 0.8f; // the rim goes round
        a.at = {m_v.point(p) + up * 0.012f, normal(ahead - right * (0.45f * out) - up * 0.15f, ahead), normal(-up - right * (0.2f * out), -up), 0.2f};
        a.shape = {0.42f, 0.40f, 0.35f};
    } else {
        // Beside a door: on the post it shuts on, or across it on the side of the hinge.
        const float other = 2.0f * o.inside.x - p.x;
        if ((p.x - o.inside.x) * -out < 0.0f) p.x = other;
        const float low = 0.35f + 0.45f * m_low.at;
        p.y = math::clamp(p.y, 0.5f, 1.6f - low);
        a.at = {m_v.point(p) - ahead * 0.01f, normal(up * 0.75f + ahead * 0.45f - right * (0.25f * out), up), normal(ahead - right * (0.35f * out), ahead), 0.35f};
        a.shape = kRest;
    }
    return a;
}

// A wreck: one hand holds on to the hull, the other one gets hold of a plate, pulls until it gives, and pushes it aside.
Searching::Aim Searching::plateAim(int s) const {
    const bool pulls = (s == 1) == (m_side > 0.0f);
    const float out = s ? 1.0f : -1.0f, t = math::saturate((m_v.progress - 0.24f) / 0.76f);
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing);
    if (!pulls) return rimAim(s);
    Aim a;
    const float gives = 0.62f;
    const float tug = bump(t, 0.04f, 0.13f, 0.17f, 0.27f) + bump(t, 0.32f, 0.41f, 0.45f, 0.54f), off = smooth((t - gives) / 0.14f), aside = smooth((t - gives - 0.12f) / 0.22f);
    a.at = {spot(0.08f * out + 0.26f * out * aside, m_stand.work - 0.02f + 0.03f * tug + 0.10f * off - 0.14f * aside, 0.01f - 0.045f * tug - 0.24f * off + 0.08f * aside),
            normal(ahead * 0.8f - math::kUp * 0.35f - right * (0.35f * out), ahead), normal(ahead * 0.35f + math::kUp * 0.85f - right * (0.25f * out), math::kUp), 0.45f};
    a.shape = mix(kHook, kHeld, std::max(tug, off));
    a.task = 41, a.time = 0.24f, a.grabs = true;
    return a;
}

// A lost pack: one hand pins it down, the other one pulls the zip open and lays the flap over.
Searching::Aim Searching::bagAim(int s) {
    const int zips = m_side > 0.0f ? 1 : 0;
    const float t = m_there;
    if (t > 0.92f) return insideAim(s);
    const float out = s ? 1.0f : -1.0f;
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing), up = math::kUp;
    if (s != zips) return rimAim(s);
    Aim a;
    const float zip = smooth((t - 0.24f) / 0.34f), flap = smooth((t - 0.60f) / 0.28f);
    a.at = {spot((-0.15f + 0.32f * zip) * out + 0.05f * out * flap, 0.185f + 0.02f * zip + 0.13f * std::sin(math::kPi * flap), 0.13f + 0.06f * std::sin(math::kPi * zip) - 0.16f * flap),
            normal(ahead * 0.8f - up * 0.5f - right * (0.2f * out), ahead), normal(-up * 0.8f - right * (0.5f * out), -up), 0.6f};
    a.shape = {0.62f, 0.50f, 0.75f};
    a.task = 45, a.time = 0.22f, a.grabs = true;
    return a;
}

vec3 Searching::place(int n, int s) const {
    const float out = s ? 1.0f : -1.0f, r = chance(n, 1), d = chance(n, 2), t = chance(n, 3);
    if (m_v.kind == SearchView::Kind::Wreck) return spot(0.10f * out + 0.10f * r, std::max(m_stand.work - 0.06f + 0.07f * d, 0.10f), 0.10f + 0.04f * t);
    if (m_v.kind == SearchView::Kind::Bag) return spot(0.05f * out + 0.07f * r, 0.07f + 0.02f * d, 0.17f + 0.05f * t);
    const Opening& o = *m_v.how;
    const vec3 stand = m_v.local(m_stand.at);
    vec3 p = o.inside + o.insideHalf * vec3(0.0f, m_fromTop ? -0.35f + 0.35f * d : 0.55f * d, m_fromTop ? -0.25f + 0.40f * t : -0.10f + 0.3f * t);
    const float most = std::max(o.insideHalf.x - 0.05f, 0.03f);
    p.x = o.inside.x + math::clamp(stand.x - (0.13f + 0.13f * r) * out - o.inside.x, -most, most);
    if (m_door == Door::Shoved) p.y = std::max(p.y, o.rim.y - 0.20f + 0.04f * d), p.z = 0.02f + 0.06f * t; // deep and narrow, from above: as far as an arm goes over the rim
    return m_v.point(p);
}

// Things turn up one after another: a hand goes in, feels for it, closes on it, brings it up and puts it away while the other one goes in.
Searching::Aim Searching::insideAim(int s) {
    const float out = s ? 1.0f : -1.0f;
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing), up = math::kUp;
    const auto turn = [&](int n) { return (n + m_first) & 1; };
    const bool idle = !m_v.searching && !m_v.opening;
    Aim a;
    const vec3 mouth = m_fromTop ? up : -ahead;
    const auto in = [&](int n, float busy, float quick) {
        const float q = m_clock * quick + 2.0f * out;
        a.at.at = place(n, s) + (right * (0.018f * std::sin(q)) + up * (0.015f * std::sin(1.7f * q + 1.0f)) + ahead * (0.018f * std::sin(1.3f * q))) * busy;
        a.at.fingers = m_fromTop ? normal(ahead * 0.45f - up * 0.9f, -up) : normal(ahead * 0.95f - up * 0.25f, ahead);
        a.at.palm = normal(right * (-0.7f * out) + (m_fromTop ? ahead * 0.35f : -up * 0.6f), -up);
        a.at.free = 0.55f;
    };
    if (idle) {
        // Nothing more to come: now and then it moves something, and looks.
        const float beat = 2.1f;
        const int slow = static_cast<int>(m_done / beat);
        const float f = m_done / beat - static_cast<float>(slow);
        const int n = m_n + slow;
        if (turn(n) == s && f > 0.10f && f < 0.66f) {
            in(n + 40, 0.7f, 5.0f);
            a.shape = mix(kOpen, kHeld, 0.45f + 0.35f * std::sin(6.0f * m_done));
            a.task = 100 + 4 * n, a.time = 0.34f, a.round = mouth * 0.09f;
            return a;
        }
        if (turn(m_n - 1) != s || m_sinceFound > 0.30f || m_n == 0) {
            a = rimAim(s);
            a.time = 0.36f;
            return a;
        }
    }
    const int n = m_n;
    const float f = m_v.opening ? 0.0f : m_v.find;
    if (!idle && turn(n) == s) {
        Hand& h = m_hands[static_cast<size_t>(s)];
        if (f < 0.58f) {
            in(n, m_v.opening ? 0.3f : 1.0f, 13.0f);
            if (m_v.opening) a.at.at += mouth * 0.12f; // over it already
            a.shape = mix(kOpen, kHeld, smooth((f - 0.42f) / 0.12f));
            a.task = m_v.opening ? 99 : 100 + 4 * n, a.time = m_v.opening ? 0.24f : n == 0 ? 0.13f : 0.17f, a.round = mouth * (m_v.opening ? 0.10f : m_fromTop ? 0.12f : 0.03f);
            if (f > 0.50f) h.item = m_v.item;
        } else {
            // Up before the chest, to look at.
            const vec3 middle = 0.5f * (m_shoulder[0] + m_shoulder[1]);
            a.at = {middle + ahead * 0.33f + right * (0.10f * out) - up * 0.17f, normal(ahead * 0.55f + up * 0.35f - right * (0.55f * out), ahead), normal(up * 0.55f - ahead * 0.55f - right * (0.5f * out), up), 0.75f};
            a.shape = kHeld;
            a.task = 101 + 4 * n, a.time = 0.24f, a.round = mouth * (m_fromTop ? 0.10f : 0.05f);
        }
        return a;
    }
    if (n > 0 && turn(n - 1) == s && m_sinceFound < 0.30f) { // away with it: round to the side of the pack, or into the pouch on the hip
        const bool pack = (n % 3) == 1;
        const float hips = m_feet.y + math::lerp(0.98f, 0.50f, m_low.at);
        if (pack) a.at = {vec3(m_feet.x, hips + 0.10f, m_feet.z) + right * (0.27f * out) + ahead * (0.6f * m_ahead.at - 0.07f), normal(-ahead * 0.7f - up * 0.6f, -ahead), normal(-right * out, -right * out), 0.8f}, a.round = right * (0.10f * out);
        else a.at = {vec3(m_feet.x, hips - 0.03f, m_feet.z) + right * (0.215f * out) + ahead * (0.05f + 0.6f * m_ahead.at), normal(-up * 0.9f + ahead * 0.2f, -up), normal(-right * out, -right * out), 0.7f}, a.round = right * (0.08f * out);
        a.shape = mix(kHeld, kOpen, smooth((m_sinceFound - 0.20f) / 0.08f));
        a.task = 102 + 4 * n, a.time = 0.26f;
        return a;
    }
    return rimAim(s);
}

void Searching::work(int s, Grasp& hand, HandShape& shape, const vec3& shoulder, float length) {
    Hand& h = m_hands[static_cast<size_t>(s)];
    const float dt = m_dt;
    m_shoulder[static_cast<size_t>(s)] = shoulder;
    const bool trigger = (s == 1) == (m_side > 0.0f);
    Aim a;
    a.at = hand, a.shape = shape, a.time = m_active ? 0.18f : 0.23f;
    if (m_active && m_v.kind == SearchView::Kind::Control) {
        if (m_v.handles) {
            const auto& grip = *m_v.handles;
            const bool paired = glm::dot(grip.span, grip.span) > 0.0f;
            if (!trigger || (paired && m_gunOut > 0.44f)) {
                const float side = s ? 1.0f : -1.0f;
                const float heading = m_v.contact == SearchView::Contact::Rail ? m_facing : 0.0f;
                a.at = {m_v.at + side * grip.span, yawForward(heading), grip.opposed ? side * grip.palm : grip.palm, 0.32f};
                a.task = 19;
                a.shape = mix(kHook, kHeld, grip.effort);
                a.grabs = true;
                a.time = 0.25f;
                a.round = 0.05f * side * yawRight(heading) + 0.09f * math::kUp;
            }
        } else if (!trigger) {
            const vec3 forward = yawForward(m_facing);
            const bool low = m_v.contact == SearchView::Contact::PushDown || m_v.contact == SearchView::Contact::Rail;
            a.at = {m_v.at, low ? forward : math::kUp, low ? -math::kUp : forward, 0.25f};
            a.task = 18;
            a.grabs = m_v.contact == SearchView::Contact::Handle || m_v.contact == SearchView::Contact::Rail;
            a.shape = a.grabs ? kHeld : kOpen;
            a.time = 0.26f;
            a.round = math::kUp * 0.08f;
        }
    } else if (m_active && (!trigger || m_gunOut > 0.44f || h.task != 0)) // until then it has the gun
        a = m_v.kind == SearchView::Kind::Bag ? bagAim(s) : m_v.kind == SearchView::Kind::Wreck ? (m_v.opening ? plateAim(s) : insideAim(s)) : m_v.opening ? openAim(s) : insideAim(s);
    h.on = a.task >= 10 && a.task < 40;
    h.aim = a.at.at;
    h.lack = 0.0f;
    if (a.task != 0) { // no further than the arm goes
        const vec3 d = a.at.at - shoulder;
        const float far = glm::length(d), most = 0.985f * length;
        if (far > most) a.at.at = shoulder + d * (most / far), h.lack = far - most;
    }
    const quat to = turnOf(a.at);
    if (a.task != h.task) {
        const bool jump = !h.known || (m_fresh && a.task != 0);
        const vec3 goes = a.task == 0 ? m_velocity : vec3(0.0f);
        h.off = jump ? vec3(0.0f) : h.last - a.at.at, h.push = jump ? vec3(0.0f) : (h.speed - goes);
        h.turnOff = jump ? quat(1, 0, 0, 0) : h.turn * glm::inverse(to);
        if (h.turnOff.w < 0.0f) h.turnOff = -h.turnOff;
        h.freeFrom = h.free;
        h.time = a.time + 0.10f * std::max(glm::length(h.off) - 0.45f, 0.0f), h.round = jump ? vec3(0.0f) : a.round * math::saturate(glm::length(h.off) / 0.25f);
        if (!jump) { // not past the shoulder: there an arm has nowhere to go
            const vec3 way = a.at.at - h.last, on = h.last + way * math::saturate(glm::dot(shoulder - h.last, way) / std::max(glm::dot(way, way), 1e-4f)), off = on - shoulder;
            const float out = s ? 1.0f : -1.0f, near = 0.36f - glm::length(off);
            if (near > 0.0f) h.round += normal(off * 3.0f + yawForward(m_facing) + yawRight(m_facing) * (0.8f * out) + math::kUp * 0.2f, math::kUp) * near;
        }
        h.u = jump ? 1.0f : 0.0f;
        h.task = a.task;
    }
    if (h.task == 0 && h.u >= 1.0f) { // free: it does what it is told
        if (dt > 1e-5f && h.known) h.speed = (hand.at - h.last) / dt;
        h.last = hand.at, h.turn = to, h.free = hand.free, h.shape = shape, h.known = true;
        return;
    }
    h.u = std::min(h.u + dt / h.time, 1.0f);
    const float u = h.u, u3 = u * u * u, left = 1.0f - u3 * (10.0f + u * (6.0f * u - 15.0f)), slope = u + u3 * (-6.0f + u * (8.0f - 3.0f * u));
    vec3 now = a.at.at + h.off * left + h.push * (h.time * slope) + h.round * (16.0f * u * u * (1.0f - u) * (1.0f - u));
    const vec3 d = now - shoulder;
    if (const float far = glm::length(d); far > length) now = shoulder + d * (length / far);
    else if (constexpr float kRoom = 0.36f; far < kRoom) { // right at the shoulder an elbow wouldn't know where to go
        const float out = s ? 1.0f : -1.0f, w = a.task == 0 ? left : 1.0f;
        const vec3 clear = shoulder + normal(d + (yawForward(m_facing) + yawRight(m_facing) * (0.6f * out)) * (0.4f * (kRoom - far)), math::kUp) * (0.8f * kRoom + 0.2f * far * far / kRoom);
        now = math::lerp(now, clear, w);
    }
    if (dt > 1e-5f && h.known) {
        h.speed = (now - h.last) / dt;
        if (const float v = glm::length(h.speed); v > 5.0f) h.speed *= 5.0f / v;
    }
    h.last = now, h.known = true;
    h.turn = glm::normalize(glm::slerp(quat(1, 0, 0, 0), h.turnOff, left) * to);
    h.free = math::lerp(a.at.free, h.freeFrom, left);
    h.shape = mix(h.shape, a.grabs && u < 0.78f ? kOpen : a.shape, 1.0f - std::exp(-26.0f * dt));
    hand = {now, h.turn * vec3(0, 1, 0), h.turn * vec3(1, 0, 0), h.free};
    shape = h.shape;
}

void Searching::drawn(int s, const vec3& palm, const quat& turn, float opacity) {
    Hand& h = m_hands[static_cast<size_t>(s)];
    // It is there from the moment the hand shuts until it is in the pouch, or let go.
    const bool has = !h.item.empty() && h.task >= 100 && !(h.task % 4 == 2 && h.u > 0.90f) && !(h.task % 4 == 0 && h.u < 0.5f);
    if (!has && h.task != 0 && h.task % 4 != 0) h.item.clear();
    if (h.task == 0 || h.task == 61) h.item.clear();
    if (!m_scene || !m_art || !m_art->cube) return;
    const bool show = has && opacity > 0.5f;
    if (show && h.shows != h.item) {
        if (h.shown != kNullEntity) m_scene->destroyWithChildren(h.shown);
        h.shows = h.item;
        h.shown = m_scene->create(Transform{});
        m_scene->add<NoInterpolation>(h.shown);
        const std::optional<Prop> model = propOf(*m_art, h.item, {});
        if (model) {
            const vec3 half = model->bounds.halfExtents();
            const float size = std::min(1.0f, 0.085f / std::max({half.x, half.y, half.z, 0.01f})); // what is too big for a hand is drawn smaller
            for (const PropPart& p : model->parts) {
                const Entity e = m_scene->create(Transform::fromMatrix(glm::scale(mat4(1.0f), vec3(size)) * glm::translate(mat4(1.0f), -model->bounds.center()) * p.rest));
                m_scene->add<NoInterpolation>(e);
                m_scene->add<MeshRenderer>(e, p.mesh, p.material);
                m_scene->setParent(e, h.shown, false);
            }
        } else {
            Material m;
            m.color = vec4(color::hex(0x6f6a63), 1.0f), m.metallic = 0.5f, m.roughness = 0.5f;
            const Entity e = m_scene->create(Transform{vec3(0.0f), quat(1, 0, 0, 0), vec3(0.07f, 0.05f, 0.11f)});
            m_scene->add<NoInterpolation>(e);
            m_scene->add<MeshRenderer>(e, m_art->cube, m);
            m_scene->setParent(e, h.shown, false);
        }
    }
    if (h.shown == kNullEntity) return;
    Transform& t = m_scene->get<Transform>(h.shown);
    const float out = s ? 1.0f : -1.0f;
    t.position = palm + turn * vec3(-0.035f * out, -0.015f, 0.0f), t.rotation = turn;
    for (const Entity e : m_scene->children(h.shown))
        if (auto* r = m_scene->tryGet<MeshRenderer>(e)) r->visible = show;
}

// --- The body ---------------------------------------------------------------------------------

void Searching::bodyFor(const PlayerPose& p, float dt) {
    const vec3 ahead = yawForward(m_facing), right = yawRight(m_facing), up = math::kUp;
    const Opening* o = m_v.how;
    float ahead1 = 0.0f, across = 0.0f, twist = 0.0f, roll = 0.0f, low = 0.0f, bend = 0.0f;
    vec3 work = m_stand.rim + up * m_stand.work;
    m_quick = 11.0f;
    // Where the hands have to be, and what the parts ask of the body.
    float sink = 0.0f, lean = 0.0f;
    if (m_v.kind == SearchView::Kind::Case && m_v.opening && !m_holds.empty()) {
        vec3 sum(0.0f);
        float all = 0.0f;
        const float t = m_v.open;
        for (const Hold& h : m_holds) {
            if (t > h.to || (t < h.from - 0.25f && all > 0.0f)) continue;
            const vec3 at = m_v.point(vec3(o->pose(h.part, t) * vec4(h.at, 1.0f)));
            const float w = h.part >= 0 ? 1.0f : 0.25f;
            sum += at * w, all += w;
            if (h.part < 0) continue;
            const Opening::Part& part = o->parts[static_cast<size_t>(h.part)];
            const float out = h.hand ? 1.0f : -1.0f;
            const vec3 step = m_v.point(vec3(o->pose(h.part, t + 0.02f) * vec4(h.at, 1.0f))) - m_v.point(vec3(o->pose(h.part, t - 0.02f) * vec4(h.at, 1.0f)));
            const float goes = math::saturate(glm::length(step) / 0.045f), first = bump(t, part.from - 0.14f, part.from - 0.01f, part.from + 0.03f, part.from + 0.16f);
            const vec3 way = goes > 0.02f ? normal(step, vec3(0.0f)) : glm::angleAxis(m_v.yaw, up) * h.way;
            const float share = h.how == Way::Lift || m_holds.size() == 2 ? 0.6f : 1.0f, v = goes * share, strain = first * share;
            const float pull = std::max(-glm::dot(way, ahead), 0.0f), push = std::max(glm::dot(way, ahead), 0.0f), rise = std::max(way.y, 0.0f), down = std::max(-way.y, 0.0f), side = glm::dot(way, right);
            sink += 0.10f * strain * (rise + 0.6f * pull) + 0.14f * v * down;
            lean -= (0.10f * v + 0.05f * strain) * pull, lean += 0.07f * v * push;
            ahead1 -= (0.075f * v + 0.035f * strain) * pull, ahead1 += 0.05f * v * push;
            twist -= out * (0.30f * v + 0.12f * strain) * pull * (h.how == Way::Lift ? 0.0f : 1.0f);
            twist -= 0.16f * side * v;
            across += 0.045f * side * v + 0.02f * out * v * down;
            roll -= out * 0.12f * v * down + 0.07f * side * v;
        }
        if (all > 0.0f) work = sum / all;
        else work = m_v.point(o->inside);
    } else if (m_v.kind == SearchView::Kind::Case && o) {
        work = m_v.point({m_v.local(m_stand.at).x, math::lerp(o->inside.y, o->rim.y, m_fromTop ? 0.65f : 0.3f), math::lerp(o->inside.z, -m_v.half.z, 0.5f)});
        if (m_door == Door::Drawer) work = m_v.point(o->inside + vec3(m_v.local(m_stand.at).x, 0.05f, 0.0f));
    } else work += ahead * (m_v.kind == SearchView::Kind::Bag ? 0.15f : 0.05f);

    const float height = work.y - m_feet.y;
    const auto curve = [&](float h) {
        low = along(kLow, h), bend = along(kBend, h);
        if (o && o->low == 1 && h < 0.80f) low = std::max(low, m_v.opening ? 0.60f : 0.86f);
        if (o && o->low == 0) low = std::min(low, 0.34f);
    };
    curve(height);
    const bool deep = m_v.kind == SearchView::Kind::Case && o && !m_v.opening && m_fromTop && m_door != Door::Drawer;
    if (deep) { // the hips up and the shoulders over the edge: the arm goes down into it
        low = math::clamp(1.41f - 1.5f * o->rim.y, 0.12f, 0.80f);
        bend = 0.92f;
    }
    // Shoulders where the arms reach it with bent elbows.
    const float far = glm::dot(work - m_feet, ahead), lacks = far - (0.05f + 0.52f * std::sin(bend)) - 0.50f;
    if (lacks > 0.0f && !deep) {
        const float more = std::min(0.8f * lacks, 0.40f);
        bend += more, ahead1 += math::clamp(lacks - 0.35f * more, 0.0f, 0.20f);
    } else ahead1 += math::clamp(0.5f * lacks, -0.06f, 0.10f);
    low += sink, bend += lean;
    if (m_v.handles) {
        const auto& grip = *m_v.handles;
        const float side = glm::dot(work - m_feet, right);
        across += 0.46f * side;
        roll += grip.span.y * grip.effort;
        low += 0.085f * grip.effort;
        // Make room for bent elbows as a drawer or a lever comes in towards the chest.
        const float back = smooth((0.56f - far) / 0.22f);
        ahead1 -= 0.08f * back;
        bend -= 0.27f * back;
    }
    // What is still out of reach the whole body goes after, that shoulder first.
    float lack = 0.0f, side1 = 0.0f;
    for (size_t s = 0; s < 2; ++s)
        if (const Hand& h = m_hands[s]; h.on && h.lack > lack) lack = h.lack, side1 = s ? 1.0f : -1.0f;
    m_reaches = math::clamp(m_reaches + (lack > 0.005f ? 16.0f * lack : -2.5f * m_reaches) * dt, 0.0f, 0.42f);
    if (side1 != 0.0f) m_reachSide = side1;
    bend += 0.85f * m_reaches, ahead1 += 0.45f * m_reaches, twist += 0.9f * m_reachSide * m_reaches, low += 0.6f * m_reaches * math::saturate(3.0f * (0.75f - height));

    // --- Looking through it: towards the hand that is in there ---
    m_look = work;
    if (!m_v.opening) {
        const Hand &l = m_hands[0], &r = m_hands[1];
        const auto in = [](const Hand& h) { return h.task >= 99 && h.task % 4 == 0 ? 1.0f : 0.0f; };
        const auto shows = [](const Hand& h) { return h.task >= 99 && h.task % 4 == 1 && !h.item.empty(); };
        const float at = in(l) - in(r);
        const float lively = m_v.searching ? 1.0f : 0.6f;
        across += -0.055f * at * lively + 0.012f * std::sin(0.8f * m_clock), twist += -0.30f * at * lively, roll += 0.17f * at * lively;
        bend += 0.10f * std::max(in(l), in(r)) * lively + 0.04f * chance(m_n, 8) + 0.015f * std::sin(1.3f * m_clock);
        low += 0.04f * chance(m_n, 9);
        if (shows(l) || shows(r)) bend -= deep ? 0.34f : 0.14f, m_look = shows(r) ? r.last : l.last;
        else if (at != 0.0f) m_look = at > 0.0f ? l.last : r.last;
        else m_look = work + right * (0.14f * std::sin(0.9f * m_clock) + 0.08f * chance(static_cast<int>(m_done / 1.3f), 4));
        if (!m_v.searching && at == 0.0f) bend -= deep ? 0.30f : 0.10f; // it rests
    } else if (m_v.kind == SearchView::Kind::Wreck) { // leans back into the pull
        const Hand& h = m_hands[m_side > 0.0f ? 1 : 0];
        const float back = h.task == 41 ? math::saturate(glm::dot(m_stand.rim - h.aim, ahead) / 0.2f) : 0.0f;
        bend -= 0.26f * back, ahead1 -= 0.16f * back, twist -= 0.34f * back * m_side, low += 0.10f * back;
        m_look = h.last;
    } else if (!m_holds.empty()) { // at the hands, and past them at what comes open
        const float t = m_v.open;
        const float inside = smooth((t - 0.70f) / 0.25f);
        m_look = math::lerp(work, m_v.point(o->inside), inside);
    }

    // --- Out of the way of a door that swings ---
    if (m_door == Door::Swings && o && m_main >= 0) {
        for (size_t i = 0; i < o->parts.size(); ++i) {
            const Opening::Part& part = o->parts[i];
            if (std::abs(part.axis.y) < 0.7f || part.on >= 0) continue;
            float wide = 0.0f; // as far as it is known to go: to the grips on it
            for (const Opening::Grip& g : o->grips) {
                int under = g.on;
                while (under >= 0 && o->parts[static_cast<size_t>(under)].on >= 0) under = o->parts[static_cast<size_t>(under)].on;
                if (under == static_cast<int>(i)) wide = std::abs(g.at.x - part.hinge.x) > std::abs(wide) ? g.at.x - part.hinge.x : wide;
            }
            wide *= 1.12f;
            const mat4 pose = o->pose(static_cast<int>(i), std::min(m_v.open + 0.06f, 1.0f));
            const auto flat = [&](float x) { const vec3 q = m_v.point(vec3(pose * vec4(part.hinge.x + x, part.hinge.y, part.hinge.z, 1.0f))) - m_feet; return vec2(glm::dot(q, right), glm::dot(q, ahead)); };
            const vec2 a = flat(0.0f), b = flat(wide), me(across, 0.05f + ahead1 + 0.56f * std::sin(bend)), d = b - a;
            const vec2 on = a + d * math::saturate(glm::dot(me - a, d) / std::max(glm::dot(d, d), 1e-4f)), away = me - on;
            const float gap = glm::length(away), need = 0.36f - gap;
            if (need <= 0.0f || gap < 1e-3f) continue;
            const vec2 go = away / gap * need;
            across += math::clamp(go.x, -0.10f, 0.10f);
            const float back = std::min(go.y, 0.0f);
            ahead1 += std::max(back, -0.10f), bend += math::clamp(1.6f * (back + 0.10f), -0.35f, 0.0f);
        }
    }

    // On the way there it is still up, and sinks into the last step.
    m_arrives = m_arrives && p.stepsUp;
    if (m_arrives || m_near < 1.0f) {
        const float to = glm::length(vec2(m_stand.at.x - m_feet.x, m_stand.at.z - m_feet.z));
        const float near = m_arrives ? smooth(1.0f - (to - 0.10f) / 0.75f) : 1.0f;
        m_near = math::damp(m_near, near, 30.0f, dt);
        low *= m_near, bend = math::lerp(0.22f, bend, m_near), ahead1 *= m_near, twist *= m_near;
    }
    if (m_v.kind == SearchView::Kind::Control && m_v.contact == SearchView::Contact::Press) {
        // The last step closes the distance. Reaching with the whole trunk puts the helmet through the shutter.
        bend = std::min(bend, 0.14f);
        ahead1 = std::min(ahead1, 0.035f);
        twist = math::clamp(twist, -0.12f, 0.12f);
    }
    m_lowNow = math::clamp(low, 0.02f, 1.0f), m_bendNow = math::clamp(bend, -0.05f, 1.15f), m_aheadNow = math::clamp(ahead1, -0.14f, 0.24f);
    m_acrossNow = math::clamp(across, -0.12f, 0.12f), m_twistNow = math::clamp(twist, -0.5f, 0.5f), m_rollNow = math::clamp(roll, -0.25f, 0.25f);

    // Things that come to a stop shake who holds them.
    if (m_v.opening && m_main >= 0 && m_openWas < 0.97f && m_v.open >= 0.97f && m_v.how) m_shake.speed += m_door == Door::Drawer ? 1.5f : m_door == Door::Lid ? 0.7f : 0.5f;
    if (m_v.opening && m_main >= 0 && m_v.how) {
        const float from = m_v.how->parts[static_cast<size_t>(m_main)].from + 0.05f;
        if (m_openWas < from && m_v.open >= from) m_heave.speed += m_door == Door::Lid ? 1.0f : 0.45f; // it breaks loose
    }
    m_openWas = m_v.open;
}

PlayerPose Searching::begin(const PlayerPose& p, float dt) {
    if (m_fresh && p.search.id >= 0) { // seen for the first time in the middle of it: there already
        m_yawWas = p.yaw;
        PlayerPose still = p;
        still.stepsUp = false;
        m_fresh = false;
        for (int i = 0; i < 90; ++i) begin(still, 1.0f / 60.0f);
        m_fresh = true;
    }
    PlayerPose q = p;
    m_dt = dt;
    m_clock += dt;
    m_feet = p.feet, m_velocity = {p.velocity.x, 0.0f, p.velocity.z};
    const bool can = (p.motion.fluid || p.search.handles.has_value()) && p.alive && p.state == MoveState::Ground && p.search.id >= 0;
    const float speed = glm::length(m_velocity);
    m_stepped = p.stepsUp ? 0.0f : m_stepped + dt;
    m_still = speed > 0.6f && m_stepped > 0.12f ? 0.0f : m_still + dt; // the last of its own steps still carries it
    const bool was = m_active;
    m_active = can && (p.search.kind == SearchView::Kind::Control || m_still > 0.02f || p.stepsUp);
    if (m_active) {
        const bool other = !was || m_v.id != p.search.id, steps = m_v.phase() != p.search.phase();
        m_v = p.search;
        if (steps) { // back before what comes, or in to it
            const Stand s = standBefore(m_v, p.feet, p.world, &m_stand.at);
            m_stand.at = s.at;
        }
        if (other) {
            m_side = p.side < 0.0f ? -1.0f : 1.0f;
            m_stand = standBefore(m_v, p.feet, p.world);
            plan(p);
            m_since = m_there = m_done = 0.0f, m_n = 0, m_sinceFound = 9.0f, m_foundWas = m_v.found;
            m_near = p.stepsUp ? 0.0f : 1.0f, m_arrives = p.stepsUp, m_openWas = m_v.open;
            for (Hand& h : m_hands) h.item.clear();
            m_reaches = 0.0f;
        }
        if (m_v.kind == SearchView::Kind::Control)
            m_stand = {p.feet, p.yaw, vec3(m_v.at.x, p.feet.y, m_v.at.z), m_v.at.y - p.feet.y};
        // From where it really stands.
        const vec3 to = m_stand.rim - yawForward(m_stand.facing) * 0.0f - p.feet;
        const float far = glm::length(vec2(to.x, to.z)), wide = far > 0.30f && !p.stepsUp ? 0.6f * smooth((far - 0.30f) / 0.3f) : 0.0f;
        m_facing = m_stand.facing + wide * wrap(std::atan2(-to.x, -to.z) - m_stand.facing);
        if (far > 1.45f && !p.stepsUp) m_active = false; // nobody works on what is out of reach
        m_since += dt, m_sinceFound += dt;
        if (!p.stepsUp) m_there += dt;
        if (m_v.found != m_foundWas) m_foundWas = m_v.found, ++m_n, m_sinceFound = 0.0f;
        m_done = m_v.opening || m_v.searching ? 0.0f : m_done + dt;
    }
    if (m_active) bodyFor(p, dt);
    else m_lowNow = m_bendNow = m_aheadNow = m_acrossNow = m_twistNow = m_rollNow = 0.0f, m_quick = 11.0f;

    // --- And how it gets there ---
    const bool away = !m_active, hurry = away && (p.aim > 0.0f || p.sinceShot < 0.2f);
    if (was && away) m_leaving = 0.45f;
    m_leaving = away && !hurry ? std::max(m_leaving - dt, 0.0f) : 0.0f;
    m_on.to(m_active ? 1.0f : 0.0f, 13.0f, 1.0f, dt);
    const float on = math::saturate(m_on.at);
    if (!m_fresh) m_turn.at -= on * wrap(p.yaw - m_yawWas); // it stays where it is while you look about
    m_yawWas = p.yaw, m_fresh = false;
    m_turn.to(m_active ? m_turn.at + wrap(wrap(m_facing - p.yaw) - m_turn.at) : 0.0f, away ? 12.0f : 11.0f, 1.0f, dt);
    m_lowTo.to(m_lowNow, 34.0f, 1.0f, dt), m_bendTo.to(m_bendNow, 34.0f, 1.0f, dt); // it sets off softly
    m_low.to(m_lowTo.at, 1.2f * m_quick, 0.9f, dt), m_bend.to(m_bendTo.at, 1.2f * m_quick, 0.9f, dt), m_ahead.to(m_aheadNow, 1.1f * m_quick, 0.95f, dt);
    m_across.to(m_acrossNow, 9.0f, 0.9f, dt), m_twist.to(m_twistNow, 11.0f, 0.85f, dt), m_roll.to(m_rollNow, 10.0f, 0.85f, dt);
    m_heave.to(0.0f, 14.0f, 0.45f, dt), m_shake.to(0.0f, 24.0f, 0.30f, dt);
    if (on < 1e-3f && !m_active && std::abs(m_turn.at) < 1e-3f && std::abs(m_low.at) < 1e-3f) return q;
    q.yaw = p.yaw + m_turn.at;
    q.crouch = math::saturate(p.crouch + (1.0f - p.crouch) * m_low.at);
    q.pitch = p.pitch * (1.0f - on);
    if (m_active) q.sprinting = false, q.load.active = false, q.reload = q.change = 1.0f, q.aim = 0.0f;
    q.gunLowered = p.gunLowered || m_active || m_leaving > 0.33f; // the hand is back at the gun first

    // The head looks at the hands.
    const vec3 eye = q.feet + yawForward(q.yaw) * (0.10f + 0.62f * std::sin(m_bend.at)) + vec3(0, math::lerp(1.0f, 0.5f, q.crouch) + 0.66f * std::cos(m_bend.at), 0), d = m_look - eye;
    const float flat = glm::length(vec2(d.x, d.z));
    m_nod.to(m_active ? math::clamp(std::atan2(-d.y, std::max(flat, 0.12f)), -0.1f, 1.05f) : 0.0f, away ? 11.0f : 10.0f, 1.0f, dt);
    m_glance.to(m_active && flat > 0.1f ? math::clamp(wrap(std::atan2(-d.x, -d.z) - q.yaw), -0.55f, 0.55f) : 0.0f, 9.0f, 1.0f, dt);
    return q;
}

void Searching::trunk(TrunkPose& body) const {
    const float on = math::saturate(m_on.at);
    body.head *= 1.0f - on;
    body.rest *= 1.0f - on;
    body.pelvis.x += 0.42f * m_bend.at - 0.10f * m_heave.at;
    body.pelvis.y += 0.35f * m_twist.at;
    body.chest.x += m_bend.at - 0.6f * m_heave.at + 0.8f * m_shake.at;
    body.head += vec3(m_nod.at, m_glance.at, -0.4f * m_roll.at);
    body.chest.y += m_twist.at + 0.30f * m_side * on; // square to it
    body.chest.z += m_roll.at;
    body.ahead += m_ahead.at + 0.35f * m_shake.at;
    body.across += m_across.at;
    body.height += 0.25f * m_heave.at;
}

} // namespace wl
