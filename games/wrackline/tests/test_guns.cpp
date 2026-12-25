#include <doctest/doctest.h>
#include "Guns.h"

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
const Stance kStill;

struct Kill {
    int shots = 0;
    float seconds = 0.0f;
};
// Holds the trigger on one part of a body at close range until it dies, every pellet hitting.
// When the part is a plate and breaks, fire goes on to the bare body.
Kill kill(const Tuning& t, int weapon, Body body, int part, bool weak = false) {
    GunRack rack(t);
    PlayerInput in;
    if (weapon != rack.current()) {
        in.selectWeapon = weapon;
        rack.step(in, kStill, kDt);
        in.selectWeapon = -1;
        for (int i = 0; i < 60; ++i) rack.step(in, kStill, kDt);
    }
    (void)weak;
    Kill k;
    int steps = 0, first = -1;
    in.fireHeld = true;
    while (!body.dead() && steps < 3000) {
        in.firePressed = !t.weapons[static_cast<size_t>(weapon)].automatic;
        const GunEvents ev = rack.step(in, kStill, kDt);
        if (ev.fired) {
            if (first < 0) first = steps;
            ++k.shots;
            const WeaponTuning& w = t.weapons[static_cast<size_t>(weapon)];
            for (int p = 0; p < w.pellets; ++p) body.hit(part, damageAt(w, 5.0f), w.plateDamage, t.shooting);
        }
        ++steps;
    }
    k.seconds = static_cast<float>(steps - 1 - first) * kDt;
    return k;
}

Body drover(const RobotTuning& r) {
    Body b;
    b.core = b.maxCore = r.droverCore;
    b.add("nose plate", PartKind::Plate, r.nosePlate);
    b.add("radiator", PartKind::Weak);
    b.add("gun", PartKind::Part, r.droverGun);
    return b;
}
Body bulwark(const RobotTuning& r) {
    Body b;
    b.core = b.maxCore = r.bulwarkCore;
    b.add("front tiles", PartKind::Plate, r.bulwarkFront);
    b.add("radiator", PartKind::Weak);
    return b;
}
Body weak(float core) {
    Body b;
    b.core = b.maxCore = core;
    b.add("weak", PartKind::Weak);
    return b;
}
Body simple(float core) {
    Body b;
    b.core = b.maxCore = core;
    b.add("body", PartKind::Core);
    return b;
}
} // namespace

TEST_CASE("kill times match the design table") {
    const Tuning t;
    struct Row { std::string name; Body body; int part; Kill halyard, scupper, bodkin; };
    const Row rows[] = {
        {"drover from the front", drover(t.robots), 0, {23, 2.6f}, {4, 2.7f}, {21, 5.3f}},
        {"drover on the radiator", drover(t.robots), 1, {6, 0.6f}, {2, 0.9f}, {5, 0.8f}},
        {"lark", simple(t.robots.larkCore), 0, {3, 0.2f}, {1, 0.0f}, {3, 0.4f}},
        {"picker", simple(t.robots.pickerCore), 0, {4, 0.4f}, {1, 0.0f}, {3, 0.4f}},
        {"bulwark from the front", bulwark(t.robots), 0, {58, 11.88f}, {11, 10.53f}, {55, 16.13f}},
        {"bulwark on a radiator", bulwark(t.robots), 1, {16, 1.8f}, {4, 2.7f}, {14, 3.9f}},
        {"picker on the battery", weak(t.robots.pickerCore), 0, {2, 0.1f}, {1, 0.0f}, {2, 0.2f}},
        {"lark on the camera", weak(t.robots.larkCore), 0, {1, 0.0f}, {1, 0.0f}, {1, 0.0f}},
        {"locker, on the body", simple(t.locker.core), 0, {10, 1.1f}, {3, 1.8f}, {9, 1.6f}},
        {"locker, on the core", weak(t.locker.core), 0, {4, 0.4f}, {1, 0.0f}, {4, 0.6f}},
        {"player", simple(100.0f), 0, {6, 0.6f}, {2, 0.9f}, {5, 0.8f}},
    };
    for (const Row& row : rows) {
        CAPTURE(row.name);
        const Kill want[] = {row.halyard, row.scupper, row.bodkin};
        for (int w = 0; w < kYardGuns; ++w) { // the design has no such table for the others
            CAPTURE(weaponName(w));
            const Kill got = kill(t, w, row.body, row.part);
            INFO("took ", got.shots, " shots, ", got.seconds, " s");
            CHECK(got.shots == want[w].shots);
            CHECK(std::abs(got.seconds - want[w].seconds) < 0.08f);
        }
    }
}

TEST_CASE("plates, weak points and parts") {
    const Tuning t;
    Body b = drover(t.robots);
    HitResult r = b.hit(0, 1000.0f, 1.0f, t.shooting);
    CHECK(r.plateBroke);
    CHECK(b.core == 240.0f); // the hit that breaks a plate goes no further
    r = b.hit(0, 10.0f, 1.0f, t.shooting);
    CHECK(r.kind == PartKind::Core);
    CHECK(b.core == doctest::Approx(230.0f));
    b.hit(1, 10.0f, 1.0f, t.shooting);
    CHECK(b.core == doctest::Approx(205.0f));
    r = b.hit(2, 110.0f, 1.0f, t.shooting);
    CHECK(r.partBroke);
    CHECK(b.core == doctest::Approx(150.0f));
}

TEST_CASE("damage falls off with distance") {
    const Tuning t;
    CHECK(damageAt(t.weapons[kHalyard], 40.0f) == doctest::Approx(18.0f));
    CHECK(damageAt(t.weapons[kHalyard], 60.0f) == doctest::Approx(18.0f * 0.85f));
    CHECK(damageAt(t.weapons[kHalyard], 200.0f) == doctest::Approx(12.6f));
    CHECK(damageAt(t.weapons[kScupper], 22.0f) == doctest::Approx(2.7f));
}

TEST_CASE("automatic fire keeps an exact rhythm") {
    const Tuning t;
    GunRack rack(t);
    PlayerInput in;
    in.fireHeld = in.firePressed = true;
    std::vector<int> at;
    for (int i = 0; i < 100; ++i) {
        if (rack.step(in, kStill, kDt).fired) at.push_back(i);
        in.firePressed = false;
    }
    REQUIRE(at.size() == 15);
    CHECK(at[0] == 0); // on the step of the press
    for (size_t i = 1; i < at.size(); ++i) CHECK(at[i] - at[i - 1] == 7);
}

TEST_CASE("one press is one shot, and an early press is kept") {
    const Tuning t;
    GunRack rack(t);
    PlayerInput in;
    in.selectWeapon = kBodkin;
    rack.step(in, kStill, kDt);
    in.selectWeapon = -1;
    for (int i = 0; i < 30; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.current() == kBodkin);
    int fired = 0;
    in.fireHeld = in.firePressed = true;
    fired += rack.step(in, kStill, kDt).fired;
    in.firePressed = false;
    for (int i = 0; i < 40; ++i) fired += rack.step(in, kStill, kDt).fired;
    CHECK(fired == 1);
    in.firePressed = true;
    fired += rack.step(in, kStill, kDt).fired;
    in.firePressed = false;
    for (int i = 0; i < 7; ++i) rack.step(in, kStill, kDt);
    in.firePressed = true; // four steps before the gun is ready
    for (int i = 0; i < 12; ++i) {
        fired += rack.step(in, kStill, kDt).fired;
        in.firePressed = false;
    }
    CHECK(fired == 3);
}

TEST_CASE("reloads: times, and picking up where the magazine came out") {
    Tuning t;
    WeaponTuning& singles = t.weapons[kScupper]; // it now changes its whole drum; one at a time is still there to be tuned back to
    singles.magazine = 5, singles.reload = singles.reloadEmpty = 0.55f, singles.shellByShell = true;
    GunRack rack(t);
    PlayerInput in;
    in.fireHeld = true;
    for (int i = 0; i < 10; ++i) rack.step(in, kStill, kDt);
    in.fireHeld = false;
    for (int i = 0; i < 10; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.ammo() == 26);
    auto reload = [&] {
        in.reloadPressed = true;
        int steps = 0;
        for (bool done = false; !done && steps < 400; ++steps) {
            done = rack.step(in, kStill, kDt).reloadDone;
            in.reloadPressed = false;
        }
        return static_cast<float>(steps) * kDt;
    };
    CHECK(reload() == doctest::Approx(2.2f).epsilon(0.02));
    CHECK(rack.ammo() == 28);

    // Interrupted with the magazine out: the gun is empty and the rest is shorter.
    in.fireHeld = true;
    rack.step(in, kStill, kDt);
    in.fireHeld = false;
    for (int i = 0; i < 10; ++i) rack.step(in, kStill, kDt);
    in.reloadPressed = true;
    for (int i = 0; i < 70; ++i) {
        rack.step(in, kStill, kDt);
        in.reloadPressed = false;
    }
    CHECK(rack.ammo() == 0);
    in.selectWeapon = kBodkin;
    rack.step(in, kStill, kDt);
    in.selectWeapon = -1;
    for (int i = 0; i < 40; ++i) rack.step(in, kStill, kDt);
    in.selectWeapon = kHalyard;
    rack.step(in, kStill, kDt);
    in.selectWeapon = -1;
    int steps = 0;
    while (rack.ammo() == 0 && steps < 400) {
        rack.step(in, kStill, kDt);
        ++steps;
    }
    CHECK(static_cast<float>(steps) * kDt < 0.45f + 2.2f * 0.65f);

    // A gun that loads a shell at a time can fire in between.
    in.selectWeapon = kScupper;
    rack.step(in, kStill, kDt);
    in.selectWeapon = -1;
    for (int i = 0; i < 40; ++i) rack.step(in, kStill, kDt);
    for (int shot = 0; shot < 3; ++shot) {
        in.firePressed = true;
        rack.step(in, kStill, kDt);
        in.firePressed = false;
        for (int i = 0; i < 54; ++i) rack.step(in, kStill, kDt);
    }
    CHECK(rack.ammo() == 2);
    in.reloadPressed = true;
    rack.step(in, kStill, kDt);
    in.reloadPressed = false;
    for (int i = 0; i < 35; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.ammo() == 3);
    in.firePressed = true;
    CHECK(rack.step(in, kStill, kDt).fired);
}

TEST_CASE("spread: hip, aim, moving, air, crouched") {
    const Tuning t;
    GunRack rack(t);
    Stance s;
    CHECK(rack.spread(s) == doctest::Approx(2.4f));
    s.speed = 4.4f;
    CHECK(rack.spread(s) == doctest::Approx(3.2f));
    s.airborne = true;
    CHECK(rack.spread(s) == doctest::Approx(6.2f));
    s = {};
    s.crouched = true;
    CHECK(rack.spread(s) == doctest::Approx(1.8f));
    PlayerInput in;
    in.aim = true;
    for (int i = 0; i < 14; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.spread(kStill) == doctest::Approx(0.15f));
    in.fireHeld = true;
    for (int i = 0; i < 7 * 12; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.spread(kStill) == doctest::Approx(1.6f));
    in.fireHeld = false;
    for (int i = 0; i < 30; ++i) rack.step(in, kStill, kDt);
    CHECK(rack.spread(kStill) == doctest::Approx(0.15f));
}

TEST_CASE("the gun is ready 0.2 s after a sprint") {
    const Tuning t;
    GunRack rack(t);
    PlayerInput in;
    in.fireHeld = true;
    Stance s;
    s.sinceSprint = 0.0f;
    int steps = 0;
    while (!rack.step(in, s, kDt).fired && steps < 100) {
        s.sinceSprint += kDt;
        ++steps;
    }
    CHECK(steps == 12);
}

TEST_CASE("recoil climbs, then 60 percent returns") {
    const Tuning t;
    Recoil r;
    float pitch = 0.0f, top = 0.0f;
    for (int i = 0; i < 4 * 7; ++i) {
        if (i % 7 == 0) r.shot(t.weapons[kHalyard], i / 7, 0.5f);
        pitch += r.update(t.shooting, 0.0f, true, kDt).y;
        top = std::max(top, pitch);
    }
    CHECK(top == doctest::Approx(4 * 0.55f).epsilon(0.05));
    for (int i = 0; i < 40; ++i) pitch += r.update(t.shooting, 0.0f, false, kDt).y;
    CHECK(pitch == doctest::Approx(4 * 0.55f * 0.4f).epsilon(0.1));

    // Held down by hand: nothing left to come back.
    Recoil h;
    pitch = 0.0f;
    h.shot(t.weapons[kScupper], 0, 0.5f);
    for (int i = 0; i < 16; ++i) pitch += h.update(t.shooting, -0.2f, false, kDt).y - 0.2f;
    for (int i = 0; i < 60; ++i) pitch += h.update(t.shooting, 0.0f, false, kDt).y;
    CHECK(pitch > -0.6f);
}

TEST_CASE("the same values survive a trip through the files") {
    Tuning a;
    a.move.jogSpeed = 5.25f;
    a.weapons[kBodkin].magazine = 9;
    a.robots.burstShots = 7;
    a.controls.invertY = true;
    Tuning b;
    for (const char* f : {"movement", "weapons", "robots", "gadgets"}) CHECK(parseTuning(b, f, writeTuning(a, f)));
    CHECK(b.move.jogSpeed == 5.25f);
    CHECK(b.weapons[kBodkin] == a.weapons[kBodkin]);
    CHECK(b.robots.burstShots == 7);
    CHECK(b.controls.invertY);
    std::string error;
    CHECK_FALSE(parseTuning(b, "movement", "{ \"Movement\": ", &error));
    CHECK_FALSE(error.empty());
}
