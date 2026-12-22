#pragma once
// How long the way home takes on the test ground when you leave at a given moment, with the
// water rising while you walk. For the open question about the creeks (TideGround.h): the same
// walk can be compared on both grounds. A calculation, not part of the game.
#include "TideGround.h"

namespace wl {

struct WayHome {
    bool arrives = false;    // false: cut off
    float seconds = 0.0f, metres = 0.0f;
    float deepest = 0.0f;    // m of water waded or swum through on the way
    std::vector<vec3> path;  // from the start, on the ground
};

class TideWay {
public:
    // A jog all the way (MovementTuning::jogSpeed with what is carried), slower in water as the
    // player is. Cover blocks are not in the way.
    TideWay(const Creeks& creeks, const MovementTuning& move);
    // The quickest way to TideGround::home(). With `swim` false it goes only where you can stand.
    WayHome home(const vec3& from, double leave, const TideChart& tide, bool swim) const;
    // Following a way whatever the water does: how deep it gets before you are through.
    float deepestOn(const std::vector<vec3>& path, double leave, const TideChart& tide) const;
    // The last second to leave and still get home; the moment the water comes for good if it
    // is possible until then. nullopt when it is already too late at `from`.
    std::optional<double> lastCall(const vec3& start, double from, const TideChart& tide, bool swim) const;

private:
    float speedIn(float water) const; // m/s, 0 = not on foot
    vec3 at(int node) const;
    int node(const vec3& p) const;
    std::vector<float> m_height;
    MovementTuning m_move;
};

} // namespace wl
