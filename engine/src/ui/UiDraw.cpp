#include "ui/UiDraw.h"
#include "render/Color.h"
#include "render/Texture.h"
#include <algorithm>
#include <cmath>

namespace sd {

UiRect UiRect::intersect(const UiRect& o) const {
    const vec2 a = glm::max(pos, o.pos);
    const vec2 b = glm::min(max(), o.max());
    return {a, glm::max(b - a, vec2(0.0f))};
}

vec4 UiDrawList::convert(vec4 c) const { return m_linear ? color::toLinear(c) : c; }

void UiDrawList::clear() {
    m_vertices.clear();
    m_commands.clear();
    m_clips.clear();
}

void UiDrawList::command(const Texture* texture, const Font* font) {
    const vec4 clip = currentClip();
    if (!m_commands.empty()) {
        UiDrawCmd& last = m_commands.back();
        if (last.texture == texture && last.font == font && last.clip == clip) return;
        if (last.vertexCount == 0) { // unused: retarget it
            last.texture = texture;
            last.font = font;
            last.clip = clip;
            return;
        }
    }
    UiDrawCmd cmd;
    cmd.texture = texture;
    cmd.font = font;
    cmd.clip = clip;
    cmd.firstVertex = static_cast<u32>(m_vertices.size());
    m_commands.push_back(cmd);
}

void UiDrawList::quad(vec2 p0, vec2 p1, vec2 uv0, vec2 uv1, vec4 color, vec4 params, vec4 borderColor, vec2 pad) {
    const vec2 half = (p1 - p0) * 0.5f;
    const vec2 c = (p0 + p1) * 0.5f;
    const vec2 q0 = p0 - pad, q1 = p1 + pad;
    // Extend the UVs with the padding so textures don't stretch.
    const vec2 duv = (p1 - p0).x != 0.0f && (p1 - p0).y != 0.0f ? (uv1 - uv0) / (p1 - p0) : vec2(0.0f);
    const vec2 t0 = uv0 - duv * pad, t1 = uv1 + duv * pad;
    auto v = [&](vec2 p, vec2 uv) { return UiVertex{p, uv, color, p - c, half, params, borderColor}; };
    const UiVertex a = v(q0, t0), b = v({q1.x, q0.y}, {t1.x, t0.y}), d = v(q1, t1), e = v({q0.x, q1.y}, {t0.x, t1.y});
    m_vertices.insert(m_vertices.end(), {a, b, d, a, d, e});
    m_commands.back().vertexCount += 6;
}

void UiDrawList::rect(vec2 pos, vec2 size, vec4 color, float radius, float border, vec4 borderColor) {
    if (size.x <= 0.0f || size.y <= 0.0f || (color.a <= 0.0f && (border <= 0.0f || borderColor.a <= 0.0f))) return;
    command(nullptr, nullptr);
    radius = std::clamp(radius, 0.0f, std::min(size.x, size.y) * 0.5f);
    if (border <= 0.0f) borderColor = color;
    quad(pos, pos + size, vec2(0.5f), vec2(0.5f), convert(color), vec4(radius, std::max(border, 0.0f), 1.0f, Shape),
         convert(borderColor), vec2(1.0f));
}

void UiDrawList::shadow(vec2 pos, vec2 size, vec4 color, float radius, float blur) {
    if (size.x <= 0.0f || size.y <= 0.0f || color.a <= 0.0f) return;
    command(nullptr, nullptr);
    blur = std::max(blur, 0.5f);
    radius = std::clamp(radius, 0.0f, std::min(size.x, size.y) * 0.5f);
    const vec4 c = convert(color);
    quad(pos, pos + size, vec2(0.5f), vec2(0.5f), c, vec4(radius, 0.0f, blur, Shadow), c, vec2(blur * 1.5f));
}

void UiDrawList::image(const Texture* texture, vec2 pos, vec2 size, vec4 tint, vec2 uv0, vec2 uv1, float radius) {
    if (size.x <= 0.0f || size.y <= 0.0f || tint.a <= 0.0f) return;
    command(texture, nullptr);
    radius = std::clamp(radius, 0.0f, std::min(size.x, size.y) * 0.5f);
    const vec4 c = convert(tint);
    quad(pos, pos + size, uv0, uv1, c, vec4(radius, 0.0f, 1.0f, Shape), c, vec2(radius > 0.0f ? 1.0f : 0.0f));
}

void UiDrawList::imageTurned(const Texture* texture, vec2 centre, vec2 size, float angle, vec4 tint, vec2 uv0, vec2 uv1) {
    if (size.x <= 0.0f || size.y <= 0.0f || tint.a <= 0.0f) return;
    command(texture, nullptr);
    const vec4 c = convert(tint);
    const size_t first = m_vertices.size();
    quad(centre - size * 0.5f, centre + size * 0.5f, uv0, uv1, c, vec4(0.0f, 0.0f, 1.0f, Shape), c, vec2(1.0f));
    const float co = std::cos(angle), si = std::sin(angle); // the shape's own place stays as it was: the shader sees it upright
    for (size_t i = first; i < m_vertices.size(); ++i) {
        const vec2 d = m_vertices[i].position - centre;
        m_vertices[i].position = centre + vec2(d.x * co - d.y * si, d.x * si + d.y * co);
    }
}

void UiDrawList::levels(const Texture* heights, vec2 pos, vec2 size, const Level& look, vec2 uv0, vec2 uv1) {
    if (!heights || size.x <= 0.0f || size.y <= 0.0f) return;
    command(heights, nullptr);
    quad(pos, pos + size, uv0, uv1, convert(look.fill), vec4(look.level, look.next, look.unit, Levels), convert(look.edge), vec2(0.0f));
}

void UiDrawList::nineSlice(const Texture* texture, vec2 pos, vec2 size, vec4 slice, vec4 tint, float scale) {
    if (!texture || texture->width() == 0 || texture->height() == 0) {
        image(texture, pos, size, tint);
        return;
    }
    const vec2 tex(static_cast<float>(texture->width()), static_cast<float>(texture->height()));
    // Border sizes on screen, shrunk if the box is smaller than the borders.
    vec4 b = slice * scale;
    const float fx = (b.x + b.z) > size.x && b.x + b.z > 0.0f ? size.x / (b.x + b.z) : 1.0f;
    const float fy = (b.y + b.w) > size.y && b.y + b.w > 0.0f ? size.y / (b.y + b.w) : 1.0f;
    b.x *= fx, b.z *= fx, b.y *= fy, b.w *= fy;
    // The inner cuts lie on whole pixels: every quad fades its own edge, so two that met
    // inside a pixel would both be partly clear there and leave a visible seam.
    const float xs[4] = {pos.x, std::round(pos.x + b.x), std::round(pos.x + size.x - b.z), pos.x + size.x};
    const float ys[4] = {pos.y, std::round(pos.y + b.y), std::round(pos.y + size.y - b.w), pos.y + size.y};
    const float us[4] = {0.0f, slice.x / tex.x, 1.0f - slice.z / tex.x, 1.0f};
    const float vs[4] = {0.0f, slice.y / tex.y, 1.0f - slice.w / tex.y, 1.0f};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j])
                image(texture, {xs[i], ys[j]}, {xs[i + 1] - xs[i], ys[j + 1] - ys[j]}, tint, {us[i], vs[j]},
                      {us[i + 1], vs[j + 1]});
}

void UiDrawList::text(const TextLayout& layout, vec2 pos, float opacity, size_t visibleBytes, float scale) {
    if (opacity <= 0.0f) return;
    for (const TextLayout::Glyph& g : layout.glyphs) {
        if (g.plainOffset >= visibleBytes || !g.font) continue;
        command(nullptr, g.font);
        const vec2 atlas(static_cast<float>(g.font->atlasWidth()), static_cast<float>(g.font->atlasHeight()));
        vec4 c = g.color;
        c.a *= opacity;
        const vec2 p0 = pos + g.pos * scale;
        const vec4 lc = convert(c);
        quad(p0, p0 + g.size * scale, g.atlasPos / atlas, (g.atlasPos + g.atlasSize) / atlas, lc,
             vec4(0.0f, 0.0f, 1.0f, Text), lc, vec2(0.0f));
    }
}

void UiDrawList::line(vec2 a, vec2 b, vec4 color, float thickness, float radius) {
    const vec2 d = b - a;
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1e-4f || color.a <= 0.0f) return;
    if (std::fabs(d.x) < 1e-4f || std::fabs(d.y) < 1e-4f) { // axis-aligned: a thin rect
        const vec2 lo = glm::min(a, b), hi = glm::max(a, b);
        const vec2 t(std::fabs(d.x) < 1e-4f ? thickness : 0.0f, std::fabs(d.y) < 1e-4f ? thickness : 0.0f);
        rect(lo - t * 0.5f, hi - lo + t, color, radius);
        return;
    }
    command(nullptr, nullptr);
    const vec4 c = convert(color);
    const vec2 half(len * 0.5f, thickness * 0.5f);
    turned((a + b) * 0.5f, half, vec2(1.0f), d / len, vec2(0.5f), vec2(0.5f), c, vec2(0.0f), half,
           vec4(std::clamp(radius, 0.0f, std::min(half.x, half.y)), 0.0f, 1.0f, Shape), c);
}

void UiDrawList::turned(vec2 centre, vec2 half, vec2 pad, vec2 right, vec2 uv0, vec2 uv1, vec4 color, vec2 localAt,
                        vec2 halfSize, vec4 params, vec4 borderColor) {
    const vec2 down(-right.y, right.x), e = half + pad;
    auto v = [&](float x, float y) {
        const vec2 l(x * e.x, y * e.y);
        const vec2 t = glm::mix(uv0, uv1, l / glm::max(half, vec2(1e-4f)) * 0.5f + 0.5f);
        return UiVertex{centre + right * l.x + down * l.y, t, color, localAt + l, halfSize, params, borderColor};
    };
    const UiVertex a = v(-1, -1), b = v(1, -1), c = v(1, 1), d = v(-1, 1);
    m_vertices.insert(m_vertices.end(), {a, b, c, a, c, d});
    m_commands.back().vertexCount += 6;
}

void UiDrawList::arc(vec2 centre, float radius, float thickness, float from, float to, vec4 color, float border, vec4 borderColor) {
    if (to < from) std::swap(from, to);
    if (radius <= 0.0f || thickness <= 0.0f || to - from < 1e-5f || (color.a <= 0.0f && (border <= 0.0f || borderColor.a <= 0.0f))) return;
    command(nullptr, nullptr);
    if (border <= 0.0f) borderColor = color;
    constexpr float kPi = 3.14159265f;
    const float half = std::min((to - from) * 0.5f, kPi), mid = (from + to) * 0.5f;
    // Turned so that the middle of the arc is straight up; the box only covers what the arc does.
    const float outer = radius + thickness * 0.5f, inner = std::max(radius - thickness * 0.5f, 0.0f);
    const float wide = half >= kPi * 0.5f ? outer : outer * std::sin(half);
    const float top = -outer, bottom = half >= kPi * 0.5f ? -outer * std::cos(half) : -inner * std::cos(half);
    const vec2 right(std::cos(mid), std::sin(mid)), down(-right.y, right.x);
    const vec2 at(0.0f, (top + bottom) * 0.5f);
    turned(centre + down * at.y, vec2(wide, (bottom - top) * 0.5f), vec2(1.5f), right, vec2(0.5f), vec2(0.5f), convert(color), at,
           vec2(radius, thickness * 0.5f), vec4(half, std::max(border, 0.0f), 0.0f, Arc), convert(borderColor));
}

void UiDrawList::pushClip(vec2 pos, vec2 size) {
    UiRect r{pos, glm::max(size, vec2(0.0f))};
    if (!m_clips.empty()) {
        const vec4 c = m_clips.back();
        r = r.intersect({{c.x, c.y}, {c.z, c.w}});
    }
    m_clips.push_back(vec4(r.pos, r.size));
}

void UiDrawList::popClip() {
    if (!m_clips.empty()) m_clips.pop_back();
}

} // namespace sd
