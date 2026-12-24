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
    // In the picture, and not behind your back: the camera stands far enough away to see those too.
    const auto facing = [&](const vec3& from) {
        const vec3 to = (at - from) * flat;
        const float l = glm::length(to);
        return l > 0.01f ? glm::dot(to / l, yawForward(yaw)) : 1.0f;
    };
    n.ahead = std::min(facing(eye), facing(feet) + 0.8f);
    return n;
}

void StaitheTalk::rest(float dt) {
    for (Heard& h : m_heard) h.age += dt;
}

void StaitheTalk::step(const std::vector<Neighbour>& near, float dt, const Say& say) {
    const auto find = [&](size_t who) {
        const auto it = std::find_if(near.begin(), near.end(), [&](const Neighbour& n) { return n.who == who; });
        return it == near.end() ? nullptr : &*it;
    };
    rest(dt);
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

    // --- And who could: the nearest that has something to say ---
    std::vector<const Neighbour*> could;
    for (const Neighbour& n : near)
        if (n.who == m_who || (n.far <= kNear && n.ahead >= kFacing && n.clear)) could.push_back(&n);
    std::sort(could.begin(), could.end(), [](const Neighbour* a, const Neighbour* b) { return a->far < b->far; });
    for (const Neighbour* n : could) {
        const bool same = n->who == m_who;
        if (same && !with) continue; // they are left behind
        if (m_who && !same && (m_shown < kRead || (with && n->far + kCloser > with->far))) continue;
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

vec2 captionAt(vec2 head, vec2 size, vec2 screen) {
    constexpr float kSide = 28.0f, kTop = 130.0f, kBottom = 180.0f; // what is kept free
    constexpr float kOver = 14.0f, kAside = 80.0f;                  // from the head
    vec2 at(head.x - 0.5f * size.x, head.y - kOver - size.y);
    if (at.y < kTop) at.x = head.x + kAside + size.x < screen.x - kSide ? head.x + kAside : head.x - kAside - size.x;
    const vec2 most = screen - vec2(kSide, kBottom) - size;
    return {std::max(std::min(at.x, most.x), kSide), std::max(std::min(at.y, most.y), kTop)};
}

} // namespace wl
