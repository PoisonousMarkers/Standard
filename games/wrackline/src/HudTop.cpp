#include "HudTop.h"
#include "HudHazard.h"
#include "HudWords.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace wl {

using namespace hud;

namespace {

// What lies where, in units from the upper edge.
constexpr float kTop = 22.0f, kTape = kTop + 5.0f, kTapeHigh = 46.0f, kRow = 102.0f;
constexpr float kHalf = 370.0f;
constexpr float kLeftWide = 330.0f, kRightWide = 440.0f, kAllWide = 496.0f; // lost pack, ways out, preview
constexpr float kPageWide = 690.0f;          // from the right edge to the left one of the pack's page (PackScreen.cpp)
constexpr float kEdge = HudInk::kShell;
constexpr float kQuiet = 0.80f, kQuietWords = 1.0f; // what is left of a part in a fight: of its plate, and of what is on it. Less glass
                                                     // turns to mud on a bright sky, and what is written has to stay as it is
constexpr float kFightStays = 3.0f, kNewStays = 6.0f; // s: after a fight; a part with something new
constexpr float kNewsHigh = 58.0f, kNewsMost = 470.0f; // a plate of what happens
const vec4 kCourse = color::hex(0xdc8fbd, 1.0f);     // the magenta of the map's ink, light enough to be read on graphite
constexpr float kNear = 30.0f;               // m: this close a way out has its mark over it without a key
constexpr size_t kPreviewRows = 3;
constexpr double kLastMinutes = 180.0;       // s: nothing steps back any more
constexpr double kExitSoon = 60.0;           // s: show the alternative when either exit is about to close
constexpr double kAlarm = 120.0;             // s: the time stands on ceramic
constexpr float kDegree = 7.2f;
const vec4 kIce = color::hex(0xbde8f1, 1.0f);
const vec4 kShade = color::hex(0x070d12, 0.72f);
constexpr float kSpotFades = 0.16f;          // of the screen's height, around the middle: marks step back there

bool usable(const RaidHudState::Exit& e) { return e.now || e.open; }

// Open lettering, with a short shadow to keep it legible against bright sky and reflections.
void reading(HudInk& ink, const std::string& text, vec2 at, float points, vec4 colour,
             HudInk::Side side = HudInk::Left, HudInk::Face face = HudInk::Plain) {
    ink.line(text, at + vec2(0.0f, 1.7f), points, fade(kShade, colour.a), side, face);
    ink.line(text, at, points, colour, side, face);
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

// Keep the graphite behind the marks, leaving the view visible through it.
void panel(HudInk& ink, vec2 at, vec2 extent) {
    ink.box(at, extent, fade(kGraphite, 0.84f), 5.0f);
}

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

std::vector<size_t> exitPreview(const std::vector<RaidHudState::Exit>& exits) {
    std::vector<size_t> rows;
    size_t next = exits.size();
    for (size_t i = 0; i < exits.size(); ++i) {
        const auto& e = exits[i];
        if (usable(e)) rows.push_back(i);
        else if (e.opens > 0.0 && e.opens < kNever &&
                 (next == exits.size() || std::pair(e.opens, e.distance) < std::pair(exits[next].opens, exits[next].distance))) next = i;
    }
    std::stable_sort(rows.begin(), rows.end(), [&](size_t a, size_t b) {
        return exits[a].now != exits[b].now ? exits[a].now : exits[a].distance < exits[b].distance;
    });
    if (rows.size() > kPreviewRows) rows.resize(kPreviewRows);
    if (rows.size() < kPreviewRows && next < exits.size()) rows.push_back(next);
    return rows;
}

void HudTop::start(const RaidHudState& s) {
    m = s;
    m_age = m_all = m_hurry = m_soon = m_done = 0.0f;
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
    const bool hurt = s.body >= 0.0f && m.body >= 0.0f && s.body < m.body - 0.5f;
    m_fight = hurt || m_aims > 0.4f ? kFightStays : std::max(m_fight - dt, 0.0f);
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
    m_near = s.all ? exitPreview(s.exits) : near;
}

// The pack occupies the right edge. On narrow displays move the strip only as far
// as necessary to retain a legible compass, clock and local flood warning.
static constexpr float kStripMinimumHalf = 186.0f, kPageGap = 8.0f;
static float stripCentre(const HudInk& ink, float page) {
    const float middle = ink.size.x * 0.5f;
    const float clearance = middle - kPageWide - kPageGap;
    return middle - ease(page) * std::max(0.0f, kStripMinimumHalf - clearance);
}

void HudTop::draw(HudInk& ink, const RaidSays& says) const {
    const float before = ink.alpha;
    ink.alpha = before * ease(m_age / 0.5f);
    if (!m.packOpen) world(ink);
    // One strip, kept on the sight line. Narrow screens put the side lists beneath it.
    const float x = stripCentre(ink, m_page);
    const float half = math::lerp(kHalf, std::clamp(ink.size.x * 0.5f - kPageWide - kPageGap, kStripMinimumHalf, kHalf), ease(m_page));
    const std::string extra = m.hazard && m_all > 0.0f && (lowHere() || m.hazard->urgent()) ? m.hazard->more() : "";
    float below = readings(ink, half);
    compass(ink, half);
    if (!extra.empty() && ink.measure(extra, kSmall).x < 2.0f * half) {
        reading(ink, extra, {x, below + 10.0f}, kSmall, fade(kWhite, m_all), HudInk::Middle);
        below += ink.sized(kSmall) + 10.0f;
    }
    if (m_heardShown > 0.0f) {
        const float wide = heardWidth(ink, m_heard, kSmall);
        const float saved = std::exchange(ink.alpha, ink.alpha * ease(m_heardShown));
        panel(ink, {x - 0.5f * wide - 10.0f, below}, {wide + 20.0f, 30.0f});
        sayHeard(ink, m_heard, {x - 0.5f * wide, below + 15.0f}, kSmall);
        ink.alpha = saved;
        below += 34.0f;
    }
    said(ink, says, below);
    if (!says.line().empty()) below += 36.0f;
    const float side = x - half < kSideMargin + kAllWide + 12.0f ? below + 6.0f : kTop;
    float left = lostPack(ink, side);
    if (!m.packOpen) left = news(ink, left);
    m_foot[0] = left, m_foot[1] = 0.0f;
    if (!m.packOpen) {
        const size_t exits = ink.l->vertices().size();
        m_foot[1] = ways(ink, side);
        m_foot[1] = std::max(m_foot[1], ink.anglePanel(exits, HudInk::Right));
        m_foot[0] = task(ink, left);
    }
    ink.alpha = before;
}

// The tape moves behind a fixed long index at the exact heading.
void HudTop::compass(HudInk& ink, float half) const {
    const float x = stripCentre(ink, m_page);
    const float open = ease((m_age - 0.1f) / 0.7f);
    const float bearing = math::degrees(m.heading), foot = kTape + kTapeHigh;
    const auto seen = [&](float d) { return math::saturate((half * open - std::abs(d)) / (0.12f * half)); };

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
    // The route arrow already points to the nearest exit. Add the pins when comparing alternatives.
    if (m.all || waysShown() > 1)
        for (size_t i : m_near) pin(m.exits[i].spot, &m.exits[i], 0, m.exits[i].now ? 0.5f : 2.0f + m.exits[i].distance);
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
    const int first = static_cast<int>(std::floor((bearing - half / kDegree) / 3.0f));
    const int last = static_cast<int>(std::ceil((bearing + half / kDegree) / 3.0f));
    for (int i = first; i <= last; ++i) {
        const float d = (static_cast<float>(3 * i) - bearing) * kDegree;
        ink.alpha = before * seen(d);
        if (ink.alpha <= 0.0f) continue;
        const int degree = ((3 * i) % 360 + 360) % 360;
        const bool major = degree % 15 == 0;
        const vec2 mark(2.0f, major ? 9.5f : 5.0f);
        if (std::abs(d) > 1.5f)
            ink.box({x + d - 1.0f, foot - mark.y}, mark, major ? kWhite : fade(kWhite, 0.56f));
        if (!major) continue;
        float gap = std::accumulate(places.begin(), places.end(), 1.0e3f, [&](float g, const auto& p) { return std::min(g, std::abs(p.second - d)); });
        if (waits[d > 0.0f] > 0 && std::abs(d) > edge - 14.0f) gap = 0.0f;
        ink.alpha *= math::saturate((gap - 33.0f) / 10.0f);
        if (ink.alpha <= 0.0f) continue;
        constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        const std::string heading = degree % 45 == 0 ? kPoints[degree / 45] : std::to_string(degree);
        const bool cardinal = degree % 90 == 0;
        reading(ink, heading, {x + d, kTape + 19.0f}, cardinal ? 25.0f : kSmall, kWhite,
              HudInk::Middle, cardinal ? HudInk::Bold : HudInk::Plain);
    }
    ink.alpha = before * open;
    ink.box({x - 1.25f, foot - 14.5f}, {2.5f, 14.5f}, kWhite);
    for (auto it = places.rbegin(); it != places.rend(); ++it) {
        const auto& [p, d] = *it;
        if (std::abs(d) > half * open - 12.0f) continue; // the tape is not there yet
        const vec2 at(x + d, kTape + 19.0f);
        const bool waiting = std::abs(p->d) > std::abs(d) + 0.5f;
        const float r = 13.0f;
        if (p->what == 0) badge(ink, at, r, sign(wl::exitSign(p->exit->kind)), kPlayer, usable(*p->exit), p->exit->now ? 1.0f : 0.0f);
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
                    reading(ink, metres(m.course->metres), {x + 0.5f * (from + to), kTape + 19.0f}, kSmall, kCourse, HudInk::Middle);
                }
            }
        }
    }
    // Machines have their own row, along the upper edge: those you hear that don't know of you. Who looks for you or fights you is not here.
    // Those out of its reach wait at its ends, on one another.
    const float reach = half - 12.0f;
    const auto along = [&](float angle) { return std::clamp(math::degrees(angle) * kDegree, -reach, reach); };
    bool heardAt[2] = {false, false};
    for (const RaidHudState::Heard& h : m.heard) {
        const float d = along(h.angle);
        if (std::abs(d) >= reach && std::exchange(heardAt[d > 0.0f], true)) continue; // the nearest speaks for them there
        drawHeard(ink, h.mark, {x + d, 17.5f}, h.mark.shown * (std::abs(d) >= reach ? 0.6f : 0.9f));
    }
    ink.alpha = before;
}

// A single measured line. If a long place name, large type or the pack takes
// too much space, move the hazard underneath and keep both timers legible.
float HudTop::readings(HudInk& ink, float half) const {
    const float centre = stripCentre(ink, m_page);
    const HudHazard* hazard = m.hazard.get();
    const HudHazard::Here here = hazard ? hazard->here() : HudHazard::Here{};
    const std::string phase = hazard ? hazard->phase() : "";
    const double left = std::max(m.length - m.seconds, 0.0);
    std::string time = hud::clock(left);
    if (time.size() == 4) time.insert(0, "0");

    constexpr float kName = 20.5f, kTime = 26.0f, kWave = 64.0f, kGap = 36.0f;
    const float clockWidth = ink.figuresWidth(time, kTime);
    const float phaseWidth = phase.empty() ? 0.0f : ink.measure(phase, kName).x;
    const float words = ink.measure(here.words, kSmall).x;
    const float warning = words + (here.time.empty() ? 0.0f : 7.0f + ink.figuresWidth(here.time, kSmall, HudInk::Plain));
    const float forecast = phaseWidth + (phase.empty() || here.words.empty() ? 0.0f : 18.0f) + warning;
    const float available = 2.0f * half - 20.0f;
    const bool plot = hazard && forecast + kWave + 10.0f <= available;
    const float weather = forecast + (plot ? kWave + 10.0f : 0.0f);
    std::string name = m.place;
    if (name.starts_with("Between ")) {
        const auto split = name.find(" and ", 8);
        if (split != std::string::npos) {
            std::string next = name.substr(split + 5);
            if (next.starts_with("the ")) next.erase(0, 4);
            name = name.substr(8, split - 8) + " / " + next;
        }
    }
    while (ink.measure(name, kName).x + kGap + clockWidth > available) {
        const auto space = name.rfind(' ');
        if (space == std::string::npos) break;
        name = name.substr(0, space) + "...";
    }
    const float place = name.empty() ? 0.0f : ink.measure(name, kName).x + kGap;
    const bool wrap = weather > 0.0f && place + weather + kGap + clockWidth > available;
    const bool split = forecast > available;
    const float width = place + clockWidth + (wrap || weather == 0.0f ? 0.0f : weather + kGap);
    const float row = ink.sized(kTime) + 9.0f;
    const float y = wrap ? kRow + row : kRow, end = split ? y + row : y;
    // The pack replaces the edge fade. Include every wrapped tide row against bright skies.
    if (m.packOpen) ink.box({centre - half, kTop - 6.0f}, {2.0f * half, end - kTop + 29.0f}, fade(kGraphite, 0.65f * ease(m_page)), 4.0f);
    float x = centre - 0.5f * width;
    const auto dot = [&](float at) { ink.box({at - 2.0f, kRow - 2.0f}, vec2(4.0f), fade(kWhite, 0.65f), 2.0f); };
    if (!name.empty()) {
        reading(ink, name, {x, kRow}, kName, kWhite);
        x += place;
        dot(x - kGap * 0.5f);
    }
    const float clockX = centre + 0.5f * width - clockWidth;
    if (lowTime()) {
        const float strength = (0.7f + 0.3f * HudInk::pulses(static_cast<float>(kAlarm - left))) * soft(ink);
        ink.low({clockX - 8.0f, kRow - 17.0f}, {clockWidth + 16.0f, 34.0f}, strength);
    } else ink.figures(time, {clockX, kRow + 1.7f}, kTime, kShade);
    ink.figures(time, {clockX, kRow}, kTime, lowTime() ? kInk : kWhite);
    if (!hazard) return kRow + 22.0f;
    if (wrap) x = centre - 0.5f * (split ? phaseWidth : weather);
    else if (weather > 0.0f) dot(clockX - kGap * 0.5f);

    // Keep a moving section of the real curve around the current time. Near
    // either end the point slides towards the edge instead of forecasting past the raid.
    if (plot) {
        const float now = math::saturate(static_cast<float>(m.seconds / std::max(m.length, 1.0)));
        constexpr float span = 0.47f;
        const float start = std::clamp(now - 0.55f * span, 0.0f, 1.0f - span);
        const auto point = [&](float t) { return vec2(x + kWave * t, y + 9.0f - 18.0f * hazard->level(start + t * span)); };
        const float before = std::exchange(ink.alpha, ink.alpha * loudness(Clock));
        vec2 a = point(0.0f);
        for (int i = 1; i <= 20; ++i) {
            const vec2 b = point(static_cast<float>(i) / 20.0f);
            ink.stroke(a, b, kIce, 2.0f, 1.0f);
            a = b;
        }
        const vec2 p = point((now - start) / span);
        ink.box(p - vec2(4.8f), vec2(9.6f), kIce, 4.8f);
        ink.alpha = before;
        x += kWave + 10.0f;
    }
    if (!phase.empty()) {
        reading(ink, phase, {x, y}, kName, kWhite);
        x += phaseWidth + 18.0f;
    }
    if (!here.words.empty()) {
        if (split) x = centre - 0.5f * warning;
        const vec4 colour = lowHere() ? kInk : fade(kWhite, 0.89f);
        if (lowHere()) {
            ink.low({x - 8.0f, end - 16.0f}, {warning + 16.0f, 32.0f}, (0.7f + 0.3f * HudInk::pulses(m_soon)) * soft(ink));
            ink.line(here.words, {x, end}, kSmall, colour);
        } else reading(ink, here.words, {x, end}, kSmall, colour);
        if (!here.time.empty()) {
            if (!lowHere()) ink.figures(here.time, {x + words + 7.0f, end + 1.7f}, kSmall, kShade, HudInk::Left, HudInk::Plain);
            ink.figures(here.time, {x + words + 7.0f, end}, kSmall, colour, HudInk::Left, HudInk::Plain);
        }
    }
    return end + 22.0f;
}

float HudTop::lostPack(HudInk& ink, float y) const {
    if (m_pack <= 0.0f) return y;
    const float before = std::exchange(ink.alpha, ink.alpha * m_pack * loudness(Place));
    const std::string distance = metres(m.packDistance);
    const float needed = 66.0f + ink.measure("Your lost pack", 22.0f, HudInk::Bold).x + 16.0f + ink.measure(distance, 23.0f, HudInk::Bold).x + 48.0f;
    const vec2 at(kSideMargin, y), extent(std::max(kLeftWide, needed), 56.0f);
    ink.plate(at + vec2(5.0f, 0.0f), extent - vec2(5.0f, 0.0f)); // as the cards under it
    ink.ceramic(at + vec2(0.0f, 5.0f), {7.0f, extent.y - 10.0f});
    ink.alpha = before * m_pack * loudness(Place, true);
    badge(ink, at + vec2(37.0f, 28.0f), 16.0f, sign("pack"), kCream, true);
    ink.line("Your lost pack", at + vec2(66.0f, 27.5f), 22.0f, kWhite, HudInk::Left, HudInk::Bold);
    ink.line(distance, at + vec2(extent.x - 48.0f, 27.5f), 23.0f, kWhite, HudInk::Right, HudInk::Bold);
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

// A second row only when choosing a way out matters.
size_t HudTop::waysShown() const {
    if (m.all) return m_near.size();
    if (m_near.size() < 2 || m.course || m_hurry > 0.0f || m_soon > 0.0f) return m_near.size();
    for (size_t i : m_near) {
        const Exit& e = m.exits[i];
        if (e.now || e.distance <= kNear || e.closes < kExitSoon) return m_near.size();
    }
    return 1;
}

// An open door, then a rotating arrow after the range. Draw the lines directly
// so the stroke stays the same weight as the compass at each resolution.
static void exitSign(HudInk& ink, vec2 door, vec2 arrow, float angle, vec4 colour) {
    const vec2 d = toward(angle);
    for (const bool shadow : {true, false}) {
        const vec2 offset(0.0f, shadow ? 1.8f : 0.0f), p = door + offset;
        const vec4 tint = shadow ? kShade : colour;
        ink.stroke(p + vec2(0, -14), p + vec2(0, 14), tint, 2.3f);
        for (const float y : {-13.0f, 13.0f}) {
            ink.stroke(p + vec2(0, y), p + vec2(17, y), tint, 2.3f);
            ink.stroke(p + vec2(16, y), p + vec2(16, 0.68f * y), tint, 2.3f);
        }
        ink.stroke(p + vec2(10, 0), p + vec2(30, 0), tint, 2.3f);
        ink.chevron(p + vec2(30, 0), 0.25f * kTurn, 8.0f, tint, 2.3f);
        const vec4 tip = shadow ? kShade : kWhite;
        ink.stroke(arrow + offset - d * 7.0f, arrow + offset + d * 7.0f, tip, 2.1f);
        ink.chevron(arrow + offset + d * 7.0f, angle, 6.5f, tip, 2.1f);
    }
}

float HudTop::ways(HudInk& ink, float top) const {
    const size_t count = waysShown();
    const float right = ink.size.x - kSideMargin - 19.0f;
    float y = std::max(67.0f, top + 18.0f);
    if (!count) {
        if (!m.all) return 0.0f;
        reading(ink, "No open exits. Check the map.", {right, y}, kSmall, kWhite, HudInk::Right);
        return y + 18.0f;
    }

    const float before = ink.alpha;
    const float pitch = std::max(25.0f, ink.sized(kSmall) + 6.0f);
    for (size_t i = 0; i < count; ++i) {
        const Exit& e = m.exits[m_near[i]];
        const bool on = usable(e), soon = on && !e.now && e.closes < kExitSoon;
        ink.alpha = before * (m.all || soon || e.now ? 1.0f : loudness(Ways)) * (on ? 1.0f : 0.85f);
        const std::string range = metres(e.distance);
        const float far = right - 22.0f;
        const float nameEnd = far - ink.measure(range, kText, HudInk::Bold).x - 23.0f;
        const float door = nameEnd - ink.measure(e.name, kText).x - 44.0f;
        exitSign(ink, {door, y}, {right, y}, e.spot.angle, on ? kIce : kSoft);
        reading(ink, e.name, {nameEnd, y}, kText, kWhite, HudInk::Right);
        reading(ink, range, {far, y}, kText, kWhite, HudInk::Right, HudInk::Bold);

        if (m.all || !on || e.now || soon || e.kind == ExitKind::Hatch || e.distance <= kNear || m_hurry > 0.0f || m_soon > 0.0f) {
            std::string when = e.status;
            if (!on && e.opens < kNever) when = "Opens in " + hud::clock(e.opens);
            else if (on && !e.now && e.closes < kNever && e.kind != ExitKind::Hatch) when = (e.kind == ExitKind::Hoist ? "Call within " : e.kind == ExitKind::Breach ? "Crouch to enter   /   Closes in " : "Closes in ") + hud::clock(e.closes);
            if (std::abs(e.spot.rise) > 3.0f) {
                const std::string by = metres(std::abs(e.spot.rise)) + (e.spot.rise > 0.0f ? " up" : " down");
                if (ink.measure(when + "    " + by, kSmall).x < kRightWide) when += "    " + by;
            }
            if (!when.empty()) {
                y += pitch;
                reading(ink, when, {far, y}, kSmall, e.now ? kIce : kWhite, HudInk::Right, soon || e.now ? HudInk::Bold : HudInk::Plain);
            }
        }
        y += pitch + 13.0f;
    }
    ink.alpha = before;
    return y - 16.0f;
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

void HudTop::said(HudInk& ink, const RaidSays& says, float top) const {
    const std::string& line = says.line();
    if (line.empty()) return;
    const float x = stripCentre(ink, m_page), shown = says.shown(), before = std::exchange(ink.alpha, ink.alpha * shown);
    const float w = ink.measure(line, 21.0f, HudInk::Bold).x + 36.0f;
    const float open = 0.7f + 0.3f * ease(shown); // it opens to both sides
    panel(ink, {x - 0.5f * w * open, top}, {w * open, 32.0f});
    ink.line(line, {x, top + 16.0f}, 21.0f, kWhite, HudInk::Middle, HudInk::Bold);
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
        if (strength > 0.01f) mark(e.spot, sign(wl::exitSign(e.kind)), kPlayer, usable(e), e.now ? 1.0f : 0.0f, "", strength, e.now);
    }
    if (m.all && !m_near.empty()) {
        // Reserve the reticle, figure and interaction cards as well as the task and lost pack.
        const auto reserve = [&](const RaidHudState::Busy& b) {
            if (b.to.x > b.from.x && b.to.y > b.from.y) taken.push_back({b.from / ink.k, (b.to - b.from) / ink.k});
        };
        reserve(m.figure);
        for (const auto& b : m.busy) reserve(b);
        if (m_foot[0] > 0.0f) taken.push_back({vec2(0.0f), {kSideMargin + 520.0f, m_foot[0] + 8.0f}});
        if (m_foot[1] > 0.0f) taken.push_back({{size.x - kSideMargin - kAllWide, 0.0f}, {kSideMargin + kAllWide, m_foot[1] + 8.0f}});
        taken.push_back({middle - vec2(74.0f, 32.0f), {148.0f, 110.0f}});
        const auto clear = [&](const UiRect& box) {
            return std::none_of(taken.begin(), taken.end(), [&](const UiRect& t) { return !box.intersect(t).empty(); });
        };
        // Draw the nearest to the crosshair first. If several exits line up, leave the rest
        // on the compass rather than moving their icons away from the real locations.
        struct Marker { const Exit* exit; vec2 at; float distance; };
        std::vector<Marker> visible;
        const Exit& first = m.exits[m_near.front()];
        for (const auto& e : m.exits) {
            if (!e.spot.at || (!usable(e) && &e != &first)) continue;
            const vec2 at = *e.spot.at / ink.k;
            if (at.x < 32.0f || at.x > size.x - 32.0f || at.y < 260.0f || at.y > size.y - 180.0f) continue;
            visible.push_back({&e, at, glm::length(at - middle)});
        }
        std::stable_sort(visible.begin(), visible.end(), [](const Marker& a, const Marker& b) { return a.distance < b.distance; });
        for (const auto& v : visible) {
            const bool focus = &v == &visible.front();
            const Exit& e = *v.exit;
            const vec2 at = v.at;
            const UiRect icon{at - vec2(17.0f), vec2(34.0f)};
            if (clear(icon)) {
                ink.alpha = before * m_all * (focus || e.now ? 1.0f : 0.72f);
                badge(ink, at, focus ? 13.0f : 10.0f, sign(wl::exitSign(e.kind)), usable(e) ? kPlayer : kSoft, usable(e));
                taken.push_back(icon);
            }
            if (!focus) continue;
            const std::string text = e.name + "   " + metres(e.distance);
            const vec2 extent(ink.measure(text, kSmall).x + 20.0f, ink.sized(kSmall) + 11.0f);
            if (extent.x > size.x - 32.0f) continue;
            const float x = std::clamp(at.x - 0.5f * extent.x, 16.0f, size.x - extent.x - 16.0f);
            const float above = std::abs(at.x - middle.x) < 90.0f && std::abs(at.y - middle.y) < 62.0f ? middle.y - 48.0f : at.y - 21.0f;
            for (float y : {above - extent.y, at.y + 21.0f}) {
                const UiRect label{{x, y}, extent};
                if (y < 230.0f || !clear(label)) continue;
                ink.alpha = before * m_all;
                panel(ink, label.pos, extent);
                ink.line(text, label.pos + 0.5f * extent, kSmall, kWhite, HudInk::Middle);
                taken.push_back(label);
                break;
            }
        }
    }
    ink.alpha = before;
}

} // namespace wl
