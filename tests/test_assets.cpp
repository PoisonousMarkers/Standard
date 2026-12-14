#include <doctest/doctest.h>
#include "assets/Assets.h"
#include <string>

using namespace sd;

namespace {
const std::string kData = SD_TEST_DATA_DIR;

bool endsWith(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}
} // namespace

TEST_SUITE("assets") {

TEST_CASE("assets::readFileBytes reads a whole file from the test data folder") {
    auto bytes = assets::readFileBytes(kData + "/checker.png");
    REQUIRE(bytes.has_value());
    REQUIRE(bytes->size() > 8);
    // PNG signature.
    CHECK((*bytes)[0] == 0x89);
    CHECK((*bytes)[1] == 'P');
    CHECK((*bytes)[2] == 'N');
    CHECK((*bytes)[3] == 'G');
}

TEST_CASE("assets::readFileBytes returns the same bytes on repeated reads") {
    auto a = assets::readFileBytes(kData + "/twoparts.gltf");
    auto b = assets::readFileBytes(kData + "/twoparts.gltf");
    REQUIRE(a.has_value());
    REQUIRE(b.has_value());
    CHECK(*a == *b);
    CHECK_FALSE(a->empty());
}

TEST_CASE("assets::readFileBytes gives nullopt for a missing file") {
    CHECK_FALSE(assets::readFileBytes(kData + "/no_such_file_here.bin").has_value());
    CHECK_FALSE(assets::readFileBytes(kData + "/missing_dir/also_missing.txt").has_value());
}

TEST_CASE("assets::readBytes and readText give nullopt for a missing asset") {
    CHECK_FALSE(assets::readBytes("definitely/not/an/asset_12345.bin").has_value());
    CHECK_FALSE(assets::readText("definitely/not/an/asset_12345.txt").has_value());
}

TEST_CASE("assets::baseDir is non-empty and ends with a path separator") {
    std::string base = assets::baseDir();
    REQUIRE_FALSE(base.empty());
    char last = base.back();
    CHECK((last == '/' || last == '\\'));
}

TEST_CASE("assets::path prefixes baseDir and joins the assets folder with forward slashes") {
    std::string base = assets::baseDir();
    std::string p = assets::path("levels/cave.txt");
    CHECK(p.rfind(base, 0) == 0); // starts with baseDir()
    CHECK(endsWith(p, "assets/levels/cave.txt"));
}

TEST_CASE("assets::path with an empty relative path names the assets folder") {
    std::string p = assets::path("");
    CHECK(endsWith(p, "assets/"));
}

} // TEST_SUITE
