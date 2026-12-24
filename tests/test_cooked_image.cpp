// Pictures made ready for the graphics card (render/CookedImage.h).
#include <bc7decomp.h>
#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "render/CookedImage.h"
#include "render/Texture.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace sd;

namespace {

Image pattern(u32 w, u32 h) { // soft colours with a hard edge and a hole
    Image img;
    img.width = w, img.height = h;
    img.pixels.resize(static_cast<size_t>(w) * h * 4);
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            u8* p = &img.pixels[(static_cast<size_t>(y) * w + x) * 4];
            const float u = static_cast<float>(x) / static_cast<float>(w), v = static_cast<float>(y) / static_cast<float>(h);
            p[0] = static_cast<u8>(120.0f + 80.0f * std::sin(u * 9.0f));
            p[1] = static_cast<u8>(90.0f + 60.0f * std::cos(v * 7.0f));
            p[2] = x > w / 2 ? 200 : 40;
            p[3] = y < h / 4 && x < w / 4 ? 0 : 255;
        }
    return img;
}

std::vector<u8> decodeLevel(const CookedImage& c, u32 level) {
    size_t from = 0;
    for (u32 l = 0; l < level; ++l) from += CookedImage::levelBytes(c.width, c.height, l);
    const u32 w = std::max(c.width >> level, 1u), h = std::max(c.height >> level, 1u);
    std::vector<u8> out(static_cast<size_t>(w) * h * 4);
    for (u32 by = 0; by < (h + 3) / 4; ++by)
        for (u32 bx = 0; bx < (w + 3) / 4; ++bx) {
            bc7decomp::color_rgba block[16];
            REQUIRE(bc7decomp::unpack_bc7(&c.blocks[from + (static_cast<size_t>(by) * ((w + 3) / 4) + bx) * 16], block));
            for (u32 i = 0; i < 16; ++i)
                if (const u32 x = bx * 4 + i % 4, y = by * 4 + i / 4; x < w && y < h) std::memcpy(&out[(static_cast<size_t>(y) * w + x) * 4], &block[i], 4);
        }
    return out;
}

} // namespace

TEST_SUITE("cooked image") {

TEST_CASE("a cooked picture looks like the original, in a quarter of the memory") {
    const Image img = pattern(64, 32);
    const CookedImage c = cooked::make(img, true);
    CHECK(c.levels == 7);
    CHECK(CookedImage::levelBytes(64, 32, 0) * 4 == img.pixels.size());
    const std::vector<u8> back = decodeLevel(c, 0);
    double error = 0.0;
    int worst = 0;
    for (size_t i = 0; i < back.size(); ++i) {
        const int d = std::abs(static_cast<int>(back[i]) - static_cast<int>(img.pixels[i]));
        error += d * d, worst = std::max(worst, d);
    }
    CHECK(10.0 * std::log10(255.0 * 255.0 / (error / static_cast<double>(back.size()) + 1e-9)) > 40.0);
    CHECK(worst < 24);
}

TEST_CASE("the mips of a colour are averaged as light, those of data as numbers") {
    Image img;
    img.width = img.height = 8;
    for (u32 i = 0; i < 64; ++i) {
        const u8 v = (i + i / 8) % 2 ? 255 : 0; // a chessboard
        img.pixels.insert(img.pixels.end(), {v, v, v, 255});
    }
    CHECK(std::abs(decodeLevel(cooked::make(img, true), 1)[0] - 188) <= 2);  // half the light
    CHECK(std::abs(decodeLevel(cooked::make(img, false), 1)[0] - 128) <= 2); // half the number
    const std::vector<u8> last = decodeLevel(cooked::make(img, true), 3);
    CHECK(last.size() == 4);
    CHECK(std::abs(last[0] - 188) <= 3);
}

TEST_CASE("only whole blocks can be cooked") {
    CHECK(cooked::possible(4, 1024));
    CHECK_FALSE(cooked::possible(2, 64));
    CHECK_FALSE(cooked::possible(130, 64));
    CHECK(cooked::make(pattern(10, 8), true).blocks.empty());
}

TEST_CASE("a file comes back whole or not at all") {
    const CookedImage c = cooked::make(pattern(16, 16), false);
    std::vector<u8> bytes = cooked::toFile(c);
    const auto back = cooked::fromFile(bytes);
    REQUIRE(back);
    CHECK(back->width == 16);
    CHECK_FALSE(back->srgb);
    CHECK(back->blocks == c.blocks);
    std::vector<u8> cut(bytes.begin(), bytes.end() - 1);
    CHECK_FALSE(cooked::fromFile(cut));
    bytes[8] = 0xFF; // another width
    CHECK_FALSE(cooked::fromFile(bytes));
    CHECK_FALSE(cooked::fromFile({}));
}

TEST_CASE("the name follows every byte, and what the picture is for") {
    std::vector<u8> a(1003, 7);
    const std::string name = cooked::nameOf(a.data(), a.size(), true);
    CHECK(name != cooked::nameOf(a.data(), a.size(), false));
    CHECK(name != cooked::nameOf(a.data(), a.size() - 1, true));
    a[1002] = 8; // in the odd bytes at the end
    CHECK(name != cooked::nameOf(a.data(), a.size(), true));
    a[1002] = 7;
    CHECK(name == cooked::nameOf(a.data(), a.size(), true));
}

TEST_CASE("a picture for the card comes from the folder beside the assets, and else from the original") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "sd_cooked_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "game");
    const std::string before = assets::root();
    assets::setRoot((dir / "game").generic_string() + "/");
    const bool usable = cooked::usable();
    // 4x4 grey, as a TGA: no compression to write.
    std::vector<u8> tga(18 + 4 * 4 * 3, 100);
    const u8 head[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 4, 0, 24, 0};
    std::copy(std::begin(head), std::end(head), tga.begin());

    cooked::setUsable(true);
    auto plain = Image::forCard(tga.data(), tga.size(), true);
    REQUIRE(plain);
    CHECK_FALSE(plain->cooked);
    CHECK(plain->pixels.size() == 64);

    fs::create_directories(cooked::folder());
    const fs::path file = cooked::folder() + cooked::nameOf(tga.data(), tga.size(), true);
    const std::vector<u8> bytes = cooked::toFile(cooked::make(*plain, true));
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    auto ready = Image::forCard(tga.data(), tga.size(), true);
    REQUIRE(ready);
    REQUIRE(ready->cooked);
    CHECK(ready->pixels.empty());
    CHECK(ready->width == 4);
    CHECK(ready->bytes() == 3 * 16);
    CHECK_FALSE(Image::forCard(tga.data(), tga.size(), false)->cooked); // made for a colour, asked for as data

    std::ofstream(file, std::ios::binary) << "broken";
    CHECK_FALSE(Image::forCard(tga.data(), tga.size(), true)->cooked);
    cooked::setUsable(false);
    CHECK_FALSE(Image::forCard(tga.data(), tga.size(), true)->cooked);
    cooked::setUsable(usable);
    assets::setRoot(before);
    fs::remove_all(dir);
}

} // TEST_SUITE
