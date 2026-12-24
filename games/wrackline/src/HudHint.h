#pragma once
// Words with keys among them, "[Ctrl] to crouch. Low, you are harder to notice.", and the one short hint a raid can give.
#include "HudInk.h"
#include <span>

namespace wl {

struct KeyedWord {
    std::string text;
    bool key = false, joins = false; // joins: it stands right behind what is before it, as the point after a key
    bool operator==(const KeyedWord&) const = default;
};
std::vector<KeyedWord> keyedWords(const std::string& text); // what stands in [ ] is a key

// A key as it is on the keyboard; the buttons of the mouse, the sticks and the cross of a pad are drawn as such. The width.
// `lit`: no, it is there but can't be used now.
float keyCapWide(HudInk& ink, const std::string& name, float high);
float keyCap(HudInk& ink, const std::string& name, vec2 at, float high, bool lit = true);

// Such words laid out in rows no wider than `most`, all about as long.
struct KeyedText {
    struct Row {
        std::vector<KeyedWord> words;
        float wide = 0.0f;
    };
    std::vector<Row> rows;
    float points = 23.0f, high = 38.0f; // of a row
    vec2 size{0.0f};
};
KeyedText keyedText(HudInk& ink, const std::string& text, float points, float most);
void draw(HudInk& ink, const KeyedText& text, vec2 top, vec4 colour); // top: the middle of its upper edge

class HudHint {
public:
    struct Box { vec2 from{0.0f}, to{0.0f}; }; // pixels
    void update(const std::string& hint, bool overPack, std::span<const Box> busy, float dt); // "": it goes
    void draw(HudInk& ink) const;
    void clear() { *this = {}; }

private:
    enum Place { Middle, Low, High, Pack };
    vec2 corner(Place place, vec2 extent, vec2 size) const;
    std::string m_text, m_next;
    std::vector<Box> m_busy;
    float m_shown = 0.0f, m_there = 1.0f;    // opacity; the same while it changes its place
    bool m_pack = false;
    Place m_place = Middle;
    mutable Place m_want = Middle;
};

} // namespace wl
