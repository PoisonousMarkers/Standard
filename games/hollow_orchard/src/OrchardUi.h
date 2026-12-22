#pragma once
// The pieces Hollow Orchard's interface is made of: painted paper, wood and leather
// (assets/ui/, drawn by tools/ui/), three hands of lettering, key caps and small icons.
// OrchardHud.cpp puts them together into the HUD and the pages.
#include <Standard.h>
#include <array>
#include <string>
#include <unordered_map>

namespace ho {

using namespace sd;

namespace ink {
inline const vec4 kInk = color::hex(0x3a2a1f, 1.0f);
inline const vec4 kFaded = color::hex(0x77593c, 1.0f);  // smaller print on paper
inline const vec4 kPencil = color::hex(0x6e6a63, 1.0f);
inline const vec4 kCream = color::hex(0xfdf3dc, 1.0f);  // lettering on wood and leather
} // namespace ink

/// Whose hand a line is written in.
enum class Hand {
    Print,  // the interface: a soft book face
    Bold,
    Title,
    Voice,  // captions: the same face in italics
    Yours,  // the almanac and the morning page
    Mabry,  // the note on the door
};

/// The painted materials (nine-slice pictures, so any size keeps its edges).
enum class Skin { Tag, Strip, Page, Wood, Belt, Pocket, Patch, KeyCap };

/// A label in one of the hands (UiLabel always uses the theme's font).
class InkLabel : public UiLabel {
public:
    InkLabel(FontRef face, std::string text, float size, vec4 colour);
    FontRef face;

protected:
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override;

private:
    TextFormat format(UiContext& ctx) const;
};

/// Loads the fonts and pictures once and makes styled nodes.
class OrchardUi {
public:
    void load(Renderer& renderer);
    /// The theme for buttons and scroll bars (labels made by write() carry their own face).
    UiTheme theme(SoundRef hover, SoundRef click) const;

    TextureRef picture(const std::string& name); // assets/ui/<name>.png
    /// Dresses a node in a material and gives it padding that clears the painted edge.
    void dress(UiNode& node, Skin skin);
    InkLabel& write(UiNode& parent, Hand hand, std::string text, float size, vec4 colour = ink::kInk);
    UiImage& draw(UiNode& parent, const std::string& name, vec2 size);
    UiNode& key(UiNode& parent, const std::string& name); // a key cap
    UiButton& button(UiNode& parent, const std::string& text);

private:
    Renderer* m_renderer = nullptr;
    std::array<FontRef, 6> m_faces{};
    std::unordered_map<std::string, TextureRef> m_pictures;
};

/// The nodes updateHud changes every frame.
struct HudNodes {
    UiNode* night = nullptr;    // the dark of a night's sleep, under the pages
    UiNode* reticle = nullptr;
    // Top-left: the date, and a little window on the hill with the sun crossing it.
    UiNode* date = nullptr;
    UiImage* season = nullptr;
    InkLabel* day = nullptr;
    InkLabel* time = nullptr;
    UiNode* sky = nullptr;
    UiImage* sun = nullptr;
    UiImage* moon = nullptr;
    // Top-right: what you carry.
    UiNode* carry = nullptr;
    UiNode* can = nullptr;
    std::array<UiImage*, 4> drops{};
    UiNode* basket = nullptr;
    InkLabel* basketCount = nullptr;
    UiNode* crates = nullptr;
    InkLabel* crateCount = nullptr;
    // Under the middle: what you can do, and what you read or noticed.
    struct Prompt {
        UiNode* box = nullptr;
        UiImage* mouse = nullptr;
        UiNode* key = nullptr;
        InkLabel* text = nullptr;
    };
    UiNode* prompts = nullptr;
    std::array<Prompt, 2> prompt{};
    UiNode* caption = nullptr;
    InkLabel* captionText = nullptr;
    // Bottom: the tool belt.
    struct Slot {
        UiNode* box = nullptr;
        UiNode* patch = nullptr; // behind the tool in your hand
        UiImage* icon = nullptr;
        InkLabel* name = nullptr;
    };
    UiNode* belt = nullptr;
    std::array<Slot, 3> slots{};
    // The almanac.
    UiImage* bookSeason = nullptr;
    InkLabel* bookDate = nullptr;
    UiNode* bookBurr = nullptr;
    UiScrollView* bookNotes = nullptr;
};

} // namespace ho
