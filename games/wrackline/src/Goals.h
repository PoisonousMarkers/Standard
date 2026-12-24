#pragma once
// What you are working towards: one level of a workshop, one thing to build or one contract, pinned in the town. What it
// needs has a mark on every slot, and the page before a raid says what is missing. No screen.
#include "Town.h"

namespace wl {

struct Goal {
    enum class Kind { None, Level, Recipe, Contract };
    Kind kind = Kind::None;
    std::string id; // of the workshop, the recipe or the contract
    int level = 0;  // Level: the one to reach
    explicit operator bool() const { return kind != Kind::None; }
    friend bool operator==(const Goal&, const Goal&) = default;
};

class Goals {
public:
    const Goal& goal() const { return m_goal; }
    void toggle(Goal g); // the same one again: none
    // Drops what is done or no longer there, and says so in one line; "" when nothing changed.
    std::string fit(const Town& town);
    void built(const std::string& recipe); // the town knows only of the first one of each. fit() says it

    std::string name(const Town& town) const; // "Gun bench level 2"; "" without a goal
    // The things it takes, all of them. For what you can't build yet also the drawing that teaches it.
    Bill bill(const Town& town) const;
    int needs(const Town& town, const std::string& item) const; // how many of it; 0: none
    std::string missing(const Town& town) const; // "Still needs 3 Bolts, 1 Gun coil and 40 chits."

    Json save() const;
    void load(const Json& j); // never fails: what can't be read is no goal, and never a reason to refuse a file

private:
    Goal m_goal;
    bool m_built = false;
};

HomeFile::Section goalsSection(Goals& goals);

} // namespace wl
