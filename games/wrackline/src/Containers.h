#pragma once
// The kinds of things that can be opened and searched, out of assets/data/containers.json: crates, lockers, drums,
// boxes on a wall. How big each is, what it is called, how it opens. What lies in one is not decided here (loot.json).
#include "Opening.h"

namespace wl {

// The kind that stands where a place names none. Only it has a light, which is heard too, and a line on the radio.
inline constexpr const char* kSealedCase = "sealed_case";

struct Container {
    std::string id, name;       // "crew_locker", "Crew locker"
    vec3 size{1.0f, 0.6f, 0.6f}; // m
    float mount = 0.0f;         // m from the floor to its foot, for what hangs on a wall
    bool round = false;         // a drum: solid as a cylinder is
    bool lamp = false;          // a small white light while it is shut
    int stacksMin = 1, stacksMax = 1; // for a place that isn't a supply place
    std::string sound;          // "wood": open_wood and end_wood, where there are such recordings
    Opening opening;

    vec3 half() const { return 0.5f * size; }
    vec3 middle() const { return {0.0f, mount + 0.5f * size.y, 0.0f}; }
    // Doors and drawers, which nobody opens from behind. A lid can be got at from every side.
    bool fromFront() const;
    // The point of its front that someone looks at, or the nearest to it: from an eye that looks along `way`, all in
    // the model's space. Never quite at the edge.
    vec3 aim(const vec3& eye, const vec3& way) const;
    // And the one that is nearest to a place.
    vec3 nearest(const vec3& p) const;
};

const Container* findContainer(const std::vector<Container>& all, const std::string& id); // null: there is no such kind
// Leaves `out` as it was and says why when the text has a mistake.
bool parseContainers(const std::string& text, std::vector<Container>& out, std::string* error = nullptr);
bool loadContainers(std::vector<Container>& out, std::string* error = nullptr); // from the assets

// How strongly the pale tag of an unopened container throws light back: nothing at arm's length or from far off,
// and the most when the eye looks straight at it. 0 .. kTagGlint.
inline constexpr float kTagGlint = 0.5f, kTagFrom = 1.5f, kTagTo = 16.0f; // the last two in metres
float tagGlint(const vec3& tag, const vec3& eye, const vec3& way);

// --- What is seen lying in one ----------------------------------------------------------------
struct Lying {
    vec3 at{0.0f};              // its middle
    quat turn{1, 0, 0, 0};
    float scale = 1.0f;
    vec3 half{0.1f};            // of the upright box round it as it lies there
    float floor = 0.0f;         // of the shelf it is on
};
// Finds room for one more thing of half size `thing` in a box, beside what lies there. It is turned over or stood
// against the back if that is how it fits, and made smaller if nothing else helps. The same `chance` gives the same place.
Lying layInside(const vec3& middle, const vec3& half, const vec3& thing, const std::vector<Lying>& there, u64 chance);
// The same with every shelf an opened container has: wherever it can stay largest, and rather in the main place.
Lying layIn(const Opening& o, const vec3& thing, const std::vector<Lying>& there, u64 chance);
// Something was taken out: what lay on it comes down.
void settle(std::vector<Lying>& things);

} // namespace wl
