#include "render/Overlay2D.h"
#include "render/Color.h"
#include <algorithm>
#include <cmath>
#include <string>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_easy_font.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace sd {

vec4 Overlay2D::convert(vec4 c) const { return m_linear ? color::toLinear(c) : c; }

void Overlay2D::quad(vec2 a, vec2 b, vec2 c, vec2 d, vec4 color) {
    m_vertices.insert(m_vertices.end(), {{a, color}, {b, color}, {c, color}, {a, color}, {c, color}, {d, color}});
}

void Overlay2D::rect(vec2 pos, vec2 size, vec4 color) {
    vec4 c = convert(color);
    quad(pos, {pos.x + size.x, pos.y}, pos + size, {pos.x, pos.y + size.y}, c);
}

void Overlay2D::rectOutline(vec2 pos, vec2 size, vec4 color, float t) {
    rect(pos, {size.x, t}, color);
    rect({pos.x, pos.y + size.y - t}, {size.x, t}, color);
    rect({pos.x, pos.y + t}, {t, size.y - 2 * t}, color);
    rect({pos.x + size.x - t, pos.y + t}, {t, size.y - 2 * t}, color);
}

void Overlay2D::line(vec2 a, vec2 b, vec4 color, float thickness) {
    vec2 d = b - a;
    float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1e-5f) return;
    vec2 n = vec2(-d.y, d.x) / len * (thickness * 0.5f);
    quad(a - n, b - n, b + n, a + n, convert(color));
}

void Overlay2D::text(vec2 pos, std::string_view str, vec4 color, float scale) {
    if (str.empty()) return;
    std::string s(str); // stb_easy_font wants a null-terminated string
    // stb_easy_font emits 4 vertices per quad, 16 bytes each (x, y, z, rgba8).
    static thread_local std::vector<char> buffer;
    buffer.resize(s.size() * 1200 + 1024);
    int quads = stb_easy_font_print(0.0f, 0.0f, s.data(), nullptr, buffer.data(), static_cast<int>(buffer.size()));
    vec4 c = convert(color);
    const float* v = reinterpret_cast<const float*>(buffer.data());
    for (int q = 0; q < quads; ++q) {
        vec2 p[4];
        for (int k = 0; k < 4; ++k) {
            const float* vert = v + (q * 4 + k) * 4;
            p[k] = pos + vec2(vert[0], vert[1]) * scale;
        }
        quad(p[0], p[1], p[2], p[3], c);
    }
}

vec2 Overlay2D::measureText(std::string_view str, float scale) const {
    std::string s(str);
    float w = static_cast<float>(stb_easy_font_width(s.data()));
    float h = static_cast<float>(stb_easy_font_height(s.data()));
    return vec2(w, h) * scale;
}

// --- Text layout ---------------------------------------------------------------

namespace {

// Glyph advance in font pixels, matching stb_easy_font_print (no extra spacing is ever set).
int charAdvance(char ch) {
    unsigned char u = static_cast<unsigned char>(ch);
    if (u < 32 || u > 126) u = '?';
    return stb_easy_font_charinfo[u - 32].advance & 15;
}

int spanWidth(std::string_view text, size_t a, size_t b) {
    int w = 0;
    for (size_t i = a; i < b; ++i) w += charAdvance(text[i]);
    return w;
}

// Replace bytes the font can't draw (it indexes a table with them) by '?'.
std::string printable(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        unsigned char u = static_cast<unsigned char>(ch);
        if (u < 32 || u > 126) ch = '?';
    }
    return out;
}

constexpr float kLineHeight = 12.0f; // stb_easy_font advances 12 font pixels per '\n'

} // namespace

std::vector<Overlay2D::LineSpan> Overlay2D::layoutLines(std::string_view text, float maxWidth, float scale) const {
    std::vector<LineSpan> lines;
    if (text.empty()) return lines;
    const bool wrap = maxWidth > 0.0f && scale > 0.0f;
    const float limit = wrap ? maxWidth / scale : 0.0f;
    auto fits = [&](int w) { return !wrap || static_cast<float>(w) <= limit + 1e-3f; };

    size_t paraStart = 0;
    for (;;) {
        size_t paraEnd = text.find('\n', paraStart);
        if (paraEnd == std::string_view::npos) paraEnd = text.size();

        const size_t linesBefore = lines.size();
        bool open = false;
        LineSpan cur;
        size_t i = paraStart;
        while (i < paraEnd) {
            const size_t gapStart = i;
            while (i < paraEnd && text[i] == ' ') ++i;
            const size_t wordStart = i;
            while (i < paraEnd && text[i] != ' ') ++i;
            const size_t wordEnd = i;
            if (wordStart == wordEnd) break; // only trailing spaces left
            const int gapW = spanWidth(text, gapStart, wordStart);
            const int wordW = spanWidth(text, wordStart, wordEnd);

            if (open) {
                if (fits(cur.width + gapW + wordW)) {
                    cur.length = wordEnd - cur.start;
                    cur.width += gapW + wordW;
                    continue;
                }
                lines.push_back(cur); // break here; the gap is dropped
                open = false;
            } else if (gapStart == paraStart && gapW > 0 && fits(gapW + wordW)) {
                cur = {gapStart, wordEnd - gapStart, gapW + wordW}; // keep leading indentation
                open = true;
                continue;
            }

            // Word starts a fresh line; split it by characters if it is too wide.
            size_t s = wordStart;
            while (s < wordEnd) {
                size_t e = s;
                int w = 0;
                while (e < wordEnd) {
                    const int adv = charAdvance(text[e]);
                    if (e > s && !fits(w + adv)) break; // at least one char per line
                    w += adv;
                    ++e;
                }
                if (e < wordEnd) {
                    lines.push_back({s, e - s, w});
                } else {
                    cur = {s, e - s, w};
                    open = true;
                }
                s = e;
            }
        }
        if (open) lines.push_back(cur);
        if (lines.size() == linesBefore) lines.push_back({paraStart, 0, 0}); // blank line

        if (paraEnd >= text.size()) break;
        paraStart = paraEnd + 1;
    }
    return lines;
}

std::vector<std::string> Overlay2D::wrapText(std::string_view text, float maxWidth, float scale) const {
    std::vector<std::string> out;
    for (const LineSpan& l : layoutLines(text, maxWidth, scale)) out.emplace_back(text.substr(l.start, l.length));
    return out;
}

vec2 Overlay2D::measureWrapped(std::string_view text, float maxWidth, const TextStyle& style) const {
    std::vector<LineSpan> lines = layoutLines(text, maxWidth, style.scale);
    if (lines.empty()) return vec2(0.0f);
    int widest = 0;
    for (const LineSpan& l : lines) widest = l.width > widest ? l.width : widest;
    const float n = static_cast<float>(lines.size());
    return {static_cast<float>(widest) * style.scale,
            kLineHeight * style.scale * ((n - 1.0f) * style.lineSpacing + 1.0f)};
}

vec2 Overlay2D::textBlock(vec2 pos, std::string_view str, float maxWidth, const TextStyle& style,
                          size_t visibleChars) {
    std::vector<LineSpan> lines = layoutLines(str, maxWidth, style.scale);
    if (lines.empty()) return vec2(0.0f);
    const float pitch = kLineHeight * style.scale * style.lineSpacing;
    int widest = 0;
    for (const LineSpan& l : lines) widest = l.width > widest ? l.width : widest;

    const bool shadow = style.shadowColor.a > 0.0f;
    for (int pass = shadow ? 0 : 1; pass < 2; ++pass) {
        const vec2 offset = pass == 0 ? style.shadowOffset * style.scale : vec2(0.0f);
        const vec4 col = pass == 0 ? style.shadowColor : style.color;
        for (size_t i = 0; i < lines.size(); ++i) {
            const LineSpan& l = lines[i];
            size_t count = l.length;
            if (visibleChars != std::string_view::npos) {
                count = visibleChars <= l.start ? 0 : std::min(l.length, visibleChars - l.start);
            }
            if (count == 0) continue;
            const float w = static_cast<float>(l.width) * style.scale;
            float x = pos.x;
            if (style.align == TextAlign::Center) x -= w * 0.5f;
            else if (style.align == TextAlign::Right) x -= w;
            const vec2 p = vec2(x, pos.y + pitch * static_cast<float>(i)) + offset;
            text(p, printable(str.substr(l.start, count)), col, style.scale);
        }
    }
    const float n = static_cast<float>(lines.size());
    return {static_cast<float>(widest) * style.scale,
            kLineHeight * style.scale * ((n - 1.0f) * style.lineSpacing + 1.0f)};
}

void Overlay2D::textCentered(vec2 center, std::string_view str, const TextStyle& style) {
    TextStyle s = style;
    s.align = TextAlign::Center;
    vec2 size = measureWrapped(str, 0.0f, s);
    textBlock({center.x, center.y - size.y * 0.5f}, str, 0.0f, s);
}

void Overlay2D::fullscreenFade(vec4 color) { m_fades.push_back(color); }

void Overlay2D::finalize(vec2 screenSize) {
    m_fadeStart = m_vertices.size();
    for (const vec4& c : m_fades) rect({0.0f, 0.0f}, screenSize, c);
    m_fades.clear();
}

} // namespace sd
