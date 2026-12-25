#include "Tuning.h"

namespace wl {

namespace {
FieldOptions range(float min, float max, float speed, const char* tip = "") {
    return {.min = min, .max = max, .speed = speed, .tooltip = tip};
}
} // namespace

// What something is divided by starts above zero: the ranges hold for the files too.
const ComponentInfo& lockerInfo() {
    using L = LockerTuning;
    static const ComponentInfo info = [] {
        ComponentInfo i;
        i.name = "Locker";
        ComponentBuilder<L> b(i);
        b.field("Core", &L::core, range(5, 2000, 5))
            .field("Pod", &L::pod, range(5, 500, 5, "Each: a lost one takes its nine rockets"))
            .field("Wheel", &L::wheel, range(5, 500, 5))
            .field("Speed", &L::speed, range(0.1f, 10, 0.05f, "m/s"))
            .field("Keeps From", &L::keepFrom, range(2, 40, 0.5f, "m"))
            .field("Keeps Within", &L::keepWithin, range(4, 100, 0.5f, "m, and the farthest it fires"))
            .field("Hull Turns", &L::hullTurn, range(1, 360, 1, "degrees/s"))
            .field("Pods Sweep", &L::podSweep, range(5, 180, 1, "Degrees to each side without turning the wheels"))
            .field("Warning", &L::warning, range(0.05f, 5, 0.05f, "s from the marks to the first rocket"))
            .field("Nine Rockets Take", &L::sweepTime, range(0.05f, 5, 0.05f, "s from the first to the last"))
            .field("Second Pod After", &L::podGap, range(0.1f, 15, 0.05f, "s from one pod's first rocket to the other's"))
            .field("Strip Width", &L::strip, range(1, 40, 0.1f, "m from the first mark to the last"))
            .field("Rocket Damage", &L::damage, range(0, 100, 0.5f, "Each rocket"))
            .field("Rocket Radius", &L::radius, range(0.1f, 6, 0.05f, "m"))
            .field("Most Hits", &L::mostHits, range(1, 9, 1, "Of one pod's rockets that can hurt you"))
            .field("Reload", &L::reload, range(0.1f, 30, 0.1f, "s standing still"))
            .field("Too Close", &L::closest, range(1, 30, 0.1f, "m: it can't aim any closer, so it backs away"))
            .field("Ram Damage", &L::ramDamage, range(0, 100, 1, "With both pods gone"))
            .field("Patrol Speed", &L::patrol, range(0.1f, 10, 0.05f, "Placeholder: m/s"))
            .field("Sees You At", &L::sees, range(5, 150, 1, "Placeholder: m. The rest of its senses are the Drover's"))
            .field("Pods Turn", &L::podTurn, range(1, 360, 1, "Placeholder: degrees/s"))
            .field("Rocket Speed", &L::rocketSpeed, range(5, 200, 1, "Placeholder: m/s"))
            .field("Rocket Height", &L::rocketHeight, range(0.3f, 3, 0.01f, "Placeholder: m above the ground. Cover has to be higher to stop them"))
            .field("Moves For", &L::moves, range(0.1f, 20, 0.1f, "Placeholder: s it may take to a better distance before it fires again"))
            .field("Ram Speed", &L::ramSpeed, range(1, 12, 0.05f, "Placeholder: m/s with both pods gone"))
            .field("Ram Warning", &L::ramWarning, range(0.05f, 3, 0.05f, "Placeholder: s"))
            .field("Rest After A Ram", &L::ramRest, range(0.1f, 10, 0.1f, "Placeholder: s"))
            .field("Rams From", &L::ramFrom, range(1, 40, 0.5f, "Placeholder: m from you"));
        return i;
    }();
    return info;
}

} // namespace wl
