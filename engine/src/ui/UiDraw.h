#pragma once
// Batched 2D drawing for the game UI: rounded rectangles with borders and soft shadows
// (signed-distance shading), textured quads, 9-slice images and SDF text, with clip
// rectangles. Coordinates are window pixels (origin top-left, +Y down); colours are sRGB.
//
// UiContext fills the Renderer's list (Renderer::uiDrawList()) every frame; you can
// also draw on it directly for custom HUD elements:
//   auto& ui = renderer.uiDrawList();
//   ui.rect({20, 20}, {200, 40}, {0.1f, 0.1f, 0.12f, 0.9f}, 8.0f, 2.0f, {1, 1, 1, 0.3f});
//   ui.text(layoutText("Hello", fmt), {32, 28});
// It is drawn in the overlay pass after post-processing, above Overlay2D shapes and
// below Overlay2D fades (so screen fades cover the UI too).
#include "core/Types.h"
#include "math/Math.h"
#include "ui/Text.h"
#include <vector>

namespace sd {

class Texture;
class Font;

/// Vertex of the UI pipeline (shaders/ui.*.hlsl).
struct UiVertex {
    vec2 position;  // pixels
    vec2 uv;
    vec4 color;     // linear (converted from sRGB when recorded)
    vec2 local;     // position relative to the shape's centre, pixels
    vec2 halfSize;  // half the shape's size, pixels
    vec4 params;    // x = corner radius, y = border width, z = softness, w = mode (see UiDrawList); Arc has its own: ui.frag.hlsl
    vec4 borderColor;
};
static_assert(sizeof(UiVertex) == 80);

/// A run of vertices drawn with one texture and clip rectangle.
struct UiDrawCmd {
    const Texture* texture = nullptr; // nullptr = white
    const Font* font = nullptr;       // text: the font's atlas (uploaded by the renderer)
    vec4 clip{0.0f};                  // x, y, w, h in pixels; w < 0 = no clip
    u32 firstVertex = 0;
    u32 vertexCount = 0;
};

/// 2D rectangle helper (pixels or UI units).
struct UiRect {
    vec2 pos{0.0f};
    vec2 size{0.0f};
    vec2 max() const { return pos + size; }
    vec2 center() const { return pos + size * 0.5f; }
    bool contains(vec2 p) const { return p.x >= pos.x && p.y >= pos.y && p.x < pos.x + size.x && p.y < pos.y + size.y; }
    bool empty() const { return size.x <= 0.0f || size.y <= 0.0f; }
    /// Overlap of two rectangles (size 0 when they don't overlap).
    UiRect intersect(const UiRect& o) const;
    UiRect scaled(float s) const { return {pos * s, size * s}; }
};

class UiDrawList {
public:
    enum Mode : int { Shape = 0, Shadow = 1, Text = 2, Arc = 3, Levels = 8 };

    /// Filled rectangle, optionally with rounded corners and an inner border.
    void rect(vec2 pos, vec2 size, vec4 color, float radius = 0.0f, float border = 0.0f, vec4 borderColor = vec4(0.0f));
    /// Soft drop shadow: a rounded rectangle blurred by `blur` pixels.
    void shadow(vec2 pos, vec2 size, vec4 color, float radius, float blur);
    /// Textured quad tinted by `tint`, optionally with rounded corners.
    void image(const Texture* texture, vec2 pos, vec2 size, vec4 tint = vec4(1.0f), vec2 uv0 = vec2(0.0f),
               vec2 uv1 = vec2(1.0f), float radius = 0.0f);
    /// The same, turned about its middle: radians, clockwise on the screen.
    void imageTurned(const Texture* texture, vec2 centre, vec2 size, float angle, vec4 tint = vec4(1.0f),
                     vec2 uv0 = vec2(0.0f), vec2 uv1 = vec2(1.0f));
    /// Water on a picture of heights: 0 to 1 in 16 bits, red the upper and green the lower half (load it with srgb = false).
    /// Blue: how dark the print under it is there, which keeps it readable through the water; 0 when that doesn't matter. What lies under
    /// `level` gets the `fill`, a line of `edge` along the shore and finer ones beside it; what lies under `next` as well
    /// is hatched, when that is higher. `unit`: pixels for one unit of the lines. A map's tide, a flood, a contour.
    struct Level {
        float level = 0.0f, next = 0.0f;
        vec4 fill{1.0f}, edge{1.0f};
        float unit = 1.0f;
    };
    void levels(const Texture* heights, vec2 pos, vec2 size, const Level& look, vec2 uv0 = vec2(0.0f), vec2 uv1 = vec2(1.0f));
    /// 9-slice image: `slice` is the border in texture pixels (left, top, right, bottom)
    /// that keeps its size (times `scale`) while the middle stretches.
    void nineSlice(const Texture* texture, vec2 pos, vec2 size, vec4 slice, vec4 tint = vec4(1.0f), float scale = 1.0f);
    /// Laid-out text with its top-left at pos. Draws glyphs whose plainOffset < visibleBytes
    /// (typewriter reveal). opacity multiplies every glyph's alpha; scale scales the layout.
    void text(const TextLayout& layout, vec2 pos, float opacity = 1.0f, size_t visibleBytes = static_cast<size_t>(-1),
              float scale = 1.0f);
    /// Solid line segment with smooth edges, optionally with rounded ends.
    void line(vec2 a, vec2 b, vec4 color, float thickness = 1.0f, float radius = 0.0f);
    /// Piece of a ring around `centre`: `radius` is the middle of its width. Angles are radians
    /// clockwise from straight up; from + 2 pi is the whole ring. The ends point at the centre.
    void arc(vec2 centre, float radius, float thickness, float from, float to, vec4 color, float border = 0.0f,
             vec4 borderColor = vec4(0.0f));

    /// Clipping: everything drawn until popClip is cut to the rectangle (intersected
    /// with the enclosing clip).
    void pushClip(vec2 pos, vec2 size);
    void popClip();
    /// Current clip rectangle (w < 0 = none).
    vec4 currentClip() const { return m_clips.empty() ? vec4(0, 0, -1, -1) : m_clips.back(); }

    void clear();
    bool empty() const { return m_vertices.empty(); }
    const std::vector<UiVertex>& vertices() const { return m_vertices; }
    const std::vector<UiDrawCmd>& commands() const { return m_commands; }

    /// Reposition a group recorded since vertices().size() was saved. Clip rectangles stay in screen space.
    template<class Project>
    void projectSince(size_t first, Project project) {
        for (size_t i = first; i < m_vertices.size(); ++i) m_vertices[i].position = project(m_vertices[i].position);
    }

    // Colours are given in sRGB; the renderer sets this so they are converted to linear.
    void setLinearOutput(bool linear) { m_linear = linear; }

private:
    vec4 convert(vec4 c) const;
    void command(const Texture* texture, const Font* font);
    void turned(vec2 centre, vec2 half, vec2 pad, vec2 right, vec2 uv0, vec2 uv1, vec4 color, vec2 localAt, vec2 halfSize,
                vec4 params, vec4 borderColor);
    void quad(vec2 p0, vec2 p1, vec2 uv0, vec2 uv1, vec4 color, vec4 params, vec4 borderColor, vec2 pad);
    std::vector<UiVertex> m_vertices;
    std::vector<UiDrawCmd> m_commands;
    std::vector<vec4> m_clips;
    bool m_linear = true;
};

} // namespace sd
