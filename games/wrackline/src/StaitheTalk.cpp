#include "StaitheTalk.h"
#include <algorithm>

namespace wl {

Neighbour neighbour(const StaitheFile& file, size_t who, const vec3& at, const StaitheNow& now, const vec3& feet, const vec3& eye, float yaw) {
    constexpr float kStand = 1.7f; // m round the place in front of a stall, as in StaitheFile::reach
    const StaitheFile::Person& p = file.folk[who];
    const vec3 flat(1, 0, 1);
    Neighbour n{.who = who, .far = glm::length((at - feet) * flat)};
    n.clear = file.sees(feet, at, now);
    if (!p.role.empty())
        for (const StaitheFile::Place& q : file.places) {
            if (q.detail != p.role) continue;
            const float off = glm::length((q.at - feet) * flat) - kStand;
            n.far = std::min(n.far, StaitheTalk::kNear + std::max(off, 0.0f));
            n.clear = n.clear || off <= 0.0f;
        }
    if (const StaitheFile::Place* open = p.role.empty() ? nullptr : file.reach(feet, yaw); open && open->detail == p.role)
        n.works = n.clear = true, n.far = std::min(n.far, StaitheTalk::kNear); // anywhere along their counter
    // In the picture, and not behind your back: the camera stands far enough away to see those too.
    const auto facing = [&](const vec3& from) {
        const vec3 to = (at - from) * flat;
        const float l = glm::length(to);
        return l > 0.01f ? glm::dot(to / l, yawForward(yaw)) : 1.0f;
    };
    n.facing = facing(feet);
    n.ahead = std::min(facing(eye), n.facing + 0.8f);
    return n;
}

void StaitheTalk::age(float dt) {
    for (Heard& h : m_heard) h.age += dt;
}

void StaitheTalk::rest(float dt) {
    age(dt);
    m_who.reset(); // a page may have taken you to another place
}

void StaitheTalk::check(const std::function<bool(size_t who, const std::string& line)>& holds) {
    std::erase_if(m_heard, [&](const Heard& h) {
        if (holds(h.who, h.line)) return false;
        if (h.who == m_who) m_who.reset();
        return true;
    });
}

void StaitheTalk::step(const std::vector<Neighbour>& near, float dt, const Say& say) {
    const auto find = [&](size_t who) {
        const auto it = std::find_if(near.begin(), near.end(), [&](const Neighbour& n) { return n.who == who; });
        return it == near.end() ? nullptr : &*it;
    };
    age(dt);
    for (Heard& h : m_heard) {
        const Neighbour* n = find(h.who);
        h.away = n && n->far < kLeave ? 0.0f : h.away + dt;
    }
    std::erase_if(m_heard, [](const Heard& h) { return h.away > kAway; });

    // --- The one who speaks ---
    const Neighbour* with = m_who ? find(*m_who) : nullptr;
    if (with && (with->far >= kLeave || with->ahead < kBeside)) with = nullptr;
    m_shown += dt;
    m_left = with ? kLinger : m_left - dt;
    if (m_left <= 0.0f) m_who.reset();

    // --- And who could: the first of them that has something to say ---
    const auto claim = [&](const Neighbour& n) {
        const float keeps = n.who == m_who ? 1.0f : 0.0f; // or it would change at every small turn
        if (n.far <= kClose + 0.3f * keeps && n.facing >= kFaced - 0.1f * keeps) return 2;
        return n.works ? 1 : 0;
    };
    const auto cost = [](const Neighbour& n) { return n.far + kTurn * (1.0f - n.facing); };
    std::vector<const Neighbour*> could;
    for (const Neighbour& n : near)
        if (n.who == m_who || (n.far <= kNear && n.ahead >= kFacing && n.clear)) could.push_back(&n);
    std::sort(could.begin(), could.end(), [&](const Neighbour* a, const Neighbour* b) {
        const int p = claim(*a), q = claim(*b);
        return p != q ? p > q : cost(*a) < cost(*b);
    });
    for (const Neighbour* n : could) {
        const bool same = n->who == m_who;
        if (same && !with) continue; // they are left behind
        if (m_who && !same) {
            if (m_shown < kRead) continue;
            if (with && (claim(*n) < claim(*with) || (claim(*n) == claim(*with) && cost(*n) + kCloser > cost(*with)))) continue;
        }
        auto h = std::find_if(m_heard.begin(), m_heard.end(), [&](const Heard& x) { return x.who == n->who; });
        if (h == m_heard.end()) h = m_heard.insert(h, {n->who, say(n->who)});
        else if (h->age > kAnew) h->line = say(n->who), h->age = 0.0f;
        if (h->line.empty()) {
            if (same) m_who.reset();
            continue;
        }
        if (!same) m_shown = 0.0f, m_left = kLinger;
        m_who = n->who;
        m_line = h->line;
        return;
    }
}

vec2 captionAt(const Head& of, vec2 size, vec2 screen, const Head& you) {
    constexpr float kSide = 28.0f, kTop = 130.0f, kBottom = 180.0f; // what is kept free
    constexpr float kOver = 14.0f, kAside = 80.0f;                  // from the head
    const auto half = [](const Head& h) { return std::max(0.45f * h.high, 12.0f); };
    const auto covers = [&](const vec2& at, const Head& h) { // that much of a head, in square units
        const vec2 lo(h.top.x - half(h), h.top.y - 2.0f), hi(h.top.x + half(h), h.top.y + std::max(h.high, 24.0f));
        const vec2 both = glm::min(at + size, hi) - glm::max(at, lo);
        return std::max(both.x, 0.0f) * std::max(both.y, 0.0f);
    };
    const vec2 over(of.top.x - 0.5f * size.x, of.top.y - kOver - size.y);
    const float aside = std::max(kAside, half(of) + kOver), past = half(you) + kOver;
    const vec2 most = screen - vec2(kSide, kBottom) - size;
    vec2 best = over;
    float least = 1.0e30f;
    for (const vec2& to : {over, vec2(you.top.x + past, over.y), vec2(you.top.x - past - size.x, over.y), // still over them, but past your head
                           vec2(of.top.x + aside, of.top.y), vec2(of.top.x - aside - size.x, of.top.y), vec2(over.x, you.top.y - kOver - size.y)}) {
        const vec2 at(std::max(std::min(to.x, most.x), kSide), std::max(std::min(to.y, most.y), kTop));
        // A strip far up or down is harder to tell whose it is than one a little to the side.
        const float cost = 20.0f * covers(at, of) + 10.0f * covers(at, you) + std::abs(at.x - over.x) + 3.0f * std::abs(at.y - over.y);
        if (cost < least) least = cost, best = at;
    }
    return best;
}

} // namespace wl
