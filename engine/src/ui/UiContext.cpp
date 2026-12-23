#include "ui/UiContext.h"
#include "audio/Audio.h"
#include "core/Profile.h"
#include "input/Input.h"
#include "render/Renderer.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {

constexpr float kInf = std::numeric_limits<float>::infinity();

bool isFinite(float v) { return std::isfinite(v); }

// Px and Percent sizes; -1 when the size depends on content (Auto, Fill) or the
// percentage has no finite base.
float fixedSize(const UiSize& s, float base) {
    if (s.unit == UiUnit::Px) return s.value;
    if (s.unit == UiUnit::Percent && isFinite(base)) return std::max(base, 0.0f) * s.value * 0.01f;
    return -1.0f;
}

float clampTo(float v, float lo, float hi) { return std::max(lo, std::min(v, hi)); }

// The root and popup layer fill the screen and never block clicks.
class UiLayer : public UiNode {
public:
    const char* typeName() const override { return "root"; }
};

} // namespace

UiContext::UiContext() : m_theme(UiTheme::dark()) {
    m_root = std::make_unique<UiLayer>();
    m_root->setId("root");
    m_root->setContext(this);
    m_popupLayer = std::make_unique<UiLayer>();
    m_popupLayer->setContext(this);
}

UiContext::~UiContext() {
    m_tweens.cancelAll();
    m_popupLayer.reset();
    m_root.reset();
}

// --- Registry ------------------------------------------------------------------

void UiContext::registerNode(UiNode& n) { m_nodes[n.handle()] = &n; }

void UiContext::unregisterNode(UiNode& n) {
    m_nodes.erase(n.handle());
    for (TweenId id : n.m_tweens) m_tweens.cancel(id);
    n.m_tweens.clear();
    if (m_focused == &n) m_focused = nullptr;
    if (m_hovered == &n) m_hovered = nullptr;
    if (m_captured == &n) m_captured = nullptr;
    if (m_lastHoverSound == &n) m_lastHoverSound = nullptr;
    if (m_tooltipNode == &n) {
        m_tooltipNode = nullptr;
        m_tooltipText.clear();
    }
    if (m_popupContent == &n) m_popupContent = nullptr;
    if (m_popupOwner == &n) {
        m_popupOwner = nullptr;
        if (m_popupContent) m_popupContent->remove();
        m_popupContent = nullptr;
    }
}

UiNode* UiContext::byHandle(u32 handle) const {
    auto it = m_nodes.find(handle);
    return it == m_nodes.end() || it->second->removed() ? nullptr : it->second;
}

void UiContext::collectRemoved(UiNode& n) {
    auto& kids = n.m_children;
    // Erase first, then recurse: a removed node's destructor runs exactly once.
    kids.erase(std::remove_if(kids.begin(), kids.end(), [](const std::unique_ptr<UiNode>& c) { return c->m_removed; }),
               kids.end());
    for (auto& c : kids) collectRemoved(*c);
}

// --- Scaling, theme, fonts -----------------------------------------------------

float UiContext::computeScale(vec2 screen, vec2 reference, float match) {
    if (screen.x <= 0.0f || screen.y <= 0.0f || reference.x <= 0.0f || reference.y <= 0.0f) return 1.0f;
    match = std::clamp(match, 0.0f, 1.0f);
    const float lw = std::log2(screen.x / reference.x), lh = std::log2(screen.y / reference.y);
    return std::exp2(lw + (lh - lw) * match);
}

void UiContext::setReferenceResolution(vec2 size, float matchWidthOrHeight) {
    m_reference = size;
    m_match = matchWidthOrHeight;
    m_scale = computeScale(m_screen, m_reference, m_match);
}

void UiContext::setTheme(const UiTheme& theme, bool restyle) {
    const FontRef keepFont = m_theme.font, keepBold = m_theme.bold;
    m_theme = theme;
    if (!m_theme.font) m_theme.font = keepFont;
    if (!m_theme.bold) m_theme.bold = keepBold;
    if (!restyle) return;
    for (auto& [handle, node] : m_nodes) {
        (void)handle;
        node->applyTheme(m_theme);
        node->m_themed = true;
    }
}

const FontRef& UiContext::font() {
    if (!m_theme.font && !m_fontsLoaded) {
        m_fontsLoaded = true;
        m_theme.font = Font::load("fonts/Inter-Regular.ttf");
        if (!m_theme.bold) m_theme.bold = Font::load("fonts/Inter-SemiBold.ttf");
    }
    return m_theme.font;
}

const FontRef& UiContext::boldFont() {
    font();
    return m_theme.bold ? m_theme.bold : m_theme.font;
}

void UiContext::playSound(const SoundRef& sound, float volume) {
    if (!m_audio || !sound) return;
    PlayParams p;
    p.volume = volume;
    p.bus = Bus::Voice; // the "ui" bus alias
    p.cooldown = 0.03f;
    m_audio->play(sound, p);
}

// --- Layout --------------------------------------------------------------------

vec2 UiContext::measure(UiNode& n, vec2 avail) {
    const UiLayout& L = n.layout;
    const float fw = fixedSize(L.width, avail.x);
    const float fh = fixedSize(L.height, avail.y);
    const vec2 pad = L.padding.size();
    const float innerW = (fw >= 0.0f ? fw : avail.x) - pad.x;
    const float innerH = (fh >= 0.0f ? fh : avail.y) - pad.y;
    vec2 content = n.measureContent(*this, std::max(innerW, 0.0f));

    // Children in the flow.
    const bool row = L.direction == UiDirection::Row;
    float mainSum = 0.0f, crossMax = 0.0f;
    int count = 0;
    float lineMain = 0.0f, lineCross = 0.0f; // wrapping rows
    int lineCount = 0;
    // Single-line rows: fill-width children get only the width the others leave, like
    // arrangeFlow gives them, so wrapped text inside them measures its real height.
    // The others are measured once here and reused below.
    std::vector<vec2> fixedMeasure;
    float fillWidth = -1.0f, growSum = 0.0f;
    if (row && !L.wrap && isFinite(innerW) && !n.isScrollView()) {
        bool anyFill = false;
        for (auto& c : n.m_children)
            if (c->m_visible && !c->m_removed && !c->layout.absolute && c->layout.width.unit == UiUnit::Fill) anyFill = true;
        if (anyFill) {
            float used = 0.0f;
            int k = 0;
            for (auto& c : n.m_children) {
                if (!c->m_visible || c->m_removed || c->layout.absolute) continue;
                const vec2 m = c->layout.margin.size();
                used += m.x + (k++ > 0 ? L.gap : 0.0f);
                if (c->layout.width.unit == UiUnit::Fill) {
                    growSum += std::max(c->layout.width.value, 0.0f);
                    fixedMeasure.push_back(vec2(-1.0f));
                } else {
                    const vec2 cs = measure(*c, {innerW - m.x, innerH - m.y});
                    fixedMeasure.push_back(cs);
                    used += clampTo(cs.x, c->layout.minSize.x, c->layout.maxSize.x);
                }
            }
            fillWidth = std::max(innerW - used, 0.0f);
        }
    }
    size_t flowIndex = 0;
    for (auto& c : n.m_children) {
        if (!c->m_visible || c->m_removed || c->layout.absolute) continue;
        const vec2 m = c->layout.margin.size();
        vec2 cs;
        if (fillWidth >= 0.0f) {
            const vec2 pre = fixedMeasure[flowIndex];
            if (pre.x >= 0.0f) {
                cs = pre + m;
            } else {
                float share = growSum > 0.0f ? fillWidth * std::max(c->layout.width.value, 0.0f) / growSum : 0.0f;
                share = clampTo(share, c->layout.minSize.x, c->layout.maxSize.x); // as arrangeFlow clamps it
                cs = measure(*c, {share, innerH - m.y}) + m;
            }
        } else {
            cs = measure(*c, {innerW - m.x, innerH - m.y}) + m;
        }
        ++flowIndex;
        const float cm = row ? cs.x : cs.y, cc = row ? cs.y : cs.x;
        if (row && L.wrap && isFinite(innerW)) {
            if (lineCount > 0 && lineMain + L.gap + cm > innerW + 0.01f) {
                mainSum = std::max(mainSum, lineMain);
                crossMax += lineCross + L.gap;
                lineMain = 0.0f;
                lineCross = 0.0f;
                lineCount = 0;
            }
            lineMain += (lineCount > 0 ? L.gap : 0.0f) + cm;
            lineCross = std::max(lineCross, cc);
            ++lineCount;
            ++count;
            continue;
        }
        mainSum += cm + (count > 0 ? L.gap : 0.0f);
        crossMax = std::max(crossMax, cc);
        ++count;
    }
    if (row && L.wrap && isFinite(innerW) && lineCount > 0) {
        mainSum = std::max(mainSum, lineMain);
        crossMax += lineCross;
    }
    const vec2 kids = row ? vec2(mainSum, crossMax) : vec2(crossMax, mainSum);
    content = glm::max(content, kids);

    vec2 size = content + pad;
    if (fw >= 0.0f) size.x = fw;
    if (fh >= 0.0f) size.y = fh;
    size.x = clampTo(size.x, L.minSize.x, L.maxSize.x);
    size.y = clampTo(size.y, L.minSize.y, L.maxSize.y);
    return size;
}

void UiContext::arrange(UiNode& n, const UiRect& rect) {
    n.m_rect = rect;
    const UiEdges& p = n.layout.padding;
    const UiRect inner{rect.pos + vec2(p.left, p.top), glm::max(rect.size - p.size(), vec2(0.0f))};
    arrangeFlow(n, inner);

    // Absolute children: pinned to an anchor point of the inner box.
    for (auto& cp : n.m_children) {
        UiNode& c = *cp;
        if (!c.m_visible || c.m_removed || !c.layout.absolute) continue;
        const UiLayout& L = c.layout;
        vec2 size(fixedSize(L.width, inner.size.x), fixedSize(L.height, inner.size.y));
        if (L.width.unit == UiUnit::Fill) size.x = inner.size.x;
        if (L.height.unit == UiUnit::Fill) size.y = inner.size.y;
        if (size.x < 0.0f || size.y < 0.0f) {
            const vec2 m = measure(c, {size.x >= 0.0f ? size.x : inner.size.x, size.y >= 0.0f ? size.y : inner.size.y});
            if (size.x < 0.0f) size.x = m.x;
            if (size.y < 0.0f) {
                // Height may depend on the final width (wrapped text).
                size.y = measure(c, {size.x, inner.size.y}).y;
            }
        }
        size.x = clampTo(size.x, L.minSize.x, L.maxSize.x);
        size.y = clampTo(size.y, L.minSize.y, L.maxSize.y);
        const vec2 pos = inner.pos + L.anchor * inner.size - L.pivot * size + L.offset;
        arrange(c, {pos, size});
    }
}

void UiContext::arrangeFlow(UiNode& n, const UiRect& inner) {
    const UiLayout& L = n.layout;
    const bool row = L.direction == UiDirection::Row;
    const bool scroll = n.isScrollView();
    const vec2 offset = n.scrollOffset();
    std::vector<UiNode*> kids;
    for (auto& c : n.m_children)
        if (c->m_visible && !c->m_removed && !c->layout.absolute) kids.push_back(c.get());
    if (kids.empty()) {
        n.m_contentSize = vec2(0.0f);
        return;
    }
    const float innerMain = row ? inner.size.x : inner.size.y;
    const float innerCross = row ? inner.size.y : inner.size.x;
    auto mainOf = [row](vec2 v) { return row ? v.x : v.y; };
    auto crossOf = [row](vec2 v) { return row ? v.y : v.x; };

    // --- Wrapping rows (grids) ---
    if (row && L.wrap) {
        float x = 0.0f, y = 0.0f, lineH = 0.0f;
        float widest = 0.0f;
        int inLine = 0;
        for (UiNode* c : kids) {
            const UiEdges& m = c->layout.margin;
            vec2 size = measure(*c, {inner.size.x - m.size().x, inner.size.y - m.size().y});
            const float fwid = fixedSize(c->layout.width, inner.size.x);
            const float fhei = fixedSize(c->layout.height, inner.size.y);
            if (fwid >= 0.0f) size.x = fwid;
            if (fhei >= 0.0f) size.y = fhei;
            const vec2 outer = size + m.size();
            if (inLine > 0 && x + L.gap + outer.x > inner.size.x + 0.01f) {
                y += lineH + L.gap;
                x = 0.0f;
                lineH = 0.0f;
                inLine = 0;
            }
            if (inLine > 0) x += L.gap;
            arrange(*c, {inner.pos + vec2(x + m.left, y + m.top) + offset, size});
            x += outer.x;
            widest = std::max(widest, x);
            lineH = std::max(lineH, outer.y);
            ++inLine;
        }
        n.m_contentSize = vec2(widest, y + lineH);
        return;
    }

    // --- Single line along the main axis ---
    struct Item {
        float main = 0.0f, cross = 0.0f;
        float grow = 0.0f;
        bool deferred = false;
    };
    std::vector<Item> items(kids.size());
    float total = 0.0f, growSum = 0.0f;
    for (size_t i = 0; i < kids.size(); ++i) {
        UiNode& c = *kids[i];
        const UiLayout& CL = c.layout;
        const vec2 m = CL.margin.size();
        const float mm = mainOf(m), cm = crossOf(m);
        const UiSize& ms = row ? CL.width : CL.height;
        const UiSize& cs = row ? CL.height : CL.width;
        Item& it = items[i];
        // Cross size first: wrapped text needs its width before its height.
        it.cross = -1.0f;
        if (cs.unit == UiUnit::Px) it.cross = cs.value;
        else if (cs.unit == UiUnit::Percent) it.cross = innerCross * cs.value * 0.01f;
        else if (cs.unit == UiUnit::Fill || L.align == UiAlign::Stretch) it.cross = innerCross - cm;
        const float availMain = scroll ? kInf : innerMain - mm;
        if (ms.unit == UiUnit::Px) {
            it.main = ms.value;
        } else if (ms.unit == UiUnit::Percent) {
            it.main = innerMain * ms.value * 0.01f;
        } else if (ms.unit == UiUnit::Fill && !scroll) {
            it.main = 0.0f;
            it.grow = std::max(ms.value, 0.0f);
            growSum += it.grow;
        }
        const bool needMain = ms.unit == UiUnit::Auto || (ms.unit == UiUnit::Fill && scroll);
        // A fill-width child of a row learns its height once its width is known (below).
        const bool deferCross = row && ms.unit == UiUnit::Fill && !scroll && it.cross < 0.0f;
        if (deferCross) {
            it.deferred = true;
        } else if (needMain || it.cross < 0.0f) {
            const float crossAvail = it.cross >= 0.0f ? it.cross : innerCross - cm;
            const vec2 avail = row ? vec2(availMain, crossAvail) : vec2(crossAvail, availMain);
            const vec2 sz = measure(c, avail);
            if (needMain) it.main = mainOf(sz);
            if (it.cross < 0.0f) it.cross = crossOf(sz);
        }
        const vec2 mn = CL.minSize, mx = CL.maxSize;
        if (!it.deferred) it.cross = clampTo(it.cross, crossOf(mn), crossOf(mx));
        if (it.grow == 0.0f) it.main = clampTo(it.main, mainOf(mn), mainOf(mx));
        total += it.main + mm;
    }
    total += L.gap * static_cast<float>(kids.size() - 1);

    float leftover = scroll ? 0.0f : innerMain - total;
    if (leftover > 0.0f && growSum > 0.0f) {
        for (size_t i = 0; i < kids.size(); ++i) {
            if (items[i].grow <= 0.0f) continue;
            const UiLayout& CL = kids[i]->layout;
            items[i].main = clampTo(leftover * items[i].grow / growSum, mainOf(CL.minSize), mainOf(CL.maxSize));
        }
        total = L.gap * static_cast<float>(kids.size() - 1);
        for (size_t i = 0; i < kids.size(); ++i) total += items[i].main + mainOf(kids[i]->layout.margin.size());
        leftover = innerMain - total;
    }
    leftover = std::max(leftover, 0.0f);
    for (size_t i = 0; i < kids.size(); ++i) {
        Item& it = items[i];
        if (!it.deferred) continue;
        const UiLayout& CL = kids[i]->layout;
        it.cross = measure(*kids[i], {it.main, innerCross - CL.margin.size().y}).y;
        it.cross = clampTo(it.cross, CL.minSize.y, CL.maxSize.y);
    }

    float pos = 0.0f, between = 0.0f;
    switch (L.justify) {
    case UiJustify::Start: break;
    case UiJustify::Center: pos = leftover * 0.5f; break;
    case UiJustify::End: pos = leftover; break;
    case UiJustify::SpaceBetween:
        between = kids.size() > 1 ? leftover / static_cast<float>(kids.size() - 1) : 0.0f;
        if (kids.size() == 1) pos = leftover * 0.5f;
        break;
    case UiJustify::SpaceAround:
        between = leftover / static_cast<float>(kids.size());
        pos = between * 0.5f;
        break;
    }

    float crossExtent = 0.0f;
    for (size_t i = 0; i < kids.size(); ++i) {
        UiNode& c = *kids[i];
        const UiEdges& m = c.layout.margin;
        const float mStart = row ? m.left : m.top, mEnd = row ? m.right : m.bottom;
        const float cStart = row ? m.top : m.left, cEnd = row ? m.bottom : m.right;
        const Item& it = items[i];
        float crossPos = cStart;
        const float freeCross = innerCross - it.cross - cStart - cEnd;
        if (L.align == UiAlign::Center) crossPos += freeCross * 0.5f;
        else if (L.align == UiAlign::End) crossPos += freeCross;
        pos += mStart;
        const vec2 at = row ? vec2(pos, crossPos) : vec2(crossPos, pos);
        const vec2 size = row ? vec2(it.main, it.cross) : vec2(it.cross, it.main);
        arrange(c, {inner.pos + at + offset, size});
        pos += it.main + mEnd + L.gap + between;
        crossExtent = std::max(crossExtent, it.cross + cStart + cEnd);
    }
    const float mainExtent = total;
    n.m_contentSize = row ? vec2(mainExtent, crossExtent) : vec2(crossExtent, mainExtent);
}

void UiContext::layoutPopup() {
    if (!m_popupContent || !m_popupOwner) return;
    const UiRect owner = m_popupOwner->screenRect().scaled(1.0f / m_scale);
    UiNode& c = *m_popupContent;
    c.layout.absolute = true;
    c.layout.anchor = vec2(0.0f);
    c.layout.pivot = vec2(0.0f);
    c.layout.width = px(owner.size.x);
    const float h = measure(c, {owner.size.x, kInf}).y;
    const float maxH = c.layout.maxSize.y;
    const float height = std::min(h, maxH);
    c.layout.height = px(height);
    const vec2 screen = size();
    float y = owner.max().y + 6.0f;
    if (y + height > screen.y && owner.pos.y - 6.0f - height >= 0.0f) y = owner.pos.y - 6.0f - height;
    c.layout.offset = vec2(owner.pos.x, y);
}

void UiContext::updateScreen(UiNode& n, float s, vec2 t, const UiRect& clip, float parentOpacity) {
    (void)parentOpacity;
    const vec2 c = n.m_rect.center();
    const float sc = n.scale * n.m_visual.scale;
    const vec2 tr = n.translate + n.m_visual.offset;
    const float ws = s * sc;
    const vec2 wt = s * (c - c * sc + tr) + t;
    n.m_screenScale = ws;
    n.m_screen = {n.m_rect.pos * ws + wt, n.m_rect.size * ws};
    n.m_clip = n.m_screen.intersect(clip);
    const UiRect childClip = n.clipsChildren() ? clip.intersect(n.m_screen) : clip;
    for (auto& k : n.m_children) updateScreen(*k, ws, wt, childClip, 1.0f);
}

void UiContext::layout(vec2 screenSize) {
    SD_PROFILE_SCOPE("UI layout");
    if (screenSize.x > 0.0f && screenSize.y > 0.0f) m_screen = screenSize;
    m_scale = computeScale(m_screen, m_reference, m_match);
    collectRemoved(*m_root);
    collectRemoved(*m_popupLayer);
    const UiRect full{vec2(0.0f), size()};
    m_root->layout.width = px(full.size.x);
    m_root->layout.height = px(full.size.y);
    arrange(*m_root, full);
    const UiRect screenClip{vec2(0.0f), m_screen};
    updateScreen(*m_root, m_scale, vec2(0.0f), screenClip, 1.0f);
    // Popups after the main tree: they are placed at their owner's screen rectangle.
    if (m_popupContent && m_popupOwner && m_popupOwner->shown()) {
        layoutPopup();
        arrange(*m_popupLayer, full);
        updateScreen(*m_popupLayer, m_scale, vec2(0.0f), screenClip, 1.0f);
    } else if (m_popupContent) {
        closePopup();
    }
}

// --- Hit testing and focus -----------------------------------------------------

UiNode* UiContext::hitNode(UiNode& n, vec2 p) {
    if (!n.m_visible || n.m_removed) return nullptr;
    if (n.clipsChildren() && !n.m_clip.contains(p)) return nullptr;
    for (auto it = n.m_children.rbegin(); it != n.m_children.rend(); ++it)
        if (UiNode* h = hitNode(**it, p)) return h;
    if (n.interactive() && n.m_clip.contains(p)) return &n;
    return nullptr;
}

UiNode* UiContext::scope() {
    if (m_popupContent) return m_popupLayer.get();
    // The last shown modal in tree order (later siblings draw on top).
    UiNode* found = nullptr;
    std::function<void(UiNode&)> walk = [&](UiNode& n) {
        if (!n.m_visible || n.m_removed) return;
        if (n.m_modal && !n.m_hiding) found = &n;
        for (auto& c : n.m_children) walk(*c);
    };
    walk(*m_root);
    return found ? found : m_root.get();
}

UiNode* UiContext::hitTest(vec2 pixel) { return hitNode(*scope(), pixel); }

void UiContext::collectFocusable(UiNode& n, std::vector<UiNode*>& out) {
    if (!n.m_visible || n.m_removed || n.m_hiding || !n.m_enabled) return;
    if (n.m_focusable) out.push_back(&n);
    for (auto& c : n.m_children) collectFocusable(*c, out);
}

std::vector<UiNode*> UiContext::focusableNodes() {
    std::vector<UiNode*> out;
    collectFocusable(*scope(), out);
    return out;
}

void UiContext::setFocus(UiNode* node) {
    if (node == m_focused) return;
    UiNode* old = m_focused;
    m_focused = node;
    if (old && old->m_onFocus) {
        auto fn = old->m_onFocus;
        fn(false);
    }
    if (node) {
        // Bring it into view inside scroll views.
        for (UiNode* p = node->m_parent; p; p = p->m_parent)
            if (p->isScrollView()) static_cast<UiScrollView*>(p)->scrollIntoView(*node);
        if (m_focusVisible && node != m_lastHoverSound) {
            playSound(node->style.hoverSound, node->style.soundVolume * 0.7f);
            m_lastHoverSound = node;
        }
        if (node->m_onFocus) {
            auto fn = node->m_onFocus;
            fn(true);
        }
    }
}

void UiContext::focusFirst() {
    if (m_focused && m_focused->m_visible) return;
    auto nodes = focusableNodes();
    if (!nodes.empty()) setFocus(nodes.front());
}

bool UiContext::navigate(int dx, int dy) {
    auto nodes = focusableNodes();
    if (nodes.empty()) return false;
    if (!m_focused || std::find(nodes.begin(), nodes.end(), m_focused) == nodes.end()) {
        setFocus(nodes.front());
        return true;
    }
    const UiRect from = m_focused->m_screen;
    const vec2 fc = from.center();
    const vec2 dir(static_cast<float>(dx), static_cast<float>(dy));
    UiNode* best = nullptr;
    float bestScore = kInf;
    for (UiNode* c : nodes) {
        if (c == m_focused) continue;
        const UiRect& r = c->m_screen;
        const vec2 d = r.center() - fc;
        const float along = d.x * dir.x + d.y * dir.y;
        if (along <= 0.5f) continue;
        // Gap between the rectangles along the direction (0 if they overlap).
        float edge;
        if (dx > 0) edge = r.pos.x - from.max().x;
        else if (dx < 0) edge = from.pos.x - r.max().x;
        else if (dy > 0) edge = r.pos.y - from.max().y;
        else edge = from.pos.y - r.max().y;
        edge = std::max(edge, 0.0f);
        // Perpendicular offset, 0 when the rectangles overlap on that axis.
        float perp;
        if (dx != 0) perp = std::max({0.0f, r.pos.y - from.max().y, from.pos.y - r.max().y});
        else perp = std::max({0.0f, r.pos.x - from.max().x, from.pos.x - r.max().x});
        const float centreOff = dx != 0 ? std::fabs(d.y) : std::fabs(d.x);
        const float score = edge + along * 0.1f + perp * 3.0f + centreOff * 0.5f;
        if (score < bestScore) {
            bestScore = score;
            best = c;
        }
    }
    if (!best) return false;
    setFocus(best);
    return true;
}

bool UiContext::focusNext(bool backwards) {
    auto nodes = focusableNodes();
    if (nodes.empty()) return false;
    auto it = std::find(nodes.begin(), nodes.end(), m_focused);
    if (it == nodes.end()) {
        setFocus(backwards ? nodes.back() : nodes.front());
        return true;
    }
    const auto n = static_cast<std::ptrdiff_t>(nodes.size());
    std::ptrdiff_t i = it - nodes.begin();
    i = backwards ? (i - 1 + n) % n : (i + 1) % n;
    setFocus(nodes[static_cast<size_t>(i)]);
    return true;
}

bool UiContext::back() {
    if (m_popupContent) {
        UiNode* owner = m_popupOwner;
        closePopup();
        if (owner) setFocus(owner);
        return true;
    }
    UiNode* start = m_focused ? m_focused : scope();
    for (UiNode* n = start; n; n = n->m_parent) {
        if (n->m_onBack) {
            auto fn = n->m_onBack;
            if (fn()) return true;
        }
    }
    if (onBack) {
        auto fn = onBack;
        return fn();
    }
    return false;
}

// --- Popups --------------------------------------------------------------------

void UiContext::openPopup(UiNode& owner, std::unique_ptr<UiNode> content) {
    closePopup();
    m_popupOwner = &owner;
    m_popupContent = content.get();
    m_popupLayer->adopt(std::move(content));
    m_popupContent->layout.absolute = true;
    if (!isFinite(m_popupContent->layout.maxSize.y)) {
        if (auto* dd = dynamic_cast<UiDropdown*>(&owner)) m_popupContent->layout.maxSize.y = dd->maxListHeight;
    }
    m_popupContent->show(UiTransition::Fade, 0.12f);
}

void UiContext::closePopup() {
    if (m_popupOwner)
        if (auto* dd = dynamic_cast<UiDropdown*>(m_popupOwner)) dd->m_open = false;
    if (m_popupContent) {
        UiNode* content = m_popupContent;
        m_popupContent = nullptr;
        if (m_focused && m_focused != m_popupOwner) {
            for (UiNode* n = m_focused; n; n = n->m_parent)
                if (n == content) {
                    m_focused = nullptr;
                    break;
                }
        }
        content->remove();
    }
    m_popupOwner = nullptr;
}

// --- Per-frame update ----------------------------------------------------------

void UiContext::handleMouse(Input& input) {
    const vec2 p = input.mousePosition();
    const bool moved = p != m_lastMouse;
    m_lastMouse = p;
    if (moved && input.mouseDelta() != vec2(0.0f)) m_focusVisible = false;
    else if (input.lastDevice() == InputDevice::Gamepad) m_focusVisible = true; // on a page that just came up too

    UiNode* hit = hitTest(p);
    UiNode* hover = hit && hit->enabled() ? hit : nullptr;
    if (hover != m_hovered) {
        m_hovered = hover;
        if (hover && hover->m_focusable && hover != m_lastHoverSound && !m_focusVisible) {
            playSound(hover->style.hoverSound, hover->style.soundVolume * 0.7f);
            m_lastHoverSound = hover;
        }
    }
    const bool popupWasOpen = m_popupContent != nullptr;

    if (input.rawPressed(MouseButton::Left)) {
        if (m_popupContent && !hit) {
            UiNode* owner = m_popupOwner;
            closePopup();
            // A click on the owner itself only closes the list.
            if (owner && owner->m_clip.contains(p)) hit = nullptr;
            else hit = hitNode(*scope(), p);
            hover = hit && hit->enabled() ? hit : nullptr;
            m_hovered = hover;
        }
        // The second click of a double click is not meant for what the first one brought up under the mouse.
        constexpr float kDoubleClick = 0.3f, kSamePlace = 6.0f;
        if (hover && m_pressedNode && hover->handle() != m_pressedNode && m_time - m_pressedTime < kDoubleClick &&
            glm::length(p - m_pressedAt) < kSamePlace)
            hover = nullptr;
        else m_pressedNode = hover ? hover->handle() : 0, m_pressedTime = m_time, m_pressedAt = p;
        if (hover) {
            m_captured = hover;
            if (hover->m_focusable) setFocus(hover);
            else if (dynamic_cast<UiTextInput*>(m_focused)) setFocus(nullptr);
            hover->pointerDown(*this, p);
        } else if (dynamic_cast<UiTextInput*>(m_focused)) {
            setFocus(nullptr);
        }
    }
    if (m_captured && input.rawHeld(MouseButton::Left) && !input.rawPressed(MouseButton::Left))
        m_captured->pointerDrag(*this, p);
    if (m_captured && input.rawReleased(MouseButton::Left)) {
        UiNode* c = m_captured;
        m_captured = nullptr;
        const bool inside = c->m_clip.contains(p);
        c->pointerUp(*this, p, inside);
    }
    if (m_captured && !input.rawHeld(MouseButton::Left)) m_captured = nullptr; // released while unfocused

    const float wheel = input.rawWheelDelta();
    if (wheel != 0.0f && hit) {
        for (UiNode* n = hit; n; n = n->m_parent) {
            if (n->isScrollView()) {
                auto* sv = static_cast<UiScrollView*>(n);
                sv->setScroll(sv->scroll() - wheel * sv->wheelSpeed);
                break;
            }
        }
    }

    m_mouseOverUi = hit != nullptr || m_captured != nullptr || popupWasOpen;
    if (m_mouseOverUi) input.blockMouse();
}

void UiContext::handleKeys(Input& input, float dt) {
    auto* editing = dynamic_cast<UiTextInput*>(m_focused);
    input.setTextInputWanted(editing != nullptr);
    if (editing) {
        if (!input.textInput().empty()) editing->typeText(input.textInput());
        bool erase = input.pressed(SDL_SCANCODE_BACKSPACE);
        if (input.held(SDL_SCANCODE_BACKSPACE)) {
            m_backspaceTime += dt;
            if (m_backspaceTime > repeatDelay) {
                erase = true;
                m_backspaceTime -= repeatInterval;
            }
        } else {
            m_backspaceTime = 0.0f;
        }
        if (erase) editing->backspace();
    }

    // Direction: arrows, d-pad, left stick (with repeat while held).
    ivec2 dir(0);
    const vec2 stick = input.leftStick();
    if (input.held(SDL_SCANCODE_LEFT) || input.held(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || stick.x < -0.5f) dir.x -= 1;
    if (input.held(SDL_SCANCODE_RIGHT) || input.held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || stick.x > 0.5f) dir.x += 1;
    if (input.held(SDL_SCANCODE_UP) || input.held(SDL_GAMEPAD_BUTTON_DPAD_UP) || stick.y < -0.5f) dir.y -= 1;
    if (input.held(SDL_SCANCODE_DOWN) || input.held(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || stick.y > 0.5f) dir.y += 1;
    if (editing) dir.x = 0;
    bool fire = false;
    if (dir != m_heldDir) {
        m_heldDir = dir;
        m_heldTime = 0.0f;
        m_repeatTimer = 0.0f;
        fire = dir != ivec2(0);
    } else if (dir != ivec2(0)) {
        m_heldTime += dt;
        if (m_heldTime > repeatDelay) {
            m_repeatTimer += dt;
            if (m_repeatTimer >= repeatInterval) {
                m_repeatTimer -= repeatInterval;
                fire = true;
            }
        }
    }
    const bool anyFocusable = !focusableNodes().empty();
    if (fire && anyFocusable) {
        m_focusVisible = true;
        const int dx = dir.y != 0 ? 0 : dir.x, dy = dir.y;
        if (!(m_focused && m_focused->navigate(*this, dx, dy))) navigate(dx, dy);
    }
    if (anyFocusable && (m_focused || fire)) {
        for (Key k : {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN}) input.consumePress(k);
        for (GamepadButton b : {SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_UP,
                                SDL_GAMEPAD_BUTTON_DPAD_DOWN})
            input.consumePress(b);
    }

    // Accept.
    const bool enter = input.pressed(SDL_SCANCODE_RETURN) || input.pressed(SDL_SCANCODE_KP_ENTER);
    // Space activates only a focused widget whose focus is shown (keyboard / gamepad
    // navigation). A mouse click leaves the clicked button focused without a ring, and a
    // Space meant for the game (jump, strike) must not click it again; with nothing
    // focused Space is the game's too (Enter / A start keyboard navigation).
    const bool space = !editing && m_focused && m_focusVisible && input.pressed(SDL_SCANCODE_SPACE);
    const bool padA = input.pressed(SDL_GAMEPAD_BUTTON_SOUTH);
    if ((enter || space || padA) && anyFocusable) {
        if (!editing) m_focusVisible = true;
        if (m_focused && m_focused->enabled()) {
            if (editing) {
                if (enter || padA) editing->activate(*this); // submit
            } else {
                m_focused->activate(*this);
            }
        } else if (!m_focused) {
            focusFirst();
        }
        input.consumePress(SDL_SCANCODE_RETURN);
        input.consumePress(SDL_SCANCODE_KP_ENTER);
        if (space) input.consumePress(SDL_SCANCODE_SPACE);
        input.consumePress(SDL_GAMEPAD_BUTTON_SOUTH);
    }

    // Back.
    if (input.pressed(SDL_SCANCODE_ESCAPE) || input.pressed(SDL_GAMEPAD_BUTTON_EAST)) {
        if (back()) {
            input.consumePress(SDL_SCANCODE_ESCAPE);
            input.consumePress(SDL_GAMEPAD_BUTTON_EAST);
        }
    }

    // Tab / Shift+Tab.
    if (input.pressed(SDL_SCANCODE_TAB) && anyFocusable) {
        m_focusVisible = true;
        focusNext(input.held(SDL_SCANCODE_LSHIFT) || input.held(SDL_SCANCODE_RSHIFT));
        input.consumePress(SDL_SCANCODE_TAB);
    }

    // Typing goes to the field, not to gameplay.
    if (editing) {
        for (int k = SDL_SCANCODE_A; k < SDL_SCANCODE_COUNT; ++k) {
            const auto key = static_cast<Key>(k);
            if (key != SDL_SCANCODE_ESCAPE && input.pressed(key)) input.consumePress(key);
        }
    }
}

void UiContext::updateNodes(UiNode& n, float dt) {
    if (!n.m_visible || n.m_removed) return;
    n.update(*this, dt);
    for (size_t i = 0; i < n.m_children.size(); ++i) updateNodes(*n.m_children[i], dt); // may grow
}

void UiContext::update(Input& input, vec2 screenSize, float dt) {
    SD_PROFILE_SCOPE("UI update");
    m_time += dt;
    layout(screenSize);
    // Focus can't stay on something hidden or outside the active modal.
    if (m_focused) {
        auto nodes = focusableNodes();
        if (std::find(nodes.begin(), nodes.end(), m_focused) == nodes.end()) setFocus(nullptr);
    }
    handleMouse(input);
    handleKeys(input, dt);
    m_tweens.update(dt);
    updateNodes(*m_root, dt);
    updateNodes(*m_popupLayer, dt);

    // Tooltips: the hovered node (mouse) or the focused one (keys / gamepad).
    UiNode* src = m_focusVisible ? m_focused : m_hovered;
    UiNode* tipNode = nullptr;
    for (UiNode* n = src; n; n = n->m_parent)
        if (!n->m_tooltip.empty()) {
            tipNode = n;
            break;
        }
    if (tipNode != m_tooltipNode) {
        m_tooltipNode = tipNode;
        m_tooltipTimer = 0.0f;
        m_tooltipText.clear();
    } else if (tipNode) {
        m_tooltipTimer += dt;
        if (m_tooltipTimer >= tooltipDelay) {
            m_tooltipText = tipNode->m_tooltip;
            // Keys / gamepad: beside the focused widget (below it if there is no room).
            const UiRect& r = tipNode->m_screen;
            m_tooltipAt = m_focusVisible ? (r.max().x + 360.0f * m_scale < m_screen.x ? vec2(r.max().x + 14.0f * m_scale, r.pos.y)
                                                                                  : vec2(r.pos.x, r.max().y + 8.0f * m_scale))
                                         : input.mousePosition() + vec2(18.0f, 22.0f);
        }
    }
    layout(screenSize); // callbacks may have changed the tree
}

// --- Drawing -------------------------------------------------------------------

void UiContext::drawNode(UiNode& n, UiDrawList& list, float opacity) {
    if (!n.m_visible || n.m_removed) return;
    const float op = opacity * n.opacity;
    if (op <= 0.002f) return;
    if (!n.m_visualInit) {
        n.m_visual = n.targetVisual();
        n.m_visualInit = true;
    }
    UiPaint paint{n.m_screen, n.m_screenScale, op, n.m_visual};
    n.draw(*this, list, paint);
    if (&n == m_focused && m_focusVisible && n.focusRing && !n.isScrollView()) {
        const float g = 4.0f * n.m_screenScale;
        list.rect(n.m_screen.pos - vec2(g), n.m_screen.size + vec2(2.0f * g), vec4(0.0f),
                  n.style.radius * n.m_screenScale + g, m_theme.focusRingWidth * n.m_screenScale,
                  vec4(vec3(m_theme.focusRing), m_theme.focusRing.a * op * (0.75f + 0.25f * std::sin(m_time * 6.0f))));
    }
    const bool clip = n.clipsChildren();
    if (clip) list.pushClip(n.m_screen.pos, n.m_screen.size);
    for (auto& c : n.m_children) drawNode(*c, list, op);
    if (clip) list.popClip();
    n.drawOver(*this, list, paint);
}

void UiContext::drawTooltip(UiDrawList& list) {
    if (m_tooltipText.empty()) return;
    const UiStyle& st = m_theme.tooltip;
    TextFormat f;
    f.font = font();
    f.bold = boldFont();
    f.size = st.fontSize;
    f.color = st.normal.text;
    const float s = m_scale;
    const TextLayout tl = layoutText(m_tooltipText, f, 440.0f);
    const vec2 pad = vec2(14.0f, 9.0f) * s;
    const vec2 size = tl.size * s + pad * 2.0f;
    vec2 pos = m_tooltipAt;
    pos.x = std::clamp(pos.x, 4.0f, std::max(4.0f, m_screen.x - size.x - 4.0f));
    if (pos.y + size.y > m_screen.y - 4.0f) pos.y = std::max(4.0f, pos.y - size.y - 40.0f * s);
    list.shadow(pos + vec2(0.0f, 4.0f * s), size, st.shadowColor, st.radius * s, st.shadowBlur * s);
    list.rect(pos, size, st.normal.background, st.radius * s, st.normal.borderWidth * s, st.normal.border);
    list.text(tl, glm::round(pos + pad), 1.0f, static_cast<size_t>(-1), s);
}

void UiContext::draw(UiDrawList& list, vec2 screenSize) {
    SD_PROFILE_SCOPE("UI draw");
    layout(screenSize);
    for (auto& [h, n] : m_nodes) { // nodes added since the last update haven't blended yet
        (void)h;
        if (!n->m_visualInit) {
            n->m_visual = n->targetVisual();
            n->m_visualInit = true;
        }
    }
    layout(screenSize); // with the visuals' scale and offset
    drawNode(*m_root, list, 1.0f);
    drawNode(*m_popupLayer, list, 1.0f);
    drawTooltip(list);
}

void UiContext::render(Renderer& renderer) {
    const ivec2 fs = renderer.frameSize();
    const vec2 screen = fs.x > 0 && fs.y > 0 ? vec2(fs) : m_screen;
    draw(renderer.uiDrawList(), screen);
}

} // namespace sd
