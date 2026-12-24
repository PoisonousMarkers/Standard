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
#include "ui/UiContext.h"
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

TEST_CASE("a data-only load keeps the running scripts: no start again, self kept, onLoad for matched ones") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    const std::string counter = tmp.script("counter.luau", R"(
local C = {}
function C.start(self)
    self.value = 0
    self.greet = function() return "kept" end   -- not saved: must survive a data-only load
    self.handle = self.entity                    -- saved and written back
end
function C.fixedUpdate(self, dt) self.value += 1 end
function C.onLoad(self) self.entity:setName("loaded " .. self.value .. " " .. self.greet()) end
return C
)");
    const std::string other = tmp.script("other.luau", R"(
local O = {}
function O.start(self) self.entity:setName(self.entity:name() .. "+") end
return O
)");
    Built level(counter, 0, 0);
    const Entity bystander = level.world().create("Other");
    level.world().add<Script>(bystander, Script{other});
    level.scripts().setSaveSystem(&saves);
    level.step(3); // value 3
    REQUIRE(saves.save("slot", level, "", {.world = false}));
    level.step(2); // value 5
    REQUIRE(saves.load("slot", level));
    CHECK(level.world().get<Name>(level.game).value == "loaded 3 kept");
    CHECK(level.world().get<Name>(bystander).value == "Other+"); // start did not run again
    level.step(1);
    CHECK(level.world().get<Name>(bystander).value == "Other+");
    CHECK(level.scripts().errorCount() == 0);
    CHECK(level.scripts().instanceCount() == 2);
}

TEST_CASE("a data-only load can fall back to entity id 0") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    const std::string path = tmp.script("idle.luau", kIdleScript);
    {
        Built v1(path, 0, 0); // Game is entity 0
        REQUIRE(entt::to_integral(v1.game) == 0);
        v1.scripts().setSaveSystem(&saves);
        v1.step(3);
        saves.globals().setString("marker", "from the save");
        REQUIRE(saves.save("slot", v1, "", {.world = false}));
    }
    // Two entities named "Game" with the script: the name is ambiguous, the id decides.
    Built v2(path, 0, 0);
    const Entity twin = v2.world().create("Game");
    v2.world().add<Script>(twin, Script{path});
    v2.scripts().setSaveSystem(&saves);
    v2.step(1);
    REQUIRE(saves.load("slot", v2));
    CHECK(v2.world().get<Name>(v2.game).value == "loaded true 1.20e401");
    CHECK(v2.world().get<Name>(twin).value == "Game");
}

TEST_CASE("a data-only restore that fails changes nothing, not even Scene::onLoad") {
    TempDir tmp;
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.step(1);
    SaveData data;
    data.meta.dataOnly = true;
    data.world = Json::parse(R"({"scripts": {"0": {"x": 1}}, "scriptKeys": {"0": {"name": 5}}})");
    const SaveResult r = restoreScene(level, data);
    CHECK_FALSE(r.ok());
    CHECK(level.loads == 0);
}

TEST_CASE("save.load reports a damaged slot; every save keeps a backup that restoreBackup puts back") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.scripts().setSaveSystem(&saves);
    level.step(1);
    saves.globals().setInt("coins", 1);
    REQUIRE(saves.save("main", level));
    CHECK_FALSE(saves.hasBackup("main")); // nothing before the first save
    saves.globals().setInt("coins", 2);
    REQUIRE(saves.save("main", level));
    REQUIRE(saves.hasBackup("main"));
    REQUIRE(level.scripts().run(R"(
local g = save.peek("main")
assert(g.coins == 2)
local none, why = save.peek("nothing")
assert(none == nil and string.find(why, "no save"))
)"));
    // The file gets damaged (disk, crash of another tool, a hand edit).
    std::ofstream(saves.pathOf("main"), std::ios::binary | std::ios::trunc) << "{\"format\": \"standard.sa";
    REQUIRE(level.scripts().run(R"(
local ok, why = save.load("main")
assert(ok == false and type(why) == "string" and #why > 0)
assert(save.peek("main") == nil)
local ok2, why2 = save.load("nothing")
assert(ok2 == false and string.find(why2, "no save"))
)"));
    CHECK_FALSE(saves.hasRequests()); // nothing was requested
    // Saving over it keeps the damaged file aside and leaves the good backup alone.
    saves.globals().setInt("coins", 3);
    REQUIRE(saves.save("main", level));
    CHECK(fs::exists(saves.pathOf("main") + ".corrupt"));
    REQUIRE(saves.hasBackup("main"));
    std::ofstream(saves.pathOf("main"), std::ios::binary | std::ios::trunc) << "garbage";
    REQUIRE(level.scripts().run(R"(
assert(save.restoreBackup("main") == true)
assert(save.peek("main").coins == 1)    -- the last readable file before the damage
local ok, why = save.restoreBackup("nothing")
assert(ok == false and string.find(why, "no backup"))
assert(save.load("main") == true)
)"));
    CHECK(level.scripts().errorCount() == 0);
    CHECK(saves.remove("main"));
    CHECK_FALSE(saves.hasBackup("main"));
    CHECK_FALSE(fs::exists(saves.pathOf("main") + ".corrupt"));
}

TEST_CASE("a save that can't be written leaves the slot and its backup as they were") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.step(1);
    for (int coins : {1, 2}) {
        saves.globals().setInt("coins", coins);
        REQUIRE(saves.save("main", level));
    }
    const auto coinsIn = [&](const char* slot) {
        SaveData data;
        REQUIRE(saves.read(slot, data));
        return data.globals.getInt("coins");
    };
    // A folder where the temporary file goes: the write fails, like on a full disk.
    const fs::path temp = saves.pathOf("main") + ".tmp";
    fs::create_directories(temp / "in the way");
    saves.globals().setInt("coins", 3);
    CHECK_FALSE(saves.save("main", level));
    fs::remove_all(temp);
    CHECK(coinsIn("main") == 2);
    REQUIRE(saves.restoreBackup("main"));
    CHECK(coinsIn("main") == 1);
    // A damaged backup never replaces a save.
    std::ofstream(saves.pathOf("main") + ".bak", std::ios::binary | std::ios::trunc) << "garbage";
    CHECK_FALSE(saves.restoreBackup("main"));
    CHECK(coinsIn("main") == 1);
}

TEST_CASE("every slot requested in a frame is saved, the last request per slot") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    saves.requestSave("a", "first");
    saves.requestSave("b", "other");
    saves.requestSave("a", "second");
    saves.processRequests(level);
    CHECK_FALSE(saves.hasRequests());
    SaveMeta meta;
    REQUIRE(saves.readMeta("a", meta));
    CHECK(meta.summary == "second");
    REQUIRE(saves.readMeta("b", meta));
    CHECK(meta.summary == "other");
}

TEST_CASE("a table with holes and names keeps every value, and strings keep their zero bytes") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.scripts().setSaveSystem(&saves);
    REQUIRE(level.scripts().run(R"(
local t = {10, 20, 30}
t[2] = nil
t.name = "x"
save.set("t", t)
save.set("raw", "a\0b")
save.set("keys", {["k\0y"] = 1})
)"));
    REQUIRE(saves.save("main", level));
    REQUIRE(saves.load("main", level));
    REQUIRE(level.scripts().run(R"(
local t = save.get("t")
assert(t[1] == 10 and t[2] == nil and t[3] == 30 and t.name == "x")
assert(save.get("raw") == "a\0b")
assert(save.get("keys")["k\0y"] == 1)
)"));
    CHECK(level.scripts().errorCount() == 0);
}

TEST_CASE("a save nested absurdly deep is refused, not a crash") {
    SaveData data;
    const std::string deep = "{\"globals\":{\"x\":" + std::string(200000, '[') + std::string(200000, ']') + "}}";
    const SaveResult r = saveDataFromString(deep, data);
    CHECK_FALSE(r);
    CHECK(r.error.find("deep") != std::string::npos);
}

TEST_CASE("an extreme clock offset still gives a whole number of seconds") {
    setWallClockOffset(1e300);
    CHECK(wallClockSeconds() > 0);
    setWallClockOffset(-1e300);
    CHECK(wallClockSeconds() < 0);
    setWallClockOffset(0.0);
}

TEST_CASE("destroy hooks may use the UI while the scene goes away") {
    TempDir tmp;
    const std::string script = tmp.script("bye.luau", R"(
local S = {}
function S.start(self) ui.label{id = "hud", text = "hi"} end
function S.destroy(self)
    local hud = ui.find("hud")
    if hud then hud:setText("bye") end
end
return S
)");
    Built level(script, 0, 0);
    level.scripts().setUi(&level.ui());
    level.step(1);
    REQUIRE(level.ui().find("hud"));
}

TEST_CASE("thumbnails: per save option, and none at all while the app quits") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.scripts().setSaveSystem(&saves);
    std::vector<std::string> shots;
    saves.setThumbnailWriter([&shots](const std::string& png) { shots.push_back(png); });
    SaveMeta meta;
    REQUIRE(saves.save("a", level));
    REQUIRE(saves.readMeta("a", meta));
    CHECK(meta.thumbnail == "a.png");
    CHECK(shots.size() == 1);
    REQUIRE(level.scripts().run("save.save('auto', 'tick', {world = false, thumbnail = false})"));
    saves.processRequests(level);
    REQUIRE(saves.readMeta("auto", meta));
    CHECK(meta.thumbnail.empty());
    CHECK(shots.size() == 1);
    saves.setThumbnailsEnabled(false); // what the Application does for saves made at quit
    REQUIRE(saves.save("b", level));
    REQUIRE(saves.readMeta("b", meta));
    CHECK(meta.thumbnail.empty());
    CHECK(shots.size() == 1);
}

TEST_CASE("save globals: -0, inf and NaN inside tables, and unknown double text") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Built level(tmp.script("noop.luau", "return {}\n"), 0, 0);
    level.scripts().setSaveSystem(&saves);
    const char* checks = R"(
local z = save.get("negzero")
assert(z == 0 and 1 / z == -math.huge)
local t = save.get("t")
assert(#t == 5 and t[1] == 1 and t[2] == math.huge and t[3] == 3 and t[4] == -math.huge and t[5] ~= t[5])
assert(save.get("m").best == math.huge)
)";
    REQUIRE(level.scripts().run(R"(
save.set("negzero", -0.0)
save.set("t", {1, math.huge, 3, -math.huge, 0/0})
save.set("m", {best = math.huge})
)"));
    REQUIRE(level.scripts().run(checks));
    REQUIRE(saves.save("s", level));
    saves.globals().clear();
    REQUIRE(saves.load("s", level));
    CHECK(level.scripts().run(checks));
    CHECK(level.scripts().errorCount() == 0);
    CHECK(std::holds_alternative<double>(*saves.globals().find("negzero")));

    SaveGlobals g;
    REQUIRE(g.fromJson(Json::parse(R"({"a": {"double": "banana"}, "b": {"double": "nan"}, "c": {"double": "-inf"}})")));
    CHECK_FALSE(g.has("a")); // skipped with a warning, not read as NaN
    CHECK(std::isnan(g.getDouble("b")));
    CHECK(g.getDouble("c") == -std::numeric_limits<double>::infinity());
}

TEST_CASE("script self fields holding math.huge survive a save and load") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    const std::string path = tmp.script("huge.luau", R"(
local H = {}
function H.start(self) self.best = math.huge; self.list = {1, -math.huge, 3} end
function H.onLoad(self)
    self.entity:setName(tostring(self.best == math.huge and #self.list == 3 and self.list[2] == -math.huge))
end
return H
)");
    Built level(path, 0, 0);
    level.scripts().setSaveSystem(&saves);
    level.step(1);
    REQUIRE(saves.save("s", level));
    REQUIRE(saves.load("s", level));
    CHECK(level.world().get<Name>(level.game).value == "true");
}

} // TEST_SUITE
