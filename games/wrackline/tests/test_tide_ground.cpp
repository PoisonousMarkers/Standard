// The tide on the real test ground: terrain, navmesh and stand-in machines, without a screen.
#include "TideWay.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <doctest/doctest.h>
#include <map>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {

int mmss(int minutes, int seconds) { return minutes * 60 + seconds; }
std::string stamp(double seconds) {
    char b[16];
    const int s = static_cast<int>(std::lround(seconds));
    std::snprintf(b, sizeof(b), "%d:%02d", s / 60, s % 60);
    return b;
}

struct Ground {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning;
    TideDrill drill;

    Ground(const Creeks& creeks, float early) {
        TideDrill::Options o;
        o.retreat.early = early;
        o.creeks = creeks;
        REQUIRE(drill.build(world, physics, nav, art, tuning.robots, o));
    }
    void step(float dt) {
        drill.step(dt);
        nav.step(dt); // the Application does this
    }
    void run(double until, float dt = 1.0f / 30.0f) {
        while (drill.clock().time() < until) step(dt);
    }
    float water() const { return drill.clock().water(); }
};

// Building it takes seconds, so the cases of one run share it. Each starts with set().
Ground& ground(const Creeks& creeks = kCreeksToday, float early = 0.0f) {
    static std::map<std::pair<bool, float>, std::unique_ptr<Ground>> all;
    auto& g = all[{creeks == kCreeksFirst, early}];
    if (!g) g = std::make_unique<Ground>(creeks, early);
    return *g;
}

float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

} // namespace

TEST_CASE("tide ground: the seven sites stand at the design's heights") {
    for (const Creeks& creeks : {kCreeksToday, kCreeksFirst}) {
        const TideGround& g = ground(creeks).drill.ground();
        for (size_t i = 0; i < kTideSites.size(); ++i) {
            CAPTURE(std::string(kTideSites[i].name));
            const vec3 post = TideGround::post(i);
            CHECK(post.y == kTideSites[i].ground);
            for (const vec3 d : {vec3(0, 0, 0), vec3(20, 0, 0), vec3(-20, 0, 0), vec3(0, 0, 20), vec3(0, 0, -20)})
                CHECK(g.ground(post.x + d.x, post.z + d.z) == doctest::Approx(post.y).epsilon(0.001));
        }
        // Nothing to walk on goes under the lowest water, and home stays dry.
        float lowest = 100.0f, steepest = 0.0f;
        for (float x = -448.0f; x < 448.0f; x += 3.0f)
            for (float z = -440.0f; z < 448.0f; z += 3.0f) {
                const float h = g.ground(x, z);
                lowest = std::min(lowest, h);
                steepest = std::max({steepest, std::abs(g.ground(x + 2.0f, z) - h) / 2.0f, std::abs(g.ground(x, z + 2.0f) - h) / 2.0f});
            }
        CHECK(lowest >= TideChart::kLow - 0.01f);
        CHECK(math::degrees(std::atan(steepest)) < 30.0f); // the machines' limit
        CHECK(TideGround::home().y > TideChart::kHigh);
    }
}

TEST_CASE("tide ground: each site dries and floods on the built ground when the design says") {
    const int from[] = {0, 0, mmss(1, 5), mmss(1, 38), mmss(2, 7), mmss(2, 38), mmss(3, 15)};
    const int to[] = {mmss(22, 21), mmss(21, 5), mmss(19, 30), mmss(18, 30), mmss(17, 28), mmss(16, 19), mmss(14, 50)};
    Ground& g = ground();
    for (size_t i = 0; i < kTideSites.size(); ++i) {
        CAPTURE(std::string(kTideSites[i].name));
        const vec3 post = TideGround::post(i);
        const float y = g.drill.ground().ground(post.x + 5.0f, post.z);
        const auto wet = [&](double t) { return TideChart().height(t) > y; };
        if (from[i] > 0) CHECK((wet(from[i] - 2) && !wet(from[i] + 2)));
        CHECK((!wet(to[i] - 2) && wet(to[i] + 2)));
    }
}

TEST_CASE("tide ground: ways to a site go as the water rises and come back as it falls") {
    Ground& g = ground();
    g.drill.set(mmss(8, 0));
    const size_t dryPolygons = g.nav.floodedPolygonCount();
    CHECK(dryPolygons == 0);
    const TideChart chart;
    for (size_t i = 1; i < kTideSites.size(); ++i) {
        CAPTURE(std::string(kTideSites[i].name));
        const vec3 post = TideGround::post(i), from = post + vec3(8, 0, 0), to = post + vec3(-8, 0, 4);
        g.nav.setFloodLevel(TideChart::kLow);
        const auto before = g.nav.findPath(from, to);
        REQUIRE(before.size() >= 2);
        // Its band closes when all of it is under: a metre over the site's own height.
        g.nav.setFloodLevel(post.y + 0.99f);
        CHECK(g.nav.findPath(from, to).size() == before.size());
        g.nav.setFloodLevel(post.y + 1.01f);
        CHECK(g.nav.findPath(from, to).empty());
        CHECK_FALSE(g.nav.nearestPoint(from, vec3(1.0f, 0.5f, 1.0f)));
        g.nav.setFloodLevel(post.y - 0.5f);
        CHECK(g.nav.findPath(from, to) == before);
    }
    // The drill leaves the ground open until the highest hull there has gone under too.
    const vec3 halls = TideGround::post(4);
    const double closes = chart.dry(halls.y + 1.0f + kBulwarkHull)->to;
    g.drill.set(closes - 2.0);
    CHECK(g.nav.isReachable(halls + vec3(8, 0, 0), halls + vec3(-8, 0, 4)));
    g.drill.set(closes + 2.0);
    CHECK_FALSE(g.nav.isReachable(halls + vec3(8, 0, 0), halls + vec3(-8, 0, 4)));
}

// A whole raid each. By the design's rule two Bulwarks are caught out: Marigold stands on a rise
// with 100 m of level ground behind it, and the water crosses that faster than 3 m/s takes them.
// Leaving a minute before it touches the hull gets every machine out. With the creeks that fill
// first it is four, who have to go round.
TEST_CASE("tide ground: machines leave as water reaches their hull and wait where it stays dry") {
    struct Raid { Creeks creeks; float early; int caught; };
    for (const Raid raid : {Raid{kCreeksToday, 0.0f, 2}, Raid{kCreeksFirst, 0.0f, 4}, Raid{kCreeksToday, 60.0f, 0}}) {
        Ground& g = ground(raid.creeks, raid.early);
        CAPTURE(raid.creeks.depth);
        CAPTURE(raid.early);
        g.drill.set(0.0);
        const TideChart& chart = g.drill.clock().chart();
        const auto& machines = g.drill.machines();
        REQUIRE(machines.size() == 3 * kTideSites.size());
        struct Seen {
            TideRetreat::State state;
            int left = 0;
            double since = 0.0;
            bool stranded = false;
        };
        std::vector<Seen> seen;
        for (const StandIn& m : machines) {
            seen.push_back({m.rule().state()});
            CHECK(g.water() - m.position(g.world).y < m.kind().hull); // the raid starts with most sites under water
        }
        float wettest = -100.0f, slowest = 0.0f;
        bool allBack = false;
        while (!g.drill.clock().over()) {
            g.step(1.0f / 30.0f);
            const double t = g.drill.clock().time();
            for (size_t i = 0; i < machines.size(); ++i) {
                const StandIn& m = machines[i];
                const auto state = m.rule().state();
                const float feet = m.position(g.world).y, hull = m.kind().hull, over = g.water() - feet - hull;
                if (state != seen[i].state) {
                    CAPTURE(std::string(m.kind().name));
                    CAPTURE(std::string(kTideSites[m.site()].name));
                    CAPTURE(stamp(t));
                    if (state == TideRetreat::State::Leaving && !seen[i].stranded) {
                        ++seen[i].left;
                        seen[i].since = t;
                        const float then = chart.height(t + static_cast<double>(raid.early)) - feet - hull;
                        CHECK(then >= -0.02f);
                        CHECK(then < 0.1f);
                        CHECK(chart.height(t + 240.0) - m.rule().goal().y < hull); // dry there for as long as the rule asks
                    }
                    if (state == TideRetreat::State::Waiting) slowest = std::max(slowest, static_cast<float>(t - seen[i].since));
                    if (state == TideRetreat::State::Stranded) seen[i].stranded = true;
                    seen[i].state = state;
                }
                // On the way out the water may gain a little; nobody stands and waits in it.
                if (!seen[i].stranded) wettest = std::max(wettest, over);
                if (state == TideRetreat::State::Waiting && over > 0.02f) FAIL_CHECK("a machine waits in the water: ", kTideSites[m.site()].name, " ", m.kind().name, " at ", stamp(t));
            }
            if (std::abs(t - mmss(12, 30)) < 0.02) {
                allBack = true;
                for (const StandIn& m : machines) allBack = allBack && m.rule().state() == TideRetreat::State::Working && flat(m.position(g.world), TideGround::post(m.site())) < 25.0f;
            }
        }
        CHECK(allBack); // from high ground to their sites again on the ebb
        float nearest = 1.0e9f;
        int moves = 0, stranded = 0;
        std::string caught;
        for (size_t i = 0; i < machines.size(); ++i) {
            CHECK(seen[i].left >= 1);
            moves += seen[i].left;
            stranded += seen[i].stranded;
            if (seen[i].stranded) caught += std::string(caught.empty() ? " (" : ", ") + machines[i].kind().name + " of " + kTideSites[machines[i].site()].name;
            if (seen[i].stranded) CHECK(std::string(machines[i].kind().name) == "Bulwark");
            else CHECK(seen[i].state == TideRetreat::State::Waiting);
            for (size_t k = 0; k < i; ++k) nearest = std::min(nearest, flat(machines[i].position(g.world), machines[k].position(g.world)));
        }
        CHECK(stranded <= raid.caught);
        CHECK(wettest < 1.5f);
        CHECK(nearest > 1.9f); // 4 m between their places, less what they stop short
        std::printf("tide ground, creeks %.1f m, leaving %.0f s early: %d of %zu machines caught by the water%s, %.1f moves each, longest way out %.0f s, water over a hull on the way at most %.2f m, nearest two at the end %.1f m\n",
                    static_cast<double>(raid.creeks.depth), static_cast<double>(raid.early), stranded, machines.size(), (caught.empty() ? caught : caught + ")").c_str(), static_cast<double>(moves) / static_cast<double>(machines.size()), static_cast<double>(slowest),
                    static_cast<double>(std::max(wettest, 0.0f)), static_cast<double>(nearest));
    }
}

TEST_CASE("tide ground: the shorter and the longer raid: nobody waits in the water, and the machines caught are Bulwarks") {
    Ground& g = ground();
    for (const RaidLength length : {RaidLength::SpringTide, RaidLength::CalmWater}) {
        g.drill.setRaid(length);
        const double end = g.drill.clock().chart().length();
        CAPTURE(end);
        g.drill.set(end * 0.5); // low water, everyone at their posts
        std::vector<bool> stranded(g.drill.machines().size());
        while (!g.drill.clock().over()) {
            g.step(1.0f / 30.0f);
            for (size_t i = 0; i < stranded.size(); ++i) {
                const StandIn& m = g.drill.machines()[i];
                if (m.rule().state() == TideRetreat::State::Stranded) stranded[i] = true;
                if (m.rule().state() == TideRetreat::State::Waiting && g.water() - m.position(g.world).y > m.kind().hull + 0.02f) FAIL_CHECK("a machine waits in the water: ", kTideSites[m.site()].name, " ", m.kind().name);
            }
        }
        int caught = 0;
        for (size_t i = 0; i < stranded.size(); ++i) {
            const StandIn& m = g.drill.machines()[i];
            caught += stranded[i];
            CAPTURE(std::string(kTideSites[m.site()].name));
            if (stranded[i]) CHECK(std::string(m.kind().name) == "Bulwark");
            else CHECK(m.rule().state() == TideRetreat::State::Waiting);
        }
        std::printf("tide ground, a raid of %.0f minutes: %d of %zu machines caught by the water\n", end / 60.0, caught, stranded.size());
    }
    g.drill.setRaid(RaidLength::FairTide);
}

TEST_CASE("tide ground: a machine with no higher ground to go to is stranded, and works again when the water has gone") {
    Ground& g = ground();
    g.drill.set(mmss(8, 0));
    // As if the whole flats but the Outfall were shut off: a rule that may not look any farther.
    RetreatNumbers near;
    near.reach = 5.0f;
    TideRetreat rule(near);
    const vec3 feet = TideGround::post(6) + vec3(10, 0, 0);
    TideClock clock;
    clock.set(mmss(14, 40));
    CHECK(rule.step(feet, clock, g.nav, {}, 0.1f) == TideRetreat::State::Working);
    clock.set(TideChart().dry(feet.y + near.hull)->to + 1.0);
    CHECK(rule.step(feet, clock, g.nav, {}, 0.1f) == TideRetreat::State::Stranded);
    clock.set(mmss(8, 0));
    CHECK(rule.step(feet, clock, g.nav, {}, 0.1f) == TideRetreat::State::Working);
}

TEST_CASE("tide ground: a raid saved in the middle goes on the same") {
    Ground& g = ground();
    g.drill.set(mmss(15, 30));
    g.run(mmss(17, 50)); // Cable Halls' machines are on their way
    const std::string saved = g.drill.save().dump();
    const auto look = [&] {
        std::vector<std::pair<std::string, vec3>> out;
        for (const StandIn& m : g.drill.machines()) out.emplace_back(retreatName(m.rule().state()), m.position(g.world));
        return out;
    };
    const auto then = look();
    CHECK(std::any_of(then.begin(), then.end(), [](const auto& m) { return m.first == "leaving"; }));
    const double at = g.drill.clock().time();
    const int steps = 180 * 30;
    for (int i = 0; i < steps; ++i) g.step(1.0f / 30.0f);
    const double end = g.drill.clock().time();
    const auto first = look();

    REQUIRE(g.drill.load(nlohmann::ordered_json::parse(saved)));
    CHECK(g.drill.clock().time() == at);
    const auto back = look();
    for (size_t i = 0; i < then.size(); ++i) {
        CHECK(back[i].first == then[i].first);
        CHECK(glm::length(back[i].second - then[i].second) < 0.001f);
    }
    for (int i = 0; i < steps; ++i) g.step(1.0f / 30.0f);
    CHECK(g.drill.clock().time() == end);
    const auto second = look();
    float apart = 0.0f;
    for (size_t i = 0; i < first.size(); ++i) {
        CAPTURE(i);
        CHECK(second[i].first == first[i].first);
        // Speeds are not saved, so patrols are a few steps out; those on high ground are where they were.
        if (first[i].first == "waiting") apart = std::max(apart, flat(first[i].second, second[i].second));
    }
    CHECK(apart < 2.0f);

    // Broken or another ground's: refused, and nothing changes.
    const std::string now = g.drill.save().dump();
    auto bad = nlohmann::ordered_json::parse(saved);
    bad["machines"][5]["rule"]["state"] = "asleep";
    CHECK_FALSE(g.drill.load(bad));
    bad = nlohmann::ordered_json::parse(saved);
    bad["creeks"] = {4.0f, true};
    CHECK_FALSE(g.drill.load(bad));
    CHECK_FALSE(g.drill.load(nlohmann::ordered_json::array()));
    CHECK(g.drill.save().dump() == now);
}

TEST_CASE("tide ground: creeks that fill first cut off the straight way home, today's don't") {
    const TideChart chart;
    const vec3 bed = mapPoint(408.0f, 520.0f), beside = mapPoint(380.0f, 540.0f);
    const auto floods = [&](const Creeks& creeks, const vec3& p) { return chart.dry(ground(creeks).drill.ground().ground(p.x, p.z))->to; };
    CHECK(floods(kCreeksFirst, beside) == doctest::Approx(floods(kCreeksToday, beside)).epsilon(0.01));
    CHECK(floods(kCreeksToday, bed) < floods(kCreeksToday, beside) - 30.0);
    CHECK(floods(kCreeksFirst, bed) < floods(kCreeksToday, bed) - 60.0);
    // Leaving Cable Halls as it floods.
    const double leave = chart.dry(-4.0f)->to;
    for (const Creeks& creeks : {kCreeksToday, kCreeksFirst}) {
        const TideWay way(creeks, ground().tuning.move);
        const WayHome dry = way.home(TideGround::post(4), mmss(8, 0), chart, false), wet = way.home(TideGround::post(4), leave, chart, false);
        REQUIRE(wet.arrives);
        const bool open = way.deepestOn(dry.path, leave, chart) <= 1.2f;
        CHECK(open == (creeks == kCreeksToday));
        if (open) CHECK(wet.seconds < dry.seconds + 5.0f);
        else CHECK(wet.seconds > dry.seconds + 10.0f);
    }
    // Both can be walked from end to end at low water, by you and by the machines.
    for (const Creeks& creeks : {kCreeksToday, kCreeksFirst}) {
        Ground& g = ground(creeks);
        g.drill.set(mmss(8, 0));
        CHECK(TideWay(creeks, g.tuning.move).home(TideGround::post(6), mmss(8, 0), chart, false).arrives);
        for (size_t i = 0; i < kTideSites.size(); ++i) CHECK(g.nav.isReachable(TideGround::post(i) + vec3(5, 0, 0), TideGround::home()));
    }
}

TEST_CASE("tide ground: what the navmesh costs") {
    Ground& g = ground();
    std::printf("tide ground: navmesh of 900 x 900 m built in %.0f ms, %zu tiles, %zu polygons\n", static_cast<double>(g.nav.lastBuildMs()), g.nav.tileCount(), g.nav.polygonCount());
    const auto time = [](const auto& work) {
        const auto from = std::chrono::steady_clock::now();
        work();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    };
    double worst = 0.0, all = 0.0;
    int changes = 0;
    for (float y = -9.0f; y <= 7.0f; y += 1.0f, ++changes) {
        const double ms = time([&] { g.nav.setFloodLevel(y); });
        worst = std::max(worst, ms);
        all += ms;
    }
    const double still = time([&] {
        for (int i = 0; i < 10000; ++i) g.nav.setFloodLevel(7.0f + 0.00005f * static_cast<float>(i));
    });
    std::printf("tide ground: a band closing takes %.3f ms (worst %.3f), a step without one %.5f ms\n", all / changes, worst, still / 10000.0);
#ifdef NDEBUG
    CHECK(worst < 50.0);
#else
    CHECK(worst < 500.0); // built without optimizing, often with other tests beside it
#endif
    g.drill.set(mmss(16, 0));
    const int steps = 60 * 60;
    double drill = 0.0, nav = 0.0, slow = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double a = time([&] { g.drill.step(1.0f / 60.0f); }), b = time([&] { g.nav.step(1.0f / 60.0f); });
        drill += a;
        nav += b;
        slow = std::max(slow, a + b);
    }
    std::printf("tide ground: a step with 21 machines takes %.3f ms for the tide and the rule and %.3f ms for walking, at worst %.2f ms\n", drill / steps, nav / steps, slow);
}

// The numbers for the creek question. Takes a while, so only when asked for:
//   wrackline_tests -ns -tc="tide ground: the way home*"     (WL_TIDE_CSV=file also writes every line)
TEST_CASE("tide ground: the way home by leaving time, for each kind of creek" * doctest::skip()) {
    const TideChart chart;
    const Tuning tuning;
    struct Kind { const char* name; Creeks creeks; };
    const Kind kinds[] = {{"today", kCreeksToday}, {"deeper", {kCreeksFirst.depth, false}}, {"first", kCreeksFirst}};
    std::vector<TideWay> ways;
    for (const Kind& k : kinds) ways.emplace_back(k.creeks, tuning.move);
    std::FILE* csv = std::getenv("WL_TIDE_CSV") ? std::fopen(std::getenv("WL_TIDE_CSV"), "w") : nullptr;
    if (csv) std::fprintf(csv, "site,creeks,leave,dry_way_s,dry_way_m,dry_way_deepest_m,dry_way_open_on_foot,on_foot_arrives,on_foot_s,on_foot_m,on_foot_longer_s,on_foot_deepest_m,swimming_arrives,swimming_s,swimming_deepest_m\n");
    // On foot: water up to 1.2 m, where you start to swim. The dry way is the quickest one at low water.
    std::printf("%-19s %-7s | %-7s %-11s | leaving as it floods: %-9s %-8s %-9s | last call: %-6s %s\n", "site", "creeks", "dry way", "it closes", "on foot", "longer", "swimming", "foot", "swimming");
    for (size_t i = kTideSites.size(); i-- > 0;)
        for (size_t k = 0; k < std::size(kinds); ++k) {
            const TideWay& way = ways[k];
            const vec3 post = TideGround::post(i);
            const double floods = chart.dry(post.y)->to, from = chart.at(13.0f);
            const WayHome dry = way.home(post, chart.at(5.0f), chart, false);
            REQUIRE(dry.arrives);
            WayHome foot, swim;
            for (double t = from; t < floods + 60.0; t += 60.0) {
                const double leave = std::min(t, floods);
                foot = way.home(post, leave, chart, false);
                swim = way.home(post, leave, chart, true);
                const float deepest = way.deepestOn(dry.path, leave, chart);
                const auto d = [](float v) { return static_cast<double>(v); };
                if (csv)
                    std::fprintf(csv, "%s,%s,%s,%.0f,%.0f,%.2f,%d,%d,%.0f,%.0f,%.0f,%.2f,%d,%.0f,%.2f\n", kTideSites[i].name, kinds[k].name, stamp(leave).c_str(), d(dry.seconds), d(dry.metres), d(deepest), deepest <= 1.2f, foot.arrives,
                                 d(foot.seconds), d(foot.metres), foot.arrives ? d(foot.seconds - dry.seconds) : 0.0, d(foot.deepest), swim.arrives, d(swim.seconds), d(swim.deepest));
            }
            // The first moment to leave at which the dry way is too deep to wade.
            double closes = from;
            while (closes < chart.length() && way.deepestOn(dry.path, closes, chart) <= 1.2f) closes += 5.0;
            const auto last = way.lastCall(post, from, chart, false), lastSwim = way.lastCall(post, from, chart, true);
            const auto seconds = [](const WayHome& w) { return w.arrives ? std::to_string(std::lround(w.seconds)) + " s" : std::string("cut off"); };
            std::printf("%-19s %-7s | %5.0f s %-11s | %5s %15s %8s %9s | %17s %s\n", kTideSites[i].name, kinds[k].name, static_cast<double>(dry.seconds), stamp(closes).c_str(), stamp(floods).c_str(), seconds(foot).c_str(),
                        foot.arrives ? ("+" + std::to_string(std::lround(foot.seconds - dry.seconds)) + " s").c_str() : "-", seconds(swim).c_str(), last ? stamp(*last).c_str() : "never", lastSwim ? stamp(*lastSwim).c_str() : "never");
        }
    if (csv) std::fclose(csv);
}
