// What the raid's display picks out of what it knows: which ways out, which line, and where a mark goes.
#include "Hud.h"
#include "HudTide.h"
#include "HudTop.h"
#include "RaidLand.h"
#include "RaidHud.h"
#include <doctest/doctest.h>

using namespace wl;

namespace {
RaidHudState::Exit way(const char* name, float distance, bool open, bool now = false, double opens = kNever) {
    RaidHudState::Exit e;
    e.name = name;
    e.distance = distance;
    e.open = open;
    e.now = now;
    e.opens = opens;
    return e;
}
using List = std::vector<size_t>;
} // namespace

TEST_CASE("the display shows the two nearest ways out that can be used") {
    std::vector<RaidHudState::Exit> exits{way("Gate", 200, true), way("Skip A", 60, true), way("Skip B", 90, true), way("Boat", 10, false, false, 300.0), way("Hatch", 5, false)};
    CHECK(nearestExits(exits) == List{1, 2});
    exits[0].now = true; // one that is on its way comes first, however far
    CHECK(nearestExits(exits) == List{0, 1});
    CHECK(nearestExits({}).empty());
}

TEST_CASE("the travel list keeps a second exit when either way out becomes urgent") {
    RaidHudState s;
    s.length = 1200.0;
    s.exits = {way("Gate", 50, true), way("Skip", 100, true), way("Hatch", 80, false)};
    HudTop top;
    top.start(s);
    const auto rows = [&] {
        top.update(s, nearestExits(s.exits), 1.0f / 60.0f);
        return top.waysShown();
    };
    CHECK(rows() == 1);
    s.all = true;
    CHECK(rows() == 2); // the locked hatch never appears
    s.exits.push_back(way("Boat", 200, false, false, 80.0));
    CHECK(rows() == 3); // the two open exits and one upcoming boat
    s.all = false;
    CHECK(rows() == 1);
    s.exits[1].closes = 59.0;
    CHECK(rows() == 2);
    s.exits[1].closes = kNever;
    s.exits[0].distance = 25.0f;
    CHECK(rows() == 2);
    s.exits[0].distance = 50.0f;
    s.exits[1].now = true;
    CHECK(rows() == 2);
    s.exits[1].now = false;
    s.course.emplace();
    CHECK(rows() == 2);
    s.course.reset();
    CHECK(rows() == 1);
    s.seconds = 1100.0;
    CHECK(rows() == 2);
    s.exits.clear();
    CHECK(rows() == 0);
}

TEST_CASE("two ways out as far as each other do not take turns") {
    std::vector<RaidHudState::Exit> exits{way("A", 50, true), way("B", 60, true), way("C", 61, true)};
    List shown = nearestExits(exits);
    CHECK(shown == List{0, 1});
    exits[2].distance = 58; // a little nearer than B now
    CHECK(nearestExits(exits, shown) == List{0, 1});
    exits[2].distance = 40;
    CHECK(nearestExits(exits, shown) == List{2, 0});
    exits[1].distance = 47; // the two that show pass each other
    exits[2].distance = 90;
    CHECK(nearestExits(exits, shown) == List{0, 1});
    exits[1].distance = 30;
    CHECK(nearestExits(exits, shown) == List{1, 0});
}

TEST_CASE("the held exit preview puts the active ride first and leaves locked or spent exits off") {
    std::vector<RaidHudState::Exit> exits{
        way("Hatch", 2, false), way("Gate", 140, true), way("Skip", 45, true), way("Here", 220, false, true),
        way("Boat", 12, false, false, 60.0), way("Bridge", 78, true), way("Used", 1, false, false, 0.0)};
    CHECK(exitPreview(exits) == List{3, 2, 5});
    exits[1].open = exits[5].open = false;
    CHECK(exitPreview(exits) == List{3, 2, 4});
    exits[3].now = false;
    exits.push_back(way("Ferry", 110, false, false, 30.0));
    CHECK(exitPreview(exits) == List{2, 7});
    exits[2].open = false;
    CHECK(exitPreview(exits) == List{7});
    exits[4].opens = 30.0;
    CHECK(exitPreview(exits) == List{4}); // the nearer of two that open together
    exits[4].opens = exits[7].opens = kNever;
    CHECK(exitPreview(exits).empty());
}

TEST_CASE("with every way out shut the display shows what opens next") {
    const std::vector<RaidHudState::Exit> exits{way("Gate", 20, false), way("Skip", 300, false, false, 90.0), way("Boat", 30, false, false, 400.0)};
    CHECK(nearestExits(exits) == List{1});
    CHECK(nearestExits({way("Hatch", 5, false)}).empty()); // it needs a key, and time does not bring one
}

TEST_CASE("one line at a time, and none that is out of date") {
    RaidSays says;
    CHECK(says.line().empty());
    CHECK(says.shown() == 0.0f);
    says.say("Slack water: the sea is at its lowest", "tide");
    says.say("The Barrage horn sounds");
    CHECK(says.line() == "Slack water: the sea is at its lowest");
    says.say("Flood: the water is rising", "tide"); // the older one is no longer true
    CHECK(says.line() == "Flood: the water is rising");
    says.update(3.0f); // others wait: its time is short
    CHECK(says.line() == "The Barrage horn sounds");
    says.update(3.0f); // nobody waits now
    CHECK(says.line() == "The Barrage horn sounds");
    says.say("Your pack is full", "notice", true); // what you just did comes first
    CHECK(says.line() == "Your pack is full");
    says.update(3.0f);
    says.update(6.0f);
    CHECK(says.line().empty());
}

TEST_CASE("many lines at once do not pile up for long") {
    RaidSays says;
    for (int i = 0; i < 20; ++i) says.say("Line " + std::to_string(i));
    float time = 0.0f;
    for (; !says.line().empty(); time += 0.1f) says.update(0.1f);
    CHECK(time < 16.0f);
}

TEST_CASE("the tide says how long a place stays dry") {
    HudTide tide;
    HudTide::State s;
    s.curve = {1.0f, 0.0f, 0.5f};
    s.phase = "Low tide", s.water = -9.0f, s.ground = 5.0f, s.floods = 939.0;
    tide.set(s, 0.0f);
    CHECK(tide.here().words == "Floods here in");
    CHECK(tide.here().time == "15:39");
    CHECK_FALSE(tide.here().soon);
    CHECK(tide.more() == "Water is 14 m below you");
    CHECK(tide.level(0.0f) == 1.0f);
    CHECK(tide.level(0.75f) == doctest::Approx(0.25f));
    CHECK(tide.level(7.0f) == 0.5f);
    s.floods = 31.0;
    tide.set(s, 0.1f);
    CHECK(tide.here().soon);
    s.floods = 0.0, s.water = 5.8f;
    tide.set(s, 0.1f);
    CHECK(tide.here().words == "The sea is 0.8 m deep here");
    CHECK(tide.more() == "The water is at its lowest");
    CHECK(tide.here().time.empty());
    s.floods = kNever;
    tide.set(s, 0.1f);
    CHECK(tide.here().words == "Stays dry here to the end");
    CHECK_FALSE(tide.here().soon);
}

TEST_CASE("a map brings its own hazard, a new one for each raid") {
    const LandRef land = greyLand();
    const auto one = land->hazard(), two = land->hazard();
    REQUIRE(one);
    CHECK(one != two);
    CHECK(dynamic_cast<const HudTide*>(one.get()) != nullptr);
}

TEST_CASE("the marks in the world know what else is in the middle of the picture") {
    HudState s;
    CHECK(busyWith(s).empty());
    s.prompt = {.key = "E", .verb = "Take", .thing = "Bolts", .at = vec2(1000.0f, 600.0f)};
    REQUIRE(busyWith(s).size() == 1);
    CHECK(busyWith(s)[0].from.x < 1000.0f);
    CHECK(busyWith(s)[0].to.x > 1300.0f);
    s.prompt.at = vec2(1800.0f, 600.0f); // the card goes to the other side
    CHECK(busyWith(s)[0].from.x < 1500.0f);
}

TEST_CASE("ways out are named as one would say it") {
    CHECK(wayName("Skip, lightship") == "Skip at the lightship");
    CHECK(wayName("Boat, Pumphouse Nine") == "Boat at Pumphouse Nine");
    CHECK(wayName("Boat, Cable Halls") == "Boat at the Cable Halls");
    CHECK(wayName("Bell buoy B") == "Bell buoy B");
}

TEST_CASE("the top hears of the body and the aim") {
    HudState s;
    s.health = 60.0f, s.vest = 20.0f, s.aimBlend = 0.4f;
    RaidHudState r;
    tellBody(r, s);
    CHECK(r.body == 80.0f);
    CHECK(r.aim == 0.4f);
}
