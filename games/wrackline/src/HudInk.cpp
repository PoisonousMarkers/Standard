#include "HudInk.h"
#include "UiFonts.h"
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
    ++m_frame;
    if (m_stood.size() > 400) m_stood.clear(); // sizes that glide
}

float HudInk::anglePanel(size_t first, Side side) {
    // The outside edge stays put. The inside edge recedes toward the horizon,
    // with the same projection for every glyph, icon, rule and shadow.
    const vec2 pivot((side == Left ? kSideMargin : size.x - kSideMargin) * k, size.y * k * 0.5f);
    const float depth = (side == Left ? 0.10f : -0.10f) / (std::max(size.y, 1080.0f) * k);
    float bottom = 0.0f;
    l->projectSince(first, [&](vec2 pixel) {
        const vec2 d = pixel - pivot;
        const vec2 at = pivot + d / (1.0f + d.x * depth);
        bottom = std::max(bottom, at.y);
        return at;
    });
    return bottom / k;
}

bool HudInk::rests(const Font* font, float points, vec2 pixels) {
    Stood& s = m_stood[std::hash<const Font*>{}(font) ^ (std::hash<float>{}(points) * 0x9e3779b9u)];
    if (s.frame != m_frame) {
        if (s.frame + 1 == m_frame) s.before.swap(s.now);
        else s.before.clear();
        s.now.clear(), s.frame = m_frame;
    }
    if (s.now.size() < 256) s.now.push_back(pixels);
    for (const vec2 b : s.before)
        if (std::abs(b.x - pixels.x) < 0.02f && std::abs(b.y - pixels.y) < 0.02f) return true;
    return false;
}

TextFormat HudInk::format(float points, Face face, Side side) {
    TextFormat f;
    FontRef own;
    if (uiFont() == 0 && (face == Engraved || face == Narrow)) {
        FontRef& kept = m_faces[face == Narrow];
        if (!kept && art("strip.png")) kept = hudFace(face); // the tests have no files
        own = kept;
    }
    f.font = own ? own : face == Bold ? c->boldFont() : c->font();
    f.bold = c->boldFont();
    f.size = sized(points);
    f.rich = false;
    f.align = side == Middle ? TextAlign::Center : side == Right ? TextAlign::Right : TextAlign::Left;
    return f;
}

size_t HudInk::Hash::operator()(const Asked& a) const {
    size_t h = std::hash<std::string_view>{}(a.words);
    const auto add = [&h](size_t v) { h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2); };
    add(std::hash<const Font*>{}(a.look.font));
    add(std::hash<float>{}(a.look.size));
    add(std::hash<float>{}(a.look.width));
    add(static_cast<size_t>(a.look.align));
    for (const int c : a.look.colour) add(static_cast<size_t>(c));
    return h;
}

const TextLayout& HudInk::laid(const std::string& t, const TextFormat& f, float width) {
    const auto part = [](float v, float parts) { return static_cast<int>(std::lround(v * parts)); };
    const Look look{f.font.get(), static_cast<int>(f.align), f.size, width, {part(f.color.r, 100.0f), part(f.color.g, 100.0f), part(f.color.b, 100.0f), part(f.color.a, 1000.0f)}};
    if (const auto it = m_laid.find(Asked{look, t}); it != m_laid.end()) return it->second.text;
    if (m_laid.size() > 600) m_laid.clear(); // running numbers and fading colours
    return m_laid.insert_or_assign(Key{look, t}, Laid{f.font, layoutText(t, f, width)}).first->second.text;
}

vec2 HudInk::measure(const std::string& t, float points, Face face, float width) { return laid(t, format(points, face), width).size; }

vec2 HudInk::text(const std::string& t, vec2 at, float points, vec4 colour, Side side, Face face, float width, bool shadow) {
    TextFormat f = format(points, face, side);
    f.color = colour;
    const TextLayout& first = laid(t, f, width);
    const vec2 e = first.size;
    const float base = first.lines.empty() ? 0.0f : first.lines.front().baseline * k; // of its first line, pixels under its top
    const vec2 p{at.x - (side == Middle ? 0.5f : side == Right ? 1.0f : 0.0f) * e.x, at.y};
    vec2 q = p * k;
    if (rests(f.font.get(), f.size, q)) q = {std::round(q.x), std::round(q.y + base) - base};
    if (shadow) {
        f.color = vec4(0.0f, 0.0f, 0.0f, 0.60f * colour.a);
        const TextLayout& under = laid(t, f, width);
        for (const vec2 d : {vec2(1.2f, 0.0f), vec2(-1.2f, 0.0f), vec2(0.0f, 1.2f), vec2(0.0f, -1.2f)}) l->text(under, q + d * k, alpha * 0.7f, static_cast<size_t>(-1), k);
    }
    f.color = colour;
    const TextLayout& words = laid(t, f, width);
    if (f.size * k >= kBolderUnder || face == Bold) l->text(words, q, alpha, static_cast<size_t>(-1), k); // Bold is heavy enough
    else { // twice, so that what is full stays as opaque as it was asked for and only the edges gain
        const float all = math::saturate(colour.a * alpha), each = 1.0f - std::sqrt(1.0f - all);
        const float spread = 0.30f * math::saturate((kBolderUnder - f.size * k) / 2.0f + 0.5f);
        for (const float d : {-spread, spread}) l->text(words, q + vec2(d, 0.0f), colour.a > 1e-4f ? each / colour.a : 0.0f, static_cast<size_t>(-1), k);
    }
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
    for (const char ch : t) w += ch >= '0' && ch <= '9' ? wide : ch == ' ' ? 0.27f * sized(points) : measure(std::string(1, ch), points, face).x;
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
        const float own = t[i] == ' ' ? 0.27f * sized(points) : measure(one, points, face).x, room = digit ? wide : own;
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
// Not UiDrawList::nineSlice: small plates are lower than two of its corners. There the corners would be squeezed out of shape,
// and the strip between them, a few pixels for half the picture, would come from a far smaller copy of it in which the edges
// have run into the face. Here a corner is cut short instead, and all is taken from the picture at one scale.
void HudInk::sliced(const char* file, float border, float scale, vec2 at, vec2 extent, vec4 tint, vec4 plain) {
    const TextureRef t = art(file);
    if (!t) return drawSlice(*l, file, border, scale * k, {at * k, extent * k}, fade(tint, alpha), fade(plain, alpha));
    const vec2 pos = glm::round(at * k), full = glm::round(extent * k), tex(static_cast<float>(t->width()), static_cast<float>(t->height()));
    if (full.x < 1.0f || full.y < 1.0f) return;
    const float least = 0.55f * border; // of a corner: its chamfer
    const float px = std::min(scale * k, 0.5f * std::min(full.x, full.y) / least); // pixels for one of the picture's
    float cut[2][4], uv[2][4], inner[2][2] = {};
    for (int d = 0; d < 2; ++d) {
        const float corner = std::min(std::round(border * px), std::floor(0.5f * full[d])), taken = corner / px; // pixels, the picture's
        const float between = full[d] - 2.0f * corner, share = std::min(between / px, tex[d] - 2.0f * taken);
        const float places[] = {0.0f, corner, full[d] - corner, full[d]};
        for (int i = 0; i < 4; ++i) cut[d][i] = pos[d] + places[i];
        uv[d][0] = 0.0f, uv[d][1] = taken / tex[d], uv[d][2] = 1.0f - taken / tex[d], uv[d][3] = 1.0f;
        if (between <= 0.0f) continue;
        for (int i = 0; i < 2; ++i) inner[d][i] = (0.5f * tex[d] + (i ? 0.5f : -0.5f) * share) / tex[d];
    }
    const vec4 c = fade(tint, alpha);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) {
            const vec2 a(cut[0][x], cut[1][y]), b(cut[0][x + 1], cut[1][y + 1]);
            if (b.x - a.x < 0.5f || b.y - a.y < 0.5f) continue;
            const auto from = [&](int d, int i) { return i == 1 ? inner[d][0] : uv[d][i]; };
            const auto to = [&](int d, int i) { return i == 1 ? inner[d][1] : uv[d][i + 1]; };
            l->image(t.get(), a, b - a, c, {from(0, x), from(1, y)}, {to(0, x), to(1, y)});
        }
}

void HudInk::plate(vec2 at, vec2 extent, float strength) {
    glow(at + vec2(0.0f, 2.0f), extent, vec4(0.0f, 0.0f, 0.0f, 0.34f * strength), 8.0f, 12.0f);
    sliced("hud/plate.png", 30.0f, 0.5f, at, extent, vec4(1.0f, 1.0f, 1.0f, strength), fade(kGraphite, 0.92f * strength));
}
void HudInk::ceramic(vec2 at, vec2 extent, vec4 tint) { sliced("hud/ceramic.png", 30.0f, 0.5f, at, extent, tint, vec4(vec3(kCeramic) * vec3(tint), tint.a)); }
void HudInk::shell(vec2 at, vec2 extent, Side edge, vec4 tint) {
    const float x = edge == Right ? at.x + extent.x - kShell : at.x;
    glow({x, at.y + 2.0f}, {kShell, extent.y - 2.0f}, vec4(0.0f, 0.0f, 0.0f, 0.55f * tint.a), 3.0f, 5.0f); // it stands over the tray
    sliced(edge == Right ? "hud/shell_r.png" : "hud/shell_l.png", 30.0f, 0.5f, {x, at.y}, {kShell, extent.y}, tint, vec4(vec3(kCeramic) * vec3(tint), tint.a));
    if (extent.y < 56.0f) return;
    stretched(art("hud/shell_slot.png"), {x + 0.5f * kShell - 4.5f, at.y + extent.y - 41.0f}, {9.0f, 29.0f}, tint);
    stretched(art("hud/shell_screw.png"), {x + 0.5f * kShell - 5.0f, at.y + 11.0f}, vec2(10.0f), tint);
}
void HudInk::block(vec2 at, vec2 extent, Side edge, vec4 tint) {
    const float in = kShell - 5.0f; // the tray goes under the shell
    plate({at.x + (edge == Right ? 0.0f : in), at.y}, {extent.x - in, extent.y});
    shell(at, extent, edge, tint);
}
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
