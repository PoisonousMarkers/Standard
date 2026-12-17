// Save games for idle games: full-precision and structured globals (double, big, tables),
// big numbers in script `self` data, the Luau slot API (save.save / load / exists /
// delete / timestamp / info / list), globals restored before onLoad, data-only saves that
// survive a rebuilt scene, and timestamps from the (offsettable) wall clock.
#include <doctest/doctest.h>
#include "app/Scene.h"
#include "assets/Assets.h"
#include "core/WallClock.h"
#include "save/SaveGame.h"
#include "save/SaveSystem.h"
#include "scripting/ScriptEngine.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct TempDir {
    fs::path dir;
    TempDir() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_savedata_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++));
        fs::create_directories(dir / "scripts");
        assets::setRoot(dir.string());
    }
    ~TempDir() {
        assets::setRoot("");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string script(const std::string& file, const std::string& text) const {
        std::ofstream(dir / "scripts" / file, std::ios::binary) << text;
        return "scripts/" + file;
    }
    std::string saves() const { return (dir / "saves").string(); }
};

// A scene built by code: `fillers` plain entities first (so the scripted one gets a
// different id in each build), then "Game" with the script, then `extras` props.
struct Built : Scene {
    Entity game = kNullEntity;
    std::vector<Entity> props;
    int loads = 0;
    Built(const std::string& script, int fillers, int extras) {
        for (int i = 0; i < fillers; ++i) world().create("Filler" + std::to_string(i));
        game = world().create("Game");
        world().add<Script>(game, Script{script});
        for (int i = 0; i < extras; ++i) props.push_back(world().create("Prop" + std::to_string(i)));
    }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            scriptFixedUpdate(kDt);
            scriptUpdate(kDt);
            scriptCollectDestroyed();
            world().flushDestroyed();
        }
    }
    void onSave(SaveData& data) override { data.game["cpp"] = 41; }
    void onLoad(const SaveData& data) override { loads += data.game.value("cpp", 0) == 41 ? 1 : 100; }
};

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

const char* kIdleScript = R"(
local G = {}
function G.start(self)
    self.glow = big("1.5e400")
    self.state = {owned = {match_pot = 3, candle_shelf = 0}, upgrades = {"wick", "oil"},
                  best = big("2e500"), playTime = 12.345678901234567, notation = "sci"}
    self.entity:setName("Game")
end
function G.fixedUpdate(self, dt) self.glow = self.glow * 2 end
function G.onLoad(self)
    local s = self.state
    local ok = big.isbig(self.glow) and big.isbig(s.best) and big.eq(s.best, big("2e500"))
        and s.owned.match_pot == 3 and s.owned.candle_shelf == 0 and s.upgrades[2] == "oil"
        and s.playTime == 12.345678901234567 and s.notation == "sci"
        and save.get("marker") == "from the save"   -- globals are restored before onLoad
    self.entity:setName("loaded " .. tostring(ok) .. " " .. fmt.number(self.glow, "sci"))
end
return G
)";
} // namespace

TEST_SUITE("save games: idle game data") {

TEST_CASE("save.set keeps full double precision and takes big and nested tables") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.scripts().setSaveSystem(&saves);
    const char* checks = R"(
assert(save.get("pi") == math.pi)
assert(save.get("third") == 1 / 3)
assert(save.get("whole") == 7 and save.get("large") == 2^40 and save.get("neg") == -0.1)
assert(big.isbig(save.get("glow")) and big.eq(save.get("glow"), big("1.5e400")))
local owned = save.get("owned")
assert(owned.match_pot == 3 and owned.lantern_row == 12)
local ups = save.get("ups")
assert(#ups == 3 and ups[1] == "wick" and ups[3] == "lens")
local st = save.get("stats")
assert(big.eq(st.best, big("2e500")) and st.list[2] == 2.5 and st.list[3] == "x" and st.list[4] == true)
assert(st.list[5] == vec3(1, 2, 3))
)";
    REQUIRE(level.scripts().run(R"(
save.set("pi", math.pi)
save.set("third", 1 / 3)
save.set("whole", 7)
save.set("large", 2^40)
save.set("neg", -0.1)
save.set("glow", big("1.5e400"))
save.set("owned", {match_pot = 3, lantern_row = 12})
save.set("ups", {"wick", "oil", "lens"})
save.set("stats", {best = big("2e500"), list = {1, 2.5, "x", true, vec3(1, 2, 3)}})
)"));
    REQUIRE(level.scripts().run(checks));
    CHECK(saves.globals().getDouble("pi") == 3.141592653589793);
    CHECK(saves.globals().getBig("glow").exponent() == 400.0);
    CHECK(saves.globals().getInt("whole") == 7);

    REQUIRE(saves.save("slot1", level));
    const std::string text = readFile(saves.pathOf("slot1"));
    CHECK(text.find("\"double\"") != std::string::npos);
    CHECK(text.find("\"big\":\"1.5e400\"") != std::string::npos);
    saves.globals().clear();
    REQUIRE(saves.load("slot1", level));
    CHECK(level.scripts().run(checks));
    CHECK(level.scripts().errorCount() == 0);
}

TEST_CASE("old saves with float and int globals still load, and numbers convert") {
    SaveGlobals g;
    REQUIRE(g.fromJson(Json::parse(R"({"hp": {"float": 0.75}, "coins": {"int": 12}, "x": {"double": 0.1},
                                         "glow": {"big": "1e400"}, "t": {"data": {"a": [1, 2]}}})")));
    CHECK(g.getFloat("hp") == 0.75f);
    CHECK(g.getDouble("hp") == 0.75);
    CHECK(g.getDouble("coins") == 12.0);
    CHECK(g.getBig("coins") == BigNum(12));
    CHECK(g.getDouble("x") == 0.1);
    CHECK(g.getInt("x") == 0);
    CHECK(g.getBig("glow").exponent() == 400.0);
    CHECK(std::isinf(g.getDouble("glow")));
    CHECK(g.getData("t")["a"][1] == 2);
    CHECK(g.getData("missing").is_null());
    g.setDouble("forever", std::numeric_limits<double>::infinity()); // JSON has no inf: written as text
    SaveGlobals back;
    REQUIRE(back.fromJson(Json::parse(g.toJson().dump())));
    CHECK(std::holds_alternative<double>(*back.find("forever")));
    CHECK(std::isinf(back.getDouble("forever")));
    CHECK(back.size() == g.size());
    CHECK(back.getDouble("x") == 0.1);
    CHECK(back.getBig("glow") == g.getBig("glow"));
}

TEST_CASE("script self fields holding big and nested tables survive a save and load") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    const std::string path = tmp.script("idle.luau", kIdleScript);
    Built level(path, 0, 2);
    level.scripts().setSaveSystem(&saves);
    level.step(3); // glow = 1.5e400 * 2^3
    saves.globals().setString("marker", "from the save");
    REQUIRE(saves.save("slot", level));
    saves.globals().setString("marker", "changed since");
    level.step(5);
    REQUIRE(saves.load("slot", level));
    CHECK(level.world().get<Name>(level.game).value == "loaded true 1.20e401");
    CHECK(saves.globals().getString("marker") == "from the save");
    CHECK(level.loads == 1);
    CHECK(level.scripts().errorCount() == 0);
}

TEST_CASE("the Luau slot API: save, exists, timestamp, info, list, load, delete") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    const std::string path = tmp.script("idle.luau", kIdleScript);
    Built level(path, 0, 0);
    level.scripts().setSaveSystem(&saves);
    level.step(1);
    REQUIRE(level.scripts().run(R"(
assert(save.exists("main") == false and save.timestamp("main") == nil and save.info("main") == nil)
assert(save.load("main") == false)       -- nothing to load: nothing happens
save.set("marker", "from the save")
assert(save.save("main", "Night 3") == true)
)"));
    CHECK(saves.hasRequests());
    saves.processRequests(level); // what the Application does at the end of the frame
    REQUIRE(saves.exists("main"));
    REQUIRE(level.scripts().run(R"(
assert(save.exists("main"))
local t = save.timestamp("main")
assert(math.abs(t - os.time()) <= 2)
local info = save.info("main")
assert(info.summary == "Night 3" and info.slot == "main" and info.dataOnly == false)
local list = save.list()
assert(#list == 1 and list[1].slot == "main")
save.set("marker", "changed since")
assert(save.load("main") == true)
)"));
    saves.processRequests(level);
    CHECK(level.world().get<Name>(level.game).value.rfind("loaded true", 0) == 0);
    CHECK(level.scripts().run(R"(
assert(save.delete("main") == true and save.exists("main") == false and save.delete("main") == false)
)"));
    CHECK_FALSE(level.scripts().run("save.save('../evil')"));
    CHECK_FALSE(level.scripts().run("save.exists('a b')"));
    CHECK(level.scripts().errorCount() == 2);
}

TEST_CASE("a data-only save loads into a scene that was built differently") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    const std::string path = tmp.script("idle.luau", kIdleScript);
    Entity oldId = kNullEntity;
    {
        Built v1(path, 0, 3); // version 1 of the game: Game is the first entity
        v1.scripts().setSaveSystem(&saves);
        oldId = v1.game;
        v1.step(3);
        saves.globals().setString("marker", "from the save");
        REQUIRE(v1.scripts().run("save.save('slot', 'v1', {world = false})"));
        saves.processRequests(v1);
    }
    SaveMeta meta;
    REQUIRE(saves.readMeta("slot", meta));
    CHECK(meta.dataOnly);
    CHECK(readFile(saves.pathOf("slot")).find("\"entities\"") == std::string::npos);

    // Version 2 builds more entities first: Game gets another id, and props differ.
    Built v2(path, 4, 1);
    v2.scripts().setSaveSystem(&saves);
    CHECK(v2.game != oldId);
    v2.step(1);
    saves.globals().setString("marker", "changed since");
    REQUIRE(saves.load("slot", v2));
    CHECK(v2.world().get<Name>(v2.game).value == "loaded true 1.20e401");
    CHECK(v2.loads == 1);
    CHECK(v2.world().valid(v2.props[0])); // the world is left alone
    CHECK(v2.world().get<Name>(v2.props[0]).value == "Prop0");
    CHECK(v2.world().valid(static_cast<Entity>(0))); // Filler0 still there
    CHECK(v2.scripts().errorCount() == 0);
    // The C++ API makes the same kind of save.
    REQUIRE(saves.save("slot2", v2, "", {.world = false}));
    REQUIRE(saves.readMeta("slot2", meta));
    CHECK(meta.dataOnly);
}

TEST_CASE("save timestamps follow the wall clock, which tests can move") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    const i64 now = wallClockSeconds();
    setWallClockOffset(8 * 3600.0);
    REQUIRE(saves.save("later", level));
    setWallClockOffset(0.0);
    SaveMeta meta;
    REQUIRE(saves.readMeta("later", meta));
    CHECK(meta.timestamp - now >= 8 * 3600 - 2);
    CHECK(meta.timestamp - now <= 8 * 3600 + 2);
}

TEST_CASE("a pending load is dropped at quit, a pending save is not") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    REQUIRE(saves.save("a", level));
    saves.requestSave("b");
    saves.requestLoad("a");
    saves.cancelLoadRequest();
    CHECK(saves.hasRequests());
    saves.processRequests(level);
    CHECK(saves.exists("b"));
    CHECK(saves.lastMessage() == "Saved b");
}

} // TEST_SUITE
