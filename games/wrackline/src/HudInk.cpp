#include "HudInk.h"
#include "Fittings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace wl {

namespace hud {
std::string clock(double seconds) {
    const int s = static_cast<int>(std::ceil(std::max(seconds, 0.0)));
    char t[16];
    std::snprintf(t, sizeof(t), "%d:%02d", s / 60, s % 60);
    return t;
}
std::string metres(float m) {
    char t[24];
    if (m < 1000.0f) std::snprintf(t, sizeof(t), "%d m", static_cast<int>(std::lround(m)));
    else std::snprintf(t, sizeof(t), "%.1f km", static_cast<double>(m) / 1000.0);
    return t;
}
} // namespace hud

using namespace hud;

FontRef hudFace(HudInk::Face face) {
    static std::weak_ptr<Font> kept[2];
    if (face != HudInk::Engraved && face != HudInk::Narrow) return nullptr;
    std::weak_ptr<Font>& k = kept[face == HudInk::Narrow];
    if (FontRef f = k.lock()) return f;
    FontRef f = Font::load(face == HudInk::Narrow ? "fonts/RoutedGothic-Narrow.ttf" : "fonts/RoutedGothic.ttf");
    k = f;
    return f;
}

void HudInk::begin(UiContext& ctx, UiDrawList& list, const UiPaint& paint, float now) {
    c = &ctx;
    l = &list;
    k = std::max(ctx.scale(), 1e-3f);
    alpha = paint.opacity;
    size = paint.rect.size / k;
    time = now;
}

TextFormat HudInk::format(float points, Face face, Side side) {
    TextFormat f;
    const FontRef own = art("strip.png") ? hudFace(face) : nullptr; // the tests have no files
    f.font = own ? own : face == Bold ? c->boldFont() : c->font();
    f.bold = c->boldFont();
    f.size = points;
    f.rich = false;
    f.align = side == Middle ? TextAlign::Center : side == Right ? TextAlign::Right : TextAlign::Left;
    return f;
}

const TextLayout& HudInk::laid(const std::string& t, const TextFormat& f, float width) {
    char how[96];
    std::snprintf(how, sizeof(how), "%p %.2f %.1f %d %.2f %.2f %.2f %.3f|", static_cast<const void*>(f.font.get()), static_cast<double>(f.size), static_cast<double>(width), static_cast<int>(f.align),
                  static_cast<double>(f.color.r), static_cast<double>(f.color.g), static_cast<double>(f.color.b), static_cast<double>(f.color.a));
    const std::string key = how + t;
    if (const auto it = m_laid.find(key); it != m_laid.end()) return it->second.text;
    if (m_laid.size() > 600) m_laid.clear(); // running numbers and fading colours
    return m_laid.insert_or_assign(key, Laid{f.font, layoutText(t, f, width)}).first->second.text;
}

vec2 HudInk::measure(const std::string& t, float points, Face face, float width) { return laid(t, format(points, face), width).size; }

vec2 HudInk::text(const std::string& t, vec2 at, float points, vec4 colour, Side side, Face face, float width, bool shadow) {
    TextFormat f = format(points, face, side);
    f.color = colour;
    const vec2 e = laid(t, f, width).size;
    const vec2 p{at.x - (side == Middle ? 0.5f : side == Right ? 1.0f : 0.0f) * e.x, at.y};
    if (shadow) {
        f.color = vec4(0.0f, 0.0f, 0.0f, 0.60f * colour.a);
        const TextLayout& under = laid(t, f, width);
        for (const vec2 d : {vec2(1.2f, 0.0f), vec2(-1.2f, 0.0f), vec2(0.0f, 1.2f), vec2(0.0f, -1.2f)}) l->text(under, (p + d) * k, alpha * 0.7f, static_cast<size_t>(-1), k);
    }
    f.color = colour;
    l->text(laid(t, f, width), glm::round(p * k), alpha, static_cast<size_t>(-1), k);
    return e;
}

vec2 HudInk::line(const std::string& t, vec2 middle, float points, vec4 colour, Side side, Face face) {
    const vec2 e = measure(t, points, face);
    // The middle of the capitals is a little under the middle of the line.
    return text(t, {middle.x, middle.y - 0.5f * e.y - 0.02f * points}, points, colour, side, face);
}

float HudInk::figuresWidth(const std::string& t, float points, Face face) {
    const float wide = measure("0", points, face).x;
    float w = 0.0f;
    for (const char ch : t) w += ch >= '0' && ch <= '9' ? wide : ch == ' ' ? 0.27f * points : measure(std::string(1, ch), points, face).x;
    return w;
}

float HudInk::figures(const std::string& t, vec2 middle, float points, vec4 colour, Side side, Face face, bool quiet) {
    const float all = figuresWidth(t, points, face), wide = measure("0", points, face).x;
    float x = middle.x - (side == Middle ? 0.5f : side == Right ? 1.0f : 0.0f) * all;
    bool leading = quiet;
    for (size_t i = 0; i < t.size(); ++i) {
        const std::string one(1, t[i]);
        const bool digit = t[i] >= '0' && t[i] <= '9';
        if (t[i] != '0' || i + 1 == t.size()) leading = false;
        const float own = t[i] == ' ' ? 0.27f * points : measure(one, points, face).x, room = digit ? wide : own;
        line(one, {x + 0.5f * (room - own), middle.y}, points, leading ? fade(colour, 0.30f) : colour, Left, face);
        x += room;
    }
    return all;
}

void HudInk::box(vec2 at, vec2 extent, vec4 colour, float radius, float border, vec4 edge) {
    l->rect(at * k, extent * k, fade(colour, alpha), radius * k, border > 0.0f ? std::max(border * k, 1.0f) : 0.0f, fade(edge, alpha));
}
void HudInk::crisp(vec2 at, vec2 extent, vec4 colour) {
    const vec2 p = glm::round(at * k);
    l->rect(p, glm::max(glm::round(extent * k), vec2(1.0f)), fade(colour, alpha));
}
void HudInk::stroke(vec2 a, vec2 b, vec4 colour, float thick, float radius) { l->line(a * k, b * k, fade(colour, alpha), std::max(thick * k, 1.0f), radius * k); }
void HudInk::outlined(vec2 a, vec2 b, vec4 colour, float thick) {
    const vec2 d = b - a, u = d / std::max(glm::length(d), 1e-3f) * 1.25f;
    stroke(a - u, b + u, vec4(0.0f, 0.0f, 0.0f, 0.55f * colour.a), thick + 2.5f, 1.0f);
    stroke(a, b, colour, thick);
}
void HudInk::arc(vec2 centre, float radius, float from, float to, vec4 colour, float thick, float border, vec4 edge) {
    l->arc(centre * k, radius * k, std::max(thick * k, 1.0f), from, to, fade(colour, alpha), border > 0.0f ? std::max(border * k, 1.0f) : 0.0f, fade(edge, alpha));
}
void HudInk::chevron(vec2 at, float angle, float reach, vec4 colour, float thick, bool dark) {
    const vec2 d = toward(angle), side(-d.y, d.x);
    const vec2 a = at - d * reach + side * reach, b = at - d * reach - side * reach;
    if (dark)
        for (const vec2 e : {a, b}) stroke(e, at + d * 0.35f * thick, vec4(0.0f, 0.0f, 0.0f, 0.55f * colour.a), thick + 2.5f, 0.5f * thick);
    for (const vec2 e : {a, b}) stroke(e, at + (at - e) * (0.18f * thick / std::max(reach, 1.0f)), colour, thick, 0.4f * thick);
}
void HudInk::wedge(vec2 point, float angle, float length, float half, vec4 colour) {
    const vec2 d = toward(angle), side(-d.y, d.x);
    if (const TextureRef t = art("hud/wedge.png")) turned(t, point - d * 0.5f * length, {2.0f * half, length}, angle, colour);
    else
        for (const float s : {-1.0f, 0.0f, 1.0f}) stroke(point - d * length + side * half * 0.6f * s, point, colour, 0.6f * half);
}
void HudInk::glow(vec2 at, vec2 extent, vec4 colour, float radius, float blur) { l->shadow(at * k, extent * k, fade(colour, alpha), radius * k, blur * k); }
void HudInk::picture(const TextureRef& t, vec2 at, vec2 extent, vec4 tint) { drawPicture(*l, t, {at * k, extent * k}, tint, alpha); }
void HudInk::stretched(const TextureRef& t, vec2 at, vec2 extent, vec4 tint, vec2 uv0, vec2 uv1) {
    if (t) l->image(t.get(), at * k, extent * k, fade(tint, alpha), uv0, uv1);
}
void HudInk::turned(const TextureRef& t, vec2 centre, vec2 extent, float angle, vec4 tint) {
    if (t) l->imageTurned(t.get(), centre * k, extent * k, angle, fade(tint, alpha));
}
void HudInk::sliced(const char* file, float border, float scale, vec2 at, vec2 extent, vec4 tint, vec4 plain) {
    drawSlice(*l, file, border, scale * k, {at * k, extent * k}, fade(tint, alpha), fade(plain, alpha));
}

void HudInk::plate(vec2 at, vec2 extent, float strength) {
    glow(at + vec2(0.0f, 2.0f), extent, vec4(0.0f, 0.0f, 0.0f, 0.34f * strength), 8.0f, 12.0f);
    sliced("hud/plate.png", 30.0f, 0.5f, at, extent, vec4(1.0f, 1.0f, 1.0f, strength), fade(kGraphite, 0.92f * strength));
}
void HudInk::ceramic(vec2 at, vec2 extent, vec4 tint) { sliced("hud/ceramic.png", 30.0f, 0.5f, at, extent, tint, vec4(vec3(kCeramic) * vec3(tint), tint.a)); }
void HudInk::bed(vec2 at, vec2 extent, float strength) {
    if (const TextureRef t = art("hud/bed.png")) stretched(t, at, extent, vec4(1.0f, 1.0f, 1.0f, strength));
    else box(at, extent, fade(kGraphite, 0.8f * strength));
}
float HudInk::pulses(float age) { return age >= 3.0f ? 1.0f : 0.5f + 0.5f * std::cos(age * kTurn); }
void HudInk::low(vec2 at, vec2 extent, float urgent) { ceramic(at, extent, vec4(1.0f, 1.0f, 1.0f, urgent > 0.0f ? urgent : 1.0f)); }

float HudInk::key(const std::string& name, vec2 at, float high, float held) {
    const float points = 0.66f * high, w = std::max(measure(name, points, Bold).x + 0.55f * high, high);
    sliced("hud/key.png", 24.0f, 0.42f * high / 30.0f, at, {w, high}, vec4(1.0f), kCeramic);
    line(name, at + vec2(0.5f * w, 0.47f * high), points, kInk, Middle, Bold);
    if (held > 0.0f) box(at - vec2(4.0f), vec2(w, high) + vec2(8.0f), vec4(0.0f), 8.0f, 2.5f, fade(kWhite, 0.25f + 0.75f * held));
    return w;
}

} // namespace wl
