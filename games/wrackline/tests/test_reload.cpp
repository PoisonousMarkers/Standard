#include "Feel.h"
#include <cstdio>
#include <cstdlib>

using namespace wl;

namespace {
const vec3 kOpen{-50.0f, 0.0f, 8.0f};
const float kEast = -0.5f * math::kPi;
constexpr float kWait = 0.8f; // the gun is in the hands by then

float degreesBetween(const quat& a, const quat& b) { return math::degrees(2.0f * std::acos(std::min(std::abs(glm::dot(a, b)), 1.0f))); }
struct Take {
    std::string name;
    int gun;
    bool empty;                                // shoot it dry first
    std::function<void(Feel&, float)> also{};  // seconds since the reload started, below zero before it
};
float seconds(const Feel& f, int gun, bool empty) {
    const WeaponTuning& w = f.tuning.weapons[static_cast<size_t>(gun)];
    return empty ? w.reloadEmpty : w.reload;
}
// The reload as it was: the old picture and sounds, and the Scupper's five shells one at a time.
void asVersion4(Tuning& t) {
    [](auto& any) {
        if constexpr (requires { any.reload.fresh; }) any.reload.fresh = false;
    }(t);
    WeaponTuning& s = t.weapons[kScupper];
    s.magazine = 5, s.reload = s.reloadEmpty = 0.55f, s.shellByShell = true;
}
// A gun is drawn, fired (once, or until it is dry) and reloaded. Gives when the reload began.
float play(Feel& f, const Take& take, float hz, float after) {
    float began = -1.0f;
    const WeaponTuning& w = f.tuning.weapons[static_cast<size_t>(take.gun)];
    const float shots = take.empty ? static_cast<float>(w.magazine) : 1.0f, shooting = shots * static_cast<float>(w.stepsBetweenShots) / 60.0f;
    const float reload = kWait + shooting + 0.3f;
    f.run(kOpen, kEast, hz, reload + after, [&](float t) {
        if (t == 0.0f) f.in.selectWeapon = take.gun;
        const int left = f.sim->guns().ammo();
        const bool fire = began < 0.0f && t >= kWait && t < reload - 0.2f && (take.empty ? left > 0 : left == w.magazine) && f.sim->guns().current() == take.gun;
        f.in.firePressed = fire && (w.automatic ? !f.in.fireHeld : true);
        f.in.fireHeld = fire;
        if (!take.empty && began < 0.0f && t >= reload) f.in.reloadPressed = true;
        if (began < 0.0f && f.sim->guns().reloading()) began = t;
        if (take.also) take.also(f, began < 0.0f ? -1.0f : t - began);
    });
    f.in = {};
    f.turnRate = 0.0f;
    return began;
}
}

namespace {
// How fast the hands, the gun and a magazine that is there move from one picture to the next.
struct Quickest {
    float hand = 0.0f, gun = 0.0f, magazine = 0.0f; // m/s
    float turn = 0.0f;                              // degrees a second, the gun
    float handAt = 0.0f, gunAt = 0.0f, magazineAt = 0.0f, turnAt = 0.0f; // when
};
Quickest quickest(const Feel& f, float from, float to, float hz) {
    Quickest q;
    for (size_t i = 1; i < f.frames.size(); ++i) {
        const FeelFrame &a = f.frames[i - 1], &b = f.frames[i];
        if (b.time < from || b.time > to || a.weapon != b.weapon) continue;
        for (const char* hand : {"hand_L", "hand_R"}) {
            const float v = glm::length(b.joints.at(hand) - a.joints.at(hand)) * hz;
            if (v > q.hand) q.hand = v, q.handAt = b.time;
        }
        if (const float v = glm::length(b.gun.at - a.gun.at) * hz; v > q.gun) q.gun = v, q.gunAt = b.time;
        if (const float v = degreesBetween(a.gun.turn, b.gun.turn) * hz; v > q.turn) q.turn = v, q.turnAt = b.time;
        if (a.gun.magazineSize < 0.3f || b.gun.magazineSize < 0.3f) continue;
        if (const float v = glm::length(b.gun.held - a.gun.held) * hz; v > q.magazine) q.magazine = v, q.magazineAt = b.time;
    }
    return q;
}
float heard(const Feel& f, Fx type, float from) {
    for (const auto& [t, e] : f.heard)
        if (e.type == type && t >= from) return t;
    return -1.0f;
}
constexpr PlayerInput kNothing{};
const Stance kStill{};
constexpr float kStep = 1.0f / 60.0f;
int until(GunRack& rack, PlayerInput in, const std::function<bool(const GunEvents&)>& done) { // steps
    for (int i = 1; i < 600; ++i) {
        const GunEvents e = rack.step(in, kStill, kStep);
        in.firePressed = in.reloadPressed = false;
        in.selectWeapon = -1;
        if (done(e)) return i;
    }
    return -1;
}
void wait(GunRack& rack, int steps, PlayerInput in = kNothing) {
    for (int i = 0; i < steps; ++i) rack.step(in, kStill, kStep);
}
PlayerInput pressing(bool reload, bool fire = false, int weapon = -1) {
    PlayerInput in;
    in.reloadPressed = reload, in.firePressed = fire, in.selectWeapon = weapon;
    return in;
}
}

TEST_CASE("the new reload follows the same clock and counts the same rounds as the old one") {
    // The same presses for both; none falls where the new one keeps a press and the old one drops it.
    for (const int gun : {kHalyard, kScupper, kBodkin})
        for (const bool singles : {false, true})
            for (const int breakOff : {0, 20, 50, 60, 80, 110, 125}) {
                Tuning now, was;
                was.reload.fresh = false;
                for (Tuning* t : {&now, &was}) t->weapons[static_cast<size_t>(gun)].shellByShell = singles;
                GunRack a(now), b(was);
                std::mt19937 rng(7);
                for (int i = 0; i < 2400; ++i) {
                    PlayerInput in;
                    if (i == 0) in.selectWeapon = gun;
                    in.fireHeld = i > 60 && i % 700 < 260;
                    in.firePressed = in.fireHeld && rng() % 9 == 0;
                    in.reloadPressed = i % 700 == 300;
                    if (breakOff > 0 && i % 700 == 300 + breakOff) in.selectWeapon = (gun + 1) % kYardGuns;
                    if (breakOff > 0 && i % 700 == 390 + breakOff) in.selectWeapon = gun;
                    const GunEvents ea = a.step(in, kStill, kStep), eb = b.step(in, kStill, kStep);
                    REQUIRE(a.ammo() == b.ammo());
                    REQUIRE(a.reloadProgress() == b.reloadProgress());
                    REQUIRE(ea.fired == eb.fired);
                    REQUIRE(ea.reloadDone == eb.reloadDone);
                }
            }
}

TEST_CASE("a reload's beats come one after the other, and the magazine is out when the rules say so") {
    for (int gun = 0; gun < kWeaponCount; ++gun)
        for (const bool dry : {false, true}) {
            const ReloadBeats& b = reloadBeats(gun, dry);
            CAPTURE(gun);
            CAPTURE(dry);
            float last = 0.0f;
            for (const float beat : {b.reach, b.back, b.grip, b.pull, kMagazineOut, b.stow, b.draw, b.up, b.in, b.slap, b.home}) {
                if (beat < 0.0f) continue;
                CHECK(beat > last);
                last = beat;
            }
            CHECK(b.front < 1.0f);
            CHECK(b.front > last);
            ReloadView v;
            v.fresh = v.active = true, v.dry = dry;
            v.at = kMagazineOut;
            CHECK(reloadPose(v, gun).pulled > 0.1f);
            v.at = b.in;
            CHECK(reloadPose(v, gun).pulled == doctest::Approx(0.0f));
            v.at = 1.0f; // ready to fire: the gun is back on the line of the shot
            CHECK(reloadPose(v, gun).work == doctest::Approx(0.0f));
            CHECK(glm::length(reloadPose(v, gun).turn) < 0.03f);
        }
}

TEST_CASE("what is heard of a reload is what is seen") {
    Feel f;
    for (const float hz : {30.0f, 60.0f, 144.0f})
        for (const int gun : {kHalyard, kScupper, kBodkin})
            for (const bool empty : {false, true}) {
                CAPTURE(hz);
                CAPTURE(gun);
                CAPTURE(empty);
                const float takes = seconds(f, gun, empty), began = play(f, {"", gun, empty}, hz, takes + 0.4f), near = 1.0f / hz + 0.035f;
                float off = -1.0f, on = -1.0f, open = -1.0f, shut = -1.0f;
                int trips = 0;
                for (size_t i = 1; i < f.frames.size(); ++i) {
                    const FeelFrame &a = f.frames[i - 1], &b = f.frames[i];
                    if (b.time < began) continue;
                    const bool was = glm::length(a.gun.magazine) > 0.004f, is = glm::length(b.gun.magazine) > 0.004f;
                    if (is && !was) ++trips, off = b.time;
                    if (was && !is) on = b.time;
                    if (open < 0.0f && b.time > began + 0.2f && b.gun.action > 0.049f) open = b.time; // all the way back
                    if (a.gun.action > 0.02f && b.gun.action <= 0.02f) shut = b.time;
                }
                CHECK(trips == 1);
                CHECK(std::abs(heard(f, Fx::MagazineFree, began) - off) < near + 0.03f); // it sets off slowly
                CHECK(std::abs(heard(f, Fx::MagazineIn, began) - on) < near);
                CHECK((heard(f, Fx::BoltHome, began) > 0.0f) == empty);
                if (empty) CHECK(std::abs(heard(f, Fx::BoltHome, began) - shut) < near);
                CHECK((heard(f, Fx::BoltBack, began) > 0.0f) == (empty && gun == kHalyard));
                if (empty && gun == kHalyard) CHECK(std::abs(heard(f, Fx::BoltBack, began) - open) < near);
                CHECK(heard(f, Fx::ReloadDone, began) < 0.0f); // none of the old ones as well
            }
}

TEST_CASE("the hand has the magazine wherever it goes") {
    Feel f;
    for (const int gun : {kHalyard, kScupper, kBodkin})
        for (const bool left : {false, true}) {
            CAPTURE(gun);
            CAPTURE(left);
            const float began = play(f, {"", gun, true, [&](Feel& x, float t) { if (t < 0.0f && x.sim->cameraRig().side(1.0f) * (left ? 1.0f : -1.0f) > 0.99f) x.sim->swapShoulder(); }}, 60.0f, 3.2f);
            float near = 9.0f, far = 0.0f;
            for (const FeelFrame& x : f.frames) {
                if (x.time < began || glm::length(x.gun.magazine) < 0.01f || x.gun.magazineSize < 0.99f) continue;
                const float apart = glm::length(x.gun.held - x.joints.at(left ? "hand_R" : "hand_L"));
                near = std::min(near, apart), far = std::max(far, apart);
            }
            CHECK(far > 0.0f);
            CHECK(far < 0.26f);        // from the wrist to the middle of a drum
            CHECK(far - near < 0.100f); // and it stays there
        }
}

TEST_CASE("nothing jumps in a reload, however it is broken off") {
    Feel f;
    const auto check = [&](const Take& take, float hz, float after) {
        const float began = play(f, take, hz, after);
        CAPTURE(take.name);
        CAPTURE(take.gun);
        CAPTURE(take.empty);
        CAPTURE(hz);
        const Quickest q = quickest(f, began, began + after, hz); // not the last shot's kick, just before
        CAPTURE(q.handAt - began);
        CAPTURE(q.gunAt - began);
        CAPTURE(q.magazineAt - began);
        CAPTURE(q.turnAt - began);
        const bool switched = take.name == "old and new"; // the way of moving itself changes half way: only the switch for comparing does that
        CHECK(q.hand < (take.name.starts_with("bandage") ? 11.5f : 9.5f)); // m/s; the old one: 11 to 26 with the Scupper. To a bandage it comes from a gun held further out
        CHECK(q.magazine < (take.name.starts_with("bandage") ? 12.0f : switched ? 11.0f : 10.0f));
        CHECK(q.gun < (take.name.starts_with("bandage") ? 9.5f : switched ? 10.5f : 8.0f)); // a bandage has it put away at 7, and round the hip
        CHECK(q.turn < (take.name.starts_with("bandage") ? 1080.0f : 900.0f));
    };
    const auto swapAt = [](float when) { return [when](Feel& x, float t) { if (t >= when && t < when + 0.02f) x.in.selectWeapon = x.sim->guns().current() == kBodkin ? kHalyard : kBodkin; }; };
    for (const float hz : {60.0f, 144.0f})
        for (const int gun : {kHalyard, kScupper, kBodkin}) {
            for (const bool empty : {false, true}) check({"left alone", gun, empty}, hz, 3.4f);
            check({"sprinting", gun, false, [](Feel& x, float) { x.in.move = {0, 1}, x.in.sprint = true; }}, hz, 3.4f);
            check({"turning", gun, false, [](Feel& x, float) { x.turnRate = 120.0f; }}, hz, 3.4f);
            check({"old and new", gun, true, [](Feel& x, float t) { x.tuning.reload.fresh = t < 0.7f || t > 1.1f; }}, hz, 3.4f);
            f.tuning.reload.fresh = true;
            for (const float when : {0.3f, 0.8f, 1.1f, 1.4f, 1.9f}) {
                if (when > seconds(f, gun, true)) continue;
                CAPTURE(when);
                // A change of guns throws the hands about by itself; of the reload only what it leaves is looked at.
                const float began = play(f, {"change of guns", gun, true, swapAt(when)}, hz, when + 0.2f);
                const Quickest q = quickest(f, began + when - 0.05f, began + when + 0.2f, hz);
                CHECK(q.hand < 13.0f);
                // A bandage takes the hands off the gun and gives them back.
                const auto bandage = [when](bool twice) { // the second press puts it away again
                    return [when, twice, presses = 0](Feel& x, float t) mutable {
                        if (t < 0.0f || presses > (twice ? 1 : 0) || t < when + 0.1f * static_cast<float>(presses)) return;
                        if (presses++ == 0) x.sim->setHealth(40.0f);
                        x.in.healPressed = true;
                    };
                };
                check({"bandage", gun, true, bandage(false)}, hz, when + 1.0f);
                check({"bandage put away again", gun, true, bandage(true)}, hz, when + 1.0f);
            }
        }
}

TEST_CASE("one shell after another: the drum stays on and the gun stays up") {
    Feel f;
    WeaponTuning& s = f.tuning.weapons[kScupper];
    s.magazine = 5, s.reload = s.reloadEmpty = 0.55f, s.shellByShell = true;
    const float began = play(f, {"", kScupper, true}, 60.0f, 3.2f);
    const Quickest q = quickest(f, began, began + 3.2f, 60.0f);
    CHECK(q.hand < 9.0f);
    CHECK(q.turn < 460.0f);
    float least = 180.0f;
    for (const FeelFrame& x : f.frames) {
        CHECK(glm::length(x.gun.magazine) < 0.001f);
        if (x.time > began + 0.6f && x.time < began + 2.6f) least = std::min(least, degreesBetween(x.gun.turn, quat(1, 0, 0, 0)));
    }
    CHECK(least > 15.0f);
    CHECK(f.sim->guns().ammo() == 5);
}

TEST_CASE("a gun without its magazine is drawn without it") {
    Feel f;
    // Off to another gun with the old magazine out, and back.
    const float began = play(f, {"", kHalyard, false, [](Feel& x, float t) {
        if (t >= 1.1f && t < 1.12f) x.in.selectWeapon = kBodkin;
        if (t >= 2.0f && t < 2.02f) x.in.selectWeapon = kHalyard;
    }}, 60.0f, 5.5f);
    bool bare = false, back = false;
    for (const FeelFrame& x : f.frames) {
        if (x.weapon != kHalyard || x.time < began + 2.0f) continue;
        if (x.ammo == 0 && x.reload >= 1.0f) {
            CHECK(x.gun.magazineSize < 0.1f);
            bare = true;
        }
        if (x.ammo == 28) {
            CHECK(x.gun.magazineSize > 0.95f);
            CHECK(glm::length(x.gun.magazine) < 0.02f);
            back = true;
        }
    }
    CHECK(bare);
    CHECK(back);
}

TEST_CASE("a press of the reload key is not lost") {
    for (const bool fresh : {false, true}) {
        Tuning t;
        t.reload.fresh = fresh;
        CAPTURE(fresh);
        { // on the very step of a shot, with the trigger held on
            GunRack rack(t);
            PlayerInput in;
            in.fireHeld = true;
            wait(rack, 7, in); // it fires on the first step and on the eighth
            in.reloadPressed = true;
            REQUIRE(rack.step(in, kStill, kStep).fired);
            in.reloadPressed = false;
            wait(rack, 1, in);
            CHECK(rack.reloading() == fresh);
        }
        { // during a roll
            GunRack rack(t);
            until(rack, pressing(false, true), [](const GunEvents& e) { return e.fired; });
            Stance rolling;
            rolling.gunLowered = true;
            wait(rack, 10);
            rack.step(pressing(true), rolling, kStep);
            for (int i = 0; i < 30; ++i) rack.step(kNothing, rolling, kStep);
            CHECK_FALSE(rack.reloading());
            wait(rack, 1);
            CHECK(rack.reloading() == fresh);
        }
        { // during a change of guns; and one meant for a full gun does nothing later
            GunRack rack(t);
            until(rack, pressing(false, true), [](const GunEvents& e) { return e.fired; });
            until(rack, pressing(false, false, kBodkin), [](const GunEvents& e) { return e.swapDone; });
            rack.step(pressing(false, false, kHalyard), kStill, kStep);
            wait(rack, 5);
            rack.step(pressing(true), kStill, kStep);
            wait(rack, 30);
            CHECK(rack.reloading() == fresh);
        }
        {
            GunRack rack(t);
            rack.step(pressing(true), kStill, kStep);
            wait(rack, 3);
            until(rack, pressing(false, true), [](const GunEvents& e) { return e.fired; });
            wait(rack, 20);
            CHECK_FALSE(rack.reloading());
        }
    }
}

TEST_CASE("the two proposals for a reload that is broken off") {
    const auto finish = [](const Tuning& t, int after) { // breaks a reload off after so many steps, comes back and gives the rounds and the seconds it still takes
        GunRack rack(t);
        until(rack, pressing(false, true), [](const GunEvents& e) { return e.fired; });
        wait(rack, 10);
        rack.step(pressing(true), kStill, kStep);
        wait(rack, after - 1);
        Stance rolling;
        rolling.gunLowered = true;
        for (int i = 0; i < 36; ++i) rack.step(kNothing, rolling, kStep);
        const int rounds = rack.ammo();
        const int steps = rounds == 28 ? 0 : until(rack, kNothing, [](const GunEvents& e) { return e.reloadDone; });
        return std::pair{rounds, static_cast<float>(steps) * kStep};
    };
    Tuning t;
    // Today: out of the gun means out, however far it got; and the rest is that of an empty gun.
    CHECK(finish(t, 70).first == 0);
    CHECK(finish(t, 70).second == doctest::Approx(2.7f - 0.88f).epsilon(0.02));
    CHECK(finish(t, 115).second == doctest::Approx(2.7f - 0.88f).epsilon(0.02));
    t.reload.keepsTime = true;
    CHECK(finish(t, 70).second == doctest::Approx(2.2f - 0.88f).epsilon(0.02));
    t.reload.keepsTime = false;
    t.reload.seatedCounts = true;
    CHECK(finish(t, 70).first == 0);
    CHECK(finish(t, 115).first == 28); // clicked home at 1.76 s, 106 steps in
    // Left alone it still takes all of its time before the next shot.
    GunRack rack(t);
    until(rack, pressing(false, true), [](const GunEvents& e) { return e.fired; });
    wait(rack, 10);
    CHECK(until(rack, pressing(true), [](const GunEvents& e) { return e.reloadDone; }) == doctest::Approx(132).epsilon(0.02));
    CHECK(rack.ammo() == 28);
}

// Every picture of the old reloads as text, for holding two builds against each other:
//   WL_DUMP=<file> wrackline_tests -tc="old reload dump" --no-skip
TEST_CASE("old reload dump" * doctest::skip()) {
    const char* path = std::getenv("WL_DUMP");
    REQUIRE(path);
    std::FILE* out = std::fopen(path, "w");
    REQUIRE(out);
    Feel f;
    asVersion4(f.tuning);
    const auto roll = [](Feel& x, float t) { x.in.rollPressed = t > 1.0f && t < 1.02f; };
    const auto swap = [](Feel& x, float t) { if (t > 0.5f && t < 0.52f) x.in.selectWeapon = kBodkin; if (t > 1.5f && t < 1.52f) x.in.selectWeapon = kHalyard; };
    const auto run = [](Feel& x, float) { x.in.move = {0, 1}, x.in.sprint = true; };
    for (const Take& take : {Take{"", kHalyard, false}, Take{"", kHalyard, true}, Take{"", kScupper, true}, Take{"", kBodkin, false}, Take{"", kBodkin, true}, Take{"", kHalyard, false, roll},
                             Take{"", kHalyard, false, swap}, Take{"", kHalyard, false, run}})
        for (const float hz : {60.0f, 144.0f}) {
            play(f, take, hz, 4.0f);
            for (const FeelFrame& x : f.frames) {
                std::fprintf(out, "%.4f %d %d %.5f", static_cast<double>(x.time), x.weapon, x.ammo, static_cast<double>(x.reload));
                for (const auto& [name, at] : x.joints) std::fprintf(out, " %.4f %.4f %.4f", static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z));
                for (const vec3& at : {x.eye, x.gun.at, x.gun.held, x.gun.magazine}) std::fprintf(out, " %.4f %.4f %.4f", static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z));
                std::fprintf(out, " %.4f %.4f %.4f %.4f %.4f\n", static_cast<double>(x.gun.turn.x), static_cast<double>(x.gun.turn.y), static_cast<double>(x.gun.turn.z), static_cast<double>(x.gun.turn.w), static_cast<double>(x.gun.action));
            }
            for (const auto& [t, e] : f.heard)
                if (e.type <= Fx::ReloadDone) std::fprintf(out, "%.4f heard %d %d\n", static_cast<double>(t), static_cast<int>(e.type), e.value);
        }
    std::fclose(out);
}

// What the reload looks like in numbers; for reports: wrackline_tests -tc="reload table" --no-skip
TEST_CASE("reload table" * doctest::skip()) {
    Feel f;
    if (std::getenv("WL_OLD")) asVersion4(f.tuning);
    for (const float hz : {60.0f, 144.0f}) {
        std::printf("--- %.0f Hz\n%-22s %6s | %6s %6s %5s | %8s %9s %8s %8s | sounds\n", hz, "", "takes", "off", "on", "trips", "jump cm", "hand m/s", "gun deg", "reach cm");
        for (const int gun : {kHalyard, kScupper, kBodkin})
            for (const bool empty : {false, true}) {
                const float began = play(f, {"", gun, empty}, hz, seconds(f, gun, empty) * (f.tuning.weapons[static_cast<size_t>(gun)].shellByShell ? 5.0f : 1.0f) + 0.5f);
                float off = -1.0f, on = -1.0f, done = -1.0f, jump = 0.0f, hand = 0.0f, tilt = 0.0f, near = 9.0f, far = 0.0f;
                int trips = 0;
                for (size_t i = 1; i < f.frames.size(); ++i) {
                    const FeelFrame &a = f.frames[i - 1], &b = f.frames[i];
                    if (b.time < began - 0.02f || b.weapon != gun) continue;
                    const bool was = glm::length(a.gun.magazine) > 0.01f, is = glm::length(b.gun.magazine) > 0.01f;
                    if (is && !was) ++trips, off = off < 0.0f ? b.time - began : off;
                    if (was && !is) on = b.time - began;
                    if (a.gun.magazineSize > 0.5f && b.gun.magazineSize > 0.5f) jump = std::max(jump, glm::length(b.gun.held - a.gun.held));
                    hand = std::max(hand, glm::length(b.joints.at("hand_L") - a.joints.at("hand_L")) * hz);
                    tilt = std::max(tilt, degreesBetween(a.gun.turn, b.gun.turn));
                    if (is) { // how much the hand and the magazine in it come apart
                        const float apart = glm::length(b.gun.held - b.joints.at("hand_L"));
                        near = std::min(near, apart), far = std::max(far, apart);
                    }
                    if (done < 0.0f && a.reload < 1.0f && b.reload >= 1.0f) done = b.time - began;
                }
                std::printf("%-9s %-12s %6.2f | %6.2f %6.2f %5d | %8.1f %9.1f %8.1f %8.1f |", weaponName(gun), empty ? "from empty" : "", done, off, on, trips, 100.0f * jump, hand, tilt, 100.0f * (far - near));
                for (const auto& [t, e] : f.heard)
                    if (t >= began - 0.03f && e.type >= Fx::DryClick && e.type < Fx::Swap) std::printf(" %d@%.2f", static_cast<int>(e.type) - static_cast<int>(Fx::DryClick), t - began);
                std::printf("\n");
            }
    }
}
