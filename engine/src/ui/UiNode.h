#pragma once
// Retained-mode UI nodes: a tree of boxes with flex-like layout. Widgets
// (ui/UiWidgets.h) derive from UiNode; a UiContext (ui/UiContext.h) owns the tree,
// lays it out, routes input and draws it.
//
// Layout (all sizes in UI units = pixels at the reference resolution):
//   - a node lays its visible children out in a row or a column (layout.direction),
//     with padding inside, margin around each child, and a gap between them;
//   - width / height: px(n), percent(n) of the parent's inner size, fill(grow) for a
//     share of the space left on the main axis (the whole cross axis), or autoSize()
//     to fit the content;
//   - justify places children along the main axis, align across it (Stretch makes
//     auto-sized children as wide / tall as the parent's inner box);
//   - layout.wrap starts a new line when a row is full (inventory grids);
//   - absolute nodes (anchorTo) are taken out of the flow and pinned to a point of
//     the parent: anchor (0,0) = top-left .. (1,1) = bottom-right, pivot = which point
//     of the node sits there, offset in UI units. HUD corners use these.
#include "core/Tween.h"
#include "core/Types.h"
#include "math/Math.h"
#include "ui/UiDraw.h"
#include "ui/Text.h"
#include "ui/UiStyle.h"
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

class UiContext;
class UiDrawList;

enum class UiUnit : u8 { Auto, Px, Percent, Fill };
struct UiSize {
    UiUnit unit = UiUnit::Auto;
    float value = 0.0f;
};
inline UiSize px(float v) { return {UiUnit::Px, v}; }
inline UiSize percent(float v) { return {UiUnit::Percent, v}; }
inline UiSize fill(float grow = 1.0f) { return {UiUnit::Fill, grow}; }
inline UiSize autoSize() { return {}; }

struct UiEdges {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
    UiEdges() = default;
    UiEdges(float all) : left(all), top(all), right(all), bottom(all) {}
    UiEdges(float horizontal, float vertical) : left(horizontal), top(vertical), right(horizontal), bottom(vertical) {}
    UiEdges(float l, float t, float r, float b) : left(l), top(t), right(r), bottom(b) {}
    vec2 size() const { return {left + right, top + bottom}; }
};

enum class UiDirection : u8 { Column, Row };
enum class UiAlign : u8 { Start, Center, End, Stretch };
enum class UiJustify : u8 { Start, Center, End, SpaceBetween, SpaceAround };
/// How show() / hide() animate (opacity always fades too, except None).
enum class UiTransition : u8 { None, Fade, SlideUp, SlideDown, SlideLeft, SlideRight, Scale };

/// Common anchor points for anchorTo.
namespace anchor {
inline constexpr vec2 TopLeft{0.0f, 0.0f}, Top{0.5f, 0.0f}, TopRight{1.0f, 0.0f};
inline constexpr vec2 Left{0.0f, 0.5f}, Center{0.5f, 0.5f}, Right{1.0f, 0.5f};
inline constexpr vec2 BottomLeft{0.0f, 1.0f}, Bottom{0.5f, 1.0f}, BottomRight{1.0f, 1.0f};
} // namespace anchor

struct UiLayout {
    UiSize width, height;
    vec2 minSize{0.0f};
    vec2 maxSize{std::numeric_limits<float>::infinity()};
    UiDirection direction = UiDirection::Column;
    UiAlign align = UiAlign::Stretch;   // cross axis
    UiJustify justify = UiJustify::Start; // main axis
    UiEdges padding, margin;
    float gap = 0.0f;
    bool wrap = false;                   // rows only: wrap children onto new lines
    // Absolute positioning (out of the flow).
    bool absolute = false;
    vec2 anchor{0.0f}, pivot{0.0f}, offset{0.0f};
};

/// Where and how a node is drawn this frame (pixels, after animation transforms).
struct UiPaint {
    UiRect rect;          // screen rectangle
    float scale = 1.0f;   // pixels per UI unit (reference scaling times animation scale)
    float opacity = 1.0f; // accumulated
    UiVisual visual;      // current (blended) state visual
};

class UiNode {
public:
    UiNode();
    virtual ~UiNode();
    UiNode(const UiNode&) = delete;
    UiNode& operator=(const UiNode&) = delete;

    virtual const char* typeName() const { return "node"; }

    // --- Identity and tree ---
    const std::string& id() const { return m_id; }
    UiNode& setId(std::string id);
    /// Unique per process and never reused (script handles use it).
    u32 handle() const { return m_handle; }
    UiContext* context() const { return m_ctx; }
    UiNode* parent() const { return m_parent; }
    const std::vector<std::unique_ptr<UiNode>>& children() const { return m_children; }

    /// Creates a child: root.add<UiButton>("Play").onClick([] { ... });
    template <typename T, typename... Args> T& add(Args&&... args) {
        auto node = std::make_unique<T>(std::forward<Args>(args)...);
        T& ref = *node;
        attach(std::move(node));
        return ref;
    }
    /// Takes a node that has no parent (or moves one from elsewhere in the tree) to the end.
    UiNode& adopt(std::unique_ptr<UiNode> child);
    UiNode& adopt(UiNode& node); // node must be in a tree (it is moved here)
    /// Removes this node (and its children) at the start of the next update or draw,
    /// so it is safe inside callbacks.
    void remove();
    bool removed() const { return m_removed; }
    /// remove() on every child.
    void clearChildren();
    /// Depth-first search of this subtree (including this node) by id.
    UiNode* find(std::string_view id);
    template <typename T> T* find(std::string_view id) { return dynamic_cast<T*>(find(id)); }
    /// Index among the parent's children (0 for the root).
    size_t indexInParent() const;
    /// Moves this node to `index` among its siblings (clamped; drawn and laid out in that order).
    void setIndexInParent(size_t index);

    // --- Layout and look (fluent helpers; or set layout / style fields directly) ---
    UiLayout layout;
    UiStyle style;
    UiNode& setSize(UiSize w, UiSize h);
    UiNode& setWidth(UiSize w);
    UiNode& setHeight(UiSize h);
    UiNode& setPadding(UiEdges e);
    UiNode& setMargin(UiEdges e);
    UiNode& setGap(float gap);
    UiNode& row();
    UiNode& column();
    UiNode& setAlign(UiAlign a);
    UiNode& setJustify(UiJustify j);
    UiNode& setWrap(bool on = true);
    /// Pins the node to a point of its parent (out of the flow); pivot defaults to the anchor.
    UiNode& anchorTo(vec2 anchorPoint, vec2 offset = vec2(0.0f));
    UiNode& anchorTo(vec2 anchorPoint, vec2 offset, vec2 pivot);
    UiNode& setStyle(const UiStyle& s);
    /// Re-applies the theme's style for this kind of widget (losing changes to `style`).
    void restyle(const UiTheme& theme);
    UiNode& setTooltip(std::string text);
    UiNode& setVisible(bool v);
    UiNode& setEnabled(bool e);
    UiNode& setFocusable(bool f);
    /// While a modal node is visible, focus and mouse input stay inside it (dialogs, menus).
    UiNode& setModal(bool m);
    /// Clicks on this node don't reach gameplay (default: on for panels and interactive widgets).
    UiNode& setBlocksInput(bool b);

    bool visible() const { return m_visible; }
    bool enabled() const; // false if this node or an ancestor is disabled
    bool enabledSelf() const { return m_enabled; } // this node's own flag
    bool focusable() const { return m_focusable; }
    bool modal() const { return m_modal; }
    bool blocksInput() const { return m_blocksInput; }
    const std::string& tooltip() const { return m_tooltip; }

    /// Draw the focus ring around this node when it has keyboard / gamepad focus.
    bool focusRing = true;

    // Animated by show/hide (or set them yourself; tweens work on them too).
    float opacity = 1.0f;
    vec2 translate{0.0f}; // UI units
    float scale = 1.0f;   // around the centre

    /// Makes the node visible and animates it in.
    void show(UiTransition t = UiTransition::Fade, float seconds = 0.2f);
    /// Animates the node out, then hides it.
    void hide(UiTransition t = UiTransition::Fade, float seconds = 0.15f);
    /// Visible and not on its way out.
    bool shown() const { return m_visible && !m_hiding; }

    // --- Text and value (their meaning depends on the widget) ---
    virtual const std::string& text() const { return m_text; }
    virtual void setText(std::string t) { m_text = std::move(t); }
    virtual float value() const { return 0.0f; }
    virtual void setValue(float v) { (void)v; }

    // --- Events ---
    UiNode& onClick(std::function<void()> fn);
    UiNode& onChange(std::function<void(float)> fn);              // sliders, toggles, dropdowns
    UiNode& onSubmit(std::function<void(const std::string&)> fn); // text input (Enter)
    UiNode& onBack(std::function<bool()> fn);                     // Esc / B inside this node; true = handled
    UiNode& onFocus(std::function<void(bool focused)> fn);
    /// Runs the click action (as if clicked or activated with Enter / A).
    void click();

    // --- State ---
    bool hovered() const;
    bool pressed() const;
    bool focused() const;
    /// Layout rectangle in UI units (no animation transforms).
    const UiRect& rect() const { return m_rect; }
    /// Rectangle on screen in pixels (after scaling and animation transforms).
    const UiRect& screenRect() const { return m_screen; }
    /// Visible part of the screen rectangle (clipped by scroll views); empty if none.
    const UiRect& clipRect() const { return m_clip; }
    /// Pixels per UI unit of this node on screen (reference scaling times animation scale).
    float screenScale() const { return m_screenScale; }
    /// Extent of the laid-out children (UI units), e.g. a scroll view's content.
    vec2 contentSize() const { return m_contentSize; }
    /// Click target: focusable, has a click handler or blocks input.
    bool interactive() const { return m_focusable || m_onClick || m_blocksInput; }

protected:
    friend class UiContext;
    // Widget hooks.
    /// Natural size of the content inside the padding, given the width available for it.
    virtual vec2 measureContent(UiContext& ctx, float maxWidth);
    /// Draws the node itself (children are drawn by the context afterwards).
    virtual void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint);
    /// Drawn after the children (scroll bars).
    virtual void drawOver(UiContext& ctx, UiDrawList& list, const UiPaint& paint);
    virtual void update(UiContext& ctx, float dt);
    /// Mouse: press inside, drag while captured, release (inside = released over the node).
    virtual void pointerDown(UiContext& ctx, vec2 pixel) { (void)ctx, (void)pixel; }
    virtual void pointerDrag(UiContext& ctx, vec2 pixel) { (void)ctx, (void)pixel; }
    virtual void pointerUp(UiContext& ctx, vec2 pixel, bool inside);
    /// Arrow keys / d-pad while focused; return true to keep focus here (slider steps).
    virtual bool navigate(UiContext& ctx, int dx, int dy) { (void)ctx, (void)dx, (void)dy; return false; }
    /// Enter / A or a click.
    virtual void activate(UiContext& ctx);
    /// Scroll views clip their children and offset them.
    virtual bool clipsChildren() const { return false; }
    virtual vec2 scrollOffset() const { return vec2(0.0f); }
    virtual bool isScrollView() const { return false; }
    /// The theme style for this kind of widget (applied once, when it joins a context).
    virtual void applyTheme(const UiTheme& theme);
    /// Current state visual (normal / hover / pressed / focused / disabled).
    const UiVisual& targetVisual() const;
    void fireChange(float v);
    void playClick();
    /// Font and size from the style (bold if style.bold), for widget text.
    TextFormat textFormat(UiContext& ctx, float size = 0.0f) const;
    /// layoutText with a small per-node cache: a layout pass measures the same text
    /// several times (measure, arrange, the frame's other layout passes) and draw lays it
    /// out again. Keyed on everything layoutText reads, plus the fonts' atlas versions.
    const TextLayout& layoutTextCached(std::string_view text, const TextFormat& format, float maxWidth = 0.0f) const;

    std::string m_text;
    std::function<void()> m_onClick;
    std::function<void(float)> m_onChange;
    std::function<void(const std::string&)> m_onSubmit;
    std::function<bool()> m_onBack;
    std::function<void(bool)> m_onFocus;
    UiVisual m_visual; // blended
    bool m_visualInit = false;
    // Layout results.
    UiRect m_rect;   // UI units
    UiRect m_screen; // pixels
    UiRect m_clip;   // pixels
    float m_screenScale = 1.0f;
    vec2 m_contentSize{0.0f}; // children extent (scroll views)

private:
    void attach(std::unique_ptr<UiNode> child);
    void setContext(UiContext* ctx);
    std::unique_ptr<UiNode> detach();

    std::string m_id;
    u32 m_handle = 0;
    UiContext* m_ctx = nullptr;
    UiNode* m_parent = nullptr;
    std::vector<std::unique_ptr<UiNode>> m_children;
    std::string m_tooltip;
    bool m_visible = true;
    bool m_enabled = true;
    bool m_focusable = false;
    bool m_modal = false;
    bool m_blocksInput = false;
    bool m_removed = false;
    bool m_hiding = false;
    bool m_themed = false;
    std::vector<TweenId> m_tweens;
    struct TextCacheEntry {
        std::string text;
        TextFormat format;
        float maxWidth = -1.0f;
        u32 atlasVersion = 0, boldAtlasVersion = 0;
        bool valid = false;
        TextLayout layout;
    };
    mutable TextCacheEntry m_textCache[4]; // measure and draw usually differ in maxWidth, and a pass can measure at several
    mutable u8 m_textCacheNext = 0;
};

} // namespace sd
