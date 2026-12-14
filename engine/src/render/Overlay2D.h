#pragma once
// Immediate-mode 2D overlay drawn on top of the 3D scene in pixel coordinates
// (origin top-left, +Y down). Use it for HUD, menus and debug text.
// Shapes are drawn in submission order with alpha blending.
#include "core/Types.h"
#include "math/Math.h"
#include <string_view>
#include <vector>

namespace sd {

struct OverlayVertex {
    vec2 position;
    vec4 color;
};
static_assert(sizeof(OverlayVertex) == 24);

class Overlay2D {
public:
    void rect(vec2 pos, vec2 size, vec4 color);
    void rectOutline(vec2 pos, vec2 size, vec4 color, float thickness = 1.0f);
    void line(vec2 a, vec2 b, vec4 color, float thickness = 1.0f);
    // Built-in debug font (stb_easy_font). Supports '\n'. scale 2 is about 14 px tall.
    void text(vec2 pos, std::string_view str, vec4 color = vec4(1.0f), float scale = 2.0f);
    vec2 measureText(std::string_view str, float scale = 2.0f) const;

    void clear() { m_vertices.clear(); }
    const std::vector<OverlayVertex>& vertices() const { return m_vertices; }

    // Colors are given in sRGB; the renderer sets this so they are converted to linear.
    void setLinearOutput(bool linear) { m_linear = linear; }

private:
    vec4 convert(vec4 c) const;
    void quad(vec2 a, vec2 b, vec2 c, vec2 d, vec4 color);
    std::vector<OverlayVertex> m_vertices;
    bool m_linear = true;
};

} // namespace sd
