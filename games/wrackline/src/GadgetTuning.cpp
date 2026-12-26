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
            .field("Most Of Each", &G::most, range(0, 20, 1, "Placeholder. That you can carry"));
        return i;
    }();
    return info;
}

} // namespace wl
