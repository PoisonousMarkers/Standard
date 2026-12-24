// What you work towards: pinned, reached, gone, and in the file.
#include "Goals.h"
#include "TownFiles.h"
#include <doctest/doctest.h>

using namespace wl;

namespace {
const Goal kBench{Goal::Kind::Level, "bench", 2}, kRoof{Goal::Kind::Contract, "roof", 0}, kRadio{Goal::Kind::Recipe, "radio", 0};
} // namespace

TEST_CASE("goals: one at a time, and the same one again is none") {
    Place p(smallTown());
    Goals g;
    CHECK_FALSE(g.goal());
    CHECK(g.name(p.town).empty());
    CHECK(g.missing(p.town).empty());
    CHECK(g.needs(p.town, "nail") == 0);
    g.toggle(kBench);
    CHECK(g.name(p.town) == "Bench level 2");
    CHECK(g.needs(p.town, "nail") == 5);
    CHECK(g.needs(p.town, "soup") == 0);
    g.toggle(kRoof);
    CHECK(g.goal() == kRoof);
    CHECK(g.name(p.town) == "A roof");
    CHECK(g.needs(p.town, "plank") == 2);
    g.toggle(kRoof);
    CHECK_FALSE(g.goal());
}

TEST_CASE("goals: say what is still missing") {
    Place p(smallTown());
    Goals g;
    g.toggle(kBench);
    CHECK(g.missing(p.town) == "Still needs 5 Nail and 1 Coil.");
    p.home.add("nail", 5);
    CHECK(g.missing(p.town) == "Still needs 1 Coil.");
    p.home.add("coil", 1);
    CHECK(g.missing(p.town) == "You have everything for it.");
    // With all the things there, what else is in the way.
    p.home.add("sketch", 1);
    p.home.add("coil", 1);
    g.toggle(kRadio);
    CHECK(g.missing(p.town) == "Not learned yet. It takes a Sketch.");
}

TEST_CASE("goals: something not learned yet needs its drawing too") {
    Place p(smallTown());
    Goals g;
    g.toggle(kRadio);
    CHECK(g.needs(p.town, "coil") == 2);
    CHECK(g.needs(p.town, "sketch") == 1);
    p.home.add("sketch", 1);
    REQUIRE(p.town.study("sketch", "radio"));
    CHECK(g.needs(p.town, "sketch") == 0);
}

TEST_CASE("goals: go once they are reached") {
    Place p(smallTown());
    for (const char* item : {"nail", "plank", "coil"}) p.home.add(item, 20);
    Goals g;
    SUBCASE("a level") {
        g.toggle(kBench);
        CHECK(g.fit(p.town).empty());
        REQUIRE(p.town.upgrade("bench"));
        CHECK(g.fit(p.town) == "Goal reached: Bench level 2");
    }
    SUBCASE("a contract") {
        g.toggle(kRoof);
        CHECK(g.fit(p.town).empty());
        REQUIRE(p.town.deliver("roof"));
        CHECK(g.fit(p.town) == "Goal reached: A roof");
    }
    SUBCASE("something built, also when it is not the first") {
        const Goal lamp{Goal::Kind::Recipe, "lamp", 0};
        REQUIRE(p.town.build("lamp"));
        g.toggle(lamp);
        g.built("soup");
        CHECK(g.fit(p.town).empty());
        g.built("lamp");
        CHECK(g.fit(p.town) == "Goal reached: Lamp");
    }
    CHECK_FALSE(g.goal());
    CHECK(g.fit(p.town).empty()); // said once
}

TEST_CASE("goals: what the data no longer has is dropped") {
    Place p(smallTown());
    for (const Goal& bad : {Goal{Goal::Kind::Level, "mill", 1}, Goal{Goal::Kind::Level, "bench", 9}, Goal{Goal::Kind::Recipe, "boat", 0}, Goal{Goal::Kind::Contract, "bridge", 0}}) {
        Goals g;
        g.toggle(bad);
        CHECK(g.bill(p.town).empty());
        CHECK(g.fit(p.town) == "Your goal is no longer there");
        CHECK_FALSE(g.goal());
    }
}

TEST_CASE("goals: are the same after saving, and damage is no goal") {
    for (const Goal& goal : {Goal{}, kBench, kRoof, kRadio}) {
        Goals a, b;
        if (goal) a.toggle(goal);
        b.toggle(kRoof);
        b.load(a.save());
        CHECK(b.goal() == goal);
    }
    for (const char* text : {"null", "3", "[]", "{}", R"({"goals": 1})", R"({"goals": []})", R"({"goals": [4]})", R"({"goals": [{"kind": "boat", "id": "x"}]})",
                             R"({"goals": [{"kind": "level", "id": "bench"}]})", R"({"goals": [{"kind": "level", "id": "bench", "level": -1}]})", R"({"goals": [{"kind": "level", "id": "bench", "level": 1e99}]})",
                             R"({"goals": [{"kind": "contract", "id": 7}]})"}) {
        CAPTURE(text);
        Goals g;
        g.toggle(kRoof);
        std::string error;
        CHECK(goalsSection(g).load(Json::parse(text), &error)); // it never refuses the file
        CHECK_FALSE(g.goal());
    }
}
