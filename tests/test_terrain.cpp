#include <doctest/doctest.h>
#include "app/Scene.h"
#include "assets/Assets.h"
#include "navigation/Navigation.h"
#include "physics/CharacterController.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include "terrain/Terrain.h"
#include "terrain/TerrainAssets.h"
#include "terrain/TerrainData.h"
#include "terrain/TerrainLod.h"
#include "terrain/TerrainTools.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

double volume(const TerrainData& data) {
    double sum = 0.0;
    const vec2 cell = data.cellSize();
    for (int z = 0; z < data.resolution(); ++z)
        for (int x = 0; x < data.resolution(); ++x) sum += static_cast<double>(data.sampleHeight(x, z));
    return sum * static_cast<double>(cell.x) * static_cast<double>(cell.y);
}

double variance(const TerrainData& data, const TerrainRect& rect) {
    double sum = 0.0, sq = 0.0;
    for (int z = rect.z0; z < rect.z1; ++z)
        for (int x = rect.x0; x < rect.x1; ++x) {
            const double h = static_cast<double>(data.sampleHeight(x, z));
            sum += h;
            sq += h * h;
        }
    const double n = static_cast<double>(rect.count());
    return sq / n - (sum / n) * (sum / n);
}

// A flat terrain at `base` metres.
TerrainData flat(int resolution, float size, float heightScale, float base) {
    TerrainData data(resolution, vec2(size), heightScale);
    std::vector<float> h(data.fullRect().count(), base);
    data.setHeights(data.fullRect(), h);
    return data;
}

// A temp assets folder for the tests that touch files.
struct TempAssets {
    fs::path dir;
    TempAssets() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_terrain_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++));
        fs::create_directories(dir);
        assets::setRoot(dir.string());
    }
    ~TempAssets() {
        assets::setRoot("");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

// A terrain entity with a 12 m hill in the middle of a 64 m square at 2 m.
Entity addHillTerrain(World& world, const vec3& corner = vec3(-32.0f, 0.0f, -32.0f)) {
    Entity e = world.create(Transform{corner}, "Terrain");
    Terrain& t = world.add<Terrain>(e);
    t.size = vec2(64.0f);
    t.heightScale = 30.0f;
    t.resolution = 65;
    TerrainData& data = t.ensureData();
    std::vector<float> h(data.fullRect().count(), 2.0f);
    data.setHeights(data.fullRect(), h);
    return e;
}
} // namespace

TEST_CASE("terrain: resolutions snap to patch multiples") {
    CHECK(TerrainData::validResolution(1) == 33);
    CHECK(TerrainData::validResolution(33) == 33);
    CHECK(TerrainData::validResolution(100) == 129);
    CHECK(TerrainData::validResolution(257) == 257);
    CHECK(TerrainData::validResolution(100000) == 2049);
    TerrainData data(200, vec2(50.0f, 80.0f), 10.0f);
    CHECK(data.resolution() == TerrainData::validResolution(200));
    CHECK(data.cellSize().x == doctest::Approx(50.0f / static_cast<float>(data.resolution() - 1)));
    CHECK(data.chunksPerSide() == (data.resolution() - 1) / TerrainData::kPatchQuads);
}

TEST_CASE("terrain: height is bilinear between samples and clamps outside") {
    TerrainData data(33, vec2(32.0f), 100.0f); // 1 m cells
    const TerrainRect quad{4, 4, 6, 6};
    const float values[] = {10.0f, 20.0f, 30.0f, 60.0f};
    data.setHeights(quad, values);
    const float tol = 100.0f / 65535.0f * 2.0f;
    CHECK(data.height(4.0f, 4.0f) == doctest::Approx(10.0f).epsilon(0.001));
    CHECK(data.height(5.0f, 4.0f) == doctest::Approx(20.0f).epsilon(0.001));
    CHECK(data.height(4.0f, 5.0f) == doctest::Approx(30.0f).epsilon(0.001));
    CHECK(data.height(5.0f, 5.0f) == doctest::Approx(60.0f).epsilon(0.001));
    CHECK(std::abs(data.height(4.5f, 4.0f) - 15.0f) < tol);
    CHECK(std::abs(data.height(4.0f, 4.5f) - 20.0f) < tol);
    CHECK(std::abs(data.height(4.5f, 4.5f) - 30.0f) < tol);
    CHECK(std::abs(data.height(4.25f, 4.75f) - (0.25f * (0.75f * 10.0f + 0.25f * 20.0f) + 0.75f * (0.75f * 30.0f + 0.25f * 60.0f))) < tol);
    // A body and a prop stand on one of two planes through the high diagonal.
    CHECK(std::abs(data.surfaceHeight(4.5f, 4.5f) - 35.0f) < tol);
    CHECK(std::abs(data.surfaceHeight(4.25f, 4.75f) - 32.5f) < tol);
    CHECK(std::abs(data.surfaceHeight(4.75f, 4.25f) - 27.5f) < tol);
    CHECK(data.surfaceHeight(500.0f, 5.0f) == data.sampleHeight(32, 5));
    // Outside: the edge value.
    CHECK(data.height(-10.0f, -10.0f) == doctest::Approx(data.height(0.0f, 0.0f)));
    CHECK(data.height(500.0f, 5.0f) == doctest::Approx(data.height(32.0f, 5.0f)));

    // getHeights returns what setHeights stored (to 16 bit precision), also when the rectangle hangs over the edge.
    std::vector<float> out;
    data.getHeights(quad, out);
    REQUIRE(out.size() == 4);
    for (size_t i = 0; i < 4; ++i) CHECK(std::abs(out[i] - values[i]) < tol);
    data.getHeights({-2, -2, 2, 2}, out);
    CHECK(out.size() == 16);
    // Heights clamp to 0..heightScale.
    const float wild[] = {-50.0f, 500.0f, 0.0f, 0.0f};
    data.setHeights(quad, wild);
    CHECK(data.sampleHeight(4, 4) == doctest::Approx(0.0f));
    CHECK(data.sampleHeight(5, 4) == doctest::Approx(100.0f));
}

TEST_CASE("terrain: normals and slope follow the surface") {
    TerrainData data(65, vec2(64.0f), 100.0f);
    CHECK(data.normal(20.0f, 20.0f).y == doctest::Approx(1.0f));
    CHECK(data.slope(20.0f, 20.0f) == doctest::Approx(0.0f).epsilon(0.01));
    // A ramp rising 0.5 m per metre along +X.
    std::vector<float> h(data.fullRect().count());
    for (int z = 0; z < 65; ++z)
        for (int x = 0; x < 65; ++x) h[static_cast<size_t>(z) * 65 + static_cast<size_t>(x)] = static_cast<float>(x) * 0.5f;
    data.setHeights(data.fullRect(), h);
    const vec3 n = data.normal(30.3f, 22.7f);
    const vec3 expected = glm::normalize(vec3(-0.5f, 1.0f, 0.0f));
    CHECK(n.x == doctest::Approx(expected.x).epsilon(0.01));
    CHECK(n.y == doctest::Approx(expected.y).epsilon(0.01));
    CHECK(std::abs(n.z) < 0.01f);
    CHECK(glm::length(n) == doctest::Approx(1.0f));
    CHECK(data.slope(30.0f, 30.0f) == doctest::Approx(glm::degrees(std::atan(0.5f))).epsilon(0.01));
    const AABB b = data.bounds();
    CHECK(b.min.y == doctest::Approx(0.0f));
    CHECK(b.max.y == doctest::Approx(32.0f).epsilon(0.001));
    CHECK(b.max.x == doctest::Approx(64.0f));
}

TEST_CASE("terrain: raycast hits the height field") {
    TerrainData data = flat(65, 64.0f, 40.0f, 5.0f);
    terrain::raise(data, {.center = {32.0f, 32.0f}, .radius = 10.0f, .strength = 1.0f, .falloff = 1.0f}, 10.0f);
    float distance = 0.0f;
    vec3 normal{0.0f};
    // Straight down on the flat part.
    REQUIRE(data.raycast(Ray{{8.0f, 30.0f, 8.0f}, {0.0f, -1.0f, 0.0f}}, 100.0f, distance, &normal));
    CHECK(distance == doctest::Approx(25.0f).epsilon(0.001));
    CHECK(normal.y == doctest::Approx(1.0f).epsilon(0.001));
    // Straight down on the top of the hill.
    REQUIRE(data.raycast(Ray{{32.0f, 30.0f, 32.0f}, {0.0f, -1.0f, 0.0f}}, 100.0f, distance));
    CHECK(distance == doctest::Approx(15.0f).epsilon(0.01));
    // Along the ground: stopped by the side of the hill.
    REQUIRE(data.raycast(Ray{{2.0f, 8.0f, 32.0f}, {1.0f, 0.0f, 0.0f}}, 100.0f, distance, &normal));
    const vec3 p = vec3(2.0f + distance, 8.0f, 32.0f);
    CHECK(p.x > 22.0f);
    CHECK(p.x < 32.0f);
    CHECK(std::abs(data.height(p.x, p.z) - 8.0f) < 0.1f);
    CHECK(normal.x < -0.1f);
    // Above everything, or too short: no hit.
    CHECK_FALSE(data.raycast(Ray{{2.0f, 20.0f, 32.0f}, {1.0f, 0.0f, 0.0f}}, 100.0f, distance));
    CHECK_FALSE(data.raycast(Ray{{8.0f, 30.0f, 8.0f}, {0.0f, -1.0f, 0.0f}}, 20.0f, distance));
    // From outside the footprint, diagonally in.
    REQUIRE(data.raycast(Ray{{-10.0f, 15.0f, 8.0f}, glm::normalize(vec3(1.0f, -0.5f, 0.0f))}, 100.0f, distance));
    CHECK((-10.0f + distance * glm::normalize(vec3(1.0f, -0.5f, 0.0f)).x) == doctest::Approx(10.0f).epsilon(0.01));
}

TEST_CASE("terrain: raise adds the brush's volume and lower takes it away") {
    TerrainData data = flat(129, 128.0f, 60.0f, 20.0f);
    const double before = volume(data);
    const TerrainBrush brush{.center = {64.0f, 64.0f}, .radius = 16.0f, .strength = 1.0f, .falloff = 0.5f};
    const TerrainRect touched = terrain::raise(data, brush, 4.0f);
    CHECK_FALSE(touched.empty());
    CHECK(data.height(64.0f, 64.0f) == doctest::Approx(24.0f).epsilon(0.001));
    CHECK(data.height(64.0f + 15.9f, 64.0f) < 20.3f);
    CHECK(data.height(64.0f + 17.5f, 64.0f) == doctest::Approx(20.0f).epsilon(0.0005));
    // The volume added is the integral of the brush weight times the amount.
    double expected = 0.0;
    for (int z = 0; z < 129; ++z)
        for (int x = 0; x < 129; ++x) expected += static_cast<double>(brush.weight(static_cast<float>(x), static_cast<float>(z))) * 4.0;
    const double added = volume(data) - before;
    CHECK(added == doctest::Approx(expected).epsilon(0.01));
    CHECK(added > 3.14159 * 8.0 * 8.0 * 4.0);        // more than the full-strength core
    CHECK(added < 3.14159 * 16.0 * 16.0 * 4.0);      // less than a cylinder of the whole radius
    // Half strength, half the volume.
    TerrainData half = flat(129, 128.0f, 60.0f, 20.0f);
    TerrainBrush weak = brush;
    weak.strength = 0.5f;
    terrain::raise(half, weak, 4.0f);
    CHECK((volume(half) - before) == doctest::Approx(added * 0.5).epsilon(0.01));
    // Lowering by the same amount gives the flat ground back.
    terrain::raise(data, brush, -4.0f);
    CHECK(volume(data) == doctest::Approx(before).epsilon(0.0005));
    // Off the terrain: nothing.
    CHECK(terrain::raise(data, {.center = {-500.0f, 0.0f}, .radius = 5.0f}, 1.0f).empty());
}

TEST_CASE("terrain: brush weight falls off toward the edge") {
    const TerrainBrush hard{.center = {0.0f, 0.0f}, .radius = 10.0f, .strength = 1.0f, .falloff = 0.0f};
    CHECK(hard.weight(9.9f, 0.0f) == doctest::Approx(1.0f));
    CHECK(hard.weight(10.1f, 0.0f) == doctest::Approx(0.0f));
    const TerrainBrush soft{.center = {0.0f, 0.0f}, .radius = 10.0f, .strength = 0.5f, .falloff = 1.0f};
    CHECK(soft.weight(0.0f, 0.0f) == doctest::Approx(1.0f)); // strength is applied by the tools
    float last = 1.0f;
    for (float d = 0.0f; d <= 10.0f; d += 0.5f) {
        const float w = soft.weight(d, 0.0f);
        CHECK(w <= last + 1.0e-5f);
        last = w;
    }
    CHECK(soft.weight(0.0f, 10.0f) == doctest::Approx(0.0f));
}

TEST_CASE("terrain: smooth reduces variance, flatten reaches the target, noise roughens") {
    TerrainData data = flat(129, 128.0f, 60.0f, 20.0f);
    const TerrainBrush brush{.center = {64.0f, 64.0f}, .radius = 20.0f, .strength = 1.0f, .falloff = 0.3f};
    const TerrainRect inner{54, 54, 75, 75};
    CHECK(variance(data, inner) < 1.0e-6);
    terrain::noise(data, brush, 5.0f, 0.2f, 3);
    const double rough = variance(data, inner);
    CHECK(rough > 0.2);
    // The same seed gives the same noise.
    TerrainData again = flat(129, 128.0f, 60.0f, 20.0f);
    terrain::noise(again, brush, 5.0f, 0.2f, 3);
    CHECK(again.rawHeight(64, 64) == data.rawHeight(64, 64));
    CHECK(again.rawHeight(60, 70) == data.rawHeight(60, 70));

    double last = rough;
    for (int i = 0; i < 6; ++i) {
        terrain::smooth(data, brush);
        const double v = variance(data, inner);
        CHECK(v < last);
        last = v;
    }
    CHECK(last < rough * 0.5);

    // Erosion never creates material and softens a cliff.
    TerrainData cliff = flat(65, 64.0f, 60.0f, 5.0f);
    std::vector<float> block(20 * 20, 30.0f);
    cliff.setHeights({22, 22, 42, 42}, block);
    const double cliffVolume = volume(cliff);
    const float step = cliff.sampleHeight(22, 30) - cliff.sampleHeight(21, 30);
    terrain::erode(cliff, {.center = {32.0f, 32.0f}, .radius = 40.0f, .strength = 1.0f, .falloff = 0.0f}, 10, 35.0f);
    CHECK(cliff.sampleHeight(22, 30) - cliff.sampleHeight(21, 30) < step);
    CHECK(volume(cliff) == doctest::Approx(cliffVolume).epsilon(0.01));

    // Flatten: full strength reaches the target in the core, half strength goes half way.
    terrain::flatten(data, brush, 31.0f);
    CHECK(data.height(64.0f, 64.0f) == doctest::Approx(31.0f).epsilon(0.001));
    CHECK(data.height(70.0f, 60.0f) == doctest::Approx(31.0f).epsilon(0.001));
    CHECK(variance(data, {60, 60, 69, 69}) < 1.0e-4);
    CHECK(data.height(64.0f + 25.0f, 64.0f) == doctest::Approx(20.0f).epsilon(0.001));
    TerrainData halfway = flat(129, 128.0f, 60.0f, 20.0f);
    TerrainBrush weak = brush;
    weak.strength = 0.5f;
    terrain::flatten(halfway, weak, 30.0f);
    CHECK(halfway.height(64.0f, 64.0f) == doctest::Approx(25.0f).epsilon(0.001));
    for (int i = 0; i < 30; ++i) terrain::flatten(halfway, weak, 30.0f);
    CHECK(halfway.height(64.0f, 64.0f) == doctest::Approx(30.0f).epsilon(0.001));
}

TEST_CASE("terrain: painted weights stay normalised") {
    TerrainData data(65, vec2(64.0f), 20.0f);
    auto sum = [&](int x, int z) {
        int s = 0;
        for (int l = 0; l < TerrainData::kMaxLayers; ++l) s += data.splat(x, z)[l];
        return s;
    };
    CHECK(data.splat(10, 10)[0] == 255);
    CHECK(data.dominantLayer(10.0f, 10.0f) == 0);
    const TerrainBrush brush{.center = {32.0f, 32.0f}, .radius = 12.0f, .strength = 0.4f, .falloff = 0.8f};
    terrain::paint(data, brush, 2);
    CHECK(data.layerWeight(2, 32.0f, 32.0f) == doctest::Approx(0.4f).epsilon(0.02));
    CHECK(data.layerWeight(0, 32.0f, 32.0f) == doctest::Approx(0.6f).epsilon(0.02));
    terrain::paint(data, {.center = {36.0f, 30.0f}, .radius = 9.0f, .strength = 0.7f, .falloff = 0.5f}, 5);
    terrain::paint(data, {.center = {28.0f, 35.0f}, .radius = 9.0f, .strength = 0.3f, .falloff = 0.2f}, 7);
    for (int i = 0; i < 12; ++i) terrain::paint(data, brush, 1);
    for (int z = 0; z < 65; ++z)
        for (int x = 0; x < 65; ++x) REQUIRE(sum(x, z) == 255);
    // Repeated strokes converge on the layer.
    CHECK(data.layerWeight(1, 32.0f, 32.0f) > 0.97f);
    CHECK(data.dominantLayer(32.0f, 32.0f) == 1);
    CHECK(data.dominantLayer(2.0f, 2.0f) == 0);
    // A layer out of range paints nothing.
    CHECK(terrain::paint(data, brush, 8).empty());
    CHECK(terrain::paint(data, brush, -1).empty());

    // setSplat rescales whatever it is given.
    std::vector<u8> raw(TerrainData::kMaxLayers, 0);
    raw[3] = 10;
    raw[4] = 30;
    data.setSplat({5, 5, 6, 6}, raw);
    CHECK(sum(5, 5) == 255);
    CHECK(data.splat(5, 5)[4] > data.splat(5, 5)[3] * 2);
    std::fill(raw.begin(), raw.end(), u8{0});
    data.setSplat({5, 5, 6, 6}, raw); // all zero: falls back to layer 0
    CHECK(sum(5, 5) == 255);

    // Rules paint by slope and height.
    TerrainData hills(65, vec2(64.0f), 40.0f);
    terrain::generateFbm(hills, {.seed = 5, .frequency = 0.03f});
    const terrain::TerrainPaintRule rules[] = {{.layer = 1, .minSlope = 25.0f, .blend = 0.5f}, {.layer = 2, .minHeight = 30.0f, .blend = 0.5f}};
    terrain::autoPaint(hills, rules);
    int steepRock = 0, steep = 0;
    for (int z = 1; z < 64; ++z)
        for (int x = 1; x < 64; ++x) {
            int s = 0;
            for (int l = 0; l < TerrainData::kMaxLayers; ++l) s += hills.splat(x, z)[l];
            REQUIRE(s == 255);
            const float fx = static_cast<float>(x), fz = static_cast<float>(z);
            if (hills.slope(fx, fz) > 32.0f && hills.height(fx, fz) < 28.0f) {
                ++steep;
                if (hills.dominantLayer(fx, fz) == 1) ++steepRock;
            }
            if (hills.slope(fx, fz) < 15.0f && hills.height(fx, fz) < 25.0f) CHECK(hills.dominantLayer(fx, fz) == 0);
        }
    if (steep > 0) CHECK(steepRock == steep);
}

TEST_CASE("terrain: dirty regions are tracked per channel") {
    TerrainData data(129, vec2(128.0f), 40.0f);
    const u64 h0 = data.revision(TerrainChannel::Height);
    const u64 s0 = data.revision(TerrainChannel::Splat);
    const u64 f0 = data.revision(TerrainChannel::Foliage);
    CHECK(data.dirtySince(TerrainChannel::Height, h0).empty());

    const TerrainBrush brush{.center = {20.0f, 30.0f}, .radius = 5.0f};
    const TerrainRect touched = terrain::raise(data, brush, 2.0f);
    CHECK(data.revision(TerrainChannel::Height) > h0);
    CHECK(data.revision(TerrainChannel::Splat) == s0);
    const TerrainRect dirty = data.dirtySince(TerrainChannel::Height, h0);
    CHECK(dirty == touched);
    CHECK(dirty.contains({16, 26, 25, 35}));
    CHECK(dirty.width() <= 13);
    CHECK(dirty.depth() <= 13);
    CHECK(terrain::brushRect(data, brush).contains(dirty));

    // A second stroke elsewhere: the union since the start, only itself since the first.
    const u64 h1 = data.revision(TerrainChannel::Height);
    const TerrainRect second = terrain::raise(data, {.center = {100.0f, 90.0f}, .radius = 3.0f}, 1.0f);
    CHECK(data.dirtySince(TerrainChannel::Height, h1) == second);
    CHECK(data.dirtySince(TerrainChannel::Height, h0) == touched.merged(second));
    CHECK(data.dirtySince(TerrainChannel::Height, data.revision(TerrainChannel::Height)).empty());

    // Painting touches only the weights; foliage only its own channel.
    terrain::paint(data, brush, 1);
    CHECK(data.dirtySince(TerrainChannel::Splat, s0).contains({17, 27, 24, 34}));
    CHECK(data.dirtySince(TerrainChannel::Height, data.revision(TerrainChannel::Height)).empty());
    data.addFoliage({.position = {40.0f, 0.0f, 40.0f}});
    CHECK(data.revision(TerrainChannel::Foliage) > f0);
    CHECK_FALSE(data.dirtySince(TerrainChannel::Foliage, f0).empty());

    // When the history runs out the whole terrain is reported.
    for (int i = 0; i < 400; ++i) terrain::raise(data, {.center = {60.0f, 60.0f}, .radius = 2.0f}, 0.01f);
    CHECK(data.dirtySince(TerrainChannel::Height, h0) == data.fullRect());
    const TerrainRect recent = data.dirtySince(TerrainChannel::Height, data.revision(TerrainChannel::Height) - 3);
    CHECK(recent.width() < 8);

    // Rect helpers.
    CHECK(TerrainRect{0, 0, 0, 5}.empty());
    CHECK((TerrainRect{2, 2, 4, 4}.merged({10, 1, 12, 3}) == TerrainRect{2, 1, 12, 4}));
    CHECK((TerrainRect{-5, -5, 500, 3}.clipped(data.fullRect()) == TerrainRect{0, 0, 129, 3}));
    CHECK(data.rectFor({10.2f, 10.2f}, {12.7f, 11.1f}).contains({11, 11, 13, 12}));

    // Changing the layout is its own signal.
    const u64 layout = data.layoutRevision();
    data.setResolution(65);
    CHECK(data.layoutRevision() != layout);
    CHECK(data.resolution() == 65);
    CHECK(data.height(20.0f, 30.0f) == doctest::Approx(2.0f).epsilon(0.1));
}

TEST_CASE("terrain: sidecar round trip and version check") {
    TempAssets tmp;
    TerrainData data(65, vec2(80.0f, 120.0f), 35.0f);
    terrain::generateFbm(data, {.seed = 9});
    terrain::paint(data, {.center = {30.0f, 40.0f}, .radius = 20.0f, .strength = 0.6f}, 3);
    terrain::paint(data, {.center = {50.0f, 70.0f}, .radius = 15.0f, .strength = 1.0f}, 6);
    FoliageLayer grass;
    grass.density = 0.2f;
    CHECK(terrain::scatterFoliage(data, 0, grass, 4) > 50);
    data.addFoliage({.position = {10.0f, 0.0f, 100.0f}, .scale = 1.5f, .rotation = 2.0f, .layer = 2});

    const std::string path = (tmp.dir / "valley.terrain").string();
    REQUIRE(data.save(path));
    TerrainData loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.resolution() == 65);
    CHECK(loaded.size().x == doctest::Approx(80.0f));
    CHECK(loaded.size().y == doctest::Approx(120.0f));
    CHECK(loaded.heightScale() == doctest::Approx(35.0f));
    CHECK(std::equal(data.rawHeights().begin(), data.rawHeights().end(), loaded.rawHeights().begin(), loaded.rawHeights().end()));
    CHECK(std::equal(data.rawSplat().begin(), data.rawSplat().end(), loaded.rawSplat().begin(), loaded.rawSplat().end()));
    REQUIRE(loaded.foliageCount() == data.foliageCount());
    CHECK(loaded.foliageCount(2) == 1);
    CHECK(loaded.foliageCellsPerSide() == data.foliageCellsPerSide());
    for (int c = 0; c < data.foliageCellsPerSide() * data.foliageCellsPerSide(); ++c) CHECK(loaded.foliageCell(c) == data.foliageCell(c));
    CHECK(loaded.serialize() == data.serialize());

    // A newer version, a wrong magic, a truncated file and a missing file are refused and leave the data alone.
    std::vector<u8> bytes = data.serialize();
    REQUIRE(bytes.size() > 32);
    std::vector<u8> newer = bytes;
    newer[4] = static_cast<u8>(TerrainData::kFileVersion + 1);
    TerrainData keep = flat(33, 32.0f, 10.0f, 4.0f);
    CHECK_FALSE(keep.deserialize(newer));
    std::vector<u8> wrongMagic = bytes;
    wrongMagic[0] = 'X';
    CHECK_FALSE(keep.deserialize(wrongMagic));
    std::vector<u8> cut(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(bytes.size() / 2));
    CHECK_FALSE(keep.deserialize(cut));
    CHECK_FALSE(keep.deserialize({}));
    CHECK_FALSE(keep.load((tmp.dir / "missing.terrain").string()));
    CHECK(keep.resolution() == 33);
    CHECK(keep.height(10.0f, 10.0f) == doctest::Approx(4.0f).epsilon(0.001));
    CHECK(keep.deserialize(bytes));
    CHECK(keep.resolution() == 65);
}

TEST_CASE("terrain: heightmap import resamples 16 bit images") {
    TerrainData data(33, vec2(32.0f), 50.0f);
    // A 5 x 5 ramp along x: black on the left, white on the right.
    std::vector<u16> pixels(25);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 5; ++x) pixels[static_cast<size_t>(y) * 5 + static_cast<size_t>(x)] = static_cast<u16>(x * 65535 / 4);
    data.setHeightsFromImage(pixels, 5, 5);
    CHECK(data.height(0.0f, 10.0f) == doctest::Approx(0.0f));
    CHECK(data.height(32.0f, 10.0f) == doctest::Approx(50.0f).epsilon(0.001));
    CHECK(data.height(16.0f, 3.0f) == doctest::Approx(25.0f).epsilon(0.001));
    CHECK(data.height(8.0f, 30.0f) == doctest::Approx(12.5f).epsilon(0.001));
    const u8 junk[] = {1, 2, 3, 4, 5};
    CHECK_FALSE(data.importHeightmap(junk));
    CHECK_FALSE(data.importHeightmapFile("/no/such/heightmap.png"));
    CHECK(data.height(32.0f, 10.0f) == doctest::Approx(50.0f).epsilon(0.001));
}

TEST_CASE("terrain: LOD selection covers the terrain once, balanced") {
    TerrainData data(513, vec2(512.0f), 60.0f);
    terrain::generateFbm(data, {.seed = 2});
    CHECK(data.chunksPerSide() == 16);
    CHECK(data.chunkLevels() == 5);

    for (const vec3& cam : {vec3(40.0f, 20.0f, 60.0f), vec3(256.0f, 30.0f, 256.0f), vec3(-300.0f, 10.0f, 900.0f), vec3(511.0f, 5.0f, 1.0f)}) {
        std::vector<TerrainChunk> chunks;
        terrain::selectChunks(data, cam, 1.0f, chunks);
        REQUIRE_FALSE(chunks.empty());
        // Coverage: every finest-level cell exactly once.
        std::vector<int> level(16 * 16, -1);
        for (const TerrainChunk& c : chunks) {
            const int span = 1 << c.level;
            CHECK(c.sampleX() == c.x * span * 32);
            CHECK(c.step() == span);
            for (int z = c.z * span; z < (c.z + 1) * span; ++z)
                for (int x = c.x * span; x < (c.x + 1) * span; ++x) {
                    REQUIRE(x < 16);
                    REQUIRE(z < 16);
                    REQUIRE(level[static_cast<size_t>(z) * 16 + static_cast<size_t>(x)] == -1);
                    level[static_cast<size_t>(z) * 16 + static_cast<size_t>(x)] = c.level;
                }
            // The height range holds every sample of the chunk.
            float lo = 0.0f, hi = 0.0f;
            data.chunkRange(c.level, c.x, c.z, lo, hi);
            CHECK(c.minHeight == doctest::Approx(lo));
            CHECK(c.maxHeight == doctest::Approx(hi));
            const float mid = data.sampleHeight(c.sampleX() + 16 * span, c.sampleZ() + 16 * span);
            CHECK(mid >= lo - 1.0e-3f);
            CHECK(mid <= hi + 1.0e-3f);
            const AABB b = terrain::chunkBounds(data, c);
            CHECK(b.max.x - b.min.x == doctest::Approx(32.0f * static_cast<float>(span)));
        }
        for (int v : level) REQUIRE(v >= 0);
        // Balance: neighbours differ by at most one level, and the stitch flags say exactly where the neighbour is coarser.
        auto at = [&](int x, int z) { return (x < 0 || z < 0 || x >= 16 || z >= 16) ? -1 : level[static_cast<size_t>(z) * 16 + static_cast<size_t>(x)]; };
        for (const TerrainChunk& c : chunks) {
            const int span = 1 << c.level;
            const int x0 = c.x * span, z0 = c.z * span;
            const int neighbours[4] = {at(x0 - 1, z0), at(x0 + span, z0), at(x0, z0 - 1), at(x0, z0 + span)};
            const u8 bits[4] = {kStitchMinX, kStitchMaxX, kStitchMinZ, kStitchMaxZ};
            for (int i = 0; i < 4; ++i) {
                if (neighbours[i] < 0) {
                    CHECK((c.stitch & bits[i]) == 0);
                    continue;
                }
                CHECK(std::abs(neighbours[i] - c.level) <= 1);
                CHECK(((c.stitch & bits[i]) != 0) == (neighbours[i] > c.level));
            }
        }
        // Near the camera the detail is finest; far away it is not.
        if (cam.x > 0.0f && cam.x < 512.0f && cam.z > 0.0f && cam.z < 512.0f)
            CHECK(at(static_cast<int>(cam.x) / 32, static_cast<int>(cam.z) / 32) == 0);
    }
    std::vector<TerrainChunk> near, far, detailed;
    terrain::selectChunks(data, {256.0f, 30.0f, 256.0f}, 1.0f, near);
    terrain::selectChunks(data, {256.0f, 5000.0f, 256.0f}, 1.0f, far);
    terrain::selectChunks(data, {256.0f, 30.0f, 256.0f}, 3.0f, detailed);
    CHECK(far.size() == 1);
    CHECK(far[0].level == 4);
    CHECK(near.size() > far.size());
    CHECK(detailed.size() > near.size());
    CHECK(near.size() < 256);
}

TEST_CASE("terrain: patch index buffers are crack free") {
    constexpr int kQuads = TerrainData::kPatchQuads;
    constexpr int kVerts = kQuads + 1;
    for (int stitch = 0; stitch < 16; ++stitch) {
        const std::vector<u16> indices = terrain::patchIndices(kQuads, static_cast<u8>(stitch));
        REQUIRE(indices.size() % 3 == 0);
        REQUIRE_FALSE(indices.empty());
        std::map<std::pair<int, int>, int> edges; // directed edge -> uses
        std::set<int> used;
        double area = 0.0;
        for (size_t i = 0; i < indices.size(); i += 3) {
            int v[3];
            vec2 p[3];
            for (int k = 0; k < 3; ++k) {
                v[k] = indices[i + static_cast<size_t>(k)];
                REQUIRE(v[k] < kVerts * kVerts);
                p[k] = vec2(static_cast<float>(v[k] % kVerts), static_cast<float>(v[k] / kVerts));
                used.insert(v[k]);
            }
            // Counter-clockwise seen from +Y (x right, z toward the viewer): negative in the xz plane's 2D cross.
            const float cross = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x);
            REQUIRE(cross < 0.0f);
            area += static_cast<double>(-cross) * 0.5;
            for (int k = 0; k < 3; ++k) ++edges[{v[k], v[(k + 1) % 3]}];
        }
        // The triangles tile the patch exactly.
        CHECK(area == doctest::Approx(static_cast<double>(kQuads * kQuads)));
        // Every cell outside a stitched block shares the same diagonal as Jolt's height field.
        for (int z = 0; z < kQuads; ++z)
            for (int x = 0; x < kQuads; ++x) {
                if ((x < 2 && (stitch & kStitchMinX)) || (x >= kQuads - 2 && (stitch & kStitchMaxX)) ||
                    (z < 2 && (stitch & kStitchMinZ)) || (z >= kQuads - 2 && (stitch & kStitchMaxZ))) continue;
                const int a = z * kVerts + x, c = a + kVerts + 1;
                REQUIRE(edges.count({a, c}) == 1);
                REQUIRE(edges.count({c, a}) == 1);
            }
        // Watertight inside: every directed edge once, and its opposite exists unless it lies on the border.
        auto onBorder = [&](int a, int b) {
            const int ax = a % kVerts, az = a / kVerts, bx = b % kVerts, bz = b / kVerts;
            return (ax == 0 && bx == 0) || (ax == kQuads && bx == kQuads) || (az == 0 && bz == 0) || (az == kQuads && bz == kQuads);
        };
        for (const auto& [edge, count] : edges) {
            REQUIRE(count == 1);
            if (!onBorder(edge.first, edge.second)) REQUIRE(edges.count({edge.second, edge.first}) == 1);
            else REQUIRE(edges.count({edge.second, edge.first}) == 0);
        }
        if (!stitch) {
            // Both triangles must share the height field's diagonal, even on odd cells.
            for (int z = 0; z < kQuads; ++z)
                for (int x = 0; x < kQuads; ++x) {
                    const int a = z * kVerts + x;
                    REQUIRE(edges.count({a, a + kVerts + 1}) == 1);
                }
        }
        // A stitched edge uses only even vertices (those the coarser neighbour has); the others use all.
        auto edgeVertex = [&](int side, int i) {
            switch (side) {
            case 0: return i * kVerts;                 // min x
            case 1: return i * kVerts + kQuads;        // max x
            case 2: return i;                          // min z
            default: return kQuads * kVerts + i;       // max z
            }
        };
        for (int side = 0; side < 4; ++side)
            for (int i = 1; i < kQuads; ++i) {
                const bool stitched = (stitch & (1 << side)) != 0;
                const bool present = used.count(edgeVertex(side, i)) != 0;
                if (i % 2 == 0) CHECK(present);
                else CHECK(present == !stitched);
            }
    }
}

TEST_CASE("terrain: foliage placement respects slope, height and material, and is deterministic") {
    TerrainData data = flat(129, 128.0f, 60.0f, 10.0f);
    // East half: a steep ramp. A high plateau in the north-west. Layer 1 painted in the south-west.
    std::vector<float> h(data.fullRect().count(), 10.0f);
    for (int z = 0; z < 129; ++z)
        for (int x = 0; x < 129; ++x) {
            float v = 10.0f;
            if (x > 70) v = 10.0f + static_cast<float>(x - 70) * 0.9f;
            else if (z < 40 && x < 50) v = 40.0f;
            h[static_cast<size_t>(z) * 129 + static_cast<size_t>(x)] = v;
        }
    data.setHeights(data.fullRect(), h);
    terrain::paint(data, {.center = {25.0f, 100.0f}, .radius = 18.0f, .strength = 1.0f, .falloff = 0.0f}, 1);

    FoliageLayer layer;
    layer.density = 0.5f;
    layer.scale = {0.5f, 2.0f};
    layer.slope = {0.0f, 20.0f};
    layer.height = {5.0f, 20.0f};
    layer.layerMask = 1u << 0;
    CHECK(terrain::foliageAllowed(data, layer, 60.0f, 80.0f));
    CHECK_FALSE(terrain::foliageAllowed(data, layer, 100.0f, 80.0f)); // too steep
    CHECK_FALSE(terrain::foliageAllowed(data, layer, 20.0f, 20.0f));  // too high
    CHECK_FALSE(terrain::foliageAllowed(data, layer, 25.0f, 100.0f)); // wrong material
    CHECK_FALSE(terrain::foliageAllowed(data, layer, -5.0f, 80.0f));  // off the terrain

    const int placed = terrain::scatterFoliage(data, 0, layer, 42);
    CHECK(placed > 500);
    CHECK(data.foliageCount() == static_cast<size_t>(placed));
    int checked = 0;
    data.forEachFoliage([&](const FoliageInstance& f) {
        ++checked;
        CHECK(f.layer == 0);
        CHECK(terrain::foliageAllowed(data, layer, f.position.x, f.position.z));
        CHECK(data.slope(f.position.x, f.position.z) <= 20.5f);
        CHECK(f.position.y == doctest::Approx(data.height(f.position.x, f.position.z)).epsilon(0.001));
        CHECK(f.position.y <= 20.0f);
        CHECK(f.scale >= 0.5f);
        CHECK(f.scale <= 2.0f);
        CHECK(data.dominantLayer(f.position.x, f.position.z) == 0);
        CHECK(data.foliageCellAt(f.position.x, f.position.z) >= 0);
    });
    CHECK(checked == placed);

    // Same seed, same instances; another seed, others.
    TerrainData twin = data;
    twin.clearFoliage();
    CHECK(twin.foliageCount() == 0);
    CHECK(terrain::scatterFoliage(twin, 0, layer, 42) == placed);
    for (int c = 0; c < data.foliageCellsPerSide() * data.foliageCellsPerSide(); ++c) REQUIRE(twin.foliageCell(c) == data.foliageCell(c));
    terrain::scatterFoliage(twin, 0, layer, 43);
    bool differs = twin.foliageCount() != data.foliageCount();
    for (int c = 0; !differs && c < data.foliageCellsPerSide() * data.foliageCellsPerSide(); ++c) differs = !(twin.foliageCell(c) == data.foliageCell(c));
    CHECK(differs);

    // The brush: about density * area, only inside the radius; deterministic too.
    TerrainData a = data, b = data;
    a.clearFoliage();
    b.clearFoliage();
    const TerrainBrush brush{.center = {60.0f, 80.0f}, .radius = 8.0f, .strength = 1.0f, .falloff = 0.0f};
    const int na = terrain::placeFoliage(a, brush, 1, layer, 7);
    CHECK(na == terrain::placeFoliage(b, brush, 1, layer, 7));
    CHECK(na > 60);
    CHECK(na < 140); // 0.5 * pi * 64 ~ 100
    for (int c = 0; c < a.foliageCellsPerSide() * a.foliageCellsPerSide(); ++c) REQUIRE(a.foliageCell(c) == b.foliageCell(c));
    a.forEachFoliage([&](const FoliageInstance& f) {
        CHECK(f.layer == 1);
        CHECK(glm::distance(vec2(f.position.x, f.position.z), brush.center) <= 8.01f);
    });
    // Nothing lands on forbidden ground.
    CHECK(terrain::placeFoliage(a, {.center = {110.0f, 80.0f}, .radius = 6.0f, .strength = 1.0f, .falloff = 0.0f}, 1, layer, 7) == 0);

    // Erase: by layer, then everything; instances follow the ground when it is sculpted.
    CHECK(terrain::eraseFoliage(a, brush, 0) == 0);
    a.addFoliage({.position = {60.0f, 0.0f, 80.0f}, .layer = 3});
    CHECK(a.foliageCount(3) == 1);
    terrain::raise(a, {.center = {60.0f, 80.0f}, .radius = 6.0f}, 3.0f);
    bool followed = false;
    a.forEachFoliage([&](const FoliageInstance& f) {
        if (f.layer == 3) followed = std::abs(f.position.y - 13.0f) < 0.05f;
    });
    CHECK(followed);
    CHECK(terrain::eraseFoliage(a, {.center = {60.0f, 80.0f}, .radius = 4.0f}, 1) > 0);
    CHECK(a.foliageCount(3) == 1);
    CHECK(terrain::eraseFoliage(a, brush) > 0);
    CHECK(a.foliageCount() == 0);

    // Deleting a layer renumbers the ones above it.
    b.addFoliage({.position = {60.0f, 0.0f, 80.0f}, .layer = 2});
    b.removeFoliageLayer(1);
    CHECK(b.foliageCount() == 1);
    CHECK(b.foliageCount(1) == 1);
}

TEST_CASE("terrain: region capture and restore undo a stroke") {
    TerrainData data(129, vec2(128.0f), 40.0f);
    terrain::generateFbm(data, {.seed = 4});
    FoliageLayer grass;
    grass.density = 0.05f;
    terrain::scatterFoliage(data, 0, grass, 1);
    const std::vector<u8> original = data.serialize();

    // A stroke: several dabs of different tools; the undo record is the union of what they touched.
    const TerrainBrush dabs[] = {{.center = {40.0f, 40.0f}, .radius = 9.0f}, {.center = {46.0f, 43.0f}, .radius = 9.0f}, {.center = {52.0f, 47.0f}, .radius = 9.0f}};
    TerrainRect touched;
    for (const TerrainBrush& b : dabs) touched = touched.merged(terrain::brushRect(data, b));
    const TerrainRegion before = data.capture(touched);
    CHECK(before.rect == touched);
    CHECK(before.heights.size() == touched.count());
    CHECK(before.splat.size() == touched.count() * TerrainData::kMaxLayers);
    CHECK(before.bytes() > touched.count() * 2);
    for (const TerrainBrush& b : dabs) {
        terrain::raise(data, b, 3.0f);
        terrain::paint(data, b, 2);
        terrain::eraseFoliage(data, b);
    }
    terrain::placeFoliage(data, dabs[1], 1, grass, 9);
    const TerrainRegion after = data.capture(touched);
    const std::vector<u8> sculpted = data.serialize();
    CHECK(sculpted != original);

    const u64 revision = data.revision(TerrainChannel::Height);
    data.restore(before); // undo
    CHECK(data.serialize() == original);
    CHECK(data.dirtySince(TerrainChannel::Height, revision) == touched); // consumers re-upload just that
    data.restore(after); // redo
    CHECK(data.serialize() == sculpted);
    data.restore(before);
    CHECK(data.serialize() == original);
}

TEST_CASE("terrain: neighbouring tiles meet at the shared edge") {
    TerrainData a(65, vec2(64.0f), 40.0f), b(65, vec2(64.0f), 40.0f);
    terrain::generateFbm(a, {.seed = 1});
    terrain::generateFbm(b, {.seed = 2});
    terrain::matchEdges(a, b, 0); // b at +X of a
    for (int z = 0; z < 65; ++z) REQUIRE(a.rawHeight(64, z) == b.rawHeight(0, z));
    TerrainData c(65, vec2(64.0f), 40.0f);
    terrain::generateFbm(c, {.seed = 3});
    terrain::matchEdges(a, c, 1); // c at +Z of a
    for (int x = 0; x < 65; ++x) REQUIRE(a.rawHeight(x, 64) == c.rawHeight(x, 0));
}

TEST_CASE("terrain: world queries find the terrain under a position") {
    World world;
    Entity e = addHillTerrain(world, {100.0f, 5.0f, -32.0f});
    TerrainData& data = world.get<Terrain>(e).ensureData();
    terrain::raise(data, {.center = {32.0f, 32.0f}, .radius = 12.0f, .strength = 1.0f, .falloff = 1.0f}, 12.0f);
    CHECK(terrain::findAt(world, 132.0f, 0.0f) == e);
    CHECK(terrain::findAt(world, 0.0f, 0.0f) == kNullEntity);
    CHECK(terrain::origin(world, e).x == doctest::Approx(100.0f));
    CHECK(terrain::height(world, 132.0f, 0.0f) == doctest::Approx(5.0f + 14.0f).epsilon(0.001));
    CHECK(terrain::height(world, 104.0f, -20.0f) == doctest::Approx(7.0f).epsilon(0.001));
    CHECK(terrain::height(world, 0.0f, 0.0f, -99.0f) == doctest::Approx(-99.0f));
    CHECK(terrain::normal(world, 104.0f, -20.0f).y == doctest::Approx(1.0f));
    CHECK(terrain::normal(world, 126.0f, 0.0f).x < -0.1f);
    const terrain::TerrainHit hit = terrain::raycast(world, Ray{{104.0f, 50.0f, -20.0f}, {0.0f, -1.0f, 0.0f}}, 100.0f);
    REQUIRE(hit);
    CHECK(hit.entity == e);
    CHECK(hit.point.y == doctest::Approx(7.0f).epsilon(0.001));
    CHECK(hit.distance == doctest::Approx(43.0f).epsilon(0.001));
    CHECK_FALSE(terrain::raycast(world, Ray{{0.0f, 50.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 100.0f));
}

TEST_CASE("terrain: physics raycasts hit the height field, also after a sculpt") {
    World world;
    PhysicsWorld physics(world);
    Entity e = addHillTerrain(world);
    physics.step(kDt);
    // The component gave its entity a static height field body.
    REQUIRE(world.has<RigidBody>(e));
    REQUIRE(world.has<CollisionShape>(e));
    CHECK(world.get<RigidBody>(e).type == RigidBody::Type::Static);
    CHECK(world.get<CollisionShape>(e).type == CollisionShape::Type::HeightField);
    CHECK(physics.bodyCount() == 1);

    const Ray down{{3.0f, 40.0f, -4.0f}, {0.0f, -1.0f, 0.0f}};
    RayHit hit = physics.raycast(down, 100.0f);
    REQUIRE(hit);
    CHECK(hit.entity == e);
    CHECK(hit.point.y == doctest::Approx(2.0f).epsilon(0.02));
    CHECK(hit.normal.y > 0.99f);
    // Also near the far corner (the whole footprint is covered) and not beyond it.
    RayHit corner = physics.raycast(Ray{{31.5f, 40.0f, 31.5f}, {0.0f, -1.0f, 0.0f}}, 100.0f);
    REQUIRE(corner);
    CHECK(corner.point.y == doctest::Approx(2.0f).epsilon(0.02));
    CHECK_FALSE(physics.raycast(Ray{{33.0f, 40.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 100.0f));

    // Sculpt a hill: the body follows at the next step.
    TerrainData& data = world.get<Terrain>(e).ensureData();
    terrain::raise(data, {.center = {35.0f, 28.0f}, .radius = 10.0f, .strength = 1.0f, .falloff = 1.0f}, 9.0f);
    physics.step(kDt);
    hit = physics.raycast(down, 100.0f);
    REQUIRE(hit);
    CHECK(hit.entity == e);
    CHECK(hit.point.y == doctest::Approx(11.0f).epsilon(0.02));
    CHECK(hit.point.y == doctest::Approx(terrain::height(world, 3.0f, -4.0f)).epsilon(0.02));
    CHECK(physics.bodyCount() == 1);

    // While a stroke is in progress the body waits; it catches up when the stroke ends.
    data.beginEdit();
    terrain::raise(data, {.center = {35.0f, 28.0f}, .radius = 10.0f, .strength = 1.0f, .falloff = 1.0f}, 5.0f);
    physics.step(kDt);
    hit = physics.raycast(down, 100.0f);
    REQUIRE(hit);
    CHECK(hit.point.y == doctest::Approx(11.0f).epsilon(0.02));
    data.endEdit();
    physics.step(kDt);
    hit = physics.raycast(down, 100.0f);
    REQUIRE(hit);
    CHECK(hit.point.y == doctest::Approx(16.0f).epsilon(0.02));

    // A dynamic box dropped on it comes to rest on the surface.
    Entity box = world.create(Transform{{-20.0f, 5.0f, -20.0f}});
    world.add<RigidBody>(box);
    world.add<CollisionShape>(box, CollisionShape::box(vec3(0.5f)));
    for (int i = 0; i < 180; ++i) physics.step(kDt);
    CHECK(world.get<Transform>(box).position.y == doctest::Approx(2.5f).epsilon(0.05));

    // Tree colliders are part of the body.
    Terrain& t = world.get<Terrain>(e);
    FoliageLayer trees;
    trees.mesh = "builtin:tree";
    trees.collider = true;
    trees.colliderRadius = 0.5f;
    trees.colliderHeight = 4.0f;
    t.foliage = {trees};
    data.addFoliage({.position = {10.0f, 0.0f, 10.0f}, .scale = 1.0f, .layer = 0}); // world (-22, 2, -22)
    physics.step(kDt);
    RayHit trunk = physics.raycast(Ray{{-30.0f, 4.0f, -22.0f}, {1.0f, 0.0f, 0.0f}}, 20.0f);
    REQUIRE(trunk);
    CHECK(trunk.entity == e);
    CHECK(trunk.point.x == doctest::Approx(-22.5f).epsilon(0.02));

    // Collision off: the body goes.
    t.collision = false;
    physics.step(kDt);
    CHECK_FALSE(physics.raycast(down, 100.0f));
}

TEST_CASE("terrain: the body the physics added survives a scene round trip") {
    registerBuiltinComponents();
    World world;
    Entity e = addHillTerrain(world);
    terrain::raise(world.get<Terrain>(e).ensureData(), {.center = {32.0f, 32.0f}, .radius = 10.0f}, 6.0f);
    {
        PhysicsWorld physics(world);
        physics.step(kDt);
        REQUIRE(world.has<CollisionShape>(e));
    }
    // No sidecar path: the copy starts flat, and its height field is rebuilt from that.
    const std::string text = sceneToString(world);
    World loaded;
    REQUIRE(sceneFromString(text, loaded).ok());
    PhysicsWorld physics(loaded);
    physics.step(kDt);
    CHECK(physics.bodyCount() == 1);
    const RayHit hit = physics.raycast(Ray{{0.0f, 40.0f, 0.0f}, {0.0f, -1.0f, 0.0f}}, 100.0f);
    REQUIRE(hit);
    CHECK(hit.point.y == doctest::Approx(terrain::height(loaded, 0.0f, 0.0f)).epsilon(0.02));
}

TEST_CASE("terrain: the character controller walks on it") {
    World world;
    PhysicsWorld physics(world);
    Entity e = addHillTerrain(world);
    TerrainData& data = world.get<Terrain>(e).ensureData();
    terrain::raise(data, {.center = {32.0f, 32.0f}, .radius = 14.0f, .strength = 1.0f, .falloff = 1.0f}, 4.0f);
    physics.step(kDt);
    CharacterController player(physics, {-12.0f, 2.5f, 0.0f});
    for (int i = 0; i < 30; ++i) {
        player.fixedUpdate(vec3(0.0f), false, kDt);
        physics.step(kDt);
    }
    CHECK(player.feet().y == doctest::Approx(terrain::height(world, -12.0f, 0.0f)).epsilon(0.05));
    // Walk over the hill along +X.
    float highest = 0.0f;
    for (int i = 0; i < 360; ++i) {
        player.fixedUpdate(vec3(4.0f, 0.0f, 0.0f), false, kDt);
        physics.step(kDt);
        const vec3 feet = player.feet();
        highest = std::max(highest, feet.y);
        REQUIRE(std::abs(feet.y - terrain::height(world, feet.x, feet.z)) < 0.35f);
    }
    CHECK(player.feet().x > 8.0f);
    CHECK(highest > 5.5f);
}

TEST_CASE("terrain: navigation paths over a hill and marks sculpted tiles dirty") {
    Scene scene;
    World& world = scene.world();
    Entity e = addHillTerrain(world);
    TerrainData& data = world.get<Terrain>(e).ensureData();
    // A gentle hill (walkable) in the middle.
    terrain::raise(data, {.center = {32.0f, 32.0f}, .radius = 20.0f, .strength = 1.0f, .falloff = 1.0f}, 5.0f);
    scene.physics().step(kDt);
    Navigation& nav = scene.navigation();
    NavMeshSettings settings;
    settings.cellSize = 0.5f;
    settings.cellHeight = 0.25f;
    settings.maxSlopeDegrees = 45.0f;
    settings.maxClimb = 0.6f;
    REQUIRE(nav.build(settings));
    CHECK(nav.polygonCount() > 0);

    const vec3 from{-24.0f, 2.0f, 0.0f}, to{24.0f, 2.0f, 0.0f};
    auto top = nav.nearestPoint({0.0f, 7.0f, 0.0f}, vec3(1.0f, 3.0f, 1.0f));
    REQUIRE(top);
    CHECK(top->y == doctest::Approx(terrain::height(world, top->x, top->z)).epsilon(0.1));
    CHECK(top->y > 6.0f);
    const std::vector<vec3> path = nav.findPath(from, to);
    REQUIRE(path.size() >= 2);
    CHECK(glm::distance(path.front(), from) < 0.6f);
    CHECK(glm::distance(path.back(), to) < 0.6f);
    // The path stays on the ground and near the straight line (over the hill, not around it).
    float length = 0.0f;
    for (size_t i = 0; i < path.size(); ++i) {
        CHECK(std::abs(path[i].y - terrain::height(world, path[i].x, path[i].z)) < 0.8f);
        if (i > 0) length += glm::distance(path[i - 1], path[i]);
    }
    CHECK(length < 56.0f);
    const std::vector<vec3> overTop = nav.findPath(from, *top);
    REQUIRE(overTop.size() >= 2);
    CHECK(overTop.back().y > 6.0f);

    // Sculpting marks the tiles under the stroke dirty; after the rebuild a wall blocks the way.
    CHECK(nav.dirtyTileCount() == 0);
    std::vector<float> wall(static_cast<size_t>(4) * 65, 25.0f);
    data.setHeights({30, 0, 34, 65}, wall); // a 25 m ridge across the whole terrain at x = 0
    scene.physics().step(kDt);
    nav.step(kDt);
    CHECK((nav.dirtyTileCount() > 0 || nav.findPath(from, to).empty()));
    for (int i = 0; i < 600 && nav.dirtyTileCount() > 0; ++i) nav.step(kDt);
    CHECK(nav.dirtyTileCount() == 0);
    CHECK(nav.findPath(from, to).empty());
    CHECK(world.get<Terrain>(e).navDirty.empty());
}

TEST_CASE("terrain: Luau bindings") {
    World world;
    PhysicsWorld physics(world);
    ScriptEngine scripts(world, physics);
    Entity e = addHillTerrain(world);
    TerrainData& data = world.get<Terrain>(e).ensureData();
    REQUIRE(scripts.run(R"(
        assert(type(terrain) == "table")
        local h = terrain.height(vec3(0, 0, 0))
        assert(math.abs(h - 2) < 0.01, "height " .. tostring(h))
        assert(math.abs(terrain.height(5, -7) - 2) < 0.01)
        assert(terrain.height(vec3(500, 0, 0)) == nil)
        local n = terrain.normal(vec3(0, 0, 0))
        assert(math.abs(n.y - 1) < 0.001)
        assert(terrain.layer(vec3(0, 0, 0)) == 0)
        assert(terrain.layer(900, 900) == nil)

        assert(terrain.raise(vec3(0, 0, 0), 8, 3) == true)
        assert(math.abs(terrain.height(vec3(0, 0, 0)) - 5) < 0.01)
        assert(terrain.raise(vec3(500, 0, 0), 8, 3) == false)
        assert(terrain.raise(vec3(0, 0, 0), 8, -1) == true)
        assert(math.abs(terrain.height(0, 0) - 4) < 0.01)

        local hit = terrain.raycast(vec3(0, 30, 0), vec3(0, -1, 0), 100)
        assert(hit ~= nil)
        assert(math.abs(hit.distance - 26) < 0.05)
        assert(math.abs(hit.point.y - 4) < 0.05)
        assert(hit.normal.y > 0.9)
        assert(hit.entity ~= nil)
        assert(terrain.raycast(vec3(0, 30, 0), vec3(0, 1, 0)) == nil)
        assert(not pcall(terrain.raycast, vec3(0, 30, 0), vec3(0, 0, 0)))

        assert(terrain.flatten(vec3(10, 9, 10), 4) == true)
        assert(math.abs(terrain.height(10, 10) - 9) < 0.02)
        assert(terrain.paint(vec3(-10, 0, -10), 5, 2) == true)
        assert(terrain.layer(vec3(-10, 0, -10)) == 2)
        local rim = terrain.height(13.5, 10)
        assert(terrain.smooth(vec3(10, 0, 10), 6, 1) == true)
        assert(terrain.height(13.5, 10) ~= rim)
        assert(not pcall(terrain.height))
        assert(not pcall(terrain.raise, vec3(0, 0, 0), "wide", 1))
    )", "terrain"));
    CHECK(data.height(32.0f, 32.0f) == doctest::Approx(4.0f).epsilon(0.005));
    CHECK(data.dominantLayer(22.0f, 22.0f) == 2);
}

TEST_CASE("terrain: reflection round trip through a scene file with its sidecar") {
    TempAssets tmp;
    registerBuiltinComponents();
    const ComponentInfo* info = components().find("Terrain");
    REQUIRE(info);
    CHECK(info == components().find<Terrain>());
    CHECK(info->inAddMenu);
    CHECK(info->findField("Size") != nullptr);
    CHECK(info->findField("Height Scale") != nullptr);
    CHECK(info->findField("Resolution") != nullptr);
    CHECK(info->findField("Path") != nullptr);

    World world;
    Entity e = world.create(Transform{{-40.0f, 1.0f, 12.0f}}, "Valley");
    Terrain& t = world.add<Terrain>(e);
    t.size = {80.0f, 80.0f};
    t.heightScale = 25.0f;
    t.resolution = 65;
    t.path = "valley.terrain";
    t.layers = {TerrainLayer::builtin("grass", 3.0f), TerrainLayer::builtin("rock", 7.0f)};
    t.layers[1].heightBlend = 0.8f;
    t.layers[1].color = {0.5f, 0.6f, 0.7f};
    FoliageLayer pines;
    pines.name = "Pines";
    pines.mesh = "builtin:tree";
    pines.density = 0.01f;
    pines.collider = true;
    pines.slope = {0.0f, 22.0f};
    pines.layerMask = 0x3;
    t.foliage = {pines};
    t.lodDistance = 1.5f;
    t.triplanar = 0.25f;
    t.castShadows = false;
    TerrainData& data = t.ensureData();
    terrain::generateFbm(data, {.seed = 12});
    terrain::paint(data, {.center = {40.0f, 40.0f}, .radius = 15.0f}, 1);
    terrain::scatterFoliage(data, 0, pines, 3, 20.0f);
    REQUIRE(data.foliageCount() > 0);
    REQUIRE(t.save());
    CHECK(fs::exists(tmp.dir / "valley.terrain"));

    const std::string text = sceneToString(world);
    CHECK(text.find("valley.terrain") != std::string::npos);
    CHECK(text.size() < 8000); // the heights are in the sidecar, not in the scene
    World loaded;
    REQUIRE(sceneFromString(text, loaded).ok());
    Entity found = kNullEntity;
    for (Entity entity : loaded.view<Terrain>()) found = entity;
    REQUIRE(found != kNullEntity);
    Terrain& u = loaded.get<Terrain>(found);
    CHECK(u.size.x == doctest::Approx(80.0f));
    CHECK(u.heightScale == doctest::Approx(25.0f));
    CHECK(u.resolution == 65);
    CHECK(u.path == "valley.terrain");
    CHECK(u.layers == t.layers);
    CHECK(u.foliage == t.foliage);
    CHECK(u.lodDistance == doctest::Approx(1.5f));
    CHECK(u.triplanar == doctest::Approx(0.25f));
    CHECK_FALSE(u.castShadows);
    REQUIRE(u.dataIfAny());
    CHECK(u.dataIfAny()->serialize() == data.serialize());
    CHECK(terrain::height(loaded, 0.0f, 52.0f) == doctest::Approx(terrain::height(world, 0.0f, 52.0f)));

    // Changing the component's size / resolution is applied to the data by ensureData().
    u.heightScale = 50.0f;
    u.resolution = 33;
    const float before = u.dataIfAny()->height(40.0f, 40.0f);
    TerrainData& resized = u.ensureData();
    CHECK(resized.resolution() == 33);
    CHECK(resized.heightScale() == doctest::Approx(50.0f));
    CHECK(resized.height(40.0f, 40.0f) == doctest::Approx(before * 2.0f).epsilon(0.05));

    // A scene whose sidecar is missing still loads, with flat ground.
    fs::remove(tmp.dir / "valley.terrain");
    World bare;
    REQUIRE(sceneFromString(text, bare).ok());
    int bareCount = 0;
    for (Entity entity : bare.view<Terrain>()) {
        ++bareCount;
        Terrain& terrainComponent = bare.get<Terrain>(entity);
        CHECK(terrainComponent.ensureData().resolution() == 65);
        CHECK(terrainComponent.ensureData().foliageCount() == 0);
    }
    CHECK(bareCount == 1);
}

TEST_CASE("terrain: built-in layer textures and foliage meshes") {
    for (const std::string& kind : terrain::builtinLayerKinds()) {
        Image albedo, normal;
        REQUIRE(terrain::builtinLayerImages(kind, 32, albedo, normal));
        CHECK(albedo.width == 32);
        CHECK(albedo.pixels.size() == 32u * 32u * 4u);
        CHECK(normal.pixels.size() == 32u * 32u * 4u);
    }
    Image a, n;
    CHECK_FALSE(terrain::builtinLayerImages("lava", 32, a, n));
    const MeshData tuft = terrain::grassTuftMesh(1);
    CHECK(tuft.vertices.size() > 8);
    CHECK(tuft.indices.size() % 3 == 0);
    for (const std::string& kind : terrain::builtinFoliageKinds()) {
        std::vector<terrain::FoliagePartData> parts;
        REQUIRE(terrain::builtinFoliageMesh(kind, parts));
        CHECK_FALSE(parts.empty());
    }
}
