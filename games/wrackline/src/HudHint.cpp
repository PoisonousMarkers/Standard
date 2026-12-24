#include "HudHint.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace wl {

using namespace hud;

std::vector<KeyedWord> keyedWords(const std::string& t) {
    std::vector<KeyedWord> out;
    bool spaced = true;
    for (size_t at = 0; at < t.size();) {
        if (t[at] == ' ') {
            ++at, spaced = true;
            continue;
        }
        size_t end = t[at] == '[' ? t.find(']', at) : std::string::npos;
        KeyedWord w{.key = end != std::string::npos && end > at + 1, .joins = !spaced};
        if (!w.key) end = std::min(t.find_first_of(" [", at + 1), t.size());
        w.text = w.key ? t.substr(at + 1, end - at - 1) : t.substr(at, end - at);
        at = end + (w.key ? 1 : 0);
        spaced = false;
        out.push_back(std::move(w));
    }
    return out;
}

// --- Keys -------------------------------------------------------------------------------------

namespace {

constexpr const char* kArms[] = {"up", "right", "down", "left"};

struct Glyph {
    enum What { Letters, Mouse, Stick, Cross } what = Letters;
    int which = 0; // Mouse: 0 all of it, 1 left, 2 right. Stick: 1 left, 2 right. Cross: the arm
};
Glyph glyphOf(std::string name) {
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (name == "mouse") return {Glyph::Mouse, 0};
    if (name == "left mouse") return {Glyph::Mouse, 1};
    if (name == "right mouse") return {Glyph::Mouse, 2};
    if (name == "left stick" || name == "l3") return {Glyph::Stick, 1};
    if (name == "right stick" || name == "r3") return {Glyph::Stick, 2};
    if (name.starts_with("d-pad ")) name = name.substr(6);
    for (int i = 0; i < 4; ++i)
        if (name == kArms[i]) return {Glyph::Cross, i};
    return {};
}

} // namespace

float keyCapWide(HudInk& ink, const std::string& name, float high) {
    if (glyphOf(name).what != Glyph::Letters) return high;
    return std::max(ink.measure(name, 0.66f * high, HudInk::Bold).x + 0.55f * high, high);
}

float keyCap(HudInk& ink, const std::string& name, vec2 at, float high, bool lit) {
    const float wide = keyCapWide(ink, name, high), s = high / 30.0f;
    ink.sliced("hud/key.png", 24.0f, 0.42f * s, at, {wide, high}, lit ? vec4(1.0f) : vec4(0.33f, 0.36f, 0.38f, 1.0f), lit ? kCeramic : fade(kSoft, 0.3f));
    const vec4 print = lit ? kInk : kSoft;
    const vec2 middle = at + vec2(0.5f * wide, 0.47f * high);
    const Glyph g = glyphOf(name);
    if (g.what == Glyph::Mouse) {
        static constexpr const char* kFiles[] = {"hud/hint_mouse.png", "hud/hint_mouse_left.png", "hud/hint_mouse_right.png"};
        ink.picture(art(kFiles[g.which]), middle - vec2(11.0f, 11.0f) * s, vec2(22.0f) * s, print);
    } else if (g.what == Glyph::Stick) {
        ink.arc(middle, 9.2f * s, 0.0f, kTurn, print, 1.8f * s);
        ink.line(g.which == 1 ? "L" : "R", middle, 14.0f * s, print, HudInk::Middle, HudInk::Bold);
    } else if (g.what == Glyph::Cross) {
        ink.box(middle - vec2(2.9f * s), vec2(5.8f * s), fade(print, 0.34f));
        for (int i = 0; i < 4; ++i) {
            const vec2 to = glm::round(toward(static_cast<float>(i) * 0.25f * kTurn));
            const bool on = i == g.which;
            const float half = (on ? 3.4f : 2.9f) * s;
            ink.box(middle + to * (on ? 6.3f : 5.8f) * s - vec2(half), vec2(2.0f * half), fade(print, on ? 1.0f : 0.34f));
        }
    } else ink.line(name, middle, 0.66f * high, print, HudInk::Middle, HudInk::Bold);
    return wide;
}

// --- Words with keys among them ----------------------------------------------------------------

namespace {

float capHigh(float points) { return std::round(1.28f * points); }

std::vector<KeyedText::Row> rowsOf(const std::vector<KeyedWord>& words, const std::vector<float>& wide, float space, float most) {
    std::vector<KeyedText::Row> rows(1);
    for (size_t i = 0; i < words.size();) {
        size_t end = i + 1; // what belongs together stays in one row
        while (end < words.size() && words[end].joins) ++end;
        float all = 0.0f;
        for (size_t j = i; j < end; ++j) all += wide[j];
        if (!rows.back().words.empty() && rows.back().wide + space + all > most) rows.emplace_back();
        KeyedText::Row& r = rows.back();
        r.wide += (r.words.empty() ? 0.0f : space) + all;
        r.words.insert(r.words.end(), words.begin() + static_cast<std::ptrdiff_t>(i), words.begin() + static_cast<std::ptrdiff_t>(end));
        i = end;
    }
    return rows;
}

} // namespace

KeyedText keyedText(HudInk& ink, const std::string& text, float points, float most) {
    KeyedText out;
    out.points = points, out.high = capHigh(points) + 8.0f;
    const std::vector<KeyedWord> words = keyedWords(text);
    if (words.empty()) return out;
    std::vector<float> wide;
    for (const KeyedWord& w : words) wide.push_back(w.key ? keyCapWide(ink, w.text, capHigh(points)) : ink.measure(w.text, points).x);
    const float space = 0.30f * points;
    out.rows = rowsOf(words, wide, space, most);
    for (float less = most - 20.0f; out.rows.size() > 1 && less > 0.4f * most; less -= 20.0f) { // no last word by itself
        auto tight = rowsOf(words, wide, space, less);
        if (tight.size() > out.rows.size()) break;
        out.rows = std::move(tight);
    }
    for (const KeyedText::Row& r : out.rows) out.size.x = std::max(out.size.x, r.wide);
    out.size.y = out.high * static_cast<float>(out.rows.size());
    return out;
}

void draw(HudInk& ink, const KeyedText& text, vec2 top, vec4 colour) {
    const float cap = capHigh(text.points), space = 0.30f * text.points;
    float middle = top.y + 0.5f * text.high;
    for (const KeyedText::Row& r : text.rows) {
        float x = std::round((top.x - 0.5f * r.wide) * ink.k) / ink.k;
        for (size_t i = 0; i < r.words.size(); ++i) {
            const KeyedWord& w = r.words[i];
            if (i > 0 && !w.joins) x += space;
            if (w.key) x += keyCap(ink, w.text, {x, middle - 0.5f * cap}, cap);
            else x += ink.line(w.text, {x, middle}, text.points, colour).x;
        }
        middle += text.high;
    }
}

// --- The hint ---------------------------------------------------------------------------------

void HudHint::update(const std::string& hint, bool overPack, std::span<const Box> busy, float dt) {
    m_next = hint, m_pack = overPack;
    m_busy.assign(busy.begin(), busy.end());
    if (m_text != m_next && m_shown <= 0.0f) m_text = m_next, m_place = m_pack ? Pack : Middle, m_there = 1.0f;
    m_shown = math::saturate(m_shown + (m_text == m_next && !m_text.empty() ? dt / 0.22f : -dt / 0.18f));
    if (m_want != m_place) {
        m_there -= dt / 0.12f;
        if (m_there <= 0.0f) m_place = m_want, m_there = 0.0f;
    } else m_there = std::min(m_there + dt / 0.18f, 1.0f);
}

vec2 HudHint::corner(Place place, vec2 e, vec2 size) const {
    const float x = 0.5f * (size.x - e.x), card = 0.735f * size.y; // where the use key's card is when it has no place of its own
    switch (place) {
    case Low: return {x, card + 76.0f};
    case High: return {x, 0.235f * size.y};
    case Pack: return {x, size.y - 22.0f - e.y};
    default: return {x, card - 16.0f - e.y};
    }
}

void HudHint::draw(HudInk& ink) const {
    if (m_text.empty()) return;
    const KeyedText t = keyedText(ink, m_text, 24.0f, std::min(0.44f * ink.size.x, 780.0f));
    const vec2 extent = t.size + vec2(62.0f, 20.0f);
    // It stays where it is until something else comes there.
    const auto clear = [&](Place p) {
        const vec2 a = corner(p, extent, ink.size), b = a + extent;
        if (p == Low && (b.y > ink.size.y - kTopMargin || (b.y > ink.size.y - 200.0f && (a.x < 582.0f || b.x > ink.size.x - 648.0f)))) return false; // what you carry is there
        return std::none_of(m_busy.begin(), m_busy.end(), [&](const Box& o) { const vec2 f = o.from / ink.k, u = o.to / ink.k; return f.x < b.x && u.x > a.x && f.y < b.y && u.y > a.y; });
    };
    if (m_pack) m_want = Pack;
    else if (m_place != Pack && clear(m_place)) m_want = m_place;
    else m_want = clear(Middle) ? Middle : clear(Low) ? Low : clear(High) ? High : Middle;
    if (m_shown <= 0.0f || m_there <= 0.0f) return;
    const float in = ease(m_shown), before = std::exchange(ink.alpha, ink.alpha * in * ease(m_there));
    const vec2 at = corner(m_place, extent, ink.size) + vec2(0.0f, 8.0f * (1.0f - in));
    ink.plate(at, extent);
    wl::draw(ink, t, at + vec2(0.5f * extent.x + 5.0f, 10.0f), kWhite);
    ink.alpha = before;
}

} // namespace wl
