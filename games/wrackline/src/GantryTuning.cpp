#include "Tuning.h"

namespace wl {

namespace {
FieldOptions range(float min, float max, float speed, const char* tip = "") {
    return {.min = min, .max = max, .speed = speed, .tooltip = tip};
}
} // namespace

// No warning goes under 0.6 s: that rule holds for the files too.
const ComponentInfo& gantryInfo() {
    using G = GantryTuning;
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "Gantry";
        ComponentBuilder<G> b(i);
        b.field("Core", &G::core, range(5, 10000, 10))
            .field("Leg Drive", &G::leg, range(5, 5000, 10, "Each of the four"))
            .field("Speed", &G::speed, range(0.1f, 6, 0.05f, "m/s"))
            .field("Turns", &G::turn, range(1, 180, 1, "degrees/s, never while it burns"))
            .field("Ring Across", &G::ring, range(1, 15, 0.1f, "m"))
            .field("Ring Warning", &G::ringWarning, range(0.6f, 6, 0.05f, "s it stands before the beam"))
            .field("Beam Burns", &G::beamTime, range(0.2f, 15, 0.1f, "s"))
            .field("Beam Damage", &G::beamDamage, range(0, 300, 1, "A second, inside the ring"))
            .field("Ring Creeps", &G::ringSpeed, range(0, 8, 0.05f, "m/s after you, while it burns"))
            .field("Circle From", &G::circleFrom, range(3, 40, 0.1f, "m from its middle: the inner edge of what the missiles hit"))
            .field("Circle To", &G::circleTo, range(4, 60, 0.1f, "m: the outer edge"))
            .field("Missile Warning", &G::missileWarning, range(0.8f, 6, 0.05f, "s from when it aims until they land"))
            .field("Missile Damage", &G::missileDamage, range(0, 200, 0.5f, "Each missile"))
            .field("Missile Radius", &G::missileRadius, range(0.1f, 6, 0.05f, "m"))
            .field("Only Missiles From", &G::farFrom, range(3, 60, 0.5f, "m: further away than this it does not use the beam"))
            .field("Far Missiles", &G::farMissiles, range(1, 18, 1, "At a time"))
            .field("Kneels For", &G::kneel, range(3, 60, 0.1f, "s after a leg breaks"))
            .field("Limps", &G::limps, range(0.05f, 1, 0.01f, "Share of its speed with a leg gone"))
            .field("Goes At", &G::goesAt, range(0, 25, 0.25f, "Minutes of a 25 minute raid"))
            .field("Leaves At", &G::leavesAt, range(0, 25, 0.25f, "Minutes of a 25 minute raid: to deep water"))
            .field("Sees You At", &G::sees, range(5, 200, 1, "Placeholder: m"))
            .field("Sight Cone", &G::cone, range(20, 360, 1, "Placeholder: degrees. All round once it fights"))
            .field("Senses You At", &G::senses, range(0, 60, 0.5f, "Placeholder: m all round, unless you crouch"))
            .field("Rests", &G::rest, range(0.5f, 60, 0.1f, "Placeholder: s after the beam"))
            .field("Rests When Far", &G::farRest, range(0.5f, 60, 0.1f, "Placeholder: s from one far salvo to the next"))
            .field("Fires Within", &G::farWithin, range(10, 200, 1, "Placeholder: m"))
            .field("Far Spread", &G::farSpread, range(0, 20, 0.1f, "Placeholder: m round you, all but the first one"))
            .field("Gap", &G::gap, range(0, 12, 0.1f, "Placeholder: m free at each of the two gaps in the circle"))
            .field("Stops For", &G::stop, range(0, 60, 0.5f, "Placeholder: s at each stop of its round"))
            .field("Kneels Down", &G::lowers, range(0, 4.7f, 0.05f, "Placeholder: m. It stands 6.57 m clear of the ground"))
            .field("Missile Arc", &G::missileArc, range(0, 30, 0.1f, "Placeholder: m above the straight line, half way"));
        return i;
    }();
    return info;
}

} // namespace wl
