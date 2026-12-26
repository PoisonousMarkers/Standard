// Compare what the player stands on with the triangles drawn at their feet.
#include "FlatsLand.h"
#include "assets/Assets.h"
#include "terrain/Terrain.h"
#include "terrain/TerrainLod.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

using namespace wl;

namespace {
constexpr int kPatch = TerrainData::kPatchQuads;

// At the centre of each quad the drawn height is the mean of its diagonal endpoints.
// Read the unstitched near patch so a diagonal change in the renderer is visible here.
auto patchDiagonals() {
    std::array<int, kPatch * kPatch> slope{};
    const auto indices = terrain::patchIndices(kPatch, 0);
    REQUIRE(indices.size() == 6 * kPatch * kPatch);
    for (size_t i = 0; i < indices.size(); i += 3) {
        for (size_t j = 0; j < 3; ++j) {
            const int a = indices[i + j], b = indices[i + (j + 1) % 3];
            const int x = a % (kPatch + 1), z = a / (kPatch + 1), dz = b / (kPatch + 1) - z;
            if (b % (kPatch + 1) == x + 1 && std::abs(dz) == 1)
                slope[static_cast<size_t>(std::min(z, z + dz) * kPatch + x)] = dz;
        }
    }
    REQUIRE(std::count(slope.begin(), slope.end(), 0) == 0);
    return slope;
}

struct Deviation {
    int count = 0;
    float worst = 0.0f;
    vec3 where{0.0f};
    void record(const vec3& at, float difference) {
        ++count;
        if (difference > worst) {
            worst = difference;
            where = at;
        }
    }
};
} // namespace

TEST_CASE("flats ground: Jolt matches the drawn terrain on slopes and at all seven site boundaries") {
    assets::setRoot(std::string(WL_DATA_DIR) + "/../");
    const auto raw = assets::readBytes("sites/flats.height");
    REQUIRE(raw.has_value());
    REQUIRE(raw->size() == 2 * FlatsLand::kSamples * FlatsLand::kSamples);
    const auto land = FlatsLand::load();
    REQUIRE(land->site("flats") != nullptr);
    const auto sites = land->sites();
    REQUIRE(sites.size() == 7);
    World world;
    PhysicsWorld physics(world);
    land->field().build(world, Art{});
    physics.sync();

    const auto diagonals = patchDiagonals();
    const TerrainData& data = land->ground();
    const float cell = data.cellSize().x, half = FlatsLand::kSize * 0.5f;
    Deviation gentle, steep;
    int covered = 0, twisted = 0;
    const auto sample = [&](int x, int z, bool required) {
        const float a = data.sampleHeight(x, z), b = data.sampleHeight(x + 1, z);
        const float c = data.sampleHeight(x, z + 1), d = data.sampleHeight(x + 1, z + 1);
        const float split = 0.5f * std::abs((a + d) - (b + c));
        const float span = std::max({a, b, c, d}) - std::min({a, b, c, d});
        if (!required && split < 0.01f && span < 0.5f) return false;
        const float wx = (static_cast<float>(x) + 0.5f) * cell - half;
        const float wz = (static_cast<float>(z) + 0.5f) * cell - half;
        const RayHit hit = physics.raycast(Ray{{wx, 60.0f, wz}, {0, -1, 0}}, 100.0f, kLayerWorld);
        if (!hit) FAIL("no ground at ", wx, ", ", wz);
        if (!world.has<Terrain>(hit.entity)) {
            ++covered; // A roof, road or other solid hides the terrain here.
            return false;
        }
        const int dz = diagonals[static_cast<size_t>((z % kPatch) * kPatch + x % kPatch)];
        const float drawn = FlatsLand::kDatum + 0.5f * (dz > 0 ? a + d : b + c);
        (span < 0.5f ? gentle : steep).record(hit.point, std::abs(hit.point.y - drawn));
        if (split >= 0.01f) ++twisted;
        return true;
    };

    // Add every steep cell and every cell where swapping diagonals moves the centre by a centimetre.
    for (int z = 0; z < data.resolution() - 1; ++z)
        for (int x = 0; x < data.resolution() - 1; ++x)
            sample(x, z, x % 7 == 0 && z % 7 == 0);

    // Follow the first row of cell centres outside each edge. Inside, the site owns the floor.
    for (const auto& site : sites) {
        CAPTURE(site.name);
        const auto before = [&](float edge) { return static_cast<int>(std::ceil((edge + half) / cell - 0.5f)) - 1; };
        const auto after = [&](float edge) { return static_cast<int>(std::floor((edge + half) / cell - 0.5f)) + 1; };
        const int left = before(site.bounds.min.x), right = after(site.bounds.max.x);
        const int back = before(site.bounds.min.y), front = after(site.bounds.max.y);
        REQUIRE(left >= 0);
        REQUIRE(back >= 0);
        REQUIRE(right < data.resolution() - 1);
        REQUIRE(front < data.resolution() - 1);
        for (const int x : {left, right}) {
            CAPTURE(x);
            int seen = 0;
            for (int z = back + 1; z < front; ++z) seen += sample(x, z, true);
            CHECK(seen > 0);
        }
        for (const int z : {back, front}) {
            CAPTURE(z);
            int seen = 0;
            for (int x = left + 1; x < right; ++x) seen += sample(x, z, true);
            CHECK(seen > 0);
        }
    }

    std::printf("Flats terrain: %d gentle, %d steep, %d sensitive to diagonal, %d covered. Worst errors %.2f and %.2f mm\n",
                gentle.count, steep.count, twisted, covered, 1000.0 * gentle.worst, 1000.0 * steep.worst);
    CHECK(gentle.count > 0);
    CHECK(steep.count > 0);
    CHECK(twisted > 0);
    // Jolt stores heights relative to a block's range with eight bits per sample.
    INFO("worst gentle slope at ", gentle.where.x, ", ", gentle.where.z);
    INFO("worst steep slope at ", steep.where.x, ", ", steep.where.z);
    CHECK(gentle.worst <= 0.01f);
    CHECK(steep.worst <= 0.02f);
}
