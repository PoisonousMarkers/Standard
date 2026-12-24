#include "ui/UiNode.h"
#include "ui/UiContext.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace sd {

namespace {
std::atomic<u32> g_nextHandle{1};
} // namespace

UiNode::UiNode() : m_handle(g_nextHandle.fetch_add(1)) {}

UiNode::~UiNode() {
    // Children first, while this node is still registered as their parent.
    m_children.clear();
    if (m_ctx) m_ctx->unregisterNode(*this);
}

UiNode& UiNode::setId(std::string id) {
    m_id = std::move(id);
    return *this;
}

void UiNode::attach(std::unique_ptr<UiNode> child) {
    if (!child) return;
    child->m_parent = this;
    UiNode* raw = child.get();
    m_children.push_back(std::move(child));
    if (m_ctx) raw->setContext(m_ctx);
}

void UiNode::setContext(UiContext* ctx) {
    if (m_ctx != ctx) {
        if (m_ctx) m_ctx->unregisterNode(*this);
        m_ctx = ctx;
        if (m_ctx) m_ctx->registerNode(*this);
    }
    if (m_ctx && !m_themed) {
        m_themed = true;
        applyTheme(m_ctx->theme());
    }
    for (auto& c : m_children) c->setContext(ctx);
}

std::unique_ptr<UiNode> UiNode::detach() {
    if (!m_parent) return nullptr;
    auto& sib = m_parent->m_children;
    for (auto it = sib.begin(); it != sib.end(); ++it) {
        if (it->get() == this) {
            std::unique_ptr<UiNode> self = std::move(*it);
            sib.erase(it);
            m_parent = nullptr;
            return self;
        }
    }
    return nullptr;
}

UiNode& UiNode::adopt(std::unique_ptr<UiNode> child) {
    attach(std::move(child));
    return *this;
}

UiNode& UiNode::adopt(UiNode& node) {
    if (&node == this || node.m_parent == this) return *this;
    for (UiNode* p = m_parent; p; p = p->m_parent)
        if (p == &node) return *this; // can't adopt an ancestor
    if (auto owned = node.detach()) attach(std::move(owned));
    return *this;
}

void UiNode::remove() { m_removed = true; }

void UiNode::clearChildren() {
    for (auto& c : m_children) c->remove();
}

UiNode* UiNode::find(std::string_view id) {
    if (m_removed) return nullptr;
    if (m_id == id) return this;
    for (auto& c : m_children)
        if (UiNode* n = c->find(id)) return n;
    return nullptr;
}

size_t UiNode::indexInParent() const {
    if (!m_parent) return 0;
    const auto& sib = m_parent->m_children;
    for (size_t i = 0; i < sib.size(); ++i)
        if (sib[i].get() == this) return i;
    return 0;
}

void UiNode::setIndexInParent(size_t index) {
    if (!m_parent) return;
    auto& sib = m_parent->m_children;
    const size_t from = indexInParent();
    index = std::min(index, sib.size() - 1);
    if (from == index) return;
    std::unique_ptr<UiNode> self = std::move(sib[from]);
    sib.erase(sib.begin() + static_cast<std::ptrdiff_t>(from));
    sib.insert(sib.begin() + static_cast<std::ptrdiff_t>(index), std::move(self));
}

// --- Fluent helpers ---

UiNode& UiNode::setSize(UiSize w, UiSize h) {
    layout.width = w;
    layout.height = h;
    return *this;
}
UiNode& UiNode::setWidth(UiSize w) {
    layout.width = w;
    return *this;
}
UiNode& UiNode::setHeight(UiSize h) {
    layout.height = h;
    return *this;
}
UiNode& UiNode::setPadding(UiEdges e) {
    layout.padding = e;
    return *this;
}
UiNode& UiNode::setMargin(UiEdges e) {
    layout.margin = e;
    return *this;
}
UiNode& UiNode::setGap(float gap) {
    layout.gap = gap;
    return *this;
}
UiNode& UiNode::row() {
    layout.direction = UiDirection::Row;
    return *this;
}
UiNode& UiNode::column() {
    layout.direction = UiDirection::Column;
    return *this;
}
UiNode& UiNode::setAlign(UiAlign a) {
    layout.align = a;
    return *this;
}
UiNode& UiNode::setJustify(UiJustify j) {
    layout.justify = j;
    return *this;
}
UiNode& UiNode::setWrap(bool on) {
    layout.wrap = on;
    return *this;
}
UiNode& UiNode::anchorTo(vec2 anchorPoint, vec2 offset) { return anchorTo(anchorPoint, offset, anchorPoint); }
UiNode& UiNode::anchorTo(vec2 anchorPoint, vec2 offset, vec2 pivot) {
    layout.absolute = true;
    layout.anchor = anchorPoint;
    layout.offset = offset;
    layout.pivot = pivot;
    return *this;
}
UiNode& UiNode::setStyle(const UiStyle& s) {
    style = s;
    m_themed = true;
    return *this;
}
void UiNode::restyle(const UiTheme& theme) {
    applyTheme(theme);
    m_themed = true;
}
UiNode& UiNode::setTooltip(std::string text) {
    m_tooltip = std::move(text);
    return *this;
}
UiNode& UiNode::setVisible(bool v) {
    m_visible = v;
    if (v) m_hiding = false;
    return *this;
}
UiNode& UiNode::setEnabled(bool e) {
    m_enabled = e;
    return *this;
}
UiNode& UiNode::setFocusable(bool f) {
    m_focusable = f;
    return *this;
}
UiNode& UiNode::setModal(bool m) {
    m_modal = m;
    return *this;
}
UiNode& UiNode::setBlocksInput(bool b) {
    m_blocksInput = b;
    return *this;
}

bool UiNode::enabled() const {
    for (const UiNode* n = this; n; n = n->m_parent)
        if (!n->m_enabled) return false;
    return true;
}

// --- Animation ---

namespace {
vec2 slideOffset(UiTransition t) {
    switch (t) {
    case UiTransition::SlideUp: return {0.0f, 60.0f};
    case UiTransition::SlideDown: return {0.0f, -60.0f};
    case UiTransition::SlideLeft: return {80.0f, 0.0f};
    case UiTransition::SlideRight: return {-80.0f, 0.0f};
    default: return {0.0f, 0.0f};
    }
}
} // namespace

void UiNode::show(UiTransition t, float seconds) {
    m_visible = true;
    m_hiding = false;
    if (m_ctx)
        for (TweenId id : m_tweens) m_ctx->tweens().cancel(id);
    m_tweens.clear();
    if (!m_ctx || t == UiTransition::None || seconds <= 0.0f) {
        opacity = 1.0f;
        translate = vec2(0.0f);
        scale = 1.0f;
        return;
    }
    Tweens& tw = m_ctx->tweens();
    opacity = 0.0f;
    translate = slideOffset(t);
    scale = t == UiTransition::Scale ? 0.92f : 1.0f;
    m_tweens.push_back(tw.to(opacity, 1.0f, seconds, ease::outCubic));
    if (translate != vec2(0.0f)) m_tweens.push_back(tw.to(translate, vec2(0.0f), seconds, ease::outCubic));
    if (scale != 1.0f) m_tweens.push_back(tw.to(scale, 1.0f, seconds, ease::outBack));
}

void UiNode::hide(UiTransition t, float seconds) {
    if (!m_visible || m_hiding) return;
    if (m_ctx)
        for (TweenId id : m_tweens) m_ctx->tweens().cancel(id);
    m_tweens.clear();
    if (!m_ctx || t == UiTransition::None || seconds <= 0.0f) {
        m_visible = false;
        return;
    }
    m_hiding = true;
    Tweens& tw = m_ctx->tweens();
    const vec2 off = slideOffset(t);
    if (off != vec2(0.0f)) m_tweens.push_back(tw.to(translate, off, seconds, ease::inCubic));
    if (t == UiTransition::Scale) m_tweens.push_back(tw.to(scale, 0.92f, seconds, ease::inCubic));
    m_tweens.push_back(tw.to(opacity, 0.0f, seconds, ease::inCubic).onComplete([this] {
        m_visible = false;
        m_hiding = false;
        opacity = 1.0f;
        translate = vec2(0.0f);
        scale = 1.0f;
    }));
}

// --- Events ---

UiNode& UiNode::onClick(std::function<void()> fn) {
    m_onClick = std::move(fn);
    return *this;
}
UiNode& UiNode::onChange(std::function<void(float)> fn) {
    m_onChange = std::move(fn);
    return *this;
}
UiNode& UiNode::onSubmit(std::function<void(const std::string&)> fn) {
    m_onSubmit = std::move(fn);
    return *this;
}
UiNode& UiNode::onBack(std::function<bool()> fn) {
    m_onBack = std::move(fn);
    return *this;
}
UiNode& UiNode::onFocus(std::function<void(bool)> fn) {
    m_onFocus = std::move(fn);
    return *this;
}

void UiNode::click() {
    if (!enabled()) return;
    if (m_ctx) {
        activate(*m_ctx);
    } else if (m_onClick) {
        auto fn = m_onClick; // the handler may replace itself
        fn();
    }
}

bool UiNode::hovered() const { return m_ctx && m_ctx->hovered() == this; }
bool UiNode::pressed() const { return m_ctx && m_ctx->captured() == this && m_ctx->hovered() == this; }
bool UiNode::focused() const { return m_ctx && m_ctx->focused() == this; }

// --- Widget hooks (defaults) ---

vec2 UiNode::measureContent(UiContext& ctx, float maxWidth) {
    (void)ctx;
    (void)maxWidth;
    return vec2(0.0f);
}

namespace {
vec4 faded(vec4 c, float opacity) { return {c.r, c.g, c.b, c.a * opacity}; }
} // namespace

void UiNode::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    (void)ctx;
    const UiVisual& v = p.visual;
    const float s = p.scale;
    const bool hasFill = v.background.a > 0.0f || (v.borderWidth > 0.0f && v.border.a > 0.0f);
    if (!hasFill && !style.image) return;
    if (style.shadowColor.a > 0.0f && v.background.a > 0.0f)
        list.shadow(p.rect.pos + style.shadowOffset * s, p.rect.size, faded(style.shadowColor, p.opacity * v.background.a),
                    style.radius * s, style.shadowBlur * s);
    if (style.image) {
        list.nineSlice(style.image.get(), p.rect.pos, p.rect.size, style.imageSlice, faded(v.background, p.opacity),
                       style.imageScale * s);
    } else {
        list.rect(p.rect.pos, p.rect.size, faded(v.background, p.opacity), style.radius * s, v.borderWidth * s,
                  faded(v.border, p.opacity));
    }
}

void UiNode::drawOver(UiContext& ctx, UiDrawList& list, const UiPaint& paint) {
    (void)ctx;
    (void)list;
    (void)paint;
}

void UiNode::update(UiContext& ctx, float dt) {
    (void)ctx;
    const UiVisual& target = targetVisual();
    if (!m_visualInit || style.transition <= 0.0f) {
        m_visual = target;
        m_visualInit = true;
        return;
    }
    const float k = 1.0f - std::exp(-dt * 4.0f / style.transition);
    m_visual = UiVisual::lerp(m_visual, target, k);
}

void UiNode::pointerUp(UiContext& ctx, vec2 pixel, bool inside) {
    (void)pixel;
    if (inside) activate(ctx);
}

void UiNode::activate(UiContext& ctx) {
    (void)ctx;
    if (!m_onClick) return;
    playClick();
    auto fn = m_onClick;
    fn();
}

void UiNode::applyTheme(const UiTheme& theme) { (void)theme; }

const UiVisual& UiNode::targetVisual() const {
    if (!enabled()) return style.disabled;
    if (pressed()) return style.pressed;
    if (focused() && m_ctx && m_ctx->focusVisible()) return style.focused;
    if (hovered() && interactive()) return style.hover;
    return style.normal;
}

void UiNode::fireChange(float v) {
    if (!m_onChange) return;
    auto fn = m_onChange;
    fn(v);
}

void UiNode::playClick() {
    if (m_ctx) m_ctx->playSound(style.clickSound, style.soundVolume);
}

const TextLayout& UiNode::layoutTextCached(std::string_view text, const TextFormat& f, float maxWidth) const {
    const u32 av = f.font ? f.font->atlasVersion() : 0;
    const u32 bv = f.bold ? f.bold->atlasVersion() : 0;
    auto same = [&](const TextCacheEntry& e) {
        return e.valid && e.maxWidth == maxWidth && e.atlasVersion == av && e.boldAtlasVersion == bv &&
               e.format.font == f.font && e.format.bold == f.bold && e.format.size == f.size &&
               e.format.color == f.color && e.format.align == f.align && e.format.lineSpacing == f.lineSpacing &&
               e.format.rich == f.rich && e.text == text;
    };
    for (const TextCacheEntry& e : m_textCache)
        if (same(e)) return e.layout;
    TextCacheEntry& e = m_textCache[m_textCacheNext];
    m_textCacheNext = static_cast<u8>((m_textCacheNext + 1) % std::size(m_textCache));
    e.layout = layoutText(text, f, maxWidth);
    // layoutText may rasterise new glyphs (bumping the atlas version): key on the version after.
    e.atlasVersion = f.font ? f.font->atlasVersion() : 0;
    e.boldAtlasVersion = f.bold ? f.bold->atlasVersion() : 0;
    e.text.assign(text);
    e.format = f;
    e.maxWidth = maxWidth;
    e.valid = true;
    return e.layout;
}

TextFormat UiNode::textFormat(UiContext& ctx, float size) const {
    TextFormat f;
    f.font = style.bold ? ctx.boldFont() : ctx.font();
    f.bold = ctx.boldFont();
    f.size = size > 0.0f ? size : style.fontSize;
    f.color = m_visualInit ? m_visual.text : targetVisual().text;
    return f;
}

} // namespace sd
