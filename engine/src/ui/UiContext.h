#pragma once
// UiContext: owns a tree of UI nodes, lays it out at a reference resolution, routes
// mouse / keyboard / gamepad input to it and draws it. Every Scene has one (Scene::ui(),
// fed and drawn by the Application); you can also run one by hand (tests, tools):
//   ui.update(input, screenSize, dt);   // before gameplay reads input
//   ui.render(renderer);                // or ui.draw(drawList, screenSize)
//
// Scaling: layout happens in UI units at the reference resolution (1920x1080 by
// default) and is scaled to the window: scale = (w / refW)^(1 - match) * (h / refH)^match,
// so match 0 follows the width, 1 the height, 0.5 (default) a blend of both.
//
// Input:
//   mouse     hover, press / release with capture (sliders keep dragging outside),
//             wheel scrolls the scroll view under the cursor. While the cursor is over
//             a widget or panel (or something is captured) Input::blockMouse() hides
//             the mouse buttons and wheel from gameplay for the frame.
//   keys/pad  arrows / d-pad / left stick move focus by geometry (to the nearest
//             focusable widget in that direction), Tab / Shift+Tab in tree order,
//             Enter / Space / A activate (Space only while the focus ring shows, so a
//             mouse user's Space stays the game's), Esc / B go back (the focused node's onBack,
//             then its ancestors', then UiContext::onBack). Keys and buttons the UI
//             uses are consumed (Input::consumePress) so gameplay doesn't see them.
//   modal     while a modal node is shown, focus and clicks stay inside it.
#include "core/Tween.h"
#include "ui/UiNode.h"
#include "ui/UiWidgets.h"
#include <unordered_map>

namespace sd {

class Audio;
class Input;
class Renderer;

class UiContext {
public:
    UiContext();
    ~UiContext();
    UiContext(const UiContext&) = delete;
    UiContext& operator=(const UiContext&) = delete;

    /// The root fills the screen (in UI units); add your screens and HUD to it.
    UiNode& root() { return *m_root; }

    // --- Scaling ---
    /// `matchWhenWider`: the same for screens wider than the reference; below 0: no other. With 1 an ultrawide screen shows
    /// everything as large as an ordinary one of its height does, with more room at the sides.
    void setReferenceResolution(vec2 size, float matchWidthOrHeight = 0.5f, float matchWhenWider = -1.0f);
    vec2 referenceResolution() const { return m_reference; }
    /// Pixels per UI unit for the current screen size.
    float scale() const { return m_scale; }
    vec2 screenSize() const { return m_screen; }
    /// Screen size in UI units (the root's size).
    vec2 size() const { return m_screen / m_scale; }
    static float computeScale(vec2 screen, vec2 reference, float match, float matchWhenWider = -1.0f);

    // --- Theme and fonts ---
    const UiTheme& theme() const { return m_theme; }
    /// Sets the theme; restyle re-applies it to every existing widget (losing per-widget changes).
    void setTheme(const UiTheme& theme, bool restyle = true);
    /// The theme's fonts, loading Inter from the assets on first use (nullptr if missing).
    const FontRef& font();
    const FontRef& boldFont();
    void setAudio(Audio* audio) { m_audio = audio; }
    Audio* audio() const { return m_audio; }

    // --- Per frame ---
    void update(Input& input, vec2 screenSize, float dt);
    /// Lays the tree out for a screen size (update and draw do this themselves).
    void layout(vec2 screenSize);
    void render(Renderer& renderer);
    void draw(UiDrawList& list, vec2 screenSize);

    // --- Focus and input state ---
    UiNode* focused() const { return m_focused; }
    void setFocus(UiNode* node);
    /// Show the focus ring (the player uses keys or a gamepad).
    bool focusVisible() const { return m_focusVisible; }
    void setFocusVisible(bool v) { m_focusVisible = v; }
    UiNode* hovered() const { return m_hovered; }
    UiNode* captured() const { return m_captured; }
    /// The cursor was over a blocking widget (or something was captured) at the last update.
    bool mouseOverUi() const { return m_mouseOverUi; }
    /// Topmost visible interactive node at a pixel (respects clipping and modals).
    UiNode* hitTest(vec2 pixel);
    /// Moves focus by geometry; dx / dy are -1, 0 or 1. False if nothing is that way.
    bool navigate(int dx, int dy);
    /// Moves focus in tree order (Tab / Shift+Tab), wrapping around.
    bool focusNext(bool backwards = false);
    /// Esc / B: closes a popup, else asks onBack handlers. True if something handled it.
    bool back();
    /// Called when nothing else handles Back. Return true if handled.
    std::function<bool()> onBack;
    /// Widgets that may receive focus right now (visible, enabled, inside the top modal).
    std::vector<UiNode*> focusableNodes();
    /// Focuses the first focusable widget if nothing is focused (call after opening a menu).
    void focusFirst();

    // --- Lookup ---
    UiNode* find(std::string_view id) { return m_root->find(id); }
    template <typename T> T* find(std::string_view id) { return dynamic_cast<T*>(find(id)); }
    UiNode* byHandle(u32 handle) const;

    /// Tweens for show / hide animations (updated by update()).
    Tweens& tweens() { return m_tweens; }

    // --- Popups (dropdown lists) ---
    /// Shows content above everything else, positioned at a pixel rectangle's bottom-left
    /// (flipped above it if there is no room). Focus moves into it; Back or a click
    /// outside closes it.
    void openPopup(UiNode& owner, std::unique_ptr<UiNode> content);
    void closePopup();
    UiNode* popup() const { return m_popupContent; }

    // --- Tooltips ---
    float tooltipDelay = 0.5f;
    /// The tooltip text being shown ("" if none).
    const std::string& activeTooltip() const { return m_tooltipText; }

    // Keyboard / gamepad navigation key repeat.
    float repeatDelay = 0.4f;
    float repeatInterval = 0.08f;

    void playSound(const SoundRef& sound, float volume);
    float time() const { return m_time; }

private:
    friend class UiNode;
    void registerNode(UiNode& n);
    void unregisterNode(UiNode& n);
    void collectRemoved(UiNode& n);
    vec2 measure(UiNode& n, vec2 avail);
    void arrange(UiNode& n, const UiRect& rect);
    void arrangeFlow(UiNode& n, const UiRect& inner);
    void updateScreen(UiNode& n, float s, vec2 t, const UiRect& clip, float parentOpacity);
    void updateNodes(UiNode& n, float dt);
    void drawNode(UiNode& n, UiDrawList& list, float opacity);
    void drawTooltip(UiDrawList& list);
    UiNode* hitNode(UiNode& n, vec2 p);
    UiNode* scope();
    void collectFocusable(UiNode& n, std::vector<UiNode*>& out);
    void handleMouse(Input& input);
    void handleKeys(Input& input, float dt);
    void layoutPopup();

    std::unique_ptr<UiNode> m_root;
    std::unique_ptr<UiNode> m_popupLayer; // drawn and hit-tested above the root
    UiNode* m_popupContent = nullptr;
    UiNode* m_popupOwner = nullptr;
    UiTheme m_theme;
    bool m_fontsLoaded = false;
    Audio* m_audio = nullptr;
    Tweens m_tweens;
    std::unordered_map<u32, UiNode*> m_nodes;

    vec2 m_reference{1920.0f, 1080.0f};
    float m_match = 0.5f, m_matchWider = -1.0f;
    float m_scale = 1.0f;
    vec2 m_screen{1920.0f, 1080.0f};
    float m_time = 0.0f;

    UiNode* m_focused = nullptr;
    UiNode* m_hovered = nullptr;
    UiNode* m_captured = nullptr;
    bool m_focusVisible = false;
    bool m_mouseOverUi = false;
    vec2 m_lastMouse{-1.0f};
    UiNode* m_lastHoverSound = nullptr;

    // Navigation repeat.
    ivec2 m_heldDir{0};
    float m_heldTime = 0.0f;
    float m_repeatTimer = 0.0f;
    float m_backspaceTime = 0.0f;

    // Tooltips.
    UiNode* m_tooltipNode = nullptr;
    float m_tooltipTimer = 0.0f;
    std::string m_tooltipText;
    vec2 m_tooltipAt{0.0f};
};

} // namespace sd
