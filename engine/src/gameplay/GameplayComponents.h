#pragma once
// Scene components for authored gameplay. They are reflected (see
// registerGameplayComponents) so they show in the editor's inspector and save in
// scene files. Rules and actions are stored with custom JSON; the editor draws
// them with its own widgets.
#include "gameplay/Action.h"
#include "gameplay/Condition.h"
#include "math/Math.h"
#include <string>
#include <vector>

namespace sd {

// What happens when the player uses something on an Interactable.
struct UseRule {
    std::vector<std::string> items; // the selected item must be one of these; empty = empty hands; "*" = any item
    Condition when;                 // extra condition; empty = always
    ActionList actions;
};

// Something the player can click. Needs a Collider on the same entity (or a child)
// on the game's interact layer; the editor offers to add one.
struct Interactable {
    std::string id;           // for Enable / Disable and hooks; "" = the entity's Name
    std::string prompt;       // hover text, e.g. "Bed"; "" = none
    std::string look;         // said with empty hands when no rule matches
    std::vector<UseRule> rules; // first match wins
    bool enabled = true;
};

// Fires its actions when the player's feet enter the box (centred on the entity,
// in its local space scaled by the Transform).
struct Trigger {
    vec3 size{1.0f};
    Condition when;
    ActionList actions;
    bool once = true;
    bool enabled = true;
};

// A region with its own mood. The innermost (smallest) box containing the player wins.
struct Area {
    std::string id;
    vec3 size{4.0f};
    vec3 ambient{0.05f};
    vec3 fogColor{0.05f};
    float fogStart = 2.0f;
    float fogEnd = 20.0f;
    float music = 1.0f;       // music volume multiplier
    std::string ambience;     // looping sound id; "" = keep
    float blendSeconds = 1.5f;
};

// Flickers the PointLight on the same entity: intensity = base * (1 + flicker * noise(hz)).
struct LightFlicker {
    float base = 1.0f;
    float flicker = 0.1f;     // fraction
    float hz = 2.0f;
    float phase = 0.0f;
};

// Marks an entity as an npc's body: clicking it starts that npc's dialogue
// (or its show rules when an item is selected).
struct NpcSpawn {
    std::string npc;          // NpcDef::id
};

// Where the player starts when the scene is played.
struct PlayerStart {
    float yaw = 0.0f;   // degrees
    float pitch = 0.0f; // degrees
};

// Registers the components above with sd::reflect (category "Gameplay"). Call once
// at startup, after registerBuiltinComponents. Safe to call more than once.
void registerGameplayComponents();

void toJson(const UseRule& r, nlohmann::ordered_json& out);
bool fromJson(const nlohmann::ordered_json& in, UseRule& out, std::string* error = nullptr);

} // namespace sd
