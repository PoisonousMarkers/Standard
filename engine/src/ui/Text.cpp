#include "ui/Text.h"
#include <algorithm>
#include <cstdlib>
#include <string>
#include <unordered_map>

namespace sd {

namespace {

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool parseNumber(std::string_view s, float& out) {
    if (s.empty() || s.size() > 31) return false;
    char buf[32];
    s.copy(buf, s.size());
    buf[s.size()] = '\0';
    char* end = nullptr;
    out = std::strtof(buf, &end);
    return end == buf + s.size();
}

} // namespace

bool parseHexColor(std::string_view hex, vec4& out) {
    if (!hex.empty() && hex[0] == '#') hex.remove_prefix(1);
    int d[8];
    if (hex.size() != 3 && hex.size() != 6 && hex.size() != 8) return false;
    for (size_t i = 0; i < hex.size(); ++i) {
        d[i] = hexDigit(hex[i]);
        if (d[i] < 0) return false;
    }
    if (hex.size() == 3) {
        out = vec4(d[0] * 17, d[1] * 17, d[2] * 17, 255) / 255.0f;
    } else {
        out = vec4(d[0] * 16 + d[1], d[2] * 16 + d[3], d[4] * 16 + d[5], hex.size() == 8 ? d[6] * 16 + d[7] : 255) / 255.0f;
    }
    return true;
}

std::vector<TextSpan> parseRichText(std::string_view text, const TextFormat& format) {
    std::vector<TextSpan> spans;
    std::vector<vec4> colors{format.color};
    std::vector<float> sizes{format.size};
    int bold = 0;
    auto emit = [&](std::string_view s) {
        if (s.empty()) return;
        const vec4 c = colors.back();
        const float sz = sizes.back();
        const bool b = bold > 0;
        if (!spans.empty() && spans.back().color == c && spans.back().size == sz && spans.back().bold == b) {
            spans.back().text += s;
        } else {
            spans.push_back({std::string(s), c, b, sz});
        }
    };
    if (!format.rich) {
        emit(text);
        return spans;
    }
    size_t i = 0, runStart = 0;
    while (i < text.size()) {
        if (text[i] != '<') {
            ++i;
            continue;
        }
        if (i + 1 < text.size() && text[i + 1] == '<') { // "<<" is a literal '<'
            emit(text.substr(runStart, i + 1 - runStart));
            i += 2;
            runStart = i;
            continue;
        }
        const size_t close = text.find('>', i + 1);
        if (close == std::string_view::npos) {
            ++i;
            continue;
        }
        const std::string_view tag = text.substr(i + 1, close - i - 1);
        bool ok = true;
        // Apply the tag; the text before it keeps the old style.
        auto flush = [&] { emit(text.substr(runStart, i - runStart)); };
        if (tag == "b") {
            flush();
            ++bold;
        } else if (tag == "/b") {
            flush();
            bold = std::max(0, bold - 1);
        } else if (tag == "br") {
            flush();
            emit("\n");
        } else if (tag == "/color") {
            flush();
            if (colors.size() > 1) colors.pop_back();
        } else if (tag == "/size") {
            flush();
            if (sizes.size() > 1) sizes.pop_back();
        } else if (tag.substr(0, 6) == "color=") {
            vec4 c;
            std::string_view v = tag.substr(6);
            if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'')) v = v.substr(1, v.size() - 2);
            if (parseHexColor(v, c)) {
                flush();
                c.a *= format.color.a;
                colors.push_back(c);
            } else {
                ok = false;
            }
        } else if (tag.substr(0, 5) == "size=") {
            std::string_view v = tag.substr(5);
            float n = 0.0f;
            const bool percent = !v.empty() && v.back() == '%';
            if (percent) v.remove_suffix(1);
            if (parseNumber(v, n) && n > 0.0f) {
                flush();
                sizes.push_back(percent ? sizes.back() * n / 100.0f : n);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        if (ok) {
            i = close + 1;
            runStart = i;
        } else {
            ++i; // not a tag: draw the '<'
        }
    }
    emit(text.substr(runStart));
    return spans;
}

std::string stripRichText(std::string_view text, bool rich) {
    if (!rich) return std::string(text);
    TextFormat f;
    std::string out;
    for (const TextSpan& s : parseRichText(text, f)) out += s.text;
    return out;
}

namespace {

TextLayout shapeText(std::string_view text, const TextFormat& format, float maxWidth) {
    TextLayout out;
    Font* regular = format.font.get();
    Font* boldFont = format.bold ? format.bold.get() : regular;
    if (!regular) return out;

    struct Item {
        u32 cp;
        Font* font;
        float size;
        vec4 color;
        size_t offset;
        float advance; // including kerning with the previous item on the line
    };
    std::vector<Item> items;
    size_t plain = 0;
    for (const TextSpan& span : parseRichText(text, format)) {
        Font* f = span.bold ? boldFont : regular;
        for (size_t i = 0; i < span.text.size();) {
            const size_t start = i;
            const u32 cp = decodeUtf8(span.text, i);
            items.push_back({cp, f, span.size, span.color, plain + start, 0.0f});
        }
        plain += span.text.size();
    }
    out.plainLength = plain;

    auto baseAdvance = [](Item& it) { return it.cp == '\n' ? 0.0f : it.font->advance(it.cp, it.size); };
    auto kernWith = [](const Item& prev, const Item& it) {
        if (prev.font != it.font || prev.size != it.size || prev.cp == '\n') return 0.0f;
        return it.font->kerning(prev.cp, it.cp, it.size);
    };

    // --- Line breaking ---
    struct Range {
        size_t begin, end;
    };
    std::vector<Range> lines;
    size_t lineStart = 0;
    float x = 0.0f;
    std::ptrdiff_t lastSpace = -1;
    auto widthOf = [&](size_t b, size_t e) {
        float w = 0.0f;
        for (size_t k = b; k < e; ++k) w += (k > b ? kernWith(items[k - 1], items[k]) : 0.0f) + baseAdvance(items[k]);
        return w;
    };
    for (size_t i = 0; i < items.size(); ++i) {
        Item& it = items[i];
        if (it.cp == '\n') {
            lines.push_back({lineStart, i});
            lineStart = i + 1;
            x = 0.0f;
            lastSpace = -1;
            continue;
        }
        const float adv = (i > lineStart ? kernWith(items[i - 1], it) : 0.0f) + baseAdvance(it);
        if (it.cp == ' ') {
            lastSpace = static_cast<std::ptrdiff_t>(i);
            x += adv;
            continue;
        }
        if (maxWidth > 0.0f && x + adv > maxWidth + 0.01f && i > lineStart) {
            if (lastSpace >= static_cast<std::ptrdiff_t>(lineStart)) {
                lines.push_back({lineStart, static_cast<size_t>(lastSpace)});
                lineStart = static_cast<size_t>(lastSpace) + 1;
            } else {
                lines.push_back({lineStart, i});
                lineStart = i;
            }
            lastSpace = -1;
            x = widthOf(lineStart, i);
            x += (i > lineStart ? kernWith(items[i - 1], it) : 0.0f) + baseAdvance(it);
            continue;
        }
        x += adv;
    }
    lines.push_back({lineStart, items.size()});

    // --- Positions ---
    float y = 0.0f;
    float widest = 0.0f;
    const float spacing = format.lineSpacing > 0.0f ? format.lineSpacing : 1.0f;
    for (const Range& r : lines) {
        size_t end = r.end;
        while (end > r.begin && items[end - 1].cp == ' ') --end; // trailing spaces don't count
        TextLayout::Line line;
        float asc = 0.0f, desc = 0.0f, lh = 0.0f;
        for (size_t k = r.begin; k < r.end; ++k) {
            asc = std::max(asc, items[k].font->ascent(items[k].size));
            desc = std::max(desc, items[k].font->descent(items[k].size));
            lh = std::max(lh, items[k].font->lineHeight(items[k].size));
        }
        if (lh == 0.0f) { // empty line: the base font
            asc = regular->ascent(format.size);
            desc = regular->descent(format.size);
            lh = regular->lineHeight(format.size);
        }
        line.y = y;
        line.height = lh * spacing;
        line.baseline = (line.height - (asc + desc)) * 0.5f + asc;
        line.width = widthOf(r.begin, end);
        widest = std::max(widest, line.width);
        out.lines.push_back(line);
        y += line.height;
    }
    out.size = vec2(widest, y);

    size_t li = 0;
    for (const Range& r : lines) {
        TextLayout::Line& line = out.lines[li++];
        float pen = 0.0f;
        if (format.align == TextAlign::Center) pen = (widest - line.width) * 0.5f;
        else if (format.align == TextAlign::Right) pen = widest - line.width;
        for (size_t k = r.begin; k < r.end; ++k) {
            Item& it = items[k];
            if (k > r.begin) pen += kernWith(items[k - 1], it);
            const Font::Glyph& g = it.font->glyph(it.cp);
            if (g.atlasSize.x > 0.0f && it.cp != ' ') {
                TextLayout::Glyph q;
                q.font = it.font;
                q.pos = vec2(pen, line.y + line.baseline) + g.offset * it.size;
                q.size = g.size * it.size;
                q.atlasPos = g.atlasPos;
                q.atlasSize = g.atlasSize;
                q.color = it.color;
                q.plainOffset = it.offset;
                out.glyphs.push_back(q);
            }
            pen += baseAdvance(it);
        }
    }
    return out;
}

// The layouts asked for lately. Two generations: when the newer one is full the older one
// goes, so what is still in use stays without keeping track of when each was used.
class LayoutCache {
public:
    // The result is valid until the next call.
    const TextLayout& get(std::string_view text, const TextFormat& format, float maxWidth) {
        makeKey(text, format, maxWidth);
        if (auto it = m_recent.find(m_key); it != m_recent.end()) return it->second;
        TextLayout layout;
        if (auto it = m_older.find(m_key); it != m_older.end()) layout = std::move(it->second);
        else layout = shapeText(text, format, maxWidth);
        if (m_recent.size() >= kGeneration) {
            m_older = std::move(m_recent);
            m_recent.clear();
        }
        return m_recent.insert_or_assign(m_key, std::move(layout)).first->second;
    }

private:
    static constexpr size_t kGeneration = 512;

    // Everything the layout depends on, as bytes.
    void makeKey(std::string_view text, const TextFormat& f, float maxWidth) {
        const auto put = [this](const auto& value) { m_key.append(reinterpret_cast<const char*>(&value), sizeof(value)); };
        m_key.clear();
        put(f.font ? f.font->id() : u64{0});
        put(f.bold ? f.bold->id() : u64{0});
        for (float v : {f.size, f.color.r, f.color.g, f.color.b, f.color.a, f.lineSpacing, maxWidth}) put(v);
        put(f.align);
        put(f.rich);
        m_key.append(text);
    }

    std::string m_key;
    std::unordered_map<std::string, TextLayout> m_recent, m_older;
};

LayoutCache& layoutCache() {
    thread_local LayoutCache cache;
    return cache;
}

} // namespace

TextLayout layoutText(std::string_view text, const TextFormat& format, float maxWidth) {
    return layoutCache().get(text, format, maxWidth);
}

vec2 measureText(std::string_view text, const TextFormat& format, float maxWidth) {
    return layoutCache().get(text, format, maxWidth).size;
}

} // namespace sd
