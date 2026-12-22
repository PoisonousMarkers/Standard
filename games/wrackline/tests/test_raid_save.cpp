// The file a raid is kept in, and what is and isn't kept of a real robot.
#include "Fight.h"
#include "RaidMachines.h"
#include "RaidSave.h"
#include "save/SaveSystem.h"
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace wl;
namespace fs = std::filesystem;

namespace {
using Item = StandInPack::Item;
using From = StandInPack::From;

struct TempDir {
    fs::path path = fs::temp_directory_path() / "wrackline_test_raid_save";
    TempDir() { fs::remove_all(path); }
    ~TempDir() { fs::remove_all(path); }
    std::string file() const { return (path / (std::string(RaidStore::kSlot) + ".save")).string(); }
    std::string text() const {
        std::ifstream f(file(), std::ios::binary);
        std::stringstream s;
        s << f.rdbuf();
        return s.str();
    }
    void put(const std::string& text) const { std::ofstream(file(), std::ios::binary | std::ios::trunc) << text; }
};

Json things(std::vector<Item> items) { return StandInPack::write(items); }

// In the third raid, with everything in it that can be.
RaidProfile full() {
    RaidProfile p;
    p.raids = 3;
    p.difficulty = Difficulty::Spring;
    p.home = things({{"medicine", 2, From::Found, false}});
    p.pack = LostPack{{1.1f, 7.0f, 5.3f}, things({{"halyard", 1, From::Own, false}}), 2};
    p.raid = {{"anything", 0.1}};
    p.setOut = things({{"scupper", 1, From::Own, false}});
    p.packThen = LostPack{{-0.3f, 7.0f, 5.3f}, things({{"gun_coil", 2, From::Found, false}}), 1};
    return p;
}

// A profile that is recognisably still the one from before a failed read.
RaidProfile before() {
    RaidProfile p;
    p.raids = 41;
    return p;
}
} // namespace

// --- The file ---------------------------------------------------------------------------------

TEST_CASE("everything in a raid profile comes back from the file") {
    TempDir dir;
    const RaidProfile p = full();
    {
        SaveSystem saves(dir.path.string());
        std::string error;
        CHECK_MESSAGE(RaidStore(saves).write(p, &error), error);
    }
    SaveSystem saves(dir.path.string()); // the game was started again
    RaidProfile q;
    std::string error;
    REQUIRE_MESSAGE(RaidStore(saves).read(q, &error), error);
    CHECK(q.toJson() == p.toJson());
    CHECK(q.inRaid());
    REQUIRE(q.pack);
    CHECK(q.pack->at == p.pack->at); // bit for bit
    CHECK(q.pack->raid == 2);
}

TEST_CASE("without a file the game starts from nothing, and that is no error") {
    TempDir dir;
    SaveSystem saves(dir.path.string());
    RaidProfile p = before();
    std::string error;
    CHECK(RaidStore(saves).read(p, &error));
    CHECK(p.raids == 41);
    CHECK(error.empty());
}

TEST_CASE("a file cut off anywhere is refused, changes nothing and is kept beside the next one") {
    TempDir dir;
    SaveSystem saves(dir.path.string());
    RaidStore store(saves);
    REQUIRE(store.write(full()));
    const std::string whole = dir.text();
    REQUIRE(whole.size() > 100);
    for (size_t length = 0; length < whole.size(); length += 37) {
        CAPTURE(length);
        dir.put(whole.substr(0, length));
        RaidProfile p = before();
        std::string error;
        CHECK_FALSE(store.read(p, &error));
        CHECK_FALSE(error.empty());
        CHECK(p.toJson() == before().toJson());
    }
    REQUIRE(store.write(before()));
    CHECK(fs::exists(dir.file() + ".corrupt"));
    RaidProfile p;
    CHECK(store.read(p));
    CHECK(p.raids == 41);
}

TEST_CASE("a file from a newer version of the game is refused with a reason") {
    TempDir dir;
    SaveSystem saves(dir.path.string());
    SaveData d;
    d.meta.gameVersion = RaidStore::kVersion + 1;
    d.meta.dataOnly = true;
    d.game = full().toJson();
    REQUIRE(saves.write(RaidStore::kSlot, d).ok());
    RaidProfile p = before();
    std::string error;
    CHECK_FALSE(RaidStore(saves).read(p, &error));
    CHECK(error.find("newer version") != std::string::npos);
    CHECK(p.raids == 41);
}

TEST_CASE("a readable file with something missing or of the wrong kind in it is refused") {
    TempDir dir;
    SaveSystem saves(dir.path.string());
    RaidStore store(saves);
    const auto refused = [&](const Json& game) {
        SaveData d;
        d.meta.gameVersion = RaidStore::kVersion;
        d.meta.dataOnly = true;
        d.game = game;
        REQUIRE(saves.write(RaidStore::kSlot, d).ok());
        RaidProfile p = before();
        std::string error;
        const bool read = store.read(p, &error);
        CHECK(p.toJson() == (read ? game : before().toJson()));
        return !read && !error.empty();
    };
    const Json good = full().toJson();
    CHECK_FALSE(refused(good));
    for (const auto& [key, value] : good.items()) {
        CAPTURE(key);
        Json j = good;
        j.erase(key);
        CHECK(refused(j));
    }
    const std::vector<std::pair<const char*, Json>> wrong{{"raids", "three"}, {"raids", Json()},   {"difficulty", 3},           {"difficulty", -1},
                                                          {"difficulty", "Fair"}, {"pack", 5},     {"pack", Json::object()},    {"packThen", "gone"},
                                                          {"pack", {{"at", {1, 2}}, {"things", Json::array()}, {"raid", 1}}}};
    for (const auto& [key, value] : wrong) {
        CAPTURE(key);
        CAPTURE(value.dump());
        Json j = good;
        j[key] = value;
        CHECK(refused(j));
    }
}

TEST_CASE("a home that isn't a list of things is noticed when the file is read, not lost in the next raid") {
    Json j = full().toJson();
    j["home"] = "everything I own";
    RaidProfile p;
    if (!RaidProfile::fromJson(j, p)) return; // refused: the file stays beside the next one
    StandInPack pack;
    p.finish({});
    CHECK(p.home != Json::array()); // else what was there is gone without a word
}

TEST_CASE("a save that can't be written says so") {
    TempDir dir;
    fs::create_directories(dir.path);
    const fs::path file = dir.path / "not_a_folder";
    std::ofstream(file) << "x";
    SaveSystem saves((file / "saves").string());
    std::string error;
    CHECK_FALSE(RaidStore(saves).write(full(), &error));
    CHECK(error.rfind("Not saved: ", 0) == 0);
    CHECK(error.size() > std::string("Not saved: ").size());
}

// --- Undo -------------------------------------------------------------------------------------

TEST_CASE("undoing a raid gives back what you set out with and the pack that lay there") {
    RaidProfile p;
    p.raids = 4;
    p.home = things({{"medicine", 1, From::Found, false}}); // left at home
    p.pack = LostPack{{2, 7, 5}, things({{"halyard", 1, From::Own, false}}), 4};
    StandInPack pack;
    REQUIRE(pack.load(things({{"scupper", 1, From::Own, false}, {"bandage", 3, From::Own, false}})));
    const std::optional<LostPack> there = p.begin(pack);
    REQUIRE(there);
    CHECK_FALSE(p.pack);
    pack.add(there->things); // fetched, one bandage used, something found
    pack.useUp("bandage");
    pack.put({"gun_coil", 1, From::Found, false});
    p.raid = "nothing that can be read";

    p.undo(pack);
    CHECK_FALSE(p.inRaid());
    CHECK(p.raids == 4);
    CHECK(pack.items().empty());
    REQUIRE(pack.load(p.home));
    CHECK(pack.count("medicine") == 1);
    CHECK(pack.count("scupper") == 1);
    CHECK(pack.count("bandage") == 3);
    CHECK(pack.count("gun_coil") == 0);
    CHECK(pack.count("halyard") == 0); // in the pack out there, not twice
    REQUIRE(p.pack);
    CHECK(p.pack->at == vec3(2, 7, 5));
    CHECK(p.pack->raid == 4);
}

TEST_CASE("undoing a raid begun with the free kit brings no free kit home") {
    RaidProfile p;
    StandInPack pack;
    pack.put({"bodkin", 1, From::Free, false});
    p.begin(pack);
    p.undo(pack);
    CHECK(p.raids == 0);
    CHECK_FALSE(p.pack);
    REQUIRE(pack.load(p.home));
    CHECK(pack.items().empty());
}

// --- Real robots ------------------------------------------------------------------------------

namespace {
struct Restored {
    Fight f;
    std::unique_ptr<Robot> robot;
    bool gone = false, ok = false;
    explicit Restored(const Json& j) { ok = restoreRobot(f.ctx, Json::parse(j.dump()), f.yard.pen, f.yard.penRoute, robot, gone); }
};
} // namespace

TEST_CASE("a real Drover keeps its kind, its place and its heading") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, f.yard.penRoute[0], 0.0f, f.yard.pen, f.yard.penRoute);
    f.run(7.3f); // somewhere on its round
    REQUIRE(flat(d.position(), f.yard.penRoute[0]) > 2.0f);
    Restored r(saveRobot(d));
    REQUIRE(r.ok);
    CHECK_FALSE(r.gone);
    REQUIRE(r.robot);
    CHECK(r.robot->kind() == RobotKind::Drover);
    CHECK(glm::length(r.robot->position() - d.position()) < 0.01f);
    CHECK(std::abs(std::remainder(r.robot->yaw() - d.yaw(), math::kTau)) < 1.0e-4f);
    // And it goes on with a round.
    const vec3 from = r.robot->position();
    r.f.robots.push_back(std::move(r.robot));
    CHECK(r.f.until([&] { return flat(r.f.robots[0]->position(), from) > 4.0f; }, 30.0f) > 0.0f);
}

TEST_CASE("a real Drover does not keep its health, its broken parts or its mood yet, only the file does") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    f.run(0.5f);
    const auto broken = [](const Robot& r) { return std::count_if(r.body().parts.begin(), r.body().parts.end(), [](const BodyPart& p) { return p.broken; }); };
    size_t wheel = 0;
    while (wheel < d.body().parts.size() && d.body().parts[wheel].name.find("heel") == std::string::npos) ++wheel;
    REQUIRE(wheel < d.body().parts.size());
    f.hit(d, d.body().parts[wheel].name.c_str(), 75.0f);
    f.run(0.5f);
    REQUIRE(broken(d) == 1);
    REQUIRE(d.mood() != Mood::Working);
    REQUIRE_FALSE(d.dead());

    const Json j = saveRobot(d);
    CHECK(j["core"].get<float>() == d.body().core);
    CHECK(j["mood"].get<int>() == static_cast<int>(d.mood()));
    CHECK(j["parts"][wheel]["broken"].get<bool>());

    Restored r(j);
    REQUIRE(r.robot);
    CHECK(broken(*r.robot) == 0);
    CHECK(r.robot->body().core > d.body().core);
    CHECK(r.robot->mood() == Mood::Working);
    CHECK(r.robot->notice() == 0.0f);
}

TEST_CASE("a real Drover that was dead stays away, and a damaged one is refused") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    f.run(0.2f);
    const Json alive = saveRobot(d);
    for (int i = 0; i < 200 && !d.dead(); ++i) f.hit(d, d.body().parts[static_cast<size_t>(i) % d.body().parts.size()].name.c_str(), 100.0f);
    REQUIRE(d.dead());
    Restored r(saveRobot(d));
    CHECK(r.ok);
    CHECK(r.gone);
    CHECK_FALSE(r.robot);

    for (const char* key : {"kind", "position", "yaw", "dead"}) {
        CAPTURE(key);
        Json j = alive;
        j[key] = "?";
        Restored bad(j);
        CHECK_FALSE(bad.ok);
        CHECK_FALSE(bad.robot);
    }
}
