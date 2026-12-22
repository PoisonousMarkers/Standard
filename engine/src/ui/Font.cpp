#include "ui/Font.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include <algorithm>
#include <atomic>
#include <cstring>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244 4245 4456 4457 4701 4100 4505)
#endif
#define STBTT_STATIC // private copy: Dear ImGui (editor) links its own
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace sd {

namespace {
stbtt_fontinfo& info(void* p) { return *static_cast<stbtt_fontinfo*>(p); }
} // namespace

// --- UTF-8 ---------------------------------------------------------------------

u32 decodeUtf8(std::string_view s, size_t& i) {
    const auto b0 = static_cast<unsigned char>(s[i]);
    auto cont = [&](size_t k) -> int {
        if (i + k >= s.size()) return -1;
        const auto b = static_cast<unsigned char>(s[i + k]);
        return (b & 0xC0) == 0x80 ? (b & 0x3F) : -1;
    };
    if (b0 < 0x80) {
        ++i;
        return b0;
    }
    int need = 0;
    u32 cp = 0;
    if ((b0 & 0xE0) == 0xC0) need = 1, cp = b0 & 0x1F;
    else if ((b0 & 0xF0) == 0xE0) need = 2, cp = b0 & 0x0F;
    else if ((b0 & 0xF8) == 0xF0) need = 3, cp = b0 & 0x07;
    else {
        ++i;
        return 0xFFFD;
    }
    for (int k = 1; k <= need; ++k) {
        const int c = cont(static_cast<size_t>(k));
        if (c < 0) {
            ++i;
            return 0xFFFD;
        }
        cp = (cp << 6) | static_cast<u32>(c);
    }
    i += static_cast<size_t>(need) + 1;
    return cp;
}

void appendUtf8(std::string& out, u32 cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

size_t utf8Length(std::string_view s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size();) {
        decodeUtf8(s, i);
        ++n;
    }
    return n;
}

size_t utf8Prev(std::string_view s, size_t end) {
    if (end == 0) return 0;
    size_t i = std::min(end, s.size()) - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    return i;
}

// --- Font ----------------------------------------------------------------------

Ref<Font> Font::load(const std::string& assetPath) {
    auto bytes = assets::readBytes(assetPath);
    if (!bytes) {
        SD_WARN("Font: cannot read '{}'", assetPath);
        return nullptr;
    }
    return fromMemory(std::move(*bytes), assetPath);
}

Ref<Font> Font::fromFile(const std::string& fullPath) {
    auto bytes = assets::readFileBytes(fullPath);
    if (!bytes) {
        SD_WARN("Font: cannot read '{}'", fullPath);
        return nullptr;
    }
    return fromMemory(std::move(*bytes), fullPath);
}

Ref<Font> Font::fromMemory(std::vector<u8> bytes, std::string name) {
    auto font = std::make_shared<Font>(std::move(bytes), std::move(name));
    if (!font->valid()) {
        SD_WARN("Font: '{}' is not a TrueType / OpenType font", font->name());
        return nullptr;
    }
    return font;
}

Font::Font(std::vector<u8> bytes, std::string name) : m_bytes(std::move(bytes)), m_name(std::move(name)) {
    static std::atomic<u64> nextId{1};
    m_id = nextId++;
    m_info = new stbtt_fontinfo{};
    if (m_bytes.empty()) return;
    const int offset = stbtt_GetFontOffsetForIndex(m_bytes.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&info(m_info), m_bytes.data(), offset)) return;
    m_valid = true;
    m_unitsToEm = stbtt_ScaleForMappingEmToPixels(&info(m_info), 1.0f);
    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&info(m_info), &asc, &desc, &gap);
    m_ascent = static_cast<float>(asc) * m_unitsToEm;
    m_descent = -static_cast<float>(desc) * m_unitsToEm;
    m_lineGap = static_cast<float>(gap) * m_unitsToEm;
    m_atlas.assign(static_cast<size_t>(m_atlasW) * m_atlasH, 0);
}

Font::~Font() { delete static_cast<stbtt_fontinfo*>(m_info); }

bool Font::hasGlyph(u32 codepoint) const {
    return m_valid && stbtt_FindGlyphIndex(&info(m_info), static_cast<int>(codepoint)) != 0;
}

float Font::advance(u32 codepoint, float size) { return glyph(codepoint).advance * size; }

float Font::kerning(u32 left, u32 right, float size) {
    if (!m_valid) return 0.0f;
    const auto [it, added] = m_kerning.try_emplace((static_cast<u64>(left) << 32) | right, 0.0f);
    if (added) {
        const int a = glyph(left).index, b = glyph(right).index;
        it->second = static_cast<float>(stbtt_GetGlyphKernAdvance(&info(m_info), a, b)) * m_unitsToEm;
    }
    return it->second * size;
}

bool Font::place(int w, int h, int& x, int& y) {
    const int W = static_cast<int>(m_atlasW);
    if (m_shelfX + w + 1 > W) { // next shelf
        m_shelfX = 1;
        m_shelfY += m_shelfH + 1;
        m_shelfH = 0;
    }
    while (m_shelfY + h + 1 > static_cast<int>(m_atlasH)) {
        if (m_atlasH >= 4096) return false;
        m_atlasH *= 2; // rows below keep their pixel positions, so placed glyphs stay valid
        m_atlas.resize(static_cast<size_t>(m_atlasW) * m_atlasH, 0);
    }
    if (w + 2 > W) return false;
    x = m_shelfX;
    y = m_shelfY;
    m_shelfX += w + 1;
    m_shelfH = std::max(m_shelfH, h);
    return true;
}

const Font::Glyph& Font::glyph(u32 codepoint) {
    auto it = m_glyphs.find(codepoint);
    if (it != m_glyphs.end()) return it->second;
    Glyph g;
    if (m_valid) {
        stbtt_fontinfo& fi = info(m_info);
        g.index = stbtt_FindGlyphIndex(&fi, static_cast<int>(codepoint));
        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&fi, g.index, &adv, &lsb);
        g.advance = static_cast<float>(adv) * m_unitsToEm;
        const float scale = m_unitsToEm * kSdfEm;
        int w = 0, h = 0, xoff = 0, yoff = 0;
        // onedge 128, and the distance falls to 0 / 255 kSdfPadding pixels away.
        unsigned char* sdf = stbtt_GetGlyphSDF(&fi, scale, g.index, kSdfPadding, 128,
                                               128.0f / static_cast<float>(kSdfPadding), &w, &h, &xoff, &yoff);
        if (sdf && w > 0 && h > 0) {
            int x = 0, y = 0;
            if (place(w, h, x, y)) {
                for (int row = 0; row < h; ++row)
                    std::memcpy(&m_atlas[static_cast<size_t>(y + row) * m_atlasW + static_cast<size_t>(x)],
                                sdf + static_cast<size_t>(row) * static_cast<size_t>(w), static_cast<size_t>(w));
                g.atlasPos = vec2(static_cast<float>(x), static_cast<float>(y));
                g.atlasSize = vec2(static_cast<float>(w), static_cast<float>(h));
                g.offset = vec2(static_cast<float>(xoff), static_cast<float>(yoff)) / kSdfEm;
                g.size = vec2(static_cast<float>(w), static_cast<float>(h)) / kSdfEm;
                ++m_atlasVersion;
            } else {
                SD_WARN("Font '{}': glyph atlas full", m_name);
            }
        }
        if (sdf) stbtt_FreeSDF(sdf, nullptr);
    }
    return m_glyphs.emplace(codepoint, g).first->second;
}

} // namespace sd
