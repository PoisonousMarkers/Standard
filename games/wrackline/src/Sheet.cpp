#include "Sheet.h"
#include "Fittings.h"
#include <algorithm>
#include <cmath>
#include <span>
#include <tuple>

namespace wl {

namespace {
using Paper = StorySheet::Paper;
using Torn = StorySheet::Torn;
constexpr const char* kTyped = "CourierPrime-Regular.ttf";
constexpr const char* kTypedBold = "CourierPrime-Bold.ttf";
constexpr const char* kPrinted = "Jost-SemiBold.ttf"; // Morrow's own print
constexpr float kLeft = 66.0f, kRight = 54.0f, kTop = 44.0f, kFoot = 48.0f; // units
constexpr float kMemo = 23.0f;  // a typewriter's letters
constexpr float kTear = 34.0f;  // how high a torn edge is
constexpr float kHoles = 44.0f; // the strips with holes on a machine's paper

const vec4 kType = color::hex(0x26241f, 1.0f), kPrint = color::hex(0x3c5148, 1.0f), kStamp = color::hex(0x45508c, 0.82f);

vec4 colourOf(Paper p) {
    switch (p) {
    case Paper::Register: return color::hex(0xe3e2cd, 1.0f);
    case Paper::Memo: return color::hex(0xe8e2d1, 1.0f);
    case Paper::Log: return color::hex(0xe6e6dd, 1.0f);
    case Paper::Hand: return color::hex(0xeae5d3, 1.0f);
    }
    return vec4(1.0f);
}
u32 hashOf(const std::string& s) {
    u32 h = 2166136261u;
    for (const char c : s) h = (h ^ static_cast<u8>(c)) * 16777619u;
    return h;
}
float share(u32 h, u32 n) { // 0 to 1, always the same for the same two
    h ^= n * 0x9e3779b9u;
    h = (h ^ (h >> 15)) * 0x85ebca6bu;
    h = (h ^ (h >> 13)) * 0xc2b2ae35u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}
} // namespace

SheetView::SheetView() { setBlocksInput(false); }

const FontRef& SheetView::font(const std::string& file) {
    FontRef& f = m_fonts[file];
    if (!f) f = Font::load("fonts/" + file);
    return f;
}

void SheetView::lay(UiContext& ctx, float width) {
    const float whole = width;
    u32 versions = 0;
    for (const auto& [name, f] : m_fonts) versions += f ? f->atlasVersion() : 0;
    std::string key = of + (ending ? ending->id : "") + "|" + line + "|" + std::to_string(isSigned) + std::to_string(std::lround(whole)) + "|" + std::to_string(versions) + "|" + std::to_string(story->town().raids());
    if (key == m_laid.key) return;

    const StorySheet* s = ending ? nullptr : story->data().sheet(of);
    Laid l;
    l.dice = hashOf(of);
    l.paper = s ? s->paper : ending ? Paper::Register : Paper::Memo;
    l.torn = s ? s->torn : ending ? Torn::Top : Torn::No;
    l.wide = s ? s->wide : 1.0f;
    width *= l.wide;
    float y = l.torn == Torn::Top ? kTear + 12.0f : kTop;
    const float left = l.paper == Paper::Log ? kLeft + 14.0f : kLeft + (l.paper == Paper::Hand ? 22.0f : 0.0f), right = width - (l.paper == Paper::Log ? kLeft : kRight), room = right - left;

    const auto format = [&](const std::string& file, float size, vec4 colour) {
        TextFormat f;
        f.font = font(file) ? font(file) : ctx.boldFont();
        f.size = size, f.color = colour, f.rich = false;
        return f;
    };
    const auto put = [&](const std::string& text, const TextFormat& f, vec2 at, float wide) -> vec2 {
        l.bits.push_back({layoutText(text, f, wide), at});
        return l.bits.back().words.size;
    };
    const auto rule = [&](vec2 a, vec2 b, vec4 colour, float thick = 1.2f) { l.strokes.push_back({a, b, colour, thick}); };
    // A typewriter hits some letters harder, and none quite on the line.
    const auto typed = [&](Bit& b) {
        for (size_t i = 0; i < b.words.glyphs.size(); ++i) {
            const u32 n = static_cast<u32>(l.bits.size() * 997 + i);
            b.words.glyphs[i].pos.y += (share(l.dice, n) - 0.5f) * 1.1f;
            b.words.glyphs[i].color.a *= 0.80f + 0.20f * share(l.dice, n + 71);
        }
    };
    const auto type = [&](const std::string& text, float size, vec2 at, float wide, bool bold = false) {
        const vec2 z = put(text, format(bold ? kTypedBold : kTyped, size, kType), at, wide);
        typed(l.bits.back());
        return z;
    };
    // By hand: the line climbs or sinks a little, and wavers.
    const auto pen = [&](const std::string& text, const std::string& by, vec2 at, float wide, float bigger = 1.0f, float pitch = 0.0f) {
        const StoryHand* h = story->data().hand(by);
        TextFormat f = format(h ? h->font : kTyped, (h ? h->size : 26.0f) * bigger, color::hex(h ? h->ink : 0x202020, 0.94f));
        if (pitch > 0.0f && f.font) f.lineSpacing = pitch / std::max(f.font->lineHeight(f.size), 1.0f);
        const vec2 z = put(text, f, at, wide);
        Bit& b = l.bits.back();
        size_t row = 0;
        for (size_t i = 0; i < b.words.glyphs.size(); ++i) {
            TextLayout::Glyph& g = b.words.glyphs[i];
            while (row + 1 < b.words.lines.size() && g.pos.y + 0.5f * g.size.y > b.words.lines[row + 1].y) ++row;
            const u32 n = static_cast<u32>(l.bits.size() * 131 + row);
            const float slope = (share(l.dice, n) - 0.62f) * (pitch > 0.0f ? 0.0035f : 0.022f);
            if (h && h->pencil) g.color.a *= 0.66f + 0.34f * share(l.dice, static_cast<u32>(l.bits.size() * 131 + i / 3 + 4001)); // it is turned in the fingers
            g.pos.y += g.pos.x * slope + std::sin(g.pos.x * 0.021f + static_cast<float>(n)) * 0.9f;
        }
        return z;
    };
    const auto stamp = [&](const std::string& text, float at) {
        std::string big = text;
        std::transform(big.begin(), big.end(), big.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        TextLayout words = layoutText(big, format(kPrinted, 21.0f, kStamp), room - 40.0f);
        const vec2 z = words.size, corner(right - z.x - 44.0f, at + 12.0f);
        constexpr float kSlope = -0.035f;
        for (size_t i = 0; i < words.glyphs.size(); ++i) words.glyphs[i].pos.y += words.glyphs[i].pos.x * kSlope, words.glyphs[i].color.a *= 0.55f + 0.45f * share(l.dice, static_cast<u32>(i / 2));
        l.bits.push_back({std::move(words), corner + vec2(18.0f, 9.0f)});
        const vec2 a = corner + vec2(0.0f, 1.0f), b = a + vec2(z.x + 36.0f, (z.x + 36.0f) * kSlope), down(0.8f, z.y + 16.0f);
        for (const auto& [from, to] : {std::pair(a, b), std::pair(b, b + down), std::pair(b + down, a + down), std::pair(a + down, a)}) rule(from, to, kStamp, 2.4f);
        return z.y + 42.0f;
    };
    const auto letterhead = [&](const std::string& what, const std::string& from) {
        put("MORROW", format(kPrinted, 30.0f, kPrint), {left, y - 6.0f}, 0.0f);
        const vec2 z = put(from, format("Barlow-Medium.ttf", 17.0f, kPrint), {left, y + 5.0f}, 0.0f);
        l.bits.back().at.x = right - z.x;
        put(what, format("Barlow-Medium.ttf", 17.0f, kPrint), {left + 150.0f, y + 5.0f}, 0.0f);
        y += 34.0f;
        rule({left, y}, {right, y}, kPrint, 2.0f);
        rule({left, y + 4.0f}, {right, y + 4.0f}, kPrint, 0.8f);
        y += 26.0f;
    };

    // Columns: number, item, how many, where, remark, owner. Nobody ever filled in the last one, and that matters in act 3.
    const std::array<float, 7> column = {0.0f, 0.112f, 0.392f, 0.476f, 0.655f, 0.918f, 1.0f};
    const vec4 thin(vec3(kPrint), 0.45f);
    float tableFrom = -1.0f;
    const auto endTable = [&] {
        if (tableFrom < 0.0f) return;
        for (size_t c = 1; c + (s && !s->columns.empty() ? 2 : 1) < column.size(); ++c) rule({left + room * column[c] - 7.0f, tableFrom}, {left + room * column[c] - 7.0f, y}, thin, 1.0f);
        tableFrom = -1.0f;
        y += 20.0f;
    };
    const auto row = [&](std::span<const std::string> cells) {
        if (tableFrom < 0.0f) {
            tableFrom = y - 6.0f;
            constexpr std::array<const char*, 6> kHeads = {"No.", "Item", "How many", "Where", "Remark", "Owner"};
            for (size_t c = 0; c < kHeads.size(); ++c) put(!s || s->columns.empty() ? kHeads[c] : c < s->columns.size() ? s->columns[c].c_str() : "", format("Barlow-Medium.ttf", 15.0f, kPrint), {left + room * column[c], y}, 0.0f);
            y += 25.0f;
            rule({left, y}, {right, y}, kPrint, 1.4f);
        }
        float high = 0.0f;
        for (size_t c = 0; c < cells.size(); ++c) high = std::max(high, type(cells[c], 19.0f, {left + room * column[c], y + 11.0f}, room * (column[c + 1] - column[c]) - 14.0f).y);
        y += high + 19.0f;
        rule({left, y}, {right, y}, thin, 1.0f);
    };

    if (ending) {
        const float from = y;
        row(std::span(ending->last).first(5));
        if (!ending->last[5].empty()) pen(ending->last[5], "rhoda", {left + room * column[5] + 2.0f, from + 27.0f}, 0.0f, 1.1f);
        endTable();
    } else if (!s) { // the last sheet
        const StoryData::Form& form = story->data().form;
        letterhead("Yearly count", form.from);
        y += type(form.head, 25.0f, {left, y}, room, true).y + 24.0f;
        y += type(form.ask, 21.0f, {left, y}, room).y + 18.0f;
        const float at = y + 62.0f;
        if (!line.empty()) pen(line, "you", {left + 16.0f, y + 4.0f}, room, 1.32f);
        rule({left, at}, {right, at}, kType, 1.4f);
        y = at + 30.0f;
        const float half = left + room * 0.52f;
        type("Clerk", 18.0f, {left, y + 26.0f}, 0.0f);
        pen("W. Ames", "ames", {left + 74.0f, y - 2.0f}, 0.0f, 1.1f);
        type("Signed, for the works", 18.0f, {half, y + 26.0f}, 0.0f);
        if (isSigned) pen("Rhoda Pell", "rhoda", {half + 246.0f, y + 2.0f}, 0.0f, 1.25f);
        rule({left + 66.0f, y + 46.0f}, {half - 34.0f, y + 46.0f}, vec4(vec3(kType), 0.6f));
        rule({half + 238.0f, y + 46.0f}, {right, y + 46.0f}, vec4(vec3(kType), 0.6f));
        y += 78.0f;
        // The seal: a ring round a ring of letters, pressed on by hand and so not quite straight.
        const vec2 middle(right - 92.0f, kTop + 128.0f);
        for (const auto& [radius, thick] : {std::pair(62.0f, 3.0f), std::pair(41.0f, 1.4f)})
            for (int k = 0; k < 48; ++k) {
                const auto at = [&](int n) { return middle + radius * vec2(std::cos(static_cast<float>(n) * 0.1309f), std::sin(static_cast<float>(n) * 0.1309f)); };
                rule(at(k), at(k + 1), vec4(vec3(kStamp), kStamp.a * (0.45f + 0.55f * share(l.dice, static_cast<u32>(700 + k / 3)))), thick);
            }
        // The company over the top of the ring, and along its foot, where it reads the other way round, what it speaks for.
        for (const auto& [words, from, to] : {std::tuple(std::string("MORROW"), -2.55f, -0.59f), std::tuple(std::string("ALL WORKS"), 2.70f, 0.44f)})
            for (size_t k = 0; k < words.size(); ++k) {
                TextLayout letter = layoutText(words.substr(k, 1), format(kPrinted, 14.0f, kStamp), 0.0f);
                const float turn = math::lerp(from, to, static_cast<float>(k) / static_cast<float>(words.size() - 1));
                const vec2 half = 0.5f * letter.size;
                l.bits.push_back({std::move(letter), middle + 51.5f * vec2(std::cos(turn), std::sin(turn)) - half});
            }
        const vec2 big = put("M", format(kPrinted, 46.0f, kStamp), middle, 0.0f);
        l.bits.back().at = middle - 0.5f * big;
        y += put(form.about, format("Barlow-Medium.ttf", 18.0f, kPrint), {left, y}, room).y;
    } else {
        const bool notepad = s->paper == Paper::Hand;
        if (s->paper == Paper::Log) {
            // Fold after fold of it, with a pale band behind every other pair of lines.
            y = 34.0f;
            put("MORROW  UNIT LOG", format("Barlow-Medium.ttf", 15.0f, kPrint), {left, y}, 0.0f);
            const vec2 z = put(s->from, format("Barlow-Medium.ttf", 15.0f, kPrint), {left, y}, 0.0f);
            l.bits.back().at.x = right - z.x;
            y += 38.0f;
        } else if (!notepad && l.torn != Torn::Top) {
            letterhead(s->paper == Paper::Register ? (s->heading.empty() ? "Register of plant, stock and fixtures" : s->heading) : "", s->from);
        }

        if (notepad) {
            const StoryHand* h = story->data().hand(s->by);
            l.pitch = std::max(36.0f, (h ? h->size : 28.0f) * 1.18f);
        }
        for (size_t i = 0; i < s->body.size(); ++i) {
            const StoryPart& b = s->body[i];
            const std::string text = story->fill(b.text);
            if (b.is != StoryPart::Is::Row) endTable();
            switch (b.is) {
            case StoryPart::Is::Row: {
                row(b.row);
                break;
            }
            case StoryPart::Is::Text: {
                if (s->paper == Paper::Log) {
                    const float from = y;
                    y += type(text, 21.0f, {left, y + 5.0f}, room).y + 10.0f;
                    if (i % 2 == 0) l.bands.push_back({{kHoles, from}, {width - 2.0f * kHoles, y - from}});
                } else if (notepad) {
                    pen(text, s->by, {left, y}, room, 1.0f, l.pitch);
                    const auto& rows = l.bits.back().words.lines;
                    if (l.ruled <= 0.0f && !rows.empty()) l.ruled = y + rows[0].y + rows[0].baseline + 2.5f; // written on the lines, not between them
                    y += static_cast<float>(rows.size() + (i + 1 < s->body.size() ? 1 : 0)) * l.pitch;
                } else {
                    // "3.  Units guard" and "Reply:  Thank you": what follows hangs clear of what it begins with.
                    const size_t gap = text.find("  ");
                    float in = 0.0f;
                    if (gap != std::string::npos && gap < 9) in = type(text.substr(0, gap), kMemo, {left, y}, 0.0f).x + 0.95f * kMemo;
                    const vec2 z = type(in > 0.0f ? text.substr(gap + 2) : text, kMemo, {left + in, y}, room - in) + vec2(in, 0.0f);
                    // What nobody filled in.
                    if (text.ends_with(":") && s->paper == Paper::Register) rule({left + z.x + 12.0f, y + z.y - 4.0f}, {left + std::max(z.x + 40.0f, room * 0.62f), y + z.y - 4.0f}, vec4(vec3(kType), 0.45f), 1.0f);
                    y += z.y + 13.0f;
                }
                break;
            }
            case StoryPart::Is::Pen: {
                y += l.paper == Paper::Log ? 14.0f : 4.0f;
                y += pen(text, b.by, {left + 14.0f + 26.0f * share(l.dice, static_cast<u32>(i)), y}, room - 50.0f).y + 6.0f;
                break;
            }
            case StoryPart::Is::Stamp: y += stamp(text, y); break;
            case StoryPart::Is::Head: y += type(text, 27.0f, {left, y}, room, true).y + 16.0f; break;
            case StoryPart::Is::Rule:
                rule({left, y + 6.0f}, {right, y + 6.0f}, thin, 1.0f);
                y += 26.0f;
                break;
            }
        }
        endTable();
    }
    l.high = y + (l.torn == Torn::Foot ? kTear - 8.0f : kFoot); // torn off just under the last line
    // Fonts that were new fill their atlas while the words are laid, so what this is kept under is counted after it.
    versions = 0;
    for (const auto& [name, f] : m_fonts) versions += f ? f->atlasVersion() : 0;
    l.key = of + (ending ? ending->id : "") + "|" + line + "|" + std::to_string(isSigned) + std::to_string(std::lround(whole)) + "|" + std::to_string(versions) + "|" + std::to_string(story->town().raids());
    m_laid = std::move(l);
}

float SheetView::overhang() const {
    float over = 0.0f;
    for (const Bit& b : m_laid.bits)
        for (const TextLayout::Glyph& g : b.words.glyphs) {
            const vec2 far = b.at + g.pos + g.size;
            over = std::max({over, far.x - rect().size.x * m_laid.wide, far.y - highest(), -(b.at.x + g.pos.x)});
        }
    return over;
}

std::string SheetView::words() const {
    if (ending) {
        std::string out;
        for (const std::string& w : ending->last) out += w + "\n";
        return out;
    }
    const StorySheet* s = story->data().sheet(of);
    if (!s) return story->data().form.head + "\n" + line;
    std::string out;
    for (const StoryPart& b : s->body) {
        out += story->fill(b.text) + "\n";
        for (const std::string& r : b.row) out += r + "\n";
    }
    return out;
}

vec2 SheetView::measureContent(UiContext& ctx, float maxWidth) {
    if (!story || maxWidth <= 0.0f || maxWidth > 1.0e5f) return vec2(0.0f);
    lay(ctx, maxWidth);
    return {maxWidth, highest()};
}

void SheetView::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    if (!story || p.rect.size.x < 10.0f) return;
    const float s = p.scale;
    lay(ctx, p.rect.size.x / s);
    const Laid& l = m_laid;
    UiRect sheet = p.rect;
    sheet.size.x *= l.wide;
    sheet.pos.x += 0.5f * (p.rect.size.x - sheet.size.x);
    const vec2 o = sheet.pos, size = sheet.size / s; // units from here on, until something is drawn
    const auto faded = [&](vec4 c) { return vec4(vec3(c), c.a * p.opacity); };
    const auto box = [&](vec2 at, vec2 high, vec4 c, float r = 0.0f) { list.rect(o + at * s, high * s, faded(c), r * s); };

    // --- The paper ---
    const vec4 paper = colourOf(l.paper);
    const float top = l.torn == Torn::Top ? kTear : 0.0f, foot = l.torn == Torn::Foot ? kTear : 0.0f; // the torn edge
    const UiRect whole = {o + vec2(0.0f, (top > 0.0f ? top - 4.0f : 0.0f) * s), {sheet.size.x, sheet.size.y - (top > 0.0f ? top - 4.0f : foot) * s}}; // a little under the edge, so no seam shows
    list.shadow(whole.pos + vec2(0.0f, 3.0f * s), whole.size, {0.0f, 0.0f, 0.0f, 0.55f * p.opacity}, 2.0f * s, 14.0f * s);
    // More of the same pile under it.
    if (l.torn == Torn::No) list.rect(o + vec2(3.0f, 3.0f) * s, whole.size, {vec3(paper) * 0.72f, p.opacity}, 2.0f * s);
    list.rect(whole.pos, whole.size, faded(paper), 2.0f * s);
    if (l.torn != Torn::No)
        if (const TextureRef torn = art(top > 0.0f ? "paper/torn_off.png" : "paper/torn.png")) {
            // The fibres of the lower layer stand out a little further, and are paler.
            const vec2 at(o.x, top > 0.0f ? o.y : whole.max().y), high(sheet.size.x, kTear * s);
            const float pixels = high.y / static_cast<float>(torn->height()), out = (top > 0.0f ? -3.0f : 3.0f) * s;
            tiled(list, torn, {at + vec2(0.0f, out), high}, pixels, faded(vec4(glm::mix(vec3(paper), vec3(1.0f), 0.65f), 1.0f)), {0.31f, 0.0f});
            tiled(list, torn, {at, high}, pixels, faded(paper), {0.31f, 0.0f});
        }
    const vec2 grainFrom(share(l.dice, 1), share(l.dice, 2));
    if (const TextureRef grain = art("paper/grain.png")) tiled(list, grain, whole, 1.1f * s, {1.0f, 1.0f, 1.0f, p.opacity}, grainFrom);

    // --- What is printed on it ---
    if (l.paper == Paper::Log) {
        for (const UiRect& b : l.bands) box(b.pos, b.size, {vec3(kPrint), 0.095f});
        for (const float x : {kHoles, size.x - kHoles}) {
            for (float y = 6.0f; y < size.y - 6.0f; y += 11.0f) box({x - 0.5f, y}, {1.0f, 5.0f}, {vec3(kType), 0.22f});
        }
        for (float y = 20.0f; y < size.y - 12.0f; y += 40.0f)
            for (const float x : {21.0f, size.x - 21.0f}) {
                box({x - 7.5f, y - 7.5f}, vec2(15.0f), {0.045f, 0.055f, 0.06f, 0.96f}, 7.5f);
                box({x - 7.5f, y + 5.8f}, {15.0f, 1.6f}, {1.0f, 1.0f, 1.0f, 0.18f}, 0.8f);
            }
    } else if (l.paper == Paper::Hand) {
        for (float y = l.ruled; y < size.y - 18.0f; y += l.pitch) box({0.0f, y}, {size.x, 1.1f}, {0.27f, 0.42f, 0.58f, 0.26f});
        box({kLeft + 2.0f, 0.0f}, {1.3f, size.y}, {0.45f, 0.36f, 0.56f, 0.34f});
    } else {
        for (const float y : {size.y * 0.27f, size.y * 0.73f}) { // it was in a binder
            if ((l.torn == Torn::Foot && y > size.y * 0.5f) || (l.torn == Torn::Top && y < size.y * 0.5f)) continue; // the other one is on the other piece
            box({17.0f, y}, vec2(17.0f), {0.045f, 0.055f, 0.06f, 0.96f}, 8.5f);
            box({17.0f, y + 15.4f}, {17.0f, 1.6f}, {1.0f, 1.0f, 1.0f, 0.2f}, 0.8f);
        }
    }

    // --- What has happened to it since ---
    const float luck = of.empty() ? 0.5f : share(l.dice, 9); // the last sheet was in a coat for six years, and he was careful with it
    if (const TextureRef crease = art("paper/crease.png"); crease && l.paper != Paper::Log && l.torn == Torn::No) {
        const float at = size.y * (0.46f + 0.08f * share(l.dice, 3));
        list.image(crease.get(), o + vec2(0.0f, at) * s, {sheet.size.x, 32.0f * s}, {1.0f, 1.0f, 1.0f, 0.8f * p.opacity});
    }
    if (const TextureRef ring = art("paper/ring.png"); ring && luck < 0.13f && l.torn == Torn::No) list.image(ring.get(), o + vec2(size.x * (0.52f + 0.24f * share(l.dice, 4)), size.y - 300.0f) * s, vec2(214.0f * s), {1.0f, 1.0f, 1.0f, 0.75f * p.opacity});
    if (const TextureRef damp = art("paper/damp.png"); damp && luck > 0.72f && l.torn == Torn::No) {
        // Drawn into a lower left corner, and turned over for the other one. No two sheets lay in the same puddle.
        const bool right = share(l.dice, 6) > 0.5f;
        const float wide = 250.0f + 190.0f * share(l.dice, 7), cut = 0.30f * share(l.dice, 8), high = wide * (1.0f - cut);
        list.image(damp.get(), o + vec2(right ? size.x - wide : 0.0f, size.y - high) * s, vec2(wide, high) * s, {1.0f, 1.0f, 1.0f, 0.85f * p.opacity}, {right ? 1.0f : 0.0f, 0.0f}, {right ? 0.0f : 1.0f, 1.0f - cut});
    }

    // --- The words ---
    for (const Stroke& k : l.strokes) list.line(o + k.a * s, o + k.b * s, faded(k.colour), std::max(k.thick * s, 1.0f));
    for (const Bit& b : l.bits) list.text(b.words, o + b.at * s, p.opacity, static_cast<size_t>(-1), s);
}

} // namespace wl
