#pragma once
// The numbers of the second set of machines (Machine.h), for data/robots.json and the slider panel.
// PLACEHOLDERS, all of them: the design has no numbers for these machines yet. No warning goes under 0.6 s.
#include <Standard.h>

namespace wl {
using namespace sd;

// Four motors: it flies on three and falls on two.
struct SkuaTuning {
    float core = 320.0f, duct = 100.0f, gun = 110.0f, missiles = 60.0f;
    float speed = 7.5f, patrol = 3.0f, low = 6.5f, high = 9.5f;  // m/s; m over the ground
    float keeps = 17.0f, sees = 50.0f;                           // m from you; m
    float gunTurns = 75.0f;                                      // degrees a second
    float warning = 0.8f, burstTime = 0.95f, burstEvery = 2.6f;  // s
    int shots = 16;
    float damage = 3.0f, spread = 1.1f;                          // degrees
    float missileWarning = 1.5f, missileEvery = 9.0f;            // s from when it aims until they land; s
    float missileDamage = 12.0f, missileRadius = 1.5f, missileSpread = 3.2f; // m
    float onThree = 0.55f;                                       // share of its speed with a motor gone
    friend bool operator==(const SkuaTuning&, const SkuaTuning&) = default;
};
const ComponentInfo& skuaInfo();

// Hangs from its own six drones, and throws them at you. Every one that is away or gone costs it lift.
struct RookeryTuning {
    float core = 420.0f, drone = 70.0f, sensor = 80.0f, speed = 4.2f, patrol = 2.2f, low = 7.0f;
    float high = 9.0f, keeps = 18.0f, sees = 46.0f, warning = 0.7f, every = 4.5f;
    int atOnce = 2;
    float droneSpeed = 12.5f, droneTurns = 85.0f, droneDamage = 22.0f, droneRadius = 1.7f;
    float droneTime = 9.0f;
    int comesDown = 2;
    friend bool operator==(const RookeryTuning&, const RookeryTuning&) = default;
};
const ComponentInfo& rookeryInfo();

// Runs at you on four legs, plants its feet and fires a burst. Three legs carry it, two only drag it.
struct LurcherTuning {
    float core = 300.0f, head = 90.0f, gun = 130.0f, leg = 85.0f, plate = 110.0f, speed = 7.0f;
    float patrol = 1.7f, turns = 220.0f, keeps = 10.5f, sees = 38.0f, gunTurns = 170.0f;
    float warning = 0.6f, burstTime = 0.55f;
    int shots = 8;
    float damage = 4.5f, spread = 1.4f, runs = 2.0f, onThree = 0.55f, onTwo = 0.13f;
    friend bool operator==(const LurcherTuning&, const LurcherTuning&) = default;
};
const ComponentInfo& lurcherInfo();

// A gun behind a wall of plates that walks its fire up to you. Other machines keep behind it.
struct MantletTuning {
    float core = 900.0f, gun = 300.0f, visor = 90.0f, track = 220.0f, skirt = 150.0f, plate = 170.0f;
    float wing = 130.0f, speed = 1.5f, turns = 34.0f, keeps = 11.0f, sees = 50.0f, gunTurns = 38.0f;
    float warning = 0.8f, burstTime = 1.9f, burstEvery = 2.4f;
    int shots = 20;
    float damage = 6.0f, walksFrom = 5.0f, spread = 0.8f, onOne = 0.35f;
    friend bool operator==(const MantletTuning&, const MantletTuning&) = default;
};
const ComponentInfo& mantletInfo();

// Walks upright: a cannon on one arm, a pile driver on the other. Each arm that comes off takes its attack along.
struct BailiffTuning {
    float core = 1300.0f, head = 140.0f, arm = 260.0f, cannon = 240.0f, driver = 240.0f;
    float plate = 150.0f, knee = 240.0f, speed = 2.4f, turns = 75.0f, sees = 46.0f, gunTurns = 60.0f;
    float warning = 1.0f, cannonEvery = 3.4f, cannonDamage = 28.0f, cannonRadius = 1.7f;
    float shellSpeed = 34.0f, pileWarning = 0.7f, pileReach = 3.6f, pileDamage = 48.0f;
    float pileEvery = 2.6f, kneels = 0.0f;
    friend bool operator==(const BailiffTuning&, const BailiffTuning&) = default;
};
const ComponentInfo& bailiffInfo();

// Stands somewhere high and fires a rail shot; hit there, it flies to the next place.
struct HeronTuning {
    float core = 380.0f, head = 90.0f, rail = 160.0f, wing = 120.0f, leg = 110.0f, speed = 11.0f;
    float sees = 75.0f, keeps = 30.0f, gunTurns = 50.0f, warning = 1.2f, freezes = 0.35f;
    float every = 3.6f, damage = 38.0f;
    int stays = 3;
    float leaves = 90.0f, wobble = 1.7f;
    friend bool operator==(const HeronTuning&, const HeronTuning&) = default;
};
const ComponentInfo& heronInfo();

// A bomber on three engines. It lines up, opens its bay and drops six bombs in a row.
struct GannetTuning {
    float core = 620.0f, jet = 160.0f, fan = 130.0f, wing = 130.0f, root = 200.0f, door = 70.0f;
    float bomb = 45.0f, store = 60.0f, speed = 13.0f, patrol = 8.0f, high = 12.0f, turns = 48.0f;
    float sees = 70.0f, warning = 0.7f, gap = 0.17f, bombDamage = 36.0f, bombRadius = 2.3f;
    float every = 7.0f, onTwo = 0.7f;
    friend bool operator==(const GannetTuning&, const GannetTuning&) = default;
};
const ComponentInfo& gannetInfo();

// Rolls up shut, stops, opens and fires all round. Shut nothing hurts it.
struct UrchinTuning {
    float core = 300.0f, blade = 90.0f, guns = 160.0f, head = 70.0f, barrel = 45.0f, leg = 80.0f;
    float speed = 9.0f, patrol = 2.5f, sees = 36.0f, stops = 8.0f, warning = 0.9f, fires = 2.2f;
    float rate = 9.0f, damage = 9.0f, stays = 1.6f, ram = 22.0f;
    friend bool operator==(const UrchinTuning&, const UrchinTuning&) = default;
};
const ComponentInfo& urchinInfo();

// Swims under mud, sand or snow and comes up to bite. A broken joint cuts off all behind it.
struct CongerTuning {
    float core = 520.0f, jaw = 120.0f, joint = 120.0f, screw = 70.0f, gun = 110.0f, tail = 100.0f;
    float speed = 6.0f, patrol = 2.2f, turns = 110.0f, sees = 30.0f, warning = 0.6f, bite = 34.0f;
    float reach = 2.4f, every = 3.2f, gunWarning = 0.8f;
    int shots = 8;
    float damage = 4.0f, burstEvery = 3.4f;
    friend bool operator==(const CongerTuning&, const CongerTuning&) = default;
};
const ComponentInfo& congerInfo();

} // namespace wl
