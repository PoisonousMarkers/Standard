#pragma once
// High Staithe as a place to walk in: the car deck of a beached ferry, with the traders' stalls and the workshops along
// its sides. What stands where is in assets/town/staithe.json, written by tools/town/staithe.py. This is the part that
// needs no screen: the file, what is solid, the body that walks and what is in front of it. StaitheView.h shows it.
#include "Camera.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace wl {

class Town;

// What the town is like now, for things that are only there from some point on.
struct StaitheNow {
    std::function<int(const std::string& workshop)> level;
    int morale = 0;
    int act = 1; // of the story
};
StaitheNow staitheNow(const Town& town);

struct StaitheFile {
    // "": always; "gun_bench 2": from level 2 of that workshop; "morale 10": from that much morale; "act 3": from that act of the story.
    struct Since {
        std::string of;
        int least = 0;
        bool operator()(const StaitheNow& now) const;
    };
    struct Solid {
        vec3 lo{0.0f}, hi{0.0f};
        Since since;
    };
    struct Model { // drawn where it is, or a prop with a place of its own
        std::string file;
        Transform at;
        Since since;
        bool prop = false;
    };
    struct Lamp {
        vec3 at{0.0f};
        float power = 6.0f, radius = 8.0f;
        bool stove = false; // a fire's glow, not a lamp
        Since since;
    };
    struct Place { // where a page can be opened
        std::string key, name;
        std::string page;       // of HomeScreen; "Out": the way to the next raid
        std::string detail;     // the trader's or the workshop's id
        vec3 at{0.0f};          // where you stand
        vec3 eye{0.0f}, look{0.0f}; // the view beside the page
        float wide = 3.0f;      // m along the front that belong to it
    };
    struct Person {
        std::string who;  // models/town/folk_<who>.glb
        std::string does; // the clip
        std::string role; // whose stall or workshop it is
        vec3 at{0.0f};
        float yaw = 0.0f;
        std::vector<vec3> route; // there and back again
        Since since;
    };

    std::string name;
    std::vector<Solid> solids;
    std::vector<Model> models;
    std::vector<Lamp> lamps;
    std::vector<Place> places;
    std::vector<Person> folk;
    AABB hall;
    vec3 start{0.0f}, back{0.0f}; // in a new game and when you open an old one; home from a raid
    float startYaw = 0.0f, backYaw = 0.0f;

    // Where a page is. `detail` chooses among those with the same page; none that fits: the first of them.
    const Place* place(const std::string& page, const std::string& detail = {}) const;
    // What you could open from here, looking that way.
    const Place* reach(const vec3& feet, float yaw) const;
    // No wall or tall thing between two who stand there. You see over a counter.
    bool sees(const vec3& a, const vec3& b, const StaitheNow& now) const;
    // Where you would stand to talk to somebody: at their stall, or a step in front of them. Your feet, and which way you look.
    struct Spot {
        vec3 feet{0.0f};
        float yaw = 0.0f;
    };
    Spot before(size_t person, const StaitheNow& now) const;
};

// Throws nothing: none, with the reason, when the file is no use.
std::optional<StaitheFile> readStaithe(const std::string& text, std::string* error = nullptr);

// You, on foot in the town. No jumping, rolling or crouching: there is nothing to climb, and people are about.
class StaitheWalk {
public:
    StaitheWalk(World& world, PhysicsWorld& physics, const StaitheFile& file, const StaitheNow& now, const Tuning& tuning);
    ~StaitheWalk();
    StaitheWalk(const StaitheWalk&) = delete;
    StaitheWalk& operator=(const StaitheWalk&) = delete;

    void change(const StaitheNow& now); // a workshop has grown: what is new there is solid too
    void look(vec2 degrees);            // right and up
    MotorEvents step(vec2 move, bool fast, float dt); // fixed
    void put(const vec3& feet, float yaw);
    void face(const StaitheFile::Place& place); // in front of it, looking at it

    const PlayerMotor& motor() const { return *m_motor; }
    CameraPose camera(float alpha) const;
    float side(float alpha) const { return m_rig.side(alpha); }
    float dip(float alpha) const { return m_rig.dip(alpha); }
    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }

private:
    World& m_world;
    PhysicsWorld& m_physics;
    const StaitheFile& m_file;
    Tuning m_t; // a copy: walking here has numbers of its own
    std::vector<Entity> m_solids; // one for each of the file's, or none yet
    Entity m_body = kNullEntity;
    std::optional<PlayerMotor> m_motor;
    CameraRig m_rig;
    float m_yaw = 0.0f, m_pitch = 0.0f;
};

} // namespace wl
