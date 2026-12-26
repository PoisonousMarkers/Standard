#pragma once
// The thing the player opens or looks through, as it is drawn this frame, and where to stand before it. What the
// drawn figure and the steps up to it know of Loot, they know from here.
#include "PlayerMotor.h" // before it: Opening.h knows vec3 from there
#include "Opening.h"
#include <optional>

namespace wl {

class Loot;

struct SearchView {
    enum class Kind { Case, Wreck, Bag, Control } kind = Kind::Case; // Case: any container
    int id = -1;              // -1: nothing
    vec3 at{0.0f};            // its middle on the floor
    float yaw = 0.0f;
    vec3 half{0.5f};          // of its size; its front looks to its own -Z
    float mount = 0.0f;       // m its foot is over the floor
    const Opening* how = nullptr; // how it opens and is held; null for wrecks and bags
    float open = 0.0f;        // 0..1: how far its parts are drawn, as Opening counts it
    bool opening = false;     // else it is open
    float openTime = 1.0f;    // s it all takes
    float progress = 0.0f;    // 0..1 of that
    bool searching = false;   // things turn up in it
    float find = 0.0f;        // 0..1 of the next one
    int found = 0;            // goes up with each
    std::string item;         // what the next one is

    // Moving controls carry the hands with them. A zero span asks only the free hand.
    struct Handles {
        vec3 span{0.0f}; // from at to the right palm, in world space
        vec3 palm{0, -1, 0};
        bool opposed = false;
        float effort = 0.0f;
    };
    std::optional<Handles> handles;
    enum class Contact { Press, PushDown, Handle, Rail } contact = Contact::Press;

    int phase() const; // 0: getting hold of it, 1: it comes open, 2: it is open
    vec3 point(const vec3& local) const { return at + glm::angleAxis(yaw, math::kUp) * local; }
    vec3 local(const vec3& world) const { return glm::inverse(glm::angleAxis(yaw, math::kUp)) * (world - at); }
};
// `looking`: the one whose page is open, or -1.
SearchView searchView(const Loot& loot, int looking, float alpha);

// What the hands need before they are there: the parts of a container begin to move when this much of the time to
// open it has gone, and have all of the rest. For Loot, which turns them. `away`: metres from the nearest side of
// it to the feet; someone who walks off lets go, and what is open falls shut again.
float partsOpen(float drawn, float progress, float away, float dt);

struct Stand {
    vec3 at{0.0f};     // on the floor
    float facing = 0.0f;
    vec3 rim{0.0f};    // the edge of it before the figure
    float work = 0.6f, brace = 0.6f; // m over the floor: where the hands are at a wreck, and where one holds on
};
// Someone who is at `feet` would stand here. `world`: to find the hull of a wreck; without one it is as big as its box.
// `stood`: where it stood until now; it comes closer or goes back, but not to the side.
Stand standBefore(const SearchView& v, const vec3& feet, PhysicsWorld* world, const vec3* stood = nullptr);

} // namespace wl
