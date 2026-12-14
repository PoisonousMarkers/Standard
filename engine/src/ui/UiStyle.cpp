#include "ui/UiStyle.h"

namespace sd {

UiVisual UiVisual::lerp(const UiVisual& a, const UiVisual& b, float t) {
    UiVisual v;
    v.background = glm::mix(a.background, b.background, t);
    v.border = glm::mix(a.border, b.border, t);
    v.text = glm::mix(a.text, b.text, t);
    v.accent = glm::mix(a.accent, b.accent, t);
    v.borderWidth = glm::mix(a.borderWidth, b.borderWidth, t);
    v.scale = glm::mix(a.scale, b.scale, t);
    v.offset = glm::mix(a.offset, b.offset, t);
    return v;
}

namespace {

void allStates(UiStyle& s, const UiVisual& v) { s.normal = s.hover = s.pressed = s.focused = s.disabled = v; }

vec4 withAlpha(vec4 c, float a) { return {c.r, c.g, c.b, a}; }

} // namespace

UiTheme UiTheme::dark() {
    UiTheme t;
    const vec4 accent = t.accent;
    const vec4 text(0.93f, 0.94f, 0.97f, 1.0f);
    const vec4 dimText(0.55f, 0.57f, 0.63f, 1.0f);

    // Panels: dark glass with a hairline border and a soft shadow.
    UiVisual panel;
    panel.background = vec4(0.075f, 0.085f, 0.11f, 0.94f);
    panel.border = vec4(1.0f, 1.0f, 1.0f, 0.08f);
    panel.borderWidth = 1.5f;
    panel.text = text;
    panel.accent = accent;
    allStates(t.panel, panel);
    t.panel.radius = 18.0f;
    t.panel.shadowColor = vec4(0.0f, 0.0f, 0.0f, 0.45f);
    t.panel.shadowOffset = vec2(0.0f, 10.0f);
    t.panel.shadowBlur = 28.0f;

    UiVisual label;
    label.text = text;
    allStates(t.label, label);
    t.label.disabled.text = dimText;
    t.label.fontSize = 28.0f;

    // Buttons.
    UiStyle& b = t.button;
    b.normal.background = vec4(0.17f, 0.19f, 0.25f, 1.0f);
    b.normal.border = vec4(1.0f, 1.0f, 1.0f, 0.10f);
    b.normal.borderWidth = 1.5f;
    b.normal.text = text;
    b.normal.accent = accent;
    b.hover = b.normal;
    b.hover.background = vec4(0.24f, 0.27f, 0.35f, 1.0f);
    b.hover.border = withAlpha(accent, 0.55f);
    b.pressed = b.hover;
    b.pressed.background = vec4(0.13f, 0.15f, 0.20f, 1.0f);
    b.pressed.scale = 0.97f;
    b.pressed.offset = vec2(0.0f, 1.0f);
    b.focused = b.hover;
    b.focused.background = vec4(0.22f, 0.30f, 0.48f, 1.0f);
    b.focused.border = accent;
    b.focused.borderWidth = 2.0f;
    b.focused.scale = 1.02f;
    b.disabled = b.normal;
    b.disabled.background = vec4(0.13f, 0.14f, 0.17f, 0.7f);
    b.disabled.text = dimText;
    b.radius = 12.0f;
    b.fontSize = 30.0f;
    b.bold = true;
    b.shadowColor = vec4(0.0f, 0.0f, 0.0f, 0.30f);
    b.shadowOffset = vec2(0.0f, 3.0f);
    b.shadowBlur = 8.0f;

    t.dropdown = b;
    t.dropdown.bold = false;
    t.dropdown.fontSize = 26.0f;
    t.dropdown.focused.scale = 1.0f;

    // Toggles: background = row highlight, border = track (off), accent = track (on).
    UiStyle& tg = t.toggle;
    tg.normal.background = vec4(0.0f);
    tg.normal.border = vec4(0.25f, 0.27f, 0.33f, 1.0f);
    tg.normal.accent = accent;
    tg.normal.text = text;
    tg.hover = tg.normal;
    tg.hover.background = vec4(1.0f, 1.0f, 1.0f, 0.05f);
    tg.pressed = tg.hover;
    tg.focused = tg.hover;
    tg.focused.background = withAlpha(accent, 0.16f);
    tg.disabled = tg.normal;
    tg.disabled.text = dimText;
    tg.radius = 10.0f;
    tg.fontSize = 26.0f;

    // Sliders: background = track, accent = fill, text = knob and value.
    UiStyle& sl = t.slider;
    sl.normal.background = vec4(0.22f, 0.24f, 0.30f, 1.0f);
    sl.normal.accent = accent;
    sl.normal.text = text;
    sl.hover = sl.normal;
    sl.hover.accent = glm::mix(accent, vec4(1.0f), 0.15f);
    sl.pressed = sl.hover;
    sl.focused = sl.hover;
    sl.disabled = sl.normal;
    sl.disabled.accent = dimText;
    sl.disabled.text = dimText;
    sl.radius = 4.0f;
    sl.fontSize = 24.0f;

    UiVisual pr;
    pr.background = vec4(0.0f, 0.0f, 0.0f, 0.45f);
    pr.border = vec4(1.0f, 1.0f, 1.0f, 0.12f);
    pr.borderWidth = 1.5f;
    pr.accent = vec4(0.35f, 0.85f, 0.45f, 1.0f);
    pr.text = text;
    allStates(t.progress, pr);
    t.progress.radius = 8.0f;
    t.progress.fontSize = 20.0f;

    UiVisual sc;
    sc.background = vec4(0.0f, 0.0f, 0.0f, 0.18f);
    sc.accent = vec4(1.0f, 1.0f, 1.0f, 0.28f); // scroll bar
    sc.text = text;
    allStates(t.scroll, sc);
    t.scroll.radius = 12.0f;

    UiStyle& in = t.input;
    in.normal.background = vec4(0.05f, 0.06f, 0.08f, 1.0f);
    in.normal.border = vec4(1.0f, 1.0f, 1.0f, 0.12f);
    in.normal.borderWidth = 1.5f;
    in.normal.text = text;
    in.normal.accent = accent;
    in.hover = in.normal;
    in.hover.border = vec4(1.0f, 1.0f, 1.0f, 0.25f);
    in.pressed = in.hover;
    in.focused = in.normal;
    in.focused.border = accent;
    in.focused.borderWidth = 2.0f;
    in.disabled = in.normal;
    in.disabled.text = dimText;
    in.radius = 10.0f;
    in.fontSize = 26.0f;

    UiVisual tip;
    tip.background = vec4(0.03f, 0.035f, 0.05f, 0.96f);
    tip.border = vec4(1.0f, 1.0f, 1.0f, 0.16f);
    tip.borderWidth = 1.0f;
    tip.text = text;
    allStates(t.tooltip, tip);
    t.tooltip.radius = 8.0f;
    t.tooltip.fontSize = 22.0f;
    t.tooltip.shadowColor = vec4(0.0f, 0.0f, 0.0f, 0.5f);
    t.tooltip.shadowBlur = 12.0f;

    UiStyle& li = t.listItem;
    li.normal.background = vec4(0.0f);
    li.normal.text = text;
    li.hover = li.normal;
    li.hover.background = vec4(1.0f, 1.0f, 1.0f, 0.07f);
    li.pressed = li.hover;
    li.focused = li.normal;
    li.focused.background = withAlpha(accent, 0.30f);
    li.disabled = li.normal;
    li.disabled.text = dimText;
    li.radius = 8.0f;
    li.fontSize = 24.0f;

    UiVisual img;
    img.background = vec4(1.0f);
    allStates(t.image, img);
    return t;
}

} // namespace sd
