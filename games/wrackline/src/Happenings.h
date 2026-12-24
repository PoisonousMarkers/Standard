#pragma once
// What happens in a raid while you are out: a squall or a fog bank comes over, a convoy sets out from one site to
// another, a load falls from the ropeway, Larks sweep the flats, a test car stops at a skip. Which of them, when and where
// is dealt before the raid (RaidDeal.h); here they take place. Each is announced on the radio before it begins, stands on
// the screen and on the map while it lasts, and can be used or kept out of the way of.
//
// It reaches the rest of the raid by few calls: Sim::arrive() and Robot::march() for the machines, RobotContext::clear and
// Hearing::muffle() for what they see and hear, Loot::add() for the load, Raid::sendCar() for the car.
#include "Field.h"
#include "Loot.h"
#include "Raid.h"

namespace wl {

class Sim;

enum class HapKind { Squall, FogBank, Convoy, Load, Flight, TestCar };
inline constexpr int kHapKinds = 6;
const char* hapName(HapKind k); // "Squall"

// As it was dealt. Seconds of the raid's clock.
struct Happening {
    HapKind kind = HapKind::Squall;
    double told = 0.0, from = 0.0, to = 0.0; // announced, begins, ends
    std::string site, goal;       // near which, or from which to which; the skip's name for a test car
    std::vector<vec3> way;        // Convoy, Flight: along here. Load: where it falls, and the rope over that
    float yaw = 0.0f;
    std::vector<Post> file;       // Convoy, Flight: who comes
    Json save() const;
    static bool load(const Json& j, Happening& out);
};

class Happenings {
public:
    void start(std::vector<Happening> all);
    // One step of the raid, after the raid's clock and before the machines think again.
    void step(Sim& sim, Raid& raid, Loot& loot, float dt);

    const std::vector<Happening>& all() const { return m_all; }
    enum class Stage { Waiting, Told, On, Over };
    Stage stage(size_t i) const { return m_now[i].stage; }

    // How strong, 0 to 1, at a moment of the raid. Of the clock alone, so it is the same after loading.
    float squall(double seconds) const { return strength(HapKind::Squall, seconds); }
    float fog(double seconds) const { return strength(HapKind::FogBank, seconds); }
    float soaked(double seconds) const; // by the rain of a squall: at once, and it stays wet for minutes

    struct News { // of one that has been told and is not over
        HapKind kind;
        std::string head, line;   // "Convoy", "Break the second machine for its load": what you can do
        std::string where, when;  // for the map: "Marigold to Ponds"; "arrives in 1:20", or nothing
        bool danger = false;      // out of its way, rather than there
        bool on = false;          // it has begun
        std::vector<vec3> way;    // for the map
        std::optional<vec3> at;   // where it is, or will be
    };
    std::vector<News> news(const Sim& sim, double seconds) const;

    // The load on its way down: where it is, and how far. For whoever draws it.
    struct Falling { vec3 at{0.0f}, rope{0.0f}; float yaw = 0.0f; float share = 0.0f; float soon = 0.0f; }; // soon: 0 to 1 in its last seconds up there
    std::optional<Falling> falling() const;

    // Who of a convoy has its load behind him; -1: nobody (any more). It stays where it is when he breaks.
    int hauler() const;
    // The sled that load is on, for whoever draws it: its middle, which way it points, and what pulls it. `parked`: the case
    // stands there, and nobody pulls it any more. Nothing bumps into it.
    struct Sled { vec3 at{0.0f}, hitch{0.0f}; float yaw = 0.0f; bool parked = false; };
    std::optional<Sled> sled() const;

    // Those who came during the raid, as they have to be built again before a saved raid goes on.
    std::vector<Post> arrived() const;
    Json save() const;
    bool load(const Json& j); // after start() with the same deal

    std::vector<RaidEvent> events; // since the last time the caller emptied them

    static constexpr float kFall = 1.6f;      // s from the rope to the ground
    static constexpr const char* kLoadSite = "load"; // the site of its case

private:
    struct Now {
        Stage stage = Stage::Waiting;
        std::vector<Post> file;  // as they were given last: home and round
        std::vector<int> ids;    // of those that came
        float gone = 0.0f;       // Convoy, Flight: m along the way
        float fallen = -1.0f;    // Load: s since it let go
        bool dropped = false;    // Convoy: its load
        bool taken = false;      // somebody has opened the case
        float soon = 0.0f;       // Load: as in Falling
        Sled sled;               // Convoy: it follows
        bool settled = false;
    };
    float strength(HapKind k, double seconds) const;
    void begin(size_t i, Sim& sim, Raid& raid);
    void go(size_t i, Sim& sim, float dt);
    void settle(size_t i, Sim& sim);
    void solid(size_t i, Sim& sim) const;
    void unload(size_t i, Sim& sim, Loot& loot);
    void tow(size_t i, Sim& sim);
    void say(std::string text, const vec3& at = vec3(0.0f), float noise = 0.0f) { events.push_back({RaidFx::News, at, noise, std::move(text)}); }

    std::vector<Happening> m_all;
    std::vector<Now> m_now;
};

// A point that many metres along a way, and which way it leads there.
vec3 alongWay(const std::vector<vec3>& way, float metres, vec3* ahead = nullptr);
float wayLength(const std::vector<vec3>& way);

Json toSave(const Post& p);
bool fromSave(const Json& j, Post& out);

} // namespace wl
