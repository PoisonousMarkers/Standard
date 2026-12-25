#include "MachineTuning.h"

namespace wl {

namespace {
FieldOptions range(float min, float max, float speed, const char* tip = "") { return {.min = min, .max = max, .speed = speed, .tooltip = tip}; }

template <typename T, typename Fill> ComponentInfo described(const char* name, Fill fill) {
    ComponentInfo i;
    i.name = name;
    ComponentBuilder<T> b(i);
    fill(b);
    return i;
}
} // namespace

const ComponentInfo& skuaInfo() {
    using S = SkuaTuning;
    static const ComponentInfo info = described<S>("Skua", [](ComponentBuilder<S>& b) {
        b.field("Core", &S::core, range(5, 5000, 5))
            .field("Duct", &S::duct, range(5, 2000, 5, "Each of the four. Its amber motor underneath takes more"))
            .field("Gun", &S::gun, range(5, 2000, 5))
            .field("Missile Pod", &S::missiles, range(5, 2000, 5, "Each of the two"))
            .field("Speed", &S::speed, range(1, 20, 0.1f, "m/s in a fight"))
            .field("Patrol Speed", &S::patrol, range(0.5f, 20, 0.1f, "m/s"))
            .field("Lowest", &S::low, range(3, 40, 0.1f, "m over the ground"))
            .field("Highest", &S::high, range(3, 40, 0.1f, "m over the ground"))
            .field("Keeps From You", &S::keeps, range(6, 60, 0.5f, "m"))
            .field("Sees You At", &S::sees, range(5, 200, 1, "m"))
            .field("Gun Turns", &S::gunTurns, range(5, 360, 1, "degrees/s"))
            .field("Gun Warning", &S::warning, range(0.6f, 4, 0.05f, "s its barrels spin before they fire"))
            .field("Burst Takes", &S::burstTime, range(0.1f, 5, 0.05f, "s"))
            .field("Burst Every", &S::burstEvery, range(0.5f, 20, 0.1f, "s from the end of one to the warning of the next"))
            .field("Shots", &S::shots, range(1, 60, 1))
            .field("Shot Damage", &S::damage, range(0, 100, 0.5f))
            .field("Spread", &S::spread, range(0, 10, 0.05f, "degrees"))
            .field("Missile Warning", &S::missileWarning, range(0.8f, 6, 0.05f, "s from when it aims until they land"))
            .field("Missiles Every", &S::missileEvery, range(1, 60, 0.5f, "s"))
            .field("Missile Damage", &S::missileDamage, range(0, 200, 0.5f, "Each. No more than two of a salvo hurt you"))
            .field("Missile Radius", &S::missileRadius, range(0.1f, 6, 0.05f, "m"))
            .field("Missile Spread", &S::missileSpread, range(0, 20, 0.1f, "m between one mark and the next"))
            .field("On Three Motors", &S::onThree, range(0.1f, 1, 0.01f, "Share of its speed"));
    });
    return info;
}

const ComponentInfo& rookeryInfo() {
    using T = RookeryTuning;
    static const ComponentInfo info = described<T>("Rookery", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Drone", &T::drone, range(5, 2000, 5, "Each of the six, on its arm or in the air"))
            .field("Sensor", &T::sensor, range(5, 2000, 5, "Without it it sees half as far"))
            .field("Speed", &T::speed, range(0.5f, 20, 0.1f, "m/s in a fight"))
            .field("Patrol Speed", &T::patrol, range(0.5f, 20, 0.1f, "m/s"))
            .field("Lowest", &T::low, range(3, 40, 0.1f, "m over the ground"))
            .field("Highest", &T::high, range(3, 40, 0.1f, "m over the ground"))
            .field("Keeps From You", &T::keeps, range(6, 60, 0.5f, "m"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Drone Warning", &T::warning, range(0.6f, 4, 0.05f, "s a drone flares up before it lets go"))
            .field("Drone Every", &T::every, range(0.5f, 30, 0.1f, "s"))
            .field("Drones At Once", &T::atOnce, range(1, 6, 1, "In the air"))
            .field("Drone Speed", &T::droneSpeed, range(3, 40, 0.1f, "m/s in its dive"))
            .field("Drone Turns", &T::droneTurns, range(5, 360, 1, "degrees/s. The less, the easier to step out of its way"))
            .field("Drone Damage", &T::droneDamage, range(0, 200, 0.5f))
            .field("Drone Radius", &T::droneRadius, range(0.1f, 6, 0.05f, "m"))
            .field("Drone Stays Out", &T::droneTime, range(2, 60, 0.5f, "s, then it goes back to its arm"))
            .field("Comes Down With", &T::comesDown, range(0, 5, 1, "Drones left"));
    });
    return info;
}

const ComponentInfo& lurcherInfo() {
    using T = LurcherTuning;
    static const ComponentInfo info = described<T>("Lurcher", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Head", &T::head, range(5, 2000, 5, "Without it it shoots wide"))
            .field("Gun", &T::gun, range(5, 2000, 5))
            .field("Leg", &T::leg, range(5, 2000, 5, "Each of the four"))
            .field("Plate", &T::plate, range(5, 2000, 5, "Each shoulder and haunch"))
            .field("Speed", &T::speed, range(1, 20, 0.1f, "m/s at a run"))
            .field("Patrol Speed", &T::patrol, range(0.2f, 20, 0.1f, "m/s"))
            .field("Turns", &T::turns, range(20, 720, 5, "degrees/s"))
            .field("Fires From", &T::keeps, range(3, 60, 0.5f, "m from you"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Gun Turns", &T::gunTurns, range(5, 720, 1, "degrees/s"))
            .field("Gun Warning", &T::warning, range(0.6f, 4, 0.05f, "s it stands planted before it fires"))
            .field("Burst Takes", &T::burstTime, range(0.1f, 5, 0.05f, "s"))
            .field("Shots", &T::shots, range(1, 60, 1))
            .field("Shot Damage", &T::damage, range(0, 100, 0.5f))
            .field("Spread", &T::spread, range(0, 10, 0.05f, "degrees"))
            .field("Runs For", &T::runs, range(0.2f, 20, 0.1f, "s between one burst and the next"))
            .field("On Three Legs", &T::onThree, range(0.1f, 1, 0.01f, "Share of its speed"))
            .field("On Two Legs", &T::onTwo, range(0.02f, 1, 0.01f, "Share of its speed"));
    });
    return info;
}

const ComponentInfo& mantletInfo() {
    using T = MantletTuning;
    static const ComponentInfo info = described<T>("Mantlet", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Gun", &T::gun, range(5, 2000, 5))
            .field("Visor", &T::visor, range(5, 2000, 5, "Without it it shoots wide"))
            .field("Track", &T::track, range(5, 2000, 5, "Each of the two"))
            .field("Track Plate", &T::skirt, range(5, 2000, 5))
            .field("Shield Plate", &T::plate, range(5, 2000, 5, "Each of the six"))
            .field("Wing Plate", &T::wing, range(5, 2000, 5, "Each of the four"))
            .field("Speed", &T::speed, range(0.2f, 10, 0.1f, "m/s"))
            .field("Turns", &T::turns, range(5, 360, 1, "degrees/s"))
            .field("Comes To", &T::keeps, range(3, 60, 0.5f, "m from you"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Gun Turns", &T::gunTurns, range(5, 360, 1, "degrees/s"))
            .field("Gun Warning", &T::warning, range(0.6f, 4, 0.05f, "s its gun lines up in the slot before it fires"))
            .field("Burst Takes", &T::burstTime, range(0.1f, 10, 0.05f, "s"))
            .field("Burst Every", &T::burstEvery, range(0.5f, 20, 0.1f, "s from the end of one to the warning of the next"))
            .field("Shots", &T::shots, range(1, 100, 1))
            .field("Shot Damage", &T::damage, range(0, 100, 0.5f))
            .field("Walks Its Fire From", &T::walksFrom, range(0, 20, 0.1f, "m short of you the burst begins"))
            .field("Spread", &T::spread, range(0, 10, 0.05f, "degrees"))
            .field("On One Track", &T::onOne, range(0.05f, 1, 0.01f, "Share of its speed"));
    });
    return info;
}

const ComponentInfo& bailiffInfo() {
    using T = BailiffTuning;
    static const ComponentInfo info = described<T>("Bailiff", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Head", &T::head, range(5, 2000, 5, "Without it it shoots wide"))
            .field("Arm", &T::arm, range(5, 2000, 5, "Each of the two, with what it carries"))
            .field("Cannon", &T::cannon, range(5, 2000, 5))
            .field("Pile Driver", &T::driver, range(5, 2000, 5))
            .field("Plate", &T::plate, range(5, 2000, 5, "Each one"))
            .field("Knee Plate", &T::knee, range(5, 2000, 5, "Broken it kneels"))
            .field("Speed", &T::speed, range(0.2f, 10, 0.1f, "m/s"))
            .field("Turns", &T::turns, range(5, 360, 1, "degrees/s"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Cannon Turns", &T::gunTurns, range(5, 360, 1, "degrees/s"))
            .field("Cannon Warning", &T::warning, range(0.6f, 4, 0.05f, "s"))
            .field("Cannon Every", &T::cannonEvery, range(0.5f, 20, 0.1f, "s"))
            .field("Cannon Damage", &T::cannonDamage, range(0, 200, 0.5f))
            .field("Cannon Radius", &T::cannonRadius, range(0.1f, 6, 0.05f, "m"))
            .field("Shell Speed", &T::shellSpeed, range(5, 200, 1, "m/s"))
            .field("Pile Warning", &T::pileWarning, range(0.6f, 4, 0.05f, "s"))
            .field("Pile Reach", &T::pileReach, range(1, 10, 0.1f, "m"))
            .field("Pile Damage", &T::pileDamage, range(0, 200, 0.5f))
            .field("Pile Every", &T::pileEvery, range(0.5f, 20, 0.1f, "s"))
            .field("Kneeling", &T::kneels, range(0, 1, 0.01f, "Share of its speed on a broken knee"));
    });
    return info;
}

const ComponentInfo& heronInfo() {
    using T = HeronTuning;
    static const ComponentInfo info = described<T>("Heron", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Head", &T::head, range(5, 2000, 5, "Without it it shoots wide"))
            .field("Rail", &T::rail, range(5, 2000, 5))
            .field("Wing", &T::wing, range(5, 2000, 5, "Without one it cannot fly"))
            .field("Leg", &T::leg, range(5, 2000, 5, "Without one its shots wobble"))
            .field("Speed", &T::speed, range(1, 30, 0.1f, "m/s in the air"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Lands From You", &T::keeps, range(8, 100, 0.5f, "m"))
            .field("Rail Turns", &T::gunTurns, range(5, 360, 1, "degrees/s"))
            .field("Rail Warning", &T::warning, range(0.6f, 4, 0.05f, "s its rail lights up, back to front"))
            .field("Line Stands Still", &T::freezes, range(0, 2, 0.01f, "s before the shot"))
            .field("Rail Every", &T::every, range(0.5f, 20, 0.1f, "s"))
            .field("Rail Damage", &T::damage, range(0, 200, 0.5f))
            .field("Shots From One Place", &T::stays, range(1, 20, 1))
            .field("Leaves After", &T::leaves, range(1, 2000, 1, "Damage taken in one place"))
            .field("Wobbles", &T::wobble, range(0, 20, 0.1f, "degrees, on one leg"));
    });
    return info;
}

const ComponentInfo& gannetInfo() {
    using T = GannetTuning;
    static const ComponentInfo info = described<T>("Gannet", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Jet", &T::jet, range(5, 2000, 5))
            .field("Wing Fan", &T::fan, range(5, 2000, 5, "Each of the two"))
            .field("Wing End", &T::wing, range(5, 2000, 5, "The outer half"))
            .field("Wing Root", &T::root, range(5, 2000, 5, "A plate"))
            .field("Bay Door", &T::door, range(5, 2000, 5))
            .field("Bomb", &T::bomb, range(5, 2000, 5, "Goes off in the bay"))
            .field("Store", &T::store, range(5, 2000, 5))
            .field("Speed", &T::speed, range(3, 40, 0.1f, "m/s"))
            .field("Patrol Speed", &T::patrol, range(1, 40, 0.1f, "m/s"))
            .field("Flies At", &T::high, range(5, 60, 0.5f, "m over the ground"))
            .field("Turns", &T::turns, range(5, 360, 1, "degrees/s"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Bomb Warning", &T::warning, range(0.6f, 4, 0.05f, "s its bay is open before the first one falls"))
            .field("Bomb Gap", &T::gap, range(0.02f, 2, 0.01f, "s"))
            .field("Bomb Damage", &T::bombDamage, range(0, 200, 0.5f))
            .field("Bomb Radius", &T::bombRadius, range(0.1f, 8, 0.05f, "m"))
            .field("Run Every", &T::every, range(1, 60, 0.5f, "s"))
            .field("On Two Engines", &T::onTwo, range(0.1f, 1, 0.01f, "Share of its speed"));
    });
    return info;
}

const ComponentInfo& urchinInfo() {
    using T = UrchinTuning;
    static const ComponentInfo info = described<T>("Urchin", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Blade", &T::blade, range(5, 2000, 5, "Each of the six"))
            .field("Guns", &T::guns, range(5, 2000, 5))
            .field("Head", &T::head, range(5, 2000, 5))
            .field("Barrel", &T::barrel, range(5, 2000, 5, "Each of the six"))
            .field("Leg", &T::leg, range(5, 2000, 5, "Each of the three"))
            .field("Speed", &T::speed, range(1, 30, 0.1f, "m/s at a roll"))
            .field("Patrol Speed", &T::patrol, range(0.5f, 20, 0.1f, "m/s"))
            .field("Sees You At", &T::sees, range(5, 200, 1, "m"))
            .field("Stops From You", &T::stops, range(2, 40, 0.5f, "m"))
            .field("Gun Warning", &T::warning, range(0.6f, 4, 0.05f, "s it takes to open"))
            .field("Fires For", &T::fires, range(0.2f, 20, 0.1f, "s"))
            .field("Rounds", &T::rate, range(1, 60, 0.5f, "a second from every barrel together"))
            .field("Shot Damage", &T::damage, range(0, 100, 0.5f))
            .field("Stays Open", &T::stays, range(0, 20, 0.1f, "s after it has fired"))
            .field("Rolls Into You", &T::ram, range(0, 200, 0.5f, "Damage"));
    });
    return info;
}

const ComponentInfo& congerInfo() {
    using T = CongerTuning;
    static const ComponentInfo info = described<T>("Conger", [](ComponentBuilder<T>& b) {
        b.field("Core", &T::core, range(5, 5000, 5))
            .field("Jaw", &T::jaw, range(5, 2000, 5, "Each of the two"))
            .field("Joint", &T::joint, range(5, 2000, 5, "The amber rings"))
            .field("Screw", &T::screw, range(5, 2000, 5, "Each of the ten"))
            .field("Gun", &T::gun, range(5, 2000, 5, "Each of the two"))
            .field("Tail", &T::tail, range(5, 2000, 5))
            .field("Speed", &T::speed, range(0.5f, 20, 0.1f, "m/s"))
            .field("Patrol Speed", &T::patrol, range(0.2f, 20, 0.1f, "m/s"))
            .field("Turns", &T::turns, range(5, 360, 1, "degrees/s"))
            .field("Feels You At", &T::sees, range(3, 100, 1, "m: your steps, not your looks"))
            .field("Bite Warning", &T::warning, range(0.6f, 4, 0.05f, "s its jaws stand open and spark"))
            .field("Bite Damage", &T::bite, range(0, 200, 0.5f))
            .field("Bite Reach", &T::reach, range(0.5f, 8, 0.1f, "m"))
            .field("Bite Every", &T::every, range(0.5f, 20, 0.1f, "s"))
            .field("Gun Warning", &T::gunWarning, range(0.6f, 4, 0.05f, "s"))
            .field("Shots", &T::shots, range(1, 60, 1))
            .field("Shot Damage", &T::damage, range(0, 100, 0.5f))
            .field("Burst Every", &T::burstEvery, range(0.5f, 20, 0.1f, "s"));
    });
    return info;
}

} // namespace wl
