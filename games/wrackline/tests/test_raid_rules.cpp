// The numbers of a raid, its clock and its tide, and what a difficulty does to the rest.
#include "Fight.h"
#include "RaidGround.h"
#include <fstream>
#include <sstream>

using namespace wl;

namespace {
constexpr std::array kAll{Difficulty::Calm, Difficulty::Fair, Difficulty::Spring};

constexpr double at(int minutes, int seconds) { return 60.0 * minutes + seconds; }

struct SiteTimes {
    const char* name;
    float height;
    double dry, floods; // 0: dry from the start
};
// Board 02 and board 04 of the design document.
constexpr SiteTimes kSites[] = {{"Causeway", 5, 0, at(22, 21)},
                                {"Marigold lightship", 3, 0, at(21, 5)},
                                {"Pumphouse Nine", 0, at(1, 5), at(19, 30)},
                                {"Settling Ponds", -2, at(1, 38), at(18, 30)},
                                {"Cable Halls", -4, at(2, 7), at(17, 28)},
                                {"Keelyard", -6, at(2, 38), at(16, 19)},
                                {"Outfall", -8, at(3, 15), at(14, 50)}};

// A raid with nothing in it but the clock and the sea.
struct Clock {
    RaidRules rules;
    StandInTide tide;
    RaidMap map;
    StandInPack pack;
    Raid raid;
    std::vector<std::pair<double, RaidEvent>> seen;
    explicit Clock(Difficulty d = Difficulty::Fair) : tide(rules.timesFor(d), rules.tide), raid(rules, d, tide, map, pack, 1) {}
    void to(double seconds) {
        while (!raid.ended() && raid.seconds() < seconds - 1.0e-6) {
            raid.step({}, static_cast<float>(std::min(0.25, seconds - raid.seconds())));
            for (RaidEvent& e : raid.events) seen.emplace_back(raid.seconds(), std::move(e));
            raid.events.clear();
        }
    }
};

std::string text(const RaidRules& r) { return writeRaidRules(r); }
bool isIn(const std::string& all, const char* what) { return all.find(what) != std::string::npos; }
} // namespace

// --- The file ---------------------------------------------------------------------------------

TEST_CASE("raid rules: the shipped file is the same as the defaults") {
    std::ifstream in(std::string(WL_DATA_DIR) + "/raid.json", std::ios::binary);
    REQUIRE(in.good());
    std::stringstream shipped;
    shipped << in.rdbuf();
    std::string lines = shipped.str();
    std::erase(lines, '\r'); // git may write Windows line ends
    CHECK(lines == text(RaidRules{}));
    RaidRules loaded;
    std::string error;
    CHECK_MESSAGE(parseRaidRules(loaded, shipped.str(), &error), error);
    CHECK(text(loaded) == text(RaidRules{}));
}

TEST_CASE("raid rules: three difficulties and a free kit, as designed") {
    const RaidRules r;
    struct Row {
        Difficulty d;
        const char* name;
        float minutes, damage, notice;
        WhenDown down;
    };
    for (const Row& row : {Row{Difficulty::Calm, "Calm Water", 32, 0.6f, 1.5f, WhenDown::KeepAllButLoot}, Row{Difficulty::Fair, "Fair Tide", 25, 1, 1, WhenDown::OneRaidToFetch},
                           Row{Difficulty::Spring, "Spring Tide", 20, 1.3f, 0.75f, WhenDown::LoseForGood}}) {
        CAPTURE(std::string(row.name));
        const DifficultyRules& d = r.rules(row.d);
        CHECK(d.name == row.name);
        CHECK(d.minutes == row.minutes);
        CHECK(d.damageTaken == doctest::Approx(row.damage));
        CHECK(d.noticeTime == doctest::Approx(row.notice));
        CHECK(d.whenDown == row.down);
    }
    std::map<std::string, int> kit;
    for (const KitItem& k : r.freeKit) kit[k.id] += k.count;
    CHECK(kit == std::map<std::string, int>{{"gaff", 1}, {"bodkin", 1}, {"halyard_round", 120}, {"bodkin_round", 60}, {"bandage", 2}, {"small_pack", 1}});
}

TEST_CASE("raid rules: changed numbers survive the file") {
    RaidRules r;
    r.times.skipWait = 31.5f;
    r.times.seaLeavesPack = false;
    r.tide.high = 6.3f;
    r.difficulties[2].whenDown = WhenDown::KeepAllButLoot;
    r.difficulties[0].name = "Pond";
    r.freeKit = {{"flare", 3}};
    RaidRules back;
    REQUIRE(parseRaidRules(back, text(r)));
    CHECK(back.times.skipWait == 31.5f);
    CHECK_FALSE(back.times.seaLeavesPack);
    CHECK(back.tide.high == 6.3f);
    CHECK(back.rules(Difficulty::Spring).whenDown == WhenDown::KeepAllButLoot);
    CHECK(back.rules(Difficulty::Calm).name == "Pond");
    REQUIRE(back.freeKit.size() == 1);
    CHECK(back.freeKit[0].id == "flare");
    CHECK(back.freeKit[0].count == 3);
}

TEST_CASE("raid rules: a file with a few keys changes only those") {
    RaidRules r, expected;
    expected.times.skipWait = 55.0f;
    expected.difficulties[2].damageTaken = 2.0f;
    CHECK(parseRaidRules(r, R"({
        // slower skips
        "Raid": {"Skip Wait": 55},
        "Difficulty": {"Spring": {"Damage Taken": 2}}
    })"));
    CHECK(text(r) == text(expected));
    CHECK(parseRaidRules(r, "{}"));
    CHECK(text(r) == text(expected));
}

TEST_CASE("raid rules: a broken file is refused and changes nothing") {
    RaidRules r;
    r.times.skipWait = 33.0f; // not the defaults: those must not come back either
    r.freeKit = {{"flare", 2}};
    const std::string before = text(r);
    for (const char* broken : {
             "", "{", "[]", "42", "null", "\"raid\"",                                                       // no object at all
             R"({"Raid": {"Skip Wait": 50, "Flood From": 200}})",                                           // the flood before slack water
             R"({"Raid": {"Skip Wait": 50, "Last Water From": 1500}})",                                     // last water at the very end
             R"({"Raid": {"Skip Wait": 50, "Length": 600}})",                                               // over before the flood
             R"({"Raid": {"Skip Wait": 50, "Boats To": 1600}})",                                            // a boat after the end
             R"({"Raid": {"Skip Wait": 50, "Skips To": 200}})",                                             // skips that end before they begin
             R"({"Raid": {"Skip Wait": 50}, "Free Kit": {"item": "bodkin"}})",                              // not a list
             R"({"Raid": {"Skip Wait": 50}, "Free Kit": ["bodkin"]})",                                      // no item in it
             R"({"Raid": {"Skip Wait": 50}, "Free Kit": [{"item": "bodkin"}, {"count": 2}]})",              // the second has no name
             R"({"Raid": {"Skip Wait": 50}, "Free Kit": [{"item": 7}]})",                                   // a number for a name
             R"({"Tide": {"High": 9}, "Free Kit": [{"item": "bodkin", "count": "two"}]})"}) {
        CAPTURE(std::string(broken));
        std::string error;
        CHECK_FALSE(parseRaidRules(r, broken, &error));
        CHECK(isIn(error, "raid.json"));
        CHECK(text(r) == before);
    }
    CHECK_FALSE(parseRaidRules(r, "{")); // nobody asks why
}

TEST_CASE("raid rules: odd values in a file can't break a raid") {
    RaidRules r;
    CHECK(parseRaidRules(r, R"({"Raid": {"Boat Stays": -4, "Skip Wait": "long", "Winch Heard Every": 0}, "Difficulty": {"Calm": {"Raid Minutes": 0}}, "Free Kit": []})"));
    CHECK(r.times.boatStays > 0.0f);
    CHECK(r.times.skipWait == 40.0f); // not a number: as it was
    CHECK(r.times.winchEvery > 0.0f); // 0 would never end
    CHECK(r.rules(Difficulty::Calm).minutes > 0.0f);
    CHECK(r.freeKit.empty());
}

TEST_CASE("raid rules: clock text") {
    CHECK(clockText(0) == "0:00");
    CHECK(clockText(-3) == "0:00");
    CHECK(clockText(59.9) == "0:59");
    CHECK(clockText(65) == "1:05");
    CHECK(clockText(at(22, 21) + 0.6) == "22:21");
    CHECK(clockText(59.9999999) == "1:00"); // a clock that is a hair short
    CHECK(clockText(1920) == "32:00");
}

// --- The clock --------------------------------------------------------------------------------

TEST_CASE("raid clock: four phases, and the horn at three of its times") {
    for (const Difficulty d : kAll) {
        Clock c(d);
        const double minutes = d == Difficulty::Calm ? 32 : d == Difficulty::Fair ? 25 : 20, k = minutes / 25.0;
        CAPTURE(minutes);
        CHECK(c.raid.phase() == Phase::Ebb);
        CHECK(c.raid.left() == doctest::Approx(minutes * 60.0));
        c.to(at(40, 0));
        CHECK(c.raid.ended());
        CHECK(c.raid.phase() == Phase::Over);
        CHECK(c.raid.seconds() == doctest::Approx(minutes * 60.0));
        CHECK(c.raid.left() == 0.0);

        std::vector<double> horns;
        std::vector<std::pair<double, std::string>> phases;
        for (const auto& [when, e] : c.seen) {
            if (e.type == RaidFx::Horn) horns.push_back(when);
            if (e.type == RaidFx::PhaseBegins) phases.emplace_back(when, e.text);
        }
        REQUIRE(horns.size() == 3);
        CHECK(std::abs(horns[0] - k * at(13, 0)) <= 0.25);
        CHECK(std::abs(horns[1] - k * at(20, 0)) <= 0.25);
        CHECK(std::abs(horns[2] - k * at(24, 0)) <= 0.25);
        REQUIRE(phases.size() == 3);
        CHECK(std::abs(phases[0].first - k * at(4, 0)) <= 0.25);
        CHECK(std::abs(phases[1].first - k * at(13, 0)) <= 0.25);
        CHECK(std::abs(phases[2].first - k * at(20, 0)) <= 0.25);
        CHECK(phases[0].second == phaseName(Phase::Slack));
        CHECK(phases[1].second == phaseName(Phase::Flood));
        CHECK(phases[2].second == phaseName(Phase::LastWater));
    }
}

TEST_CASE("raid clock: a phase begins on its second, not before") {
    const Clock c;
    CHECK(c.raid.phaseAt(0) == Phase::Ebb);
    CHECK(c.raid.phaseAt(at(4, 0) - 0.01) == Phase::Ebb);
    CHECK(c.raid.phaseAt(at(4, 0)) == Phase::Slack);
    CHECK(c.raid.phaseAt(at(13, 0) - 0.01) == Phase::Slack);
    CHECK(c.raid.phaseAt(at(13, 0)) == Phase::Flood);
    CHECK(c.raid.phaseAt(at(20, 0) - 0.01) == Phase::Flood);
    CHECK(c.raid.phaseAt(at(20, 0)) == Phase::LastWater);
    CHECK(c.raid.phaseAt(at(25, 0) - 0.01) == Phase::LastWater);
    CHECK(c.raid.phaseAt(at(25, 0)) == Phase::Over);
}

TEST_CASE("raid clock: waits and distances are the same on every setting") {
    const RaidRules r;
    for (const Difficulty d : kAll) {
        const RaidTimes t = r.timesFor(d);
        CHECK(t.skipWait == 40.0f);
        CHECK(t.boatWait == 45.0f);
        CHECK(t.skipNoise == 120.0f);
        CHECK(t.boatNoise == 200.0f);
        CHECK(t.boatDepth == 2.0f);
        CHECK(t.reach == r.times.reach);
    }
}

// --- The tide ---------------------------------------------------------------------------------

TEST_CASE("raid tide: every site dries and floods on time") {
    for (const Difficulty d : kAll) {
        const RaidRules rules;
        const StandInTide tide(rules.timesFor(d), rules.tide);
        const double k = static_cast<double>(rules.rules(d).minutes) / 25.0;
        for (const SiteTimes& s : kSites) {
            CAPTURE(rules.rules(d).name);
            CAPTURE(std::string(s.name));
            // Watched, not asked: when the water crosses the ground on its way down and up.
            double dry = 0.0, floods = kNever;
            const double low = k * at(8, 0);
            for (double t = 0.0; t < k * at(25, 0); t += 0.25) {
                const bool under = tide.height(t) > s.height;
                if (under && t < low) dry = t + 0.25;
                if (under && t > low) floods = std::min(floods, t);
            }
            CHECK(std::abs(dry - k * s.dry) <= 3.0 * k);
            CHECK(std::abs(floods - k * s.floods) <= 3.0 * k);
            CHECK(std::abs(tide.reaches(s.height, 0.0) - floods) <= 0.5);
        }
    }
}

TEST_CASE("raid tide: seconds until a place floods") {
    Clock c;
    CHECK(c.raid.untilFlooded(0.0f) == 0.0);  // Pumphouse Nine is still under water
    CHECK(std::abs(c.raid.untilFlooded(5.0f) - at(22, 21)) <= 3.0);
    CHECK(c.raid.untilFlooded(8.0f) >= kNever); // the bank stays dry
    c.to(at(10, 0));
    for (const SiteTimes& s : kSites) CHECK(std::abs(c.raid.untilFlooded(s.height) - (s.floods - at(10, 0))) <= 3.0);
    c.to(at(19, 0));
    CHECK(c.raid.untilFlooded(-2.0f) == 0.0);
    CHECK(std::abs(c.raid.untilFlooded(0.0f) - 30.0) <= 3.0);
}

TEST_CASE("raid tide: it falls on the ebb, waits, and never falls again") {
    const RaidRules rules;
    const StandInTide tide(rules.times, rules.tide);
    for (double t = 1.0; t <= at(25, 0); t += 1.0) {
        const float was = tide.height(t - 1.0), is = tide.height(t);
        if (t <= at(4, 0)) CHECK(is <= was);
        else if (t <= at(13, 0)) CHECK(is == was);
        else CHECK(is >= was);
        CHECK(std::abs(is - was) < 0.1f); // no jumps
    }
}

TEST_CASE("raid ground: the sites lie at the design's heights") {
    REQUIRE(RaidGround::sites().size() == std::size(kSites));
    for (size_t i = 0; i < std::size(kSites); ++i) {
        const RaidSite& s = RaidGround::sites()[i];
        CAPTURE(std::string(s.name));
        CHECK(std::string(s.name) == kSites[i].name);
        CHECK(s.height == kSites[i].height);
        for (const float z : {s.from, 0.5f * (s.from + s.to), s.to}) {
            CHECK(RaidGround::height(z) == doctest::Approx(kSites[i].height));
            CHECK(std::string(RaidGround::siteAt(z)) == s.name);
        }
    }
}

// --- What a difficulty does to the rest of the game -------------------------------------------

TEST_CASE("raid difficulty: it scales what hurts you and how soon you are noticed, nothing else") {
    const RaidRules rules;
    for (const Difficulty d : kAll) {
        const DifficultyRules& on = rules.rules(d);
        CAPTURE(on.name);
        Tuning before, after = tuningFor(before, on);
        const auto was = tuningSections(before), is = tuningSections(after);
        REQUIRE(was.size() == is.size());
        int hurts = 0, notices = 0;
        for (size_t s = 0; s < was.size(); ++s)
            for (const sd::Field& f : was[s].info->fields) {
                if (f.type != FieldType::Float) continue;
                // By name, so an attack that somebody adds and forgets here fails this test.
                const std::string of = was[s].name;
                const bool robot = of == "Robots" || of == "Locker" || of == "Gantry" || of == "Skua" || of == "Rookery" || of == "Lurcher" || of == "Mantlet" || of == "Bailiff" || of == "Heron" || of == "Gannet" || of == "Urchin" || of == "Conger";
                const bool hurt = (robot && isIn(f.name, "Damage")) || f.name == "Rolls Into You" || f.name == "Fall Damage";
                const bool notice = isIn(f.name, "Notice Time");
                hurts += hurt;
                notices += notice;
                const float share = hurt ? on.damageTaken : notice ? on.noticeTime : 1.0f;
                CAPTURE(f.name);
                CHECK(f.as<float>(is[s].data) == doctest::Approx(share * f.as<float>(was[s].data)));
            }
        CHECK(hurts == 26);
        CHECK(notices == 4);
        CHECK(writeTuning(before, "weapons") == writeTuning(after, "weapons"));
    }
    CHECK(tuningFor(Tuning{}, rules.rules(Difficulty::Calm)).robots.railDamage == doctest::Approx(42.0f));   // of 70
    CHECK(tuningFor(Tuning{}, rules.rules(Difficulty::Spring)).robots.railDamage == doctest::Approx(91.0f));
}

namespace {
// Seconds until a robot 5 m away that looks at you comes for you.
float noticed(RobotKind kind, Difficulty d) {
    Fight f;
    f.tuning = tuningFor(f.tuning, RaidRules{}.rules(d));
    const bool bulwark = kind == RobotKind::Bulwark;
    if (bulwark) f.widen();
    const vec3 at = bulwark ? vec3(-1, 0, -46) : vec3(-46, kind == RobotKind::Lark ? 7.5f : 0.0f, -37); // past the plate rack
    Robot& r = f.add(kind, at, kEast, bulwark ? Zone{{-4, -49}, {59, -42}} : kOpen);
    f.me.feet = {at.x + (bulwark ? 8.0f : 5.0f), 0, at.z};
    return f.until([&] { return r.mood() == Mood::Hostile; }, 15.0f);
}
void noticesByTheRules(RobotKind kind) {
    const float fair = noticed(kind, Difficulty::Fair);
    REQUIRE(fair > 0.2f);
    CHECK(std::abs(noticed(kind, Difficulty::Calm) / fair - 1.5f) < 0.1f);
    CHECK(std::abs(noticed(kind, Difficulty::Spring) / fair - 0.75f) < 0.1f);
}
} // namespace

TEST_CASE("raid difficulty: a Drover and a Bulwark notice you later on Calm Water, sooner on Spring Tide") {
    SUBCASE("Drover") { noticesByTheRules(RobotKind::Drover); }
    SUBCASE("Bulwark") { noticesByTheRules(RobotKind::Bulwark); }
}

TEST_CASE("raid difficulty: a Lark and a Picker notice you later on Calm Water, sooner on Spring Tide") {
    SUBCASE("Lark") { noticesByTheRules(RobotKind::Lark); }
    SUBCASE("Picker") { noticesByTheRules(RobotKind::Picker); }
}

// --- The stand-in pack ------------------------------------------------------------------------

TEST_CASE("raid pack: things join, are used up one at a time, and can be read back") {
    using From = StandInPack::From;
    StandInPack p;
    p.put({"bandage", 1, From::Own, false});
    p.put({"bandage", 2, From::Own, false});
    p.put({"bandage", 1, From::Found, false}); // not the same: one is yours to keep on Calm Water
    CHECK(p.items().size() == 2);
    CHECK(p.count("bandage") == 4);
    for (int left = 3; left >= 0; --left) {
        CHECK(p.useUp("bandage"));
        CHECK(p.count("bandage") == left);
    }
    CHECK_FALSE(p.useUp("bandage"));
    CHECK(p.items().empty());

    p.put({"bodkin", 1, From::Free, false});
    CHECK(p.rest().empty()); // the free kit is never lost
    CHECK(p.items().empty());

    p.put({"power_cell", 2, From::Found, true});
    const Json saved = p.save();
    CHECK(p.describe(saved) == std::vector<std::string>{"Power cell x 2"});
    StandInPack q;
    CHECK(q.load(saved));
    CHECK(q.items() == p.items());
    for (const char* broken : {"{}", "null", "[1]", R"([{"id": "x"}])", R"([{"id": "x", "count": 0, "from": "own", "pouch": false}])",
                               R"([{"id": "x", "count": 1, "from": "stolen", "pouch": false}])"}) {
        CAPTURE(std::string(broken));
        CHECK_FALSE(q.load(Json::parse(broken)));
        CHECK(q.items() == p.items());
    }
}
