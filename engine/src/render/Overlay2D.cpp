#include "render/Overlay2D.h"
#include "render/Color.h"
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

} // namespace sd
