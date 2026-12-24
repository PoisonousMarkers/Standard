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

const ComponentInfo& lineGunInfo() {
    static const ComponentInfo info = [] {
        using L = LineGunTuning;
        ComponentInfo i;
        i.name = "Line Gun";
        ComponentBuilder<L> b(i);
        b.field("Line Length", &L::length, range(5, 80, 0.5f, "m. In a raid the winch room's, once it has one"))
            .field("Winch Time", &L::winchTime, range(0.2f, 10, 0.1f, "s until a plate comes off. In a raid the winch room's, once it has one"))
            .field("Lines", &L::lines, range(1, 6, 1, "That hang at the same time. In a raid the winch room's, once it has one"))
            .field("Trip Time", &L::tripTime, range(0.5f, 20, 0.1f, "s a machine lies"))
            .field("Trip Rest", &L::tripRest, range(0, 60, 0.5f, "Placeholder. s after that until the same one trips again"))
            .field("Lost Sight", &L::lostSight, range(0, 5, 0.05f, "Placeholder. s without a clear line to the plate until the hook lets go"))
            .field("Hard Hit", &L::hardHit, range(1, 200, 1, "Placeholder. Damage of one hit, before your vest, that makes you let go"))
            .field("Reel In", &L::reelIn, range(0, 10, 0.05f, "Placeholder. s until it is ready again"))
            .field("Line Hands Busy", &L::handTime, range(0, 2, 0.01f, "Placeholder. s of those until the gun is up again"))
            .field("Line Noise", &L::noise, range(0, 200, 1, "Placeholder. m the shot is heard from"))
            .field("Hook Speed", &L::hookSpeed, range(5, 300, 1, "Placeholder. m/s"))
            .field("Drags You", &L::drags, range(0, 4, 0.05f, "Placeholder. m/s a heavy machine pulls you towards it"))
            .field("Shortest Line", &L::shortest, range(1, 20, 0.5f, "Placeholder. m of way a fixed line has to give"))
            .field("Line Reach", &L::reach, range(0.5f, 4, 0.1f, "Placeholder. m from which you take hold of its end"))
            .field("Hand Over Hand", &L::handOverHand, range(0.2f, 10, 0.1f, "Placeholder. m/s"))
            .field("Slides From", &L::slidesFrom, range(0, 45, 0.5f, "Placeholder. Degrees down from which you slide"))
            .field("Slide Down Speed", &L::slideSpeed, range(0.5f, 20, 0.1f, "Placeholder. m/s at most"))
            .field("Slide Noise", &L::slideNoise, range(0, 100, 1, "Placeholder. m a slide is heard from at full speed"));
        return i;
    }();
    return info;
}

} // namespace wl
