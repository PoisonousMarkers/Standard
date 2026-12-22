#include "Home.h"
#include "PretendRaid.h"
#include "TownFiles.h"

using namespace wl;

TEST_CASE("pretend raid: the same seed gives the same raid, and about two in three come home") {
    const TownFiles f = shippedTown();
    const auto worth = [&](const std::string& item) { return static_cast<double>(f.data.worthOf(item)); };
    Home home(f.items);
    int came = 0, cases = 0;
    for (u64 seed = 1; seed <= 200; ++seed) {
        home.freeKit();
        const Pack out = home.setOut();
        const PretendHaul a = pretendRaid(f.items, out, seed, {}, worth), b = pretendRaid(f.items, out, seed, {}, worth);
        CHECK(a.things == b.things);
        CHECK(a.home == b.home);
        CHECK(a.sites.size() == 2);
        CHECK(a.sites[0] != a.sites[1]);
        came += a.home ? 1 : 0;
        cases += a.cases;
        for (const Thing& t : a.things) {
            CHECK(t.stack.free == 0); // handed back
            if (!a.home) CHECK(t.slot.where == Where::Pouch);
        }
        CHECK(home.comeBack(home.raid(), a.things));
    }
    CHECK(came > 110);
    CHECK(came < 156);
    CHECK(cases == 800); // 3 to 5 at each of two sites, so four can always be opened
    CHECK(home.storage.count("bolts") > 0);
}

TEST_CASE("pretend raid: rounds are fired, and what is worth nothing stays there") {
    const TownFiles f = shippedTown();
    Home home(f.items);
    REQUIRE(home.add("bodkin", 1) == 1);
    REQUIRE(home.add("pack", 1) == 1);
    REQUIRE(home.add("bodkin_round", 60) == 60);
    for (int i = 0; i < static_cast<int>(home.storage.slots.size()); ++i) home.send({Where::Storage, i}, 1000);
    REQUIRE(home.pack.count("bodkin_round") == 60);
    Raider safe;
    safe.comesHome = 1.0;
    const PretendHaul h = pretendRaid(f.items, home.setOut(), 3, safe, [](const std::string& item) { return item == "bolts" ? 1.0 : 0.0; });
    CHECK(h.home);
    for (const Stack& s : h.found) CHECK(s.item == "bolts");
    REQUIRE(home.comeBack(home.raid(), h.things));
    CHECK(home.count("bodkin_round") == 20);
    CHECK(home.pack.kit.count("bodkin") == 1);
}
