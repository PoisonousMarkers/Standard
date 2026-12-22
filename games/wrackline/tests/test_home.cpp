// What you own at home: storage, kit, and going out and coming back.
#include "Home.h"
#include "LootFiles.h"

using namespace wl;

namespace {
struct Staithe {
    LootData data = shippedLoot();
    Home home{data};
    int slotOf(const std::string& item) {
        for (size_t i = 0; i < home.storage.slots.size(); ++i)
            if (home.storage.slots[i].item == item && !home.storage.slots[i].empty()) return static_cast<int>(i);
        return -1;
    }
    Slot in(const std::string& item) { return {Where::Storage, slotOf(item)}; }
    Stack kit(int i) { return home.pack.kit.slots[static_cast<size_t>(i)]; }
    // Of an item, wherever it is, on guns too.
    int owned(const std::string& item) {
        int n = 0;
        Things all = home.pack.all();
        for (const Stack& s : home.storage.slots) all.push_back({{}, s});
        for (const Thing& t : all) {
            if (t.stack.item == item) n += t.stack.count - t.stack.free;
            for (const std::string& m : t.stack.mods) n += m == item;
            if (const auto* a = data.ammoFor(t.stack.item); a && a->id == item) n += t.stack.rounds;
        }
        return n;
    }
};
} // namespace

TEST_CASE("home: traders and workshops see plain things in the storage") {
    Staithe s;
    CHECK(s.home.room("bolts", 5000) == 5000); // no limit
    CHECK(s.home.add("bolts", 57) == 57);
    CHECK(s.home.count("bolts") == 57);
    CHECK_FALSE(s.home.take("bolts", 58));
    CHECK(s.home.count("bolts") == 57);
    CHECK(s.home.take("bolts", 50));
    CHECK(s.home.count("bolts") == 7);
    CHECK(s.home.add("no_such_thing", 3) == 0);
    CHECK_FALSE(s.home.take("no_such_thing", 1));
    CHECK(s.home.room("no_such_thing", 1) == 0);
    CHECK(s.home.add("bolts", -4) == 0);
    CHECK_FALSE(s.home.take("bolts", -4));
}

TEST_CASE("home: a gun with parts on it is not sold by accident, and its rounds stay") {
    Staithe s;
    s.home.add("halyard", 1);
    s.home.add("halyard_sight_open", 1);
    REQUIRE(s.home.move(s.in("halyard_sight_open"), s.in("halyard"), 1) == 1);
    CHECK(s.home.count("halyard") == 0);
    CHECK_FALSE(s.home.take("halyard", 1));
    const Stack gun = s.home.takeSlot(s.slotOf("halyard"), 1);
    CHECK(gun.mods == std::vector<std::string>{"halyard_sight_open"});
    s.home.giveBack(gun);
    s.home.strip(s.in("halyard"));
    CHECK(s.home.count("halyard") == 1);
    CHECK(s.home.count("halyard_sight_open") == 1);

    s.home.storage.slots[static_cast<size_t>(s.slotOf("halyard"))].rounds = 20;
    CHECK(s.home.take("halyard", 1));
    CHECK(s.home.count("halyard_round") == 20);
}

TEST_CASE("home: out and back") {
    Staithe s;
    s.home.add("halyard", 1);
    s.home.add("halyard_round", 90);
    s.home.add("small_pack", 1);
    CHECK(s.home.send(s.in("halyard"), 1) == 1);
    CHECK(s.home.send(s.in("small_pack"), 1) == 1);
    CHECK(s.kit(Pack::kGuns).item == "halyard");
    CHECK(s.kit(Pack::kPack).item == "small_pack");
    s.home.moveAny(s.in("halyard_round"), Where::Pack, 40);

    Pack out = s.home.setOut();
    CHECK(s.home.out());
    CHECK(s.home.pack.empty());
    CHECK(out.count("halyard") == 1);
    CHECK(out.kit.slots[0].own == 1);
    CHECK(s.home.setOut().empty()); // once
    out.bag.add(s.data, "bolts", 5);
    out.useUp("halyard_round", 10);

    const int raid = s.home.raid();
    const Things things = out.takeHome(Keep::All);
    CHECK_FALSE(s.home.comeBack(raid + 1, things));
    CHECK(s.home.comeBack(raid, things));
    CHECK_FALSE(s.home.comeBack(raid, things)); // not twice
    CHECK(s.home.count("bolts") == 5);
    CHECK(s.owned("halyard_round") == 80);
    CHECK(s.kit(Pack::kGuns).item == "halyard"); // stays ready
    CHECK(s.kit(Pack::kGuns).own == 0);
    CHECK_FALSE(s.home.callOff());
}

TEST_CASE("home: the free kit never becomes yours") {
    Staithe s;
    s.home.freeKit();
    CHECK(s.home.hasFreeKit());
    CHECK(s.home.pack.count("bodkin") == 1);
    CHECK(s.home.pack.count("bodkin_round") == 24);
    CHECK(s.home.pack.count("bandage") == 1);
    CHECK(s.home.pack.count("small_pack") == 1);
    s.home.freeKit(); // again: still one
    CHECK(s.home.pack.count("bodkin") == 1);
    CHECK(s.owned("bodkin") == 0);
    s.home.putAway();
    CHECK(s.home.pack.empty());
    CHECK(s.home.storage.empty());
    s.home.freeKit();
    Pack out = s.home.setOut();
    CHECK(s.home.comeBack(s.home.raid(), out.takeHome(Keep::All)));
    CHECK(s.home.storage.empty());
    CHECK(s.home.pack.empty());
}
