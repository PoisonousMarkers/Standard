#pragma once
// A game's authored content outside the scene: items, NPCs with their dialogue,
// and named sequences. Lives in the project folder as JSON so the editor can
// edit it and the game loads it at startup:
//
//   <project>/data/items.json               [ {item}, ... ]
//   <project>/data/npcs/<id>.json           one NpcDef each
//   <project>/data/sequences/<id>.json      one Sequence each
//
//   GameData data;
//   data.load(assets.root());   // missing folders are fine (empty data)
//   const ItemDef* can = data.findItem("can_full");
#include "gameplay/Action.h"
#include "gameplay/Condition.h"
#include "math/Math.h"
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace sd {

struct ItemDef {
    std::string id;           // unique, used by conditions ("has(id)") and actions
    std::string name;         // shown in the inventory
    std::string examine;      // shown when the item is examined; "" = nothing
    vec3 color{0.8f};         // inventory swatch / fallback mesh colour
    vec3 dot{0.0f};           // small accent (e.g. a flame); black = none
    std::string icon;         // optional texture path
};

enum class NodeMode {
    Normal, // plays every time it is picked
    Once,   // picked at most once per playthrough
    Cycle,  // plays one line per visit, in order, wrapping
};

struct DialogueNode {
    std::string id;           // unique per npc; voice files are voice/<id>_<n>.wav (n from 1)
    Condition when;           // empty = always
    NodeMode mode = NodeMode::Normal;
    std::vector<std::string> lines;
    ActionList actions;       // run after the last line
    // Runtime only (not saved): set on the node handed to GameplayHost::say. A Cycle node
    // plays one line per visit, so lines[i] there is voiced by voice/<id>_<voiceOffset+i+1>.wav.
    int voiceOffset = 0;
};

// Played when the player uses one of `items` on the npc. First match wins.
struct ShowRule {
    std::vector<std::string> items; // empty = any item
    DialogueNode node;
};

struct NpcDef {
    std::string id;           // file name, referenced by Say / Talk / NpcSpawn
    std::string name;         // speaker label, e.g. "WICK"
    vec3 color{1.0f};         // speaker label colour
    std::string blip;         // typewriter sound id
    float charsPerSecond = 40.0f;
    std::vector<DialogueNode> talk; // first node whose `when` holds is played
    std::vector<ShowRule> show;
    std::string fallback;     // said when an item matches no show rule
    std::string fallbackId;   // its voice id
};

struct Sequence {
    std::string id;
    std::string notes;        // free text for the author
    ActionList actions;       // a timeline; see Action::at
};

class GameData {
public:
    std::vector<ItemDef> items;
    std::vector<NpcDef> npcs;
    std::vector<Sequence> sequences;

    const ItemDef* findItem(const std::string& id) const;
    const NpcDef* findNpc(const std::string& id) const;
    NpcDef* findNpc(const std::string& id);
    const Sequence* findSequence(const std::string& id) const;
    Sequence* findSequence(const std::string& id);

    // Reads <root>/data. Returns false if a file exists but can't be parsed; `errors`
    // lists every problem (bad JSON, unknown action type, condition parse errors),
    // and everything that did parse is kept.
    bool load(const std::filesystem::path& root, std::vector<std::string>* errors = nullptr);
    // Writes <root>/data, removing npc / sequence files whose ids no longer exist. Files that
    // load can't read are never lost: they are left alone, or kept as "<name>.bak" when a new
    // file takes their place.
    bool save(const std::filesystem::path& root) const;

    // Whole-data JSON (used by the editor's undo snapshots).
    void toJson(nlohmann::ordered_json& out) const;
    bool fromJson(const nlohmann::ordered_json& in, std::vector<std::string>* errors = nullptr);

    // Problems an author should fix: conditions that don't parse, actions naming
    // unknown items / npcs / sequences, duplicate ids. Entity names are not checked here.
    std::vector<std::string> lint() const;
};

void toJson(const ItemDef& v, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, ItemDef& out, std::string* error = nullptr);
void toJson(const NpcDef& v, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, NpcDef& out, std::string* error = nullptr);
void toJson(const Sequence& v, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, Sequence& out, std::string* error = nullptr);

} // namespace sd
