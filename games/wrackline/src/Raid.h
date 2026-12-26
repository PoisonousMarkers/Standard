#pragma once
// One raid from start to end, without a screen: the clock and its phases, the four ways out, your
// lost pack, going down, and the sea that takes what you carry at the end. It is told where the
// player is and says what happened; the player, the ground and the machines are somebody else's.
#include "RaidParts.h"
#include "WorkMotion.h"

namespace wl {

enum class Phase { Ebb, Slack, Flood, LastWater, Over };
const char* phaseName(Phase p);

enum class ExitKind { Gate, Skip, Boat, Hatch, Breach, Hoist };
struct ExitPlace {
    ExitKind kind = ExitKind::Gate;
    std::string name;
    vec3 at{0.0f};    // on the ground: the gate, the call post, the bell buoy, the hatch
    vec3 board{0.0f}; // Skip and Boat: where the car or boat stops for you
    vec2 half{0.0f};  // Gate: you are through it within this of `at`, in x and z
    float yaw = 0.0f; // how it is turned
    std::optional<vec3> winch; // Skip: where it is, if it stands apart
    bool shut = false; // out of order for all of this raid (RaidDeal.h)
};

// What you lost last time, and where the sea left it.
struct LostPack {
    vec3 at{0.0f};
    Json things = Json::array();
    int raid = 0; // the raid it was lost in
};
Json toSave(const LostPack& p);
bool fromSave(const Json& j, LostPack& out);

struct RaidMap {
    std::vector<ExitPlace> exits;
    // Where the sea leaves a pack: on the wrack line (a height in metres) above the place you fell.
    std::function<vec3(const vec3& fell, float wrackLine)> wrack;
    bool lockdown = false;
};

// What the raid has to know about the player in one step.
struct RaidPlayer {
    vec3 feet{0.0f};
    bool alive = true, use = false, crouched = false; // use: pressed in this step
};

enum class RaidFx {
    News, // of what happens in this raid (Happenings.h)
    PhaseBegins, Horn, SkipCalled, Winch, BellRung, CarHere, BoatHere, CarGone, BoatGone, HatchOpened, PackTaken, Refused, Left, Down, SeaTook
};
struct RaidEvent {
    RaidFx type;
    vec3 at{0.0f};
    float noise = 0.0f; // metres it is heard from, for the machines; 0 = silent
    std::string text;   // a line for the screen; may be empty
    Device device = Device::Count;
};

enum class RaidEnd { Left, Down, Sea, Locked };
struct RaidResult {
    RaidEnd how = RaidEnd::Left;
    std::string exit;                 // Left: its name
    double seconds = 0.0;             // on the raid's clock
    double lasts = 0.0;               // the whole raid's length
    Difficulty difficulty = Difficulty::Fair;
    Json home = Json::array(), lost = Json::array(); // things; `lost` is what you no longer have
    std::optional<LostPack> pack;     // waits for you in the next raid
};

class Raid {
public:
    // The rules, tide, map and carried things must outlive the raid. `number` counts raids.
    Raid(const RaidRules& rules, Difficulty difficulty, const RaidTide& tide, const RaidMap& map, Carried& carried, int number,
         std::optional<LostPack> pack = {});

    // The town sent a boat ahead (Boathouse 3): it lies at this exit as soon as there is water for it, without a
    // ring, until the last boat leaves. Before the first step; load() brings it back. False: no boat comes there.
    bool sendBoat(const std::string& exit);

    // A car stops at this skip without a call, and goes again after `stays` seconds: the company tries it out. It can be
    // called as ever afterwards. False: there is one on its way, or none can come.
    bool sendCar(size_t exit, float stays);

    // One fixed step. Nothing moves while paused or once it has ended.
    void step(const RaidPlayer& player, float dt);
    void setPaused(bool paused) { m_paused = paused; }
    bool paused() const { return m_paused; }

    double seconds() const { return m_seconds; }
    double left() const { return std::max(static_cast<double>(m_t.length) - m_seconds, 0.0); }
    Phase phase() const { return phaseAt(m_seconds); }
    Phase phaseAt(double seconds) const;
    float water() const { return waterAt(m_seconds); }
    float waterAt(double seconds) const { return lockdown() ? -1.0e9f : m_tide.height(seconds); }
    const RaidTide& tide() const { return m_tide; }
    // PLACEHOLDER shares of raid duration at which successive perimeter sectors seal.
    static constexpr double kSouth = 0.65, kEast = 0.85;
    static constexpr double kHoistWait = 12.0, kHoistStay = 20.0; // PLACEHOLDER seconds
    static double securityClose(const ExitPlace& p, double length);
    bool lockdown() const { return m_map.lockdown; }
    bool archived() const { return m_archive; }
    bool linked() const { return m_relay; }
    static constexpr vec3 archive{105, 4.08f, -64.4f}, relay{-105, 4.06f, -70};
    struct Station {
        vec3 anchor;
        float floor;
        const char* verb;
        const char* name;
    };
    static const Station& station(Device d);
    std::optional<Device> deviceAt(const vec3& feet) const;
    WorkMotion control(Device d, bool moving = false) const;
    bool ready(Device d) const;
    std::string objective() const;
    std::optional<vec3> terminal(const vec3& feet) const;
    double untilFlooded(float ground) const; // seconds; 0 if it is under water now, kNever if it stays dry
    const RaidTimes& times() const { return m_t; }
    Difficulty difficulty() const { return m_difficulty; }
    int number() const { return m_number; }

    enum class ExitState { Idle, Coming, Here, Used };
    struct Exit {
        ExitState state = ExitState::Idle;
        double comes = 0.0, goes = 0.0, winch = 0.0; // times on the raid's clock
        bool test = false; // nobody called it
        bool obstructed = false; // sampled from the landing each step
    };
    const ExitPlace& place(size_t exit) const { return m_map.exits[exit]; }
    const Exit& exit(size_t exit) const { return m_exits[exit]; }
    size_t exits() const { return m_exits.size(); }
    // When it can be used, from now on: [from, to). Both kNever if that is over.
    struct Window {
        double from = kNever, to = kNever;
    };
    Window window(size_t exit) const;
    bool open(size_t exit) const;
    std::string status(size_t exit) const;   // "Open until 22:21", "Opens at 17:28", "Comes in 32 s"
    // On the ground, or on the water once that is above it.
    vec3 afloat(const vec3& at) const { return {at.x, std::max(at.y, water()), at.z}; }

    const std::optional<LostPack>& lostPack() const { return m_pack; } // still lying there
    std::string prompt(const RaidPlayer& player) const; // what the use key would do here; "" for nothing
    // The same for a display that has its own words.
    struct Reach {
        bool pack = false;          // the lost pack
        std::optional<size_t> exit; // or this way out, whether it can be used or not
    };
    Reach reach(const RaidPlayer& player) const;

    bool ended() const { return m_result.has_value(); }
    const RaidResult& result() const { return *m_result; }

    std::vector<RaidEvent> events; // since the last time the caller emptied them

    // Everything above except the carried things, the rules and the map. Only while it runs.
    Json save() const;
    bool load(const Json& j); // into a raid made with the same rules and map; false, and unchanged, if it does not fit

private:
    int m_single = 1, m_double = 1;
    bool m_optics = false, m_intake = false, m_return = false, m_charged = false, m_pressed = false;
    bool m_archive = false, m_relay = false;
    bool sent(size_t exit) const { return m_sent == static_cast<int>(exit); }
    int usable(const vec3& feet) const; // index of the exit within reach, -1: none, -2: the lost pack
    void use(const vec3& feet, bool crouched);
    void refuse(const vec3& at, std::string why) { events.push_back({RaidFx::Refused, at, 0.0f, std::move(why)}); }
    void clock(double before);
    void stepExit(size_t i, const vec3& feet);
    bool near(const vec3& feet, const vec3& at, float distance) const;
    void finish(RaidEnd how, const vec3& feet, const std::string& exit = {});

    const RaidRules& m_rules;
    RaidTimes m_t; // of this difficulty
    Difficulty m_difficulty;
    const RaidTide& m_tide;
    const RaidMap& m_map;
    Carried& m_carried;
    int m_number;
    std::optional<LostPack> m_pack;
    std::vector<Exit> m_exits;
    int m_sent = -1; // the exit where a boat waits for you
    double m_seconds = 0.0;
    bool m_paused = false;
    bool m_packTried = false; // some of the lost pack did not fit: what else is in reach goes first
    std::optional<RaidResult> m_result;
};

inline constexpr const char* kHatchKey = "hatch_key";

} // namespace wl
