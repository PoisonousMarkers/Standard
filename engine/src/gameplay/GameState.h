#pragma once
// Runtime game state shared by conditions, actions and dialogue: integer flags
// and a small inventory. Everything here round-trips through JSON (save games,
// the editor's live Flags panel).
//
//   GameState s;
//   s.set("seq", 3);
//   s.give("papers");
//   if (s.get("seq") >= 3 && s.has("papers")) ...
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

class GameState {
public:
    explicit GameState(int slotCount = 4) : m_slots(static_cast<size_t>(slotCount)) {}

    // Flags: missing flags read as 0.
    int get(const std::string& flag) const;
    void set(const std::string& flag, int value);
    void add(const std::string& flag, int delta) { set(flag, get(flag) + delta); }
    const std::unordered_map<std::string, int>& flags() const { return m_flags; }

    // Inventory: fixed slots, empty string = free.
    const std::vector<std::string>& slots() const { return m_slots; }
    bool has(const std::string& item) const;
    bool give(const std::string& item);  // first free slot; false if full
    void take(const std::string& item);  // every slot holding it; clears the selection if it was selected
    void swap(const std::string& from, const std::string& to); // in place, keeps slot and selection
    int selected() const { return m_selected; }
    void select(int slot);               // -1 = nothing
    std::string selectedItem() const;

    void clear(); // all flags and items, selection -1

    void toJson(nlohmann::ordered_json& out) const;   // {"flags":{...},"slots":[...],"selected":-1}
    void fromJson(const nlohmann::ordered_json& in);

private:
    std::unordered_map<std::string, int> m_flags;
    std::vector<std::string> m_slots;
    int m_selected = -1;
};

} // namespace sd
