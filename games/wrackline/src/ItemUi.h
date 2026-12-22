#pragma once
// How things you own look on every screen that shows them: colours, a slot, a button, a bar.
#include "Pack.h"

namespace wl {

// The cream of the HUD page. No amber anywhere here: that means a weak point.
inline const vec4 kCream = color::hex(0xece9e2, 1.0f), kSoft = color::hex(0xb4b6b2, 1.0f), kInk = color::hex(0x14181a, 1.0f);
inline const vec4 kPanel = vec4(0.035f, 0.045f, 0.05f, 0.90f), kTrack = vec4(1.0f, 1.0f, 1.0f, 0.16f);
inline const vec2 kSlot(116.0f, 100.0f); // units
inline constexpr float kGap = 8.0f;
inline constexpr float kDragStart = 6.0f; // units the mouse moves before a press becomes a drag

std::string number(const char* format, double v);
std::string kilos(float kg); // "2.5 kg", and "0.02 kg" for something that light
vec4 kindColour(ItemKind k);
std::string nameOf(const LootData& data, const Stack& s, int count = 0); // "Bolts x4"; count 0: all of them
// Two short lines: what it is and weighs, and what it does.
std::string aboutItem(const LootData& data, const Stack& s);
std::string whatItDoes(const LootData& data, const Stack& s);

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false);
void setText(UiLabel& l, const std::string& t); // only when it changed
void flat(UiNode& n, vec4 back, float radius);
void buttonLook(UiStyle& s);
UiButton& button(UiNode& parent, const std::string& text, float size = 21.0f); // in that look

struct Bar : UiNode {
    float share = 0.0f;
    const char* typeName() const override { return "bar"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;
};

// A slot. What a press does is up to whoever derives from it.
struct SlotBox : UiButton {
    explicit SlotBox(vec2 size = kSlot);
    // `out` of them are in the hand. `use` names an empty slot that is for something: "Gun".
    void show(const LootData& data, const Stack& s, int out = 0, const std::string& use = {});
    void setHigh(float units);
    void applyTheme(const UiTheme& theme) override;

private:
    UiNode* m_kind;
    UiLabel *m_name, *m_count, *m_kg;
};

} // namespace wl
