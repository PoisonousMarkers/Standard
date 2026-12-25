#pragma once
// Every number of the Gantry, its beam and its missiles, for data/robots.json ("Gantry") and the
// slider panel. The defaults are the design sheet's (robots-style-c.md), which nobody has tried;
// those under "Placeholders" are not in it: somebody has to decide them.
#include <Standard.h>

namespace wl {
using namespace sd;

struct GantryTuning {
    float core = 1500.0f, leg = 900.0f;           // each leg's drive
    float speed = 2.0f, turn = 15.0f;             // m/s; degrees a second
    float ring = 5.0f, ringWarning = 1.5f;        // m across; s
    float beamTime = 3.0f, beamDamage = 50.0f, ringSpeed = 2.0f; // s; a second; m/s after you
    float circleFrom = 8.0f, circleTo = 12.0f;    // m from it: where the eighteen land
    float missileWarning = 1.5f, missileDamage = 20.0f, missileRadius = 1.5f; // s from when it aims until they land
    float farFrom = 15.0f;                        // m: further away it only fires missiles
    int farMissiles = 4;
    float kneel = 8.0f, limps = 0.5f;             // s with a leg broken, down and up again; share of its speed after that
    float goesAt = 4.0f, leavesAt = 20.0f;        // minutes of a fair tide's raid: its rounds
    // Placeholders
    float sees = 45.0f, cone = 150.0f, senses = 12.0f; // m; degrees; m all round, unless you crouch
    float rest = 4.5f, farRest = 4.0f;            // s after the beam; s from one salvo to the next
    float farWithin = 60.0f, farSpread = 3.0f;    // m; m round you, all but the first
    float gap = 4.0f;                             // m free between the last mark of one bank and the first of the other
    float stop = 3.0f;                            // s at each stop of its round
    float lowers = 4.2f;                          // m, when it kneels: 2.4 m stay free under it
    float missileArc = 7.0f;                      // m above the straight line, half way
    friend bool operator==(const GantryTuning&, const GantryTuning&) = default;
};

const ComponentInfo& gantryInfo();

} // namespace wl
