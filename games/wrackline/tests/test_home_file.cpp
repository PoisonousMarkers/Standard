// The one file for what you own at home.
#include "Home.h"
#include "LootFiles.h"
#include "OwnTemp.h"
#include "save/SaveSystem.h"
#include <filesystem>
#include <fstream>

using namespace wl;
namespace fs = std::filesystem;

namespace {
struct Disk {
    fs::path dir;
    LootData data = shippedLoot();
    explicit Disk(const char* name) : dir(ownTemp() / (std::string("wrackline-home-") + name)) { fs::remove_all(dir); }
    ~Disk() { fs::remove_all(dir); }
    void spoil(const std::string& slot) {
        std::ofstream(SaveSystem(dir.string()).pathOf(slot), std::ios::trunc) << "{ half a fi";
    }
};
// Everything one start of the game has.
struct Game {
    SaveSystem saves;
    Home home;
    int money = 50;
    HomeFile file{saves};
    explicit Game(Disk& d, bool withMoney = true) : saves(d.dir.string()), home(d.data) {
        file.add(home);
        if (withMoney)
            file.add({"market", [this] { return Json{{"money", money}}; },
                      [this](const Json& j, std::string* error) {
                          if (j.is_null()) return money = 50, true;
                          if (!j.contains("money")) return error ? (*error = "no money") : std::string(), false;
                          return money = j["money"].get<int>(), true;
                      }});
    }
};
} // namespace

TEST_CASE("home file: what is saved comes back, for every section") {
    Disk d("round");
    Game a(d);
    CHECK_FALSE(a.file.exists());
    REQUIRE(a.file.load()); // a new game
    a.home.add("halyard", 1);
    a.home.add("halyard_sight_open", 1);
    a.home.add("bolts", 33);
    REQUIRE(a.home.move({Where::Storage, 1}, {Where::Storage, 0}, 1) == 1); // onto the gun
    a.home.freeKit();
    a.money = 700;
    REQUIRE(a.file.save());
    CHECK(a.file.exists());

    Game b(d);
    std::string error;
    REQUIRE(b.file.load(&error));
    CHECK(error.empty());
    CHECK(b.home.save() == a.home.save());
    CHECK(b.home.pack.all() == a.home.pack.all());
    CHECK(b.money == 700);
    REQUIRE(b.file.startNew());
    CHECK(b.home.storage.empty());
    CHECK(b.home.pack.empty());
    CHECK(b.money == 50);
}

TEST_CASE("home file: a section nobody asks for is kept") {
    Disk d("unknown");
    Game a(d);
    a.money = 9;
    REQUIRE(a.file.save());
    Game b(d, false); // a build without the market
    REQUIRE(b.file.load());
    b.home.add("bolts", 3);
    REQUIRE(b.file.save());
    Game c(d);
    REQUIRE(c.file.load());
    CHECK(c.money == 9);
    CHECK(c.home.count("bolts") == 3);
}

TEST_CASE("home file: damaged, it falls back to the one before and says so") {
    Disk d("backup");
    Game a(d);
    a.money = 1;
    REQUIRE(a.file.save());
    a.money = 2;
    REQUIRE(a.file.save());
    d.spoil("home");
    Game b(d);
    std::string error;
    REQUIRE(b.file.load(&error));
    CHECK(b.money == 1);
    CHECK_FALSE(error.empty());
}

TEST_CASE("home file: one section that can't be read changes nothing, and the file is not written over") {
    Disk d("section");
    {
        Game a(d);
        a.home.add("bolts", 4);
        REQUIRE(a.file.save());
        SaveData broken;
        REQUIRE(a.saves.read("home", broken));
        broken.game["sections"]["market"] = Json{{"coins", 3}};
        REQUIRE(a.saves.write("home", broken));
    }
    Game b(d);
    b.home.add("books", 1);
    std::string error;
    CHECK_FALSE(b.file.load(&error));
    CHECK(error == "market: no money");
    CHECK(b.home.count("books") == 1);
    CHECK(b.home.count("bolts") == 0);
    CHECK_FALSE(b.file.save(&error)); // the bolts could still be rescued
    REQUIRE(b.file.startNew());
    CHECK(b.file.save());
}

TEST_CASE("home file: a crash while out leaves things in one place") {
    Disk d("out");
    Game a(d);
    a.home.add("halyard", 1);
    REQUIRE(a.home.send({Where::Storage, 0}, 1) == 1);
    Pack out = a.home.setOut();
    REQUIRE(a.file.save());

    Game b(d);
    REQUIRE(b.file.load());
    CHECK(b.home.out());
    CHECK(b.home.raid() == a.home.raid());
    CHECK(b.home.pack.empty());
    CHECK(b.home.storage.empty());
    Game c(d);
    REQUIRE(c.file.load());
    CHECK(c.home.callOff()); // the raid is gone: you have what you set out with
    CHECK(c.home.pack.count("halyard") == 1);
    CHECK_FALSE(c.home.comeBack(c.home.raid(), out.takeHome(Keep::All)));
    CHECK(c.home.pack.count("halyard") == 1);
    CHECK(b.home.comeBack(b.home.raid(), a.home.pack.all())); // lost it all
    CHECK(b.home.pack.empty());
}

TEST_CASE("home file: a failed load leaves even what the data no longer knows") {
    Disk d("undo");
    {
        Game a(d);
        REQUIRE(a.file.save());
        SaveData broken;
        REQUIRE(a.saves.read("home", broken));
        SUBCASE("home itself") { broken.game["sections"]["home"]["storage"] = 5; }
        SUBCASE("the section after it") { broken.game["sections"]["market"] = Json{{"coins", 3}}; }
        REQUIRE(a.saves.write("home", broken));
    }
    Game b(d);
    b.home.add("bolts", 3);
    b.home.pack.kit.slots[Pack::kPack] = {"pack", 1};
    b.home.fit();
    for (int i = 0; i < 9; ++i) b.home.pack.bag.slots[static_cast<size_t>(i)] = {"shell_plate", 1};
    b.home.pack.kit.slots[Pack::kPack] = {}; // far over what the pockets take
    b.home.fit();
    std::erase_if(d.data.items, [](const auto& i) { return i.id == "bolts"; });
    CHECK_FALSE(b.file.load());
    CHECK(b.home.storage.count("bolts") == 3);
    CHECK(b.home.pack.bag.count("shell_plate") == 9);
}

TEST_CASE("home file: it carries the game's version, and a backup alone counts") {
    Disk d("version");
    Game a(d);
    a.saves.setGameVersion(2, 1);
    a.home.add("bolts", 3);
    REQUIRE(a.file.save());
    REQUIRE(a.file.load());
    REQUIRE(a.file.save());
    fs::remove(a.saves.pathOf("home"));
    CHECK(a.file.exists());
    Game b(d);
    b.saves.setGameVersion(2, 1);
    REQUIRE(b.file.load());
    CHECK(b.home.count("bolts") == 3);
}

TEST_CASE("home: the raid's number stays one that can be read again") {
    const LootData d = shippedLoot();
    Home h(d);
    Json j = h.save();
    j["raid"] = 2147483647;
    CHECK_FALSE(h.load(j));
    j["raid"] = 1000000000;
    REQUIRE(h.load(j));
    h.setOut();
    CHECK(h.raid() > 0);
    CHECK(h.load(h.save()));
}
