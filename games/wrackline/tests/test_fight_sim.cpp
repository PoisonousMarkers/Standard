// The pretend player of wrackline_fight_sim: that he fights at all, and the same way every time.
#include "../tools/fight_bot.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

using namespace wl;

namespace {

std::string text(const std::string& file) {
    std::ifstream in(std::string(WL_DATA_DIR "/") + file, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

struct FightData : fight::Data {
    FightData() {
        for (const char* part : {"movement", "weapons", "robots"}) REQUIRE(parseTuning(tuning, part, text(std::string(part) + ".json"), nullptr));
        REQUIRE(parseGunMods(mods, text("gun_mods.json")));
        REQUIRE(parseGunLevels(levels, text("gun_levels.json")));
        // Tests run side by side: each its own files.
        const std::string start = "wrackline_test_fight_" + std::to_string(std::random_device{}()) + "_";
        REQUIRE(fight::Ways::make(yard, (std::filesystem::temp_directory_path() / start).string(), yardWays));
    }
    ~FightData() { yardWays.remove(); }
};

} // namespace

TEST_CASE("The pretend player fights a real Drover, and the same way with the same seed") {
    const FightData data;
    fight::Setup s;
    s.seed = 3;
    const fight::Result a = fight::play(data, s), b = fight::play(data, s);
    CHECK(a.shots > 10);
    CHECK(a.hits > 0);
    CHECK(a.end != fight::End::Time); // one of them is dead
    CHECK(a.shots == b.shots);
    CHECK(a.hits == b.hits);
    CHECK(a.hurt == b.hurt);
    CHECK(a.seconds == b.seconds);
}

TEST_CASE("Who stands still before a Drover is hurt by it") {
    const FightData data;
    fight::Setup s;
    s.way = fight::Way::Still;
    const fight::Result r = fight::play(data, s);
    CHECK(r.shots == 0);
    CHECK(r.hurt > 0.0f);
    CHECK(r.end == fight::End::Died);
}
