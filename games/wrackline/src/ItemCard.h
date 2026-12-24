#pragma once
// The thing you look at, as you would hold it: it turns, and beside it stands what it does as bars, how many of them you
// have and where, and what it is worth. The storage, the traders and the pack in a raid have one each.
#include "Compare.h"
#include "ItemShots.h"
#include "ItemUi.h"

namespace sd {
class Input;
}

namespace wl {

struct CardFacts {
    Stack thing;                 // empty: nothing to show
    std::vector<Stack> rivals;   // what you have in its place: a mark on each bar shows the first one's
    std::string rivalIs;         // "Your Halyard"; empty: by its name
    struct Count {
        std::string where;       // "In the storage"
        int count = 0;
        int most = 0;            // what goes into one slot; 0: only a number
    };
    std::vector<Count> counts;
    std::vector<std::string> worth; // "Breaker's yard pays 12"
    std::string need;            // what it is still wanted for: a line each
    std::string note;            // one more line, such as why something can't be done
};

float cardTurn(const Input& in, float dt); // how far the right stick turns it

class ItemCard {
public:
    enum class Shape {
        Strip, // across the foot of a page: the thing, its words, its bars, how many
        Small  // the pack in a raid: the thing with two short lines, and two bars' room
    };
    // `tuning` may be null: then guns have no numbers. It and `data` must outlive the card.
    void build(UiNode& parent, Shape shape, const LootData& data, const Tuning* tuning);
    void useParts(const GunModCatalog* parts, const GunLevels* levels) { m_parts = parts, m_levels = levels; }
    void show(const CardFacts& facts);
    void update(float dt, float turn = 0.0f); // each frame while it is seen; radians you turned it by
    void setHigh(float units);                // of a Strip
    UiNode& box() { return *m_box; }
    static constexpr float kHigh = 262.0f, kLow = 208.0f;

private:
    struct Stage; // where it turns
    struct Fill;  // how many go into a slot
    struct StatBar;
    struct Line {
        UiNode* box;
        UiLabel *name, *value, *other;
        StatBar* bar;
    };
    struct Many {
        UiNode* box;
        UiLabel *where, *count;
        Fill* fill;
    };
    float mostOf(const std::string& fact) const; // the highest any gun, or pack, has
    void stats(const CardFacts& facts);

    Shape m_shape = Shape::Strip;
    const LootData* m_data = nullptr;
    const Tuning* m_tuning = nullptr;
    const GunModCatalog* m_parts = nullptr;
    const GunLevels* m_levels = nullptr;
    ItemTurner m_turner;
    bool m_low = false;
    UiNode *m_box = nullptr, *m_words = nullptr, *m_stats = nullptr, *m_have = nullptr;
    Stage* m_stage = nullptr;
    UiLabel *m_kind = nullptr, *m_name = nullptr, *m_does = nullptr, *m_costs = nullptr, *m_needHead = nullptr, *m_need = nullptr, *m_rival = nullptr, *m_note = nullptr, *m_worth = nullptr;
    std::vector<Line> m_lines;
    std::vector<Many> m_many;
    mutable std::map<std::string, float> m_most;
};

} // namespace wl
