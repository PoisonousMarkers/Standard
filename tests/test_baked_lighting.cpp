#include <doctest/doctest.h>
#include "render/BakedLighting.h"
#include "render/Color.h"
#include "scene/SceneFile.h"
#include "scene/SettingsReflection.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace sd;

namespace {

// A cube map of 6 faces x size x size RGBA where every texel is fn(direction).
template <typename Fn> std::vector<float> makeCube(u32 size, Fn fn) {
    std::vector<float> data(static_cast<size_t>(6) * size * size * 4);
    for (int face = 0; face < 6; ++face)
        for (u32 y = 0; y < size; ++y)
            for (u32 x = 0; x < size; ++x) {
                const vec3 d = sh::cubeDirection(face, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, size);
                const vec3 c = fn(d);
                float* p = &data[((static_cast<size_t>(face) * size + y) * size + x) * 4];
                p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = 1.0f;
            }
    return data;
}

std::string tempPath(const char* name) {
    return (std::filesystem::temp_directory_path() / name).string();
}

BakedLighting sampleBake() {
    BakedLighting b;
    BakedReflectionProbe p;
    p.key = 7;
    p.position = {1.0f, 2.0f, 3.0f};
    p.size = 16;
    p.mips = 2;
    p.texels.resize(BakedReflectionProbe::texelCount(16, 2));
    for (size_t i = 0; i < p.texels.size(); ++i) p.texels[i] = floatToHalf(static_cast<float>(i % 97) * 0.125f);
    p.irradiance.c[0] = {0.5f, 0.25f, 0.125f};
    b.probes.push_back(p);
    p.key = 9;
    b.probes.push_back(p);
    b.volume.key = 3;
    b.volume.min = {-4.0f, 0.0f, -4.0f};
    b.volume.max = {4.0f, 3.0f, 4.0f};
    b.volume.counts = {3, 2, 2};
    b.volume.probes.resize(12);
    for (size_t i = 0; i < 12; ++i) b.volume.probes[i].c[0] = vec3(static_cast<float>(i));
    return b;
}

} // namespace

TEST_SUITE("baked lighting") {

TEST_CASE("SH: a constant radiance L gives irradiance pi * L in every direction") {
    SH9 s;
    const vec3 L(0.8f, 0.5f, 0.2f);
    // Integrate the constant over the sphere with the cube texels' solid angles.
    const auto cube = makeCube(16, [&](const vec3&) { return L; });
    s = sh::projectCube(cube.data(), 16);
    for (const vec3 n : {vec3(0, 1, 0), vec3(0, -1, 0), vec3(1, 0, 0), glm::normalize(vec3(1, 1, -1))}) {
        const vec3 e = sh::irradiance(s, n);
        CHECK(e.r == doctest::Approx(math::kPi * L.r).epsilon(1e-3));
        CHECK(e.g == doctest::Approx(math::kPi * L.g).epsilon(1e-3));
        CHECK(e.b == doctest::Approx(math::kPi * L.b).epsilon(1e-3));
    }
    // Only band 0 is non-zero for a constant.
    for (size_t i = 1; i < 9; ++i) CHECK(glm::length(s.c[i]) < 1e-3f);
}

TEST_CASE("SH: cube texel solid angles cover the sphere and directions follow the GPU face table") {
    for (u32 size : {1u, 4u, 32u}) {
        double total = 0.0;
        for (int face = 0; face < 6; ++face)
            for (u32 y = 0; y < size; ++y)
                for (u32 x = 0; x < size; ++x) total += sh::texelSolidAngle(x, y, size);
        CHECK(total == doctest::Approx(4.0 * math::kPi).epsilon(1e-4));
    }
    // Face centres point along +X -X +Y -Y +Z -Z; the top row of a side face looks up.
    const vec3 axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int face = 0; face < 6; ++face) CHECK(glm::length(sh::cubeDirection(face, 2.0f, 2.0f, 4) - axes[face]) < 1e-5f);
    CHECK(sh::cubeDirection(0, 2.0f, 0.0f, 4).y > 0.5f);
    CHECK(sh::cubeDirection(4, 2.0f, 4.0f, 4).y < -0.5f);
}

TEST_CASE("SH: a bright sky above and a dark ground give more light to surfaces facing up") {
    const auto cube = makeCube(16, [](const vec3& d) { return d.y > 0.0f ? vec3(1.0f) : vec3(0.05f); });
    const SH9 s = sh::projectCube(cube.data(), 16);
    const float up = sh::irradiance(s, {0, 1, 0}).r, down = sh::irradiance(s, {0, -1, 0}).r, side = sh::irradiance(s, {1, 0, 0}).r;
    CHECK(up > side);
    CHECK(side > down);
    // A sideways surface sees half sky, half ground: about the average.
    CHECK(side == doctest::Approx(math::kPi * 0.525f).epsilon(0.03));
    // Hemisphere of radiance 1 seen by the upward surface: irradiance pi (cosine-weighted), L2 rings a little.
    CHECK(up == doctest::Approx(math::kPi * (1.0f + 0.0f)).epsilon(0.08));
    // L1 keeps the up/down difference.
    const SH9 l1 = sh::toL1(s);
    CHECK(sh::irradiance(l1, {0, 1, 0}).r > sh::irradiance(l1, {0, -1, 0}).r);
}

TEST_CASE("SH: adding a sample and evaluating reconstructs a smooth lobe towards it") {
    SH9 s;
    sh::addSample(s, {0, 0, 1}, vec3(1.0f), 1.0f);
    CHECK(sh::evaluate(s, {0, 0, 1}).r > sh::evaluate(s, {1, 0, 0}).r);
    CHECK(sh::evaluate(s, {0, 0, 1}).r > sh::evaluate(s, {0, 0, -1}).r);
    // Irradiance (cosine-convolved) falls off smoothly away from the sample.
    CHECK(sh::irradiance(s, {0, 0, 1}).r > sh::irradiance(s, {1, 0, 0}).r);
    CHECK(sh::irradiance(s, {1, 0, 0}).r >= sh::irradiance(s, {0, 0, -1}).r);
    const SH9 half = sh::scaled(s, 0.5f);
    CHECK(sh::evaluate(half, {0, 0, 1}).r == doctest::Approx(sh::evaluate(s, {0, 0, 1}).r * 0.5f));
    const SH9 mid = sh::lerp(SH9{}, s, 0.25f);
    CHECK(mid.c[0].r == doctest::Approx(s.c[0].r * 0.25f));
}

TEST_CASE("half floats round-trip probe texel values") {
    for (float f : {0.0f, 1.0f, -2.5f, 0.125f, 1000.0f, 65504.0f, 1e-5f}) {
        const float back = halfToFloat(floatToHalf(f));
        CHECK(back == doctest::Approx(f).epsilon(2e-3));
    }
    CHECK(std::isinf(halfToFloat(floatToHalf(1e6f))));
    CHECK(halfToFloat(floatToHalf(-0.0f)) == 0.0f);
}

TEST_CASE("baked lighting: save and load keep probes and the light volume") {
    const BakedLighting b = sampleBake();
    const std::string path = tempPath("sd_test_bake.scene.lighting");
    std::string error;
    REQUIRE(b.save(path, &error));
    BakedLighting loaded;
    REQUIRE(BakedLighting::load(path, loaded, &error));
    REQUIRE(loaded.probes.size() == 2);
    CHECK(loaded.probes[0].key == 7);
    CHECK(loaded.probes[1].key == 9);
    CHECK(loaded.probes[0].position == vec3(1.0f, 2.0f, 3.0f));
    CHECK(loaded.probes[0].size == 16);
    CHECK(loaded.probes[0].mips == 2);
    CHECK(loaded.probes[0].texels == b.probes[0].texels);
    CHECK(loaded.probes[0].irradiance == b.probes[0].irradiance);
    CHECK(loaded.probes[0].valid());
    REQUIRE(loaded.volume.valid());
    CHECK(loaded.volume.key == 3);
    CHECK(loaded.volume.counts == ivec3(3, 2, 2));
    CHECK(loaded.volume.probes == b.volume.probes);
    CHECK(loaded.findProbe(9) == &loaded.probes[1]);
    CHECK(loaded.findProbe(8) == nullptr);
    auto shared = BakedLighting::loadShared(path);
    REQUIRE(shared);
    CHECK(shared->probes.size() == 2);
    std::remove(path.c_str());
    CHECK(BakedLighting::loadShared(path) == nullptr); // missing file: nothing baked
}

TEST_CASE("baked lighting: broken files are refused") {
    const std::string path = tempPath("sd_test_bake_bad.lighting");
    {
        std::ofstream out(path, std::ios::binary);
        out << "NOPE and some more bytes";
    }
    BakedLighting b;
    std::string error;
    CHECK_FALSE(BakedLighting::load(path, b, &error));
    CHECK(error.find("not a baked lighting file") != std::string::npos);
    // Truncated: a valid file cut in half.
    REQUIRE(sampleBake().save(path));
    const auto size = std::filesystem::file_size(path);
    std::filesystem::resize_file(path, size / 2);
    CHECK_FALSE(BakedLighting::load(path, b, &error));
    std::remove(path.c_str());
}

TEST_CASE("baked lighting: file next to the scene") {
    CHECK(BakedLighting::pathForScene("levels/cave.scene.json") == "levels/cave.lighting");
    CHECK(BakedLighting::pathForScene("a.scene") == "a.lighting");
    CHECK(BakedLighting::pathForScene("b.json") == "b.lighting");
    CHECK(BakedLighting::pathForScene("level") == "level.lighting");
}

TEST_CASE("light volume: probe positions and trilinear sampling") {
    BakedLightVolume v;
    v.min = {0.0f, 0.0f, 0.0f};
    v.max = {2.0f, 1.0f, 4.0f};
    v.counts = {3, 1, 2};
    v.probes.resize(6);
    for (int z = 0; z < 2; ++z)
        for (int x = 0; x < 3; ++x) v.probes[v.index(x, 0, z)].c[0] = vec3(static_cast<float>(x + 10 * z));
    REQUIRE(v.valid());
    CHECK(v.probePosition(0, 0, 0) == vec3(0.0f, 0.5f, 0.0f)); // a count of 1 sits in the middle
    CHECK(v.probePosition(2, 0, 1) == vec3(2.0f, 0.5f, 4.0f));
    CHECK(v.sample({1.0f, 0.5f, 0.0f}).c[0].x == doctest::Approx(1.0f));
    CHECK(v.sample({1.5f, 0.0f, 2.0f}).c[0].x == doctest::Approx(1.5f + 5.0f));
    CHECK(v.sample({-5.0f, 9.0f, 9.0f}).c[0].x == doctest::Approx(10.0f)); // clamped into the box
    v.probes.pop_back();
    CHECK_FALSE(v.valid());
}

TEST_CASE("colour temperature: warm below 6500 K, cool above, normalised") {
    const vec3 candle = color::fromKelvin(1900.0f), noon = color::fromKelvin(6500.0f), sky = color::fromKelvin(12000.0f);
    CHECK(candle.r == doctest::Approx(1.0f));
    CHECK(candle.b < 0.2f);
    CHECK(noon.r > 0.95f);
    CHECK(noon.g > 0.9f);
    CHECK(noon.b > 0.9f);
    CHECK(sky.b == doctest::Approx(1.0f));
    CHECK(sky.r < sky.b);
    CHECK(color::fromKelvin(100.0f) == color::fromKelvin(1000.0f)); // clamped
}

TEST_CASE("scene files keep reflection probes, light probe volumes and the new environment fields") {
    World w;
    Entity probe = w.create("Probe");
    ReflectionProbe& rp = w.add<ReflectionProbe>(probe);
    rp.size = {6.0f, 3.0f, 5.0f};
    rp.blendDistance = 0.5f;
    rp.intensity = 1.5f;
    rp.captureOffset = {0.0f, 1.0f, 0.0f};
    rp.boxProjection = false;
    Entity vol = w.create("Volume");
    LightProbeVolume& lv = w.add<LightProbeVolume>(vol);
    lv.countX = 5;
    lv.countY = 3;
    lv.countZ = 2;
    lv.size = {12.0f, 4.0f, 6.0f};
    lv.intensity = 0.75f;
    SceneSettings settings;
    settings.environment.realtimeProbe = false;
    settings.environment.shadowDistance = 35.0f;
    settings.environment.shadowSoftness = 2.0f;

    const std::string text = sceneToString(w, settings);
    CHECK(text.find("\"ReflectionProbe\"") != std::string::npos);
    CHECK(text.find("\"LightProbeVolume\"") != std::string::npos);
    World loaded;
    SceneSettings back;
    REQUIRE(sceneFromString(text, loaded, &back));
    const Entity p2 = loaded.findByName("Probe"), v2 = loaded.findByName("Volume");
    CHECK(p2 == probe); // ids are kept in an empty world: baked data stays matched
    REQUIRE(loaded.has<ReflectionProbe>(p2));
    const ReflectionProbe& r2 = loaded.get<ReflectionProbe>(p2);
    CHECK(r2.size == rp.size);
    CHECK(r2.blendDistance == 0.5f);
    CHECK(r2.intensity == 1.5f);
    CHECK(r2.captureOffset == rp.captureOffset);
    CHECK_FALSE(r2.boxProjection);
    REQUIRE(loaded.has<LightProbeVolume>(v2));
    const LightProbeVolume& l2 = loaded.get<LightProbeVolume>(v2);
    CHECK(l2.countX == 5);
    CHECK(l2.countY == 3);
    CHECK(l2.countZ == 2);
    CHECK(l2.size == lv.size);
    CHECK(l2.intensity == 0.75f);
    CHECK_FALSE(back.environment.realtimeProbe);
    CHECK(back.environment.shadowDistance == 35.0f);
    CHECK(back.environment.shadowSoftness == 2.0f);
}

} // TEST_SUITE
