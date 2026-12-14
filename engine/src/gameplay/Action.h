#pragma once
// Actions: the steps that interactables, triggers, dialogue and sequences run.
// One flat struct so the editor can show any action with one form, and files
// stay readable:
//
//   {"type":"SetFlag","target":"seq","value":4,"at":2.0}
//   {"type":"Give","target":"can_empty"}
//   {"type":"TweenEmissive","target":"row_flame_0","color":[1.5,0.2,0.1],"duration":0.8}
//   {"type":"Hook","target":"endA"}
//
// `at` is seconds after the list starts; all actions of a list are scheduled at
// once, so a list is a timeline. Entities are named by their Name component.
#include "math/Math.h"
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace sd {

enum class ActionType {
    // state
    SetFlag,  // target = flag, value
    AddFlag,  // target = flag, value (delta)
    Give,     // target = item
    Take,     // target = item
    Swap,     // target = item, text = replacement item
    // feedback
    Look,     // text: a one-line description shown to the player
    Say,      // target = npc id, lines: spoken by that npc
    Talk,     // target = npc id: start the npc's dialogue (picks a node, like clicking them)
    Sound,    // target = sound id, amount = volume (default 1), value = pitch percent (0 = 100)
    // world (target = entity name)
    Show,
    Hide,
    Enable,       // interactable / light / trigger on
    Disable,      // ... off
    Move,         // to vec (position); duration > 0 tweens
    Rotate,       // to vec (euler degrees); duration > 0 tweens
    TweenLight,   // PointLight intensity -> amount, colour -> color (if color.a > 0) over duration
    TweenEmissive,// MeshRenderer emissive -> color.rgb * amount over duration
    // flow
    PlaySequence, // target = sequence id
    Hook,         // target = hook name: handled by game code (GameplayHost::hook)
};

const char* actionTypeName(ActionType t);
bool actionTypeFromName(const std::string& name, ActionType& out);
const std::vector<std::string>& actionTypeNames(); // in enum order, for editor combos

struct Action {
    ActionType type = ActionType::SetFlag;
    float at = 0.0f;       // start time within its list, seconds
    float duration = 0.0f; // tweens; 0 = instant
    std::string target;
    std::string text;
    int value = 0;
    float amount = 1.0f;
    vec3 vec{0.0f};
    vec4 color{0.0f};
    std::vector<std::string> lines;
};

using ActionList = std::vector<Action>;

// Only the fields an action type uses are written; missing keys load as defaults.
void toJson(const Action& a, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, Action& out, std::string* error = nullptr);
void toJson(const ActionList& list, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, ActionList& out, std::string* error = nullptr);

// End time of a list: max(at + duration). Used by the timeline and by sequences.
float listDuration(const ActionList& list);

} // namespace sd
