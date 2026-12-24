#include "Home.h"
#include "PretendRaid.h"
#include "TownFiles.h"
#include <cmath>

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

TEST_CASE("pretend raid: cores come home about as often as the chances say, and never out of a case") {
    const TownFiles f = shippedTown();
    const auto cores = [&](const std::string& item) { return f.items.find(item)->kind == ItemKind::Core ? 1.0 : 0.0; };
    Home home(f.items);
    Raider raider;
    raider.comesHome = 1.0;
    const auto found = [&](int raids) {
        std::map<std::string, int> n;
        for (u64 seed = 1; seed <= static_cast<u64>(raids); ++seed) {
            home.freeKit();
            const PretendHaul h = pretendRaid(f.items, home.setOut(), seed, raider, cores);
            for (const Stack& s : h.found) n[s.item] += s.count;
            home.comeBack(home.raid(), h.things);
        }
        return n;
    };
    raider.machines.clear();
    CHECK(found(60).empty());
    constexpr int kRaids = 200;
    for (const auto& [id, machine] : f.items.machines) {
        INFO(id);
        raider.machines = {{id, 1.0f}}; // one in each raid, on average
        const std::map<std::string, int> n = found(kRaids);
        REQUIRE(n.size() == 1); // its own and no other
        CHECK(n.begin()->first == machine.core);
        const double want = kRaids * static_cast<double>(machine.coreChance);
        CHECK(std::abs(n.begin()->second - want) < 3.0 * std::sqrt(want));
    }
}

TEST_CASE("pretend raid: with bad luck counted there are a few more cores, and never a very long wait") {
    const TownFiles f = shippedTown();
    const std::string id = "locker";
    Home home(f.items);
    Raider raider;
    raider.comesHome = 1.0;
    raider.machines = {{id, 1.0f}};
    const auto cores = [&](const std::string& item) { return f.items.find(item)->kind == ItemKind::Core ? 1.0 : 0.0; };
    std::map<std::string, int> coreless;
    const auto found = [&](std::map<std::string, int>* luck) {
        int n = 0;
        for (u64 seed = 1; seed <= 400; ++seed) {
            home.freeKit();
            const PretendHaul h = pretendRaid(f.items, home.setOut(), seed, raider, cores, luck);
            for (const Stack& s : h.found) n += s.count;
            home.comeBack(home.raid(), h.things);
            if (luck && luck->contains(id)) CHECK(luck->at(id) < 25);
        }
        return n;
    };
    const int without = found(nullptr), with = found(&coreless);
    CHECK(with > without);
    CHECK(with < 2 * without);
    CHECK(coreless.size() <= 1);
}
