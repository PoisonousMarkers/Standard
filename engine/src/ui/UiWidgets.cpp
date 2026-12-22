#include "ui/UiWidgets.h"
#include "ui/UiContext.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sd {

namespace {

vec4 faded(vec4 c, float opacity) { return {c.r, c.g, c.b, c.a * opacity}; }

UiRect inset(const UiRect& r, const UiEdges& e, float s) {
    return {r.pos + vec2(e.left, e.top) * s, glm::max(r.size - e.size() * s, vec2(0.0f))};
}

// Draws text centred vertically in a box, aligned horizontally.
void drawTextIn(UiDrawList& list, const TextLayout& layout, const UiRect& box, float s, float opacity, TextAlign align,
                bool centerY = true) {
    vec2 pos = box.pos;
    const vec2 size = layout.size * s;
    if (align == TextAlign::Center) pos.x += (box.size.x - size.x) * 0.5f;
    else if (align == TextAlign::Right) pos.x += box.size.x - size.x;
    if (centerY) pos.y += (box.size.y - size.y) * 0.5f;
    list.text(layout, glm::round(pos), opacity, static_cast<size_t>(-1), s);
}

} // namespace

// --- Panel ---------------------------------------------------------------------

UiPanel::UiPanel() { setBlocksInput(true); }

void UiPanel::applyTheme(const UiTheme& theme) { style = theme.panel; }

// --- Label ---------------------------------------------------------------------

UiLabel::UiLabel(std::string text) { m_text = std::move(text); }

void UiLabel::setText(std::string t) { m_text = std::move(t); }

void UiLabel::applyTheme(const UiTheme& theme) { style = theme.label; }

vec2 UiLabel::measureContent(UiContext& ctx, float maxWidth) {
    TextFormat f = textFormat(ctx, fontSize);
    if (bold) f.font = ctx.boldFont();
    f.rich = rich;
    f.align = align;
    const bool limit = wrap && std::isfinite(maxWidth) && maxWidth > 0.0f;
    return layoutTextCached(m_text, f, limit ? maxWidth : 0.0f).size;
}

void UiLabel::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiNode::draw(ctx, list, p);
    if (m_text.empty()) return;
    const float s = p.scale;
    const UiRect inner = inset(p.rect, layout.padding, s);
    TextFormat f = textFormat(ctx, fontSize);
    if (bold) f.font = ctx.boldFont();
    f.rich = rich;
    f.align = align;
    if (color.a > 0.0f) f.color = color;
    const TextLayout& tl = layoutTextCached(m_text, f, wrap ? inner.size.x / s + 0.5f : 0.0f);
    vec2 pos = inner.pos;
    const vec2 size = tl.size * s;
    if (align == TextAlign::Center) pos.x += (inner.size.x - size.x) * 0.5f;
    else if (align == TextAlign::Right) pos.x += inner.size.x - size.x;
    if (centerVertically) pos.y += (inner.size.y - size.y) * 0.5f;
    list.text(tl, glm::round(pos), p.opacity, visibleBytes, s);
}

// --- Image ---------------------------------------------------------------------

UiImage::UiImage(TextureRef tex) : texture(std::move(tex)) {}

void UiImage::applyTheme(const UiTheme& theme) { style = theme.image; }

vec2 UiImage::measureContent(UiContext& ctx, float maxWidth) {
    (void)ctx;
    (void)maxWidth;
    if (!texture) return vec2(64.0f);
    return vec2(static_cast<float>(texture->width()), static_cast<float>(texture->height()));
}

void UiImage::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    (void)ctx;
    const float s = p.scale;
    UiRect r = inset(p.rect, layout.padding, s);
    const vec4 c = faded(tint * p.visual.background, p.opacity);
    if (style.shadowColor.a > 0.0f)
        list.shadow(r.pos + style.shadowOffset * s, r.size, faded(style.shadowColor, p.opacity), style.radius * s,
                    style.shadowBlur * s);
    if (nineSlice && texture) {
        list.nineSlice(texture.get(), r.pos, r.size, style.imageSlice, c, style.imageScale * s);
        return;
    }
    if (preserveAspect && texture && texture->height() > 0) {
        const float aspect = static_cast<float>(texture->width()) / static_cast<float>(texture->height()) *
                             std::fabs((uv1.x - uv0.x) / std::max(std::fabs(uv1.y - uv0.y), 1e-6f));
        vec2 size = r.size;
        if (size.x / std::max(size.y, 1e-6f) > aspect) size.x = size.y * aspect;
        else size.y = size.x / aspect;
        r.pos += (r.size - size) * 0.5f;
        r.size = size;
    }
    list.image(texture.get(), r.pos, r.size, c, uv0, uv1, style.radius * s);
}

// --- Button --------------------------------------------------------------------

UiButton::UiButton(std::string text) {
    m_text = std::move(text);
    setFocusable(true);
    setBlocksInput(true);
    layout.padding = UiEdges(32.0f, 14.0f);
}

void UiButton::applyTheme(const UiTheme& theme) { style = theme.button; }

vec2 UiButton::measureContent(UiContext& ctx, float maxWidth) {
    (void)maxWidth;
    return layoutTextCached(m_text, textFormat(ctx)).size;
}

TextFormat UiButton::textFormat(UiContext& ctx) const {
    TextFormat f = UiNode::textFormat(ctx);
    f.align = TextAlign::Center; // every line centred, not just the block ("Buy x10\n1.2K")
    return f;
}

void UiButton::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiNode::draw(ctx, list, p);
    if (m_text.empty()) return;
    drawTextIn(list, layoutTextCached(m_text, textFormat(ctx)), inset(p.rect, layout.padding, p.scale), p.scale, p.opacity,
               TextAlign::Center);
}

// --- Toggle --------------------------------------------------------------------

namespace {
constexpr vec2 kTrack{64.0f, 34.0f};
}

UiToggle::UiToggle(std::string text, bool on) : m_on(on), m_knob(on ? 1.0f : 0.0f) {
    m_text = std::move(text);
    setFocusable(true);
    setBlocksInput(true);
    layout.padding = UiEdges(12.0f, 8.0f);
}

void UiToggle::applyTheme(const UiTheme& theme) { style = theme.toggle; }

void UiToggle::setOn(bool on, bool notify) {
    if (m_on == on) return;
    m_on = on;
    if (notify) fireChange(value());
}

void UiToggle::activate(UiContext& ctx) {
    (void)ctx;
    playClick();
    setOn(!m_on, true);
    if (m_onClick) {
        auto fn = m_onClick;
        fn();
    }
}

void UiToggle::update(UiContext& ctx, float dt) {
    UiNode::update(ctx, dt);
    const float target = m_on ? 1.0f : 0.0f;
    m_knob += (target - m_knob) * (1.0f - std::exp(-dt * 18.0f));
    if (std::fabs(target - m_knob) < 0.001f) m_knob = target;
}

vec2 UiToggle::measureContent(UiContext& ctx, float maxWidth) {
    (void)maxWidth;
    const vec2 t = m_text.empty() ? vec2(0.0f) : layoutTextCached(m_text, textFormat(ctx)).size;
    return {t.x + (t.x > 0.0f ? 24.0f : 0.0f) + kTrack.x, std::max(t.y, kTrack.y)};
}

void UiToggle::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiNode::draw(ctx, list, p);
    const float s = p.scale;
    const UiRect inner = inset(p.rect, layout.padding, s);
    const UiVisual& v = p.visual;
    if (!m_text.empty())
        drawTextIn(list, layoutTextCached(m_text, textFormat(ctx)), inner, s, p.opacity, TextAlign::Left);
    const vec2 track = kTrack * s;
    const vec2 tp(inner.max().x - track.x, inner.pos.y + (inner.size.y - track.y) * 0.5f);
    const vec4 trackColor = glm::mix(v.border, v.accent, m_knob);
    list.rect(tp, track, faded(trackColor, p.opacity), track.y * 0.5f);
    const float knob = track.y - 8.0f * s;
    const vec2 kp(tp.x + 4.0f * s + (track.x - knob - 8.0f * s) * m_knob, tp.y + 4.0f * s);
    list.shadow(kp + vec2(0.0f, 1.5f * s), vec2(knob), faded(vec4(0, 0, 0, 0.35f), p.opacity), knob * 0.5f, 3.0f * s);
    list.rect(kp, vec2(knob), faded(v.text, p.opacity), knob * 0.5f);
}

// --- Slider --------------------------------------------------------------------

UiSlider::UiSlider(float mn, float mx, float v, float st) : min(mn), max(mx), step(st) {
    setFocusable(true);
    setBlocksInput(true);
    layout.padding = UiEdges(14.0f, 6.0f);
    setValue(v);
}

void UiSlider::applyTheme(const UiTheme& theme) { style = theme.slider; }

void UiSlider::setValue(float v) {
    const float lo = std::min(min, max), hi = std::max(min, max);
    v = std::clamp(v, lo, hi);
    if (step > 0.0f) v = std::clamp(min + std::round((v - min) / step) * step, lo, hi);
    m_value = v;
}

void UiSlider::userSet(float v) {
    const float old = m_value;
    setValue(v);
    if (m_value != old) fireChange(m_value);
}

std::string UiSlider::valueText() const {
    char buf[32];
    if (decimals == 0 && min == 0.0f && max == 1.0f)
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::lround(m_value * 100.0f)));
    else
        std::snprintf(buf, sizeof(buf), "%.*f", std::clamp(decimals, 0, 6), static_cast<double>(m_value));
    return buf;
}

UiRect UiSlider::trackRect() const {
    const float s = m_screenScale;
    UiRect r = inset(m_screen, layout.padding, s);
    // Room for the knob at both ends, and for the value text on the right.
    r.pos.x += 13.0f * s;
    r.size.x -= 26.0f * s + (showValue ? 76.0f * s : 0.0f);
    r.size.x = std::max(r.size.x, 0.0f);
    return r;
}

vec2 UiSlider::measureContent(UiContext& ctx, float maxWidth) {
    (void)ctx;
    (void)maxWidth;
    return {showValue ? 380.0f : 300.0f, 32.0f};
}

float UiSlider::valueAt(float pixelX) const {
    const UiRect t = trackRect();
    const float u = t.size.x > 0.0f ? std::clamp((pixelX - t.pos.x) / t.size.x, 0.0f, 1.0f) : 0.0f;
    return min + (max - min) * u;
}

void UiSlider::pointerDown(UiContext& ctx, vec2 pixel) {
    (void)ctx;
    userSet(valueAt(pixel.x));
}

void UiSlider::pointerDrag(UiContext& ctx, vec2 pixel) {
    (void)ctx;
    userSet(valueAt(pixel.x));
}

void UiSlider::pointerUp(UiContext& ctx, vec2 pixel, bool inside) {
    (void)ctx;
    (void)pixel;
    if (inside) playClick();
}

bool UiSlider::navigate(UiContext& ctx, int dx, int dy) {
    (void)ctx;
    (void)dy;
    if (dx == 0) return false;
    const float st = step > 0.0f ? step : (max - min) * 0.05f;
    userSet(m_value + st * static_cast<float>(dx));
    return true;
}

void UiSlider::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    const float s = p.scale;
    const UiVisual& v = p.visual;
    const UiRect t = trackRect();
    const float h = 8.0f * s;
    const float y = t.pos.y + (t.size.y - h) * 0.5f;
    const float u = max != min ? std::clamp((m_value - min) / (max - min), 0.0f, 1.0f) : 0.0f;
    list.rect({t.pos.x, y}, {t.size.x, h}, faded(v.background, p.opacity), h * 0.5f);
    list.rect({t.pos.x, y}, {t.size.x * u, h}, faded(v.accent, p.opacity), h * 0.5f);
    const float knob = (focused() && ctx.focusVisible() ? 30.0f : 26.0f) * s;
    const vec2 kp(t.pos.x + t.size.x * u - knob * 0.5f, t.pos.y + (t.size.y - knob) * 0.5f);
    list.shadow(kp + vec2(0.0f, 2.0f * s), vec2(knob), faded(vec4(0, 0, 0, 0.4f), p.opacity), knob * 0.5f, 4.0f * s);
    list.rect(kp, vec2(knob), faded(v.text, p.opacity), knob * 0.5f, focused() ? 3.0f * s : 0.0f,
              faded(v.accent, p.opacity));
    if (showValue) {
        const UiRect inner = inset(p.rect, layout.padding, s);
        const UiRect box{{t.max().x, inner.pos.y}, {inner.max().x - t.max().x, inner.size.y}};
        drawTextIn(list, layoutTextCached(valueText(), textFormat(ctx)), box, s, p.opacity, TextAlign::Right);
    }
}

// --- Progress bar --------------------------------------------------------------

UiProgressBar::UiProgressBar(float v) { setValue(v); }

void UiProgressBar::applyTheme(const UiTheme& theme) { style = theme.progress; }

void UiProgressBar::setValue(float v) { m_value = std::clamp(v, 0.0f, 1.0f); }

void UiProgressBar::update(UiContext& ctx, float dt) {
    UiNode::update(ctx, dt);
    if (m_shown < 0.0f || smoothing <= 0.0f) m_shown = m_value;
    else m_shown += (m_value - m_shown) * (1.0f - std::exp(-dt * smoothing));
}

vec2 UiProgressBar::measureContent(UiContext& ctx, float maxWidth) {
    (void)ctx;
    (void)maxWidth;
    return {300.0f, 24.0f};
}

void UiProgressBar::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiNode::draw(ctx, list, p);
    const float s = p.scale;
    const UiVisual& v = p.visual;
    const float shown = m_shown < 0.0f ? m_value : m_shown;
    const float in = std::max(v.borderWidth, 0.0f) * s + 2.0f * s;
    const UiRect r{p.rect.pos + vec2(in), glm::max(p.rect.size - vec2(2.0f * in), vec2(0.0f))};
    const vec4 fillC = fillColor.a > 0.0f ? fillColor : v.accent;
    if (shown > 0.0f) {
        const float w = r.size.x * shown;
        const float radius = std::max(style.radius * s - in, 0.0f);
        list.rect(r.pos, {std::max(w, std::min(radius * 2.0f, r.size.x)), r.size.y}, faded(fillC, p.opacity), radius);
        // Gloss on the upper half.
        list.rect(r.pos, {std::max(w, std::min(radius * 2.0f, r.size.x)), r.size.y * 0.45f},
                  faded(vec4(1, 1, 1, 0.12f), p.opacity), radius);
    }
    if (showText) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(std::lround(m_value * 100.0f)));
        const std::string label = m_text.empty() ? std::string(buf) : m_text;
        drawTextIn(list, layoutTextCached(label, textFormat(ctx)), p.rect, s, p.opacity, TextAlign::Center);
    }
}

// --- Scroll view ---------------------------------------------------------------

UiScrollView::UiScrollView() {
    setBlocksInput(true);
    layout.padding = UiEdges(8.0f);
    layout.gap = 6.0f;
}

void UiScrollView::applyTheme(const UiTheme& theme) { style = theme.scroll; }

float UiScrollView::maxScroll() const {
    const bool rowDir = layout.direction == UiDirection::Row;
    const float inner = rowDir ? m_rect.size.x - layout.padding.size().x : m_rect.size.y - layout.padding.size().y;
    const float content = rowDir ? m_contentSize.x : m_contentSize.y;
    return std::max(0.0f, content - inner);
}

void UiScrollView::setScroll(float s) { m_scroll = std::clamp(s, 0.0f, maxScroll()); }

vec2 UiScrollView::scrollOffset() const {
    return layout.direction == UiDirection::Row ? vec2(-m_scroll, 0.0f) : vec2(0.0f, -m_scroll);
}

void UiScrollView::scrollIntoView(const UiNode& child) {
    const bool rowDir = layout.direction == UiDirection::Row;
    const UiRect& c = child.rect();
    const float lo = rowDir ? m_rect.pos.x + layout.padding.left : m_rect.pos.y + layout.padding.top;
    const float hi = rowDir ? m_rect.max().x - layout.padding.right : m_rect.max().y - layout.padding.bottom;
    const float c0 = rowDir ? c.pos.x : c.pos.y;
    const float c1 = rowDir ? c.max().x : c.max().y;
    if (c0 < lo) m_scroll -= lo - c0;
    else if (c1 > hi) m_scroll += c1 - hi;
    setScroll(m_scroll);
}

void UiScrollView::update(UiContext& ctx, float dt) {
    UiNode::update(ctx, dt);
    setScroll(m_scroll); // content may have shrunk
}

void UiScrollView::drawOver(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    (void)ctx;
    const float ms = maxScroll();
    if (ms <= 0.0f || layout.direction == UiDirection::Row) return;
    const float s = p.scale;
    const float viewH = m_rect.size.y - layout.padding.size().y;
    const float contentH = m_contentSize.y;
    const float trackH = p.rect.size.y - 12.0f * s;
    const float thumbH = std::max(trackH * viewH / std::max(contentH, 1.0f), 24.0f * s);
    const float y = p.rect.pos.y + 6.0f * s + (trackH - thumbH) * (m_scroll / ms);
    list.rect({p.rect.max().x - 9.0f * s, y}, {5.0f * s, thumbH}, faded(p.visual.accent, p.opacity), 2.5f * s);
}

// --- Text input ----------------------------------------------------------------

UiTextInput::UiTextInput(std::string text, std::string ph) : placeholder(std::move(ph)) {
    m_text = std::move(text);
    setFocusable(true);
    setBlocksInput(true);
    layout.padding = UiEdges(16.0f, 10.0f);
}

void UiTextInput::applyTheme(const UiTheme& theme) { style = theme.input; }

bool UiTextInput::editing() const { return focused(); }

void UiTextInput::activate(UiContext& ctx) {
    (void)ctx;
    if (m_onSubmit) {
        auto fn = m_onSubmit;
        fn(m_text);
    }
}

void UiTextInput::typeText(std::string_view utf8) {
    for (size_t i = 0; i < utf8.size();) {
        const size_t start = i;
        const u32 cp = decodeUtf8(utf8, i);
        if (cp < 32 || cp == 127) continue;
        if (utf8Length(m_text) >= maxLength) break;
        m_text.append(utf8.substr(start, i - start));
    }
    m_blink = 0.0f;
}

void UiTextInput::backspace() {
    if (m_text.empty()) return;
    m_text.erase(utf8Prev(m_text, m_text.size()));
    m_blink = 0.0f;
}

void UiTextInput::update(UiContext& ctx, float dt) {
    UiNode::update(ctx, dt);
    m_blink += dt;
}

vec2 UiTextInput::measureContent(UiContext& ctx, float maxWidth) {
    (void)maxWidth;
    TextFormat f = textFormat(ctx);
    return {320.0f, f.font ? f.font->lineHeight(f.size) : f.size * 1.25f};
}

void UiTextInput::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiPaint pp = p;
    if (editing()) pp.visual = style.focused; // the field shows it is active even with the mouse
    UiNode::draw(ctx, list, pp);
    const float s = p.scale;
    const UiRect inner = inset(p.rect, layout.padding, s);
    TextFormat f = textFormat(ctx);
    f.rich = false;
    const bool empty = m_text.empty();
    if (empty) f.color = vec4(vec3(f.color), f.color.a * 0.4f);
    const TextLayout tl = layoutText(empty ? placeholder : m_text, f);
    list.pushClip(inner.pos - vec2(2.0f * s, 0.0f), inner.size + vec2(4.0f * s, 0.0f));
    // Keep the end of long text (where the caret is) in view.
    const float textW = empty ? 0.0f : tl.size.x * s;
    const float shift = std::max(0.0f, textW + 4.0f * s - inner.size.x);
    UiRect box = inner;
    box.pos.x -= shift;
    box.size.x += shift;
    drawTextIn(list, tl, box, s, p.opacity, TextAlign::Left);
    if (editing() && std::fmod(m_blink, 1.0f) < 0.55f) {
        const float h = (f.font ? f.font->lineHeight(f.size) : f.size) * s;
        list.rect({box.pos.x + textW + 1.0f * s, inner.pos.y + (inner.size.y - h) * 0.5f}, {2.0f * s, h},
                  faded(style.focused.accent, p.opacity));
    }
    list.popClip();
}

// --- Dropdown ------------------------------------------------------------------

UiDropdown::UiDropdown(std::vector<std::string> opts, int sel) : options(std::move(opts)) {
    setFocusable(true);
    setBlocksInput(true);
    layout.padding = UiEdges(18.0f, 10.0f);
    select(sel);
}

void UiDropdown::applyTheme(const UiTheme& theme) { style = theme.dropdown; }

void UiDropdown::select(int index, bool notify) {
    if (options.empty()) {
        m_selected = 0;
        return;
    }
    index = std::clamp(index, 0, static_cast<int>(options.size()) - 1);
    const bool changed = index != m_selected;
    m_selected = index;
    if (notify && changed) fireChange(static_cast<float>(index));
}

const std::string& UiDropdown::text() const {
    static const std::string none;
    if (options.empty()) return none;
    return options[static_cast<size_t>(std::clamp(m_selected, 0, static_cast<int>(options.size()) - 1))];
}

vec2 UiDropdown::measureContent(UiContext& ctx, float maxWidth) {
    (void)maxWidth;
    vec2 size(0.0f);
    for (const std::string& o : options) size = glm::max(size, layoutText(o, textFormat(ctx)).size);
    if (options.empty()) size.y = layoutText(" ", textFormat(ctx)).size.y;
    return {size.x + 44.0f, size.y};
}

void UiDropdown::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiNode::draw(ctx, list, p);
    const float s = p.scale;
    UiRect inner = inset(p.rect, layout.padding, s);
    // Chevron.
    const vec2 c(inner.max().x - 10.0f * s, inner.center().y + (m_open ? -2.0f : 2.0f) * s);
    const float d = (m_open ? -1.0f : 1.0f) * 6.0f * s;
    const vec4 col = faded(p.visual.text, p.opacity);
    list.line(c + vec2(-7.0f * s, -d * 0.5f), c + vec2(0.0f, d * 0.5f), col, 2.5f * s);
    list.line(c + vec2(7.0f * s, -d * 0.5f), c + vec2(0.0f, d * 0.5f), col, 2.5f * s);
    inner.size.x -= 30.0f * s;
    drawTextIn(list, layoutTextCached(text(), textFormat(ctx)), inner, s, p.opacity, TextAlign::Left);
}

void UiDropdown::activate(UiContext& ctx) {
    playClick();
    if (m_open) {
        ctx.closePopup();
        return;
    }
    auto list = std::make_unique<UiScrollView>();
    UiScrollView& sv = *list;
    UiStyle st = ctx.theme().panel;
    st.radius = 12.0f;
    st.shadowColor = vec4(0, 0, 0, 0.5f);
    st.shadowBlur = 16.0f;
    sv.setStyle(st);
    sv.layout.padding = UiEdges(6.0f);
    sv.layout.gap = 2.0f;
    m_open = true;
    ctx.openPopup(*this, std::move(list)); // attached (and themed) before the items are added
    UiNode* focus = nullptr;
    for (size_t i = 0; i < options.size(); ++i) {
        auto& item = sv.add<UiButton>(options[i]);
        item.setStyle(ctx.theme().listItem);
        item.layout.padding = UiEdges(14.0f, 8.0f);
        const int index = static_cast<int>(i);
        item.onClick([this, index, &ctx] {
            select(index, true);
            ctx.closePopup();
            ctx.setFocus(this);
        });
        if (index == m_selected) focus = &item;
    }
    if (focus) ctx.setFocus(focus);
}

// --- Dialogue box --------------------------------------------------------------

UiDialogueBox::UiDialogueBox() {
    setFocusable(true);
    focusRing = false; // it is the only thing to press: the "continue" marker shows that
    anchorTo(anchor::Bottom, vec2(0.0f, -48.0f));
    layout.width = percent(64.0f);
    layout.minSize = vec2(0.0f, 200.0f);
    layout.padding = UiEdges(40.0f, 28.0f);
    layout.gap = 12.0f;
    m_speaker = &add<UiLabel>();
    m_speaker->fontSize = 30.0f;
    m_speaker->bold = true;
    m_body = &add<UiLabel>();
    m_body->fontSize = 30.0f;
    m_choices = &add<UiNode>();
    m_choices->layout.gap = 8.0f;
    m_choices->layout.margin = UiEdges(0.0f, 8.0f, 0.0f, 0.0f);
    m_choices->layout.align = UiAlign::Start;
}

void UiDialogueBox::say(std::string speaker, std::string text, std::vector<std::string> choices) {
    m_speaker->setText(std::move(speaker));
    m_speaker->setVisible(!m_speaker->text().empty());
    m_typewriter.start(stripRichText(text));
    m_body->setText(std::move(text));
    m_body->visibleBytes = 0;
    m_choices->clearChildren();
    m_pendingChoices = std::move(choices);
    m_choicesShown = false;
    m_arrow = 0.0f;
    if (UiContext* ctx = context()) ctx->setFocus(this);
}

void UiDialogueBox::choose(int i) {
    if (!m_onChoice) return;
    auto fn = m_onChoice; // the handler usually calls say() again
    fn(i);
}

void UiDialogueBox::activate(UiContext& ctx) {
    (void)ctx;
    if (typing()) {
        skip();
        return;
    }
    if (m_pendingChoices.empty()) {
        playClick();
        choose(-1);
    }
}

void UiDialogueBox::update(UiContext& ctx, float dt) {
    UiPanel::update(ctx, dt);
    if (m_speaker->color.a <= 0.0f) m_speaker->color = ctx.theme().accent;
    m_typewriter.update(dt);
    m_body->visibleBytes = m_typewriter.done() ? static_cast<size_t>(-1) : m_typewriter.visibleChars();
    m_arrow += dt;
    if (m_typewriter.done() && !m_pendingChoices.empty() && !m_choicesShown) {
        m_choicesShown = true;
        UiNode* first = nullptr;
        for (size_t i = 0; i < m_pendingChoices.size(); ++i) {
            auto& b = m_choices->add<UiButton>(m_pendingChoices[i]);
            b.setStyle(ctx.theme().listItem);
            b.style.fontSize = 28.0f;
            b.style.focused.background = vec4(vec3(ctx.theme().accent), 0.35f);
            b.layout.padding = UiEdges(18.0f, 8.0f);
            const int index = static_cast<int>(i);
            b.onClick([this, index] { choose(index); });
            b.show(UiTransition::SlideLeft, 0.18f + 0.05f * static_cast<float>(i));
            if (!first) first = &b;
        }
        if (first && (focused() || !ctx.focused())) ctx.setFocus(first);
    }
}

void UiDialogueBox::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiPanel::draw(ctx, list, p);
    if (typing() || !m_pendingChoices.empty()) return;
    // "Continue" marker, bobbing in the bottom-right corner.
    const float s = p.scale;
    const float bob = std::sin(m_arrow * 5.0f) * 3.0f * s;
    const vec2 c(p.rect.max().x - 30.0f * s, p.rect.max().y - 26.0f * s + bob);
    const vec4 col = faded(ctx.theme().accent, p.opacity);
    list.line(c + vec2(-8.0f * s, -5.0f * s), c + vec2(0.0f, 3.0f * s), col, 3.0f * s);
    list.line(c + vec2(8.0f * s, -5.0f * s), c + vec2(0.0f, 3.0f * s), col, 3.0f * s);
}

} // namespace sd
