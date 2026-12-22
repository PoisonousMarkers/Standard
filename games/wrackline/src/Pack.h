#pragma once
// Slots that hold stacks of items, and the two you carry: the pack and the dry pouch.
#include "Items.h"

namespace wl {

struct Stack {
    std::string item;
    int count = 0;
    bool empty() const { return count <= 0; }
    friend bool operator==(const Stack&, const Stack&) = default;
};

class Store {
public:
    std::vector<Stack> slots;
    float mostKg = 0.0f;     // of everything in it; 0: no limit
    float mostSlotKg = 0.0f; // of one slot; 0: no limit
    bool smallOnly = false;  // nothing bulky

    float weight(const LootData& data) const;
    bool empty() const;
    // Onto stacks of the same first, then into free slots. Gives how many went in.
    int add(const LootData& data, const std::string& item, int count);
    int room(const LootData& data, const std::string& item, int count) const; // how many of them would go in
    Stack take(int slot, int count); // up to that many
    bool valid(int slot) const { return slot >= 0 && slot < static_cast<int>(slots.size()); }

    Json save() const;
    // Throws on a mistake. Items that no longer exist are left out and counted in `lost`.
    void load(const Json& j, const LootData& data, int& lost);

private:
    friend int move(const LootData&, Store&, int, Store&, int, int);
    // Of one more item: how many this slot takes, whatever the whole store weighs.
    int slotRoom(const ItemDef& d, const Stack& s) const;
    int weightRoom(const LootData& data, const ItemDef& d) const;
};

// From one slot to another, in the same store or not: into a free slot, onto the same item, or, with the whole
// stack, in exchange for what is there. As many as the limits allow; gives how many moved.
int move(const LootData& data, Store& from, int slot, Store& to, int target, int count);
// The same, to wherever there is room.
int moveAny(const LootData& data, Store& from, int slot, Store& to, int count);

struct Pack {
    Store bag, pouch;

    void fit(const LootRules& rules); // sizes and limits. Never throws anything out.
    float weight(const LootData& data) const { return bag.weight(data) + pouch.weight(data); }
    // Going down: empties the bag and hands over what was in it. The pouch stays yours.
    std::vector<Stack> lose();
};

} // namespace wl
