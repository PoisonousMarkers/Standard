#pragma once
// Game UI widgets. All derive from UiNode (layout, events, show/hide); their look
// comes from the context's UiTheme (ui/UiStyle.h) and can be changed per widget.
//
//   auto& menu = ui.root().add<UiPanel>().anchorTo(anchor::Center).setPadding(32).setGap(12);
//   menu.add<UiLabel>("<b>MAIN MENU</b>");
//   menu.add<UiButton>("Play").onClick([&] { startGame(); });
//   menu.add<UiSlider>(0.0f, 1.0f, 0.8f).onChange([&](float v) { audio.setBusVolume(Bus::Music, v); });
#include "render/Typewriter.h"
#include "ui/UiNode.h"
#include <string>
#include <vector>

namespace sd {

/// Box with a background (colour, rounded corners, border, shadow or 9-slice image).
class UiPanel : public UiNode {
public:
    UiPanel();
    const char* typeName() const override { return "panel"; }

protected:
    void applyTheme(const UiTheme& theme) override;
};

/// Text, optionally rich (see ui/Text.h) and word-wrapped to the node's width.
class UiLabel : public UiNode {
public:
    explicit UiLabel(std::string text = "");
    const char* typeName() const override { return "label"; }
    void setText(std::string t) override;

    TextAlign align = TextAlign::Left;
    bool wrap = true;     // wrap at the node's width (when it has one)
    bool rich = true;
    bool bold = false;     // the bold font for the whole text
    float fontSize = 0.0f; // 0 = style.fontSize
    vec4 color{0.0f};      // alpha 0 = the style's text colour
    bool centerVertically = false;
    /// Bytes of the tag-stripped text to show (typewriter reveal).
    size_t visibleBytes = static_cast<size_t>(-1);

    UiLabel& setAlign(TextAlign a) { align = a; return *this; }
    UiLabel& setFontSize(float s) { fontSize = s; return *this; }
    UiLabel& setColor(vec4 c) { color = c; return *this; }

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
};

/// Texture (stretched or aspect-fit), optionally 9-sliced with style.imageSlice.
class UiImage : public UiNode {
public:
    explicit UiImage(TextureRef texture = nullptr);
    const char* typeName() const override { return "image"; }
    TextureRef texture;
    /// Asset path of the texture when it isn't loaded (UI documents keep it; see ui/UiDocument.h).
    std::string path;
    vec4 tint{1.0f};
    vec2 uv0{0.0f}, uv1{1.0f};
    bool preserveAspect = false;
    bool nineSlice = false;

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
};

/// Clickable button with a centred label.
class UiButton : public UiNode {
public:
    explicit UiButton(std::string text = "");
    const char* typeName() const override { return "button"; }

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    TextFormat textFormat(UiContext& ctx) const; // centred lines
};

/// On / off switch with a label on the left. value() is 0 or 1.
class UiToggle : public UiNode {
public:
    explicit UiToggle(std::string text = "", bool on = false);
    const char* typeName() const override { return "toggle"; }
    bool on() const { return m_on; }
    void setOn(bool on, bool notify = false);
    float value() const override { return m_on ? 1.0f : 0.0f; }
    void setValue(float v) override { setOn(v >= 0.5f); }

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    void update(UiContext& ctx, float dt) override;
    void activate(UiContext& ctx) override;

private:
    bool m_on = false;
    float m_knob = 0.0f; // animated 0..1
};

/// Horizontal slider. Drag with the mouse, or Left / Right (d-pad) while focused.
class UiSlider : public UiNode {
public:
    UiSlider(float min = 0.0f, float max = 1.0f, float value = 0.0f, float step = 0.0f);
    const char* typeName() const override { return "slider"; }
    float value() const override { return m_value; }
    /// Clamped to [min, max] and snapped to step; onChange only via user input.
    void setValue(float v) override;
    float min = 0.0f, max = 1.0f;
    float step = 0.0f;    // 0 = continuous (keyboard then moves 5% per press)
    bool showValue = true; // number to the right
    int decimals = 0;      // of the shown value; percent when min=0, max=1 and decimals = 0
    /// Maps a pixel x position on the track to a value (used by dragging; public for tests).
    float valueAt(float pixelX) const;

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    void pointerDown(UiContext& ctx, vec2 pixel) override;
    void pointerDrag(UiContext& ctx, vec2 pixel) override;
    void pointerUp(UiContext& ctx, vec2 pixel, bool inside) override;
    bool navigate(UiContext& ctx, int dx, int dy) override;
    void activate(UiContext&) override {}

private:
    UiRect trackRect() const; // pixels
    void userSet(float v);
    std::string valueText() const;
    float m_value = 0.0f;
};

/// Bar filled to value() in 0..1 (health, loading). The fill eases toward the value.
class UiProgressBar : public UiNode {
public:
    explicit UiProgressBar(float value = 0.0f);
    const char* typeName() const override { return "progress"; }
    float value() const override { return m_value; }
    void setValue(float v) override;
    vec4 fillColor{0.0f}; // alpha 0 = the style's accent
    bool showText = false; // "75%" or text() when set
    float smoothing = 10.0f; // 0 = jump
    float displayed() const { return m_shown; }

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    void update(UiContext& ctx, float dt) override;

private:
    float m_value = 0.0f;
    float m_shown = -1.0f;
};

/// Scrolling, clipped container (lists). Children lay out as usual but without a
/// limit on the main axis; the wheel, dragging the bar and focus changes scroll it.
class UiScrollView : public UiNode {
public:
    UiScrollView();
    const char* typeName() const override { return "scroll"; }
    float scroll() const { return m_scroll; }
    void setScroll(float s);
    float maxScroll() const;
    /// Scrolls the least amount that shows `child`'s rectangle (UI units).
    void scrollIntoView(const UiNode& child);
    float wheelSpeed = 60.0f; // UI units per wheel notch

protected:
    void applyTheme(const UiTheme& theme) override;
    void drawOver(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    bool clipsChildren() const override { return true; }
    vec2 scrollOffset() const override;
    bool isScrollView() const override { return true; }
    void update(UiContext& ctx, float dt) override;

private:
    friend class UiContext;
    float m_scroll = 0.0f;
};
using UiList = UiScrollView;

/// Single-line text field. Click (or focus + Enter / A) to type; Enter submits.
class UiTextInput : public UiNode {
public:
    explicit UiTextInput(std::string text = "", std::string placeholder = "");
    const char* typeName() const override { return "input"; }
    std::string placeholder;
    size_t maxLength = 64; // codepoints
    bool editing() const;

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    void update(UiContext& ctx, float dt) override;
    void activate(UiContext& ctx) override;

private:
    friend class UiContext;
    void typeText(std::string_view utf8);
    void backspace();
    float m_blink = 0.0f;
};

/// Picks one of several options; opens a list on activate. value() is the index.
class UiDropdown : public UiNode {
public:
    explicit UiDropdown(std::vector<std::string> options = {}, int selected = 0);
    const char* typeName() const override { return "dropdown"; }
    std::vector<std::string> options;
    int selected() const { return m_selected; }
    void select(int index, bool notify = false);
    float value() const override { return static_cast<float>(m_selected); }
    void setValue(float v) override { select(static_cast<int>(v)); }
    const std::string& text() const override;
    bool open() const { return m_open; }
    float maxListHeight = 320.0f;

protected:
    void applyTheme(const UiTheme& theme) override;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;
    void activate(UiContext& ctx) override;

private:
    friend class UiContext;
    int m_selected = 0;
    bool m_open = false;
};

/// Dialogue box: speaker name, typewriter text and optional choices.
///   box.say("Guard", "Halt! Who goes there?", {"A friend", "Nobody"});
///   box.onChoice([&](int i) { ... });   // -1 = continue (no choices)
/// Accept / click skips the reveal, then continues (or the choice buttons take focus).
class UiDialogueBox : public UiPanel {
public:
    UiDialogueBox();
    const char* typeName() const override { return "dialogue"; }
    void say(std::string speaker, std::string text, std::vector<std::string> choices = {});
    UiDialogueBox& onChoice(std::function<void(int)> fn) { m_onChoice = std::move(fn); return *this; }
    bool typing() const { return !m_typewriter.done(); }
    void skip() { m_typewriter.skip(); }
    Typewriter& typewriter() { return m_typewriter; }
    UiLabel& speakerLabel() { return *m_speaker; }
    UiLabel& bodyLabel() { return *m_body; }

protected:
    void update(UiContext& ctx, float dt) override;
    void activate(UiContext& ctx) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;

private:
    void choose(int i);
    Typewriter m_typewriter;
    UiLabel* m_speaker = nullptr;
    UiLabel* m_body = nullptr;
    UiNode* m_choices = nullptr;
    std::vector<std::string> m_pendingChoices;
    std::function<void(int)> m_onChoice;
    bool m_choicesShown = false;
    float m_arrow = 0.0f;
};

} // namespace sd
