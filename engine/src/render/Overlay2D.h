#pragma once
// Immediate-mode 2D overlay drawn on top of the 3D scene in pixel coordinates
// (origin top-left, +Y down). Use it for HUD, menus and debug text.
// Shapes are drawn in submission order with alpha blending.
#include "core/Types.h"
#include "math/Math.h"
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct OverlayVertex {
    vec2 position;
    vec4 color;
};
static_assert(sizeof(OverlayVertex) == 24);

/// Horizontal alignment of each line in a text block.
enum class TextAlign { Left, Center, Right };

/// Appearance of laid-out text (textBlock, textCentered, measureWrapped).
struct TextStyle {
    vec4 color{1.0f};
    float scale = 2.0f;             // font pixel size; 2 is about 14 px per line
    TextAlign align = TextAlign::Left;
    float lineSpacing = 1.0f;       // multiplier on the line pitch (12 font pixels)
    vec4 shadowColor{0, 0, 0, 0};   // alpha 0 = no shadow
    vec2 shadowOffset{1, 1};        // in font pixels, multiplied by scale
};

class Overlay2D {
public:
    void rect(vec2 pos, vec2 size, vec4 color);
    void rectOutline(vec2 pos, vec2 size, vec4 color, float thickness = 1.0f);
    void line(vec2 a, vec2 b, vec4 color, float thickness = 1.0f);
    // Built-in debug font (stb_easy_font). Supports '\n'. scale 2 is about 14 px tall.
    void text(vec2 pos, std::string_view str, vec4 color = vec4(1.0f), float scale = 2.0f);
    vec2 measureText(std::string_view str, float scale = 2.0f) const;

    // --- Text layout ---
    // The font is ASCII-only: bytes outside 32..126 (other than '\n') are drawn and measured as '?'.
    // Only ' ' is a break opportunity. Lines are split at every '\n', so blank lines (and a
    // trailing '\n') produce empty lines.

    /// Word-wraps text to maxWidth pixels at the given scale. Breaks at spaces (dropped at the
    /// break, so no line has trailing spaces), splits words wider than maxWidth by characters.
    /// maxWidth <= 0 disables wrapping (lines only break at '\n').
    std::vector<std::string> wrapText(std::string_view text, float maxWidth, float scale) const;
    /// Size in pixels of the block textBlock would draw: widest line by line count * pitch
    /// (last line counts its full 12 font pixels; empty text is 0x0).
    vec2 measureWrapped(std::string_view text, float maxWidth, const TextStyle& style) const;
    /// Draws wrapped multi-line text and returns the block size. pos.y is the top; pos.x is the
    /// left edge (Left), the centre each line is centred on (Center) or the right edge (Right).
    /// visibleChars draws only the first N bytes of text (typewriter reveal); layout always uses
    /// the full text so words don't jump between lines as they appear.
    vec2 textBlock(vec2 pos, std::string_view text, float maxWidth, const TextStyle& style,
                   size_t visibleChars = std::string_view::npos);
    /// Draws unwrapped text centred horizontally and vertically on a point (lines centred).
    void textCentered(vec2 center, std::string_view text, const TextStyle& style);

    /// Fills the whole screen with color, drawn after all other overlay content of this frame
    /// regardless of call order. Several fades stack in call order.
    void fullscreenFade(vec4 color);
    /// Appends the recorded fades as screen quads. The renderer calls this just before upload.
    void finalize(vec2 screenSize);

    void clear() {
        m_vertices.clear();
        m_fades.clear();
        m_fadeStart = 0;
    }
    /// First vertex of the fades appended by finalize (the game UI is drawn before them).
    size_t fadeStart() const { return m_fadeStart; }
    const std::vector<OverlayVertex>& vertices() const { return m_vertices; }

    // Colors are given in sRGB; the renderer sets this so they are converted to linear.
    void setLinearOutput(bool linear) { m_linear = linear; }

private:
    vec4 convert(vec4 c) const;
    void quad(vec2 a, vec2 b, vec2 c, vec2 d, vec4 color);
    struct LineSpan {
        size_t start = 0;  // byte offset into the original text
        size_t length = 0;
        int width = 0;     // in font pixels
    };
    std::vector<LineSpan> layoutLines(std::string_view text, float maxWidth, float scale) const;
    std::vector<OverlayVertex> m_vertices;
    std::vector<vec4> m_fades; // sRGB, converted in finalize
    bool m_linear = true;
    size_t m_fadeStart = 0;
};

} // namespace sd
