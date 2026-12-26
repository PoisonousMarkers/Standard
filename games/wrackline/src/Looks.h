#pragma once
// How the player's armour looks: other parts for the head, the arms and the legs, and the colours of the plates, the
// cloth and the marks. Looks only, no rule of the game asks for them. They are bought once with the town's money, are
// not items, and stay yours when you go down. What there is comes from assets/data/looks.json; LookArt.h draws it.
#include "Dress.h"
#include "Home.h"
#include "Town.h"
#include <set>

namespace wl {

enum class LookSlot { Helmet, Arms, Legs, Plates, Cloth, Marks, Count };
inline constexpr size_t kLookSlots = static_cast<size_t>(LookSlot::Count);
static_assert(kLookSlots == kLookParts + kLookColours); // the parts come first
const char* lookSlotId(LookSlot s);     // as in the file
const char* lookSlotName(LookSlot s);

struct LookChoice {
    LookSlot slot = LookSlot::Helmet;
    std::string id, name, about;
    std::string model;          // a part: a file of models/looks; empty: the suit's own
    std::optional<vec3> colour; // linear; none: as the files are painted
    vec3 shown{0.0f};           // of a colour, for the screen: sRGB
    int price = 0;
    Trim collection = Trim::None;
};

struct LookData {
    std::vector<LookChoice> all;
    bool load(std::string* error = nullptr); // from the assets
    bool parse(const std::string& text, std::string* error = nullptr); // false: nothing has changed
    std::vector<const LookChoice*> of(LookSlot slot) const; // the first is what everyone starts with
    const LookChoice* find(LookSlot slot, std::string_view id) const;
};

// By "helmet=runner,plates=rust", for pictures and tests. What there is not is left out, and `error` names it.
Dress dressFrom(const LookData& data, const std::string& text, std::string* error = nullptr);
Dress dressFrom(const std::string& text); // the shipped data, and a warning in the log

// What the player has bought and has on.
class Wardrobe {
public:
    explicit Wardrobe(const LookData& data) : m_data(data) { startNew(); }
    const LookData& data() const { return m_data; }

    const LookChoice& worn(LookSlot slot) const;
    bool owns(const LookChoice& c) const { return c.price == 0 || m_owned.contains(key(c)); }
    Can canPut(const LookChoice& c, const Town& town) const; // on: it is yours, or you have the money for it
    Can put(const LookChoice& c, Town& town);                // on, and buys it first when it is not yours yet
    Dress dress() const;
    Dress dress(const LookChoice& tried) const; // with that one instead, to look at

    Dress previewSet(Trim set) const;
    void putSet(Trim set);
    void startNew();
    Json save() const;
    bool load(const Json& j, std::string* error = nullptr); // what the data no longer has is left out
    HomeFile::Section section();                            // "looks"

private:
    static std::string key(const LookChoice& c) { return std::string(lookSlotId(c.slot)) + "/" + c.id; }
    const LookData& m_data;
    std::array<std::string, kLookSlots> m_worn;
    std::set<std::string> m_owned;
};

} // namespace wl
