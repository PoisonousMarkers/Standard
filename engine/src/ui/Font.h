#pragma once
// TrueType fonts for the game UI (stb_truetype). Glyphs are rasterised on first use
// into a signed-distance-field atlas, so one atlas draws crisp text at any size:
//
//   FontRef inter = Font::load("fonts/Inter-Regular.ttf");   // assets-relative
//   float w = inter->advance('A', 32.0f) + inter->kerning('A', 'V', 32.0f);
//
// Sizes are CSS-like font sizes in pixels (the em square), so 32 px text has a line
// height of about 1.2 * 32 with most fonts. The atlas is CPU-side (8-bit distance,
// 128 = the glyph edge); the renderer uploads it whenever atlasVersion() changes.
#include "core/Types.h"
#include "math/Math.h"
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sd {

class Texture;

class Font {
public:
    /// One rasterised glyph. Metrics are in ems (multiply by the font size in pixels);
    /// the atlas rectangle is in atlas pixels.
    struct Glyph {
        int index = 0;        // glyph index in the font (0 = missing glyph)
        float advance = 0.0f; // pen advance
        vec2 offset{0.0f};    // top-left of the quad relative to the pen on the baseline (+Y down)
        vec2 size{0.0f};      // quad size (0 for blank glyphs such as space)
        vec2 atlasPos{0.0f};  // atlas rectangle, pixels
        vec2 atlasSize{0.0f};
    };

    // Glyphs are rasterised at this em size with this many pixels of distance falloff.
    static constexpr float kSdfEm = 40.0f;
    static constexpr int kSdfPadding = 5;

    /// Loads a .ttf / .otf from the assets folder, or by full path. nullptr on failure.
    static Ref<Font> load(const std::string& assetPath);
    static Ref<Font> fromFile(const std::string& fullPath);
    static Ref<Font> fromMemory(std::vector<u8> bytes, std::string name = "memory");

    explicit Font(std::vector<u8> bytes, std::string name); // use load / fromMemory
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    bool valid() const { return m_valid; }
    const std::string& name() const { return m_name; }
    u64 id() const { return m_id; } // never reused, unlike the address

    // --- Metrics at a font size in pixels ---
    float ascent(float size) const { return m_ascent * size; }   // above the baseline, > 0
    float descent(float size) const { return m_descent * size; } // below the baseline, > 0
    float lineHeight(float size) const { return (m_ascent + m_descent + m_lineGap) * size; }
    float advance(u32 codepoint, float size);
    float kerning(u32 left, u32 right, float size);
    bool hasGlyph(u32 codepoint) const;

    /// The glyph for a codepoint, rasterised into the atlas on first use.
    const Glyph& glyph(u32 codepoint);

    // --- Atlas (one byte per pixel) ---
    u32 atlasWidth() const { return m_atlasW; }
    u32 atlasHeight() const { return m_atlasH; }
    const std::vector<u8>& atlasPixels() const { return m_atlas; }
    /// Bumped whenever glyphs are added (or the atlas grows).
    u32 atlasVersion() const { return m_atlasVersion; }
    size_t glyphCount() const { return m_glyphs.size(); }

    // GPU copy of the atlas, kept by the renderer (Renderer::uploadFont).
    Ref<Texture> gpuTexture;
    u32 gpuVersion = 0;

private:
    bool place(int w, int h, int& x, int& y);
    void* m_info = nullptr; // stbtt_fontinfo
    std::vector<u8> m_bytes;
    std::string m_name;
    bool m_valid = false;
    float m_unitsToEm = 0.0f;
    float m_ascent = 0.0f, m_descent = 0.0f, m_lineGap = 0.0f; // in ems
    u64 m_id = 0;
    std::unordered_map<u32, Glyph> m_glyphs;
    std::unordered_map<u64, float> m_kerning; // by codepoint pair, in ems: the font's tables are slow to search
    std::vector<u8> m_atlas;
    u32 m_atlasW = 1024, m_atlasH = 512;
    u32 m_atlasVersion = 1;
    int m_shelfX = 1, m_shelfY = 1, m_shelfH = 0;
};

using FontRef = Ref<Font>;

/// UTF-8 helpers. decodeUtf8 reads one codepoint at `i` and advances it (invalid
/// bytes decode as U+FFFD, one byte at a time).
u32 decodeUtf8(std::string_view s, size_t& i);
void appendUtf8(std::string& out, u32 codepoint);
/// Number of codepoints in s.
size_t utf8Length(std::string_view s);
/// Byte offset of the start of the last codepoint before `end` (0 if none).
size_t utf8Prev(std::string_view s, size_t end);

} // namespace sd
