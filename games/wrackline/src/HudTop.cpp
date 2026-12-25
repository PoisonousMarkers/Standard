#include "HudTop.h"
#include "HudHazard.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace wl {

using namespace hud;

namespace {

// What lies where, in units from the upper edge.
constexpr float kTop = 22.0f, kTape = kTop + 3.0f, kTapeHigh = 44.0f, kTab = 67.0f, kClock = 90.0f, kSaid = 191.0f;
constexpr vec2 kClockSize(320.0f, 96.0f), kTabSize(106.0f, 24.0f), kStrip(100.0f, 50.0f); // as in tools/art/wrackline_ui/hud_top.py
constexpr vec2 kMount(58.0f, 150.0f), kPocket(9.0f, 17.0f), kInsert(40.0f, 116.0f);
constexpr float kStripEnd = 22.0f;           // of its ends, which are not stretched
constexpr float kLeftWide = 330.0f, kRightWide = 440.0f, kAllWide = 496.0f; // of the plates: lost pack, ways out, all of them
constexpr float kPageWide = 690.0f;          // from the right edge to the left one of the pack's page (PackScreen.cpp)
constexpr float kEdge = HudInk::kShell;
constexpr float kQuiet = 0.80f, kQuietWords = 1.0f; // what is left of a part in a fight: of its plate, and of what is on it. Less glass
                                                     // turns to mud on a bright sky, and what is written has to stay as it is
constexpr float kFightStays = 3.0f, kNewStays = 6.0f; // s: after a fight; a part with something new
constexpr float kNewsHigh = 58.0f, kNewsMost = 470.0f; // a plate of what happens
const vec4 kCourse = color::hex(0xdc8fbd, 1.0f);     // the magenta of the map's ink, light enough to be read on graphite
constexpr float kNear = 30.0f;               // m: this close a way out has its mark over it without a key
constexpr double kLastMinutes = 180.0;       // s: nothing steps back any more
constexpr double kAlarm = 120.0;             // s: the time stands on ceramic
constexpr float kLarger = 1.2f;              // what is on ceramic, against what it was
constexpr float kDegree = 6.6f;              // units on the compass
constexpr float kSpotFades = 0.16f;          // of the screen's height, around the middle: marks step back there

const char* signOf(ExitKind k) {
    constexpr const char* kSigns[] = {"exit_gate", "exit_skip", "exit_boat", "exit_hatch"};
    return kSigns[static_cast<size_t>(k)];
}
bool usable(const RaidHudState::Exit& e) { return e.now || e.open; }

// Text that may lie between two pixels, for what glides. HudInk puts lines on whole ones.
void gliding(HudInk& ink, const std::string& t, vec2 middle, float points, vec4 colour, bool bold) {
    TextFormat f;
    f.font = bold ? ink.c->boldFont() : ink.c->font();
    f.size = points;
    f.color = colour;
    f.rich = false;
    const TextLayout laid = layoutText(t, f);
    ink.l->text(laid, (middle - vec2(0.5f * laid.size.x, 0.5f * laid.size.y + 0.02f * points)) * ink.k, ink.alpha, static_cast<size_t>(-1), ink.k);
}

// A sign on an eight-sided piece of shell. Full: it can be used. A rim only: not now. `beats`: it is on its way or here.
void badge(HudInk& ink, vec2 middle, float r, const TextureRef& picture, vec4 colour, bool full, float beats = 0.0f, bool open = false) {
    static const char* const kFull = "hud/top_badge.png";
    static const char* const kRim = "hud/top_badge_rim.png";
    const auto eight = [&](const char* file, float reach, vec4 c) {
        reach *= 20.0f / 18.75f; // the picture has room around it
        if (const TextureRef t = art(file)) ink.stretched(t, middle - vec2(reach), vec2(2.0f * reach), c);
        else ink.box(middle - vec2(reach), vec2(2.0f * reach), c, 0.4f * reach);
    };
    if (beats > 0.0f) { // one that opens, once a second and a half
        const float t = std::fmod(ink.time, 1.5f) / 1.5f;
        eight(kRim, r + 2.0f + 9.0f * ease(t), fade(colour, beats * 0.8f * (1.0f - t)));
    }
    eight(kFull, r + (open ? 2.6f : 1.8f), fade(kInk, open ? 0.8f : 0.55f));
    if (full) eight(kFull, r, colour);
    else {
        eight(kFull, r, kGraphite);
        eight(kRim, r, fade(colour, 0.75f));
    }
    const float in = r * 0.62f;
    ink.picture(picture, middle - vec2(in), vec2(2.0f * in), full ? kInk : fade(colour, 0.9f));
}

// Where two pieces of a picture meet has to be between two pixels, or a line shows there.
float whole(const HudInk& ink, float units) { return std::round(units * ink.k) / ink.k; }

bool wayOut(const RaidHudState::News& n) { return n.sign.rfind("exit_", 0) == 0; }
// White; blue only for a way out that is there to be used, red only when it hunts you.
vec4 newsColour(const RaidHudState::News& n) { return n.hostile ? kRed : n.on && !n.danger && wayOut(n) ? kPlayer : kCream; }

// One short, soft dip now and then, for the one plate that is an alarm.
float soft(const HudInk& ink) {
    const float u = std::fmod(ink.time, 5.0f) / 0.7f;
    return u < 1.0f ? 1.0f - 0.24f * std::sin(0.5f * kTurn * u) * std::sin(0.5f * kTurn * u) : 1.0f;
}

// Which way it is from where you look: up is straight ahead.
void compassArrow(HudInk& ink, vec2 middle, float angle, vec4 colour) {
    const vec2 d = toward(angle);
    ink.wedge(middle + d * 9.5f, angle, 19.0f, 7.5f, colour);
}

} // namespace

void HudTop::start(const RaidHudState& s) {
    m = s;
    m_age = m_all = m_now = m_hurry = m_soon = m_done = 0.0f;
    m_pack = s.lostPack ? 1.0f : 0.0f;
    m_page = s.packOpen ? 1.0f : 0.0f;
    m_taskAge = 100.0f;
    m_taskLine.clear();
    m_told.clear();
    m_heardShown = 0.0f;
    m_fight = m_aims = m_placeAge = 0.0f;
    std::fill(std::begin(m_new), std::end(m_new), 0.0f);
    std::fill(std::begin(m_loud), std::end(m_loud), 1.0f);
    m_phase = s.hazard ? s.hazard->phase() : "";
    m_place = s.place;
}

float HudTop::loudness(int part, bool words) const { return math::lerp(words ? kQuietWords : kQuiet, 1.0f, m_loud[part]); }
bool HudTop::lowHere() const { return m_soon > 0.0f; }
bool HudTop::lowTime() const { return m.length - m.seconds < kAlarm && m_hurry > 0.0f && m_soon <= 0.0f; }

void HudTop::update(const RaidHudState& s, const std::vector<size_t>& near, float dt) {
    const auto go = [dt](float& v, bool on, float seconds) { v = math::saturate(v + (on ? dt : -dt) / seconds); };
    m_age += dt;
    go(m_all, s.all, 0.16f);
    go(m_pack, s.lostPack, 0.25f);
    go(m_page, s.packOpen, 0.15f);
    go(m_now, std::any_of(s.exits.begin(), s.exits.end(), [](const Exit& e) { return e.now; }), 0.25f);
    m_hurry = s.length - s.seconds < kLastMinutes ? m_hurry + dt : 0.0f;
    m_soon = s.hazard && s.hazard->here().soon ? m_soon + dt : 0.0f;
    if (s.task && s.task->line != m_taskLine) m_taskLine = s.task->line, m_taskAge = 0.0f;
    if (!s.task) m_taskLine.clear();
    m_taskAge += dt;
    go(m_done, s.task && s.task->done, 0.2f);
    for (Told& t : m_told) t.now = false;
    for (const RaidHudState::News& n : s.news) {
        auto t = std::find_if(m_told.begin(), m_told.end(), [&](const Told& o) { return !o.now && o.news.head == n.head; });
        if (t == m_told.end()) t = m_told.insert(m_told.end(), Told{});
        t->news = n, t->now = true;
    }
    for (Told& t : m_told) go(t.shown, t.now, 0.25f), t.on = t.news.on ? t.on + dt : 0.0f;
    std::erase_if(m_told, [](const Told& t) { return !t.now && t.shown <= 0.0f; });
    { // Of what you hear the one you look towards is named. It holds until another is clearly nearer to that, and one goes before the next comes.
        const RaidHudState::Heard* best = nullptr;
        const auto off = [&](const RaidHudState::Heard& h) { return std::abs(h.angle) - (h.mark.id == m_heard.id && m_heardShown > 0.0f ? 0.14f : 0.0f); };
        for (const RaidHudState::Heard& h : s.heard)
            if (h.mark.kind == HeardMark::Kind::Machine && !h.mark.name.empty() && h.mark.shown > 0.5f && off(h) < 0.45f && (!best || off(h) < off(*best))) best = &h;
        if (best && (m_heardShown <= 0.0f || best->mark.id == m_heard.id)) m_heard = best->mark;
        go(m_heardShown, best && best->mark.id == m_heard.id, 0.18f);
    }
    // Who is in a fight looks at the middle. A glance along the gun is none yet.
    m_aims = s.aim > 0.5f ? m_aims + dt : 0.0f;
    const bool hostile = std::any_of(s.dangers.begin(), s.dangers.end(), [](const RaidHudState::Danger& d) { return d.hostile; });
    const bool hurt = s.body >= 0.0f && m.body >= 0.0f && s.body < m.body - 0.5f;
    m_fight = hostile || hurt || m_aims > 0.4f ? kFightStays : std::max(m_fight - dt, 0.0f);
    for (float& t : m_new) t = std::max(t - dt, 0.0f);
    if (const std::string phase = s.hazard ? s.hazard->phase() : ""; phase != m_phase) m_phase = phase, m_new[Clock] = m_new[Place] = kNewStays;
    m_placeAge = s.place == m_place ? 0.0f : m_placeAge + dt;
    if (m_placeAge > 0.8f) m_place = s.place, m_new[Place] = kNewStays; // not at every step along a border
    const bool comes = std::any_of(s.exits.begin(), s.exits.end(), [](const Exit& e) { return e.now; }), last = m_hurry > 0.0f;
    if (comes) m_new[Ways] = 1.0f;
    const bool all = s.all || m_fight <= 0.0f;
    for (int i = 0; i < Parts; ++i) {
        const bool loud = all || m_new[i] > 0.0f || (last && i != Place) || (i == Place && m_soon > 0.0f);
        go(m_loud[i], loud, s.all ? 0.16f : loud ? 0.9f : 0.5f);
    }
    m = s;
    m_near = near;
}

void HudTop::draw(HudInk& ink, const RaidSays& says) const {
    const float before = ink.alpha;
    ink.alpha = before * ease(m_age / 0.5f);
    if (!m.packOpen) world(ink);
    compass(ink);
    clock(ink);
    float left = lostPack(ink, place(ink));
    if (!m.packOpen) left = news(ink, left);
    m_foot[0] = left, m_foot[1] = 0.0f;
    if (!m.packOpen) {
        m_foot[1] = ways(ink);
        m_foot[0] = task(ink, left);
    }
    said(ink, says);
    ink.alpha = before;
}

// A card that turns behind a fixed line: the tab under it says the bearing in figures.
void HudTop::compass(HudInk& ink) const {
    const float x = 0.5f * ink.size.x;
    // Whatever else shows up here, it doesn't change its width. Only the pack's page is wider than all of that.
    const float most = std::clamp(x - kSideMargin - kAllWide - kStripEnd - 14.0f, 60.0f, 396.0f), half = math::lerp(most, std::clamp(x - kPageWide - kStripEnd - 8.0f, 60.0f, most), ease(m_page));
    const float open = ease((m_age - 0.1f) / 0.7f);  // it opens from the middle when a raid begins
    {
        const vec2 at(x - half * open - kStripEnd, kTop), size(2.0f * (half * open + kStripEnd), kStrip.y);
        ink.glow(at + vec2(3.0f, 2.0f), size - vec2(6.0f, 0.0f), vec4(0.0f, 0.0f, 0.0f, 0.30f), 8.0f, 12.0f);
        if (const TextureRef t = art("hud/top_tape.png")) {
            const float u = kStripEnd / kStrip.x, x0 = whole(ink, at.x), x1 = whole(ink, at.x + kStripEnd), x2 = whole(ink, at.x + size.x - kStripEnd), x3 = whole(ink, at.x + size.x);
            ink.stretched(t, {x0, at.y}, {x1 - x0, size.y}, vec4(1.0f), {0.0f, 0.0f}, {u, 1.0f});
            ink.stretched(t, {x1, at.y}, {x2 - x1, size.y}, vec4(1.0f), {u, 0.0f}, {1.0f - u, 1.0f});
            ink.stretched(t, {x2, at.y}, {x3 - x2, size.y}, vec4(1.0f), {1.0f - u, 0.0f}, {1.0f, 1.0f});
        } else ink.box(at, size, fade(kGraphite, 0.92f), 4.0f);
    }
    const float bearing = math::degrees(m.heading), foot = kTape + kTapeHigh;
    const auto seen = [&](float d) { return math::saturate((half * open - std::abs(d)) / (0.26f * half)); };

    struct Pin {
        float d;
        const Exit* exit;
        int what; // 0 way out, 1 lost pack, 2 task, 3 what happens, 4 your course
        float rank;
        const RaidHudState::News* news = nullptr;
    };
    const auto colourOf = [](const Pin& p) { return p.what == 0 ? kPlayer : p.what == 4 ? kCourse : p.what == 3 ? newsColour(*p.news) : kCream; };
    std::vector<Pin> pins;
    const auto pin = [&](const Spot& s, const Exit* e, int what, float rank) { pins.push_back({math::degrees(s.angle) * kDegree, e, what, rank}); };
    if (m.lostPack) pin(m.packSpot, nullptr, 1, 1.0f);
    if (m.task && m.task->where && m.task->compass && !m.task->done) pin(*m.task->where, nullptr, 2, 0.0f);
    if (m.course) pin(*m.course, nullptr, 4, 1.5f);
    for (const RaidHudState::News& n : m.news)
        if (n.distance >= 0.0f) pins.push_back({math::degrees(n.angle) * kDegree, nullptr, 3, n.on ? 0.7f : 1.2f, &n});
    for (size_t i = 0; i < m.exits.size(); ++i) {
        const auto at = std::find(m_near.begin(), m_near.end(), i);
        if (m.all ? usable(m.exits[i]) || at != m_near.end() : at != m_near.end()) pin(m.exits[i].spot, &m.exits[i], 0, m.exits[i].now ? 0.5f : 2.0f + m.exits[i].distance);
    }
    std::stable_sort(pins.begin(), pins.end(), [](const Pin& a, const Pin& b) { return a.rank < b.rank; });
    const float edge = half - 30.0f;
    // Those out of its reach wait at its ends, side by side, the one that will come in first on the inside: it only slides
    // on when its turn comes. Of all others one covers what is under it.
    int waits[2] = {0, 0};
    std::vector<std::pair<const Pin*, float>> places;
    for (const Pin& p : pins)
        if (std::abs(p.d) <= edge || waits[p.d > 0.0f]++ < 3) places.push_back({&p, p.d});
    waits[0] = waits[1] = 0;
    std::vector<size_t> order(places.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return std::abs(places[a].second) > std::abs(places[b].second); });
    float room[2] = {edge, edge};
    for (const size_t i : order) {
        float& d = places[i].second;
        const int side = d > 0.0f;
        if (std::abs(d) <= room[side]) continue;
        d = std::copysign(room[side], d);
        room[side] -= 31.0f;
        ++waits[side];
    }

    const float before = ink.alpha;
    const int first = static_cast<int>(std::floor((bearing - half / kDegree) / 5.0f)), last = static_cast<int>(std::ceil((bearing + half / kDegree) / 5.0f));
    for (int i = first; i <= last; ++i) {
        const float d = (static_cast<float>(5 * i) - bearing) * kDegree, a = seen(d);
        if (a <= 0.0f) continue;
        ink.alpha = before * a;
        const int degree = ((5 * i) % 360 + 360) % 360;
        const bool main = degree % 45 == 0, third = degree % 15 == 0;
        // The marks differ by their width, as on a gauge: what is wide is a point of the compass.
        const vec2 mark = main ? vec2(3.4f, 11.0f) : third ? vec2(1.7f, 9.0f) : vec2(1.3f, 6.0f);
        ink.box({x + d - 0.5f * mark.x, foot - mark.y}, mark, main ? kWhite : third ? fade(kSoft, 0.85f) : fade(kSoft, 0.5f));
        float gap = std::accumulate(places.begin(), places.end(), 1.0e3f, [&](float g, const auto& p) { return std::min(g, std::abs(p.second - d)); });
        if (waits[d > 0.0f] > 0 && std::abs(d) > edge - 14.0f) gap = 0.0f; // nothing behind the hook beside those that wait
        ink.alpha *= math::saturate((gap - 26.0f) / 10.0f) * math::saturate((std::abs(d) - 24.0f) / 10.0f); // the middle one is on the tab
        if (ink.alpha <= 0.0f) continue;
        if (main) {
            constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            gliding(ink, kPoints[degree / 45], {x + d, kTape + 19.0f}, degree % 90 == 0 ? 25.0f : 22.0f, kWhite, true);
        } else if (third) {
            gliding(ink, std::to_string(degree), {x + d, kTape + 19.0f}, kSmall, fade(kSoft, 0.80f), false);
        }
    }
    ink.alpha = before * open;
    for (auto it = places.rbegin(); it != places.rend(); ++it) {
        const auto& [p, d] = *it;
        if (std::abs(d) > half * open - 12.0f) continue; // the tape is not there yet
        const vec2 at(x + d, kTape + 19.0f);
        const bool waiting = std::abs(p->d) > std::abs(d) + 0.5f;
        const float r = 13.0f;
        if (p->what == 0) badge(ink, at, r, sign(signOf(p->exit->kind)), kPlayer, usable(*p->exit), p->exit->now ? 1.0f : 0.0f);
        else if (p->what == 3) badge(ink, at, r, sign(p->news->sign), colourOf(*p), p->news->on, p->news->on && p->news->danger ? 1.0f : 0.0f);
        else if (p->what == 4) badge(ink, at, r, sign("course"), kCourse, true);
        else badge(ink, at, r, sign(p->what == 1 ? "pack" : "contracts"), kCream, true);
        const float side = p->d > 0.0f ? 1.0f : -1.0f;
        if (waiting) {
            if (std::abs(d) > edge - 1.0f) ink.chevron({x + d + side * (r + 13.0f), at.y}, side * 0.25f * kTurn, 6.5f, colourOf(*p), 2.6f);
        } else {
            ink.box({at.x - 1.2f, at.y + r}, {2.4f, foot - at.y - r}, colourOf(*p));
            if (p->what == 4 && std::abs(d) > 48.0f) { // how far, beside it, on the side away from the middle, where there is room
                const float w = ink.measure(metres(m.course->metres), kSmall).x, from = d + side * (r + 5.0f), to = from + side * w;
                const bool free = std::abs(to) < half - 6.0f && std::none_of(places.begin(), places.end(), [&](const auto& o) { return o.first != p && o.second > std::min(from, to) - 20.0f && o.second < std::max(from, to) + 20.0f; });
                if (free) {
                    ink.box({x + std::min(from, to) - 2.0f, kTape + 9.0f}, {w + 4.0f, 22.0f}, kGraphite, 2.0f);
                    gliding(ink, metres(m.course->metres), {x + 0.5f * (from + to), kTape + 19.0f}, kSmall, kCourse, false);
                }
            }
        }
    }
    // Machines have their own row, along the upper edge: what you only hear, who looks for you, who hunts you, each over the last.
    // Those out of its reach wait at its ends, on one another.
    const float reach = half - 12.0f;
    const auto along = [&](float angle) { return std::clamp(math::degrees(angle) * kDegree, -reach, reach); };
    bool heardAt[2] = {false, false};
    for (const RaidHudState::Heard& h : m.heard) {
        const float d = along(h.angle);
        if (std::abs(d) >= reach && std::exchange(heardAt[d > 0.0f], true)) continue; // the nearest speaks for them there
        drawHeard(ink, h.mark, {x + d, kTape + 10.5f}, h.mark.shown * (std::abs(d) >= reach ? 0.6f : 0.9f));
    }
    for (const bool hostile : {false, true})
        for (const RaidHudState::Danger& w : m.dangers) {
            if (w.hostile != hostile) continue;
            const float d = along(w.angle), size = hostile ? 1.0f : 0.60f + 0.25f * math::saturate(w.notice);
            ink.wedge({x + d, kTape + 12.5f * size}, 0.5f * kTurn, 14.5f * size, 11.5f * size, kInk);
            ink.wedge({x + d, kTape + 10.0f * size}, 0.5f * kTurn, 12.0f * size, 8.5f * size, hostile ? kRed : kWhite);
        }
    if (m_heardShown > 0.0f) { // in the corner between the tape and the clock, always there
        const float points = 19.0f, wide = heardWidth(ink, m_heard, points), from = x + 0.5f * kClockSize.x + 12.0f;
        if (from + wide + 20.0f < ink.size.x - kSideMargin - kAllWide || half + kStripEnd > 0.5f * kClockSize.x + 32.0f + wide) {
            ink.alpha = before * ease(m_heardShown);
            ink.plate({from, kTop + kStrip.y + 6.0f}, {wide + 20.0f, 30.0f});
            sayHeard(ink, m_heard, {from + 10.0f, kTop + kStrip.y + 21.0f}, points);
        }
    }
    ink.alpha = before; // the tab it is read at lies on the clock's lip, under the marks
}

// How this raid runs, from left to right, you on it, and the time that is left. What runs there is the map's hazard; without
// one it is a straight track.
void HudTop::clock(HudInk& ink) const {
    const float x = 0.5f * ink.size.x;
    const vec2 at(x - 0.5f * kClockSize.x, kClock);
    // Where the pack's page reaches under it, on a narrow screen, only the time stays.
    const float bare = x + 0.5f * kClockSize.x > ink.size.x - kPageWide ? ease(m_page) : 0.0f;
    const float before = ink.alpha, quiet = 1.0f - m_loud[Clock], body = before * (1.0f - bare);
    ink.alpha = body * loudness(Clock);
    ink.glow(at + vec2(8.0f, 4.0f), kClockSize - vec2(16.0f, 6.0f), vec4(0.0f, 0.0f, 0.0f, 0.36f), 18.0f, 14.0f);
    if (const TextureRef t = art("hud/top_clock.png")) ink.stretched(t, at, kClockSize);
    else ink.box(at, kClockSize, kGraphite, 8.0f);
    ink.alpha = before;
    {   // The bearing, over its lip: the point of the compass and the figure, "SE 132". A notch on its edge is the line it is read at.
        const vec2 tab(x - 0.5f * kTabSize.x, kTab);
        if (const TextureRef t = art("hud/top_tab.png")) ink.stretched(t, tab, kTabSize);
        else ink.box(tab, kTabSize, kCeramic);
        ink.wedge({x, kTab - 6.5f}, 0.0f, 8.5f, 6.5f, kInk);
        ink.wedge({x, kTab - 4.5f}, 0.0f, 6.0f, 4.2f, kPlayer);
        const int degree = ((static_cast<int>(std::lround(math::degrees(m.heading))) % 360) + 360) % 360;
        constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        char degrees[8];
        std::snprintf(degrees, sizeof(degrees), "%03d", degree);
        ink.line(kPoints[((degree * 2 + 45) / 90) % 8], {x - 8.0f, kTab + 11.0f}, 19.0f, kInk, HudInk::Right, HudInk::Bold);
        ink.figures(degrees, {x - 1.0f, kTab + 11.0f}, 20.0f, kInk, HudInk::Left);
    }

    const HudHazard* hazard = m.hazard.get();
    HudHazard::Window w{at.x + 40.0f, kClockSize.x - 80.0f, kClock + 63.0f, 45.0f};
    ink.alpha = body * math::lerp(1.0f, 0.40f, quiet);
    w.now = m.length > 0.0 ? math::saturate(static_cast<float>(m.seconds / m.length)) : 0.0f;
    w.grown = ease((m_age - 0.2f) / 0.9f);
    const auto point = [&](float share) { return vec2(w.at(share), w.base - (hazard ? w.high * hazard->level(share) : 4.5f)); };
    if (hazard) hazard->course(ink, w);
    else {
        // A piece for every five minutes, counted from the end.
        const float five = static_cast<float>(300.0 / std::max(m.length, 300.0));
        for (float to = 1.0f; to > 0.001f; to -= five) {
            const float from = std::max(to - five, 0.0f), a = w.at(from) + 1.5f, b = w.at(std::min(to, w.grown)) - 1.5f, you = std::clamp(w.at(w.now), a, std::max(a, b));
            if (b <= a) continue;
            ink.box({a, w.base - 8.0f}, {b - a, 7.0f}, fade(kSoft, 0.17f), 1.0f);
            if (b - you > 0.5f) ink.box({you, w.base - 8.0f}, {b - you, 7.0f}, fade(kCream, 0.92f), 1.0f);
        }
    }
    // Minutes: one mark each, a wide one every five.
    const int minutes = static_cast<int>(std::lround(m.length / 60.0));
    for (int i = 0; i <= minutes; ++i) {
        const int before = minutes - i; // counted from the end, as the time is
        const float share = static_cast<float>(60.0 * i / std::max(m.length, 1.0));
        if (share > w.grown) break;
        const bool five = before % 5 == 0;
        ink.crisp({w.at(share) - (five ? 1.2f : 0.5f), w.base + 2.0f}, {five ? 2.4f : 1.0f, five ? 7.0f : 4.0f}, share < w.now ? kPast : five ? kCream : fade(kSoft, 0.7f));
    }
    // When the ways out that show will close: a blue pin at that time.
    double told = -1000.0;
    for (const size_t i : m_near) {
        if (i >= m.exits.size() || m.exits[i].closes >= kNever || !usable(m.exits[i]) || std::abs(m.exits[i].closes - told) < 25.0) continue;
        told = m.exits[i].closes;
        const float share = static_cast<float>((m.seconds + told) / std::max(m.length, 1.0));
        const float in = math::saturate((m_age - 1.0f) / 0.3f);
        if (share > 1.0f || in <= 0.0f || w.wide * std::min(share - w.now, 1.0f - share) < 8.0f) continue; // in the last minutes there is no room for it
        const vec2 p = point(share);
        ink.crisp({p.x - 1.0f, p.y}, {2.0f, w.base + 9.0f - p.y}, fade(kPlayer, in));
        ink.box(p - vec2(5.0f), vec2(10.0f), fade(kPlayer, in), 5.0f, 1.5f, fade(kInk, in));
    }
    // The end: whoever is still there then does not get out.
    const float tall = hazard ? w.high + 2.0f : 16.0f;
    ink.crisp({w.at(1.0f) - 1.5f, w.base - tall}, {4.0f, tall + 9.0f}, kCream);
    // You.
    const vec2 you = point(std::min(w.now, w.grown));
    ink.crisp({you.x - 1.5f, you.y}, {3.0f, w.base + 11.0f - you.y}, kWhite);
    ink.box(you - vec2(5.5f), vec2(11.0f), kWhite, 5.5f, 1.8f, kInk);

    std::string phase = hazard ? hazard->phase() : "Time left";
    for (char& ch : phase) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    ink.line(phase, {x, w.base + 18.0f}, kSmall, fade(hazard && hazard->urgent() ? kWhite : kSoft, (hazard && hazard->urgent() ? 1.0f : 0.9f) * (1.0f - quiet)), HudInk::Middle, HudInk::Narrow);

    ink.alpha = before; // the figures stay
    const double left = std::max(m.length - m.seconds, 0.0);
    const std::string time = hud::clock(left);
    const vec2 middle(x, kClock + 36.0f);
    if (bare > 0.0f) {
        const float wide = ink.figuresWidth(time, 37.0f) + 30.0f;
        ink.alpha = before * bare;
        ink.plate({middle.x - 0.5f * wide, middle.y - 19.0f}, {wide, 38.0f});
        ink.alpha = before;
    }
    if (quiet > 0.0f && bare < 1.0f) {
        const float wide = ink.figuresWidth(time, 37.0f);
        ink.glow(middle - vec2(0.5f * wide, 15.0f), {wide, 30.0f}, vec4(0.03f, 0.04f, 0.045f, 0.75f * quiet), 8.0f, 9.0f);
    }
    if (lowTime()) {
        // Time to get out: the window is ceramic, the figures larger and in ink. It beats three times when it turns, and
        // once now and then.
        const float points = 37.0f * kLarger, wide = std::max(ink.figuresWidth(time, points) + 34.0f, 150.0f);
        const float strength = (0.7f + 0.3f * HudInk::pulses(static_cast<float>(kAlarm - left))) * soft(ink);
        ink.low({middle.x - 0.5f * wide, middle.y - 20.0f}, {wide, 40.0f}, strength);
        ink.figures(time, middle, points, kInk, HudInk::Middle);
    } else {
        ink.figures(time, middle, 37.0f, kWhite, HudInk::Middle);
    }
}

// Where you are. With a hazard its instrument stands beside it, in a mount of the suit, and says how it is with this place.
float HudTop::place(HudInk& ink) const {
    const HudHazard* hazard = m.hazard.get();
    const HudHazard::Here here = hazard ? hazard->here() : HudHazard::Here{};
    const std::string more = hazard ? hazard->more() : "";
    const float before = std::exchange(ink.alpha, ink.alpha * loudness(Place));
    const vec2 at(kSideMargin, kTop), box(at.x + (hazard ? 40.0f : 0.0f), kTop);
    const bool pale = lowHere();
    const float larger = pale ? kLarger : 1.0f; // on ceramic
    const float inner = hazard ? 41.0f : kEdge + 16.0f, wordsWide = ink.measure(here.words, 21.0f * larger).x, least = here.words.empty() ? 120.0f : 196.0f, timeWide = here.time.empty() ? 0.0f : 12.0f + ink.figuresWidth(here.time, 24.0f * larger);
    const float full = ink.measure(m.place, 27.0f, HudInk::Bold).x, points = full > 360.0f ? std::max(27.0f * 360.0f / full, kSmall) : 27.0f; // a long one keeps off the compass
    float w = std::max({full * points / 27.0f, wordsWide + timeWide, least});
    if (m.all) w = std::max(w, ink.measure(more, kSmall).x);
    const float high = (here.words.empty() ? 50.0f : pale ? 90.0f : 86.0f) + (more.empty() ? 0.0f : 30.0f * m_all);
    if (hazard) ink.plate(box, {inner + w + 24.0f, high});
    else ink.block(box, {inner + w + 24.0f, high}, HudInk::Left);
    const float plate = std::exchange(ink.alpha, before * loudness(Place, true));
    const float tx = box.x + inner;
    ink.line(m.place, {tx, box.y + 25.0f}, points, kWhite, HudInk::Left, HudInk::Bold);
    const float row = box.y + 61.0f;
    if (pale) ink.low({tx - 9.0f, row - 17.0f}, {wordsWide + timeWide + 18.0f, 35.0f}, (0.7f + 0.3f * HudInk::pulses(m_soon)) * soft(ink));
    ink.line(here.words, {tx, row}, 21.0f * larger, pale ? kInk : here.soon ? kWhite : kSoft);
    if (!here.time.empty()) ink.figures(here.time, {tx + wordsWide + 12.0f, row}, 24.0f * larger, pale ? kInk : kWhite);
    if (m_all > 0.01f && !more.empty()) {
        const float full = std::exchange(ink.alpha, ink.alpha * m_all);
        ink.line(more, {tx, box.y + 90.0f}, kSmall, kSoft);
        ink.alpha = full;
    }
    if (!hazard) {
        ink.alpha = before;
        return box.y + high + 12.0f;
    }
    ink.alpha = plate;
    ink.glow(at + vec2(4.0f, 4.0f), kMount - vec2(8.0f, 6.0f), vec4(0.0f, 0.0f, 0.0f, 0.55f), 4.0f, 9.0f);
    if (const TextureRef t = art("hud/top_mount.png")) ink.stretched(t, at, kMount);
    else ink.box(at, kMount, kCeramic, 3.0f);
    hazard->instrument(ink, at + kPocket, kInsert);
    ink.alpha = before;
    return std::max(box.y + high, at.y + kMount.y) + 12.0f;
}

float HudTop::lostPack(HudInk& ink, float y) const {
    if (m_pack <= 0.0f) return y;
    const float before = std::exchange(ink.alpha, ink.alpha * m_pack * loudness(Place));
    const vec2 at(kSideMargin, y), extent(kLeftWide, 56.0f);
    ink.plate(at + vec2(5.0f, 0.0f), extent - vec2(5.0f, 0.0f)); // as the cards under it
    ink.ceramic(at + vec2(0.0f, 5.0f), {7.0f, extent.y - 10.0f});
    ink.alpha = before * m_pack * loudness(Place, true);
    badge(ink, at + vec2(37.0f, 28.0f), 16.0f, sign("pack"), kCream, true);
    ink.line("Your lost pack", at + vec2(66.0f, 27.5f), 22.0f, kWhite, HudInk::Left, HudInk::Bold);
    ink.line(metres(m.packDistance), at + vec2(extent.x - 48.0f, 27.5f), 23.0f, kWhite, HudInk::Right, HudInk::Bold);
    compassArrow(ink, at + vec2(extent.x - 26.0f, 28.0f), m.packAngle, kCream);
    ink.alpha = before;
    return y + (extent.y + 12.0f) * ease(m_pack);
}

// What happens in this raid, or soon will: when, what to do about it, and where. Those that don't fit over what you carry wait.
float HudTop::news(HudInk& ink, float y) const {
    constexpr float kIn = 66.0f;
    // Cards that stand one over the other are of one width: the widest one's.
    float wide = kLeftWide;
    for (const Told& t : m_told) {
        const RaidHudState::News& n = t.news;
        const float when = ink.figuresWidth(n.when, 21.0f), far = n.distance >= 0.0f ? ink.measure(metres(n.distance), 20.0f, HudInk::Bold).x + 26.0f : 0.0f;
        wide = std::max(wide, std::min(kIn + std::max(ink.measure(n.head, 22.0f, HudInk::Bold).x + 22.0f + when, ink.measure(n.line, kSmall, HudInk::Narrow).x + (far > 0.0f ? 16.0f + far : 0.0f)) + 18.0f, kNewsMost));
    }
    for (const Told& t : m_told) {
        if (y + kNewsHigh > ink.size.y - 215.0f) break;
        const RaidHudState::News& n = t.news;
        const float before = std::exchange(ink.alpha, ink.alpha * ease(t.shown) * (t.news.danger ? 1.0f : loudness(Place)));
        const bool somewhere = n.distance >= 0.0f;
        const vec4 light = newsColour(n);
        // It comes and goes: a tray, and one strip of shell at the screen's edge.
        const vec2 at(kSideMargin, y);
        ink.plate(at + vec2(5.0f, 0.0f), {wide - 5.0f, kNewsHigh});
        ink.ceramic(at + vec2(0.0f, 5.0f), {7.0f, kNewsHigh - 10.0f});
        ink.alpha = before * ease(t.shown) * (n.danger ? 1.0f : loudness(Place, true));
        const vec2 c = at + vec2(37.0f, 0.5f * kNewsHigh);
        if (n.danger && !n.hostile) { // keep away: a triangle with a point under a stroke
            ink.picture(sign(n.on ? "keep_off_now" : "keep_off"), c - vec2(19.0f, 20.0f), vec2(38.0f), light);
        } else badge(ink, c, 17.0f, sign(n.sign), light, n.on, n.on && n.danger ? 1.0f : 0.0f);
        const float right = at.x + wide - 16.0f, high = y + 19.0f, low = y + 41.0f;
        ink.line(n.head, {at.x + kIn, high}, 22.0f, kWhite, HudInk::Left, HudInk::Bold);
        if (!n.when.empty()) ink.figures(n.when, {right, high}, 21.0f, n.on && !n.danger && wayOut(n) ? kPlayer : kWhite, HudInk::Right);
        ink.line(n.line, {at.x + kIn, low}, kSmall, n.on && n.danger ? kWhite : kSoft, HudInk::Left, HudInk::Narrow);
        if (somewhere) {
            ink.line(metres(n.distance), {right - 24.0f, low}, 20.0f, kWhite, HudInk::Right, HudInk::Bold);
            compassArrow(ink, {right - 7.0f, low}, n.angle, light);
        }
        ink.alpha = before;
        y += (kNewsHigh + 12.0f) * ease(t.shown);
    }
    return y;
}

float HudTop::ways(HudInk& ink) const {
    std::vector<size_t> rows = m_near;
    if (m.all) {
        rows.resize(m.exits.size());
        for (size_t i = 0; i < rows.size(); ++i) rows[i] = i;
        // What can be used, the nearest first; then what opens next; then what only a key opens.
        const auto rank = [&](size_t i) {
            const Exit& e = m.exits[i];
            return std::pair(e.now ? 0 : e.open ? 1 : e.opens < kNever ? 2 : 3, e.open || e.opens >= kNever ? static_cast<double>(e.distance) : e.opens);
        };
        std::stable_sort(rows.begin(), rows.end(), [&](size_t a, size_t b) { return rank(a) < rank(b); });
    }
    // In a fight only the first of them stays, on one line.
    const float loud = m.all ? 1.0f : ease(m_loud[Ways]), before = std::exchange(ink.alpha, ink.alpha * loudness(Ways)), strong = before * loudness(Ways, true);
    const float row = m.all ? 36.0f : math::lerp(40.0f, 51.0f, loud), head = 35.0f * loud, pad = math::lerp(2.0f, 6.0f, loud);
    size_t opened = 0; // of all of them: those that can be used now. The others have a line of their own over them
    while (m.all && opened < rows.size() && usable(m.exits[rows[opened]])) ++opened;
    const float between = m.all && opened > 0 && opened < rows.size() ? 27.0f : 0.0f;
    const float wide = math::lerp(kRightWide, kAllWide, ease(m_all)), many = rows.empty() ? 0.0f : 1.0f + loud * static_cast<float>(rows.size() - 1);
    const vec2 at(ink.size.x - kSideMargin - wide, kTop), extent(wide, head + row * many + 2.0f * pad + between);
    ink.block(at, extent, HudInk::Right);
    const float right = at.x + extent.x - kEdge - 14.0f, headed = math::saturate(2.0f * loud - 1.0f), times = right - 28.0f - 86.0f; // the column of times, its right end
    if (headed > 0.0f) {
        ink.alpha = strong * headed;
        ink.line(m.all ? "ALL WAYS OUT" : "NEAREST WAYS OUT", {at.x + 18.0f, at.y + 20.0f}, kSmall, fade(kSoft, 0.9f), HudInk::Left, HudInk::Narrow);
        if (!m.all && m.exits.size() > rows.size()) { // "Hold V: all 8"
            const std::string more = "all " + std::to_string(m.exits.size());
            const float w = ink.line(more, {right, at.y + 19.0f}, kSmall, kSoft, HudInk::Right).x;
            const float cap = std::max(ink.measure(m.allKey, 0.66f * 25.0f, HudInk::Bold).x + 0.55f * 25.0f, 25.0f), x = right - w - 8.0f - cap;
            ink.key(m.allKey, {x, at.y + 7.0f}, 25.0f);
            ink.line("Hold", {x - 8.0f, at.y + 19.0f}, kSmall, kSoft, HudInk::Right);
        }
        if (m.all && opened > 0) ink.line("CLOSES IN", {times, at.y + 20.0f}, kSmall, fade(kSoft, 0.9f), HudInk::Right, HudInk::Narrow);
        ink.crisp({at.x + 14.0f, at.y + head - 1.0f}, {right - at.x - 14.0f, 1.0f}, fade(kSoft, 0.22f));
    }
    float y = at.y + head + pad;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Exit& e = m.exits[rows[i]];
        ink.alpha = strong * (i == 0 ? 1.0f : headed);
        if (ink.alpha <= 0.0f) break;
        const bool on = usable(e);
        const vec4 words = on ? kWhite : fade(kSoft, 0.85f);
        if (between > 0.0f && i == opened) {
            // Those that open later come first; late in a raid most are shut for good.
            const bool waits = e.opens < kNever, shut = std::any_of(m.exits.begin(), m.exits.end(), [](const Exit& o) { return !usable(o) && o.opens >= kNever && o.kind != ExitKind::Hatch; });
            ink.line(shut ? "NOT OPEN" : "NOT OPEN YET", {at.x + 18.0f, y + 15.0f}, kSmall, fade(kSoft, 0.9f), HudInk::Left, HudInk::Narrow);
            if (waits) ink.line("OPENS IN", {times, y + 15.0f}, kSmall, fade(kSoft, 0.9f), HudInk::Right, HudInk::Narrow);
            ink.crisp({at.x + 14.0f, y + between - 1.0f}, {right - at.x - 14.0f, 1.0f}, fade(kSoft, 0.22f));
            y += between;
        }
        const float mid = y + 0.5f * row;
        if (e.now) {
            ink.box({at.x + 8.0f, y + 2.0f}, {right - at.x - 2.0f, row - 4.0f}, fade(kPlayer, 0.20f), 3.0f);
            ink.crisp({at.x + 8.0f, y + 2.0f}, {3.0f, row - 4.0f}, kPlayer);
        }
        const float r = m.all ? 13.0f : math::lerp(14.0f, 17.0f, loud);
        badge(ink, {at.x + 35.0f, mid}, r, sign(signOf(e.kind)), on ? kPlayer : kSoft, on, e.now ? 1.0f : 0.0f);
        const float tx = at.x + 64.0f;
        // Far or behind doors that are shut: the arrow steps back with the row.
        compassArrow(ink, {right - 9.0f, mid}, e.spot.angle, on ? kPlayer : fade(kSoft, 0.55f));
        const float far = right - 28.0f;
        const float farWide = ink.line(metres(e.distance), {far, mid}, m.all ? 20.0f : math::lerp(21.0f, 24.0f, loud), words, HudInk::Right, HudInk::Bold).x;
        const bool soon = on && !e.now && e.closes < 60.0;
        if (m.all) {
            // Only the time where the line over them says what for; in words what is neither.
            const bool runs = on && !e.now && e.closes < kNever, waits = !on && e.opens < kNever;
            std::string when = runs ? hud::clock(e.closes) : waits ? hud::clock(e.opens) : e.status;
            if (!on && !waits && e.kind == ExitKind::Hatch && tx + ink.measure(e.name, 20.0f).x + 14.0f + ink.measure(when, kSmall).x > times) when = "Needs key"; // on small screens, where letters can't shrink
            const float w = ink.figures(when, {times, mid}, runs || waits ? 20.0f : kSmall, e.now ? kPlayer : soon ? kWhite : fade(kSoft, on ? 1.0f : 0.85f), HudInk::Right, HudInk::Plain);
            const float room = times - tx - w - 14.0f, full = ink.measure(e.name, 20.0f).x;
            ink.line(e.name, {tx, mid}, full > room ? std::max(20.0f * room / full, 15.0f) : 20.0f, words);
        } else {
            ink.line(e.name, {tx, mid - 10.0f * loud}, math::lerp(21.0f, 22.0f, loud), words, HudInk::Left, HudInk::Bold);
            ink.alpha *= headed;
            const float w = ink.figures(e.status, {tx, mid + 13.0f}, kSmall, e.now ? kPlayer : soon ? kWhite : kSoft, HudInk::Left, e.now || soon ? HudInk::Bold : HudInk::Plain);
            if (std::abs(e.spot.rise) > 3.0f && ink.alpha > 0.0f) { // it is above you, or below
                const bool up = e.spot.rise > 0.0f;
                std::string by = std::to_string(static_cast<int>(std::lround(std::abs(e.spot.rise)))) + " m";
                if (const std::string all = by + (up ? " up" : " down"); tx + w + 40.0f + ink.measure(all, kSmall).x < far - farWide - 6.0f) by = all; // else the arrow says it
                ink.crisp({tx + w + 11.0f, mid + 7.0f}, {1.0f, 13.0f}, fade(kSoft, 0.4f));
                ink.chevron({tx + w + 28.0f, mid + 13.0f + (up ? -4.0f : 4.0f)}, up ? 0.0f : 0.5f * kTurn, 5.5f, kSoft, 2.0f);
                ink.line(by, {tx + w + 40.0f, mid + 13.0f}, kSmall, kSoft);
            }
        }
        y += row;
    }
    ink.alpha = before;
    return at.y + extent.y;
}

// What you are asked to do now.
float HudTop::task(HudInk& ink, float y) const {
    if (!m.task) return y;
    const RaidHudState::Task& t = *m.task;
    const float in = ease(m_taskAge / 0.25f), before = std::exchange(ink.alpha, ink.alpha * in);
    ink.alpha *= math::lerp(0.6f, 1.0f, m_loud[Place]);
    const float wide = 380.0f, inner = kEdge + 14.0f, head = 32.0f, cap = t.key.empty() ? 40.0f * ease(m_done) : std::max(ink.measure(t.key, 0.66f * 32.0f, HudInk::Bold).x + 0.55f * 32.0f, 32.0f) + 14.0f;
    const vec2 at(kSideMargin - 24.0f * (1.0f - in), y);
    const float room = wide - inner - 18.0f - cap, text = ink.measure(t.line, 22.0f, HudInk::Bold, room).y, high = head + std::max(text, t.key.empty() ? 24.0f : 32.0f) + 20.0f;
    ink.block(at, {wide, high}, HudInk::Left);
    std::string title = t.title;
    for (char& ch : title) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    ink.picture(sign("contracts"), at + vec2(inner, 8.0f), vec2(19.0f), kCream);
    ink.line(title, at + vec2(inner + 27.0f, 18.0f), kSmall, fade(kSoft, 0.95f), HudInk::Left, HudInk::Narrow);
    if (t.of > 0) ink.line(std::to_string(t.done ? t.of : t.count) + " of " + std::to_string(t.of), at + vec2(wide - 16.0f, 18.0f), kSmall, kWhite, HudInk::Right, HudInk::Bold);
    ink.crisp({at.x + inner, at.y + head}, {wide - inner - 14.0f, 1.0f}, fade(kSoft, 0.22f));
    const float mid = at.y + head + 0.5f * (high - head);
    if (!t.key.empty()) {
        const float faded = std::exchange(ink.alpha, ink.alpha * (1.0f - m_done));
        ink.key(t.key, {at.x + inner, mid - 16.0f}, 32.0f);
        ink.alpha = faded;
    }
    if (m_done > 0.0f) { // a tick that is drawn
        const vec2 c(at.x + inner + 14.0f, mid), a = c + vec2(-11.0f, 0.0f), b = c + vec2(-3.0f, 9.0f), d = c + vec2(12.0f, -9.0f);
        const float first = math::saturate(m_done / 0.4f), second = math::saturate((m_done - 0.4f) / 0.6f);
        ink.stroke(a, glm::mix(a, b, first), kPlayer, 4.0f, 2.0f);
        if (second > 0.0f) ink.stroke(b, glm::mix(b, d, second), kPlayer, 4.0f, 2.0f);
    }
    ink.text(t.line, {at.x + inner + cap, mid - 0.5f * text - 1.0f}, 22.0f, t.done ? kSoft : kWhite, HudInk::Left, HudInk::Bold, room);
    ink.alpha = before;
    return at.y + high;
}

void HudTop::said(HudInk& ink, const RaidSays& says) const {
    const std::string& line = says.line();
    if (line.empty()) return;
    const float x = 0.5f * ink.size.x, shown = says.shown(), before = std::exchange(ink.alpha, ink.alpha * shown);
    const float w = ink.measure(line, 21.0f, HudInk::Bold).x + 36.0f;
    const float open = 0.7f + 0.3f * ease(shown); // it opens to both sides
    ink.plate({x - 0.5f * w * open, kSaid}, {w * open, 32.0f});
    ink.line(line, {x, kSaid + 16.0f}, 21.0f, kWhite, HudInk::Middle, HudInk::Bold);
    ink.alpha = before;
}

// Marks over the things themselves.
void HudTop::world(HudInk& ink) const {
    const vec2 size = ink.size, middle = 0.5f * size;
    const float before = ink.alpha;
    std::vector<UiRect> taken;
    const auto mark = [&](const Spot& s, const TextureRef& picture, vec4 colour, bool full, float beats, const std::string& name, float strength, bool stays) {
        if (!s.at && !stays) return;
        vec2 at = s.at ? *s.at / ink.k : middle + toward(s.angle) * size;
        // Kept inside the picture and off what lies along its edges.
        const vec2 to = size - vec2(110.0f, 250.0f);
        vec2 from(110.0f, 262.0f);
        // Beside the plates along the left and the right it begins under them, words and all.
        const float left = math::saturate((kSideMargin + 520.0f - at.x) / 60.0f), right = math::saturate((at.x - size.x + kSideMargin + (m.all ? kAllWide : kRightWide) + 140.0f) / 60.0f);
        from.y = math::lerp(from.y, std::max({from.y, left > 0.0f ? m_foot[0] + 34.0f : 0.0f, right > 0.0f ? m_foot[1] + 34.0f : 0.0f}), std::max(left, right));
        from.y = std::min(from.y, to.y);
        const vec2 inside = glm::clamp(at, from, to);
        const bool out = glm::length(inside - at) > 1.0f;
        if (out && !stays) return;
        const vec2 off = at - inside;
        at = inside;
        const float gone = glm::length((at - middle) * vec2(0.8f, 1.0f)) / size.y;
        ink.alpha = before * strength * math::lerp(0.22f, 1.0f, glm::smoothstep(0.35f * kSpotFades, kSpotFades, gone));
        const float r = name.empty() ? 14.0f : 17.0f;
        const std::string far = s.metres < 6.0f && stays ? "" : metres(s.metres);
        const float w = std::max(ink.measure(far, 20.0f, HudInk::Bold).x, name.empty() ? 0.0f : ink.measure(name, kSmall).x) + 18.0f, h = (far.empty() ? 0.0f : 25.0f) + (name.empty() ? 0.0f : 21.0f);
        UiRect box{{at.x - 0.5f * w, at.y - r}, {w, 2.0f * r + 10.0f + h}};
        for (int again = 0; again < 6; ++again) // one above the other when two are in the same place
            for (const UiRect& t : taken)
                if (!box.intersect(t).empty()) box.pos.y = t.pos.y - box.size.y - 6.0f;
        if (box.pos.y < 225.0f) return;
        taken.push_back(box);
        for (const RaidHudState::Busy& b : m.busy) { // it steps back from what the rest of the display says there
            const vec2 gap = glm::max(b.from / ink.k - (box.pos + box.size), box.pos - b.to / ink.k);
            ink.alpha *= math::lerp(0.15f, 1.0f, math::saturate(std::max(gap.x, gap.y) / 30.0f));
        }
        const vec2 c(at.x, box.pos.y + r), plate{at.x - 0.5f * w, c.y + r + 9.0f};
        // Nor does it cover your own figure: there the words go, and of the sign only a shade stays.
        const auto beside = [&](vec2 a, vec2 b) {
            const vec2 gap = glm::max(m.figure.from / ink.k - b, a - m.figure.to / ink.k);
            return m.figure.to.x <= m.figure.from.x ? 1.0f : math::saturate(std::max(gap.x, gap.y) / 16.0f);
        };
        const float words = beside(plate, plate + vec2(w, h));
        ink.alpha *= math::lerp(0.3f, 1.0f, beside(c - vec2(r), c + vec2(r)));
        badge(ink, c, r, picture, colour, full, beats, true);
        const float whole = std::exchange(ink.alpha, ink.alpha * words * glm::smoothstep(0.30f, 0.55f, ink.alpha / std::max(before, 1e-3f))); // words that can't be read any more go first
        if (h > 0.0f && ink.alpha > 0.0f) {
            ink.plate(plate, {w, h});
            if (!far.empty()) ink.line(far, {at.x, plate.y + 12.5f}, 20.0f, full ? kWhite : kSoft, HudInk::Middle, HudInk::Bold);
            if (!name.empty()) ink.line(name, {at.x, plate.y + h - 12.5f}, kSmall, kSoft, HudInk::Middle);
        }
        ink.alpha = whole;
        if (out) ink.chevron(c + glm::normalize(off) * (r + 15.0f), std::atan2(off.x, -off.y), 7.0f, colour, 3.0f, true);
        else if (std::abs(s.rise) > 3.0f) { // higher than you, or lower
            const bool up = s.rise > 0.0f;
            const float y = c.y - r - 6.0f - (up ? 11.0f : 0.0f), turn = up ? 0.0f : 0.5f * kTurn;
            ink.wedge({c.x, y + (up ? -3.0f : 3.0f)}, turn, 17.0f, 11.0f, fade(kInk, 0.8f));
            ink.wedge({c.x, y}, turn, 11.0f, 7.5f, colour);
        }
    };
    if (m.task && m.task->where && !m.task->done) mark(*m.task->where, sign("contracts"), kCream, true, 0.0f, "", ease(m_taskAge / 0.3f), true);
    if (m.lostPack) mark(m.packSpot, sign("pack"), kCream, true, 0.0f, "", 1.0f, false);
    // Of the ways out only one that is on its way or here, or one that is close: the compass and the list say the rest.
    for (const size_t i : m_near) {
        if (i >= m.exits.size() || m.all) continue;
        const Exit& e = m.exits[i];
        const float strength = e.now ? 1.0f - 0.5f * m.aim : usable(e) ? 0.85f * math::saturate((kNear + 4.0f - e.distance) / 4.0f) * (1.0f - m.aim) : 0.0f;
        if (strength > 0.01f) mark(e.spot, sign(signOf(e.kind)), kPlayer, usable(e), e.now ? 1.0f : 0.0f, "", strength, e.now);
    }
    if (m.all)
        for (const Exit& e : m.exits) mark(e.spot, sign(signOf(e.kind)), usable(e) ? kPlayer : kSoft, usable(e), e.now ? 1.0f : 0.0f, e.name, m_all, false);
    ink.alpha = before;
}

} // namespace wl
