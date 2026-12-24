// Jobs, async asset loading and world streaming. No GPU or window needed.
#include <doctest/doctest.h>
#include "app/Scene.h"
#include "assets/AsyncLoader.h"
#include "core/Jobs.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/Model.h"
#include "save/SaveGame.h"
#include "scene/SceneFile.h"
#include "streaming/SceneSplitter.h"
#include "streaming/WorldStreamer.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <thread>

using namespace sd;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path dir;
    TempDir() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_stream_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++));
        fs::create_directories(dir);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string str() const { return dir.string(); }
};

// Spin until pred() or a timeout; runs `tick` in between (the frame).
template <typename Pred, typename Tick> bool pumpUntil(Pred pred, Tick tick, int ms = 5000) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (!pred()) {
        if (std::chrono::steady_clock::now() > end) return false;
        tick();
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return true;
}

Entity namedBox(World& w, const char* name, const vec3& p, bool dynamic) {
    Entity e = w.create(Transform{p}, name);
    w.add<RigidBody>(e, dynamic ? RigidBody::dynamic(1.0f) : RigidBody::fixed());
    w.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    return e;
}

// A row of three 10 m cells along +X: "row_0_0" [0,10], "row_1_0" [10,20], "row_2_0" [20,30].
// Each has a static floor, a dynamic crate resting on it and a lamp child under the crate.
SceneSplitResult makeRow(const std::string& dir) {
    World w;
    for (int i = 0; i < 3; ++i) {
        const float x = 5.0f + 10.0f * static_cast<float>(i);
        Entity floor = w.create(Transform{{x, -0.5f, 5.0f}, quat(1, 0, 0, 0), {10.0f, 1.0f, 10.0f}}, "Floor");
        w.add<RigidBody>(floor, RigidBody::fixed());
        w.add<CollisionShape>(floor, CollisionShape::box(vec3(0.5f)));
        Entity crate = namedBox(w, "Crate", {x, 0.5f, 5.0f}, true);
        Entity lamp = w.create(Transform{{0.0f, 1.0f, 0.0f}}, "Lamp");
        w.setParent(lamp, crate, false);
    }
    SceneSplitOptions opts;
    opts.cellSize = 10.0f;
    opts.outputDir = dir;
    opts.name = "row";
    opts.loadRadius = 6.0f;
    opts.unloadRadius = 12.0f;
    return splitWorld(w, opts);
}

size_t taggedCount(World& w, const std::string& cell) {
    size_t n = 0;
    for (auto [e, tag] : w.view<const StreamedCell>().each())
        if (tag.cell == cell && !w.pendingDestroy(e)) ++n;
    return n;
}

Entity findInCell(WorldStreamer& s, World& w, const std::string& cell, const std::string& name) {
    for (Entity e : s.cellEntities(cell))
        if (const Name* n = w.registry().try_get<Name>(e); n && n->value == name) return e;
    return kNullEntity;
}

} // namespace

TEST_SUITE("jobs") {

TEST_CASE("many jobs all run, continuations run on the main thread") {
    JobSystem jobs(3);
    CHECK(jobs.workerCount() == 3);
    std::atomic<int> sum{0};
    int continuations = 0;
    const auto mainId = std::this_thread::get_id();
    bool allOnMain = true;
    std::vector<JobHandle> handles;
    for (int i = 0; i < 500; ++i)
        handles.push_back(jobs.submit([&sum, i] { sum += i; },
                                      [&] {
                                          ++continuations;
                                          allOnMain = allOnMain && std::this_thread::get_id() == mainId;
                                      }));
    for (const JobHandle& h : handles) jobs.wait(h);
    CHECK(sum == 499 * 500 / 2);
    for (const JobHandle& h : handles) {
        CHECK(h.done());
        CHECK_FALSE(h.cancelled());
    }
    CHECK(continuations == 0); // nothing runs them until the main thread asks
    // A budget-limited drain still makes progress (at least one per call).
    CHECK(jobs.runMainThreadTasks(1e-6) >= 1);
    while (jobs.runMainThreadTasks(0.0) > 0) {}
    CHECK(continuations == 500);
    CHECK(allOnMain);
    CHECK(jobs.completedJobs() == 500);
}

TEST_CASE("waiting inside a job does not deadlock a single worker") {
    JobSystem jobs(1);
    std::atomic<int> inner{0};
    JobHandle outer = jobs.submit([&] {
        JobHandle h = jobs.submit([&] { inner = 7; });
        jobs.wait(h); // the only worker is busy here: wait() runs the queued job itself
    });
    jobs.wait(outer);
    CHECK(inner == 7);
    jobs.waitIdle();
    CHECK(jobs.pendingJobs() == 0);
}

TEST_CASE("shutdown drops queued jobs and their continuations") {
    auto jobs = std::make_unique<JobSystem>(1);
    std::atomic<bool> release{false};
    std::atomic<bool> started{false};
    std::atomic<int> ran{0};
    int continuations = 0;
    JobHandle blocker = jobs->submit([&] {
        started = true;
        while (!release) std::this_thread::sleep_for(std::chrono::microseconds(100));
        ++ran;
    });
    while (!started) std::this_thread::sleep_for(std::chrono::microseconds(100));
    std::vector<JobHandle> queued;
    for (int i = 0; i < 20; ++i) queued.push_back(jobs->submit([&] { ++ran; }, [&] { ++continuations; }));
    CHECK(jobs->pendingJobs() == 21);
    std::thread releaser([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        release = true;
    });
    jobs->shutdown(); // returns once the running job finished
    releaser.join();
    CHECK(ran == 1);
    CHECK(blocker.done());
    CHECK_FALSE(blocker.cancelled());
    for (const JobHandle& h : queued) {
        CHECK(h.done());
        CHECK(h.cancelled());
    }
    CHECK(jobs->pendingJobs() == 0);
    CHECK(jobs->runMainThreadTasks() == 0);
    CHECK(continuations == 0);
    // After shutdown jobs run inline.
    JobHandle late = jobs->submit([&] { ++ran; });
    CHECK(late.done());
    CHECK(ran == 2);
    jobs.reset(); // the destructor after an explicit shutdown is fine
}

TEST_CASE("zero workers runs jobs inline") {
    JobSystem jobs(0);
    int x = 0;
    JobHandle h = jobs.submit([&] { x = 3; }, [&] { x *= 2; });
    CHECK(h.done());
    CHECK(x == 3);
    jobs.runMainThreadTasks();
    CHECK(x == 6);
}

} // TEST_SUITE

TEST_SUITE("async assets") {

struct FakeAsset {
    int value = 0;
    bool ready = false;
};

TEST_CASE("async loads are deduplicated through the cache and uploaded on update") {
    JobSystem jobs(2);
    AsyncLoader loader(&jobs);
    std::unordered_map<std::string, std::weak_ptr<FakeAsset>> cache;
    std::atomic<int> decodes{0};
    int uploads = 0;
    auto load = [&](const std::string& key, int value) {
        return loader.load<FakeAsset, int>(
            cache, key, [] { return std::make_shared<FakeAsset>(); },
            [&decodes, value]() -> std::optional<int> {
                ++decodes;
                return value;
            },
            [&uploads](FakeAsset& a, int* v) {
                ++uploads;
                a.value = v ? *v : -1;
                a.ready = true;
            },
            [](const int&) { return u64(10); });
    };
    Ref<FakeAsset> a = load("a", 5);
    Ref<FakeAsset> a2 = load("a", 99);
    CHECK(a == a2);
    CHECK_FALSE(a->ready);
    CHECK(loader.inFlight("a"));
    jobs.waitIdle();
    CHECK(decodes == 1);
    CHECK_FALSE(a->ready); // only update() uploads
    CHECK(loader.update() == 1);
    CHECK(a->ready);
    CHECK(a->value == 5);
    CHECK_FALSE(loader.inFlight("a"));
    // Still alive: the cache answers without loading again.
    CHECK(load("a", 1) == a);
    CHECK(decodes == 1);
    // Once nobody holds it, it loads again.
    a.reset();
    a2.reset();
    Ref<FakeAsset> again = load("a", 8);
    CHECK(loader.finish("a"));
    CHECK(again->ready);
    CHECK(again->value == 8);
    CHECK(decodes == 2);
    CHECK(uploads == 2);
}

TEST_CASE("an asset let go while it loads, and asked for again, still arrives") {
    JobSystem jobs(2);
    AsyncLoader loader(&jobs);
    std::unordered_map<std::string, std::weak_ptr<FakeAsset>> cache;
    int uploads = 0;
    auto load = [&] {
        return loader.load<FakeAsset, int>(
            cache, "a", [] { return std::make_shared<FakeAsset>(); }, []() -> std::optional<int> { return 5; },
            [&uploads](FakeAsset& a, int* v) { ++uploads, a.value = *v, a.ready = true; }, {});
    };
    load(); // a scene that was left at once
    REQUIRE(loader.inFlight("a"));
    Ref<FakeAsset> again = load(); // the next one wants it too
    jobs.waitIdle();
    CHECK(loader.update() == 1);
    CHECK(again->ready);
    CHECK(again->value == 5);
    CHECK(uploads == 1);
    // Nobody wants it any more: it goes nowhere.
    again.reset();
    load();
    loader.finishAll();
    CHECK(uploads == 1);
}

TEST_CASE("the upload budget spreads uploads over frames") {
    JobSystem jobs(2);
    AsyncLoader loader(&jobs);
    loader.setBudget(15, 0.0); // bytes per frame; each asset is 10
    std::unordered_map<std::string, std::weak_ptr<FakeAsset>> cache;
    std::vector<Ref<FakeAsset>> held;
    for (int i = 0; i < 3; ++i)
        held.push_back(loader.load<FakeAsset, int>(
            cache, "k" + std::to_string(i), [] { return std::make_shared<FakeAsset>(); },
            [i]() -> std::optional<int> { return i; }, [](FakeAsset& a, int* v) {
                a.value = *v;
                a.ready = true;
            },
            [](const int&) { return u64(10); }));
    jobs.waitIdle();
    CHECK(loader.stats().waitingForUpload == 3);
    CHECK(loader.update() == 1);
    CHECK(loader.stats().uploadedBytesLastFrame == 10);
    CHECK(loader.update() == 1);
    CHECK(loader.update() == 1);
    CHECK(loader.update() == 0);
    for (auto& a : held) CHECK(a->ready);
    CHECK(loader.stats().totalLoaded == 3);
}

TEST_CASE("nothing more is decoded while too much waits to be uploaded") {
    JobSystem jobs(2);
    AsyncLoader loader(&jobs);
    loader.setBudget(25, 0.0);
    loader.setAhead(50); // each asset is 10
    std::unordered_map<std::string, std::weak_ptr<FakeAsset>> cache;
    std::vector<Ref<FakeAsset>> held;
    std::atomic<int> decodes{0};
    for (int i = 0; i < 60; ++i)
        held.push_back(loader.load<FakeAsset, int>(
            cache, "k" + std::to_string(i), [] { return std::make_shared<FakeAsset>(); },
            [&decodes, i]() -> std::optional<int> {
                ++decodes;
                return i;
            },
            [](FakeAsset& a, int* v) {
                a.value = *v;
                a.ready = true;
            },
            [](const int&) { return u64(10); }));
    jobs.waitIdle();
    CHECK(decodes >= 5);
    CHECK(decodes <= 13); // what was with the workers already comes through
    // One that waits for its turn can be had at once.
    CHECK_FALSE(held[59]->ready);
    CHECK(loader.finish("k59"));
    CHECK(held[59]->value == 59);
    for (int frame = 0; frame < 200 && loader.inFlightCount() > 0; ++frame) {
        loader.update();
        jobs.waitIdle();
    }
    CHECK(decodes == 60);
    for (int i = 0; i < 60; ++i) CHECK(held[static_cast<size_t>(i)]->value == i);
    // Left with most of them not begun.
    for (int i = 0; i < 60; ++i) loader.request("late" + std::to_string(i), [] { return AsyncLoader::Decoded{.bytes = 10}; });
}

TEST_CASE("a failed decode keeps the placeholder and is reported") {
    AsyncLoader loader(nullptr); // no jobs: synchronous
    std::unordered_map<std::string, std::weak_ptr<FakeAsset>> cache;
    Ref<FakeAsset> a = loader.load<FakeAsset, int>(
        cache, "missing", [] { return std::make_shared<FakeAsset>(); }, []() -> std::optional<int> { return std::nullopt; },
        [](FakeAsset& x, int* v) { x.value = v ? *v : -1; }, [](const int&) { return u64(1); });
    REQUIRE(a);
    CHECK(a->value == -1);
    CHECK(loader.stats().totalFailed == 1);
}

TEST_CASE("glTF parsing on a worker, GPU part on the main thread") {
    JobSystem jobs(1);
    AsyncLoader loader(&jobs);
    std::unordered_map<std::string, std::weak_ptr<Model>> cache;
    const std::string file = std::string(SD_TEST_DATA_DIR) + "/cube.glb";
    size_t parts = 0;
    Ref<Model> m = loader.load<Model, ModelData>(
        cache, "model:cube", [] {
            auto x = std::make_shared<Model>();
            x->loading = true;
            return x;
        },
        [file] { return gltf::parseFile(file); },
        [&parts](Model& model, ModelData* data) {
            model.loading = false;
            parts = data ? data->parts.size() : 0; // a Renderer would create meshes here
        },
        [](const ModelData& d) { return u64(d.parts.size()); });
    CHECK(m->loading);
    REQUIRE(pumpUntil([&] { return !m->loading; }, [&] { loader.update(); }));
    CHECK(parts >= 1);
}

} // TEST_SUITE

TEST_SUITE("streaming") {

TEST_CASE("manifest round trip and validation") {
    TempDir tmp;
    StreamingManifest m;
    m.loadRadius = 40.0f;
    m.unloadRadius = 55.0f;
    m.cells.push_back({"a", "a.scene", AABB{{0, -5, 0}, {32, 5, 32}}, 2});
    m.cells.push_back({"b", "sub/b.scene", AABB{{32, -5, 0}, {64, 5, 32}}, 0});
    const std::string path = (tmp.dir / "m.streaming.json").string();
    REQUIRE(saveStreamingManifest(path, m));
    StreamingManifest back;
    std::string error;
    REQUIRE(loadStreamingManifest(path, back, &error));
    CHECK(back.loadRadius == 40.0f);
    CHECK(back.unloadRadius == 55.0f);
    REQUIRE(back.cells.size() == 2);
    CHECK(back.cells[0].id == "a");
    CHECK(back.cells[0].priority == 2);
    CHECK(back.cells[1].file == "sub/b.scene");
    CHECK(back.cells[1].bounds.min.x == 32.0f);
    CHECK(back.cells[1].bounds.max.y == 5.0f);

    StreamingManifest untouched = back;
    CHECK_FALSE(StreamingManifest::fromJson(Json::parse(R"({"format": "nope"})"), untouched, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(StreamingManifest::fromJson(
        Json::parse(R"({"format": "standard.streaming", "cells": [{"id": "x", "file": "x.scene"}]})"), untouched, &error));
    CHECK_FALSE(StreamingManifest::fromJson(
        Json::parse(R"({"format": "standard.streaming", "cells": [{"id": "x", "file": "f", "min": [0,0,0], "max": [1,1,1]},
                                                                  {"id": "x", "file": "g", "min": [0,0,0], "max": [1,1,1]}]})"),
        untouched, &error));
    CHECK(untouched.cells.size() == 2); // unchanged on failure
}

TEST_CASE("the grid splitter keeps hierarchies together and writes cells and a manifest") {
    TempDir tmp;
    SceneSplitResult r = makeRow(tmp.str());
    REQUIRE(r);
    REQUIRE(r.manifest.cells.size() == 3);
    CHECK(r.entities == 9);
    CHECK(r.manifest.cells[0].id == "row_0_0");
    CHECK(r.manifest.cells[2].id == "row_2_0");
    CHECK(r.manifest.cells[1].bounds.min.x == 10.0f);
    CHECK(r.manifest.cells[1].bounds.max.x == 20.0f);
    CHECK(r.manifest.cells[1].bounds.min.z == 0.0f);
    CHECK(r.manifest.cells[1].bounds.max.z == 10.0f);
    CHECK(r.manifest.loadRadius == 6.0f);
    for (const Json& cell : r.cellScenes) CHECK(cell["entities"].size() == 3); // floor, crate and its lamp
    CHECK(fs::exists(tmp.dir / "row_0_0.scene"));
    CHECK(fs::exists(tmp.dir / "row.streaming.json"));

    // Each cell file is a normal scene.
    World w;
    SceneResult loaded = loadSceneFile((tmp.dir / "row_1_0.scene").string(), w);
    REQUIRE(loaded);
    CHECK(loaded.entities.size() == 3);
    CHECK(loaded.roots.size() == 2);
    Entity lamp = w.findByName("Lamp");
    REQUIRE(lamp != kNullEntity);
    CHECK(w.parent(lamp) == w.findByName("Crate"));

    // Filter and negative coordinates.
    World w2;
    w2.create(Transform{{-3.0f, 0.0f, -3.0f}}, "Neg");
    w2.create(Transform{{3.0f, 0.0f, 3.0f}}, "Skip");
    SceneSplitOptions opts;
    opts.cellSize = 10.0f;
    opts.filter = [](const Json& e) { return e["components"]["Name"]["Value"] != "Skip"; };
    SceneSplitResult r2 = splitWorld(w2, opts);
    REQUIRE(r2);
    REQUIRE(r2.manifest.cells.size() == 1);
    CHECK(r2.manifest.cells[0].id == "level_-1_-1");
    CHECK(r2.skipped == 1);
    CHECK(r2.manifestPath.empty()); // no outputDir: nothing written
}

TEST_CASE("cells load by priority and distance, unload with hysteresis, and take their entities along") {
    TempDir tmp;
    REQUIRE(makeRow(tmp.str()));
    World world;
    WorldStreamer s(world, nullptr);
    REQUIRE(s.loadManifest((tmp.dir / "row.streaming.json").string()));
    s.maxInstantiationsPerUpdate = 1;
    std::vector<std::string> order;
    s.onCellLoaded = [&](const std::string& id, const std::vector<Entity>& es) {
        order.push_back(id);
        CHECK(es.size() == 3);
    };
    std::vector<std::string> unloaded;
    s.onCellUnloading = [&](const std::string& id) { unloaded.push_back(id); };

    const u32 src = s.addSource({5.0f, 0.0f, 5.0f}); // in cell 0; cell 1 is 5 m away
    s.update();
    s.update();
    s.update();
    REQUIRE(order.size() == 2);
    CHECK(order[0] == "row_0_0"); // nearest first
    CHECK(order[1] == "row_1_0");
    CHECK_FALSE(s.isLoaded("row_2_0"));
    CHECK(taggedCount(world, "row_0_0") == 3);
    CHECK(world.size() == 6);

    // Moving to x = 17: cell 0 is 7 m away (beyond load 6, within unload 12): stays.
    s.setSource(src, {17.0f, 0.0f, 5.0f});
    s.update();
    CHECK(s.isLoaded("row_0_0"));
    CHECK(s.isLoaded("row_2_0"));
    CHECK(unloaded.empty());

    // x = 23: cell 0 is 13 m away: unloads, with all its entities (the lamp child too).
    s.setSource(src, {23.0f, 0.0f, 5.0f});
    s.update();
    CHECK_FALSE(s.isLoaded("row_0_0"));
    REQUIRE(unloaded.size() == 1);
    CHECK(unloaded[0] == "row_0_0");
    CHECK(taggedCount(world, "row_0_0") == 0);
    world.flushDestroyed();
    CHECK(world.size() == 6);
    CHECK(s.stats().loaded == 2);
    CHECK(s.stats().cellsUnloaded == 1);

    // Back at x = 13: cell 0 is 3 m away again and reloads from its file (nothing changed).
    s.setSource(src, {13.0f, 0.0f, 5.0f});
    s.update();
    CHECK(s.isLoaded("row_0_0"));
    CHECK_FALSE(s.hasSnapshot("row_0_0"));

    // Priority beats distance.
    World w2;
    StreamingManifest m = s.manifest();
    m.cells[2].priority = 5;
    WorldStreamer p(w2, nullptr);
    p.setManifest(m, tmp.str());
    p.maxInstantiationsPerUpdate = 1;
    std::vector<std::string> pOrder;
    p.onCellLoaded = [&](const std::string& id, const std::vector<Entity>&) { pOrder.push_back(id); };
    p.addSource({15.0f, 0.0f, 5.0f}); // all three within 6 m
    for (int i = 0; i < 3; ++i) p.update();
    REQUIRE(pOrder.size() == 3);
    CHECK(pOrder[0] == "row_2_0");
    CHECK(pOrder[1] == "row_1_0");
}

TEST_CASE("a changed cell comes back changed after unloading") {
    TempDir tmp;
    REQUIRE(makeRow(tmp.str()));
    World world;
    WorldStreamer s(world, nullptr);
    REQUIRE(s.loadManifest((tmp.dir / "row.streaming.json").string()));
    const u32 src = s.addSource({5.0f, 0.0f, 5.0f});
    s.flush();
    REQUIRE(s.isLoaded("row_0_0"));
    REQUIRE(s.isLoaded("row_1_0"));

    // Move cell 0's crate, destroy cell 1's lamp, and spawn a tagged barrel in cell 0.
    Entity crate = findInCell(s, world, "row_0_0", "Crate");
    REQUIRE(crate != kNullEntity);
    world.get<Transform>(crate).position = {2.0f, 0.5f, 8.0f};
    world.destroy(findInCell(s, world, "row_1_0", "Lamp"));
    world.flushDestroyed();
    Entity barrel = world.create(Transform{{7.0f, 0.5f, 2.0f}}, "Barrel");
    world.add<StreamedCell>(barrel, StreamedCell{"row_0_0"});

    s.setSource(src, {100.0f, 0.0f, 5.0f});
    s.update();
    world.flushDestroyed();
    CHECK(world.size() == 0);
    CHECK(s.hasSnapshot("row_0_0"));
    CHECK(s.hasSnapshot("row_1_0"));
    CHECK_FALSE(s.hasSnapshot("row_2_0")); // never loaded
    CHECK(s.stats().changed == 2);

    s.setSource(src, {5.0f, 0.0f, 5.0f});
    s.flush();
    Entity crate2 = findInCell(s, world, "row_0_0", "Crate");
    REQUIRE(crate2 != kNullEntity);
    CHECK(world.get<Transform>(crate2).position.x == doctest::Approx(2.0f));
    CHECK(world.get<Transform>(crate2).position.z == doctest::Approx(8.0f));
    CHECK(findInCell(s, world, "row_0_0", "Barrel") != kNullEntity);
    CHECK(findInCell(s, world, "row_1_0", "Lamp") == kNullEntity);
    CHECK(findInCell(s, world, "row_1_0", "Crate") != kNullEntity);
    // The lamp under the crate kept its parent through the snapshot.
    Entity lamp = findInCell(s, world, "row_0_0", "Lamp");
    REQUIRE(lamp != kNullEntity);
    CHECK(world.parent(lamp) == crate2);

    // Unloading again without changes keeps the snapshot (it is still the cell's state).
    s.setSource(src, {100.0f, 0.0f, 5.0f});
    s.update();
    world.flushDestroyed();
    CHECK(s.hasSnapshot("row_0_0"));
    s.discardSnapshot("row_0_0");
    s.setSource(src, {5.0f, 0.0f, 5.0f});
    s.flush();
    CHECK(world.get<Transform>(findInCell(s, world, "row_0_0", "Crate")).position.x == doctest::Approx(5.0f));
}

TEST_CASE("physics bodies come and go with their cells") {
    TempDir tmp;
    REQUIRE(makeRow(tmp.str()));
    Scene scene;
    WorldStreamer s(scene.world(), nullptr);
    REQUIRE(s.loadManifest((tmp.dir / "row.streaming.json").string()));
    const u32 src = s.addSource({5.0f, 0.0f, 5.0f});
    s.flush();
    scene.physics().sync();
    CHECK(scene.physics().bodyCount() == 4); // two cells, floor + crate each
    Entity crate = findInCell(s, scene.world(), "row_0_0", "Crate");
    CHECK(scene.physics().hasBody(crate));
    for (int i = 0; i < 30; ++i) scene.physics().step(1.0f / 60.0f);
    // The crate rests on its streamed floor.
    CHECK(scene.world().get<Transform>(crate).position.y == doctest::Approx(0.5f).epsilon(0.05));

    s.setSource(src, {25.0f, 0.0f, 5.0f}); // cell 0 out (20 m), cell 2 in
    s.flush();
    scene.world().flushDestroyed();
    scene.physics().sync();
    CHECK(scene.physics().bodyCount() == 4);
    CHECK_FALSE(scene.physics().hasBody(crate));
    s.unloadAll();
    scene.world().flushDestroyed();
    scene.physics().sync();
    CHECK(scene.physics().bodyCount() == 0);
}

TEST_CASE("navmesh tiles follow streamed static geometry, within the tile budget") {
    TempDir tmp;
    REQUIRE(makeRow(tmp.str()));
    Scene scene;
    WorldStreamer s(scene.world(), nullptr);
    REQUIRE(s.loadManifest((tmp.dir / "row.streaming.json").string()));
    const u32 src = s.addSource({5.0f, 0.0f, 5.0f});
    s.flush(); // cells 0 and 1
    NavMeshSettings ns;
    ns.cellSize = 0.25f;
    ns.tileSize = 16; // 4 m tiles
    ns.bounds = AABB{{-1.0f, -2.0f, -1.0f}, {31.0f, 3.0f, 11.0f}}; // the whole level, loaded or not
    REQUIRE(scene.navigation().build(ns));
    CHECK(scene.navigation().nearestPoint({2.0f, 0.0f, 2.0f}, vec3(0.5f, 1.0f, 0.5f)).has_value());
    CHECK_FALSE(scene.navigation().nearestPoint({26.0f, 0.0f, 2.0f}, vec3(0.5f, 1.0f, 0.5f)).has_value());

    scene.navigation().setTileBudget(2);
    s.setSource(src, {25.0f, 0.0f, 5.0f}); // cell 0 out, cell 2 in
    s.flush();
    scene.world().flushDestroyed();
    scene.physics().step(1.0f / 60.0f); // bodies for the new cell
    scene.navigation().step(1.0f / 60.0f);
    CHECK(scene.navigation().dirtyTileCount() > 0); // only two rebuilt this step
    for (int i = 0; i < 60 && scene.navigation().dirtyTileCount() > 0; ++i) scene.navigation().step(1.0f / 60.0f);
    CHECK(scene.navigation().dirtyTileCount() == 0);
    CHECK(scene.navigation().nearestPoint({26.0f, 0.0f, 2.0f}, vec3(0.5f, 1.0f, 0.5f)).has_value());
    CHECK_FALSE(scene.navigation().nearestPoint({2.0f, 0.0f, 2.0f}, vec3(0.5f, 1.0f, 0.5f)).has_value());
    CHECK(scene.navigation().isReachable({12.0f, 0.0f, 2.0f}, {28.0f, 0.0f, 2.0f}));
}

TEST_CASE("cells load on worker threads") {
    TempDir tmp;
    REQUIRE(makeRow(tmp.str()));
    JobSystem jobs(2);
    World world;
    WorldStreamer s(world, &jobs);
    REQUIRE(s.loadManifest((tmp.dir / "row.streaming.json").string()));
    s.addSource({15.0f, 0.0f, 5.0f});
    s.update();
    // All three started; a worker may already have parsed one, which the same update
    // then instantiates, so count both.
    CHECK(s.stats().loading + s.stats().loaded == 3);
    REQUIRE(pumpUntil([&] { return s.stats().loaded == 3; }, [&] { s.update(); }));
    CHECK(world.size() == 9);
    // A missing file fails once, without retrying every frame.
    StreamingManifest m = s.manifest();
    m.cells.push_back({"gone", "gone.scene", AABB{{0, -1, 0}, {10, 1, 10}}, 0});
    s.setManifest(m, tmp.str());
    REQUIRE(pumpUntil([&] { return s.isLoaded("gone"); }, [&] { s.update(); }));
    CHECK(s.cellEntities("gone").empty());
}

struct StreamLevel : Scene {
    std::unique_ptr<WorldStreamer> streamer;
    u32 source = 0;
    explicit StreamLevel(const std::string& manifest) {
        streamer = std::make_unique<WorldStreamer>(world(), nullptr);
        REQUIRE(streamer->loadManifest(manifest));
        source = streamer->addSource({5.0f, 0.0f, 5.0f});
    }
    void onSave(SaveData& d) override { d.game["streaming"] = streamer->saveState(); }
    void onLoad(const SaveData& d) override { streamer->restoreState(d.game.value("streaming", Json())); }
    void moveTo(float x) {
        streamer->setSource(source, {x, 0.0f, 5.0f});
        streamer->flush();
        world().flushDestroyed();
    }
};

TEST_CASE("save games with streamed cells") {
    TempDir tmp;
    REQUIRE(makeRow(tmp.str()));
    const std::string manifest = (tmp.dir / "row.streaming.json").string();
    StreamLevel level(manifest);
    level.moveTo(5.0f); // cells 0 and 1
    World& w = level.world();

    // Cell 1's crate moved, then cell 1 unloaded (snapshot); cell 0's crate moved while loaded.
    level.moveTo(15.0f);
    w.get<Transform>(findInCell(*level.streamer, w, "row_1_0", "Crate")).position.z = 9.0f;
    level.moveTo(-10.0f); // only cell 0 (5 m away... from x=-10 cell 0 is 10 m: within unload 12, outside load)
    CHECK(level.streamer->isLoaded("row_0_0"));
    CHECK_FALSE(level.streamer->isLoaded("row_1_0"));
    CHECK(level.streamer->hasSnapshot("row_1_0"));
    w.get<Transform>(findInCell(*level.streamer, w, "row_0_0", "Crate")).position.z = 1.0f;

    SaveData data;
    {
        SaveData captured = captureScene(level);
        REQUIRE(saveDataFromString(saveDataToString(captured), data));
    }

    // Play on: everything changes.
    level.moveTo(25.0f); // cell 0 unloads (changed: snapshot), cells 1 and 2 load
    w.get<Transform>(findInCell(*level.streamer, w, "row_2_0", "Crate")).position.z = 3.0f;
    w.get<Transform>(findInCell(*level.streamer, w, "row_1_0", "Crate")).position.z = 2.0f;

    // Load: back to cell 0 loaded with its crate at z = 1, cell 1's snapshot at z = 9.
    REQUIRE(restoreScene(level, data));
    w.flushDestroyed();
    CHECK(level.streamer->isLoaded("row_0_0"));
    CHECK_FALSE(level.streamer->isLoaded("row_1_0"));
    CHECK_FALSE(level.streamer->isLoaded("row_2_0"));
    CHECK(taggedCount(w, "row_0_0") == 3);
    CHECK(taggedCount(w, "row_2_0") == 0);
    CHECK(w.get<Transform>(findInCell(*level.streamer, w, "row_0_0", "Crate")).position.z == doctest::Approx(1.0f));

    level.moveTo(15.0f);
    CHECK(w.get<Transform>(findInCell(*level.streamer, w, "row_1_0", "Crate")).position.z == doctest::Approx(9.0f));
    // Cell 2 was never changed before the save: it comes from its file.
    level.moveTo(25.0f);
    CHECK(w.get<Transform>(findInCell(*level.streamer, w, "row_2_0", "Crate")).position.z == doctest::Approx(5.0f));
    // Cell 0 was loaded and unchanged since the save: unloading it keeps nothing new, and
    // it comes back with the saved crate position (its snapshot, taken because it differs from the file).
    level.moveTo(5.0f);
    CHECK(w.get<Transform>(findInCell(*level.streamer, w, "row_0_0", "Crate")).position.z == doctest::Approx(1.0f));
}

TEST_CASE("streaming: a manifest or cell with values of the wrong type is an error, not a crash") {
    StreamingManifest m;
    std::string error;
    for (const char* text : {
             R"({"format": 7, "cells": []})",
             R"({"format": "standard.streaming", "version": "new", "cells": 3})",
             R"({"format": "standard.streaming", "cells": [{"id": 5, "file": "a", "min": [0,0,0], "max": [1,1,1]}]})",
             R"({"format": "standard.streaming", "cells": [{"id": "a", "file": [], "min": [0,0,0], "max": [1,1,1]}]})",
         }) {
        CAPTURE(text);
        CHECK_FALSE(StreamingManifest::fromJson(Json::parse(text), m, &error));
        CHECK_FALSE(error.empty());
    }

    TempDir tmp;
    std::ofstream(tmp.dir / "bad.json")
        << R"({"format": "standard.entities", "version": 1, "entities": [{"id": 1, "components": {"ModelRenderer": {"Model": 12}}}]})";
    m = StreamingManifest{};
    m.cells.push_back({"bad", "bad.json", AABB{vec3(0.0f), vec3(10.0f)}});
    World w;
    WorldStreamer streamer(w, nullptr); // parses inside update()
    streamer.setManifest(m, tmp.str());
    streamer.addSource(vec3(5.0f));
    streamer.update();
    CHECK(streamer.isLoaded("bad"));
}

} // TEST_SUITE
