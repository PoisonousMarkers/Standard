#include "GadgetTuning.h"

namespace wl {

namespace {
FieldOptions range(float min, float max, float speed, const char* tip = "") { return {.min = min, .max = max, .speed = speed, .tooltip = tip}; }
} // namespace

const ComponentInfo& hearingInfo() {
    static const ComponentInfo info = [] {
        using H = HearingTuning;
        ComponentInfo i;
        i.name = "Hearing";
        ComponentBuilder<H> b(i);
        b.field("Winch", &H::winch, range(0, 400, 1, "m it is heard from"))
            .field("Winch Time", &H::winchTime, range(0, 120, 0.5f, "s"))
            .field("Supply Case", &H::supplyCase, range(0, 400, 1, "m it is heard from"))
            .field("Supply Case Time", &H::supplyCaseTime, range(0, 120, 0.5f, "s"))
            .field("Bell Buoy", &H::bellBuoy, range(0, 400, 1, "m it is heard from"))
            .field("Bell Buoy Time", &H::bellBuoyTime, range(0, 120, 0.5f, "s"))
            .field("Decoy Bell", &H::decoyBell, range(0, 400, 1, "Placeholder. m it is heard from"))
            .field("Broken Thing", &H::breakage, range(0, 400, 1, "Placeholder. m within which the nearest machine comes to it"))
            .field("Limpet Blast", &H::blast, range(0, 400, 1, "Placeholder. m it is heard from"))
            .field("Broken Thing Limit", &H::errandLimit, range(1, 120, 1, "Placeholder. s until a machine stops trying to reach it"))
            .field("Bell Takes After", &H::bellTakesAfter, range(0, 101, 0.1f, "Placeholder. s without seeing you after which a hostile machine goes to a bell; above 100: never"))
            .field("Tin", &H::tin, range(0, 400, 1, "Placeholder. m a thrown tin is heard from"))
            .field("Tin Forgets", &H::tinForgets, range(0, 600, 5, "Placeholder. s a machine that heard one minds no other"))
            .field("Fight Gap", &H::fightGap, range(1, 60, 0.5f, "Placeholder. s without a shot that end a fight"))
            .field("Long Fight", &H::fightLong, range(0, 300, 1, "Placeholder. s of fight that bring a Bulwark"))
            .field("Heavies A Fight", &H::heavies, range(0, 5, 1, "Placeholder. How many it brings"))
            .field("Heavy Hears", &H::heavyHears, range(0, 200, 1, "Placeholder. m within which a Bulwark looks where a shot came from before that"))
            .field("A Shot Brings", &H::shotBrings, range(0, 20, 1, "Placeholder. The nearest so many that hear it; 0: all"));
        return i;
    }();
    return info;
}

const ComponentInfo& gadgetsInfo() {
    static const ComponentInfo info = [] {
        using G = GadgetTuning;
        ComponentInfo i;
        i.name = "Gadgets";
        ComponentBuilder<G> b(i);
        b.field("Bell Time", &G::bellTime, range(0.5f, 60, 0.5f, "s"))
            .field("Fog Width", &G::fogWidth, range(1, 20, 0.1f, "m across"))
            .field("Fog Time", &G::fogTime, range(1, 60, 0.5f, "s"))
            .field("Limpet Damage", &G::limpetDamage, range(0, 1000, 5))
            .field("Limpet Fuse", &G::limpetFuse, range(0.1f, 10, 0.1f, "s"))
            .field("Fog Grows", &G::fogGrow, range(0.05f, 5, 0.05f, "Placeholder. s until it has its full size"))
            .field("Sees Through", &G::seesThrough, range(0, 10, 0.1f, "Placeholder. m of smoke a machine still sees through"))
            .field("Limpet Reach", &G::limpetReach, range(0.5f, 6, 0.1f, "Placeholder. m"))
            .field("Throw Speed", &G::throwSpeed, range(2, 40, 0.1f, "Placeholder. m/s"))
            .field("Throw Lift", &G::throwLift, range(0, 45, 0.5f, "Placeholder. Degrees above where you look"))
            .field("Throw Carries", &G::throwCarry, range(0, 1, 0.05f, "Placeholder. Share of your own speed a throw takes with it"))
            .field("Throw Bounces", &G::throwBounce, range(0, 0.9f, 0.01f, "Placeholder. Share of its speed it comes back with"))
            .field("Hands Busy", &G::handTime, range(0, 2, 0.01f, "Placeholder. s until the gun is up again"))
            .field("Bells", &G::bells, range(0, 20, 1, "Placeholder. At the start"))
            .field("Fog Pots", &G::fogPots, range(0, 20, 1, "Placeholder. At the start"))
            .field("Limpets", &G::limpets, range(0, 20, 1, "Placeholder. At the start"))
            .field("Most Of Each", &G::most, range(0, 20, 1, "Placeholder. That you can carry"))
            .field("Motor Burns", &G::motorBurns, range(0.05f, 5, 0.05f, "Placeholder. s a thrown rocket motor skids before it bursts"))
            .field("Motor Speed", &G::motorSpeed, range(0, 40, 0.5f, "Placeholder. m/s it comes to"))
            .field("Motor Swerves", &G::motorSwerves, range(0, 720, 5, "Placeholder. Degrees a second it turns off its way at most"))
            .field("Motor Damage", &G::motorDamage, range(0, 1000, 5, "Placeholder. In the middle of the burst"))
            .field("Motor On Plates", &G::motorPlates, range(0, 1, 0.05f, "Placeholder. Share of that a plate takes"))
            .field("Motor Reach", &G::motorReach, range(0.1f, 20, 0.1f, "Placeholder. m"))
            .field("Motor Hurts You", &G::motorHurts, range(0, 1000, 5, "Placeholder. In the middle of the burst"))
            .field("Pulse Delay", &G::pulseDelay, range(0, 10, 0.1f, "Placeholder. s from the first touch"))
            .field("Pulse Reach", &G::pulseReach, range(0, 50, 0.5f, "Placeholder. m"))
            .field("Pulse In Water", &G::pulseWetReach, range(0, 50, 0.5f, "Placeholder. m from water to water"))
            .field("Pulse Deepest", &G::pulseWetDepth, range(0, 50, 0.1f, "Placeholder. m of water that still carries it"))
            .field("Pulse Hurts You", &G::pulseHurts, range(0, 1000, 5, "Placeholder. When you both are in the water"))
            .field("Stun Stops", &G::stunStops, range(0, 60, 0.5f, "Placeholder. s a small machine stands still"))
            .field("Stun Slows", &G::stunSlows, range(0, 60, 0.5f, "Placeholder. s a bigger one is slow"))
            .field("Stun Pace", &G::stunPace, range(0.1f, 1, 0.05f, "Placeholder. Share of its usual pace"))
            .field("Stun Rest", &G::stunRest, range(0, 600, 1, "Placeholder. s from one stun of a machine to the next"))
            .field("Tin Lies", &G::tinLies, range(0, 600, 1, "Placeholder. s a thrown tin can be seen"));
        return i;
    }();
    return info;
}

} // namespace wl
