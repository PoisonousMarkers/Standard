#pragma once
// What every part of the display is drawn with. All places and sizes are UI units: 1080 of them are the height of the
// screen, whatever its pixels are. One look for all: dark graphite under everything that has to be read, pale ceramic
// for what is in your hand and for a number that is low, engraved lettering for what never changes.
#include "ItemUi.h"
#include <algorithm>
#include <array>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wl {

namespace hud {
inline const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kAmber = color::hex(0xffa326, 1.0f); // amber: what is a weak point, nothing else
inline const vec4 kRed = color::hex(0xff5a4a, 1.0f);       // what wants to kill you, nothing else
inline const vec4 kDim = vec4(vec3(kSoft), 0.62f);         // engraved print
inline const vec4 kFaint = vec4(vec3(kSoft), 0.28f);       // the part of a scale that is spent
inline const vec4 kGraphite = color::hex(0x15191b, 1.0f);
inline const vec4 kSea = color::hex(0x6f9fa3, 1.0f);
inline const vec4 kBreath = color::hex(0x9fd3c7, 1.0f);    // stamina, and what brings it back
inline const vec4 kDarkShell(0.34f, 0.375f, 0.395f, 1.0f); // turns ceramic into the guns' dark lower half: what is not in your hand
inline constexpr float kSideMargin = 56.0f, kTopMargin = 40.0f; // units from the edges
inline constexpr float kSmall = 19.0f, kText = 22.0f;      // no words are smaller than kSmall
// On a small screen kSmall would be ten pixels, and the letters are cut from a distance field made at forty: strokes
// thinner than a pixel fall between the samples. So nothing is drawn smaller than kLeastPixels, and under kBolderUnder
// each line is printed twice, a little apart, which makes it a little bolder.
inline constexpr float kLeastPixels = 13.0f, kBolderUnder = 16.0f; // the bold face is left as it is
inline constexpr float kTurn = 6.28318531f;

inline vec4 fade(vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }
inline float ease(float t) { t = math::saturate(t); return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); } // out
inline vec2 toward(float angle) { return {std::sin(angle), -std::cos(angle)}; } // clockwise from straight up
std::string clock(double seconds);  // "18:05"
std::string metres(float m);        // "43 m", "1.2 km"
} // namespace hud

struct HudInk {
    UiContext* c = nullptr;
    UiDrawList* l = nullptr;
    float k = 1.0f, alpha = 1.0f; // pixels per unit, opacity of all that follows
    vec2 size{1920.0f, 1080.0f};  // of the screen, units
    float time = 0.0f;            // seconds, for what pulses

    void begin(UiContext& ctx, UiDrawList& list, const UiPaint& paint, float now);
    // The size, units, a line asked for at `points` is really drawn and measured at: never under kLeastPixels.
    float sized(float points) const { return std::max(points, hud::kLeastPixels / k); }

    enum Side { Left, Middle, Right };
    // Tilt a whole side readout, returning the bottom of its projected bounds in HUD units.
    float anglePanel(size_t first, Side side);
    enum Face { Plain, Bold, Engraved, Narrow }; // Barlow, Barlow, Routed Gothic twice
    // `at`: the top of the line; with a side, its left end, middle or right end. All return the size, units.
    // A line that stands where one of its face and size stood the frame before is put with its baseline and its left end
    // on whole pixels. One that moves (a mark in the world, the compass) is left where it is, so that it doesn't hop.
    vec2 text(const std::string& t, vec2 at, float points, vec4 colour, Side side = Left, Face face = Plain, float width = 0.0f, bool shadow = false);
    vec2 measure(const std::string& t, float points, Face face = Plain, float width = 0.0f);
    // Figures that all take the same room, so a running number doesn't shake. `quiet`: leading zeros are dimmed.
    // `middle` is the height of the middle of the figures themselves, not of the line.
    float figures(const std::string& t, vec2 middle, float points, vec4 colour, Side side = Left, Face face = Bold, bool quiet = false);
    float figuresWidth(const std::string& t, float points, Face face = Bold);
    // One line whose capitals are centred on this height.
    vec2 line(const std::string& t, vec2 middle, float points, vec4 colour, Side side = Left, Face face = Plain);

    void box(vec2 at, vec2 extent, vec4 colour, float radius = 0.0f, float border = 0.0f, vec4 edge = vec4(0.0f));
    void crisp(vec2 at, vec2 extent, vec4 colour);        // on whole pixels, never thinner than one: scales and ticks
    void stroke(vec2 a, vec2 b, vec4 colour, float thick, float radius = 0.0f);
    void outlined(vec2 a, vec2 b, vec4 colour, float thick); // over the open world: with a dark edge
    void arc(vec2 centre, float radius, float from, float to, vec4 colour, float thick, float border = 0.0f, vec4 edge = vec4(0.0f));
    void chevron(vec2 at, float angle, float reach, vec4 colour, float thick, bool dark = false); // its point at `at`, towards `angle`
    void wedge(vec2 point, float angle, float length, float half, vec4 colour); // a filled arrow head
    void glow(vec2 at, vec2 extent, vec4 colour, float radius, float blur);
    void picture(const TextureRef& t, vec2 at, vec2 extent, vec4 tint = vec4(1.0f)); // whole, in the middle of the box
    void stretched(const TextureRef& t, vec2 at, vec2 extent, vec4 tint = vec4(1.0f), vec2 uv0 = vec2(0.0f), vec2 uv1 = vec2(1.0f));
    void turned(const TextureRef& t, vec2 centre, vec2 extent, float angle, vec4 tint = vec4(1.0f));
    void sliced(const char* file, float border, float scale, vec2 at, vec2 extent, vec4 tint, vec4 plain);

    void plate(vec2 at, vec2 extent, float strength = 1.0f);  // graphite, for everything that has to be read
    void ceramic(vec2 at, vec2 extent, vec4 tint = vec4(1.0f)); // print on it is kInk and kInkSoft
    // One way to build all blocks. What stays on the screen: a graphite tray and one piece of shell that lies over it on the
    // side of the screen's edge, with cooling slots and one screw. What comes and goes (rows, cards, lines): the tray alone.
    // The shell takes kShell units from the inside of `extent`; the guns' dark lower half is the tint kDarkShell.
    static constexpr float kShell = 17.0f;
    void shell(vec2 at, vec2 extent, Side edge = Right, vec4 tint = vec4(1.0f));
    void block(vec2 at, vec2 extent, Side edge = Right, vec4 tint = vec4(1.0f)); // both
    void bed(vec2 at, vec2 extent, float strength = 1.0f);    // graphite without an edge: it thins out to both sides
    void low(vec2 at, vec2 extent, float urgent = 0.0f);      // the plate behind a number that is low; urgent: it pulses three times, then stays
    float key(const std::string& name, vec2 at, float high = 30.0f, float held = 0.0f); // a key cap; the width. held: a rim that fills
    static float pulses(float age);                           // 1 at rest; three slow dips in the first three seconds

private:
    struct Laid {
        FontRef font; // keeps what the glyphs point to
        TextLayout text;
    };
    struct Look { // all that the glyphs depend on besides the words
        const Font* font = nullptr;
        int align = 0;
        float size = 0.0f, width = 0.0f;
        std::array<int, 4> colour{}; // in hundredths, its opacity in thousandths
        bool operator==(const Look&) const = default;
    };
    struct Asked { // looked up some hundred times a frame, so without a copy of the words
        Look look;
        std::string_view words;
    };
    struct Key {
        Look look;
        std::string words;
        operator Asked() const { return {look, words}; }
    };
    struct Hash {
        using is_transparent = void;
        size_t operator()(const Asked& a) const;
    };
    struct Same {
        using is_transparent = void;
        bool operator()(const Asked& a, const Asked& b) const { return a.look == b.look && a.words == b.words; }
    };
    std::unordered_map<Key, Laid, Hash, Same> m_laid; // lines laid out before: most stay the same for a long time
    struct Stood { // where lines of one face and size were put, pixels
        std::vector<vec2> before, now;
        unsigned frame = 0;
    };
    std::unordered_map<size_t, Stood> m_stood;
    unsigned m_frame = 0;
    bool rests(const Font* font, float points, vec2 pixels);
    std::array<FontRef, 2> m_faces;                   // Engraved, Narrow: kept, or they would be read from the file again when m_laid is emptied
    const TextLayout& laid(const std::string& t, const TextFormat& f, float width);
    TextFormat format(float points, Face face, Side side = Left);
};

// The faces the parts above need besides those of the theme. They are loaded once and live as long as somebody has them.
FontRef hudFace(HudInk::Face face);

} // namespace wl
