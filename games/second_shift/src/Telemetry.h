#pragma once
// What the player did on one visit, recorded by the game as it happens: where they spent
// their time, what they looked at and for how long, what they touched, which doors they
// used, whether they spoke to the keeper. The director reads it to decide how the house
// should change for this player.
#include "Plan.h"

namespace shift {

struct Telemetry {
    int visit = 1;
    float seconds = 0.0f;
    float idleSeconds = 0.0f;               // standing still, nothing open
    std::map<std::string, float> roomSeconds;
    std::vector<std::string> route;         // rooms in the order entered (repeats kept)
    std::map<std::string, float> gaze;      // interactable id -> seconds under the cursor
    std::map<std::string, int> touches;     // interactable id -> clicks
    std::map<std::string, int> doorUses;    // edge id -> times walked through
    std::map<std::string, float> keeperNear; // seconds within 3 m of the keeper, by room
    int keeperTalks = 0;
    std::vector<std::string> notesRead;
    float timeToCan = -1.0f, timeToLamp = -1.0f;

    // Per frame. `room` is where the player's feet are, `hover` the interactable under the
    // cursor ("" for none), `moving` whether they walked, `nearKeeper` within 3 m.
    void tick(float dt, const std::string& room, const std::string& hover, bool moving, bool nearKeeper, bool uiOpen);
    void touched(const std::string& id) { ++touches[id]; }

    // The derived facts the director and the rule planner use.
    std::string longestRoom(const std::set<std::string>& exclude = {}) const;
    std::string mostGazed(const std::set<std::string>& exclude = {}) const;
    std::string mostUsedDoor(const std::set<std::string>& exclude = {}) const;
    std::string leastVisitedRoom(const std::set<std::string>& among) const;
    // Interest in a thing: seconds looked at + 2 s per touch.
    float interest(const std::string& id) const;

    std::string summary() const; // a short text for logs and the director's prompt

private:
    std::string m_room;
};

void toJson(const Telemetry& t, Json& out);
bool fromJson(const Json& in, Telemetry& out);

} // namespace shift
