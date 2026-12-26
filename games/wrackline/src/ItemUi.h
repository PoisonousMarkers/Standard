#pragma once
// How things you own look on every screen that shows them: colours, a slot, a button, a bar.
// The theme is that of the design's cover: pale ceramic plates with rivets and black intake bars, like the
// machines, for what is chosen and for heads; dark glass for everything else; a picture for every item.
#include "Pack.h"
#include <algorithm>
#include <memory>

namespace sd {
class Scene;
}

namespace wl {

// The cream of the HUD page. No amber anywhere here: that means a weak point.
inline const vec4 kCream = color::hex(0xece9e2, 1.0f), kSoft = color::hex(0xc3c6c1, 1.0f), kInk = color::hex(0x14181a, 1.0f);
inline const vec4 kPanel = vec4(0.035f, 0.045f, 0.05f, 0.90f), kTrack = vec4(1.0f, 1.0f, 1.0f, 0.16f);
inline const vec4 kInkSoft = color::hex(0x51585a, 1.0f), kCeramic = color::hex(0xdedad1, 1.0f); // small text on a plate, and the plate
inline const vec4 kPlayer = color::hex(0x4da3ff, 1.0f); // you, and your ways out
inline const vec4 kCore = color::hex(kCoreGlow, 1.0f); // what only a robot has in it
inline const vec2 kSlot(116.0f, 100.0f); // units
inline constexpr float kGap = 8.0f;
inline constexpr float kDragStart = 6.0f; // units the mouse moves before a press becomes a drag

// Keep save slot numbers stable while hiding the tool slot in catalogs without tools.
inline bool hasTools(const LootData& data) {
    return std::any_of(data.items.begin(), data.items.end(), [](const ItemDef& item) { return item.kind == ItemKind::Tool; });
}

// --- Pictures ---
// All in assets/ui, made by tools/art/wrackline_ui. Each scene calls useArt once, before it builds a screen, and
// keeps the pictures as long as it is there.
// Without one, as in the tests, there are no pictures and everything else is the same.
void useArt(Scene& scene);
TextureRef art(const std::string& file);          // "scenes/ferry.jpg"
TextureRef sign(const std::string& name);         // white, for a tint: "trade"
TextureRef pictureOf(const std::string& item);    // by the id of items.json

// A picture. It takes no clicks.
struct Picture : UiNode {
    TextureRef image;
    vec4 tint{1.0f};
    enum class Fit { Whole, Cover, Stretch } fit = Fit::Whole; // Cover fills the box and loses what is outside
    vec2 middle{0.5f, 0.5f};  // of the picture: what Cover keeps
    float radius = 0.0f;
    bool behind = false;      // it fills what it is in, padding too
    bool core = false;        // it shows a core: see drawCore
    const char* typeName() const override { return "picture"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;
};
Picture& picture(UiNode& parent, TextureRef image, vec2 size, vec4 tint = vec4(1.0f));
// Behind all that is in `parent`, to its edges.
Picture& backdrop(UiNode& parent, const std::string& file, vec2 middle = vec2(0.5f), float radius = 0.0f);
// Over that, so text can be read: from nothing to `most` of the ink, downwards or from the right to the left.
void shade(UiNode& parent, float most, bool fromLeft = false, float radius = 0.0f);
void drawPicture(UiDrawList& list, const TextureRef& image, UiRect box, vec4 tint, float opacity); // whole, in the middle
// A core: in its own light, and with a mark where there is no picture of it.
void drawCore(UiDrawList& list, const TextureRef& image, UiRect box, float opacity);
bool isCore(const ItemDef* d); // null: no
// Things as they lie there: the picture of the model with its shadow under it, and more of them behind it when there are
// several.
class ItemShots;
ItemShots* shots(); // of the scene that asked for the pictures; null: there are none, as in the tests
TextureRef lookOf(const Stack& s); // the picture of the model, or the drawn one until there is that
void drawThing(UiDrawList& list, const TextureRef& image, UiRect box, float opacity, float pixels, int count = 1);
// How full a slot is with them: a piece for each one, or a bar where they are many.
void drawFill(UiDrawList& list, UiRect box, int count, int most, float pixels, float opacity);
void drawChits(UiDrawList& list, vec2 foot, i64 money, float pixels, float opacity); // piles of tokens; `foot`: under the middle of the first
void drawCover(UiDrawList& list, const TextureRef& image, UiRect box, vec2 middle, vec4 tint, float opacity, float radius);

// A line in the typeface of the cover, for the names of places and pages.
struct Title : UiNode {
    float size = 36.0f;
    vec4 colour = kCream;
    const char* typeName() const override { return "title"; }
    vec2 measureContent(UiContext& ctx, float) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;

private:
    TextFormat format(UiContext& ctx) const;
    FontRef m_font;
};
Title& title(UiNode& parent, const std::string& text, float size, vec4 colour);

// --- Surfaces ---
// Panels, strips and plates get what is painted on them too (Fittings.h). It lies under what is added later, so call
// these first.
void panelLook(UiNode& n);                       // dark glass in a metal frame, with ceramic on its corners
void stripLook(UiNode& n);                       // the same for one line of text
void wellLook(UiNode& n);                        // a small dark place for a picture
void plateLook(UiNode& n, bool rivets = true);   // ceramic; text on it is kInk and kInkSoft
void markedLook(UiStyle& s);                     // after buttonLook: the choice made, where ceramic would be too much
void ceramicLook(UiStyle& s);                    // a button that is chosen, or the one thing to press
Picture& vents(UiNode& parent, float height);    // the black intake bars, as an ornament

std::string number(const char* format, double v);
std::string kilos(float kg); // "2.5 kg", and "0.02 kg" for something that light
vec4 kindColour(ItemKind k);
std::string nameOf(const LootData& data, const Stack& s, int count = 0); // "Bolts x4"; count 0: all of them
std::string fullName(const LootData& data, const Stack& s); // of one, with the level of a raised gun: "Halyard rifle II"
// Two short lines: what it is and weighs, and what it does.
std::string aboutItem(const LootData& data, const Stack& s);
std::string whatItDoes(const LootData& data, const Stack& s);

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false);
void setText(UiNode& n, const std::string& t); // only when it changed
void flat(UiNode& n, vec4 back, float radius);
void buttonLook(UiStyle& s);
UiButton& button(UiNode& parent, const std::string& text, float size = 21.0f); // in that look

struct Bar : UiNode {
    float share = 0.0f;
    const char* typeName() const override { return "bar"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;
};

// A button with a sign before its text.
struct SignButton : UiButton {
    TextureRef icon;
    explicit SignButton(std::string text = "") : UiButton(std::move(text)) {}
    void setSign(const std::string& name);
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;
};
void darkLook(UiStyle& s);

// The plate that shows one thing large.
struct ItemPlate {
    UiNode* box = nullptr;
    UiLabel *name = nullptr, *line = nullptr, *more = nullptr;
    void build(UiNode& parent, float pictureSize, float nameSize = 28.0f, float lineSize = 19.0f, bool tall = false); // tall: the picture above the words
    void show(const ItemDef* item, const std::string& nameText, const std::string& lineText, const std::string& moreText = {}); // null: no picture
    void setPicture(float size); // units

private:
    Picture* m_picture = nullptr;
    float m_size = 0.0f;
};

// One line that always fits its node: smaller when it has to be, then cut short with dots. It can show less than its
// text says: "Long magazine" for "Long magazine 2".
struct OneLine : UiLabel {
    float least = 15.0f; // the smallest size
    void say(const std::string& all, const std::string& shorter);
    TextLayout fitted(UiContext& ctx, float room) const; // what it shows when it has that many units

protected:
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;

private:
    std::string m_shown;
};

// A slot: a tray that a thing lies in. What a press does is up to whoever derives from it.
struct SlotBox : UiButton {
    explicit SlotBox(vec2 size = kSlot);
    // `out` of them are in the hand. `use` names an empty slot that is for something: "Gun".
    void show(const LootData& data, const Stack& s, int out = 0, const std::string& use = {});
    // A place that has what it always has: a picture that is not one of items.json. `on` as below.
    void showPlain(TextureRef picture, const std::string& name, int tier = 0, int count = 1);
    // For pages with a card beside the slots (ItemCard.h): the thing gets all the room, its name shows only while you are
    // on it, how many there are stands at its foot, and what it weighs is on the card. `lying`: a wide one for a gun, which
    // keeps its name and says how many rounds are in it.
    void quiet(bool lying = false);
    void setPrice(const std::string& chits, bool dear = false); // on a tag at its foot; dear: more than you have
    bool lit = false; // what is in the hand goes here
    bool on = false;  // says "On": this is the one in use
    bool bare = false; // without a name: the picture gets its room
    bool wanted = false; // you are looking for it: a cream mark in its corner
    void setHigh(float units);
    void applyTheme(const UiTheme& theme) override;
    void update(UiContext& ctx, float dt) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;

private:
    TextureRef m_picture, m_glow, m_use, m_tag;
    Stack m_stack;       // what it shows, for its picture
    std::string m_item, m_useName, m_price;
    int m_tier = 0; // of a gun's part, 1 to 3
    int m_left = 0, m_most = 1; // how many there are, and could be
    float m_whole = 1.0f;       // of a vest: the share of it that is left
    vec4 m_colour{1.0f}; // of its kind
    float m_seen = 1.0f; // of the picture: less while all of it is in the hand
    bool m_plain = false; // the picture has air above and below, which may go past the slot's
    bool m_core = false; // it stands out: a violet edge and a stronger light
    bool m_quiet = false, m_lying = false, m_dear = false;
    OneLine* m_name;
    UiNode* m_corner;
    UiLabel *m_count, *m_kg;
};

// What you hold: the thing itself at the cursor, with how many.
struct InHand : UiNode {
    InHand();
    void show(const LootData& data, const Stack& s);
    const std::string& text() const override { return m_says; } // "Bolts x4"
    const char* typeName() const override { return "in_hand"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;

private:
    Stack m_stack;
    std::string m_says;
    UiLabel* m_count;
};

} // namespace wl
