#pragma once
// Slots that hold stacks of items, and what you have on you: the pack, the dry pouch, and the kit you
// wear and hold (two guns, a tool, three quick slots, the pack itself, a vest and boots).
#include "Items.h"

namespace wl {

struct Stack {
    std::string item;
    int count = 0;
    // How many of them you brought from home, and how many are the free kit's. The rest was found.
    int own = 0, free = 0;
    // A gun: the parts fitted to it, and the rounds in it.
    std::vector<std::string> mods;
    int rounds = 0;
    float worn = 0.0f; // points missing from this vest, until repaired or the raid ends
    int level = 1; // and its own level, 1 to 4

    bool empty() const { return count <= 0; }
    int found() const { return count - own - free; }
    bool plain() const { return mods.empty() && rounds == 0 && worn == 0.0f && level <= 1; } // no: it is one of a kind and joins no other
    bool worked() const { return !mods.empty() || level > 1; } // a gun with parts or raised: never sold or used up as if it were any gun
    Stack split(int n);         // takes n off: the free ones first, then found, then your own
    void join(const Stack& s);
    friend bool operator==(const Stack&, const Stack&) = default;
};
float kgOf(const LootData& data, const Stack& s); // fitted parts included

// A whole number from a save. Throws `what` for anything else: 1.9, true, or one that is out of range.
int wholeNumber(const Json& j, int least, int most, const char* what);
Json toJson(const Stack& s);
// Throws on a mistake. An item that no longer exists gives an empty stack and is counted in `lost`; so is a part on a gun.
Stack stackFrom(const Json& j, const LootData& data, int& lost);

// What a slot is for. Most are for anything.
enum class Takes { Any, Gun, Tool, Quick, Pack, Vest, Boots };
const char* takesName(Takes t); // "Gun"
bool suits(Takes t, const ItemDef& d);

class Store {
public:
    std::vector<Stack> slots;
    std::vector<Takes> takes; // one for each slot; none: anything
    float mostKg = 0.0f;     // of everything in it; 0: no limit
    float mostSlotKg = 0.0f; // of one slot; 0: no limit
    bool smallOnly = false;  // nothing bulky

    float weight(const LootData& data) const;
    bool empty() const;
    int count(const std::string& item) const;
    // Onto stacks of the same first, then into free slots. Gives how many went in.
    int add(const LootData& data, const std::string& item, int count);
    int add(const LootData& data, Stack& s); // what went in is gone from `s`
    int room(const LootData& data, const std::string& item, int count) const; // how many of them would go in
    Stack take(int slot, int count); // up to that many
    bool valid(int slot) const { return slot >= 0 && slot < static_cast<int>(slots.size()); }
    Takes use(int slot) const { return static_cast<size_t>(slot) < takes.size() ? takes[static_cast<size_t>(slot)] : Takes::Any; }

    Json save() const;
    // Throws on a mistake. Items that no longer exist are left out and counted in `lost`.
    void load(const Json& j, const LootData& data, int& lost);

private:
    friend int move(const LootData&, Store&, int, Store&, int, int);
    // Of one more item like `s`: how many this slot takes when `there` is in it, whatever the whole store weighs.
    int slotRoom(const LootData& data, int slot, const Stack& s, const Stack& there) const;
    int weightRoom(const LootData& data, float each) const;
    int put(const LootData& data, Stack& s, bool really);
};

// From one slot to another, in the same store or not: into a free slot, onto the same item, or, with the whole
// stack, in exchange for what is there. As many as the limits allow; gives how many moved.
int move(const LootData& data, Store& from, int slot, Store& to, int target, int count);
// The same, to wherever there is room.
int moveAny(const LootData& data, Store& from, int slot, Store& to, int count);
// Why a move did not go, in a few words for the screen.
std::string whyNot(const LootData& data, const Store& from, int slot, const Store& to, int target, int count);

// --- Parts on guns ----------------------------------------------------------------------------
// Only what belongs together; where and how long it takes is up to whoever asks (at once at home, some seconds in a raid).
// The part in `from` goes on the gun in `guns`; the one it had in that place takes its slot.
bool fitPart(const LootData& data, Store& from, int slot, Store& guns, int gun, std::string* why = nullptr);
// All parts and the rounds come off, as stacks. Its level stays.
std::vector<Stack> stripGun(const LootData& data, Stack& gun);

// --- Sorting ----------------------------------------------------------------------------------
enum class Order { Kind, Name, Weight, Count, End };
const char* orderName(Order o);
enum class Shelf { All, Guns, Gear, Salvage, Goods, Papers, End }; // what the list shows
const char* shelfName(Shelf s);
bool onShelf(Shelf s, ItemKind k);
// The slots that have something from that shelf, in that order. Nothing is moved.
std::vector<int> listed(const LootData& data, const Store& s, Shelf shelf, Order order);
// Joins what can be joined and puts it in order, with the free slots at the end. Not for slots with a use.
void tidy(const LootData& data, Store& s, Order order = Order::Kind);

// --- What you have on you ---------------------------------------------------------------------
enum class Where { Pack, Pouch, Case, Kit, Storage };
struct Slot {
    Where where = Where::Pack;
    int index = 0;
    friend bool operator==(const Slot&, const Slot&) = default;
};
struct Thing { // a stack and where it was
    Slot slot;
    Stack stack;
    friend bool operator==(const Thing&, const Thing&) = default;
};
using Things = std::vector<Thing>;
Json toJson(const Things& t); // a list: two of them joined are a valid one
Things thingsFrom(const Json& j, const LootData& data, int& lost); // throws on a mistake

enum class Keep { // what comes home
    All,
    PouchAndOwn, // not what was found on the way
    Pouch
};

// The equipped vest and carried plates before a repair. Zero restored means there is no repair to make.
struct VestRepair {
    float current = 0.0f, maximum = 0.0f, restored = 0.0f;
    int plates = 0;
};

struct Pack {
    Store bag, pouch, kit;
    // Guns, tool, quick slots, pack, vest, boots: the places of the kit.
    static constexpr int kGuns = 0, kTool = 2, kQuick = 3, kPack = 6, kVest = 7, kBoots = 8, kKitSlots = 9;
    // Yes: how much goes in depends on the pack you wear. No: always the usual one, as in the loot test.
    bool worn = false;

    Pack();
    // Sizes and limits. Never throws anything out: what is over the limit stays, without free slots beside it.
    void fit(const LootRules& rules);
    void fit(const LootData& data);    // the same, with the pack you wear
    // More slots and kg than the pack itself has, from upgrades.
    int moreSlots = 0;
    float moreKg = 0.0f;
    float carries = 0.0f; // kg the pack is made for; bag.mostKg is 0 when it takes more all the same

    float weight(const LootData& data) const { return bag.weight(data) + pouch.weight(data); }
    float load(const LootData& data) const; // on your legs: with the kit, as "Kit Weight" says
    int count(const std::string& item) const;
    bool useUp(const std::string& item, int n = 1); // quick slots first, then pack, then pouch. All n or none
    Store* store(Where w); // null for a place that isn't on you

    // Everything on you, without changing it.
    Things all() const;
    bool empty() const { return bag.empty() && pouch.empty() && kit.empty(); }
    void clear();
    // Back where they were, or else wherever they go. Gives what found no room.
    Things put(const LootData& data, const Things& things);
    void mark(); // everything that isn't the free kit's is your own

    // The end of a raid. Takes out what comes home. The free kit goes back to the town, so it is in neither
    // this nor rest(). Vests come back whole, even if they were not repaired during the raid.
    Things takeHome(Keep keep);
    Things rest(); // takes out all that is left: lost
    // Going down: hands over the bag and the kit. The pouch stays yours.
    std::vector<Stack> lose();
};

} // namespace wl
