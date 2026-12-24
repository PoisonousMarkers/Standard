// The short waves of open water (render/SeaWaves.h) and the rings on it: what the shaders rely on.
#include <doctest/doctest.h>
#include "fluid/Water.h"
#include "render/SeaWaves.h"
#include <cmath>
#include <cstdlib>

using namespace sd;

namespace {

float value(const SeaWaves& sea, int tile, size_t texel, int channel) {
    return static_cast<float>(sea.texels(tile)[texel * 4 + static_cast<size_t>(channel)]) / 32767.0f;
}

constexpr size_t kTexels = static_cast<size_t>(SeaWaves::kSize) * SeaWaves::kSize;

} // namespace

TEST_CASE("Sea waves: every tile lies level, and both together have the spread the shader multiplies") {
    SeaWaves sea;
    sea.update(3.0f, 22.0f);
    double spread = 0.0;
    for (int tile = 0; tile < SeaWaves::kTiles; ++tile) {
        REQUIRE(sea.texels(tile).size() >= kTexels * 4);
        double x = 0.0, z = 0.0, height = 0.0, squares = 0.0;
        for (size_t i = 0; i < kTexels; ++i) {
            const double sx = value(sea, tile, i, 0), sz = value(sea, tile, i, 1);
            x += sx, z += sz, height += value(sea, tile, i, 3);
            squares += sx * sx + sz * sz;
        }
        const double n = static_cast<double>(kTexels);
        CHECK(std::abs(x / n) < 0.002);
        CHECK(std::abs(z / n) < 0.002);
        CHECK(std::abs(height / n) < 0.002);
        spread += squares / n * SeaWaves::kRange * SeaWaves::kRange;
    }
    CHECK(spread > 0.5);
    CHECK(spread < 1.6);
}

TEST_CASE("Sea waves: the smallest mip still knows how rough the water is") {
    SeaWaves sea;
    sea.update(1.0f, 0.0f);
    for (int tile = 0; tile < SeaWaves::kTiles; ++tile) {
        double squares = 0.0;
        for (size_t i = 0; i < kTexels; ++i) squares += value(sea, tile, i, 2);
        const size_t last = sea.texels(tile).size() / 4 - 1; // 1 x 1
        CHECK(value(sea, tile, last, 2) == doctest::Approx(squares / static_cast<double>(kTexels)).epsilon(0.05));
        CHECK(std::abs(value(sea, tile, last, 0)) < 0.01f);
    }
}

TEST_CASE("Sea waves: they move, a little from one frame to the next, and the same time gives the same sea") {
    SeaWaves a, b;
    a.update(10.0f, 22.0f);
    b.update(4.0f, 22.0f);
    b.update(10.0f, 22.0f);
    CHECK(a.texels(0) == b.texels(0));
    CHECK(a.texels(1) == b.texels(1));
    b.update(10.0f + 1.0f / 60.0f, 22.0f);
    double step = 0.0, size = 0.0;
    for (size_t i = 0; i < kTexels; ++i) step += std::abs(value(a, 0, i, 0) - value(b, 0, i, 0)), size += std::abs(value(a, 0, i, 0));
    CHECK(step > 0.0);
    CHECK(step < 0.35 * size); // no jump from picture to picture
}

TEST_CASE("Ripples: a dent runs out as rings and does not lift or sink the water as one plate") {
    RippleGrid grid;
    grid.configure(128, 0.08f);
    grid.centreOn({0.0f, 0.0f});
    grid.disturb({0.0f, 0.0f}, 0.6f, 0.18f);
    CHECK(grid.height({0.0f, 0.0f}) < -0.15f);
    float most = 0.0f;
    for (int i = 0; i < 40; ++i) {
        grid.step(1.0f / 60.0f);
        for (float x = -3.0f; x <= 3.0f; x += 0.1f) most = std::max(most, std::abs(grid.height({x, 0.0f})));
    }
    CHECK(most < 0.18f); // never more than what was pushed in
    CHECK(std::abs(grid.height({0.0f, 0.0f})) < 0.05f);
    float ring = 0.0f;
    for (float x = 1.0f; x <= 2.2f; x += 0.1f) ring = std::max(ring, std::abs(grid.height({x, 0.0f})));
    CHECK(ring > 0.004f); // it is out here by now
}
