// SECOND SHIFT: the plan, the director's validation and the bots, all headless.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "Director.h"

using namespace shift;

namespace {

// A first night like a cautious player's: lingers in the kitchen, stares at the clock, ignores the keeper.
Telemetry lingeringNight() {
    Telemetry t;
    t.visit = 1;
    t.seconds = 240.0f;
    t.roomSeconds = {{"porch", 20.0f}, {"hall", 30.0f}, {"passage", 25.0f}, {"kitchen", 140.0f}, {"lamp", 25.0f}};
    t.route = {"porch", "hall", "passage", "kitchen", "passage", "lamp", "passage", "hall", "porch"};
    t.gaze = {{"hall_clock", 9.0f}, {"kitchen_stove", 4.0f}, {"oil_can", 1.0f}};
    t.touches = {{"hall_clock", 2}, {"oil_can", 1}, {"lamp", 1}};
    t.doorUses = {{"passage-hall", 2}, {"kitchen-passage", 2}, {"lamp-passage", 2}, {"hall-porch", 2}};
    t.timeToCan = 150.0f;
    t.timeToLamp = 190.0f;
    return t;
}

DirectorOptions offline() {
    DirectorOptions o;
    o.useClaude = false;
    return o;
}

} // namespace

TEST_CASE("the first night's house is sound and the bots finish it") {
    Plan p = basePlan();
    CHECK(checkInvariants(p).empty());
    Json j;
    toJson(p, j);
    Plan back;
    REQUIRE(fromJson(j, back));
    CHECK(back.props.size() == p.props.size());
    CHECK(back.openDoors == p.openDoors);
    BotReport r = runShiftBot(p);
    INFO(r.failure);
    CHECK(r.ok);
}

TEST_CASE("edits that would break the shift are refused with a reason") {
    Plan p = basePlan();
    std::string why;
    CHECK_FALSE(applyEdit(p, Edit{"seal_door", kFrontDoor}, why));
    CHECK(why.find("front door") != std::string::npos);
    CHECK_FALSE(applyEdit(p, Edit{"seal_door", "lamp-passage"}, why)); // the only way to the Lamp
    CHECK(why.find("Lamp") != std::string::npos);
    CHECK_FALSE(applyEdit(p, Edit{"move_prop", "oil_can", "study", "c"}, why)); // shut away
    CHECK_FALSE(applyEdit(p, Edit{"remove_prop", "oil_can"}, why));
    CHECK_FALSE(applyEdit(p, Edit{"move_prop", "hall_chair", "kitchen", "c"}, why)); // the table is there
    CHECK_FALSE(applyEdit(p, Edit{"teleport_player"}, why));
    Edit lines{"keeper_lines"};
    lines.lines = {"Visit https://example.com"};
    CHECK_FALSE(applyEdit(p, lines, why));
    // After the Lamp, the way out may close only if another opens.
    Edit late{"seal_door", "lamp-passage"};
    late.phase = "after_lamp";
    CHECK_FALSE(applyEdit(p, late, why));
    Edit open{"open_door", "dormitory-lamp"};
    open.phase = "after_lamp";
    CHECK(applyEdit(p, open, why));
    CHECK(applyEdit(p, late, why));
    CHECK(checkInvariants(p).empty());
    // Typographic quotes become ASCII.
    Edit look{"set_look", "hall_clock"};
    look.text = "It\xE2\x80\x99s still \xE2\x80\x9Cten to six\xE2\x80\x9D.";
    CHECK(applyEdit(p, look, why));
    CHECK(p.findProp("hall_clock")->look == "It's still \"ten to six\".");
}

TEST_CASE("the bots catch a house the graph allows but a body cannot walk") {
    Plan p = basePlan();
    // A table across the passage side of the lamp-room doorway: the rooms connect on paper.
    std::string why;
    Edit table{"add_prop", "blocker", "lamp", "s"};
    table.text = "table";
    REQUIRE(applyEdit(p, table, why));
    Edit desk{"move_prop", "passage_desk", "passage", "n"};
    REQUIRE(applyEdit(p, desk, why));
    CHECK(checkInvariants(p).empty());
    BotReport r = runShiftBot(p);
    CHECK_FALSE(r.ok);
    MESSAGE(r.failure);
}

TEST_CASE("the rule director rewrites the house for this player, and the bots pass every night") {
    Plan p = basePlan();
    std::vector<Telemetry> history{lingeringNight()};
    std::vector<Revision> revs;
    Revision r = revise(p, history, revs, offline());
    MESSAGE(describe(r));
    CHECK(r.botOk);
    CHECK(r.plan.visit == 2);
    CHECK(r.applied.size() >= 5);
    // What it did is about this player: the kitchen they lingered in went dark, the clock they stared at moved to the Lamp.
    CHECK(r.plan.moods.count("kitchen") == 1);
    CHECK(r.plan.findProp("hall_clock")->room == "lamp");
    CHECK(r.plan.findProp("oil_can")->room != "kitchen");
    CHECK_FALSE(r.plan.late.empty());
    CHECK(r.plan.openDoors != p.openDoors);

    // Night 2 -> 3 escalates from the new house.
    revs.push_back(r);
    Telemetry t2 = lingeringNight();
    t2.visit = 2;
    t2.roomSeconds = {{"porch", 10.0f}, {"hall", 60.0f}, {"pantry", 50.0f}, {"lamp", 30.0f}};
    t2.gaze = {{"kitchen_pot", 6.0f}};
    history.push_back(t2);
    Revision r3 = revise(r.plan, history, revs, offline());
    MESSAGE(describe(r3));
    CHECK(r3.botOk);
    CHECK(r3.plan.visit == 3);
    CHECK_FALSE(r3.plan.keeper.present);
}

TEST_CASE("a planner's bad edits are refused and its plan never reaches the player broken") {
    Plan p = basePlan();
    p.visit = 2;
    std::vector<Edit> edits;
    edits.push_back(Edit{"seal_door", "passage-hall"});           // refused: the Lamp would be cut off
    edits.push_back(Edit{"open_door", "pantry-hall"});            // fine
    edits.push_back(Edit{"open_door", "kitchen-pantry"});         // fine: a way round
    edits.push_back(Edit{"seal_door", "passage-hall"});           // fine now
    edits.push_back(Edit{"move_prop", "kitchen_table", "pantry", "se"});
    Plan q = p;
    int ok = 0;
    for (const Edit& e : edits) {
        std::string why;
        ok += applyEdit(q, e, why) ? 1 : 0;
    }
    CHECK(ok == 4);
    CHECK(checkInvariants(q).empty());
    CHECK(runShiftBot(q).ok);
}

TEST_CASE("the director's request schema is strict") {
    Json s = editSchema();
    CHECK(s["additionalProperties"] == false);
    CHECK(s["properties"]["edits"]["items"]["required"].size() == 12);
    CHECK(directorUserPrompt(basePlan(), {lingeringNight()}, {}).find("kitchen 140 s") != std::string::npos);
}
