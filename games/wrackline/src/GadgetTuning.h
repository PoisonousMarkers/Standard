#pragma once
// Numbers for what machines hear, for the three gadgets and for the line gun (assets/data/gadgets.json). Those marked
// "Placeholder" are not in the design: they are there to be changed.
#include <Standard.h>

namespace wl {

using namespace sd;

struct HearingTuning {
    // How far each sound carries, m
    float winch = 120.0f, supplyCase = 15.0f, bellBuoy = 200.0f;
    float decoyBell = 60.0f, breakage = 60.0f, blast = 100.0f; // placeholders
    // How long the long ones go on, s
    float winchTime = 40.0f, supplyCaseTime = 3.0f, bellBuoyTime = 45.0f;
    // Distract
    float errandLimit = 40.0f;   // placeholder: s until it stops trying to reach a broken thing
    // The decoy bell
    float bellTakesAfter = 1.0f; // placeholder: s without seeing you after which a hostile one goes to a bell; above 100: never
    // Escalate
    float fightGap = 10.0f;      // placeholder: s without a shot that end a fight
    float fightLong = 30.0f;     // placeholder: s of fight that bring a heavy machine
    int heavies = 1;             // placeholder: heavy machines one fight brings
    float heavyHears = 30.0f;    // placeholder: m within which a heavy one minds a shot before that, like any other sound
    int shotBrings = 0;          // placeholder: how many machines one shot brings, the nearest first; 0: all that hear it
};

struct GadgetTuning {
    float bellTime = 12.0f, fogWidth = 6.0f, fogTime = 15.0f, limpetDamage = 150.0f, limpetFuse = 2.0f;
    float fogGrow = 0.8f;        // placeholder: s until a cloud has its full size
    float seesThrough = 1.5f;    // placeholder: m of smoke a machine still sees through, and from how near it sees you in a cloud
    float limpetReach = 2.0f;    // placeholder: m from your chest
    float throwSpeed = 16.0f;    // placeholder: m/s
    float throwLift = 10.0f;     // placeholder: degrees above where you look
    float throwCarry = 0.5f;     // placeholder: share of your own speed along the ground a throw takes with it
    float throwBounce = 0.35f;   // placeholder: share of its speed it comes back with from what it hits
    float handTime = 0.35f;      // placeholder: s until the gun is up again
    int bells = 2, fogPots = 2, limpets = 2; // placeholders: at the start
    int most = 3;                // placeholder: of each
};

// What you have before the winch room is built; in a raid the town's numbers take the place of the first three.
struct LineGunTuning {
    float length = 25.0f, winchTime = 2.5f; // m; s until a plate comes off
    int lines = 1;               // that hang at the same time
    float tripTime = 3.0f;       // s a machine lies
    float tripRest = 8.0f;       // placeholder: s after that until the same one trips again
    float lostSight = 0.5f;      // placeholder: s without a clear line to the plate after which the hook lets go
    float hardHit = 15.0f;       // placeholder: damage of one hit, before your vest, that makes you let go
    float reelIn = 1.2f;         // placeholder: s until it is ready again
    float handTime = 0.35f;      // placeholder: s of those until the gun is up again
    float noise = 20.0f;         // placeholder: m the shot is heard from; the quietest gun: 40
    float hookSpeed = 60.0f;     // placeholder: m/s
    float drags = 0.8f;          // placeholder: m/s a heavy machine pulls you towards it
    float shortest = 4.0f;       // placeholder: m of way a fixed line has to give
    float reach = 1.8f;          // placeholder: m from which you take hold of its end
    float handOverHand = 1.6f;   // placeholder: m/s
    float slidesFrom = 8.0f;     // placeholder: degrees down from which you slide instead
    float slideSpeed = 8.0f;     // placeholder: m/s at most
    float slideNoise = 15.0f;    // placeholder: m a slide is heard from at that speed; hand over hand makes no noise
};

const ComponentInfo& hearingInfo();
const ComponentInfo& gadgetsInfo();
const ComponentInfo& lineGunInfo();

} // namespace wl
