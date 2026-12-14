#pragma once
// Editor look: fonts (Inter + Font Awesome 6 icons merged in), the dark / light
// themes, the play-mode tint and a few drawing helpers shared by the editor chrome.
#include "EditorIcons.h"
#include "Prefs.h"
#include <imgui.h>
#include <string>

namespace sd::editor::theme {

struct Fonts {
    ImFont* regular = nullptr; // Inter Regular + icons (the default font)
    ImFont* bold = nullptr;    // Inter SemiBold + icons (headers, emphasis)
    bool loaded = false;       // false: the files were missing and ImGui's default font is used
    bool icons = false;        // the icon font is merged in
    std::string dir;           // where the font files were found
};
Fonts& fonts();

inline constexpr float kFontSize = 15.0f; // base UI font size (before UI / DPI scale)

// Loads the fonts into the current ImGui context (call once after CreateContext).
// Looks in <exe dir>/fonts, then the source tree's editor/fonts.
void loadFonts();

// Rebuilds ImGuiStyle from the prefs (theme, accent, sizes) and applies the scale
// (display DPI * prefs.uiScale). Safe between frames.
void apply(const EditorPrefs& prefs, float dpiScale);

// Called every frame before NewFrame: blends the chrome colours towards the
// play tint while playing (a no-op when nothing changed).
void setPlayTint(const EditorPrefs& prefs, bool playing);

// Palette of the current theme, for custom drawing.
struct Palette {
    ImVec4 accent, accentHover, accentActive;
    ImVec4 chrome;     // menu bar / toolbar / status bar background
    ImVec4 chromeEdge; // line under the toolbar
    ImVec4 text, textDim, textFaint;
    ImVec4 play, pause, warn, error, success;
    ImVec4 buttonOn;   // toggled toolbar button
    ImVec4 tintedChrome; // chrome with the play tint (== chrome in edit mode)
};
const Palette& palette();

ImU32 u32(const ImVec4& c, float alphaMul = 1.0f);
ImVec4 mix(const ImVec4& a, const ImVec4& b, float t);

// "Icon  Label" helper for widgets that take a single label.
std::string label(const char* icon, const char* text);

// Neutral (non-accent) colours for section headers such as the Inspector's
// component headers, so they don't look selected. Pair with popHeaderColors().
void pushHeaderColors();
void popHeaderColors();
// Icon for a component's header (ICON_FA_PUZZLE_PIECE for unknown ones).
const char* componentIcon(const std::string& componentName);
// "<icon>  Name###Name" for a component header (the id doesn't depend on the icon).
std::string componentHeaderLabel(const std::string& componentName);

} // namespace sd::editor::theme
