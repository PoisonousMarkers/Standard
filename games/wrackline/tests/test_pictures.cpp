// The menus show a picture for everything there is. Here only the files are looked for; nothing is drawn.
#include "ItemUi.h"
#include "Town.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace wl;

namespace {
std::string file(const char* name) {
    std::ifstream in(std::string(WL_DATA_DIR) + "/" + name);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
bool there(const std::string& name) { return std::filesystem::exists(std::filesystem::path(WL_DATA_DIR) / ".." / "ui" / name); }
} // namespace

TEST_CASE("pictures: every item, trader and workshop has one") {
    LootData items;
    TownData town;
    std::string why;
    REQUIRE_MESSAGE(items.parseContainers(file("containers.json"), &why), why);
    REQUIRE_MESSAGE(items.parseItems(file("items.json"), &why), why);
    REQUIRE_MESSAGE(items.parseLoot(file("loot.json"), &why), why);
    REQUIRE_MESSAGE(town.parse(file("market.json"), file("workshop.json"), items, &why), why);
    for (const auto& d : items.items) {
        CAPTURE(d.id);
        CHECK(there("items/icon_" + d.id + ".png"));
    }
    for (const Trader& t : town.traders) CHECK_MESSAGE(there("scenes/trader_" + t.id + ".jpg"), t.id);
    for (const Workshop& w : town.workshops) CHECK_MESSAGE(there("scenes/workshop_" + w.id + ".jpg"), w.id);
}

TEST_CASE("pictures: the parts of the menus are there") {
    for (const char* part : {"plate", "chip", "button", "panel", "strip", "slot", "frame", "well", "roundel", "bolt", "hose", "hose_down", "clamp", "edge", "glow", "seam", "wear", "crack", "salt", "mist", "chart", "vents", "lamp_on", "lamp_off", "fade", "fade_side", "scenes/figure"})
        CHECK_MESSAGE(there(std::string(part) + ".png"), part);
    for (const char* name : {"barrel", "magazine", "sight", "stock", "guns", "tool", "gear", "pack", "kit", "boots", "health", "out", "staithe", "raid", "raids", "controls", "settings"})
        CHECK_MESSAGE(there(std::string("signs/") + name + ".png"), name);
}

TEST_CASE("pictures: without a device there are none") {
    CHECK_FALSE(pictureOf("bolts"));
    CHECK_FALSE(sign("trade"));
}
