// Script libraries for whole games (LAMPLIT stress test): big numbers, fmt, data.load,
// require, lights from Luau, app.quit / onQuit, script.setBudget, the wall clock, and the
// renderer's light prioritisation. No window or GPU.
#include <doctest/doctest.h>
#include "assets/AssetWatcher.h"
#include "assets/Assets.h"
#include "core/WallClock.h"
#include "physics/PhysicsWorld.h"
#include "render/Renderer.h"
#include "scene/Components.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct Fixture {
    fs::path dir;
    World world;
    PhysicsWorld physics{world};
    AssetWatcher watcher;
    ScriptEngine scripts{world, physics};

    Fixture() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_scriptgame_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++));
        fs::create_directories(dir / "scripts");
        fs::create_directories(dir / "data");
        assets::setRoot(dir.string());
        scripts.setAssetWatcher(&watcher);
    }
    ~Fixture() {
        assets::setRoot("");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string write(const std::string& rel, const std::string& text) const {
        std::ofstream(dir / rel, std::ios::binary) << text;
        return rel;
    }
    void rewrite(const std::string& rel, const std::string& text, int bumpSeconds) {
        const fs::path full = dir / write(rel, text);
        fs::last_write_time(full, fs::last_write_time(full) + std::chrono::seconds(bumpSeconds));
        watcher.poll();
    }
    Entity spawn(const std::string& name, const std::string& script) {
        Entity e = world.create(name);
        world.add<Script>(e, Script{script});
        return e;
    }
    void frame() {
        scripts.fixedUpdate(kDt);
        scripts.update(kDt);
        scripts.collectDestroyed();
        world.flushDestroyed();
    }
    bool run(const std::string& code) { return scripts.run(code); }
};

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
} // namespace

TEST_SUITE("scripting: game libraries") {

TEST_CASE("big: construction, operators with numbers on either side, methods") {
    Fixture f;
    CHECK(f.run(R"(
local a = big("1e450")
assert(typeof(a) == "big" and big.isbig(a) and not big.isbig(5))
assert(a:exponent() == 450 and a:mantissa() == 1)
local b = big.new(15, 449)                     -- 1.5e450
assert(big.eq(b, big("1.5e450")))
assert(big.eq(a + b, big("2.5e450")))
assert(big.eq(b - a, big("5e449")))
assert(big.eq(a * 2, big("2e450")) and big.eq(2 * a, big("2e450")))
assert(big.eq(a / 4, big("2.5e449")) and big.eq(1 / big(4), big(0.25)))
assert(big.eq(-a, big("-1e450")))
assert(big.eq(big(2) ^ 10, 1024) and big.eq(2 ^ big(10), 1024))
assert(math.abs((big("1e900") ^ 0.5):log10() - 450) < 1e-9)
assert(big.eq(big(7) // 2, 3))
assert(a == big("1e450") and a ~= b)            -- __eq between two bigs
assert(a < b and a <= b and b > a and not (b < a))
assert(big.lt(1, a) and big.gt(a, 1e300) and big.ge(a, a) and big.le(5, 5) and big.eq(3, big(3)))
assert(big(1234) + 1 == big(1235))              -- plain range is exact double maths
assert(big(2.7):floor() == big(2) and big(2.2):ceil() == big(3) and big(-3):abs() == big(3))
assert(big(42):tonumber() == 42 and a:tonumber() == math.huge)
assert(big(0.5):log10() == math.log10(0.5))
assert(tostring(a) == "1e450" and a:tostring() == "1e450" and tostring(big(12.5)) == "12.5")
assert("x" .. big(3) == "x3" and big("2e500") .. "!" == "2e500!")
assert(big.eq(big.max(a, b), b) and big.eq(big.min(a, 7), 7))
assert(big.eq(big.pow(10, 400), big("1e400")) and math.abs(big.log10(a) - 450) < 1e-12)
assert(big.zero == big(0) and big.one == big(1) and big.eq(big.zero, 0))
assert(big.eq(big({m = 2.5, e = 400}), big("2.5e400")))  -- a {m, e} table from an older save
assert(big(5) ~= 5)                             -- Luau never calls __eq for a big and a number
local ok = pcall(function() return big(1) < 2 end)
assert(not ok)                                  -- nor __lt: use big.lt for mixed comparisons
)"));
    CHECK(f.scripts.errorCount() == 0);
    CHECK_FALSE(f.run("local x = big(1) / 0"));
    CHECK(contains(f.scripts.lastError(), "division by zero"));
    CHECK_FALSE(f.run("local x = big('12abc')"));
    CHECK(contains(f.scripts.lastError(), "12abc"));
    CHECK_FALSE(f.run("local x = big(-8) ^ 0.5"));
    CHECK_FALSE(f.run("local x = big({})"));
}

TEST_CASE("big: geometric prices for buy x1 / x10 / max past 1e308") {
    Fixture f;
    CHECK(f.run(R"(
local sum, c = big(0), big(10)
for _ = 1, 25 do sum = sum + c; c = c * 1.07 end
local s = big.sumGeometric(10, 1.07, 25)
assert(big.le((s - sum):abs(), sum * 1e-12))
assert(big.maxAffordable(sum, 10, 1.07) == 25)
assert(big.maxAffordable(sum - 1, 10, 1.07) == 24)
assert(big.eq(big.sumGeometric(10, 1.07, 1), 10))
-- base and budget far past 1e308, n ~ 1e5
local base = big("1e320")
local cost = big.sumGeometric(base, 1.0711, 100000)
local n = big.maxAffordable(cost, base, 1.0711)
assert(n >= 99999 and n <= 100000)
assert(big.le(big.sumGeometric(base, 1.0711, n), cost))
assert(big.gt(big.sumGeometric(base, 1.0711, n + 1), cost))
assert(big.maxAffordable(big("1e5000"), base, 1.0711) > 100000)
)"));
    CHECK_FALSE(f.run("big.sumGeometric(1, 0, 5)"));
    CHECK_FALSE(f.run("big.maxAffordable(1, 0, 1.1)"));
}

TEST_CASE("fmt.number and fmt.duration") {
    Fixture f;
    CHECK(f.run(R"(
assert(fmt.number(0) == "0")
assert(fmt.number(1234) == "1,234")
assert(fmt.number(1.5) == "1.5")
assert(fmt.number(1.5e6) == "1.50M")
assert(fmt.number(big("1.5e400"), "sci") == "1.50e400")
assert(fmt.number(big("2.5e37"), "short") == "25.00aa")
assert(fmt.number(big("1.2e400"), "eng") == "12.00e399")
assert(fmt.number(1.5e6, "short", 0) == "2M")
assert(fmt.number("2e9") == "2.00B")
assert(fmt.duration(3 * 3600 + 12 * 60) == "3h 12m" and fmt.duration(14 * 3600) == "14h")
assert(fmt.duration(45) == "45s" and fmt.duration(2 * 86400 + 4 * 3600) == "2d 4h")
)"));
    CHECK_FALSE(f.run("fmt.number(5, 'roman')"));
}

TEST_CASE("data.load reads JSON from the assets folder, sandboxed") {
    Fixture f;
    f.write("data/balance.json", R"({
  // comments are allowed
  "name": "Lamplit", "on": true, "off": false, "huge": 1e100, "cost": "1e320",
  "list": [10, 20, 30], "nested": {"deep": [{"id": "match_pot", "ratio": 1.0711}]},
  "nothing": null
})");
    CHECK(f.run(R"(
local b = data.load("data/balance.json")
assert(b.name == "Lamplit" and b.on == true and b.off == false and b.huge == 1e100)
assert(#b.list == 3 and b.list[1] == 10 and b.list[3] == 30)
assert(b.nested.deep[1].id == "match_pot" and b.nested.deep[1].ratio == 1.0711)
assert(b.nothing == nil)
assert(big.eq(big(b.cost), big("1e320")))
local j = data.decode('{"a": [1, 2.5e3, "x\\n\\u00e9"], "b": true, "c": {"d": null, "e": -0.5}}')
assert(j.a[2] == 2500 and j.a[3] == "x\né" and j.b == true and j.c.e == -0.5)
local text = data.encode({glow = big("1.5e400"), owned = {3, 1}, name = "x"})
local back = data.decode(text)
assert(big.isbig(back.glow) and big.eq(back.glow, big("1.5e400")) and back.owned[2] == 1 and back.name == "x")
)"));
    CHECK(f.scripts.errorCount() == 0);
    for (const char* bad : {"data.load('/etc/passwd')", "data.load('../secret.json')", "data.load('data/../../x.json')",
                            "data.load('C:/x.json')", "data.load('data/missing.json')", "data.decode('{oops')"}) {
        CAPTURE(bad);
        CHECK_FALSE(f.run(bad));
    }
}

TEST_CASE("require: cached per engine, cycle-safe, errors reported, sandboxed") {
    Fixture f;
    f.write("scripts/econ.luau", R"(
local Econ = {}
Econ.loads = (Econ.loads or 0) + 1
function Econ.double(x) return x * 2 end
return Econ
)");
    f.write("scripts/a.luau", "local b = require('scripts/b')\nreturn {name = 'a'}\n");
    f.write("scripts/b.luau", "local a = require('scripts/a')\nreturn {name = 'b'}\n");
    f.write("scripts/bad.luau", "error('boom in bad')\n");
    f.write("scripts/nothing.luau", "local x = 1\n");
    CHECK(f.run(R"(
local e1 = require("scripts/econ.luau")
local e2 = require("scripts/econ")
assert(e1 == e2 and e1.double(21) == 42)
assert(require("scripts/nothing") == true)
)"));
    CHECK(f.scripts.required("scripts/econ.luau"));
    CHECK_FALSE(f.run("require('scripts/a')"));
    CHECK(contains(f.scripts.lastError(), "cycle"));
    CHECK_FALSE(f.run("require('scripts/bad')"));
    CHECK(contains(f.scripts.lastError(), "scripts/bad.luau"));
    CHECK_FALSE(f.run("require('../outside')"));
    CHECK_FALSE(f.run("require('/abs/path')"));
    CHECK_FALSE(f.run("require('scripts/missing')"));
    // A failed load is not cached: fixing the file makes the next require work.
    f.write("scripts/bad.luau", "return 7\n");
    CHECK(f.run("assert(require('scripts/bad') == 7)"));
}

TEST_CASE("require: a changed dependency reloads the scripts that use it") {
    Fixture f;
    f.write("scripts/rates.luau", "return {speed = 2}\n");
    f.write("scripts/helper.luau", "local R = require('scripts/rates')\nreturn {speed = function() return R.speed end}\n");
    const std::string path = f.write("scripts/user.luau", R"(
local H = require("scripts/helper")
local U = {}
function U.update(self, dt) self.entity:setName("speed " .. H.speed()) end
return U
)");
    Entity e = f.spawn("User", path);
    f.frame();
    CHECK(f.world.get<Name>(e).value == "speed 2");
    f.rewrite("scripts/rates.luau", "return {speed = 5}\n", 3);
    f.frame();
    CHECK(f.world.get<Name>(e).value == "speed 5");
    // A dependency that no longer compiles keeps the old version running.
    f.rewrite("scripts/rates.luau", "return {speed = \n", 6);
    f.frame();
    CHECK(f.world.get<Name>(e).value == "speed 5");
    CHECK_FALSE(f.scripts.failed(e));
}

TEST_CASE("lights and emissive from Luau") {
    Fixture f;
    Entity lamp = f.world.create("Lamp");
    Entity bulb = f.world.create("Bulb");
    f.world.add<MeshRenderer>(bulb, MeshRenderer{});
    CHECK(f.run(R"(
local lamp = world.find("Lamp")
lamp:addLight{color = {1, 0.5, 0.25}, intensity = 3, range = 12}
local l = lamp:light()
assert(l.type == "point" and l.intensity == 3 and l.range == 12 and l.enabled)
assert(lamp:setLight{intensity = 5, color = "#ff0000"})
assert(lamp:setLight{type = "spot", angle = 30, direction = vec3(0, -1, 0), shadows = true})
local bulb = world.find("Bulb")
assert(bulb:setEmissive(vec3(1, 0.8, 0.4), 12))
assert(not lamp:setEmissive({1, 1, 1}))      -- no mesh
assert(not bulb:setLight{intensity = 1})    -- no light
)"));
    REQUIRE(f.world.has<PointLightComponent>(lamp));
    const PointLightComponent& pl = f.world.get<PointLightComponent>(lamp);
    CHECK(pl.intensity == 5.0f);
    CHECK(pl.radius == 12.0f);
    CHECK(pl.color == vec3(1.0f, 0.0f, 0.0f));
    CHECK(pl.spotAngle == 30.0f);
    CHECK(pl.direction == vec3(0.0f, -1.0f, 0.0f));
    CHECK(pl.castShadows);
    const Material& m = f.world.get<MeshRenderer>(bulb).material;
    CHECK(m.emissive == vec3(1.0f, 0.8f, 0.4f));
    CHECK(m.emissiveIntensity == 12.0f);
    CHECK(f.run("assert(world.find('Lamp'):removeLight()) assert(world.find('Lamp'):light() == nil)"));
    CHECK_FALSE(f.world.has<PointLightComponent>(lamp));
    CHECK_FALSE(f.run("world.find('Lamp'):addLight{type = 'area'}"));
    CHECK_FALSE(f.run("world.find('Lamp'):addLight{color = 'blue-ish'}"));
}

TEST_CASE("onQuit(self) runs on every started script") {
    Fixture f;
    const std::string path = f.write("scripts/life.luau", R"(
local L = {}
function L.start(self) self.entity:setName("started") end
function L.onQuit(self) self.entity:setName("quit " .. tostring(self.entity:valid())) end
return L
)");
    Entity e = f.spawn("Life", path);
    Entity later = f.spawn("Later", path); // not started yet when the app quits below? (started by frame)
    f.frame();
    CHECK(f.world.get<Name>(e).value == "started");
    f.world.get<Name>(later).value = "x";
    f.scripts.notifyQuit();
    CHECK(f.world.get<Name>(e).value == "quit true");
    CHECK(f.world.get<Name>(later).value == "quit true");
    CHECK(f.scripts.errorCount() == 0);
    CHECK_FALSE(f.run("script.setBudget(1)")); // only from a script attached to an entity
    CHECK(contains(f.scripts.lastError(), "setBudget"));
}

TEST_CASE("script.setBudget lifts the budget for its own file only, at most 10 s") {
    Fixture f;
    f.scripts.setCallBudget(0.05);
    const std::string slow = f.write("scripts/slow.luau", R"(
local S = {}
function S.start(self)
    script.setBudget(60)             -- clamped to 10 s
    self.budget = script.budget()
    local t = os.clock()
    while os.clock() - t < 0.15 do end
    self.entity:setName("ok " .. self.budget)
end
return S
)");
    const std::string fast = f.write("scripts/fast.luau", R"(
local S = {}
function S.start(self)
    local t = os.clock()
    while os.clock() - t < 0.15 do end
    self.entity:setName("not reached")
end
return S
)");
    Entity a = f.spawn("Slow", slow);
    Entity b = f.spawn("Fast", fast);
    f.frame();
    CHECK(f.world.get<Name>(a).value == "ok 10");
    CHECK_FALSE(f.scripts.failed(a));
    CHECK(f.scripts.failed(b));
    CHECK(f.world.get<Name>(b).value == "Fast");
}

TEST_CASE("app.quit records the exit code and calls the handler") {
    Fixture f;
    CHECK_FALSE(f.scripts.quitRequest().has_value());
    CHECK(f.run("app.quit(2)"));
    REQUIRE(f.scripts.quitRequest().has_value());
    CHECK(*f.scripts.quitRequest() == 2);
    int code = -1;
    f.scripts.setQuitHandler([&](int c) { code = c; });
    CHECK(f.run("app.quit()"));
    CHECK(code == 0);
}

TEST_CASE("the wall clock behind os.time can be offset for tests") {
    Fixture f;
    const i64 before = wallClockSeconds();
    CHECK(std::llabs(before - static_cast<i64>(std::time(nullptr))) <= 2);
    CHECK(f.run(R"(
local t0 = os.time()
time.setWallClockOffset(3 * 3600)
assert(time.wallClockOffset() == 3 * 3600)
local t1 = os.time()
assert(t1 - t0 >= 3 * 3600 - 2 and t1 - t0 <= 3 * 3600 + 2)
assert(math.abs(time.wallClock() - t1) < 2)
assert(os.time({year = 2020, month = 1, day = 1, hour = 0}) > 0)   -- the table form still works
assert(type(os.date("%Y")) == "string")
time.setWallClockOffset(0)
)"));
    CHECK(wallClockOffset() == 0.0);
    setWallClockOffset(100.0);
    CHECK(wallClockSeconds() - before >= 99);
    setWallClockOffset(0.0);
}

TEST_CASE("the renderer keeps the most important lights when there are too many") {
    std::vector<PointLight> lights;
    for (int i = 0; i < 40; ++i) {
        PointLight l;
        l.position = vec3(static_cast<float>(i) * 10.0f, 0.0f, 0.0f); // farther and farther
        l.radius = 5.0f;
        l.intensity = 1.0f;
        lights.push_back(l);
    }
    lights[35].intensity = 1e6f; // far but very bright: kept
    PointLight off;
    off.intensity = 0.0f;
    lights.insert(lights.begin(), off); // dark: dropped first
    const size_t dropped = keepImportantLights(lights, vec3(0.0f), Renderer::kMaxPointLights);
    CHECK(dropped == 41 - Renderer::kMaxPointLights);
    REQUIRE(lights.size() == Renderer::kMaxPointLights);
    CHECK(lights.front().position.x == 0.0f); // nearest kept, submission order preserved
    bool brightKept = false;
    for (const PointLight& l : lights) {
        CHECK(l.intensity > 0.0f);
        if (l.intensity > 1e5f) brightKept = true;
    }
    CHECK(brightKept);
    for (size_t i = 1; i < lights.size(); ++i) CHECK(lights[i - 1].position.x <= lights[i].position.x);
    std::vector<PointLight> few(3);
    CHECK(keepImportantLights(few, vec3(0.0f), Renderer::kMaxPointLights) == 0);
    CHECK(few.size() == 3);
    PointLight nearDim, farBright;
    nearDim.position = vec3(1.0f, 0.0f, 0.0f);
    nearDim.intensity = 1.0f;
    farBright.position = vec3(500.0f, 0.0f, 0.0f);
    farBright.intensity = 1.0f;
    CHECK(lightImportance(nearDim, vec3(0.0f)) > lightImportance(farBright, vec3(0.0f)));
}

} // TEST_SUITE
