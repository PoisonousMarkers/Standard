#pragma once
// A sheet of paper with something on it: a page of the register, a memo, what a machine printed, a note by hand.
// The words come from Story.h. Lines, columns and holes are drawn here so that they always fit the words; what has
// happened to the paper comes from tools/art/wrackline_ui/paper.py.
#include "ItemUi.h"
#include "Story.h"

namespace wl {

struct SheetView : UiNode {
    const Story* story = nullptr; // must outlive it
    std::string of;               // the page or note; empty: the last sheet
    std::string line;             // what stands on the last sheet, by your hand
    const StoryEnding* ending = nullptr; // not a sheet but the foot of the register, with the line that this ending adds
    bool isSigned = false;        // Rhoda's name is under it
    float least = 0.0f;           // units: it is at least this high, unless a part of it is missing

    SheetView();
    const char* typeName() const override { return "sheet"; }
    // For tests: all that can be read on it, and by how many units a word stands over the edge of the paper (0: none).
    std::string words() const;
    float overhang() const;
    vec2 measureContent(UiContext& ctx, float maxWidth) override;
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override;

private:
    struct Bit { // words, at a place of the sheet
        TextLayout words;
        vec2 at{0.0f};
    };
    struct Stroke {
        vec2 a, b;
        vec4 colour;
        float thick;
    };
    struct Laid {
        std::string key;
        std::vector<Bit> bits;
        std::vector<Stroke> strokes;
        std::vector<UiRect> bands; // of the paper of a machine
        StorySheet::Paper paper = StorySheet::Paper::Memo;
        float wide = 1.0f; // its share of the room there is
        float high = 0.0f, ruled = 0.0f, pitch = 0.0f; // ruled: where the lines of a notepad begin, one each `pitch`
        StorySheet::Torn torn = StorySheet::Torn::No;
        u32 dice = 0;
    } m_laid;
    std::map<std::string, FontRef> m_fonts;

    const FontRef& font(const std::string& file);
    void lay(UiContext& ctx, float width);
    float highest() const { return m_laid.torn == StorySheet::Torn::No && m_laid.wide == 1.0f ? std::max(m_laid.high, least) : m_laid.high; }
};

} // namespace wl
