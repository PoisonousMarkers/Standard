#pragma once
// What a thing is for: everything in the town that asks for it now or later, how many you have and what you can spare.
// It follows from the town's own data, so nothing has to be written down for an item. No screen.
#include "Goals.h"
#include <set>

namespace wl {

struct Use {
    enum class Kind {
        Contract, // that is up
        Level,    // of a workshop: the next one, or with `later` one after it
        Table,    // the upgrade table
        Build,    // of what you know how to build
        GunLevel, // raising guns
        Learn,    // building what you have not learned yet. `name` is the drawing that teaches it
        Teach,    // it is a drawing: `need` things can still be learned from it
        Story     // a page of the register
    };
    Kind kind = Kind::Contract;
    std::string id, name;    // "gun_bench", "Gun bench level 2"
    int need = 1, most = 0;  // of this item; `most` when it is not always as many
    int level = 0;
    bool later = false;      // a level further on
    bool goal = false;       // the pinned one
};

struct ItemUses {
    std::vector<Use> open;   // the goal, contracts, levels, then the rest
    int home = 0, with = 0;  // in the storage, and on you
    int keep = 0;            // for the goal, the open contracts and the next levels
    int promised = 0;        // for the goal and the open contracts, and a core for any level to come: a sale asks about these
    int have() const { return home + with; }
    int missing() const { return std::max(keep - have(), 0); }
    int spare() const { return std::max(have() - keep, 0); }
};
// Without building, raising guns and learning in `keep`: otherwise nothing could ever be spared.
ItemUses usesOf(const std::string& item, const Town& town, int with = 0, const Goals* goals = nullptr);
// The first of `keep` that `have` things are not enough for, in the order of `open`; null: they are. `left`: how many more it takes.
const Use* shortOf(const ItemUses& uses, int have, int* left = nullptr);
int mine(const Pack& pack, const std::string& item); // without the free kit's things and guns that are not plain

std::string wantedText(const ItemUses& uses); // all of it, a line each: Trade and Build

// One line for a prompt or a plate, never longer than `most` letters.
struct UseLine {
    std::string text;    // empty for gear that nothing asks for: its own text says what it does
    bool goal = false;   // it is about the goal
    bool wanted = false; // something open still lacks it
};
inline constexpr size_t kPlateLine = 60, kPromptLine = 40; // in the pack and the storage, and over a thing on the ground
UseLine useLine(const std::string& item, const ItemUses& uses, const Town& town, size_t most = kPlateLine);

// Before a sale of `count`: the question to ask, or "" when nothing promised is touched.
std::string saleQuestion(const std::string& item, const ItemUses& uses, int count, const Town& town);

// What the things found in a raid brought your goal, the workshops and the contracts closer to, the goal first. `before`: how many
// were at home. Contracts that can be delivered now are left out, the report names those itself.
std::vector<std::string> progress(const Town& town, const Goals& goals, const std::map<std::string, int>& before, const std::set<std::string>& found, size_t most = 3);

// What the pack and the storage ask about a thing.
struct Purposes {
    std::function<UseLine(const std::string& item)> line;
    std::function<bool(const std::string& item)> goal; // the goal needs it: a mark on its slot
};
// What a plate says below a thing's name and weight: what it does, and what it is for.
std::string withUse(const std::string& does, const ItemDef& item, const UseLine& use);

} // namespace wl
