#pragma once
// The shipped items.json and loot.json, for tests.
#include "Items.h"
#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

namespace wl {

inline std::string dataText(const char* file) {
    std::ifstream in(std::string(WL_DATA_DIR) + "/" + file);
    REQUIRE(in.good());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

inline LootData shippedLoot() {
    LootData d;
    std::string error;
    const bool items = d.parseItems(dataText("items.json"), &error);
    REQUIRE_MESSAGE(items, error);
    const bool loot = d.parseLoot(dataText("loot.json"), &error);
    REQUIRE_MESSAGE(loot, error);
    return d;
}

} // namespace wl
