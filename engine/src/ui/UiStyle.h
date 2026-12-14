#pragma once
// Look of UI widgets: a UiStyle per widget kind, with per-state visuals
// (normal / hover / pressed / focused / disabled), collected in a UiTheme.
//
//   UiTheme theme = UiTheme::dark();
//   theme.button.normal.background = color::hex(0x3355ffff);
//   ui.setTheme(theme);                 // every widget made after this uses it
//   button.style.radius = 20.0f;        // or tweak one widget's own copy
//
// Widgets blend between state visuals over UiStyle::transition seconds.
#include "audio/Audio.h"
#include "math/Math.h"
#include "render/Texture.h"
#include "ui/Font.h"

namespace sd {

/// What a widget looks like in one state. Sizes are in UI units (reference pixels).
struct UiVisual {
    vec4 background{0.0f};  // sRGB; alpha 0 = none
    vec4 border{0.0f};
    vec4 text{1.0f};
    vec4 accent{1.0f};      // slider fill, toggle knob, progress fill, caret, check mark
    float borderWidth = 0.0f;
    float scale = 1.0f;     // e.g. 0.97 when pressed
    vec2 offset{0.0f};      // e.g. (0, 2) when pressed

    static UiVisual lerp(const UiVisual& a, const UiVisual& b, float t);
};

struct UiStyle {
    UiVisual normal, hover, pressed, focused, disabled;
    float radius = 0.0f;           // corner radius
    vec4 shadowColor{0.0f};        // alpha 0 = no drop shadow
    vec2 shadowOffset{0.0f, 4.0f};
    float shadowBlur = 8.0f;
    float fontSize = 28.0f;
    bool bold = false;
    float transition = 0.08f;      // seconds to blend between states
    // Optional 9-slice background image (tinted by the state's background colour).
    TextureRef image;
    vec4 imageSlice{0.0f};         // border in texture pixels: left, top, right, bottom
    float imageScale = 1.0f;
    // Optional sounds on the UI bus (the "ui" alias of the voice bus).
    SoundRef hoverSound;
    SoundRef clickSound;
    float soundVolume = 0.6f;
};

struct UiTheme {
    FontRef font;  // nullptr: the context loads fonts/Inter-Regular.ttf
    FontRef bold;  // nullptr: fonts/Inter-SemiBold.ttf (falls back to font)
    vec4 accent{0.36f, 0.56f, 1.0f, 1.0f};
    vec4 focusRing{1.0f, 0.85f, 0.35f, 1.0f};
    float focusRingWidth = 3.0f;
    UiStyle panel, label, button, toggle, slider, progress, scroll, input, dropdown, tooltip, listItem, image;

    /// Dark translucent theme with a blue accent (the default).
    static UiTheme dark();
};

} // namespace sd
