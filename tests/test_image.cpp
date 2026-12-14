#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "render/Texture.h"
#include <array>
#include <string>
#include <vector>

using namespace sd;

namespace {

// 2x2 RGBA PNG: (255,0,0,255) (0,255,0,255) / (0,0,255,255) (255,255,255,128).
constexpr std::array<u8, 76> kPng2x2 = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xB6, 0x0D, 0x24, 0x00, 0x00, 0x00, 0x13, 0x49,
    0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0xF8, 0xCF, 0xC0, 0xF0, 0x1F, 0x0C, 0x81, 0x34, 0x08, 0x34, 0x00, 0x00, 0x49,
    0x49, 0x09, 0x78, 0x9C, 0x51, 0x17, 0x92, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

std::array<u8, 4> pixelAt(const Image& img, u32 x, u32 y) {
    size_t i = (static_cast<size_t>(y) * img.width + x) * 4;
    return {img.pixels[i], img.pixels[i + 1], img.pixels[i + 2], img.pixels[i + 3]};
}

using Px = std::array<u8, 4>;

} // namespace

TEST_SUITE("image") {

TEST_CASE("Image::decode reads an embedded 2x2 RGBA PNG with correct size and pixel order") {
    auto img = Image::decode(kPng2x2.data(), kPng2x2.size());
    REQUIRE(img.has_value());
    CHECK(img->width == 2);
    CHECK(img->height == 2);
    REQUIRE(img->pixels.size() == 2u * 2u * 4u);
    CHECK(pixelAt(*img, 0, 0) == Px{255, 0, 0, 255});
    CHECK(pixelAt(*img, 1, 0) == Px{0, 255, 0, 255});
    CHECK(pixelAt(*img, 0, 1) == Px{0, 0, 255, 255});
    CHECK(pixelAt(*img, 1, 1) == Px{255, 255, 255, 128}); // alpha is not premultiplied
}

TEST_CASE("Image::decode reads the checker.png fixture from the test data folder") {
    auto bytes = assets::readFileBytes(std::string(SD_TEST_DATA_DIR) + "/checker.png");
    REQUIRE(bytes.has_value());
    auto img = Image::decode(bytes->data(), bytes->size());
    REQUIRE(img.has_value());
    CHECK(img->width == 8);
    CHECK(img->height == 2);
    REQUIRE(img->pixels.size() == 8u * 2u * 4u);
    // Red/blue checkerboard: row 0 starts red, row 1 starts blue.
    const Px red{255, 0, 0, 255};
    const Px blue{0, 0, 255, 255};
    for (u32 x = 0; x < 8; ++x) {
        CHECK(pixelAt(*img, x, 0) == (x % 2 == 0 ? red : blue));
        CHECK(pixelAt(*img, x, 1) == (x % 2 == 0 ? blue : red));
    }
}

TEST_CASE("Image::decode rejects empty input with nullopt") {
    const u8 one = 0;
    CHECK_FALSE(Image::decode(&one, 0).has_value());
}

TEST_CASE("Image::decode rejects garbage bytes with nullopt") {
    std::vector<u8> garbage(64);
    for (size_t i = 0; i < garbage.size(); ++i) garbage[i] = static_cast<u8>(i * 37 + 11);
    CHECK_FALSE(Image::decode(garbage.data(), garbage.size()).has_value());
    const std::string text = "this is definitely not an image file";
    CHECK_FALSE(Image::decode(reinterpret_cast<const u8*>(text.data()), text.size()).has_value());
}

TEST_CASE("Image::decode rejects a PNG truncated after its header") {
    CHECK_FALSE(Image::decode(kPng2x2.data(), 33).has_value()); // signature + IHDR only
    CHECK_FALSE(Image::decode(kPng2x2.data(), 8).has_value());  // signature only
}

TEST_CASE("Image::solid makes a 1x1 image of the given color") {
    Image img = Image::solid(10, 20, 30, 40);
    CHECK(img.width == 1);
    CHECK(img.height == 1);
    REQUIRE(img.pixels.size() == 4);
    CHECK(pixelAt(img, 0, 0) == Px{10, 20, 30, 40});
}

TEST_CASE("Image::solid defaults alpha to 255") {
    Image img = Image::solid(1, 2, 3);
    REQUIRE(img.pixels.size() == 4);
    CHECK(img.pixels[3] == 255);
}

} // TEST_SUITE
