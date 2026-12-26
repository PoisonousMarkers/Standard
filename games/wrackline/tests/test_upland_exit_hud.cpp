#include "HudWords.h"
#include <doctest/doctest.h>

using namespace wl;

TEST_CASE("uplands: culvert and hoist show the right action before any optional tasks") {
    RaidRules rules;
    StandInTide tide(rules.times, rules.tide);
    StandInPack pack;
    RaidMap map;
    map.lockdown = true;
    map.exits = {{ExitKind::Breach, "West Culvert", {-10, 0, 0}}, {ExitKind::Hoist, "North Hoist", {10, 0, 0}}};
    Raid raid(rules, Difficulty::Fair, tide, map, pack, 1);
    RaidPlayer player{map.exits[0].at};
    const auto card = [&] { return raidAhead(raid, player, "Hold X", false).prompt; };

    const auto standing = card();
    CHECK(standing.sign == "exit_hatch");
    CHECK(standing.key.empty());
    CHECK(standing.more == "Crouch to enter");
    player.crouched = true;
    const auto low = card();
    CHECK(low.key == "Hold X");
    CHECK(low.verb == "Crawl through");
    CHECK(low.thing == "West Culvert");

    player = RaidPlayer{map.exits[1].at};
    const auto call = card();
    CHECK(call.sign == "exit_skip");
    CHECK(call.key == "Hold X");
    CHECK(call.verb == "Call");
    CHECK(call.thing == "North Hoist");
    CHECK(call.more == "One trip   /   Here in " + clockText(Raid::kHoistWait));
}
