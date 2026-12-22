#include "ItemUi.h"
#include <algorithm>
#include <cstdio>

namespace wl {

std::string number(const char* format, double v) {
    char b[32];
    std::snprintf(b, sizeof(b), format, v);
    return b;
}
std::string kilos(float kg) { return number(kg > 0.0f && kg < 0.095f ? "%.2f kg" : "%.1f kg", kg); }

vec4 kindColour(ItemKind k) {
    switch (k) {
    case ItemKind::Scrap: return color::hex(0x9b958b, 1.0f);
    case ItemKind::Part: return color::hex(0x6f8791, 1.0f);
    case ItemKind::Mod: return color::hex(0xdfe4e6, 1.0f);
    case ItemKind::Power: return color::hex(0x6fa9c9, 1.0f);
    case ItemKind::Goods: return color::hex(0xc07a6c, 1.0f);
    case ItemKind::Gun:
    case ItemKind::Ammo: return color::hex(0x7f93a8, 1.0f);
    case ItemKind::Aid: return color::hex(0xc9605a, 1.0f);
    case ItemKind::Gadget:
    case ItemKind::Tool:
    case ItemKind::Key: return color::hex(0x7ea58c, 1.0f);
    case ItemKind::Pack:
    case ItemKind::Wear: return color::hex(0x8c8a6e, 1.0f);
    default: return color::hex(0xe6e0cf, 1.0f);
    }
}

std::string nameOf(const LootData& data, const Stack& s, int count) {
    const ItemDef* d = data.find(s.item);
    const int n = count > 0 ? count : s.count;
    return (d ? d->name : s.item) + (n > 1 ? " x" + std::to_string(n) : "");
}

std::string aboutItem(const LootData& data, const Stack& s) {
    const ItemDef* d = data.find(s.item);
    if (!d) return {};
    std::string about = std::string(kindName(d->kind)) + ", " + kilos(s.count > 1 ? d->kg : kgOf(data, s)) + (s.count > 1 || d->stack > 1 ? " each" : "");
    if (s.count > 1) about += ", " + kilos(kgOf(data, s)) + " together";
    about += d->stack > 1 ? ". Up to " + std::to_string(d->stack) + " in a slot." : ". One in a slot.";
    if (s.free > 0) about += s.free < s.count ? " " + std::to_string(s.free) + " from the free kit." : " From the free kit.";
    return about;
}

std::string whatItDoes(const LootData& data, const Stack& s) {
    const ItemDef* d = data.find(s.item);
    if (!d) return {};
    std::string t = d->gain;
    if (!d->cost.empty()) t += ". " + d->cost;
    if (d->kind == ItemKind::Pack) t = std::to_string(d->slots) + " slots, up to " + number("%.0f kg", d->most);
    if (d->kind == ItemKind::Ammo)
        if (const ItemDef* gun = data.find(d->gun)) t = "For the " + gun->name;
    if (d->kind == ItemKind::Gun) {
        for (const std::string& m : s.mods) {
            const ItemDef* part = data.find(m);
            t += (t.empty() ? "With " : ", ") + (part ? part->name.substr(0, part->name.find(',')) : m);
        }
        if (t.empty()) t = "Standard parts";
        if (s.rounds > 0) t += ", " + std::to_string(s.rounds) + " rounds in it";
    }
    if (!t.empty()) t += ".";
    return t;
}

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold) {
    UiLabel& l = parent.add<UiLabel>(text);
    l.setFontSize(size).setColor(colour);
    l.rich = false;
    l.bold = bold;
    return l;
}
void setText(UiLabel& l, const std::string& t) {
    if (l.text() != t) l.setText(t);
}
void flat(UiNode& n, vec4 back, float radius) {
    n.style.normal = {};
    n.style.normal.background = back;
    n.style.hover = n.style.pressed = n.style.focused = n.style.disabled = n.style.normal;
    n.style.shadowColor = vec4(0.0f);
    n.style.radius = radius;
}
void buttonLook(UiStyle& s) {
    s.radius = 6.0f;
    s.shadowColor = vec4(0.0f);
    s.normal = {};
    s.normal.background = vec4(1.0f, 1.0f, 1.0f, 0.05f);
    s.normal.text = kCream;
    s.normal.border = vec4(1.0f, 1.0f, 1.0f, 0.10f);
    s.normal.borderWidth = 1.5f;
    s.hover = s.normal;
    s.hover.background = vec4(1.0f, 1.0f, 1.0f, 0.11f);
    s.hover.border = vec4(vec3(kCream), 0.55f);
    s.pressed = s.focused = s.hover;
    s.focused.border = kCream;
    s.focused.borderWidth = 3.0f;
    s.disabled = s.normal;
    s.disabled.text = vec4(vec3(kSoft), 0.5f);
}
UiButton& button(UiNode& parent, const std::string& text, float size) {
    UiButton& b = parent.add<UiButton>(text);
    buttonLook(b.style);
    b.focusRing = false;
    b.style.fontSize = size;
    b.style.bold = true;
    b.setPadding(UiEdges(16.0f, 9.0f));
    return b;
}

void Bar::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    const vec2 at = p.rect.pos, size = p.rect.size;
    const float w = size.x * math::saturate(share), r = size.y * 0.5f;
    list.rect(at, size, {vec3(kTrack), kTrack.a * p.opacity}, r);
    if (w > 0.5f) list.rect(at, {std::max(w, size.y), size.y}, {vec3(kCream), p.opacity}, r);
}

SlotBox::SlotBox(vec2 size) {
    focusRing = false; // its border shows it, in cream
    setSize(px(size.x), px(size.y)).setPadding(UiEdges(10.0f, 6.0f, 6.0f, 6.0f));
    m_kind = &add<UiNode>();
    m_kind->anchorTo(anchor::TopLeft, {-6.0f, 1.0f}).setSize(px(3.0f), px(size.y - 14.0f));
    m_name = &label(*this, "", 17.0f, kCream);
    m_name->setHeight(fill());
    UiNode& foot = add<UiNode>();
    foot.row().setJustify(UiJustify::SpaceBetween);
    m_count = &label(foot, "", 17.0f, kCream, true);
    m_kg = &label(foot, "", 16.0f, kSoft);
    for (UiLabel* l : {m_count, m_kg}) l->wrap = false;
}
void SlotBox::setHigh(float units) {
    setHeight(px(units));
    m_kind->setHeight(px(units - 14.0f));
}
void SlotBox::applyTheme(const UiTheme& theme) {
    UiButton::applyTheme(theme);
    buttonLook(style);
}
void SlotBox::show(const LootData& data, const Stack& s, int out, const std::string& use) {
    const ItemDef* d = data.find(s.item);
    const int left = s.count - out;
    const bool some = d && !s.empty();
    Stack shown = s;
    if (left > 0) shown.count = left;
    std::string count = some && (left > 1 || (out > 0 && left > 0)) ? "x" + std::to_string(left) : "";
    if (some && !s.mods.empty()) count = "+" + std::to_string(s.mods.size()); // parts; their names are in the text beside
    const bool free = some && s.free == s.count;
    if (free && count.empty()) count = "Free";
    wl::setText(*m_name, some ? d->name : use);
    wl::setText(*m_count, count);
    wl::setText(*m_kg, !some ? "" : free && s.count > 1 ? "Free" : kilos(kgOf(data, shown)));
    m_kind->setVisible(some);
    if (some) flat(*m_kind, kindColour(d->kind), 1.5f);
    for (const auto& c : children()) c->opacity = some ? (left > 0 ? 1.0f : 0.35f) : 0.5f;
}

} // namespace wl
