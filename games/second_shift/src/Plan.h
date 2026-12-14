#pragma once
// The house as data: which doors are open, where things stand, how each room is lit,
// where the keeper waits and what he says, and the notes left about. The director
// rewrites a Plan between visits (and part of it during a visit); the Builder turns a
// Plan into a World. Everything round-trips through JSON (saves, the director's prompt).
//
// The house is a fixed 3 x 3 grid of 6 m rooms plus the porch outside the front door:
//
//            col 0        col 1        col 2
//   row 0   dormitory    lamp room    study        (north, -Z)
//   row 1   kitchen      passage      parlour
//   row 2   pantry       hall         cloakroom
//   row 3                porch                     (outside; the causeway runs south)
//
// Any two neighbouring rooms may have a doorway between them (an "edge"); the plan says
// which are open. Rooms nobody can reach stay dark and unvisited until a door opens.
#include <Standard.h>
#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace shift {

using Json = nlohmann::ordered_json;

constexpr float kCell = 6.0f;    // room size, metres
constexpr float kWallH = 3.0f;
constexpr float kWallT = 0.2f;
constexpr float kDoorW = 1.2f;
constexpr float kDoorH = 2.2f;

struct RoomDef {
    const char* id;
    const char* name;  // shown on the designer map and in the director's prompt
    int col, row;
    const char* kit;   // wall model
    unsigned wall, floor;
    bool outdoor;
};
const std::vector<RoomDef>& rooms();
const RoomDef* findRoom(const std::string& id);
sd::vec3 roomCenter(const RoomDef& r);
// The room whose box holds a point ("" outside every room). The porch reaches out along the causeway.
std::string roomAt(sd::vec3 p);

// A wall between two neighbouring rooms, where a doorway can be.
struct EdgeDef {
    std::string id;   // "<a>-<b>"
    std::string a, b; // a is west of / north of b
    sd::vec3 mid;     // centre of the doorway on the floor
    bool alongX;      // the wall runs along X (rooms north / south of each other)
};
const std::vector<EdgeDef>& edges();
const EdgeDef* findEdge(const std::string& id);
const EdgeDef* edgeBetween(const std::string& a, const std::string& b);
inline constexpr const char* kFrontDoor = "hall-porch";

// Nine places in every room where something can stand: nw n ne w c e sw s se, 2 m apart.
const std::vector<std::string>& spotNames();
bool validSpot(const std::string& spot);
sd::vec3 spotPos(const std::string& room, const std::string& spot);

// What can be placed, with the model it draws and the box it blocks.
struct PropKind {
    const char* id;
    const char* model;
    sd::vec3 size;    // collision / click box (x, y, z) at yaw 0
    bool solid;       // blocks walking
    const char* look; // the default look line
};
const std::vector<PropKind>& propKinds();
const PropKind* findKind(const std::string& id);

struct Prop {
    std::string id;   // unique; "oil_can" is the one the shift needs
    std::string kind;
    std::string room;
    std::string spot;
    float yaw = 0.0f; // degrees
    std::string look; // "" = the kind's
};

struct Mood {
    sd::vec3 color{1.0f, 0.78f, 0.52f};
    float intensity = 1.0f; // 0.1 .. 2
    float flicker = 0.08f;  // 0 .. 0.6
};

struct Note {
    std::string id;
    std::string room, spot;
    std::vector<std::string> lines;
};

struct Keeper {
    bool present = true;
    std::string room = "passage";
    std::string spot = "ne";
    std::string facing = "center"; // center | door | wall
    std::vector<std::string> lines;
};

// What changes behind the player once the Lamp is fed (applied live, during the visit).
struct LatePhase {
    std::vector<std::string> seal;
    std::vector<std::string> open;
    bool moveKeeper = false;
    std::string keeperRoom, keeperSpot;
    bool empty() const { return seal.empty() && open.empty() && !moveKeeper; }
};

struct Plan {
    int visit = 1;
    std::set<std::string> openDoors;
    std::vector<Prop> props;
    std::map<std::string, Mood> moods; // rooms not listed use the default mood
    std::vector<Note> notes;
    Keeper keeper;
    std::string lampLook;
    LatePhase late;

    Prop* findProp(const std::string& id);
    const Prop* findProp(const std::string& id) const;
    Note* findNote(const std::string& id);
    Mood mood(const std::string& room) const;
    bool doorOpen(const std::string& edge) const { return openDoors.count(edge) > 0; }
    // The plan as it stands after the Lamp is fed.
    Plan afterLamp() const;
};

void toJson(const Plan& p, Json& out);
bool fromJson(const Json& in, Plan& out, std::string* error = nullptr);

Plan basePlan();

// Rooms reachable from `from` through open doors.
std::set<std::string> reachable(const Plan& plan, const std::string& from = "porch");

// Short text descriptions for logs, the designer map and the director's prompt.
std::string describe(const Plan& plan);

std::string hexColor(sd::vec3 c);
bool parseHexColor(const std::string& s, sd::vec3& out);

} // namespace shift
