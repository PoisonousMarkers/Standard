#pragma once
// What is painted on the surfaces of the menus and screwed to them: stains and cracks on ceramic, a sea chart
// behind the dark glass, bolted seams, hoses, lamps, gauges. None of it says anything the words don't, takes a
// click or moves the layout of what is beside it. The pictures come from tools/art/wrackline_ui/fittings.py.
#include "ItemUi.h"

namespace wl {

// A picture that repeats, always at the same size whatever it covers. `from`: where in it the corner of `box` is, 0 to 1.
void tiled(UiDrawList& list, const TextureRef& image, UiRect box, float pixels, vec4 tint, vec2 from); // `pixels` on the screen for one of the picture

// What lies on a surface, under everything that is in it. panelLook and plateLook add one; whoever empties a panel
// adds it again.
enum class Surface { Plate, Chip, Glass };
void face(UiNode& n, Surface s);

// A row or a column whose parts are joined: short ribbed hoses with a clamp at each end run across the gaps.
struct Coupled : UiNode {
    struct Link {
        const UiNode *from, *to;
        float at;            // share of the shared side, 0 to 1
        bool down = false;   // from one to the one below it
    };
    std::vector<Link> links; // empty: each part to the next one beside it, twice
    const char* typeName() const override { return "coupled"; }
    void drawOver(UiContext&, UiDrawList& list, const UiPaint& p) override;
};

// A line with the marks of a scale that fills what is left of a row.
struct Rule : UiNode {
    vec4 colour = kSoft;
    Rule();
    const char* typeName() const override { return "rule"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;
};

// A small white lamp. It breathes while it is on, like the light of a machine that is calm.
struct Lamp : UiNode {
    bool on = true;
    Lamp();
    const char* typeName() const override { return "lamp"; }
    float value() const override { return on ? 1.0f : 0.0f; }
    void update(UiContext& ctx, float dt) override;
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;

private:
    TextureRef m_on, m_off, m_glow;
    float m_time = 0.0f;
};

// Banks of mist that drift over a picture, slowly.
struct Mist : UiNode {
    float strength = 0.5f, high = 0.55f; // where its middle is, share of the height
    Mist();
    const char* typeName() const override { return "mist"; }
    void update(UiContext& ctx, float dt) override;
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;

private:
    TextureRef m_image;
    float m_time = 0.0f;
};

// The great plate of the cover, for the side of the main menu: bolts, a seam above its foot, a break, a black rail.
struct Hull : UiNode {
    float foot = 0.0f; // units from the lower edge to the seam; 0: none
    Hull();
    const char* typeName() const override { return "hull"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override;

private:
    TextureRef m_wear, m_crack, m_clamp, m_hose;
};

// A button with a picture of the place it leads to. Its text is kCream, on the dark side of the picture.
struct SceneButton : SignButton {
    TextureRef scene, dark;
    vec2 middle{0.5f};
    SceneButton(const std::string& file, vec2 middle); // "scenes/ferry.jpg"
    const char* typeName() const override { return "scene_button"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;
};

// What the keys do now, each key as a cap: "Enter or click  take     Esc  close". Two spaces after a key, more after
// what it does; lines as in the text.
struct KeyHints : UiNode {
    float size = 18.0f;
    KeyHints();
    const char* typeName() const override { return "key_hints"; }
    vec2 measureContent(UiContext& ctx, float) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;

private:
    template <typename F> vec2 each(UiContext& ctx, F&& put) const; // put(text, where, is a key); the size of all
    TextFormat format(UiContext& ctx, bool key) const;
};

void fitIn(UiNode& page);                                                          // shrinks it as a whole while what it is in is too low for it
Picture& seam(UiNode& row, float height);                                          // between two parts of a plate
Picture& frame(UiNode& over);                                                      // a bolted frame around all of `over`, on top of what it has now
UiNode& roundel(UiNode& parent, const std::string& icon, float size, vec4 colour = kInk); // a sign on a ceramic disc
void setRoundel(UiNode& roundel, const std::string& icon);
// The head of a part of a page: a sign on a disc, the words, and a scale to the end. More can be added after them.
UiNode& section(UiNode& parent, const std::string& icon, const std::string& text, float size = 24.0f);

// For those that draw everything themselves, all in pixels. Without pictures: plain boxes.
void drawSlice(UiDrawList& list, const char* file, float border, float scale, UiRect box, vec4 tint, vec4 plain);
void drawPane(UiDrawList& list, UiRect box, float pixels, float opacity); // a small glass panel over the game
void drawGauge(UiDrawList& list, UiRect box, float share, int parts, float pixels, vec4 colour, float opacity); // `parts` pieces, lit up to `share`
void drawEdge(UiDrawList& list, UiRect box, float pixels, vec4 colour); // the cut corners of a button, as a line

} // namespace wl
