// The kill times used to balance gun mods.
#include "KillTimes.h"
#include <cmath>
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

namespace wl {

namespace {
GunModCatalog shippedMods() {
    std::ifstream in(std::string(WL_DATA_DIR) + "/gun_mods.json");
    REQUIRE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    GunModCatalog c;
    std::string error;
    REQUIRE_MESSAGE(parseGunMods(c, text.str(), &error), error);
    return c;
}
GunNumbers standard(const Tuning& t, int gun) { return {t.weapons[static_cast<size_t>(gun)], t.camera.aimFov, 1.0f}; }
} // namespace

TEST_CASE("kill times: the table method gives the design's table") {
    const Tuning t;
    const auto targets = killTargets(t.robots);
    REQUIRE(targets.size() == kKillTargetCount);
    struct Kill { int shots; float seconds; };
    const Kill want[kKillTargetCount][kWeaponCount] = { // the same as in test_guns.cpp
        {{23, 2.6f}, {4, 2.7f}, {21, 5.3f}}, {{6, 0.6f}, {2, 0.9f}, {5, 0.8f}}, {{3, 0.2f}, {1, 0.0f}, {3, 0.4f}},
        {{4, 0.4f}, {1, 0.0f}, {3, 0.4f}}, {{58, 11.88f}, {11, 9.0f}, {55, 16.13f}}, {{16, 1.8f}, {4, 2.7f}, {14, 3.9f}},
    };
    for (size_t i = 0; i < targets.size(); ++i)
        for (int g = 0; g < kWeaponCount; ++g) {
            CAPTURE(targets[i].name);
            CAPTURE(weaponName(g));
            const KillTime k = tableKill(t, g, standard(t, g), targets[i]);
            CHECK(k.killed);
            CHECK(k.shots == want[i][g].shots);
            CHECK(std::abs(k.seconds - want[i][g].seconds) < 0.08f);
        }
}

TEST_CASE("kill times: aimed fire") {
    const Tuning t;
    const auto targets = killTargets(t.robots);
    const GunNumbers rifle = standard(t, kHalyard);
    SUBCASE("up close with a steady gun it is the table's, and the time to aim") {
        GunNumbers steady = rifle;
        steady.weapon.aimSpread = steady.weapon.spreadPerShot = 0.0f;
        const KillTime a = aimedKill(t, kHalyard, steady, targets[kLarkBody], 10.0f), b = tableKill(t, kHalyard, steady, targets[kLarkBody]);
        CHECK(a.shots == b.shots);
        CHECK(a.seconds == doctest::Approx(b.seconds + steady.weapon.aimTime + 10.0f / steady.weapon.bulletSpeed).epsilon(0.05));
    }
    SUBCASE("further away is never quicker") { // but for a hair: spread round a plate finds bare body
        for (int g = 0; g < kWeaponCount; ++g)
            for (const KillTarget& target : targets) {
                CAPTURE(weaponName(g));
                CAPTURE(target.name);
                float before = 0.0f;
                for (const float d : kKillDistances) {
                    const KillTime k = aimedKill(t, g, standard(t, g), target, d);
                    CHECK(k.seconds >= 0.99f * before);
                    before = k.seconds;
                }
            }
    }
    SUBCASE("a gun that can't do it says so") {
        GunNumbers weak = rifle;
        weak.weapon.damage = 0.01f;
        CHECK_FALSE(aimedKill(t, kHalyard, weak, targets[kBulwarkFront], 80.0f).killed);
        CHECK_FALSE(tableKill(t, kHalyard, weak, targets[kBulwarkFront]).killed);
    }
}

TEST_CASE("kill times: every way to fit the guns") {
    const Tuning t;
    const GunModCatalog c = shippedMods();
    size_t all = 0;
    for (int g = 0; g < kWeaponCount; ++g) {
        const auto builds = gunBuilds(t, c, g);
        CHECK(builds[0].mods.empty());
        CHECK(builds[0].numbers.weapon == t.weapons[static_cast<size_t>(g)]);
        all += builds.size();
    }
    CHECK(all == 63);
}

TEST_CASE("kill times: which gun is plainly better") {
    const Tuning t;
    const GunNumbers a = standard(t, kHalyard);
    GunNumbers b = a;
    CHECK_FALSE(dominates(a, b)); // the same
    b.weapon.recoilUp = 1.0f;
    CHECK(dominates(a, b));
    CHECK_FALSE(dominates(b, a));
    b.weapon.damage = 30.0f;
    CHECK_FALSE(dominates(a, b)); // something for something
    b = a;
    b.weapon.recoilUp = 1.0f;
    b.aimedView = 25.0f;
    CHECK_FALSE(dominates(a, b)); // a matter of taste
}

} // namespace wl
