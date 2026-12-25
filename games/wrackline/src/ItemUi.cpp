#include "ItemUi.h"
#include <filesystem>
#include "GunLevels.h"
#include "Fittings.h"
#include "ItemShots.h"
#include <Standard.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>

namespace wl {

namespace {
Renderer* g_renderer = nullptr; // the application's, which outlives every scene
// The pictures used so far. They belong to a node of the scene, so they go before the renderer does.
using Pictures = std::map<std::string, TextureRef>;
std::weak_ptr<Pictures> g_pictures;
std::weak_ptr<ItemShots> g_shots;
struct PictureKeeper : UiNode {
    std::shared_ptr<Pictures> pictures = std::make_shared<Pictures>();
    std::shared_ptr<ItemShots> shots;
    void update(UiContext&, float) override { shots->frame(); }
    std::vector<TextureRef> ahead; // read in the background, so that opening the pack doesn't have to
};
std::weak_ptr<Font> g_titleFont; // the titles on the screen keep it

FontRef titleFont() {
    if (FontRef f = g_titleFont.lock()) return f;
    if (!g_renderer) return nullptr;
    FontRef f = Font::load("fonts/Jost-SemiBold.ttf");
    g_titleFont = f;
    return f;
}
void slice(UiStyle& s, const char* file, float border, float scale) {
    s.image = art(file);
    s.imageSlice = vec4(border);
    s.imageScale = scale;
}
// A border drawn over a picture, which has none of its own.
void outline(UiDrawList& list, const UiPaint& p) {
    const UiVisual& v = p.visual;
    if (v.borderWidth > 0.0f && v.border.a > 0.0f) drawEdge(list, p.rect, p.scale, {vec3(v.border), v.border.a * p.opacity});
}
void tint(UiStyle& s, float normal, float over) { // of a surface that is a picture
    s.normal.background = {vec3(normal), 1.0f};
    s.hover.background = s.pressed.background = s.focused.background = {vec3(over), 1.0f};
    s.disabled.background = {vec3(normal * 0.8f), 0.7f};
}
} // namespace

void useArt(Scene& scene) {
    g_renderer = &scene.app().renderer();
    PictureKeeper& keeper = scene.ui().root().add<PictureKeeper>();
    keeper.layout.absolute = true;
    keeper.setSize(px(0.0f), px(0.0f)); // there, so that it knows of every frame, and nothing to see
    keeper.shots = std::make_shared<ItemShots>(*g_renderer);
    g_shots = keeper.shots;
    g_pictures = keeper.pictures;
    for (const char* folder : {"ui/items/", "ui/signs/"}) {
        std::error_code none;
        for (const auto& f : std::filesystem::directory_iterator(assets::path(folder), none))
            if (f.path().extension() == ".png") keeper.ahead.push_back(g_renderer->loadTextureAsync(folder + f.path().filename().string()));
    }
}
TextureRef art(const std::string& file) {
    const std::shared_ptr<Pictures> kept = g_pictures.lock();
    if (!kept || file.empty()) return nullptr;
    const auto [it, isNew] = kept->try_emplace(file);
    if (isNew) it->second = g_renderer->loadTexture("ui/" + file);
    return it->second;
}
TextureRef sign(const std::string& name) { return name.empty() ? nullptr : art("signs/" + name + ".png"); }
TextureRef pictureOf(const std::string& item) { return item.empty() ? nullptr : art("items/icon_" + item + ".png"); }

void drawPicture(UiDrawList& list, const TextureRef& image, UiRect box, vec4 tint, float opacity) {
    if (!image || image->height() == 0 || box.size.x <= 0.0f || box.size.y <= 0.0f) return;
    const float aspect = static_cast<float>(image->width()) / static_cast<float>(image->height());
    const vec2 size = box.size.x > box.size.y * aspect ? vec2(box.size.y * aspect, box.size.y) : vec2(box.size.x, box.size.x / aspect);
    list.image(image.get(), box.pos + (box.size - size) * 0.5f, size, {vec3(tint), tint.a * opacity});
}

bool isCore(const ItemDef* d) { return d && d->kind == ItemKind::Core; }

void drawCore(UiDrawList& list, const TextureRef& image, UiRect box, float opacity) {
    const float size = std::min(box.size.x, box.size.y);
    if (size <= 0.0f) return;
    if (const TextureRef glow = art("glow.png")) {
        const vec2 light = box.size * 1.25f;
        list.image(glow.get(), box.center() - light * 0.5f, light, {vec3(kCore), 0.85f * opacity});
    }
    if (image) return drawPicture(list, image, box, vec4(1.0f), opacity);
    // STAND-IN until there is a picture: a lit ball in a ring, held by four pins.
    const vec4 violet(vec3(kCore), opacity);
    const auto disc = [&](float across, vec4 fill, float border) {
        const float d = size * across;
        list.rect(box.center() - vec2(0.5f * d), vec2(d), fill, 0.5f * d, border, violet);
    };
    const float line = std::max(1.0f, size * 0.045f);
    for (const vec2 way : {vec2(0.7f, 0.7f), vec2(-0.7f, 0.7f), vec2(0.7f, -0.7f), vec2(-0.7f, -0.7f)}) list.line(box.center() + way * size * 0.32f, box.center() + way * size * 0.43f, violet, 2.0f * line);
    disc(0.66f, {vec3(kInk), 0.8f * opacity}, line);
    disc(0.30f, violet, 0.0f);
}

ItemShots* shots() { return g_shots.lock().get(); }
TextureRef lookOf(const Stack& s) {
    if (s.item.empty()) return nullptr;
    if (ItemShots* all = shots())
        if (TextureRef own = all->of(s.item, s.mods)) return own;
    return pictureOf(s.item);
}

void drawThing(UiDrawList& list, const TextureRef& image, UiRect box, float opacity, float pixels, int count) {
    if (!image || image->height() == 0 || box.empty()) return;
    const int copies = count >= 6 ? 4 : count >= 3 ? 3 : count == 2 ? 2 : 1;
    const float aspect = static_cast<float>(image->width()) / static_cast<float>(image->height());
    // The front one lies lower and to the left; each one behind it is a step further up and to the right.
    const float less = 1.0f - 0.105f * static_cast<float>(copies - 1);
    const vec2 room = box.size * less, step = (box.size - room) / std::max(static_cast<float>(copies - 1), 1.0f);
    const vec2 size = room.x > room.y * aspect ? vec2(room.y * aspect, room.y) : vec2(room.x, room.x / aspect);
    for (int i = copies - 1; i >= 0; --i) {
        const float k = static_cast<float>(i);
        const vec2 at = box.pos + vec2(k * step.x, static_cast<float>(copies - 1 - i) * step.y) + (room - size) * 0.5f;
        // Close to what it lies on the shadow is dark and sharp, and it runs out to the right.
        list.image(image.get(), at + vec2(5.0f, 7.0f) * pixels, size, {0.0f, 0.0f, 0.0f, 0.30f * opacity});
        list.image(image.get(), at + vec2(2.0f, 3.0f) * pixels, size, {0.0f, 0.0f, 0.0f, 0.42f * opacity});
        list.image(image.get(), at, size, {vec3(1.0f - 0.17f * k), opacity});
    }
}

void drawFill(UiDrawList& list, UiRect box, int count, int most, float pixels, float opacity) {
    if (most <= 1 || box.empty()) return;
    const vec4 full(vec3(kCream), 0.92f * opacity), none(0.0f, 0.0f, 0.0f, 0.50f * opacity);
    if (most > 12) {
        const float line = std::max(1.0f, std::round(pixels));
        list.rect(box.pos, box.size, none, 1.0f);
        if (count > 0) list.rect(box.pos + vec2(0.0f, 0.0f), {std::max(box.size.x * math::saturate(static_cast<float>(count) / static_cast<float>(most)), line), box.size.y}, full, 1.0f);
        return;
    }
    const float gap = std::max(1.0f, std::round(2.0f * pixels)), each = (box.size.x - gap * static_cast<float>(most - 1)) / static_cast<float>(most);
    for (int i = 0; i < most; ++i) list.rect({box.pos.x + static_cast<float>(i) * (each + gap), box.pos.y}, {each, box.size.y}, i < count ? full : none, 1.0f);
}

void drawChits(UiDrawList& list, vec2 foot, i64 money, float pixels, float opacity) {
    const TextureRef one = art("chit.png");
    if (!one || money <= 0) return;
    // More and more slowly: 1 chit is one token, 100 a dozen, 1000 three full piles.
    const int tokens = std::clamp(static_cast<int>(std::round(3.0 * std::pow(static_cast<double>(money), 0.32) - 2.0)), 1, 30);
    const vec2 size = vec2(48.0f, 33.0f) * pixels;
    constexpr int kHigh = 9;
    const int piles = (tokens + kHigh - 1) / kHigh;
    for (int p = piles - 1; p >= 0; --p) {
        const int high = p + 1 < piles ? kHigh : tokens - p * kHigh;
        const vec2 at = foot + vec2(static_cast<float>(p) * 40.0f, p % 2 ? -12.0f : 0.0f) * pixels;
        list.shadow(at + vec2(-0.45f * size.x, -0.55f * size.y), {size.x, 0.6f * size.y}, {0.0f, 0.0f, 0.0f, 0.5f * opacity}, 0.3f * size.y, 8.0f * pixels);
        for (int i = 0; i < high; ++i) // not one is quite on top of the other
            list.image(one.get(), at + vec2(-0.5f * size.x + static_cast<float>((i * 7 + p * 3) % 5 - 2) * 0.7f * pixels, -size.y - static_cast<float>(i) * 6.4f * pixels), size, {1.0f, 1.0f, 1.0f, opacity});
    }
}

void drawCover(UiDrawList& list, const TextureRef& image, UiRect box, vec2 middle, vec4 tint, float opacity, float radius) {
    if (!image || image->height() == 0 || box.size.x <= 0.0f || box.size.y <= 0.0f) return;
    const float aspect = static_cast<float>(image->width()) / static_cast<float>(image->height()), wide = box.size.x / box.size.y;
    const vec2 part = wide > aspect ? vec2(1.0f, aspect / wide) : vec2(wide / aspect, 1.0f); // of the picture that is seen
    const vec2 from = glm::clamp(middle - part * 0.5f, vec2(0.0f), vec2(1.0f) - part);
    list.image(image.get(), box.pos, box.size, {vec3(tint), tint.a * opacity}, from, from + part, radius);
}

void Picture::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    const UiRect rect = behind && parent() ? parent()->screenRect() : p.rect;
    if (core) drawCore(list, image, rect, p.opacity);
    else if (fit == Fit::Whole) drawPicture(list, image, rect, tint, p.opacity);
    else if (fit == Fit::Cover) drawCover(list, image, rect, middle, tint, p.opacity, radius * p.scale);
    else if (image) list.image(image.get(), rect.pos, rect.size, {vec3(tint), tint.a * p.opacity}, vec2(0.0f), vec2(1.0f), radius * p.scale);
}
Picture& picture(UiNode& parent, TextureRef image, vec2 size, vec4 tint) {
    Picture& i = parent.add<Picture>();
    i.image = std::move(image);
    i.tint = tint;
    i.setSize(px(size.x), px(size.y));
    return i;
}
Picture& backdrop(UiNode& parent, const std::string& file, vec2 middle, float radius) {
    Picture& i = picture(parent, art(file), vec2(0.0f));
    i.layout.absolute = true;
    i.fit = Picture::Fit::Cover;
    i.behind = true;
    i.middle = middle;
    i.radius = radius;
    i.setSize(percent(100), percent(100));
    return i;
}

void shade(UiNode& parent, float most, bool fromLeft, float radius) {
    Picture& i = backdrop(parent, fromLeft ? "fade_side.png" : "fade.png", vec2(0.5f), radius);
    i.fit = Picture::Fit::Stretch;
    i.tint = vec4(vec3(kInk), most);
}

TextFormat Title::format(UiContext& ctx) const {
    TextFormat f = textFormat(ctx, size);
    f.font = m_font ? m_font : ctx.boldFont();
    f.color = colour;
    f.rich = false;
    return f;
}
vec2 Title::measureContent(UiContext& ctx, float) {
    if (!m_font) m_font = titleFont();
    return layoutTextCached(m_text, format(ctx)).size;
}
void Title::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    list.text(layoutTextCached(m_text, format(ctx)), glm::round(p.rect.pos), p.opacity, static_cast<size_t>(-1), p.scale);
}
Title& title(UiNode& parent, const std::string& text, float size, vec4 colour) {
    Title& t = parent.add<Title>();
    t.size = size;
    t.colour = colour;
    t.setText(text);
    return t;
}

namespace {
void surface(UiNode& n, vec4 plain, const char* file, float border, Surface what) {
    flat(n, plain, 6.0f);
    slice(n.style, file, border, 0.62f);
    if (n.style.image) // it has its own colour
        for (UiVisual* v : {&n.style.normal, &n.style.hover, &n.style.pressed, &n.style.focused, &n.style.disabled}) v->background = vec4(1.0f);
    face(n, what);
}
} // namespace
void panelLook(UiNode& n) { surface(n, kPanel, "panel.png", 52.0f, Surface::Glass); }
void stripLook(UiNode& n) { surface(n, kPanel, "strip.png", 16.0f, Surface::Glass); }
void plateLook(UiNode& n, bool rivets) { rivets ? surface(n, kCeramic, "plate.png", 38.0f, Surface::Plate) : surface(n, kCeramic, "chip.png", 16.0f, Surface::Chip); }
void wellLook(UiNode& n) {
    flat(n, color::hex(0x2a3033, 1.0f), 5.0f);
    slice(n.style, "well.png", 14.0f, 0.62f);
    if (n.style.image)
        for (UiVisual* v : {&n.style.normal, &n.style.hover, &n.style.pressed, &n.style.focused, &n.style.disabled}) v->background = vec4(1.0f);
    backdrop(n, "glow.png").tint = vec4(0.80f, 0.86f, 0.90f, 0.30f); // so that something black can be seen in it
}
void ceramicLook(UiStyle& s) {
    s.radius = 6.0f;
    s.shadowColor = vec4(0.0f);
    slice(s, "chip.png", 16.0f, 0.62f);
    const vec4 face = s.image ? vec4(1.0f) : kCeramic;
    s.normal = {};
    s.normal.background = {vec3(face) * 0.93f, 1.0f};
    s.normal.text = kInk;
    s.hover = s.normal;
    s.hover.background = face;
    s.pressed = s.hover;
    s.focused = s.hover;
    s.focused.border = kPlayer;
    s.focused.borderWidth = 3.0f;
    s.disabled = s.normal;
    s.disabled.text = kInkSoft;
}
void darkLook(UiStyle& s) {
    buttonLook(s);
    if (s.image) return tint(s, 0.58f, 0.95f);
    s.normal.background = {vec3(kInk), 0.94f};
    s.normal.border = vec4(vec3(kInk), 1.0f);
    s.hover = s.normal;
    s.hover.background = color::hex(0x2b3336, 1.0f);
    s.pressed = s.focused = s.hover;
    s.focused.border = kPlayer;
    s.focused.borderWidth = 3.0f;
    s.disabled = s.normal;
    s.disabled.text = kSoft;
}
Picture& vents(UiNode& parent, float height) { return picture(parent, art("vents.png"), {height * 1.5f, height}); }

void SignButton::setSign(const std::string& name) { icon = sign(name); }
void SignButton::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiButton::draw(ctx, list, p);
    if (style.image) outline(list, p);
    if (!icon) return;
    // In the padding on the left, which has room for it.
    const float s = p.scale, size = std::min(style.fontSize * 1.15f * s, p.rect.size.y), gap = 10.0f * s;
    const float x = p.rect.pos.x + layout.padding.left * s - gap - size;
    drawPicture(list, icon, {{x, p.rect.pos.y + 0.5f * (p.rect.size.y - size)}, vec2(size)}, p.visual.text, p.opacity);
}

void ItemPlate::build(UiNode& parent, float pictureSize, float nameSize, float lineSize, bool tall) {
    box = &parent.add<UiPanel>();
    plateLook(*box);
    if (!tall) box->row();
    box->setAlign(UiAlign::Center).setGap(tall ? 10.0f : 18.0f).setPadding(UiEdges(20.0f, 18.0f));
    UiNode& tray = box->add<UiNode>();
    tray.setPadding(4.0f);
    wellLook(tray);
    m_picture = &picture(tray, nullptr, vec2(pictureSize));
    m_size = pictureSize;
    if (tall) {
        tray.setWidth(percent(100)).setAlign(UiAlign::Center);
        frame(tray);
    }
    UiNode& words = box->add<UiNode>();
    words.setWidth(tall ? percent(100) : fill()).setGap(4.0f);
    name = &label(words, "", nameSize, kInk, true);
    line = &label(words, "", lineSize, kInkSoft);
    more = &label(words, "", lineSize, kInk);
}
void ItemPlate::setPicture(float size) {
    m_size = size;
    const TextureRef& of = m_picture->image; // guns lie down: wider than high
    const float aspect = of && of->height() > 0 ? static_cast<float>(of->width()) / static_cast<float>(of->height()) : 1.0f;
    m_picture->setSize(px(size * math::clamp(aspect, 1.0f, 1.5f)), px(size));
}
void ItemPlate::show(const ItemDef* item, const std::string& nameText, const std::string& lineText, const std::string& moreText) {
    m_picture->image = item ? pictureOf(item->id) : nullptr;
    m_picture->core = isCore(item);
    setPicture(m_size);
    m_picture->parent()->setVisible(item != nullptr);
    setText(*name, nameText);
    setText(*line, lineText);
    setText(*more, moreText);
    name->setVisible(!nameText.empty());
    line->setVisible(!lineText.empty());
    more->setVisible(!moreText.empty());
}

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
    case ItemKind::Core: return kCore;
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
    if (n <= 1) return fullName(data, s);
    return (d ? d->name : s.item) + (n > 1 ? " x" + std::to_string(n) : "");
}

std::string fullName(const LootData& data, const Stack& s) {
    const ItemDef* d = data.find(s.item);
    return (d ? d->name : s.item) + (s.level > 1 ? std::string(" ") + levelName(s.level) : "");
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
    if (s.worn > 0.0f) t += ", " + number("%.0f", std::ceil(d->points - s.worn)) + " left";
    if (d->kind == ItemKind::Core)
        for (const auto& [id, m] : data.machines)
            if (m.core == d->id) t += (t.empty() ? "" : ". ") + std::string("Only from the wreck of a ") + m.name;
    if (d->kind == ItemKind::Pack) t = std::to_string(d->slots) + " slots, up to " + number("%.0f kg", d->most);
    if (d->kind == ItemKind::Ammo)
        for (size_t i = 0; i < d->guns.size(); ++i) { // "For Bodkin, Sprat and Fid"
            const std::string name = data.find(d->guns[i]) ? data.find(d->guns[i])->name : d->guns[i];
            t += (i == 0 ? "For " : i + 1 == d->guns.size() ? " and " : ", ") + name.substr(0, name.find(' '));
        }
    if (d->kind == ItemKind::Gun) {
        for (const std::string& m : s.mods) {
            const ItemDef* part = data.find(m);
            t += (t.empty() ? "With " : ", ") + (part ? part->name.substr(0, part->name.find(',')) : m);
        }
        if (t.empty()) t = "Standard parts";
        if (s.level > 1) t = std::string("Level ") + levelName(s.level) + ". " + t;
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
void setText(UiNode& n, const std::string& t) {
    if (n.text() != t) n.setText(t);
}
void flat(UiNode& n, vec4 back, float radius) {
    n.style.normal = {};
    n.style.normal.background = back;
    n.style.hover = n.style.pressed = n.style.focused = n.style.disabled = n.style.normal;
    n.style.shadowColor = vec4(0.0f);
    n.style.radius = radius;
}
void buttonLook(UiStyle& s) {
    s.radius = 5.0f;
    s.shadowColor = vec4(0.0f);
    slice(s, "button.png", 16.0f, 0.62f);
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
    if (!s.image) return;
    tint(s, 0.72f, 1.0f);
    s.normal.border = s.disabled.border = vec4(0.0f); // the picture has an edge
    s.hover.border = s.pressed.border = vec4(vec3(kCream), 0.35f);
}
void markedLook(UiStyle& s) {
    if (s.image) tint(s, 1.0f, 1.0f);
    else s.normal.background = s.hover.background = s.focused.background = vec4(vec3(kCream), 0.18f);
    s.normal.border = s.hover.border = vec4(vec3(kCream), 0.8f);
    s.disabled = s.normal;
}
UiButton& button(UiNode& parent, const std::string& text, float size) {
    UiButton& b = parent.add<SignButton>(text);
    buttonLook(b.style);
    b.focusRing = false;
    b.style.fontSize = size;
    b.style.bold = true;
    b.setPadding(UiEdges(16.0f, 9.0f));
    return b;
}

void Bar::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    // A gauge: a groove, what is in it, and a mark for every tenth.
    const vec2 at = glm::round(p.rect.pos), size = glm::round(p.rect.size);
    const float w = std::round(size.x * math::saturate(share)), line = std::max(1.0f, std::round(1.5f * p.scale));
    list.rect(at, size, {0.0f, 0.0f, 0.0f, 0.55f * p.opacity}, 2.0f * p.scale, line, {vec3(kSoft), 0.35f * p.opacity});
    if (w > 0.5f) list.rect(at + vec2(line), {std::max(w - 2.0f * line, line), size.y - 2.0f * line}, {vec3(kCream), p.opacity});
    for (int i = 1; i < 10; ++i) list.rect({at.x + std::round(size.x * 0.1f * static_cast<float>(i)), at.y + line}, {line, size.y - 2.0f * line}, {vec3(kInk), 0.9f * p.opacity});
}

namespace {
const char* signFor(const std::string& use) { // of takesName()
    static constexpr std::pair<const char*, const char*> kSigns[] = {{"Gun", "guns"}, {"Tool", "tool"}, {"Quick slot", "gear"}, {"Pack", "pack"}, {"Vest", "kit"}, {"Boots", "boots"}};
    for (const auto& [name, icon] : kSigns)
        if (use == name) return icon;
    return "";
}
} // namespace

constexpr float kSlotFoot = 27.0f; // the lowest line of a slot, its name; the picture ends above it

void OneLine::say(const std::string& all, const std::string& shorter) {
    if (all != text()) setText(all);
    m_shown = shorter;
}
vec2 OneLine::measureContent(UiContext& ctx, float) {
    TextFormat f;
    f.font = ctx.font();
    f.size = fontSize;
    f.rich = false;
    return {0.0f, layoutText("Ag", f, 0.0f).size.y}; // as wide as it may be
}
TextLayout OneLine::fitted(UiContext& ctx, float room) const {
    TextFormat f;
    f.font = bold ? ctx.boldFont() : ctx.font();
    f.color = color;
    f.size = fontSize;
    f.rich = false;
    TextLayout laid = layoutText(m_shown, f, 0.0f);
    if (laid.size.x <= room) return laid;
    f.size = std::max(least, std::floor(2.0f * fontSize * room / laid.size.x) * 0.5f);
    laid = layoutText(m_shown, f, 0.0f);
    for (size_t n = m_shown.size(); laid.size.x > room && n > 1;) {
        --n;
        while (n > 1 && (m_shown[n - 1] == ' ' || (static_cast<unsigned char>(m_shown[n]) & 0xC0) == 0x80)) --n; // whole letters
        laid = layoutText(m_shown.substr(0, n) + "...", f, 0.0f);
    }
    return laid;
}
void OneLine::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    if (m_shown.empty()) return;
    const vec2 room = p.rect.size / std::max(p.scale, 1e-3f);
    const TextLayout laid = fitted(ctx, room.x);
    const float left = align == TextAlign::Center ? 0.5f * (room.x - laid.size.x) : align == TextAlign::Right ? room.x - laid.size.x : 0.0f;
    list.text(laid, glm::round(p.rect.pos + vec2(left, 0.5f * (room.y - laid.size.y)) * p.scale), p.opacity, static_cast<size_t>(-1), p.scale);
}

SlotBox::SlotBox(vec2 size) {
    focusRing = false; // its border shows it, in cream
    setSize(px(size.x), px(size.y)).setPadding(UiEdges(6.0f, 4.0f, 4.0f, 8.0f)).setJustify(UiJustify::End);
    m_name = &add<OneLine>();
    m_name->setAlign(TextAlign::Center).setFontSize(17.5f).setColor(kCream).setWidth(percent(100));
    // In the upper corners, over the picture.
    m_corner = &add<UiNode>();
    m_corner->anchorTo(anchor::TopLeft);
    m_corner->row().setJustify(UiJustify::SpaceBetween).setWidth(percent(100));
    m_count = &label(*m_corner, "", 19.0f, kCream, true);
    m_kg = &label(*m_corner, "", 16.0f, kCream);
    for (UiLabel* l : {m_count, m_kg}) l->wrap = false;
}
void SlotBox::quiet(bool lying) {
    if (m_quiet && m_lying == lying) return;
    m_quiet = true;
    m_lying = lying;
    setPadding(UiEdges(9.0f, 5.0f, 9.0f, 5.0f)).setJustify(UiJustify::Start);
    m_name->setAlign(lying ? TextAlign::Left : TextAlign::Center);
    m_corner->anchorTo(anchor::BottomLeft, {0.0f, lying ? 0.0f : -5.0f});
    m_count->setFontSize(21.0f);
    m_count->setIndexInParent(1);
}
void SlotBox::setPrice(const std::string& chits, bool dear) {
    if (m_quiet && m_price.empty() != chits.empty()) m_corner->anchorTo(anchor::BottomLeft, {0.0f, chits.empty() ? -5.0f : -37.0f}); // over the tag
    m_price = chits;
    m_dear = dear;
    m_tag = art("tag.png");
}
void SlotBox::setHigh(float units) { setHeight(px(units)); }
void SlotBox::applyTheme(const UiTheme& theme) {
    UiButton::applyTheme(theme);
    buttonLook(style);
    slice(style, "tray.png", 26.0f, 0.5f);
    if (style.image) tint(style, 0.80f, 1.12f);
}
void SlotBox::update(UiContext& ctx, float dt) {
    UiButton::update(ctx, dt);
    if (m_quiet) m_name->opacity = m_lying || lit || hovered() || focused() || (m_item.empty() && !m_plain) ? 1.0f : 0.0f;
    if (!m_item.empty() && clipRect().size.y > 0.0f) m_picture = lookOf(m_stack); // only what is seen is asked for
}
void SlotBox::draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) {
    UiButton::draw(ctx, list, p);
    const float s = p.scale;
    const bool named = !bare && (!m_quiet || m_name->opacity > 0.0f);
    const float tagHigh = m_price.empty() ? 0.0f : 30.0f;
    // The room a thing has. In a quiet slot the name comes over it, so that nothing jumps.
    const vec2 inset = (m_quiet ? vec2(11.0f, 10.0f) : vec2(8.0f, 7.0f)) * s;
    const float foot = (m_quiet ? (m_lying ? 8.0f : m_most > 1 ? 14.0f : 10.0f) + tagHigh : bare ? 7.0f : kSlotFoot + 1.0f) * s;
    const float head = (m_lying ? 22.0f : 0.0f) * s;
    const UiRect room{p.rect.pos + inset + vec2(0.0f, head), p.rect.size - vec2(2.0f * inset.x, inset.y + foot + head)};
    if (m_picture || m_core) {
        // It lies in a light of the colour of its kind.
        const vec2 light(room.size.x * 1.15f, room.size.y * 1.3f);
        if (m_glow) list.image(m_glow.get(), room.center() - light * 0.5f + vec2(0.0f, 0.10f * light.y), light, {vec3(m_colour), 0.34f * m_seen * p.opacity});
        if (m_core) {
            if (m_glow) list.image(m_glow.get(), room.center() - light * 0.5f, light, {vec3(kCore), 0.55f * m_seen * p.opacity});
            if (m_picture) drawThing(list, m_picture, room, p.opacity * m_seen, s, m_left);
            else drawCore(list, m_picture, room, p.opacity * m_seen);
        } else if (m_plain && m_picture) {
            const vec2 side(std::min(room.size.x, room.size.y / 0.66f));
            list.image(m_picture.get(), room.center() - 0.5f * side, side, {1.0f, 1.0f, 1.0f, p.opacity * m_seen});
        } else drawThing(list, m_picture, room, p.opacity * m_seen, s, m_left);

        const float edge = 7.0f * s;
        if (m_quiet) {
            const float line = std::max(2.0f, std::round(4.0f * s));
            const UiRect fills{glm::round(vec2(p.rect.pos.x + 10.0f * s, p.rect.max().y - tagHigh * s - 7.0f * s - line)), {p.rect.size.x - 20.0f * s, line}};
            if (m_whole < 1.0f) {
                list.rect(fills.pos, fills.size, {0.0f, 0.0f, 0.0f, 0.5f * p.opacity}, 1.0f);
                list.rect(fills.pos, {fills.size.x * m_whole, fills.size.y}, {vec3(kPlayer), p.opacity}, 1.0f);
            } else if (!m_lying) drawFill(list, fills, m_left, m_most, s, m_seen * p.opacity);
            // Numbers and names lie on something dark, which is only as large as they are.
            for (const UiLabel* l : {m_count, m_kg}) {
                if (l->text().empty()) continue;
                const UiRect r = l->screenRect();
                list.rect(r.pos - vec2(5.0f, 0.0f) * s, r.size + vec2(10.0f, 0.0f) * s, {vec3(kInk), 0.72f * p.opacity * l->opacity}, 3.0f * s);
            }
            if (named && !m_lying) list.rect(p.rect.pos + vec2(edge), {p.rect.size.x - 2.0f * edge, 23.0f * s}, {vec3(kInk), 0.86f * p.opacity}, 3.0f * s);
        } else if (!bare) {
            list.rect(p.rect.pos + vec2(edge, p.rect.size.y - edge - 24.0f * s), {p.rect.size.x - 2.0f * edge, 24.0f * s}, {vec3(kInk), 0.62f * p.opacity}, 3.0f * s);
            list.rect(p.rect.pos + vec2(edge), {p.rect.size.x - 2.0f * edge, 20.0f * s}, {vec3(kInk), 0.36f * p.opacity}, 3.0f * s);
        }
        if (m_tier > 0) {
            // How good a part is: one to three marks on a small plate.
            const vec2 pip(5.0f * s, 10.0f * s);
            const float gap = 3.0f * s, wide = static_cast<float>(m_tier) * (pip.x + gap) + 7.0f * s, tall = 18.0f * s;
            const float down = m_quiet ? p.rect.max().y - (tagHigh + 9.0f) * s - tall : p.rect.max().y - ((bare ? 5.0f : kSlotFoot) + 3.0f) * s - tall;
            const vec2 at = glm::round(vec2(p.rect.max().x - wide - 9.0f * s, down));
            list.rect(at, {wide, tall}, {vec3(kCeramic), 0.95f * m_seen * p.opacity}, 3.0f * s);
            for (int i = 0; i < m_tier; ++i) list.rect(at + vec2(5.0f * s + static_cast<float>(i) * (pip.x + gap), 4.0f * s), pip, {vec3(kInk), m_seen * p.opacity}, 1.0f);
        }
        if (on) list.rect(p.rect.pos + vec2(3.0f * s), vec2(32.0f, 25.0f) * s, {vec3(kCeramic), p.opacity}, 3.0f * s);
    } else if (m_use) {
        const vec2 less = room.size * (m_lying ? 0.10f : 0.16f);
        drawPicture(list, m_use, {room.pos + less, room.size - 2.0f * less}, vec4(vec3(kSoft), 0.20f), p.opacity); // what belongs here
    }
    if (!m_price.empty()) {
        // It hangs over the edge of the tray, on its own.
        const UiRect tag{glm::round(vec2(p.rect.pos.x + 8.0f * s, p.rect.max().y - (tagHigh + 3.0f) * s)), glm::round(vec2(p.rect.size.x - 16.0f * s, tagHigh * s))};
        const float seen = p.opacity * (m_seen < 1.0f ? 0.5f : 1.0f);
        list.shadow(tag.pos + vec2(1.0f, 3.0f) * s, tag.size, {0.0f, 0.0f, 0.0f, 0.5f * seen}, 3.0f * s, 5.0f * s);
        if (m_tag) list.nineSlice(m_tag.get(), tag.pos, tag.size, {34.0f, 12.0f, 12.0f, 12.0f}, {vec3(m_dear ? 0.72f : 1.0f), seen}, 0.62f * s);
        else list.rect(tag.pos, tag.size, {vec3(kCeramic), seen}, 3.0f * s);
        TextFormat f;
        f.size = 19.0f;
        f.font = ctx.boldFont();
        f.color = m_dear ? color::hex(0x7c2f28, 1.0f) : kInk;
        f.rich = false;
        const TextLayout& laid = layoutTextCached(m_price, f);
        const float icon = 18.0f * s, wide = laid.size.x * s + icon + 5.0f * s;
        const vec2 at(tag.pos.x + 22.0f * s + 0.5f * (tag.size.x - 28.0f * s - wide), tag.center().y);
        drawPicture(list, sign("chits"), {{at.x, at.y - 0.5f * icon}, vec2(icon)}, f.color, seen);
        list.text(laid, glm::round(vec2(at.x + icon + 5.0f * s, at.y - 0.5f * laid.size.y * s)), seen, static_cast<size_t>(-1), s);
    }
    if (wanted) {
        const float side = 13.0f * s;
        list.shadow(p.rect.pos + vec2(9.0f * s), vec2(side), {vec3(kCream), 0.6f * p.opacity}, 2.0f * s, 6.0f * s);
        list.rect(p.rect.pos + vec2(9.0f * s), vec2(side), {vec3(kCream), p.opacity}, 2.0f * s);
        list.rect(p.rect.pos + vec2(13.0f * s), vec2(side - 8.0f * s), {vec3(kInk), p.opacity}, 1.0f * s);
    }
    if (m_core) drawEdge(list, p.rect, s, {vec3(kCore), 0.95f * m_seen * p.opacity});
    if (style.image) outline(list, p);
    if (lit) {
        list.rect(p.rect.pos, p.rect.size, {vec3(kCream), 0.10f * p.opacity}, 5.0f * s);
        drawEdge(list, p.rect, s, {vec3(kCream), 0.95f * p.opacity});
    }
}
void SlotBox::showPlain(TextureRef picture, const std::string& name, int tier, int count) {
    m_name->say(name, name);
    wl::setText(*m_count, on ? "On" : count > 1 ? "x" + std::to_string(count) : "");
    m_count->setColor(on ? vec4(vec3(kInk), 1.0f) : kCream);
    wl::setText(*m_kg, "");
    m_item.clear();
    m_picture = std::move(picture);
    m_glow = art("glow.png");
    m_colour = kindColour(ItemKind::Mod);
    m_seen = 1.0f;
    m_core = false;
    m_tier = tier;
    m_plain = true;
    m_left = 1;
    for (const auto& c : children()) c->opacity = 1.0f;
}
void SlotBox::show(const LootData& data, const Stack& s, int out, const std::string& use) {
    const ItemDef* d = data.find(s.item);
    const int left = s.count - out;
    const bool some = d && !s.empty();
    Stack shown = s;
    if (left > 0) shown.count = left;
    std::string count = some && (left > 1 || (out > 0 && left > 0)) ? "x" + std::to_string(left) : "";
    if (some && s.level > 1) count = levelName(s.level);
    if (some && !s.mods.empty()) count = (s.level > 1 ? count + " +" : "+") + std::to_string(s.mods.size()); // parts; their names are in the text beside
    const bool free = some && s.free == s.count;
    if (free && count.empty()) count = "Free";
    // The picture says which gun a part is for; the plate beside has the whole name.
    std::string name = some ? d->name : use;
    std::string shorter = name;
    m_tier = 0;
    if (some && d->kind == ItemKind::Mod) {
        shorter = name = name.substr(0, name.find(','));
        if (d->tier >= 1 && d->tier <= 3 && name.ends_with(" " + std::to_string(d->tier))) m_tier = d->tier, shorter.resize(name.size() - 2);
    } else if (some && d->kind == ItemKind::Gun && !m_lying) {
        shorter = name.substr(0, name.find(' ')); // guns go by their own names
    }
    m_name->say(name, shorter);
    wl::setText(*m_count, count);
    const std::string kg = free && s.count > 1 ? "Free" : kilos(kgOf(data, shown));
    wl::setText(*m_kg, !some ? "" : !m_quiet ? kg : m_lying && s.rounds > 0 ? std::to_string(s.rounds) + " in it" : free && s.count > 1 ? "Free" : "");
    m_item = some ? s.item : "";
    m_stack = some ? s : Stack{};
    if (some && !m_glow) m_glow = art("glow.png");
    if (!some) m_picture = nullptr;
    else if (!m_picture || clipRect().size.y <= 0.0f || !m_quiet) m_picture = lookOf(m_stack);
    m_left = some ? std::max(left, 1) : 0;
    m_most = some ? d->stack : 1;
    m_whole = some && d->points > 0.0f && s.worn > 0.0f ? math::saturate(1.0f - s.worn / d->points) : 1.0f;
    m_seen = left > 0 ? 1.0f : 0.35f;
    m_core = some && isCore(d);
    m_plain = false;
    if (some) m_colour = kindColour(d->kind);
    if (!some && use != m_useName) m_useName = use, m_use = sign(signFor(use));
    m_corner->opacity = some ? (left > 0 ? 1.0f : 0.35f) : 0.5f;
    if (!m_quiet) m_name->opacity = m_corner->opacity;
}

InHand::InHand() {
    layout.absolute = true;
    setSize(px(118.0f), px(104.0f)).setBlocksInput(false);
    m_count = &label(*this, "", 22.0f, kCream, true);
    m_count->wrap = false;
    m_count->anchorTo(anchor::BottomRight, {-6.0f, -4.0f});
}
void InHand::show(const LootData& data, const Stack& s) {
    m_stack = s;
    m_says = nameOf(data, s);
    const ItemDef* d = data.find(s.item);
    setWidth(px(d && d->kind == ItemKind::Gun ? 250.0f : 118.0f));
    wl::setText(*m_count, s.count > 1 ? "x" + std::to_string(s.count) : "");
}
void InHand::draw(UiContext&, UiDrawList& list, const UiPaint& p) {
    if (m_stack.empty()) return;
    // Lifted: its shadow is further away.
    const TextureRef image = lookOf(m_stack);
    const UiRect box{p.rect.pos, p.rect.size * vec2(1.0f, 0.86f)};
    if (image) drawPicture(list, image, {box.pos + vec2(14.0f, 20.0f) * p.scale, box.size}, {0.0f, 0.0f, 0.0f, 0.45f}, p.opacity);
    drawThing(list, image, box, p.opacity, p.scale, m_stack.count);
    if (m_count->text().empty()) return;
    const UiRect r = m_count->screenRect();
    list.rect(r.pos - vec2(6.0f, 1.0f) * p.scale, r.size + vec2(12.0f, 2.0f) * p.scale, {vec3(kInk), 0.88f * p.opacity}, 4.0f * p.scale);
}

} // namespace wl
