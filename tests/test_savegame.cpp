// Save games: capture / restore of a running Scene, the file form, slots on disk,
// globals and the Luau `save` library. No GPU or window needed.
#include <doctest/doctest.h>
#include "animation/Animator.h"
#include "app/Scene.h"
#include "assets/Assets.h"
#include "particles/Particles.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/Model.h"
#include "save/SaveGame.h"
#include "save/SaveSystem.h"
#include "scene/SceneFile.h"
#include "scripting/ScriptEngine.h"
#include <SDL3/SDL_filesystem.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// A fresh temp folder per test, removed afterwards; also the assets root (scripts).
struct TempDir {
    fs::path dir;
    TempDir() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_save_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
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

// A level built the same way every time, plus C++ state saved through the hooks.
struct Level : Scene {
    Entity floor = kNullEntity, a = kNullEntity, b = kNullEntity, child = kNullEntity, crate = kNullEntity;
    int score = 0;
    int loads = 0;

    Level() {
        World& w = world();
        floor = w.create(Transform{{0.0f, -0.5f, 0.0f}}, "Floor");
        w.add<RigidBody>(floor, RigidBody::fixed());
        w.add<CollisionShape>(floor, CollisionShape::box({20.0f, 0.5f, 20.0f}));
        a = box("A", {0.0f, 3.0f, 0.0f});
        b = box("B", {0.0f, 1.5f, 0.0f});
        w.add<PhysicsJoint>(b, PhysicsJoint::point(a, {0.0f, 0.75f, 0.0f}));
        child = w.create(Transform{{0.0f, 1.0f, 0.0f}}, "Lamp");
        w.setParent(child, a, false);
        crate = box("Crate", {4.0f, 0.5f, 0.0f});
    }
    Entity box(const char* n, const vec3& p) {
        Entity e = world().create(Transform{p}, n);
        world().add<RigidBody>(e, RigidBody::dynamic(2.0f));
        world().add<CollisionShape>(e, CollisionShape::box(vec3(0.25f)));
        return e;
    }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            world().snapshotTransforms();
            scriptFixedUpdate(kDt);
            physics().step(kDt);
            scriptContacts();
            scriptUpdate(kDt);
            scriptCollectDestroyed();
            world().flushDestroyed();
        }
    }
    void onSave(SaveData& data) override { data.game["score"] = score; }
    void onLoad(const SaveData& data) override {
        score = data.game.value("score", -1);
        loads++;
    }
};

void checkVec(const vec3& v, const vec3& expected, float eps = 1e-4f) {
    CHECK(v.x == doctest::Approx(expected.x).epsilon(eps).scale(1.0));
    CHECK(v.y == doctest::Approx(expected.y).epsilon(eps).scale(1.0));
    CHECK(v.z == doctest::Approx(expected.z).epsilon(eps).scale(1.0));
}

// Through text, as a file would.
SaveData roundTrip(const SaveData& data) {
    SaveData out;
    REQUIRE(saveDataFromString(saveDataToString(data), out));
    return out;
}

void writeText(const std::string& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }
std::string readText(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

} // namespace

TEST_SUITE("save games") {

TEST_CASE("positions, velocities, parents and joints survive a save and load") {
    Level level;
    level.step(20);
    level.physics().setLinearVelocity(level.crate, {3.0f, 2.0f, -1.0f});
    level.physics().setAngularVelocity(level.crate, {0.0f, 4.0f, 0.0f});
    level.score = 42;

    const SaveData data = roundTrip(captureScene(level));
    CHECK(data.game["score"] == 42);
    const vec3 posA = level.world().get<Transform>(level.a).position;
    const vec3 posB = level.world().get<Transform>(level.b).position;
    const vec3 posCrate = level.world().get<Transform>(level.crate).position;
    const quat rotB = level.world().get<Transform>(level.b).rotation;
    const vec3 velB = level.physics().linearVelocity(level.b);
    const vec3 velCrate = level.physics().linearVelocity(level.crate);
    const vec3 spinCrate = level.physics().angularVelocity(level.crate);

    // Play on: things move, the score changes, the lamp is reparented.
    level.step(45);
    level.score = 7;
    level.world().setParent(level.child, kNullEntity);
    CHECK(glm::distance(level.world().get<Transform>(level.crate).position, posCrate) > 0.1f);

    REQUIRE(restoreScene(level, data));
    World& w = level.world();
    checkVec(w.get<Transform>(level.a).position, posA);
    checkVec(w.get<Transform>(level.b).position, posB);
    checkVec(w.get<Transform>(level.crate).position, posCrate);
    CHECK(std::abs(glm::dot(w.get<Transform>(level.b).rotation, rotB)) == doctest::Approx(1.0f).epsilon(1e-4));
    checkVec(level.physics().linearVelocity(level.b), velB);
    checkVec(level.physics().linearVelocity(level.crate), velCrate);
    checkVec(level.physics().angularVelocity(level.crate), spinCrate);
    CHECK(w.parent(level.child) == level.a);
    REQUIRE(w.has<PhysicsJoint>(level.b));
    CHECK(w.get<PhysicsJoint>(level.b).other == level.a);
    CHECK(level.physics().hasJoint(level.b));
    CHECK(level.score == 42);
    CHECK(level.loads == 1);

    // And it carries on from there: one more step moves the crate by about its velocity.
    level.step(1);
    const vec3 moved = w.get<Transform>(level.crate).position - posCrate;
    CHECK(moved.x == doctest::Approx(velCrate.x * kDt).epsilon(0.05));
}

TEST_CASE("destroyed entities stay destroyed and spawned ones come back with their references") {
    Level level;
    Entity gone = level.crate;
    level.world().destroy(gone);
    level.world().flushDestroyed();
    Entity spawned = level.world().create(Transform{{1.0f, 2.0f, 3.0f}}, "Spawned");
    level.world().setParent(spawned, level.b, false);
    const SaveData data = roundTrip(captureScene(level));

    // Same scene: the spawned entity is removed, something else spawned.
    level.world().destroyImmediate(spawned);
    Entity later = level.world().create("Later");
    REQUIRE(restoreScene(level, data));
    CHECK(level.world().valid(spawned));
    CHECK(level.world().get<Name>(spawned).value == "Spawned");
    CHECK(level.world().parent(spawned) == level.b);
    CHECK_FALSE(level.world().valid(gone));
    if (later != spawned) CHECK_FALSE(level.world().valid(later));

    // A fresh copy of the level (a restart, then Load): same result, same ids.
    Level fresh;
    CHECK(fresh.world().valid(fresh.crate));
    REQUIRE(restoreScene(fresh, data));
    CHECK_FALSE(fresh.world().valid(fresh.crate));
    CHECK(fresh.world().valid(spawned));
    CHECK(fresh.world().parent(spawned) == fresh.b);
    CHECK(fresh.world().get<PhysicsJoint>(fresh.b).other == fresh.a);
    checkVec(fresh.world().get<Transform>(spawned).position, {1.0f, 2.0f, 3.0f});
}

TEST_CASE("components that can't be written to a file survive on entities that still exist") {
    Level level;
    // Collision points made in code (no source to rebuild them from) and a mesh that
    // isn't in any MeshLibrary.
    Entity rock = level.world().create(Transform{{-3.0f, 2.0f, 0.0f}}, "Rock");
    level.world().add<RigidBody>(rock, RigidBody::dynamic(5.0f));
    level.world().add<CollisionShape>(rock, CollisionShape::convexHull({{-0.5f, 0, -0.5f}, {0.5f, 0, -0.5f}, {0, 0, 0.5f}, {0, 0.8f, 0}}));
    MeshRef fakeMesh(reinterpret_cast<Mesh*>(uintptr_t{0x10}), [](Mesh*) {}); // identity only, never drawn
    level.world().add<MeshRenderer>(rock, MeshRenderer{fakeMesh, Material{}, true});
    level.step(10);
    const SaveData data = captureScene(level);
    const vec3 saved = level.world().get<Transform>(rock).position;
    level.step(30);
    REQUIRE(restoreScene(level, data));
    REQUIRE(level.world().get<CollisionShape>(rock).geometry);
    CHECK(level.world().get<CollisionShape>(rock).geometry->points.size() == 4);
    CHECK(level.world().get<MeshRenderer>(rock).mesh == fakeMesh);
    checkVec(level.world().get<Transform>(rock).position, saved);
    level.step(1);
    CHECK(level.physics().hasBody(rock));
}

TEST_CASE("script self data is restored and onLoad is called instead of start") {
    TempDir tmp;
    const std::string path = tmp.script("counter.luau", R"(
local C = {}
function C.start(self)
    self.count = 0
    self.starts = (self.starts or 0) + 1
    self.items = {"a", "b", "c"}
    self.map = {hp = 3, pos = vec3(1, 2, 3)}
    self.mixed = {[10] = "ten", name = "x"}
    self.rot = quat.euler(0, 90, 0)
    self.fn = function() end
end
function C.fixedUpdate(self, dt) self.count += 1 end
function C.onSave(self) self.saves = (self.saves or 0) + 1 end
function C.onLoad(self)
    local other = world.find("A")
    local ok = self.target == other and self.items[3] == "c" and self.map.pos.y == 2 and self.map.hp == 3
        and self.mixed[10] == "ten" and math.abs(self.rot.y) > 0.1 and self.fn == nil
    self.entity:setName("loaded " .. self.count .. " " .. self.starts .. " " .. self.saves .. " " .. tostring(ok))
end
function C.update(self, dt)
    if self.target == nil then self.target = world.find("A") end
end
return C
)");
    Level level;
    Entity e = level.world().create("Scripted");
    level.world().add<Script>(e, Script{path});
    level.step(5); // count 5 after 5 fixed steps (target is set in the first update)
    const SaveData data = roundTrip(captureScene(level));
    level.step(10);
    REQUIRE(restoreScene(level, data));
    CHECK(level.world().get<Name>(e).value == "loaded 5 1 1 true");
    level.step(1);
    CHECK(level.scripts().errorCount() == 0);
    CHECK(level.scripts().hasInstance(e));
}

TEST_CASE("globals: typed get and set, conversions and JSON") {
    SaveGlobals g;
    g.setBool("door", true);
    g.setInt("stage", 3);
    g.setFloat("hp", 0.75f);
    g.setString("name", "Ada");
    g.setVec3("spawn", {1.0f, 2.0f, 3.0f});
    CHECK(g.getBool("door"));
    CHECK(g.getInt("stage") == 3);
    CHECK(g.getFloat("stage") == 3.0f); // int reads as float
    CHECK(g.getInt("hp") == 0);         // float reads as int (truncated)
    CHECK(g.getString("name") == "Ada");
    CHECK(g.getString("stage", "none") == "none"); // wrong type: fallback
    CHECK(g.getBool("missing", true));

    SaveGlobals back;
    REQUIRE(back.fromJson(Json::parse(g.toJson().dump())));
    CHECK(back.size() == 5);
    CHECK(back.getBool("door"));
    CHECK(back.getInt("stage") == 3);
    CHECK(std::holds_alternative<int>(*back.find("stage")));
    CHECK(std::holds_alternative<float>(*back.find("hp")));
    CHECK(back.getFloat("hp") == 0.75f);
    CHECK(back.getVec3("spawn") == vec3(1.0f, 2.0f, 3.0f));
}

TEST_CASE("the Luau save library reads and writes the globals") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    saves.globals().setInt("coins", 4);
    Level level;
    level.scripts().setSaveSystem(&saves);
    CHECK(level.scripts().run(R"(
assert(save.get("coins") == 4)
assert(save.get("missing", "dflt") == "dflt")
save.set("coins", save.get("coins") + 1)
save.set("door", true)
save.set("speed", 2.5)
save.set("spot", vec3(1, 2, 3))
save.quicksave()
)"));
    CHECK(saves.globals().getInt("coins") == 5);
    CHECK(saves.globals().getBool("door"));
    CHECK(saves.globals().getFloat("speed") == 2.5f);
    CHECK(saves.globals().getVec3("spot") == vec3(1.0f, 2.0f, 3.0f));
    CHECK(saves.hasRequests()); // performed by the Application at the end of the frame
    CHECK_FALSE(level.scripts().run("save.set('bad', function() end)"));
}

TEST_CASE("slots: save, load, globals and play time") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    saves.setGameVersion(2);
    Level level;
    level.score = 9;
    saves.globals().setBool("quest.done", true);
    saves.setPlayTime(125.0);
    REQUIRE(saves.save("slot1", level, "Chapter 1"));
    CHECK(saves.exists("slot1"));
    CHECK_FALSE(fs::exists(saves.pathOf("slot1") + ".tmp"));

    level.score = 0;
    saves.globals().clear();
    saves.setPlayTime(500.0);
    Entity spawned = level.world().create("Extra");
    REQUIRE(saves.load("slot1", level));
    CHECK(level.score == 9);
    CHECK(saves.globals().getBool("quest.done"));
    CHECK(saves.playTime() == 125.0);
    CHECK_FALSE(level.world().valid(spawned));
    CHECK(saves.lastMessage() == "Loaded slot1");

    CHECK_FALSE(saves.save("../evil", level)); // slot names are checked
    CHECK(saves.remove("slot1"));
    CHECK_FALSE(saves.exists("slot1"));
    CHECK_FALSE(saves.load("slot1", level));
}

TEST_CASE("saves work in a folder whose name isn't ASCII") { // SDL's paths are UTF-8 on every platform
    TempDir tmp;
    const std::string dir = tmp.saves() + "/Jos\xc3\xa9 \xe3\x82\xbb";
    SaveSystem saves(dir);
    Level level;
    REQUIRE(saves.save("slot1", level));
    CHECK(SDL_GetPathInfo((dir + "/slot1.save").c_str(), nullptr));
    CHECK(saves.list().size() == 1);
    CHECK(saves.load("slot1", level));
}

TEST_CASE("slot listing is newest first with metadata") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    saves.setGameVersion(3);
    auto make = [](i64 time, const char* summary) {
        SaveData d;
        d.meta.timestamp = time;
        d.meta.summary = summary;
        d.meta.gameVersion = 3;
        d.meta.sceneName = "Mill";
        d.meta.playTime = static_cast<double>(time) / 10.0;
        d.world = sceneToJson(World{});
        return d;
    };
    REQUIRE(saves.write("old", make(100, "Old")));
    REQUIRE(saves.write("newest", make(300, "Newest")));
    REQUIRE(saves.write("middle", make(200, "Middle")));
    const std::vector<SaveMeta> list = saves.list();
    REQUIRE(list.size() == 3);
    CHECK(list[0].slot == "newest");
    CHECK(list[1].slot == "middle");
    CHECK(list[2].slot == "old");
    CHECK(list[0].summary == "Newest");
    CHECK(list[0].sceneName == "Mill");
    CHECK(list[0].gameVersion == 3);
    CHECK(list[0].playTime == 30.0);
    CHECK(list[0].timestamp == 300);
}

TEST_CASE("version mismatches are refused and skipped") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    saves.setGameVersion(5, 3);
    SaveData d;
    d.world = sceneToJson(World{});
    d.meta.gameVersion = 4;
    REQUIRE(saves.write("ok", d));
    d.meta.gameVersion = 6;
    REQUIRE(saves.write("future", d));
    d.meta.gameVersion = 2;
    REQUIRE(saves.write("ancient", d));

    SaveData out;
    CHECK(saves.read("ok", out));
    SaveResult r = saves.read("future", out);
    CHECK_FALSE(r);
    CHECK(r.error.find("newer version of the game") != std::string::npos);
    CHECK_FALSE(saves.read("ancient", out));

    // A newer engine save format.
    Json j = saveDataToJson(d);
    j["meta"]["formatVersion"] = kSaveFormatVersion + 1;
    writeText(saves.pathOf("engine"), j.dump());
    r = saves.read("engine", out);
    CHECK_FALSE(r);
    CHECK(r.error.find("newer version of the engine") != std::string::npos);

    std::vector<std::string> problems;
    const std::vector<SaveMeta> list = saves.list(&problems);
    REQUIRE(list.size() == 1);
    CHECK(list[0].slot == "ok");
    CHECK(problems.size() == 3);
}

TEST_CASE("corrupt saves are reported, skipped and leave the scene alone") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Level level;
    REQUIRE(saves.save("good", level));
    fs::create_directories(saves.directory());
    writeText(saves.pathOf("garbage"), "{\"format\": \"standard.save\", \"meta\": {\"formatV");
    writeText(saves.pathOf("binary"), std::string("\x00\x01\x02\xff", 4));
    writeText(saves.pathOf("wrongshape"), R"({"format": "standard.save", "meta": {"formatVersion": 1}, "world": {"entities": [{"id": "x"}]}})");
    writeText(saves.pathOf("notasave"), R"({"hello": "world"})");
    writeText(saves.pathOf("oddformat"), R"({"format": 5, "meta": {"formatVersion": 1}})");

    std::vector<std::string> problems;
    CHECK(saves.list(&problems).size() == 2); // good, and wrongshape (its meta is fine)
    CHECK(problems.size() == 4);

    level.step(10);
    const vec3 before = level.world().get<Transform>(level.a).position;
    for (const char* slot : {"garbage", "binary", "wrongshape", "notasave", "oddformat", "missing"}) {
        CAPTURE(slot);
        SaveResult r = saves.load(slot, level);
        CHECK_FALSE(r);
        CHECK_FALSE(r.error.empty());
    }
    CHECK(level.world().get<Transform>(level.a).position == before);
    CHECK(level.world().valid(level.crate));

    // Damage inside the world part of an otherwise valid save.
    SaveData d;
    CHECK_FALSE(saveDataFromString("[1, 2, 3]", d));
    CHECK_FALSE(saveDataFromString("", d));
}

TEST_CASE("a failed write leaves the old save intact") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Level level;
    level.score = 1;
    REQUIRE(saves.save("slot", level, "first"));
    const std::string original = readText(saves.pathOf("slot"));

    // Simulate a failing disk: the temp file can't be created (a folder is in the way).
    fs::create_directories(saves.pathOf("slot") + ".tmp");
    level.score = 2;
    SaveResult r = saves.save("slot", level, "second");
    CHECK_FALSE(r);
    CHECK(saves.lastMessage().find("Save failed") == 0);
    CHECK(readText(saves.pathOf("slot")) == original);
    SaveData out;
    REQUIRE(saves.read("slot", out));
    CHECK(out.meta.summary == "first");
    CHECK(out.game["score"] == 1);
}

TEST_CASE("a save written on a worker is there for whoever asks for it") {
    TempDir temp;
    JobSystem jobs(2);
    const auto data = [](int score) {
        SaveData d;
        d.meta.dataOnly = true;
        d.game["score"] = score;
        d.game["much"] = std::string(200000, 'x');
        return d;
    };
    SaveSystem saves(temp.saves());
    SaveData out;
    for (int i = 1; i <= 20; ++i) { // in order, however soon the next one comes
        saves.writeLater("slot", data(i), jobs);
        if (i % 3 == 0) {
            REQUIRE(saves.read("slot", out).ok());
            CHECK(out.game["score"] == i);
        }
    }
    CHECK(saves.settle().ok());
    CHECK(saves.hasBackup("slot"));
    REQUIRE(saves.restoreBackup("slot").ok());
    REQUIRE(saves.read("slot", out).ok());
    CHECK(out.game["score"] == 19);

    fs::create_directories(saves.pathOf("slot") + ".tmp"); // nothing can be written there now
    saves.writeLater("slot", data(21), jobs);
    CHECK_FALSE(saves.settle().ok());
    REQUIRE(saves.read("slot", out).ok());
    CHECK(out.game["score"] == 19);
    fs::remove(saves.pathOf("slot") + ".tmp");
    {
        SaveSystem other(temp.saves());
        other.writeLater("slot", data(22), jobs);
    } // done before it is gone
    REQUIRE(saves.read("slot", out).ok());
    CHECK(out.game["score"] == 22);
}

TEST_CASE("autosave respects its minimum interval") {
    TempDir tmp;
    SaveSystem saves(tmp.saves());
    Level level;
    CHECK(saves.autosave(level, 60.0));
    CHECK(saves.exists(SaveSystem::kAutoSlot));
    saves.addPlayTime(30.0);
    CHECK_FALSE(saves.autosave(level, 60.0));
    saves.addPlayTime(31.0);
    CHECK(saves.autosave(level, 60.0));
}

TEST_CASE("Animator clip, time and cross-fade are restored") {
    auto data = gltf::parseFile(std::string(SD_TEST_DATA_DIR) + "/arm.glb");
    REQUIRE(data);
    auto arm = std::make_shared<Model>();
    arm->name = "arm.glb";
    arm->skeleton = std::move(data->skeleton);
    arm->animations = std::move(data->animations);
    REQUIRE(arm->animations.size() >= 2);
    const std::string clipA = arm->animations[0].name, clipB = arm->animations[1].name;

    SerializeContext ctx;
    ctx.loadModel = [arm](const std::string& p) { return p == "arm.glb" ? arm : nullptr; };
    Level level;
    Entity e = level.world().create("Arm");
    level.world().add<ModelRenderer>(e, ModelRenderer{arm});
    level.world().add<Animator>(e, arm, clipA);
    updateAnimators(level.world(), 0.3f);
    level.world().get<Animator>(e).play(clipB, 0.5f);
    updateAnimators(level.world(), 0.1f);
    const Animator::State saved = level.world().get<Animator>(e).state();
    CHECK(saved.clip == clipB);
    CHECK(saved.fromClip == clipA);
    CHECK(saved.fadeDuration == 0.5f);

    const SaveData sd = roundTrip(captureScene(level, ctx));
    updateAnimators(level.world(), 1.0f);
    level.world().get<Animator>(e).play(clipA, 0.0f);
    REQUIRE(restoreScene(level, sd, ctx));
    const Animator& a = level.world().get<Animator>(e);
    CHECK(a.clip() == clipB);
    CHECK(a.time() == doctest::Approx(saved.time));
    CHECK(a.fading());
    CHECK(a.state().fromClip == clipA);
    CHECK(a.state().fromTime == doctest::Approx(saved.fromTime));
    CHECK(a.state().fadeTime == doctest::Approx(saved.fadeTime));
}

TEST_CASE("a stopped particle emitter stays stopped after a load") {
    Level level;
    Entity fx = level.world().create("Fx");
    level.world().add<ParticleEmitter>(fx);
    updateParticles(level.world(), 0.1f);
    level.world().get<ParticleEmitter>(fx).stop();
    const SaveData data = captureScene(level);
    REQUIRE(restoreScene(level, data));
    updateParticles(level.world(), 0.1f);
    CHECK_FALSE(level.world().get<ParticleEmitter>(fx).playing());

    level.world().get<ParticleEmitter>(fx).play();
    updateParticles(level.world(), 0.5f);
    const float t = level.world().get<ParticleEmitter>(fx).cycleTime();
    const SaveData playing = captureScene(level);
    level.world().get<ParticleEmitter>(fx).stop();
    REQUIRE(restoreScene(level, playing));
    updateParticles(level.world(), 0.0f);
    CHECK(level.world().get<ParticleEmitter>(fx).playing());
    CHECK(level.world().get<ParticleEmitter>(fx).cycleTime() == doctest::Approx(t));
}

} // TEST_SUITE
