// The four ways out, the ways a raid ends, and what comes home from each.
#include "HudWords.h"
#include "RaidGround.h"
#include <algorithm>
#include <doctest/doctest.h>

using namespace wl;
using From = StandInPack::From;
using State = Raid::ExitState;

namespace {
constexpr std::array kAll{Difficulty::Calm, Difficulty::Fair, Difficulty::Spring};

constexpr double at(int minutes, int seconds) { return 60.0 * minutes + seconds; }

struct Setup {
    Difficulty difficulty = Difficulty::Fair;
    std::optional<LostPack> lost = {};
    Carried* carried = nullptr; // instead of the stand-in pack
    RaidMap map = RaidGround().map();
    RaidRules rules = {};
};

// A raid on the grey ground with somebody in it who stands, or swims, wherever a test says.
struct Outing {
    RaidRules rules;
    StandInTide tide;
    RaidMap map;
    StandInPack pack;
    Raid raid;
    vec3 stand{0.0f, 5.0f, -10.0f}; // the ground under you
    bool alive = true;
    struct Seen {
        double at;
        RaidEvent event;
    };
    std::vector<Seen> seen;

    explicit Outing(const Setup& s = {})
        : rules(s.rules), tide(rules.timesFor(s.difficulty), rules.tide), map(s.map), raid(rules, s.difficulty, tide, map, s.carried ? *s.carried : pack, 7, s.lost) {}

    RaidPlayer player(bool use = false) const { return {{stand.x, std::max(stand.y, raid.water() - 1.2f), stand.z}, alive, use}; }
    void step(float dt = 0.25f, bool use = false) {
        raid.step(player(use), dt);
        for (RaidEvent& e : raid.events) seen.push_back({raid.seconds(), std::move(e)});
        raid.events.clear();
    }
    void to(double seconds) {
        while (!raid.ended() && raid.seconds() < seconds - 1.0e-6) step(static_cast<float>(std::min(0.25, seconds - raid.seconds())));
    }
    void press() { step(0.25f, true); }
    void pressAt(double seconds) {
        to(seconds - 0.25);
        press();
    }
    int count(RaidFx fx) const {
        return static_cast<int>(std::count_if(seen.begin(), seen.end(), [&](const Seen& s) { return s.event.type == fx; }));
    }
    int ends() const { return count(RaidFx::Left) + count(RaidFx::Down) + count(RaidFx::SeaTook); }
    const Seen& last(RaidFx fx) const {
        const auto it = std::find_if(seen.rbegin(), seen.rend(), [&](const Seen& s) { return s.event.type == fx; });
        REQUIRE(it != seen.rend());
        return *it;
    }
    std::vector<size_t> all(ExitKind kind) const {
        std::vector<size_t> out;
        for (size_t i = 0; i < map.exits.size(); ++i)
            if (map.exits[i].kind == kind) out.push_back(i);
        return out;
    }
    size_t first(ExitKind kind) const { return all(kind).at(0); }
    size_t boatAt(const std::string& site) const {
        for (const size_t i : all(ExitKind::Boat))
            if (RaidGround::siteAt(map.exits[i].at.z) == site) return i;
        FAIL("no boat at " << site);
        return 0;
    }
    void goTo(size_t exit) { stand = map.exits[exit].at; }
    void board(size_t exit) { stand = map.exits[exit].board; }
};

std::vector<std::string> list(const Json& things) {
    std::vector<StandInPack::Item> items;
    CHECK(StandInPack::read(things, items));
    std::vector<std::string> out;
    for (const StandInPack::Item& i : items) out.push_back(i.id + " " + std::to_string(i.count));
    std::sort(out.begin(), out.end());
    return out;
}
using Lines = std::vector<std::string>;

// One of each sort: what you set out with, the free kit and what you found, in the pouch and out of it.
void fill(StandInPack& p) {
    p.put({"halyard", 1, From::Own, false});
    p.put({"watch", 1, From::Own, true});
    p.put({"bandage", 1, From::Free, false});
    p.put({"small_pack", 1, From::Free, true}); // even in the pouch
    p.put({"gun_coil", 2, From::Found, false});
    p.put({"radio_valve", 1, From::Found, true});
}

double scale(Difficulty d) { return static_cast<double>(RaidRules{}.rules(d).minutes) / 25.0; }

// How a raid can end, for tests that try each of them.
enum class Ending { Gate, Down, Sea };
void end(Outing& o, Ending how) {
    if (how == Ending::Gate) o.goTo(o.first(ExitKind::Gate));
    if (how == Ending::Down) o.alive = false;
    if (how == Ending::Sea) o.to(at(60, 0));
    else o.step();
    REQUIRE(o.raid.ended());
}
} // namespace

// --- The gate ---------------------------------------------------------------------------------

TEST_CASE("raid gate: you walk through it, free, from the first second") {
    Outing o;
    o.pack.put({"gun_coil", 1, From::Found, false});
    const size_t gate = o.first(ExitKind::Gate);
    CHECK(o.raid.open(gate));
    CHECK(std::abs(o.raid.window(gate).to - at(22, 21)) <= 3.0);
    CHECK(o.raid.status(gate) == "Open until 22:21"); // as the design has it
    o.stand = o.map.exits[gate].at + vec3(o.map.exits[gate].half.x + 0.3f, 0, 0);
    o.step();
    CHECK_FALSE(o.raid.ended()); // beside it
    o.goTo(gate);
    CHECK(o.raid.prompt(o.player()).empty()); // no key to press
    o.step();
    REQUIRE(o.raid.ended());
    CHECK(o.raid.result().how == RaidEnd::Left);
    CHECK(o.raid.result().exit == o.map.exits[gate].name);
    CHECK(o.raid.result().seconds == 0.5);
    CHECK(list(o.raid.result().home) == Lines{"gun_coil 1"});
    REQUIRE(o.seen.size() == 1);
    CHECK(o.seen[0].event.type == RaidFx::Left);
    CHECK(o.seen[0].event.noise == 0.0f);
}

TEST_CASE("raid gate: the sea closes it at 22:21") {
    for (const Difficulty d : kAll) {
        const double k = scale(d);
        CAPTURE(k);
        Outing in({.difficulty = d}), late({.difficulty = d});
        in.to(k * at(22, 21) - 3.0 * k);
        in.goTo(in.first(ExitKind::Gate));
        in.step();
        CHECK(in.raid.ended());

        const size_t gate = late.first(ExitKind::Gate);
        late.to(k * at(22, 21) + 3.0 * k);
        CHECK_FALSE(late.raid.open(gate));
        CHECK(late.raid.status(gate) == "Closed");
        late.goTo(gate);
        late.press();
        late.to(k * at(24, 30));
        CHECK_FALSE(late.raid.ended());
    }
}

// --- Skips ------------------------------------------------------------------------------------

TEST_CASE("raid skip: it can be called from 4:00 until 20:00") {
    for (const Difficulty d : kAll) {
        const double k = scale(d);
        CAPTURE(k);
        const double from = k * at(4, 0), to = k * at(20, 0);
        const auto called = [&](double when) {
            Outing o({.difficulty = d});
            const size_t skip = o.first(ExitKind::Skip);
            o.goTo(skip);
            o.pressAt(when);
            CHECK(o.count(RaidFx::SkipCalled) + o.count(RaidFx::Refused) == 1);
            if (o.count(RaidFx::Refused) > 0) {
                CHECK(o.last(RaidFx::Refused).event.noise == 0.0f);
                CHECK(o.last(RaidFx::Refused).event.text.find(o.map.exits[skip].name) != std::string::npos);
                CHECK(o.raid.exit(skip).state == State::Idle);
            }
            return o.count(RaidFx::SkipCalled) == 1;
        };
        CHECK_FALSE(called(1.0));
        CHECK_FALSE(called(from - 0.25));
        CHECK(called(from + 0.25));
        CHECK(called(0.5 * (from + to)));
        CHECK(called(to - 0.25));
        CHECK_FALSE(called(to + 0.25));
    }
}

TEST_CASE("raid skip: it opens on the second and says when") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip);
    CHECK(o.raid.status(skip) == "Opens at 4:00");
    o.to(at(4, 0) - 0.25);
    CHECK_FALSE(o.raid.open(skip));
    o.step();
    CHECK(o.raid.open(skip));
    CHECK(o.raid.status(skip) == "Open until 20:00");
    o.to(at(20, 0) - 0.25);
    CHECK(o.raid.open(skip));
    o.step();
    CHECK_FALSE(o.raid.open(skip));
    CHECK(o.raid.status(skip) == "Closed");
}

TEST_CASE("raid skip: call it, wait 40 seconds in the noise, and ride out") {
    for (const Difficulty d : kAll) {
        Outing o({.difficulty = d});
        const size_t skip = o.all(ExitKind::Skip)[1];
        o.goTo(skip);
        o.pressAt(400.0);
        CHECK(o.last(RaidFx::SkipCalled).event.noise == 120.0f);
        CHECK(o.last(RaidFx::SkipCalled).event.at.x == o.map.exits[skip].at.x);
        CHECK(o.last(RaidFx::SkipCalled).event.at.z == o.map.exits[skip].at.z);
        CHECK(o.raid.exit(skip).state == State::Coming);
        CHECK(o.raid.status(skip) == "Comes in 40 s");
        o.board(skip);
        o.to(439.75);
        CHECK(o.count(RaidFx::CarHere) == 0);
        CHECK_FALSE(o.raid.ended()); // standing where it stops is not enough
        o.step();
        CHECK(o.last(RaidFx::CarHere).at == 440.0);
        REQUIRE(o.raid.ended());
        CHECK(o.raid.result().how == RaidEnd::Left);
        CHECK(o.raid.result().exit == o.map.exits[skip].name);
        CHECK(o.raid.result().seconds == 440.0);
    }
}

TEST_CASE("raid skip: the winch is heard from 120 m until the car is there") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip);
    o.goTo(skip);
    o.pressAt(400.0);
    o.stand = {0.0f, 5.0f, -10.0f}; // somebody else's trouble now
    o.to(500.0);
    CHECK(o.count(RaidFx::Winch) >= 4);
    double before = 400.0;
    for (const Outing::Seen& s : o.seen) {
        if (s.event.type != RaidFx::Winch) {
            if (s.event.type != RaidFx::SkipCalled) CHECK(s.event.noise == 0.0f);
            continue;
        }
        CHECK(s.event.noise == 120.0f);
        CHECK(s.event.at.z == o.map.exits[skip].at.z);
        CHECK(s.at < 440.0);
        CHECK(s.at - before <= 10.0); // a machine that comes near half way still hears it
        before = s.at;
    }
}

TEST_CASE("raid skip: miss the car and that pylon is done, the other two are not") {
    Outing o;
    const std::vector<size_t> skips = o.all(ExitKind::Skip);
    REQUIRE(skips.size() == 3);
    o.goTo(skips[0]);
    o.pressAt(300.0);
    o.to(500.0); // at the pylon, not where the car stops
    CHECK_FALSE(o.raid.ended());
    CHECK(o.count(RaidFx::CarHere) == 1);
    CHECK(o.count(RaidFx::CarGone) == 1);
    CHECK(o.last(RaidFx::CarHere).at == 340.0);
    CHECK(o.last(RaidFx::CarGone).at > 340.0);
    CHECK(o.raid.exit(skips[0]).state == State::Used);
    CHECK(o.raid.status(skips[0]) == "Used");
    CHECK_FALSE(o.raid.open(skips[0]));
    o.press();
    o.board(skips[0]); // too late
    o.to(600.0);
    CHECK_FALSE(o.raid.ended());
    CHECK(o.count(RaidFx::SkipCalled) == 1);

    for (const size_t other : {skips[1], skips[2]}) {
        CHECK(o.raid.open(other));
        o.goTo(other);
        o.press();
        CHECK(o.raid.exit(other).state == State::Coming);
    }
    CHECK(o.count(RaidFx::SkipCalled) == 3);
    o.board(skips[2]);
    o.to(700.0);
    REQUIRE(o.raid.ended());
    CHECK(o.raid.result().exit == o.map.exits[skips[2]].name);
}

TEST_CASE("raid skip: calling again does not hurry it") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip);
    o.goTo(skip);
    o.pressAt(400.0);
    for (int i = 0; i < 40; ++i) o.press();
    CHECK(o.count(RaidFx::SkipCalled) == 1);
    CHECK(o.count(RaidFx::Refused) == 0);
    CHECK(o.raid.exit(skip).comes == 440.0);
    CHECK(o.raid.status(skip) == "Comes in 30 s");
}

TEST_CASE("raid skip: one called in time still comes after 20:00") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip);
    o.goTo(skip);
    o.pressAt(at(19, 59));
    o.board(skip);
    o.to(at(20, 39) - 0.25);
    CHECK(o.raid.status(skip) == "Comes in 1 s");
    o.step();
    REQUIRE(o.raid.ended());
    CHECK(o.raid.result().how == RaidEnd::Left);
}

// --- Boats ------------------------------------------------------------------------------------

TEST_CASE("raid boat: one comes in where there are 2 m of water, not before") {
    struct Row {
        const char* site;
        double from;
    };
    for (const Difficulty d : kAll)
        for (const Row& row : {Row{"Keelyard", at(17, 30)}, Row{"Cable Halls", at(18, 30)}, Row{"Pumphouse Nine", at(20, 30)}}) {
            const double k = scale(d);
            CAPTURE(k);
            CAPTURE(std::string(row.site));
            Outing o({.difficulty = d});
            const size_t boat = o.boatAt(row.site);
            o.goTo(boat);
            o.pressAt(k * row.from - 6.0 * k);
            CHECK(o.count(RaidFx::Refused) == 1);
            CHECK(o.last(RaidFx::Refused).event.noise == 0.0f);
            CHECK(o.count(RaidFx::BellRung) == 0);
            CHECK(o.raid.water() - o.map.exits[boat].at.y == doctest::Approx(2.0f).epsilon(0.1));
            o.pressAt(k * row.from + 6.0 * k);
            CHECK(o.count(RaidFx::Refused) == 1);
            CHECK(o.count(RaidFx::BellRung) == 1);
        }
}

TEST_CASE("raid boat: none comes in on the ebb, deep as it is") {
    Outing o;
    for (const size_t boat : o.all(ExitKind::Boat)) {
        const ExitPlace& p = o.map.exits[boat];
        CAPTURE(p.name);
        CHECK(o.raid.water() - p.at.y >= 1.9f);
        CHECK_FALSE(o.raid.open(boat));
        CHECK(o.raid.status(boat).find("Opens at") == 0);
        o.goTo(boat);
        o.press();
        CHECK(o.last(RaidFx::Refused).event.at.z == p.at.z);
    }
    CHECK(o.count(RaidFx::Refused) == 3);
    CHECK(o.count(RaidFx::BellRung) == 0);
}

TEST_CASE("raid boat: a tide that says the water is deep now does not bring one on the ebb either") {
    // The stand-in only looks from the flood on. The real tide need not.
    struct Honest : RaidTide {
        StandInTide curve{RaidTimes{}, TideShape{}};
        float height(double seconds) const override { return curve.height(seconds); }
        double reaches(float level, double from) const override {
            for (double t = from; t <= at(25, 0); t += 0.25)
                if (height(t) >= level) return t;
            return kNever;
        }
    };
    const RaidRules rules;
    const RaidMap map = RaidGround().map();
    const Honest tide;
    StandInPack pack;
    Raid raid(rules, Difficulty::Fair, tide, map, pack, 1);
    for (size_t i = 0; i < raid.exits(); ++i) {
        if (raid.place(i).kind != ExitKind::Boat) continue;
        CAPTURE(raid.place(i).name);
        CHECK_FALSE(raid.open(i));
        CHECK(raid.window(i).from > at(17, 0));
    }
}

TEST_CASE("raid boat: ring the bell, wait 45 seconds, climb in") {
    for (const Difficulty d : kAll) {
        Outing o({.difficulty = d});
        const size_t boat = o.boatAt("Keelyard");
        const double when = std::floor(scale(d) * at(19, 0));
        o.goTo(boat);
        o.pressAt(when);
        CHECK(o.last(RaidFx::BellRung).event.noise == 200.0f);
        CHECK(o.last(RaidFx::BellRung).event.at.z == o.map.exits[boat].at.z);
        CHECK(o.last(RaidFx::BellRung).event.at.y == doctest::Approx(o.raid.water())); // the buoy floats
        CHECK(o.raid.status(boat) == "Comes in 45 s");
        o.board(boat);
        o.to(when + 44.75);
        CHECK(o.count(RaidFx::BoatHere) == 0);
        CHECK_FALSE(o.raid.ended());
        o.step();
        CHECK(o.count(RaidFx::BoatHere) == 1);
        REQUIRE(o.raid.ended());
        CHECK(o.raid.result().how == RaidEnd::Left);
        CHECK(o.raid.result().exit == o.map.exits[boat].name);
        CHECK(o.raid.result().seconds == when + 45.0);
        CHECK(o.count(RaidFx::Winch) == 0); // a boat has none: only the bell is loud
    }
}

TEST_CASE("raid boat: one that left without you can be rung for again") {
    Outing o;
    const size_t boat = o.boatAt("Cable Halls");
    o.goTo(boat);
    o.pressAt(at(19, 0));
    o.to(at(21, 0));
    CHECK_FALSE(o.raid.ended());
    CHECK(o.count(RaidFx::BoatHere) == 1);
    CHECK(o.count(RaidFx::BoatGone) == 1);
    CHECK(o.raid.open(boat));
    o.press();
    CHECK(o.count(RaidFx::BellRung) == 2);
    o.board(boat);
    o.to(at(22, 0));
    CHECK(o.raid.ended());
}

TEST_CASE("raid boat: you can leave in the last one") {
    for (const Difficulty d : kAll) {
        const double leaves = scale(d) * at(24, 30);
        CAPTURE(leaves);
        Outing o({.difficulty = d});
        const size_t boat = o.boatAt("Pumphouse Nine");
        o.goTo(boat);
        o.pressAt(leaves - 46.0);
        CHECK(o.count(RaidFx::BellRung) == 1);
        o.board(boat);
        o.to(at(60, 0));
        CHECK(o.raid.result().how == RaidEnd::Left);
        CHECK(o.raid.result().exit == o.map.exits[boat].name);
        CHECK(o.raid.result().seconds < leaves);
        CHECK(o.ends() == 1);
    }
}

TEST_CASE("raid boat: the last one leaves at 24:30 and no bell brings another") {
    for (const Difficulty d : kAll) {
        const double leaves = scale(d) * at(24, 30);
        CAPTURE(leaves);
        Outing o({.difficulty = d});
        const size_t boat = o.boatAt("Keelyard");
        o.goTo(boat);
        o.pressAt(leaves - 50.0);
        CHECK(o.count(RaidFx::BellRung) == 1);
        o.to(leaves - 0.5);
        CHECK(o.raid.exit(boat).state == State::Here);
        o.to(leaves + 0.25);
        CHECK(std::abs(o.last(RaidFx::BoatGone).at - leaves) <= 0.25);
        CHECK(o.raid.status(boat) == "Closed");
        o.press();
        CHECK(o.count(RaidFx::BellRung) == 1);
        CHECK(o.count(RaidFx::Refused) == 1);
        o.board(boat);
        o.to(at(60, 0));
        CHECK(o.raid.result().how == RaidEnd::Sea);

        // A bell so late that the boat would come after that brings none.
        Outing late({.difficulty = d});
        late.goTo(boat);
        late.pressAt(leaves - 44.5);
        CHECK(late.count(RaidFx::BellRung) == 0);
        CHECK(late.count(RaidFx::Refused) == 1);
    }
}

// --- The hatch --------------------------------------------------------------------------------

TEST_CASE("raid hatch: a key opens it at any time, in silence, and is used up") {
    for (const Difficulty d : kAll)
        for (const double when : {0.25, scale(d) * at(12, 30), scale(d) * at(24, 59)}) {
            CAPTURE(when);
            Outing o({.difficulty = d});
            const size_t hatch = o.first(ExitKind::Hatch);
            o.pack.put({kHatchKey, 2, From::Found, false});
            o.goTo(hatch);
            if (when > 0.5) o.to(when - 0.25);
            CHECK_FALSE(o.raid.ended()); // standing on it does nothing
            const size_t before = o.seen.size();
            o.press();
            REQUIRE(o.raid.ended());
            CHECK(o.raid.result().how == RaidEnd::Left);
            CHECK(o.raid.result().exit == o.map.exits[hatch].name);
            CHECK(o.raid.result().seconds == doctest::Approx(when));
            CHECK(list(o.raid.result().home) == Lines{"hatch_key 1"});
            CHECK(o.count(RaidFx::HatchOpened) == 1);
            for (size_t i = before; i < o.seen.size(); ++i) CHECK(o.seen[i].event.noise == 0.0f);
        }
}

TEST_CASE("raid hatch: without a key it stays shut") {
    Outing o;
    const size_t hatch = o.first(ExitKind::Hatch);
    o.goTo(hatch);
    CHECK(o.raid.status(hatch) == "Needs a hatch key");
    o.press();
    CHECK(o.count(RaidFx::Refused) == 1);
    CHECK(o.last(RaidFx::Refused).event.noise == 0.0f);
    CHECK_FALSE(o.last(RaidFx::Refused).event.text.empty());
    CHECK_FALSE(o.raid.ended());
    o.pack.put({kHatchKey, 1, From::Own, true});
    CHECK(o.raid.status(hatch) == "Open with your key");
    o.press();
    REQUIRE(o.raid.ended());
    CHECK(list(o.raid.result().home).empty());
}

// --- All of them ------------------------------------------------------------------------------

TEST_CASE("raid exits: the use key works within reach and nowhere else") {
    Outing o;
    o.pack.put({kHatchKey, 1, From::Own, false});
    o.to(at(5, 0));
    const float reach = o.raid.times().reach;
    for (size_t i = 0; i < o.map.exits.size(); ++i) {
        const ExitPlace& p = o.map.exits[i];
        CAPTURE(p.name);
        o.stand = p.at - vec3(reach + 0.2f, 0, 0);
        if (p.kind != ExitKind::Gate) {
            CHECK(o.raid.prompt(o.player()).empty());
            o.press();
            CHECK_FALSE(o.raid.ended());
            o.stand = p.at + vec3(0, 5, 0); // a floor above
            CHECK(o.raid.prompt(o.player()).empty());
            o.stand = p.at - vec3(reach - 0.2f, 0, 0);
            CHECK_FALSE(o.raid.prompt(o.player()).empty());
        }
    }
    CHECK(o.count(RaidFx::SkipCalled) + o.count(RaidFx::BellRung) + o.count(RaidFx::HatchOpened) + o.count(RaidFx::Refused) == 0);
}

TEST_CASE("raid exits: a prompt says what the key will do") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip), boat = o.boatAt("Keelyard"), hatch = o.first(ExitKind::Hatch);
    o.goTo(skip);
    CHECK(o.raid.prompt(o.player()) == o.map.exits[skip].name + ": Opens at 4:00");
    o.to(at(4, 0));
    CHECK(o.raid.prompt(o.player()) == "Call the skip, 40 s");
    o.goTo(hatch);
    CHECK(o.raid.prompt(o.player()) == o.map.exits[hatch].name + ": Needs a hatch key");
    o.pack.put({kHatchKey, 1, From::Own, false});
    CHECK(o.raid.prompt(o.player()) == "Open the hatch and leave");
    o.goTo(boat);
    o.to(at(18, 0));
    CHECK(o.raid.prompt(o.player()) == "Ring for the boat, 45 s");
    o.alive = false;
    CHECK(o.raid.prompt(o.player()).empty());
}

TEST_CASE("raid exits: the card of the display says the same, and shows no key that does nothing") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip), boat = o.boatAt("Keelyard"), hatch = o.first(ExitKind::Hatch);
    const auto card = [&](bool key = false) { return raidAhead(o.raid, o.player(), "E", key); };
    CHECK(card().prompt.empty());
    o.goTo(skip);
    Ahead a = card();
    CHECK(a.prompt.key.empty());
    CHECK(a.prompt.verb.empty());
    CHECK(a.prompt.thing == o.map.exits[skip].name);
    CHECK(a.prompt.more == "Opens in 4:00");
    CHECK(a.prompt.sign == "exit_skip");
    CHECK(a.at.y > o.map.exits[skip].at.y + 1.0f);
    o.to(at(4, 0));
    a = card();
    CHECK(a.prompt.key == "E");
    CHECK(a.prompt.verb == "Call");
    CHECK(a.prompt.more == "Here in 0:40");
    o.press();
    CHECK(card().prompt.empty()); // it is on its way
    o.goTo(hatch);
    CHECK(card().prompt.key.empty());
    CHECK(card().prompt.more == "Needs a hatch key");
    CHECK(card(true).prompt.key == "E");
    CHECK(card(true).prompt.verb == "Open");
    o.goTo(boat);
    o.to(at(18, 0));
    CHECK(card().prompt.verb == "Ring for");
    CHECK(card().at.y > o.raid.water()); // over the buoy, which floats
    o.alive = false;
    CHECK(card().prompt.empty());
}

TEST_CASE("raid exits: the tide's curve for the display runs from low to high, and ends high") {
    Outing o;
    const std::vector<float> h = tideCurve(o.raid, 100);
    REQUIRE(h.size() == 101);
    CHECK(*std::min_element(h.begin(), h.end()) == 0.0f);
    CHECK(*std::max_element(h.begin(), h.end()) == 1.0f);
    CHECK(h.back() > 0.9f);
    const size_t low = static_cast<size_t>(std::min_element(h.begin(), h.end()) - h.begin());
    const double seconds = static_cast<double>(o.raid.times().length) * static_cast<double>(low) / 100.0;
    CHECK(o.raid.waterAt(seconds) <= o.raid.waterAt(0.0));
    CHECK(o.raid.phaseAt(seconds + 1.0) == Phase::Slack);
}

TEST_CASE("raid exits: paused, no time passes, the sea stands still and nothing happens") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip);
    o.goTo(skip);
    o.pressAt(at(15, 0));
    o.to(at(15, 30));
    const float water = o.raid.water();
    const size_t events = o.seen.size();
    const std::string status = o.raid.status(skip);
    o.raid.setPaused(true);
    CHECK(o.raid.paused());
    o.board(skip);
    for (int i = 0; i < 400; ++i) o.step(0.25f, true);
    o.goTo(o.first(ExitKind::Gate)); // not even this
    o.step();
    o.alive = false;
    o.step();
    CHECK_FALSE(o.raid.ended());
    CHECK(o.raid.seconds() == at(15, 30));
    CHECK(o.raid.water() == water);
    CHECK(o.raid.status(skip) == status);
    CHECK(o.seen.size() == events);

    o.raid.setPaused(false);
    o.alive = true;
    o.board(skip);
    o.to(at(15, 40) - 0.25);
    CHECK_FALSE(o.raid.ended());
    o.step();
    CHECK(o.raid.ended()); // the ten seconds that were left
    CHECK(o.raid.water() > water);
}

// --- One end ----------------------------------------------------------------------------------

TEST_CASE("raid end: going down beats leaving in the same step") {
    const auto down = [](Outing& o, bool use) {
        CAPTURE(o.raid.seconds());
        o.alive = false;
        o.step(0.25f, use);
        REQUIRE(o.raid.ended());
        CHECK(o.raid.result().how == RaidEnd::Down);
        CHECK(o.raid.result().exit.empty());
        CHECK(o.count(RaidFx::Down) == 1);
        CHECK(o.ends() == 1);
    };
    Outing gate;
    gate.goTo(gate.first(ExitKind::Gate));
    down(gate, false);

    Outing hatch;
    hatch.goTo(hatch.first(ExitKind::Hatch));
    hatch.pack.put({kHatchKey, 1, From::Own, false});
    down(hatch, true);
    CHECK(list(hatch.raid.result().lost) == Lines{"hatch_key 1"}); // it was not used
    CHECK(hatch.count(RaidFx::HatchOpened) == 0);

    Outing skip;
    skip.goTo(skip.first(ExitKind::Skip));
    skip.pressAt(400.0);
    skip.board(skip.first(ExitKind::Skip));
    skip.to(439.75);
    down(skip, false);

    Outing sea; // and it beats the sea
    sea.to(at(25, 0) - 0.25);
    down(sea, false);
}

TEST_CASE("raid end: a raid ends once and then stands still") {
    for (const Ending how : {Ending::Gate, Ending::Down, Ending::Sea}) {
        Outing o;
        fill(o.pack);
        end(o, how);
        const double when = o.raid.seconds();
        const Json home = o.raid.result().home, lost = o.raid.result().lost;
        const size_t events = o.seen.size();
        o.pack.put({kHatchKey, 1, From::Own, false});
        for (const size_t i : {o.first(ExitKind::Gate), o.first(ExitKind::Hatch), o.first(ExitKind::Skip)}) {
            o.goTo(i);
            for (const bool alive : {true, false}) {
                o.alive = alive;
                o.press();
            }
        }
        CHECK(o.ends() == 1);
        CHECK(o.seen.size() == events);
        CHECK(o.raid.seconds() == when);
        CHECK(o.raid.result().home == home);
        CHECK(o.raid.result().lost == lost);
        CHECK(o.raid.prompt(o.player()).empty());
    }
}

TEST_CASE("raid end: two ways out in one place are still one way out") {
    RaidMap map;
    const vec3 here{0.0f, 5.0f, 0.0f};
    map.exits = {{ExitKind::Gate, "One", here, here, {2, 2}}, {ExitKind::Gate, "Two", here, here, {2, 2}}, {ExitKind::Hatch, "Three", here, here, {}}};
    for (const bool use : {false, true}) {
        Outing o({.map = map});
        o.stand = here;
        o.pack.put({kHatchKey, 1, From::Own, false});
        o.step(0.25f, use);
        REQUIRE(o.raid.ended());
        CHECK(o.ends() == 1);
        CHECK(o.raid.result().exit == (use ? "Three" : "One"));
    }
}

TEST_CASE("raid end: at 25:00 the sea takes what you carry") {
    Outing o;
    fill(o.pack);
    o.to(at(25, 0) - 0.25);
    CHECK_FALSE(o.raid.ended());
    o.step();
    REQUIRE(o.raid.ended());
    CHECK(o.raid.result().how == RaidEnd::Sea);
    CHECK(o.raid.result().seconds == at(25, 0));
    CHECK(o.raid.result().lasts == at(25, 0));
    CHECK(o.count(RaidFx::SeaTook) == 1);
    CHECK(o.ends() == 1);
    CHECK(list(o.raid.result().lost) == Lines{"gun_coil 2", "halyard 1"});
}

// --- What comes home --------------------------------------------------------------------------

TEST_CASE("raid end: what comes home, on each setting and from each ending") {
    const Lines everything{"gun_coil 2", "halyard 1", "radio_valve 1", "watch 1"}, pouch{"radio_valve 1", "watch 1"}, rest{"gun_coil 2", "halyard 1"};
    struct Row {
        Difficulty d;
        Lines home, lost; // when you don't get out
        bool pack;
    };
    for (const Row& row : {Row{Difficulty::Calm, {"halyard 1", "radio_valve 1", "watch 1"}, {"gun_coil 2"}, false}, Row{Difficulty::Fair, pouch, rest, true},
                           Row{Difficulty::Spring, pouch, rest, false}})
        for (const Ending how : {Ending::Gate, Ending::Down, Ending::Sea}) {
            CAPTURE(static_cast<int>(row.d));
            CAPTURE(static_cast<int>(how));
            Outing o({.difficulty = row.d});
            fill(o.pack);
            end(o, how);
            const RaidResult& r = o.raid.result();
            const bool out = how == Ending::Gate;
            CHECK(r.difficulty == row.d);
            CHECK(list(r.home) == (out ? everything : row.home));
            CHECK(list(r.lost) == (out ? Lines{} : row.lost));
            CHECK(r.pack.has_value() == (!out && row.pack));
            if (r.pack) {
                CHECK(list(r.pack->things) == row.lost);
                CHECK(r.pack->raid == 7);
            }
            CHECK(o.pack.items().empty()); // nothing is left in a raid that is over
        }
}

TEST_CASE("raid end: the free kit goes back, whatever happens") {
    for (const Difficulty d : kAll)
        for (const Ending how : {Ending::Gate, Ending::Down, Ending::Sea}) {
            Outing o({.difficulty = d});
            for (const KitItem& k : o.rules.freeKit) o.pack.put({k.id, k.count, From::Free, false});
            o.pack.put({"bodkin_round", 6, From::Found, false}); // the same rounds, but these you found
            end(o, how);
            const RaidResult& r = o.raid.result();
            const bool out = how == Ending::Gate;
            CHECK(list(r.home) == (out ? Lines{"bodkin_round 6"} : Lines{}));
            CHECK(list(r.lost) == (out ? Lines{} : Lines{"bodkin_round 6"}));
            if (r.pack) CHECK(list(r.pack->things) == Lines{"bodkin_round 6"});
        }
    Outing o;
    for (const KitItem& k : o.rules.freeKit) o.pack.put({k.id, k.count, From::Free, false});
    end(o, Ending::Down);
    CHECK(list(o.raid.result().lost).empty());
    CHECK_FALSE(o.raid.result().pack); // no empty pack on the wrack line
}

TEST_CASE("raid end: the rules say if the sea leaves you a pack") {
    Setup s;
    s.rules.times.seaLeavesPack = false;
    Outing sea(s), down(s);
    fill(sea.pack);
    fill(down.pack);
    end(sea, Ending::Sea);
    end(down, Ending::Down);
    CHECK_FALSE(sea.raid.result().pack);
    CHECK(list(sea.raid.result().lost) == Lines{"gun_coil 2", "halyard 1"});
    CHECK(down.raid.result().pack);
}

// --- The lost pack ----------------------------------------------------------------------------

namespace {
// The pack of somebody who went down at the Keelyard on Fair Tide.
LostPack lostAtKeelyard() {
    Outing o;
    fill(o.pack);
    o.to(at(10, 0));
    o.stand = {5.0f, -6.0f, -150.0f};
    end(o, Ending::Down);
    REQUIRE(o.raid.result().pack);
    return *o.raid.result().pack;
}

// A pack with room for so many things. The raid must take what it says it could not hold.
class SmallPack : public StandInPack {
public:
    int room = 0;
    Json add(const Json& things) override {
        std::vector<Item> items, left;
        if (!read(things, items)) return things;
        for (Item& i : items) {
            const int fits = std::min(i.count, room);
            room -= fits;
            Item rest = i;
            rest.count -= fits;
            i.count = fits;
            if (fits > 0) put(i);
            if (rest.count > 0) left.push_back(rest);
        }
        return write(left);
    }
};
} // namespace

TEST_CASE("raid lost pack: the sea leaves it on the wrack line, above where you fell") {
    const LostPack p = lostAtKeelyard();
    CHECK(p.at.x == doctest::Approx(5.0f));
    CHECK(p.at.y == doctest::Approx(RaidGround::height(p.at.z)));
    CHECK(p.at.z > 0.0f);   // up the shore from the Keelyard
    const Outing o;
    float highest = -100.0f;
    for (double t = 0.0; t <= at(25, 0); t += 5.0) highest = std::max(highest, o.tide.height(t));
    CHECK(p.at.y == doctest::Approx(highest).epsilon(0.02)); // the top of the tide
}

TEST_CASE("raid lost pack: pick it up in the next raid and carry it home") {
    const LostPack p = lostAtKeelyard();
    Outing o({.lost = p});
    REQUIRE(o.raid.lostPack());
    o.stand = p.at + vec3(o.raid.times().reach + 0.3f, 0, 0);
    o.press();
    CHECK(o.count(RaidFx::PackTaken) == 0);
    CHECK(o.raid.prompt(o.player()).empty());
    o.stand = p.at;
    CHECK(o.raid.prompt(o.player()) == "Take your lost pack");
    o.step();
    CHECK(o.raid.lostPack()); // it takes the key
    o.press();
    CHECK(o.count(RaidFx::PackTaken) == 1);
    CHECK(o.last(RaidFx::PackTaken).event.noise == 0.0f);
    CHECK_FALSE(o.raid.lostPack());
    CHECK(list(o.pack.save()) == Lines{"gun_coil 2", "halyard 1"});
    o.press();
    CHECK(o.count(RaidFx::PackTaken) == 1);
    CHECK(list(o.pack.save()) == Lines{"gun_coil 2", "halyard 1"}); // once
    end(o, Ending::Gate);
    CHECK(list(o.raid.result().home) == Lines{"gun_coil 2", "halyard 1"});
    CHECK_FALSE(o.raid.result().pack);
}

TEST_CASE("raid lost pack: leave it lying and it is gone") {
    for (const Ending how : {Ending::Gate, Ending::Down, Ending::Sea}) {
        Outing o({.lost = lostAtKeelyard()});
        o.pack.put({"medicine", 1, From::Found, false});
        end(o, how);
        const RaidResult& r = o.raid.result();
        CHECK(list(r.home) == (how == Ending::Gate ? Lines{"medicine 1"} : Lines{}));
        CHECK(r.pack.has_value() == (how != Ending::Gate));
        if (r.pack) CHECK(list(r.pack->things) == Lines{"medicine 1"}); // only what you lost this time
    }
}

TEST_CASE("raid lost pack: picked up and lost again, it lies there for one more raid") {
    Outing o({.lost = lostAtKeelyard()});
    o.stand = o.raid.lostPack()->at;
    o.press();
    o.stand = {-5.0f, 0.0f, -70.0f};
    end(o, Ending::Down);
    REQUIRE(o.raid.result().pack);
    CHECK(list(o.raid.result().pack->things) == Lines{"gun_coil 2", "halyard 1"});
    CHECK(o.raid.result().pack->at.x == doctest::Approx(-5.0f));
}

TEST_CASE("raid lost pack: what does not fit stays there") {
    SmallPack pack;
    const LostPack p = lostAtKeelyard(); // three things
    Outing o({.lost = p, .carried = &pack});
    o.stand = p.at;
    o.press(); // no room at all
    REQUIRE(o.raid.lostPack());
    CHECK(list(o.raid.lostPack()->things) == Lines{"gun_coil 2", "halyard 1"});
    CHECK(pack.items().empty());

    pack.room = 2;
    o.press();
    REQUIRE(o.raid.lostPack());
    CHECK(o.raid.lostPack()->at == p.at);
    StandInPack lying;
    REQUIRE(lying.load(o.raid.lostPack()->things));
    for (const auto& [id, all] : {std::pair{"gun_coil", 2}, std::pair{"halyard", 1}}) CHECK(pack.count(id) + lying.count(id) == all); // nothing lost, nothing twice
    CHECK(pack.count("gun_coil") + pack.count("halyard") == 2);
    const std::string part = o.last(RaidFx::PackTaken).event.text;

    SUBCASE("until there is room") {
        pack.room = 5;
        o.press();
        CHECK_FALSE(o.raid.lostPack());
        CHECK(o.last(RaidFx::PackTaken).event.text != part);
        end(o, Ending::Gate);
        CHECK(list(o.raid.result().home) == Lines{"gun_coil 2", "halyard 1"});
    }
    SUBCASE("and is gone after this raid") {
        end(o, Ending::Gate);
        CHECK(list(o.raid.result().home) == Lines{"gun_coil 1", "halyard 1"});
        CHECK_FALSE(o.raid.result().pack);
    }
}

TEST_CASE("raid lost pack: one that does not fit is not in the way of an exit") {
    RaidMap map;
    const vec3 here{0.0f, 7.0f, 0.0f};
    map.exits = {{ExitKind::Hatch, "Hatch", here, here, {}}};
    SmallPack pack;
    pack.put({kHatchKey, 1, From::Own, false});
    Outing o({.lost = LostPack{here, StandInPack::write({{"halyard", 1, From::Own, false}}), 6}, .carried = &pack, .map = map});
    o.stand = here;
    for (int i = 0; i < 5; ++i) o.press();
    CHECK(o.raid.ended());
}

TEST_CASE("raid skips: a pylon that has been used says so") {
    Outing o;
    const size_t skip = o.first(ExitKind::Skip);
    o.to(at(5, 0));
    o.goTo(skip);
    o.press();
    REQUIRE(o.raid.exit(skip).state == Raid::ExitState::Coming);
    o.to(at(7, 0)); // called at 5:00, gone at 6:00
    REQUIRE(o.raid.exit(skip).state == Raid::ExitState::Used);
    CHECK(o.raid.prompt(o.player()) == o.map.exits[skip].name + ": Used");
    o.press();
    CHECK(o.raid.exit(skip).state == Raid::ExitState::Used);
    CHECK_FALSE(o.raid.ended());
}
