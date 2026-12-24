#pragma once
// A sound that machines can hear, and what made it. Walls and water make no difference to it: the
// design gives each sound one distance.
#include "Tuning.h"

namespace wl {

enum class Sound {
    Body,       // you: steps, landings, water... its distance comes from the way you move
    Gunfire,    // yours; its distance comes from the gun
    Winch, SupplyCase, BellBuoy, // for whoever builds them: Hearing::start()
    DecoyBell, Breakage, Blast,
    Tin,        // thrown: a clatter
    Count
};
const char* soundName(Sound s);

struct Noise {
    vec3 position{0.0f};
    float radius = 0.0f;
    bool gunfire = false;
    Sound kind = Sound::Body;
    int robot = -1; // it came from this one, which does not go to look at itself
};

} // namespace wl
