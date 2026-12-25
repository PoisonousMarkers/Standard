#include "Fittings.h"
#include <Standard.h>
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

constexpr float kFrame = 4.5f;   // units: the metal around the glass of a panel
constexpr float kBreath = 3.2f;  // s, of a lamp
const vec4 kLine = vec4(0.10f, 0.095f, 0.085f, 1.0f);

vec4 seen(vec4 c, float opacity) { return {vec3(c), c.a * opacity}; }
vec2 sizeOf(const TextureRef& t) { return {static_cast<float>(t->width()), static_cast<float>(t->height())}; }
void place(UiDrawList& list, const TextureRef& t, vec2 middle, vec2 size, vec4 tint) {
    if (t) list.image(t.get(), glm::round(middle - size * 0.5f), glm::round(size), tint);
}
// They lie over or under others and ask for no room.
void aside(UiNode& n) {
    n.layout.absolute = true;
    n.setSize(percent(100), percent(100)).setBlocksInput(false);
}

struct Face : UiNode {
    Surface surface = Surface::Plate;
    vec2 from{0.0f};
    TextureRef image, salt;
    const char* typeName() const override { return "face"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        if (!parent() || !image) return;
        const UiRect r = parent()->screenRect();
        const float s = p.scale;
        const auto part = [&](vec2 a, vec2 b) { return UiRect{r.pos + a, r.size - a - b}; };
        if (surface == Surface::Glass) {
            const float f = kFrame * s;
            tiled(list, image, part(vec2(f), vec2(f)), 0.85f * s, vec4(0.80f, 0.92f, 1.0f, 0.050f * p.opacity), from);
            if (salt && r.size.y > 260.0f * s) { // where the last tides dried
                const float high = 104.0f * s;
                tiled(list, salt, {{r.pos.x + f, r.max().y - f - high}, {r.size.x - 2.0f * f, high}}, high / sizeOf(salt).y, vec4(1.0f, 1.0f, 1.0f, 0.10f * p.opacity), {from.x, 0.0f});
            }
            return;
        }
        // Three bands, because the corners of a plate are cut.
        const float cut = (surface == Surface::Plate ? 14.0f : 6.0f) * s, edge = 2.0f * s, k = 0.62f * s;
        const vec4 tint(1.0f, 1.0f, 1.0f, (surface == Surface::Plate ? 0.95f : 0.75f) * p.opacity);
        if (r.size.y <= 2.0f * cut) return;
        const auto band = [&](float top, float bottom, float in) {
            const vec2 a(in, top);
            tiled(list, image, {r.pos + a, {r.size.x - 2.0f * in, bottom - top}}, k, tint, from + a / k / sizeOf(image));
        };
        band(edge, cut, cut);
        band(cut, r.size.y - cut, edge);
        band(r.size.y - cut, r.size.y - edge, cut);
    }
};

} // namespace

void tiled(UiDrawList& list, const TextureRef& image, UiRect box, float pixels, vec4 tint, vec2 from) {
    if (!image || image->width() == 0 || image->height() == 0 || box.empty() || pixels <= 0.0f || tint.a <= 0.0f) return;
    box = {glm::round(box.pos), glm::round(box.size)};
    const vec2 tile = glm::max(glm::round(sizeOf(image) * pixels), vec2(1.0f));
    const vec2 first = box.pos - glm::round((from - glm::floor(from)) * tile);
    for (float y = first.y; y < box.max().y; y += tile.y)
        for (float x = first.x; x < box.max().x; x += tile.x) {
            const UiRect t = UiRect{{x, y}, tile}.intersect(box);
            if (!t.empty()) list.image(image.get(), t.pos, t.size, tint, (t.pos - vec2(x, y)) / tile, (t.max() - vec2(x, y)) / tile);
        }
}

void face(UiNode& n, Surface s) {
    // Each one shows another part of the picture, the same one every time.
    const float turn = static_cast<float>(n.children().size() + (n.parent() ? 3 * n.indexInParent() + 7 * n.parent()->children().size() : 0));
    Face& f = n.add<Face>();
    aside(f);
    f.surface = s;
    f.from = {turn * 0.381f, turn * 0.237f};
    f.image = art(s == Surface::Glass ? "chart.png" : "wear.png");
    if (s == Surface::Glass) f.salt = art("salt.png");
}

void Coupled::drawOver(UiContext&, UiDrawList& list, const UiPaint& p) {
    const TextureRef flatHose = art("hose.png"), clamp = art("clamp.png"), hanging = art("hose_down.png");
    if (!flatHose || !clamp || !hanging) return;
    const float s = p.scale, thick = 15.0f * s, k = thick / 40.0f;
    const vec4 tint(1.0f, 1.0f, 1.0f, p.opacity);
    const auto join = [&](const Link& l) {
        if (!l.from->visible() || !l.to->visible()) return;
        const UiRect a = l.from->screenRect(), b = l.to->screenRect();
        if (a.empty() || b.empty()) return;
        if (l.down) {
            const float x = std::round(math::lerp(a.pos.x, a.max().x, l.at)), top = a.max().y - 2.0f * s, end = b.pos.y + 2.0f * s;
            if (end <= top) return;
            tiled(list, hanging, {{x - 0.5f * thick, top}, {thick, end - top}}, k, tint, vec2(0.0f));
            for (const float y : {top, end}) list.nineSlice(clamp.get(), glm::round(vec2(x - 13.0f * s, y - 5.0f * s)), glm::round(vec2(26.0f, 10.0f) * s), vec4(12.0f), tint, 0.4f * s);
            return;
        }
        const float from = std::max(a.pos.y, b.pos.y), to = std::min(a.max().y, b.max().y);
        const float left = a.max().x - 2.0f * s, right = b.pos.x + 2.0f * s, y = std::round(math::lerp(from, to, l.at));
        if (right <= left || to <= from) return;
        tiled(list, flatHose, {{left, y - 0.5f * thick}, {right - left, thick}}, k, tint, vec2(0.0f));
        for (const float x : {left, right}) list.nineSlice(clamp.get(), glm::round(vec2(x - 5.0f * s, y - 13.0f * s)), glm::round(vec2(10.0f, 26.0f) * s), vec4(12.0f), tint, 0.4f * s);
    };
    if (!links.empty()) {
        for (const Link& l : links) join(l);
        return;
    }
    const UiNode* last = nullptr;
    for (const auto& c : children()) {
        if (!c->visible() || c->layout.absolute) continue;
        if (last && last->screenRect().size.y > 200.0f * s) join({last, c.get(), 0.16f}), join({last, c.get(), 0.84f});
        last = c.get();
    }
}

Rule::Rule() { setWidth(fill()).setHeight(px(14.0f)).setBlocksInput(false); }
void Rule::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    const float s = p.scale, y = std::round(p.rect.center().y), thin = std::max(1.0f, std::round(1.2f * s));
    const vec4 c = seen(colour, 0.45f * p.opacity);
    list.rect({p.rect.pos.x, y}, {p.rect.size.x, thin}, c);
    // The marks end at the far end, where the zero of a tide staff would be.
    int i = 0;
    for (float x = p.rect.max().x - thin; x > p.rect.pos.x + 4.0f * s; x -= 11.0f * s, ++i) {
        const float high = (i % 5 == 0 ? 7.0f : 3.5f) * s;
        list.rect({std::round(x), y - high}, {thin, high}, c);
    }
}

Lamp::Lamp() : m_on(art("lamp_on.png")), m_off(art("lamp_off.png")), m_glow(art("glow.png")) { setSize(px(26.0f), px(26.0f)).setBlocksInput(false); }
void Lamp::update(UiContext& ctx, float dt) {
    UiNode::update(ctx, dt);
    m_time = std::fmod(m_time + dt, kBreath);
}
void Lamp::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    const vec2 size = p.rect.size * 1.55f; // the picture has room around the lamp
    place(list, on ? m_on : m_off, p.rect.center(), size, {1.0f, 1.0f, 1.0f, p.opacity});
    const float breath = 0.5f + 0.5f * std::cos(m_time / kBreath * math::kTau);
    if (on) place(list, m_glow, p.rect.center(), size * 1.7f, {1.0f, 1.0f, 1.0f, (0.20f + 0.45f * breath) * p.opacity});
}

Mist::Mist() : m_image(art("mist.png")) { aside(*this); }
void Mist::update(UiContext& ctx, float dt) {
    UiNode::update(ctx, dt);
    m_time += dt;
}
void Mist::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    if (!parent() || !m_image) return;
    const UiRect r = parent()->screenRect();
    for (const auto& [share, at, speed, much] : {std::tuple(0.34f, high, 0.0045f, 0.75f), std::tuple(0.52f, high + 0.12f, -0.0075f, 0.55f)}) {
        const float tall = r.size.y * share, y = r.pos.y + r.size.y * at - 0.5f * tall;
        const UiRect band = UiRect{{r.pos.x, y}, {r.size.x, tall}}.intersect(r);
        const float k = tall / sizeOf(m_image).y;
        // Not on whole pixels, or it would move in steps: one quad for each repeat, drawn past the edges.
        const float wide = sizeOf(m_image).x * k, begin = r.pos.x - (m_time * speed - std::floor(m_time * speed)) * wide;
        list.pushClip(band.pos, band.size);
        for (float x = begin; x < r.max().x; x += wide) list.image(m_image.get(), {x, y}, {wide, tall}, {1.0f, 1.0f, 1.0f, strength * much * p.opacity});
        list.popClip();
    }
}

Hull::Hull() : m_wear(art("wear.png")), m_crack(art("crack.png")), m_clamp(art("clamp.png")), m_hose(art("hose_down.png")) { flat(*this, kCeramic, 0.0f); }
void Hull::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    const float s = p.scale, a = p.opacity, rail = 16.0f * s;
    const UiRect r = p.rect;
    const float edge = r.max().x - rail, seamAt = std::round(r.max().y - foot * s);
    list.shadow(r.pos + vec2(6.0f * s, 0.0f), r.size, {0.0f, 0.0f, 0.0f, 0.55f * a}, 0.0f, 26.0f * s);
    list.rect(r.pos, r.size, seen(kCeramic, a));
    tiled(list, m_wear, {r.pos, r.size - vec2(rail, 0.0f)}, 0.95f * s, {1.0f, 1.0f, 1.0f, a}, {0.07f, 0.31f});
    if (m_crack) {
        const float size = 430.0f * s;
        list.image(m_crack.get(), {edge - size, r.pos.y - 0.06f * size}, vec2(size), {1.0f, 1.0f, 1.0f, 0.9f * a});
    }
    // The rail between the plate and the sea, with the hose that runs down it.
    list.rect({edge, r.pos.y}, {rail, r.size.y}, {0.13f, 0.15f, 0.16f, a});
    list.rect({edge, r.pos.y}, {std::max(1.0f, 2.0f * s), r.size.y}, {0.04f, 0.045f, 0.05f, a});
    list.rect({r.max().x - 2.0f * s, r.pos.y}, {std::max(1.0f, 2.0f * s), r.size.y}, {0.36f, 0.40f, 0.42f, a});
    if (m_hose && m_clamp) {
        const float thick = 24.0f * s, x = r.max().x - 0.5f * rail;
        tiled(list, m_hose, {{x - 0.5f * thick, r.pos.y}, {thick, r.size.y}}, thick / 40.0f, {1.0f, 1.0f, 1.0f, a}, vec2(0.0f));
        for (const float share : {0.10f, 0.42f, 0.74f})
            list.nineSlice(m_clamp.get(), glm::round(vec2(x - 23.0f * s, r.pos.y + share * r.size.y)), glm::round(vec2(46.0f, 24.0f) * s), vec4(14.0f, 24.0f, 14.0f, 24.0f), {1.0f, 1.0f, 1.0f, a}, 0.5f * s);
    }
    const TextureRef bolt = art("bolt.png");
    const float in = 34.0f * s, size = 22.0f * s;
    const auto bolts = [&](float y) {
        for (const float x : {r.pos.x + in, edge - in}) place(list, bolt, {x, y}, vec2(size), {1.0f, 1.0f, 1.0f, a});
    };
    bolts(r.pos.y + in);
    bolts(r.max().y - in);
    if (foot <= 0.0f) return;
    list.rect({r.pos.x, seamAt}, {edge - r.pos.x, std::max(1.0f, 2.5f * s)}, seen(kLine, 0.55f * a));
    list.rect({r.pos.x, seamAt + 2.5f * s}, {edge - r.pos.x, std::max(1.0f, 1.5f * s)}, {1.0f, 1.0f, 1.0f, 0.6f * a});
    bolts(seamAt - in);
    bolts(seamAt + in);
}

SceneButton::SceneButton(const std::string& file, vec2 at) : scene(art(file)), dark(art("fade_side.png")), middle(at) {
    buttonLook(style);
    style.normal.text = style.hover.text = style.pressed.text = style.focused.text = kCream;
    focusRing = false;
}
void SceneButton::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    SignButton::draw(ctx, list, p);
    if (!scene || !dark) return;
    const float s = p.scale;
    const bool lit = p.visual.background.r > 0.9f; // under the mouse, or it has the focus
    const UiRect in{glm::round(p.rect.pos + vec2(3.0f * s)), glm::round(p.rect.size - vec2(6.0f * s))};
    const float from = std::round(0.40f * in.size.x);
    const UiRect seenPart{in.pos + vec2(from, 0.0f), in.size - vec2(from, 0.0f)};
    list.rect(in.pos, in.size, {vec3(kInk), p.opacity}, 5.0f * s);
    drawCover(list, scene, seenPart, middle, vec4(vec3(lit ? 1.0f : 0.80f), 1.0f), p.opacity, 5.0f * s);
    list.image(dark.get(), seenPart.pos, seenPart.size, {vec3(kInk), p.opacity});
    drawSlice(list, "frame.png", 40.0f, 0.62f * s, p.rect, {1.0f, 1.0f, 1.0f, p.opacity}, vec4(0.0f));
    if (p.visual.borderWidth > 0.0f && p.visual.border.a > 0.0f) drawEdge(list, p.rect, s, {vec3(p.visual.border), p.visual.border.a * p.opacity});
    const float size = 44.0f * s;
    drawPicture(list, icon, {{p.rect.pos.x + 26.0f * s, p.rect.center().y - 0.5f * size}, vec2(size)}, kCream, p.opacity);
}

KeyHints::KeyHints() { setBlocksInput(false); }
TextFormat KeyHints::format(UiContext& ctx, bool key) const {
    TextFormat f = textFormat(ctx, key ? size * 0.92f : size);
    if (key) f.font = ctx.boldFont();
    f.color = key ? kInk : kSoft;
    f.rich = false;
    return f;
}
template <typename F> vec2 KeyHints::each(UiContext& ctx, F&& put) const {
    const float line = size * 1.62f, pad = size * 0.42f;
    vec2 at(0.0f), most(0.0f);
    const auto word = [&](const std::string& t, bool key) {
        const float w = layoutTextCached(t, format(ctx, key)).size.x + (key ? 2.0f * pad : 0.0f);
        put(t, UiRect{at, {w, line}}, key);
        at.x += w;
    };
    for (size_t i = 0; i < m_text.size();) {
        const size_t end = std::min(m_text.find('\n', i), m_text.size());
        while (i < end) {
            const size_t gap = std::min(m_text.find("  ", i), end);
            // The keys, each on its own cap.
            for (size_t k = i; k < gap;) {
                const size_t both = std::min(m_text.find(" or ", k), gap);
                word(m_text.substr(k, both - k), true);
                k = both;
                if (k < gap) at.x += size * 0.3f, word("or", false), at.x += size * 0.3f, k += 4;
            }
            i = std::min(m_text.find_first_not_of(' ', gap), end);
            const size_t next = std::min(m_text.find("  ", i), end);
            at.x += size * 0.45f;
            if (next > i) word(m_text.substr(i, next - i), false);
            most.x = std::max(most.x, at.x);
            at.x += size * 1.3f;
            i = std::min(m_text.find_first_not_of(' ', next), end);
        }
        at = {0.0f, at.y + line};
        i = end + 1;
    }
    return {most.x, std::max(at.y, line)};
}
vec2 KeyHints::measureContent(UiContext& ctx, float) {
    return each(ctx, [](const std::string&, UiRect, bool) {});
}
void KeyHints::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    each(ctx, [&](const std::string& t, UiRect r, bool key) {
        const UiRect box{p.rect.pos + r.pos * p.scale, r.size * p.scale};
        const TextLayout& text = layoutTextCached(t, format(ctx, key));
        if (key) drawSlice(list, "chip.png", 16.0f, 0.42f * p.scale, {box.pos + vec2(0.0f, 0.07f * box.size.y), {box.size.x, 0.86f * box.size.y}}, {0.94f, 0.94f, 0.94f, p.opacity}, vec4(vec3(kCeramic), p.opacity));
        list.text(text, glm::round(box.pos + 0.5f * (box.size - text.size * p.scale)), p.opacity, static_cast<size_t>(-1), p.scale);
    });
}

namespace {
struct Fitter : UiNode {
    const char* typeName() const override { return "fitter"; }
    void update(UiContext& ctx, float dt) override {
        UiNode::update(ctx, dt);
        UiNode* page = parent();
        if (!page || !page->parent() || page->rect().empty()) return;
        const UiRect &r = page->rect(), &room = page->parent()->rect();
        const float k = std::min(1.0f, (room.size.y - 8.0f) / r.size.y);
        page->scale = k;
        page->translate = k < 1.0f ? vec2(0.0f, room.center().y - r.center().y) : vec2(0.0f);
    }
};
} // namespace
void fitIn(UiNode& page) { aside(page.add<Fitter>()); }

Picture& seam(UiNode& row, float height) {
    Picture& i = picture(row, art("seam.png"), {height * 0.25f, height});
    i.fit = Picture::Fit::Stretch;
    return i;
}

namespace {
struct FrameOver : Picture {
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        if (!parent()) return;
        drawSlice(list, "frame.png", 40.0f, 0.62f * p.scale, parent()->screenRect(), {1.0f, 1.0f, 1.0f, p.opacity}, vec4(0.0f));
    }
};
struct Roundel : UiNode {
    TextureRef disc, icon;
    vec4 colour = kInk;
    const char* typeName() const override { return "roundel"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        place(list, disc, p.rect.center(), p.rect.size, {1.0f, 1.0f, 1.0f, p.opacity});
        const vec2 in = p.rect.size * 0.27f;
        drawPicture(list, icon, {p.rect.pos + in, p.rect.size - 2.0f * in}, colour, p.opacity);
    }
};
} // namespace

Picture& frame(UiNode& over) {
    FrameOver& f = over.add<FrameOver>();
    aside(f);
    return f;
}
UiNode& roundel(UiNode& parent, const std::string& icon, float size, vec4 colour) {
    Roundel& r = parent.add<Roundel>();
    r.setSize(px(size), px(size)).setBlocksInput(false);
    r.disc = art("roundel.png");
    r.icon = sign(icon);
    r.colour = colour;
    return r;
}
void setRoundel(UiNode& roundel, const std::string& icon) {
    if (auto* r = dynamic_cast<Roundel*>(&roundel)) r->icon = sign(icon);
}
UiNode& section(UiNode& parent, const std::string& icon, const std::string& text, float size) {
    UiNode& row = parent.add<UiNode>();
    row.row().setAlign(UiAlign::Center).setGap(10.0f);
    if (!icon.empty()) roundel(row, icon, size * 1.45f);
    title(row, text, size * 1.06f, kCream);
    row.add<Rule>();
    return row;
}

void drawSlice(UiDrawList& list, const char* file, float border, float scale, UiRect box, vec4 tint, vec4 plain) {
    if (const TextureRef t = art(file)) list.nineSlice(t.get(), glm::round(box.pos), glm::round(box.size), vec4(border), tint, scale);
    else if (plain.a > 0.0f) list.rect(box.pos, box.size, plain, 6.0f);
}
void drawPane(UiDrawList& list, UiRect box, float pixels, float opacity) {
    drawSlice(list, "strip.png", 16.0f, 0.62f * pixels, box, {1.0f, 1.0f, 1.0f, 0.86f * opacity}, {0.035f, 0.045f, 0.05f, 0.66f * opacity});
    const vec2 in(6.0f * pixels);
    tiled(list, art("chart.png"), {box.pos + in, box.size - 2.0f * in}, 0.7f * pixels, {0.80f, 0.92f, 1.0f, 0.06f * opacity}, box.pos / 1400.0f);
}
void drawGauge(UiDrawList& list, UiRect box, float share, int parts, float pixels, vec4 colour, float opacity) {
    box = {glm::round(box.pos), glm::round(box.size)};
    const float line = std::max(1.0f, std::round(1.2f * pixels)), step = box.size.x / static_cast<float>(std::max(parts, 1)), end = box.pos.x + box.size.x * math::saturate(share);
    list.rect(box.pos - vec2(2.0f * line), box.size + vec2(4.0f * line), {0.0f, 0.0f, 0.0f, 0.50f * opacity}, 0.0f, line, {vec3(kSoft), 0.35f * opacity});
    for (int i = 0; i < parts; ++i) {
        const float from = std::round(box.pos.x + step * static_cast<float>(i)), to = std::round(box.pos.x + step * static_cast<float>(i + 1)) - (i + 1 < parts ? line : 0.0f);
        list.rect({from, box.pos.y}, {to - from, box.size.y}, {1.0f, 1.0f, 1.0f, 0.13f * opacity});
        if (end > from) list.rect({from, box.pos.y}, {std::min(end, to) - from, box.size.y}, {vec3(colour), colour.a * opacity});
    }
}
void drawEdge(UiDrawList& list, UiRect box, float pixels, vec4 colour) { drawSlice(list, "edge.png", 16.0f, 0.62f * pixels, box, colour, vec4(0.0f)); }

} // namespace wl
