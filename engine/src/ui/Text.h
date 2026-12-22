#pragma once
// Text layout for the game UI: UTF-8, kerning, word wrap, alignment and rich-text tags.
//
//   TextFormat fmt{.font = regular, .bold = semibold, .size = 28};
//   TextLayout layout = layoutText("Press <color=#ffcc00><b>A</b></color> to jump", fmt, 400);
//   drawList.text(layout, pos);
//
// Tags (when TextFormat::rich is set; unknown or malformed tags are drawn as text):
//   <color=#rgb> <color=#rrggbb> <color=#rrggbbaa> ... </color>
//   <b> ... </b>                 the bold font (falls back to the regular one)
//   <size=32> ... </size>        absolute size in pixels; <size=150%> relative
//   <br>                         line break
// Write "<<" for a literal '<'.
#include "core/Types.h"
#include "math/Math.h"
#include "render/Overlay2D.h" // TextAlign
#include "ui/Font.h"
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct TextFormat {
    FontRef font;
    FontRef bold;            // used by <b>; nullptr = font
    float size = 24.0f;      // pixels (em size)
    vec4 color{1.0f};        // sRGB
    TextAlign align = TextAlign::Left;
    float lineSpacing = 1.0f; // multiplier on the font's line height
    bool rich = true;        // parse tags
};

/// A run of text with one style, as parsed from rich text.
struct TextSpan {
    std::string text; // tags removed
    vec4 color{1.0f};
    bool bold = false;
    float size = 0.0f; // pixels
};

/// Splits rich text into styled spans (adjacent spans with equal style are merged).
std::vector<TextSpan> parseRichText(std::string_view text, const TextFormat& format);
/// The text with tags removed (what the player reads). Typewriter reveal counts bytes of this.
std::string stripRichText(std::string_view text, bool rich = true);

struct TextLayout {
    struct Glyph {
        const Font* font = nullptr;
        vec2 pos{0.0f};  // top-left of the quad relative to the layout origin
        vec2 size{0.0f};
        vec2 atlasPos{0.0f}, atlasSize{0.0f};
        vec4 color{1.0f};
        size_t plainOffset = 0; // byte offset of its character in stripRichText(text)
    };
    struct Line {
        float y = 0.0f;       // top
        float height = 0.0f;
        float baseline = 0.0f; // from the top of the line
        float width = 0.0f;
    };
    std::vector<Glyph> glyphs; // only visible glyphs (no spaces)
    std::vector<Line> lines;
    vec2 size{0.0f};
    size_t plainLength = 0; // bytes of the stripped text
};

/// Lays out text. maxWidth > 0 word-wraps at spaces (words wider than a line are split
/// by characters); '\n' always breaks. size is the widest line by the total line height,
/// and lines are aligned within that width (place the block in a wider box yourself).
/// An empty text has size (0, one line height).
///
/// Widgets ask for the same text several times a frame, every frame, so recent layouts are
/// kept (per thread). measureText only looks one up; prefer it when the size is all you need.
TextLayout layoutText(std::string_view text, const TextFormat& format, float maxWidth = 0.0f);
vec2 measureText(std::string_view text, const TextFormat& format, float maxWidth = 0.0f);

/// Parses "#rgb", "#rrggbb" or "#rrggbbaa" (the '#' is optional). False if malformed.
bool parseHexColor(std::string_view hex, vec4& out);

} // namespace sd
