#pragma once
// Numbers for what machines hear and for the gadgets (assets/data/gadgets.json). Those marked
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
    // A thrown tin: a clatter, and a machine that has heard one minds no other for a while
    float tin = 20.0f;           // placeholder: m
    float tinForgets = 60.0f;    // placeholder: s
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

    // --- Found things, thrown as they are. All of them placeholders ---
    // A rocket motor: catches fire at the first touch, skids and bursts. Far from a limpet on a plate.
    float motorBurns = 0.7f;     // s it skids
    float motorSpeed = 13.0f;    // m/s it comes to
    float motorSwerves = 200.0f; // degrees a second it turns off its way at most
    float motorDamage = 70.0f;   // in the middle, to what the burst meets first of a machine
    float motorPlates = 0.25f;   // share of that a plate takes; a limpet's all of it
    float motorReach = 2.5f;     // m from the middle to where it does nothing
    float motorHurts = 35.0f;    // you, in the middle
    // A pulse emitter: one pulse. A small machine stands still, a bigger one is slow for a while.
    float pulseDelay = 0.5f;     // s from the first touch
    float pulseReach = 6.0f;     // m
    float pulseWetReach = 12.0f; // m from water to water
    float pulseWetDepth = 1.5f;  // m: deeper than this the water takes it away
    float pulseHurts = 20.0f;    // you, when you both are in the water; on dry ground nothing
    float stunStops = 3.0f;      // s a small one stands still
    float stunSlows = 4.0f;      // s a bigger one is slow
    float stunPace = 0.4f;       // of its usual pace
    float stunRest = 20.0f;      // s from one stun of a machine to the next
    // A tin
    float tinLies = 20.0f;       // s it can be seen afterwards
};

const ComponentInfo& hearingInfo();
const ComponentInfo& gadgetsInfo();

} // namespace wl
