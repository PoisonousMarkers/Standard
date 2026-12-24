#pragma once
// Looking for you once you are gone: a short list of places where you could be, by what the machine itself saw.
// The first is where it lost you. The others lie out of its sight, on the side you went to, behind something, and
// away from where another one is looking already. A place is done when it has looked at it, from near or from far.
// When none is left it gives up. It knows no more than that: you may well sit at a place that is not on the list.
#include "Crew.h"
#include "SaveFields.h"
#include <optional>
#include <random>
#include <vector>

namespace wl {

class Search {
public:
    struct Spot {
        vec3 at{0.0f};
        bool done = false;
    };
    struct Ask {
        vec3 lost{0.0f};     // where it saw or heard you last
        vec3 way{0.0f};      // m/s, how you went there; nothing if it only heard you
        vec3 from{0.0f};     // its eye
        float since = 0.0f;  // s ago
        float reach = 20.0f; // m from `lost`, at most
        bool again = false;  // has looked at the ones before: others, and not where it began
        int most = 5;        // places, with the first
        int id = 0;
        std::span<const Mate> crew;
        std::function<std::optional<vec3>(const vec3&)> stands; // the nearest place it can go to, or none
        std::function<bool(const vec3&, const vec3&)> clear;    // nothing in the way
    };
    void begin(const Ask& ask, std::mt19937& rng);
    void clear() { m_spots.clear(); }
    void goBack() { if (begun()) m_spots[0].done = false, m_going = -1; } // something is there again
    bool begun() const { return !m_spots.empty(); }
    bool over() const { return std::all_of(m_spots.begin(), m_spots.end(), [](const Spot& s) { return s.done; }); }
    // The next one from here; null when it has seen all of them. It stays with the one it is on its way to.
    const Spot* next(const vec3& from);
    void done(); // with the one it was on its way to
    // What it sees now: `facing` level, `cone` in degrees all across.
    void sees(const vec3& eye, const vec3& facing, float cone, float range, const std::function<bool(const vec3&, const vec3&)>& clear);
    const std::vector<Spot>& spots() const { return m_spots; }

    Json save() const;
    bool load(const Json& j);

private:
    static constexpr size_t kMost = 12;
    std::vector<Spot> m_spots; // the likeliest first
    int m_going = -1;
};

} // namespace wl
