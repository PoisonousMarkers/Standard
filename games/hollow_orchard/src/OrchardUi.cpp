#include "OrchardUi.h"
#include <cmath>

namespace ho {

namespace {

constexpr float kArtScale = 1.0f / 1.5f; // the pictures hold 1.5 pixels per UI unit

struct Material {
    const char* picture;
    vec4 slice;      // picture pixels: left, top, right, bottom
    UiEdges padding; // UI units
};

const Material& material(Skin s) {
    static const std::array<Material, 8> all{{
        {"paper_tag", vec4(46.0f), UiEdges(30.0f, 20.0f, 30.0f, 24.0f)},
        {"paper_strip", vec4(56.0f, 40.0f, 56.0f, 40.0f), UiEdges(46.0f, 18.0f, 46.0f, 22.0f)},
        {"paper_page", vec4(90.0f), UiEdges(72.0f, 56.0f, 72.0f, 60.0f)},
        {"wood_button", vec4(44.0f, 40.0f, 44.0f, 44.0f), UiEdges(40.0f, 16.0f, 40.0f, 22.0f)},
        {"belt", vec4(62.0f), UiEdges(28.0f, 22.0f, 28.0f, 28.0f)},
        {"pocket", vec4(40.0f), UiEdges(0.0f)},
        {"patch", vec4(48.0f), UiEdges(0.0f)},
        {"keycap", vec4(26.0f, 26.0f, 26.0f, 30.0f), UiEdges(13.0f, 5.0f, 13.0f, 11.0f)},
    }};
    return all[static_cast<size_t>(s)];
}

} // namespace

// --- InkLabel ------------------------------------------------------------------------------

InkLabel::InkLabel(FontRef f, std::string text, float size, vec4 colour) : UiLabel(std::move(text)), face(std::move(f)) {
    setFontSize(size).setColor(colour);
}

TextFormat InkLabel::format(UiContext& ctx) const {
    TextFormat f = textFormat(ctx, fontSize);
    if (face) f.font = f.bold = face;
    f.rich = rich;
    f.align = align;
    f.color = color;
    return f;
}

vec2 InkLabel::measureContent(UiContext& ctx, float maxWidth) {
    const bool limit = wrap && std::isfinite(maxWidth) && maxWidth > 0.0f;
    return layoutTextCached(text(), format(ctx), limit ? maxWidth : 0.0f).size;
}

void InkLabel::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiNode::draw(ctx, list, p);
    if (text().empty()) return;
    const UiEdges& pad = layout.padding;
    const vec2 room = glm::max(p.rect.size - pad.size() * p.scale, vec2(0.0f));
    const TextLayout& tl = layoutTextCached(text(), format(ctx), wrap ? room.x / p.scale + 0.5f : 0.0f);
    vec2 pos = p.rect.pos + vec2(pad.left, pad.top) * p.scale;
    const float slack = room.x - tl.size.x * p.scale;
    if (align == TextAlign::Center) pos.x += slack * 0.5f;
    else if (align == TextAlign::Right) pos.x += slack;
    list.text(tl, glm::round(pos), p.opacity, visibleBytes, p.scale);
}

// --- OrchardUi -----------------------------------------------------------------------------

void OrchardUi::load(Renderer& renderer) {
    m_renderer = &renderer;
    m_faces = {Font::load("fonts/Fraunces-Regular.ttf"), Font::load("fonts/Fraunces-SemiBold.ttf"),
               Font::load("fonts/Fraunces-Title.ttf"),   Font::load("fonts/Fraunces-Italic.ttf"),
               Font::load("fonts/Kalam-Regular.ttf"),    Font::load("fonts/Caveat-SemiBold.ttf")};
}

UiTheme OrchardUi::theme(SoundRef hover, SoundRef click) const {
    UiTheme t = UiTheme::dark();
    t.font = m_faces[static_cast<size_t>(Hand::Print)];
    t.bold = m_faces[static_cast<size_t>(Hand::Bold)];
    t.accent = color::hex(0xb87333, 1.0f);
    t.focusRing = color::hex(0xe2a72e, 1.0f);
    t.button.hoverSound = std::move(hover);
    t.button.clickSound = std::move(click);
    // The almanac's scroll bar: a brown pencil line on the page.
    for (UiVisual* v : {&t.scroll.normal, &t.scroll.hover, &t.scroll.pressed, &t.scroll.focused, &t.scroll.disabled}) {
        v->background = vec4(0.0f);
        v->borderWidth = 0.0f;
        v->accent = color::hex(0x8a6a44, 0.55f);
    }
    // Settings: a line of pencil filled in copper with an apple to drag, and leaf-green switches.
    for (UiVisual* v : {&t.slider.normal, &t.slider.hover, &t.slider.pressed, &t.slider.focused, &t.slider.disabled}) {
        v->background = color::hex(0x8a6a44, 0.35f);
        v->accent = color::hex(0xb87333, 1.0f);
        v->text = color::hex(0xa8312a, 1.0f);
    }
    for (UiVisual* v : {&t.toggle.normal, &t.toggle.hover, &t.toggle.pressed, &t.toggle.focused, &t.toggle.disabled}) {
        v->background = vec4(0.0f);
        v->border = color::hex(0xb39a78, 1.0f);
        v->accent = color::hex(0x6f8a4a, 1.0f);
        v->text = ink::kInk;
    }
    t.toggle.fontSize = 23.0f;
    return t;
}

TextureRef OrchardUi::picture(const std::string& name) {
    TextureRef& t = m_pictures[name];
    if (!t) t = m_renderer->loadTexture("ui/" + name + ".png");
    return t;
}

void OrchardUi::dress(UiNode& n, Skin skin) {
    const Material& m = material(skin);
    n.style.image = picture(m.picture);
    n.style.imageSlice = m.slice;
    n.style.imageScale = kArtScale;
    n.style.shadowColor = vec4(0.0f); // painted into the picture
    for (UiVisual* v : {&n.style.normal, &n.style.hover, &n.style.pressed, &n.style.focused, &n.style.disabled}) {
        v->background = vec4(1.0f);
        v->borderWidth = 0.0f;
    }
    n.setPadding(m.padding);
}

InkLabel& OrchardUi::write(UiNode& parent, Hand hand, std::string text, float size, vec4 colour) {
    return parent.add<InkLabel>(m_faces[static_cast<size_t>(hand)], std::move(text), size, colour);
}

UiImage& OrchardUi::draw(UiNode& parent, const std::string& name, vec2 size) {
    UiImage& im = parent.add<UiImage>(picture(name));
    im.setSize(px(size.x), px(size.y));
    return im;
}

UiNode& OrchardUi::key(UiNode& parent, const std::string& name) {
    UiNode& cap = parent.add<UiNode>();
    dress(cap, Skin::KeyCap);
    cap.setAlign(UiAlign::Center);
    cap.layout.minSize.x = 40.0f;
    write(cap, Hand::Bold, name, 20.0f).wrap = false;
    return cap;
}

UiButton& OrchardUi::button(UiNode& parent, const std::string& text) {
    UiButton& b = parent.add<UiButton>(text);
    dress(b, Skin::Wood);
    UiStyle& s = b.style;
    s.fontSize = 30.0f;
    s.bold = true;
    s.transition = 0.12f;
    for (UiVisual* v : {&s.normal, &s.hover, &s.pressed, &s.focused, &s.disabled}) {
        v->background = vec4(1.0f, 0.97f, 0.93f, 1.0f);
        v->text = ink::kCream;
        v->scale = 1.0f;
        v->offset = vec2(0.0f);
    }
    s.normal.background = vec4(0.86f, 0.82f, 0.78f, 1.0f);
    s.hover.scale = s.focused.scale = 1.04f;
    s.pressed.scale = 0.98f;
    s.pressed.offset = vec2(0.0f, 2.0f);
    b.focusRing = false; // the button grows and lightens instead
    return b;
}

} // namespace ho
