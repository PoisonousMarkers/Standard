#pragma once
// Every number of the Locker and its rockets, for data/robots.json ("Locker") and the slider panel.
// The defaults are the design sheet's (robots-style-c.md); those under "Placeholders" are not in
// it: somebody has to decide them.
#include <Standard.h>

namespace wl {
using namespace sd;

struct LockerTuning {
    float core = 180.0f, pod = 70.0f, wheel = 40.0f;
    float speed = 2.5f, near = 20.0f, far = 45.0f; // m/s; keeps this far from you, m
    float hullTurn = 45.0f, podSweep = 60.0f;      // degrees a second; degrees to each side without the wheels
    float warning = 1.0f, sweepTime = 1.0f, podGap = 2.5f; // s; gap: from one pod's first rocket to the other's
    float strip = 12.0f, damage = 14.0f, radius = 1.2f;    // m wide: nine marks, first to last
    int mostHits = 2;                              // of one pod's rockets that can hurt you
    float reload = 6.0f, closest = 8.0f;           // s; m it can't aim closer than
    float ramDamage = 20.0f;
    // Placeholders
    float patrol = 1.5f;                           // m/s
    float sees = 50.0f;                            // m; the rest of its senses are the Drover's
    float podTurn = 80.0f;                         // degrees a second
    float rocketSpeed = 45.0f, rocketHeight = 1.15f; // m/s; m above the ground: cover of 1.2 m stops them
    float moves = 2.5f;                            // s it may take to a better distance before it fires again
    float ramSpeed = 6.0f, ramWarning = 0.6f, ramRest = 1.2f, ramFrom = 11.0f; // the Drover's
    friend bool operator==(const LockerTuning&, const LockerTuning&) = default;
};

const ComponentInfo& lockerInfo();

} // namespace wl
