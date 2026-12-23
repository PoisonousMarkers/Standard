#include "HudTop.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace wl {

using namespace hud;

namespace {

// What lies where, in units from the upper edge. Under the last of them the ring of those who watch you begins
// (onRing in Hud.h), on a wide and low screen too.
constexpr float kTape = 16.0f, kTapeHigh = 40.0f, kTab = 53.0f, kTide = 64.0f, kSaid = 175.0f;
constexpr vec2 kTideSize(324.0f, 108.0f), kTabSize(80.0f, 25.0f), kBoard(42.0f, 144.0f); // as in tools/art/wrackline_ui/hud_top.py
constexpr float kLeftWide = 330.0f, kRightWide = 446.0f, kAllWide = 530.0f; // of the plates: lost pack, ways out, all of them
constexpr float kLow = -9.0f, kHigh = 7.0f;  // m, the scale on the board
constexpr float kDegree = 6.6f;              // units on the compass
constexpr float kSpotFades = 0.16f;          // of the screen's height, around the middle: marks step back there
const vec4 kPast = color::hex(0x59615f, 1.0f); // what is over, without letting anything through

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

// A sign on a disc. Full: it can be used. A rim only: not now. `beats`: it is on its way or here.
void disc(HudInk& ink, vec2 middle, float r, const TextureRef& picture, vec4 colour, bool full, float beats = 0.0f, bool open = false) {
    if (beats > 0.0f) { // a ring that opens, once a second and a half
        const float t = std::fmod(ink.time, 1.5f) / 1.5f;
        ink.arc(middle, r + 2.0f + 9.0f * ease(t), 0.0f, kTurn, fade(colour, beats * 0.8f * (1.0f - t)), 2.0f);
    }
    if (open) ink.arc(middle, r + 1.2f, 0.0f, kTurn, vec4(0.0f, 0.0f, 0.0f, 0.55f), 2.6f); // over the open world
    ink.box(middle - vec2(r), vec2(2.0f * r), full ? colour : fade(kGraphite, 0.94f), r, full ? 0.0f : 1.6f, fade(colour, 0.75f));
    const float in = r * 0.62f;
    ink.picture(picture, middle - vec2(in), vec2(2.0f * in), full ? kInk : fade(colour, 0.9f));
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
    m_taskAge = 100.0f;
    m_taskLine.clear();
    m_water = s.waterAt, m_ground = s.groundAt;
}

void HudTop::update(const RaidHudState& s, const std::vector<size_t>& near, float dt) {
    const auto go = [dt](float& v, bool on, float seconds) { v = math::saturate(v + (on ? dt : -dt) / seconds); };
    m_age += dt;
    go(m_all, s.all, 0.16f);
    go(m_pack, s.lostPack, 0.25f);
    go(m_now, std::any_of(s.exits.begin(), s.exits.end(), [](const Exit& e) { return e.now; }), 0.25f);
    m_hurry = s.hurry ? m_hurry + dt : 0.0f;
    m_soon = s.floodsSoon ? m_soon + dt : 0.0f;
    if (s.task && s.task->line != m_taskLine) m_taskLine = s.task->line, m_taskAge = 0.0f;
    if (!s.task) m_taskLine.clear();
    m_taskAge += dt;
    go(m_done, s.task && s.task->done, 0.2f);
    m_water = math::damp(m_water, s.waterAt, 4.0f, dt);
    m_ground = math::damp(m_ground, s.groundAt, 7.0f, dt);
    m = s;
    m_near = near;
}

void HudTop::draw(HudInk& ink, const RaidSays& says) const {
    const float before = ink.alpha;
    ink.alpha = before * ease(m_age / 0.5f);
    if (!m.packOpen) world(ink);
    compass(ink);
    tide(ink);
    const float left = lostPack(ink, place(ink));
    if (!m.packOpen) {
        ways(ink);
        task(ink, left);
    }
    said(ink, says);
    ink.alpha = before;
}

// A card that turns behind a fixed line: the tab under it says the bearing in figures.
void HudTop::compass(HudInk& ink) const {
    const float x = 0.5f * ink.size.x;
    const float half = std::min(396.0f, x - kSideMargin - (m.packOpen ? kLeftWide : math::lerp(kRightWide, kAllWide, ease(m_all))) - 18.0f);
    ink.bed({x - half * 1.18f, kTape - 6.0f}, {2.36f * half, kTapeHigh + 10.0f}, 0.96f);
    const float open = ease((m_age - 0.1f) / 0.7f);  // it opens from the middle when a raid begins
    const float bearing = math::degrees(m.heading), foot = kTape + kTapeHigh;
    const auto seen = [&](float d) { return math::saturate((half * open - std::abs(d)) / (0.24f * half)); };

    struct Pin {
        float d;
        const Exit* exit;
        int what; // 0 way out, 1 lost pack, 2 task
        float rank;
    };
    std::vector<Pin> pins;
    const auto pin = [&](const Spot& s, const Exit* e, int what, float rank) { pins.push_back({math::degrees(s.angle) * kDegree, e, what, rank}); };
    if (m.lostPack) pin(m.packSpot, nullptr, 1, 1.0f);
    if (m.task && m.task->where && !m.task->done) pin(*m.task->where, nullptr, 2, 0.0f);
    for (size_t i = 0; i < m.exits.size(); ++i) {
        const auto at = std::find(m_near.begin(), m_near.end(), i);
        if (m.all ? usable(m.exits[i]) || at != m_near.end() : at != m_near.end()) pin(m.exits[i].spot, &m.exits[i], 0, m.exits[i].now ? 0.5f : 2.0f + m.exits[i].distance);
    }
    std::stable_sort(pins.begin(), pins.end(), [](const Pin& a, const Pin& b) { return a.rank < b.rank; });
    const float edge = 0.86f * half;
    // Those out of its reach wait at its ends, side by side; of all others one covers what is under it.
    int waits[2] = {0, 0};
    std::vector<std::pair<const Pin*, float>> places;
    for (const Pin& p : pins) {
        float d = p.d;
        if (std::abs(d) > edge - 14.0f) {
            int& n = waits[d > 0.0f];
            if (n >= 3) continue;
            d = std::copysign(edge - 31.0f * static_cast<float>(n++), d);
        }
        places.push_back({&p, d});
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
        ink.alpha *= math::saturate((gap - 27.0f) / 11.0f);
        if (ink.alpha <= 0.0f) continue;
        if (main) {
            constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            gliding(ink, kPoints[degree / 45], {x + d, kTape + 12.0f}, degree % 90 == 0 ? 27.0f : 23.0f, kWhite, true);
        } else if (degree % 30 == 0 || degree % 45 == 15) {
            gliding(ink, std::to_string(degree), {x + d, kTape + 13.0f}, kSmall, fade(kSoft, 0.62f), false);
        }
    }
    ink.alpha = before * open;
    for (auto it = places.rbegin(); it != places.rend(); ++it) {
        const auto& [p, d] = *it;
        const vec2 at(x + d, kTape + 13.0f);
        const bool waiting = std::abs(p->d) > edge - 14.0f;
        const float r = 14.0f;
        if (p->what == 0) disc(ink, at, r, sign(signOf(p->exit->kind)), kPlayer, usable(*p->exit), p->exit->now ? 1.0f : 0.0f);
        else disc(ink, at, r, sign(p->what == 1 ? "pack" : "contracts"), kCream, true);
        const float side = p->d > 0.0f ? 1.0f : -1.0f;
        if (waiting) {
            if (std::abs(d) > edge - 1.0f) ink.chevron({x + d + side * (r + 13.0f), at.y}, side * 0.25f * kTurn, 6.5f, p->what == 0 ? kPlayer : kCream, 2.6f);
        } else {
            ink.box({at.x - 1.2f, at.y + r}, {2.4f, foot - at.y - r}, p->what == 0 ? kPlayer : kCream);
        }
    }
    for (const RaidHudState::Danger& w : m.dangers) { // on the lower edge, where the ground is
        const float d = std::clamp(math::degrees(w.angle) * kDegree, -edge, edge);
        ink.wedge({x + d, foot - 16.5f}, 0.0f, 18.0f, 10.0f, kInk);
        ink.wedge({x + d, foot - 13.5f}, 0.0f, 14.0f, 7.5f, w.hostile ? kRed : kWhite);
    }
    // The tab, and the line everything is read at.
    ink.alpha = before;
    const vec2 at(x - 0.5f * kTabSize.x, kTab);
    if (const TextureRef t = art("hud/top_tab.png")) ink.stretched(t, at, kTabSize);
    else ink.box(at, kTabSize, kCeramic);
    ink.wedge({x, foot - 15.5f}, 0.0f, 17.0f, 9.0f, kInk);
    ink.wedge({x, foot - 13.0f}, 0.0f, 13.0f, 7.0f, kPlayer);
}

// The curve of this tide from left to right, you on it, and the time until it is back in its trough.
void HudTop::tide(HudInk& ink) const {
    const float x = 0.5f * ink.size.x;
    const vec2 at(x - 0.5f * kTideSize.x, kTide);
    ink.glow(at + vec2(4.0f, 3.0f), kTideSize - vec2(8.0f, 4.0f), vec4(0.0f, 0.0f, 0.0f, 0.42f), 18.0f, 14.0f);
    if (const TextureRef t = art("hud/top_tide.png")) ink.stretched(t, at, kTideSize);
    else ink.box(at, kTideSize, kGraphite, 8.0f);
    const TextureRef tab = art("hud/top_tab.png"); // over the lip
    if (tab) ink.stretched(tab, {x - 0.5f * kTabSize.x, kTab}, kTabSize);
    char degrees[8];
    std::snprintf(degrees, sizeof(degrees), "%03d", ((static_cast<int>(std::lround(math::degrees(m.heading))) % 360) + 360) % 360);
    ink.figures(degrees, {x, kTab + 12.0f}, 21.0f, kInk, HudInk::Middle);

    const float from = at.x + 32.0f, wide = kTideSize.x - 64.0f, base = kTide + 71.0f, high = 52.0f;
    const float now = m.length > 0.0 ? math::saturate(static_cast<float>(m.seconds / m.length)) : 0.0f;
    const auto level = [&](float share) {
        if (m.tide.size() < 2) return 0.0f;
        const float f = math::saturate(share) * static_cast<float>(m.tide.size() - 1);
        const size_t i = std::min(static_cast<size_t>(f), m.tide.size() - 2);
        return math::lerp(m.tide[i], m.tide[i + 1], f - static_cast<float>(i));
    };
    const auto point = [&](float share) { return vec2(from + wide * share, base - high * level(share)); };
    const float grown = ease((m_age - 0.2f) / 0.9f);
    // The water under it, column by column of the screen: what was, and what comes.
    const int a = static_cast<int>(std::lround(from * ink.k)), b = static_cast<int>(std::lround((from + wide * grown) * ink.k));
    for (int i = a; i < b; i += 2) {
        const float share = (static_cast<float>(i) + 1.0f - from * ink.k) / (wide * ink.k), h = high * level(share);
        if (h < 0.7f) continue;
        ink.l->rect({static_cast<float>(i), std::round((base - h) * ink.k)}, {static_cast<float>(std::min(2, b - i)), std::round(base * ink.k) - std::round((base - h) * ink.k)},
                    {vec3(kSea), ink.alpha * (share < now ? 0.16f : 0.46f)});
    }
    // Minutes: one mark each, a wide one every five.
    const int minutes = static_cast<int>(std::lround(m.length / 60.0));
    for (int i = 0; i <= minutes; ++i) {
        const int before = minutes - i; // counted from the end, as the time is
        const float share = static_cast<float>(60.0 * i / std::max(m.length, 1.0));
        if (share > grown) break;
        const bool five = before % 5 == 0;
        ink.crisp({from + wide * share - (five ? 1.2f : 0.5f), base + 2.0f}, {five ? 2.4f : 1.0f, five ? 7.0f : 4.0f}, share < now ? kPast : five ? kCream : fade(kSoft, 0.7f));
    }
    // The line itself: three units at a time.
    const int n = 90;
    for (int i = 0; i < n; ++i) {
        const float s0 = static_cast<float>(i) / n, s1 = static_cast<float>(i + 1) / n;
        if (s1 > grown) break;
        const vec2 p = point(s0), q = point(s1), more = glm::normalize(q - p) * 0.4f;
        ink.stroke(p - more, q + more, s1 <= now ? kPast : color::hex(0xb9d3d4, 1.0f), 2.0f);
    }
    // When the ways out that show will close: a blue pin at that time.
    double told = -1000.0;
    for (const size_t i : m_near) {
        if (i >= m.exits.size() || m.exits[i].closes >= kNever || !usable(m.exits[i]) || std::abs(m.exits[i].closes - told) < 25.0) continue;
        told = m.exits[i].closes;
        const float share = static_cast<float>((m.seconds + told) / std::max(m.length, 1.0));
        const float in = math::saturate((m_age - 1.0f) / 0.3f);
        if (share < now || share > 1.0f || in <= 0.0f) continue;
        const vec2 p = point(share);
        ink.crisp({p.x - 1.0f, p.y}, {2.0f, base + 9.0f - p.y}, fade(kPlayer, in));
        ink.box(p - vec2(5.0f), vec2(10.0f), fade(kPlayer, in), 5.0f, 1.5f, fade(kInk, in));
    }
    // The end: there the water is back.
    ink.crisp({from + wide - 1.5f, base - high - 2.0f}, {4.0f, high + 11.0f}, kCream);
    // You.
    const vec2 you = point(std::min(now, grown));
    ink.crisp({you.x - 1.5f, you.y}, {3.0f, base + 11.0f - you.y}, kWhite);
    ink.box(you - vec2(5.5f), vec2(11.0f), kWhite, 5.5f, 1.8f, kInk);

    const double left = std::max(m.length - m.seconds, 0.0);
    const bool last = left <= 60.0;
    const std::string time = clock(left);
    const vec2 middle(x, kTide + 36.0f);
    if (m.hurry) {
        // The last water: figures in ink on ceramic. In the last minute it beats three times first.
        const float w = ink.figuresWidth(time, 37.0f) + 24.0f, strength = last ? 0.7f + 0.3f * HudInk::pulses(static_cast<float>(60.0 - left)) : 1.0f;
        ink.low({middle.x - 0.5f * w, middle.y - 17.5f}, {w, 36.0f}, strength);
        ink.figures(time, middle, 37.0f, kInk, HudInk::Middle);
    } else {
        ink.figures(time, middle, 41.0f, kWhite, HudInk::Middle);
    }
    std::string phase = m.phase;
    for (char& ch : phase) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    ink.line(phase, {x, base + 19.0f}, kSmall, m.hurry ? kWhite : fade(kSoft, 0.85f), HudInk::Middle, HudInk::Narrow);
}

// The board on the quay: the sea and you on one scale. Beside it where you are, and for how long it stays dry.
float HudTop::place(HudInk& ink) const {
    const vec2 at(kSideMargin, 28.0f), box(at.x + 22.0f, kTopMargin);
    constexpr std::string_view kIn = "Floods here in ";
    const bool counts = m.floods.starts_with(kIn);
    const std::string time = counts ? m.floods.substr(kIn.size()) : "", words = counts ? "Floods here in" : m.floods;
    const float inner = 36.0f, wordsWide = ink.measure(words, 21.0f).x, timeWide = counts ? ink.figuresWidth(time, 24.0f) : 0.0f;
    float w = std::max({ink.measure(m.place, 27.0f, HudInk::Bold).x, wordsWide + (counts ? 12.0f + timeWide : 0.0f), 210.0f});
    if (m.all) w = std::max(w, ink.measure(m.water, kSmall).x);
    const float high = 86.0f + 30.0f * m_all;
    ink.plate(box, {inner + w + 24.0f, high});
    const float tx = box.x + inner;
    ink.line(m.place, {tx, box.y + 25.0f}, 27.0f, kWhite, HudInk::Left, HudInk::Bold);
    const float row = box.y + 61.0f;
    if (m.floodsSoon) { // it is about to be under water
        const float all = wordsWide + (counts ? 12.0f + timeWide : 0.0f);
        ink.low({tx - 9.0f, row - 14.0f}, {all + 18.0f, 29.0f}, 0.7f + 0.3f * HudInk::pulses(m_soon));
    }
    ink.line(words, {tx, row}, 21.0f, m.floodsSoon ? kInk : kSoft);
    if (counts) ink.figures(time, {tx + wordsWide + 12.0f, row}, 24.0f, m.floodsSoon ? kInk : kWhite);
    if (m_all > 0.01f) {
        const float before = std::exchange(ink.alpha, ink.alpha * m_all);
        ink.line(m.water, {tx, box.y + 90.0f}, kSmall, kSoft);
        ink.alpha = before;
    }

    ink.glow(at + vec2(1.0f, 3.0f), kBoard - vec2(2.0f), vec4(0.0f, 0.0f, 0.0f, 0.55f), 4.0f, 8.0f);
    if (const TextureRef t = art("hud/top_board.png")) ink.stretched(t, at, kBoard);
    else ink.box(at, kBoard, kCeramic, 3.0f);
    const float top = at.y + 8.0f, scale = kBoard.y - 16.0f;
    const auto y = [&](float metres) { return top + scale * (1.0f - math::saturate((metres - kLow) / (kHigh - kLow))); };
    // The sea stands in front of the board, and its edge moves a little.
    const float sea = y(m_water) + 0.6f * std::sin(ink.time * 1.7f), foot = at.y + kBoard.y - 1.5f;
    if (foot - sea > 0.5f) ink.box({at.x + 1.0f, sea}, {kBoard.x - 2.0f, foot - sea}, vec4(0.13f, 0.27f, 0.30f, 0.72f));
    ink.box({at.x - 2.0f, sea - 1.2f}, {kBoard.x + 4.0f, 2.6f}, color::hex(0xcfe6e6, 1.0f), 1.3f);
    // You: a blue pointer from the right, and a hair across the scale.
    const float you = y(m_ground);
    ink.crisp({at.x + 2.0f, you - 1.0f}, {23.0f, 2.0f}, kPlayer);
    ink.wedge({at.x + kBoard.x - 3.0f, you}, -0.25f * kTurn, 19.0f, 10.5f, kInk);
    ink.wedge({at.x + kBoard.x, you}, -0.25f * kTurn, 14.0f, 7.5f, kPlayer);
    return std::max(box.y + high, at.y + kBoard.y) + 14.0f;
}

float HudTop::lostPack(HudInk& ink, float y) const {
    if (m_pack <= 0.0f) return y;
    const float before = std::exchange(ink.alpha, ink.alpha * m_pack);
    const vec2 at(kSideMargin, y), extent(kLeftWide, 56.0f);
    ink.plate(at, extent);
    disc(ink, at + vec2(29.0f, 28.0f), 16.0f, sign("pack"), kCream, true);
    ink.line("Your lost pack", at + vec2(56.0f, 27.5f), 22.0f, kWhite, HudInk::Left, HudInk::Bold);
    ink.line(metres(m.packDistance), at + vec2(extent.x - 48.0f, 27.5f), 23.0f, kWhite, HudInk::Right, HudInk::Bold);
    compassArrow(ink, at + vec2(extent.x - 26.0f, 28.0f), m.packAngle, kCream);
    ink.alpha = before;
    return y + (extent.y + 12.0f) * ease(m_pack);
}

float HudTop::ways(HudInk& ink) const {
    std::vector<size_t> rows = m_near;
    if (m.all) {
        rows.resize(m.exits.size());
        for (size_t i = 0; i < rows.size(); ++i) rows[i] = i;
        std::stable_sort(rows.begin(), rows.end(), [&](size_t a, size_t b) { return usable(m.exits[a]) > usable(m.exits[b]); });
    }
    const float row = m.all ? 37.0f : 52.0f, head = 38.0f;
    const float wide = math::lerp(kRightWide, kAllWide, ease(m_all));
    const vec2 at(ink.size.x - kSideMargin - wide, kTopMargin), extent(wide, head + row * static_cast<float>(rows.size()) + 8.0f);
    ink.plate(at, extent);
    const float right = at.x + extent.x - 18.0f;
    ink.line(m.all ? "ALL WAYS OUT" : "NEAREST WAYS OUT", {at.x + 18.0f, at.y + 22.0f}, kSmall, fade(kSoft, 0.85f), HudInk::Left, HudInk::Narrow);
    if (!m.all && m.exits.size() > rows.size()) {
        const std::string more = "all " + std::to_string(m.exits.size());
        const float w = ink.line(more, {right, at.y + 21.0f}, kSmall, kSoft, HudInk::Right).x;
        const float cap = std::max(ink.measure(m.allKey, 0.66f * 25.0f, HudInk::Bold).x + 0.55f * 25.0f, 25.0f);
        ink.key(m.allKey, {right - w - 9.0f - cap, at.y + 9.0f}, 25.0f);
    }
    ink.crisp({at.x + 14.0f, at.y + head - 1.0f}, {extent.x - 28.0f, 1.0f}, fade(kSoft, 0.22f));
    float y = at.y + head + 2.0f;
    for (const size_t i : rows) {
        const Exit& e = m.exits[i];
        const bool on = usable(e);
        const vec4 words = on ? kWhite : fade(kSoft, 0.75f);
        const float mid = y + 0.5f * row;
        if (e.now) {
            ink.box({at.x + 8.0f, y + 2.0f}, {extent.x - 16.0f, row - 4.0f}, fade(kPlayer, 0.20f), 4.0f);
            ink.crisp({at.x + 8.0f, y + 2.0f}, {3.0f, row - 4.0f}, kPlayer);
        }
        const float r = m.all ? 13.5f : 17.0f;
        disc(ink, {at.x + 35.0f, mid}, r, sign(signOf(e.kind)), on ? kPlayer : kSoft, on, e.now ? 1.0f : 0.0f);
        const float tx = at.x + 64.0f;
        // Far or behind doors that are shut: the arrow steps back with the row.
        compassArrow(ink, {right - 9.0f, mid}, e.spot.angle, on ? kPlayer : fade(kSoft, 0.55f));
        const float far = right - 30.0f;
        ink.line(metres(e.distance), {far, m.all ? mid : mid - 0.5f}, m.all ? 20.0f : 24.0f, words, HudInk::Right, HudInk::Bold);
        const bool soon = on && !e.now && e.closes < 60.0;
        if (m.all) {
            ink.line(e.name, {tx, mid}, 20.0f, words);
            ink.line(e.status, {far - 78.0f, mid}, kSmall, e.now ? kPlayer : soon ? kWhite : fade(kSoft, on ? 1.0f : 0.75f), HudInk::Right, HudInk::Narrow);
        } else {
            ink.line(e.name, {tx, mid - 10.0f}, 22.0f, words, HudInk::Left, HudInk::Bold);
            const float w = ink.line(e.status, {tx, mid + 13.0f}, kSmall, e.now ? kPlayer : soon ? kWhite : kSoft, HudInk::Left, e.now || soon ? HudInk::Bold : HudInk::Plain).x;
            if (std::abs(e.spot.rise) > 3.0f) { // it is above you, or below
                const bool up = e.spot.rise > 0.0f;
                const std::string by = std::to_string(static_cast<int>(std::lround(std::abs(e.spot.rise)))) + (up ? " m up" : " m down");
                ink.crisp({tx + w + 11.0f, mid + 7.0f}, {1.0f, 13.0f}, fade(kSoft, 0.4f));
                ink.chevron({tx + w + 28.0f, mid + 13.0f + (up ? -4.0f : 4.0f)}, up ? 0.0f : 0.5f * kTurn, 5.5f, kSoft, 2.0f);
                ink.line(by, {tx + w + 40.0f, mid + 13.0f}, kSmall, kSoft);
            }
        }
        y += row;
    }
    return at.y + extent.y;
}

// What you are asked to do now.
void HudTop::task(HudInk& ink, float y) const {
    if (!m.task) return;
    const RaidHudState::Task& t = *m.task;
    const float in = ease(m_taskAge / 0.25f), before = std::exchange(ink.alpha, ink.alpha * in);
    const float wide = 380.0f, cap = t.key.empty() ? 0.0f : std::max(ink.measure(t.key, 0.66f * 32.0f, HudInk::Bold).x + 0.55f * 32.0f, 32.0f) + 14.0f;
    const vec2 at(kSideMargin - 24.0f * (1.0f - in), y);
    const float text = ink.measure(t.line, 23.0f, HudInk::Bold, wide - 40.0f - cap).y, high = 34.0f + std::max(text, 32.0f) + 26.0f;
    ink.plate(at, {wide, high});
    ink.ceramic(at, {wide, 34.0f});
    ink.picture(sign("contracts"), at + vec2(14.0f, 7.0f), vec2(20.0f), kInk);
    ink.line(t.title, at + vec2(43.0f, 17.0f), 21.0f, kInk, HudInk::Left, HudInk::Bold);
    if (t.of > 0) { // a square for each
        const float step = t.of <= 6 ? 20.0f : 0.0f;
        if (step > 0.0f)
            for (int i = 0; i < t.of; ++i) {
                const vec2 p = at + vec2(wide - 18.0f - step * static_cast<float>(t.of - i) + 6.0f, 10.0f);
                ink.box(p, vec2(14.0f), i < t.count || t.done ? kInk : vec4(0.0f), 2.0f, 2.0f, kInk);
            }
        else ink.line(std::to_string(t.count) + " of " + std::to_string(t.of), at + vec2(wide - 16.0f, 17.0f), 21.0f, kInk, HudInk::Right, HudInk::Bold);
    }
    const float mid = at.y + 34.0f + 0.5f * (high - 34.0f);
    if (!t.key.empty()) {
        const float faded = std::exchange(ink.alpha, ink.alpha * (1.0f - m_done));
        ink.key(t.key, {at.x + 18.0f, mid - 16.0f}, 32.0f);
        ink.alpha = faded;
    }
    if (m_done > 0.0f) { // a tick that is drawn
        const vec2 c(at.x + 34.0f, mid), a = c + vec2(-11.0f, 0.0f), b = c + vec2(-3.0f, 9.0f), d = c + vec2(12.0f, -9.0f);
        const float first = math::saturate(m_done / 0.4f), second = math::saturate((m_done - 0.4f) / 0.6f);
        ink.stroke(a, glm::mix(a, b, first), kPlayer, 4.0f, 2.0f);
        if (second > 0.0f) ink.stroke(b, glm::mix(b, d, second), kPlayer, 4.0f, 2.0f);
    }
    ink.text(t.line, {at.x + 18.0f + cap, mid - 0.5f * text - 1.0f}, 23.0f, t.done ? kSoft : kWhite, HudInk::Left, HudInk::Bold, wide - 40.0f - cap);
    ink.alpha = before;
}

void HudTop::said(HudInk& ink, const RaidSays& says) const {
    const std::string& line = says.line();
    if (line.empty()) return;
    const float x = 0.5f * ink.size.x, shown = says.shown(), before = std::exchange(ink.alpha, ink.alpha * shown);
    const float w = ink.measure(line, 21.0f, HudInk::Bold).x + 48.0f;
    const float open = 0.7f + 0.3f * ease(shown); // it opens to both sides
    ink.plate({x - 0.5f * w * open, kSaid}, {w * open, 32.0f});
    for (const float side : {-1.0f, 1.0f}) ink.crisp({x + side * (0.5f * w * open - 12.0f) - 1.5f, kSaid + 9.0f}, {3.0f, 14.0f}, kCream);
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
        const vec2 from(110.0f, 262.0f), to = size - vec2(110.0f, 250.0f), inside = glm::clamp(at, from, to);
        const bool out = glm::length(inside - at) > 1.0f;
        if (out && !stays) return;
        const vec2 off = at - inside;
        at = inside;
        const float gone = glm::length((at - middle) * vec2(0.8f, 1.0f)) / size.y;
        ink.alpha = before * strength * math::lerp(0.22f, 1.0f, glm::smoothstep(0.35f * kSpotFades, kSpotFades, gone));
        const float r = name.empty() ? 14.0f : 17.0f;
        const std::string far = metres(s.metres);
        const float w = std::max(ink.measure(far, 20.0f, HudInk::Bold).x, name.empty() ? 0.0f : ink.measure(name, kSmall).x) + 18.0f, h = name.empty() ? 25.0f : 46.0f;
        UiRect box{{at.x - 0.5f * w, at.y - r}, {w, 2.0f * r + 10.0f + h}};
        for (int again = 0; again < 6; ++again) // one above the other when two are in the same place
            for (const UiRect& t : taken)
                if (!box.intersect(t).empty()) box.pos.y = t.pos.y - box.size.y - 6.0f;
        if (box.pos.y < 225.0f) return;
        taken.push_back(box);
        const vec2 c(at.x, box.pos.y + r);
        disc(ink, c, r, picture, colour, full, beats, true);
        const vec2 plate{at.x - 0.5f * w, c.y + r + 9.0f};
        ink.box(plate, {w, h}, fade(kGraphite, 0.86f), 4.0f);
        ink.line(far, {at.x, plate.y + 12.5f}, 20.0f, full ? kWhite : kSoft, HudInk::Middle, HudInk::Bold);
        if (!name.empty()) ink.line(name, {at.x, plate.y + 33.0f}, kSmall, kSoft, HudInk::Middle);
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
    for (const size_t i : m_near)
        if (i < m.exits.size() && !(m.all && m_all > 0.0f)) mark(m.exits[i].spot, sign(signOf(m.exits[i].kind)), kPlayer, usable(m.exits[i]), m.exits[i].now ? 1.0f : 0.0f, "", m.exits[i].now ? 1.0f : 0.8f, m.exits[i].now);
    if (m.all)
        for (const Exit& e : m.exits) mark(e.spot, sign(signOf(e.kind)), usable(e) ? kPlayer : kSoft, usable(e), e.now ? 1.0f : 0.0f, e.name, m_all, false);
    ink.alpha = before;
}

} // namespace wl
