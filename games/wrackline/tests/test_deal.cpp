// What is different from raid to raid (RaidDeal.h, Happenings.h): the same seed gives the same raid, every raid is fair,
// two in a row are not alike, and whatever happens in one survives a quit in the middle of it.
#include "FlatsLand.h"
#include "HappeningView.h"
#include "LootFiles.h"
#include "RaidDeal.h"
#include "RaidGame.h"
#include "assets/Assets.h"
#include "Machine.h"
#include <map>
#include <set>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

std::shared_ptr<const FlatsLand> flats() {
    static const auto land = [] {
        assets::setRoot(std::string(WL_DATA_DIR) + "/../");
        return FlatsLand::load();
    }();
    return land;
}
const DealPool& pool() {
    static const DealPool p = [] {
        std::string error;
        const auto read = DealPool::load(*flats(), &error);
        REQUIRE_MESSAGE(read, error);
        return *read;
    }();
    return p;
}
RaidDeal deal(int number, u32 game = 11) { return dealRaid(*flats(), pool(), {.seed = static_cast<u32>(Dice(game, "raid " + std::to_string(number)).next()), .game = game, .number = number}); }

constexpr double kLow = 300.0; // the sea has gone out
// A deal in which only this happens, ten seconds after that.
RaidDeal only(HapKind kind, int number = 2, const std::string& from = {}, const std::string& to = {}) {
    for (;; ++number) {
        RaidDeal d = deal(number);
        std::erase_if(d.happenings, [&](const Happening& h) { return h.kind != kind; });
        if (d.happenings.empty()) continue;
        Happening& h = d.happenings.front();
        if (!from.empty() && (h.site != from || h.goal != to)) continue;
        const double lasts = h.to - h.from;
        h.told = kLow + 5.0, h.from = kLow + 10.0, h.to = h.from + lasts;
        return d;
    }
}

struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    RaidRules rules;
    LootData data = shippedLoot();
    RaidGame game;
    RaidProfile profile;
    std::vector<RaidEvent> seen;
    Play() : tuning(blinded()), game(world, physics, nav, tuning, rules, data, art, flats()) {}
    static Tuning blinded() {
        Tuning t;
        RobotTuning& r = t.robots;
        r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
        return t;
    }
    void begin(const RaidDeal* d, u32 seed = 5) { game.begin(profile, RaidGame::Kit::Free, seed, d); }
    void out(const RaidDeal& d) { // at low water
        begin(&d);
        game.skipAhead(static_cast<float>(kLow));
    }
    void step(float dt = kDt) {
        game.step({}, {}, dt);
        physics.step(dt);
        for (RaidEvent& e : game.events) seen.push_back(std::move(e));
        game.events.clear();
        game.sim().fx.clear();
        game.sim().marks.clear();
        game.loot().events.clear();
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt && game.running(); t += kDt) step();
    }
    bool said(const std::string& part) const {
        return std::any_of(seen.begin(), seen.end(), [&](const RaidEvent& e) { return e.text.find(part) != std::string::npos; });
    }
    size_t loads() const {
        const auto& all = game.loot().cases();
        return static_cast<size_t>(std::count_if(all.begin(), all.end(), [](const Loot::Case& c) { return c.site == Happenings::kLoadSite; }));
    }
};
} // namespace

TEST_CASE("deal: the same seed gives the same raid, and it is the same after a save") {
    for (int n = 1; n <= 40; ++n) {
        const RaidDeal a = deal(n);
        CHECK(a.save() == deal(n).save());
        RaidDeal b;
        REQUIRE(RaidDeal::load(Json::parse(a.save().dump()), b));
        CHECK(b.save() == a.save());
    }
    CHECK(deal(4).save() != deal(5).save());
    CHECK(deal(4, 1).save() != deal(4, 2).save());
}

TEST_CASE("deal: a damaged one is refused") {
    const Json good = deal(3).save();
    RaidDeal d;
    for (const char* key : {"seed", "ground", "crowds", "posts", "exits", "things", "happenings", "word"}) {
        Json j = good;
        j.erase(key);
        CHECK_FALSE(RaidDeal::load(j, d));
        j[key] = "x";
        if (std::string(key) != "ground") CHECK_FALSE(RaidDeal::load(j, d));
    }
    Json j = good;
    j["posts"][0]["kind"] = 99;
    CHECK_FALSE(RaidDeal::load(j, d));
    CHECK_FALSE(RaidDeal::load(Json(), d));
    CHECK(d.posts.empty());
}

TEST_CASE("deal: every raid is fair, and says what is different") {
    const auto land = flats();
    const float usual = pool().weight(land->field().posts);
    const vec3 start = land->start().position;
    const size_t things = land->things().size();
    for (int n = 1; n <= 400; ++n) {
        CAPTURE(n);
        const RaidDeal d = deal(n);
        CHECK(pool().weight(d.posts) == doctest::Approx(usual).epsilon(0.1));
        std::set<std::string> ids;
        int gantries = 0;
        for (const Post& p : d.posts) {
            CHECK(ids.insert(p.id).second);
            gantries += p.kind == RobotKind::Gantry;
            if (p.kind != RobotKind::Lark) CHECK(flat(p.at.position, start) > (Automaton::is(p.kind) ? 75.0f : 36.0f));
            for (const vec3& q : p.route) CHECK(p.home.contains(q));
        }
        CHECK(gantries == 1);

        // Ways out: the gate, three skips of which at most one is out of order, a buoy at each side and two hatches.
        std::map<ExitKind, int> ways;
        int shut = 0;
        for (const ExitPlace& e : d.exits) ++ways[e.kind], shut += e.shut;
        CHECK(ways[ExitKind::Gate] == 1);
        CHECK(ways[ExitKind::Skip] == 3);
        CHECK(ways[ExitKind::Boat] == 3);
        CHECK(ways[ExitKind::Hatch] == 2);
        CHECK(shut <= 1);
        const auto word = [&](const std::string& part) { return std::any_of(d.word.begin(), d.word.end(), [&](const std::string& w) { return w.find(part) != std::string::npos; }); };
        for (const ExitPlace& e : d.exits) {
            if (e.shut) CHECK(word(e.name));
            if (e.kind == ExitKind::Hatch) CHECK(word(e.name));
        }
        // Each hatch has its key at its own site.
        std::multiset<std::string> doors, keys;
        for (const ExitPlace& e : d.exits)
            if (e.kind == ExitKind::Hatch) doors.insert(land->siteAt(e.at));
        for (const RaidThing& t : d.things)
            if (t.item == kHatchKey) keys.insert(land->siteAt(t.at));
        CHECK(doors == keys);
        CHECK(d.things.size() == things); // the ground has two keys as well

        int busy = 0, quiet = 0;
        for (const auto& [site, c] : d.crowds) {
            busy += c == Crowd::Busy, quiet += c == Crowd::Quiet;
            if (c != Crowd::Usual) CHECK(word(site));
        }
        CHECK(busy == (n == 1 ? 0 : 1));
        CHECK(quiet == (n == 1 ? 0 : 2));
        CHECK(d.crowdAt("Causeway") != Crowd::Busy);

        CHECK(d.happenings.size() >= 1);
        CHECK(d.happenings.size() <= 3);
        for (size_t i = 0; i < d.happenings.size(); ++i) {
            const Happening& h = d.happenings[i];
            CHECK(h.told >= 100.0);
            CHECK(h.from - h.told >= 45.0);
            CHECK(h.from <= 1260.0);
            if (i > 0) CHECK(h.from - d.happenings[i - 1].from >= 149.0);
            if (h.kind == HapKind::TestCar)
                for (const ExitPlace& e : d.exits)
                    if (e.name == h.site) CHECK_FALSE(e.shut);
        }
    }
}

TEST_CASE("deal: machines of the second set come out from the second raid on, all nine by the ninth") {
    REQUIRE(pool().visitors.size() == 3);
    for (u32 game = 1; game <= 20; ++game) {
        std::set<RobotKind> met;
        for (int n = 1; n <= 9; ++n) {
            CAPTURE(game);
            CAPTURE(n);
            const RaidDeal d = deal(n, game);
            std::vector<RobotKind> here;
            for (const Post& p : d.posts)
                if (Automaton::is(p.kind)) here.push_back(p.kind);
            CHECK(here.size() <= (n == 1 ? 0u : 3u));
            if (n > 1) CHECK(here.size() >= 2u); // some raids have no post for a heavy one
            for (const RobotKind k : here) {
                met.insert(k);
                CHECK(std::any_of(d.word.begin(), d.word.end(), [&](const std::string& w) { return w.find(robotName(k)) != std::string::npos; }));
            }
        }
        CHECK(met.size() == 9);
    }
    DealPool none = pool(); // it is easy to do without them
    none.visitors.clear();
    for (const Post& p : dealRaid(*flats(), none, {.seed = 7, .game = 1, .number = 7}).posts) CHECK_FALSE(Automaton::is(p.kind));
}

TEST_CASE("deal: two raids in a row are not alike") {
    for (u32 game = 1; game <= 20; ++game)
        for (int n = 2; n <= 30; ++n) {
            const RaidDeal a = deal(n, game), b = deal(n + 1, game);
            const auto busy = [](const RaidDeal& d) {
                for (const auto& [site, c] : d.crowds)
                    if (c == Crowd::Busy) return site;
                return std::string();
            };
            CHECK(busy(a) != busy(b));
            std::set<std::string> before;
            for (const Post& p : a.posts) before.insert(p.id);
            const auto same = std::count_if(b.posts.begin(), b.posts.end(), [&](const Post& p) { return before.count(p.id) > 0; });
            CHECK(static_cast<float>(same) < 0.8f * static_cast<float>(b.posts.size()));
        }
}

TEST_CASE("deal: a wrong file is refused with a reason") {
    const std::string good = dataText("deal_flats.json");
    std::string error;
    REQUIRE(DealPool::read(*flats(), good, &error));
    const auto without = [&](const std::string& what, const std::string& with) {
        std::string s = good;
        const size_t at = s.find(what);
        REQUIRE(at != std::string::npos);
        s.replace(at, what.size(), with);
        error.clear();
        CHECK_FALSE(DealPool::read(*flats(), s, &error));
        CHECK_FALSE(error.empty());
    };
    without("\"kind\": \"Picker\"", "\"kind\": \"Pickle\"");
    without("causeway picker 3", "causeway picker 2");
    without("[\"Bell buoy C\"", "[\"Bell buoy X\"");
    without("\"to\": \"keelyard\"", "\"to\": \"nowhere\"");
    without("\"danger\"", "\"dangers\"");
}

TEST_CASE("deal: the raid is what was dealt, and the next one without a deal is as the ground is written down") {
    Play p;
    const RaidDeal d = deal(7);
    p.begin(&d);
    REQUIRE(p.game.running());
    REQUIRE(p.game.sim().robots().size() == d.posts.size());
    for (size_t i = 0; i < d.posts.size(); ++i) CHECK(p.game.sim().robots()[i]->kind() == d.posts[i].kind);
    REQUIRE(p.game.raid()->exits() == d.exits.size());
    for (size_t i = 0; i < d.exits.size(); ++i) {
        CHECK(p.game.raid()->place(i).name == d.exits[i].name);
        if (d.exits[i].shut) {
            CHECK_FALSE(p.game.raid()->open(i));
            CHECK(p.game.raid()->status(i) == "Out of order");
        }
    }
    p.run(1.0f);
    p.profile.callOff();
    p.begin(nullptr);
    CHECK(p.game.deal() == nullptr);
    CHECK(p.game.sim().robots().size() == flats()->field().posts.size());
    CHECK(p.game.raid()->exits() == flats()->map().exits.size());
    CHECK(p.game.happenings().all().empty());
}

TEST_CASE("deal: the busy site has more cases and the quiet ones fewer") {
    // Over many raids, because each has some luck of its own.
    World world;
    PhysicsWorld physics{world};
    Art art;
    const LootData data = shippedLoot();
    Loot loot(world, physics, art, data, nullptr);
    std::map<Crowd, std::pair<int, int>> all;
    for (int n = 2; n <= 40; ++n) {
        const RaidDeal d = deal(n);
        const LandRef land = dealtLand(flats(), d);
        loot.start(static_cast<u64>(n), land->lootSites());
        std::map<std::string, int> cases;
        for (const Loot::Case& c : loot.cases()) ++cases[land->siteAt(c.spot.position)];
        for (const auto& [site, crowd] : d.crowds) all[crowd].first += cases[site], ++all[crowd].second;
    }
    const auto mean = [&](Crowd c) { return static_cast<double>(all[c].first) / all[c].second; };
    std::printf("deal: cases at a busy site %.1f, a usual one %.1f, a quiet one %.1f\n", mean(Crowd::Busy), mean(Crowd::Usual), mean(Crowd::Quiet));
    CHECK(mean(Crowd::Busy) > mean(Crowd::Usual) + 1.0);
    CHECK(mean(Crowd::Quiet) < mean(Crowd::Usual) - 0.5);
}

namespace {
void convoy(const std::string& from, const std::string& to) {
    Play p;
    const RaidDeal d = only(HapKind::Convoy, 2, from, to);
    const Happening& h = d.happenings.front();
    CAPTURE(h.site);
    CAPTURE(h.goal);
    p.out(d);
    const size_t before = p.game.sim().robots().size();
    p.run(6.0f);
    CHECK(p.said("Convoy with cargo"));
    CHECK(p.game.sim().robots().size() == before);
    p.run(5.0f);
    REQUIRE(p.game.sim().robots().size() == before + h.file.size());
    CHECK(p.game.happenings().hauler() == static_cast<int>(before) + 2);
    const auto at = [&](size_t i) { return p.game.sim().robots()[before + i]->position(); };
    float closest = 1.0e9f;
    float spent = 0.0f;
    while (p.game.happenings().stage(0) == Happenings::Stage::On && spent < 400.0f) {
        p.run(1.0f);
        spent += 1.0f;
        for (size_t i = 1; i < h.file.size(); ++i) closest = std::min(closest, flat(at(i - 1), at(i)));
        const auto sled = p.game.happenings().sled(); // right behind him
        REQUIRE(sled);
        CHECK(flat(sled->at, sled->hitch) == doctest::Approx(2.9f));
        CHECK(flat(sled->hitch, at(1)) < 2.5f);
    }
    std::printf("happenings: %s to %s in %.0f s (%.0f told), never closer than %.1f m to each other\n", h.site.c_str(), h.goal.c_str(), static_cast<double>(spent), h.to - h.from, static_cast<double>(closest));
    CHECK(p.said("The convoy has reached"));
    CHECK(flat(at(0), h.way.back()) < 12.0f);
    CHECK(closest > 4.0f);
    CHECK(static_cast<double>(spent) < (h.to - h.from) + 40.0);
    p.run(10.0f);
    CHECK(flat(at(0), h.way.back()) < 25.0f); // it has a round there now
}
} // namespace

// Every road there is, both ways: they drive in a file, keep apart, and stay at the other end.
TEST_CASE("happenings: a convoy between Marigold and Keelyard") { convoy("Marigold lightship", "Keelyard"); }
TEST_CASE("happenings: a convoy between Keelyard and Marigold") { convoy("Keelyard", "Marigold lightship"); }
TEST_CASE("happenings: a convoy between Pumphouse Nine and Cable Halls") { convoy("Pumphouse Nine", "Cable Halls"); }
TEST_CASE("happenings: a convoy between Cable Halls and Pumphouse Nine") { convoy("Cable Halls", "Pumphouse Nine"); }
TEST_CASE("happenings: a convoy between Cable Halls and Outfall") { convoy("Cable Halls", "Outfall"); }
TEST_CASE("happenings: a convoy between Outfall and Cable Halls") { convoy("Outfall", "Cable Halls"); }
TEST_CASE("happenings: a convoy between Keelyard and Outfall") { convoy("Keelyard", "Outfall"); }
TEST_CASE("happenings: a convoy between Outfall and Keelyard") { convoy("Outfall", "Keelyard"); }
TEST_CASE("happenings: a convoy between Cable Halls and Settling Ponds") { convoy("Cable Halls", "Settling Ponds"); }
TEST_CASE("happenings: a convoy between Settling Ponds and Cable Halls") { convoy("Settling Ponds", "Cable Halls"); }

// Those behind him go on, round what he leaves on the road, and the panel sends you to it for as long as it is shut.
TEST_CASE("happenings: the rest of a convoy drives round the wreck and the sled; its load is news until it has been opened") {
    Play p;
    const RaidDeal d = only(HapKind::Convoy, 2, "Keelyard", "Marigold lightship");
    const Happening& h = d.happenings.front();
    p.out(d);
    p.run(40.0f);
    const Happenings& now = p.game.happenings();
    REQUIRE(now.hauler() > 0);
    REQUIRE(h.file.size() >= 3);
    const int last = now.hauler() + static_cast<int>(h.file.size()) - 2;
    Robot& hauler = *p.game.sim().robot(now.hauler());
    for (int i = 0; i < 400 && !hauler.dead(); ++i) hauler.hit(p.game.sim().context(), kNullEntity, 0, 1000.0f, 1.0f, hauler.position() + vec3(0, 0.6f, 0), {1, 0, 0});
    REQUIRE(hauler.dead());
    p.run(1.0f);
    const vec3 left = now.sled()->at;
    float nearest = 1.0e9f, spent = 0.0f;
    while (now.stage(0) == Happenings::Stage::On && spent < 400.0f) {
        p.run(0.5f);
        spent += 0.5f;
        nearest = std::min(nearest, flat(p.game.sim().robot(last)->position(), left));
    }
    std::printf("happenings: the last one passed the sled at %.1f m and was there after %.0f s\n", static_cast<double>(nearest), static_cast<double>(spent));
    CHECK(nearest > 1.7f);
    CHECK(nearest < 10.0f);
    CHECK(flat(p.game.sim().robot(last)->position(), h.way.back()) < 30.0f);
}

TEST_CASE("happenings: quit in the middle of a convoy, it drives on; its load falls beside the wreck and stays") {
    Play p;
    const RaidDeal d = only(HapKind::Convoy);
    p.out(d);
    p.run(30.0f);
    p.profile.raid = p.game.checkpoint();
    const Json saved = Json::parse(p.profile.raid.dump());

    Play q;
    q.profile = p.profile;
    q.profile.raid = saved;
    std::string error;
    REQUIRE_MESSAGE(q.game.resume(q.profile, &error), error);
    CHECK(q.game.checkpoint() == saved);
    REQUIRE(q.game.sim().robots().size() == p.game.sim().robots().size());
    p.run(20.0f), q.run(20.0f);
    const int id = q.game.happenings().hauler();
    REQUIRE(id > 0);
    CHECK(flat(q.game.sim().robot(id)->position(), p.game.sim().robot(id)->position()) < 0.5f);

    CHECK(q.loads() == 0);
    Robot& hauler = *q.game.sim().robot(id);
    for (int i = 0; i < 400 && !hauler.dead(); ++i) hauler.hit(q.game.sim().context(), kNullEntity, 0, 1000.0f, 1.0f, hauler.position() + vec3(0, 0.6f, 0), {1, 0, 0});
    q.run(8.0f);
    REQUIRE(q.game.sim().robot(id)->dead());
    CHECK(q.loads() == 1);
    CHECK(q.game.happenings().hauler() == -1);
    REQUIRE(q.game.happenings().sled());
    CHECK(q.game.happenings().sled()->parked);
    q.profile.raid = q.game.checkpoint();
    Play r;
    r.profile = q.profile;
    REQUIRE_MESSAGE(r.game.resume(r.profile, &error), error);
    r.run(3.0f);
    CHECK(r.loads() == 1); // not another one
}

TEST_CASE("happenings: hidden cargo lights leave room for the Causeway lamps") {
    Play p;
    p.out(only(HapKind::Load));
    World scenery;
    Art art;
    art.cube = MeshRef(std::make_shared<int>(), reinterpret_cast<Mesh*>(&art)); // never drawn
    HappeningView view;
    view.build(scenery, art, p.data);
    const auto lit = [&] {
        int count = 0;
        for (auto [e, light] : scenery.view<PointLightComponent>().each()) {
            if (light.enabled) {
                CHECK(light.intensity > 0.0f);
                ++count;
            }
        }
        return count;
    };
    CHECK(lit() == 0);
    view.place(p.game, true);
    CHECK(lit() == 0);
    p.run(13.0f);
    REQUIRE(p.loads() == 1);
    bool flashed = false, dark = false;
    for (int i = 0; i < 100; ++i) {
        p.step();
        view.place(p.game, false);
        const int count = lit();
        CHECK(count <= 1);
        if (count == 1) flashed = true;
        else dark = true;
    }
    CHECK(flashed);
    CHECK(dark);
}

TEST_CASE("happenings: a load falls where it was said, once, with something in it, and is heard") {
    Play p;
    const RaidDeal d = only(HapKind::Load);
    const Happening& h = d.happenings.front();
    p.out(d);
    p.run(9.0f);
    CHECK(p.said("A load is loose"));
    REQUIRE(p.game.happenings().falling());
    CHECK(p.game.happenings().falling()->share == 0.0f);
    CHECK(p.loads() == 0);
    p.run(1.8f);
    p.profile.raid = p.game.checkpoint(); // while it falls
    p.run(2.0f);
    CHECK(p.said("The load is down"));
    REQUIRE(p.loads() == 1);
    const Loot::Case& c = p.game.loot().cases().back();
    CHECK(flat(c.spot.position, h.way.front()) < 0.1f);
    CHECK(std::any_of(c.holds.slots.begin(), c.holds.slots.end(), [](const Stack& s) { return !s.empty(); }));
    CHECK_FALSE(p.game.happenings().falling());

    Play q;
    q.profile = p.profile;
    std::string error;
    REQUIRE_MESSAGE(q.game.resume(q.profile, &error), error);
    CHECK(q.loads() == 0);
    q.run(3.0f);
    REQUIRE(q.loads() == 1);
    CHECK(q.game.loot().cases().back().holds.save() == c.holds.save());

    // It is news, without a clock, until somebody has opened it.
    const auto news = [&] { return q.game.happenings().news(q.game.sim(), q.game.raid()->seconds()); };
    REQUIRE(news().size() == 1);
    CHECK(news().front().head == "Fallen load");
    CHECK(news().front().when.empty());
    CHECK(flat(*news().front().at, h.way.front()) < 0.1f);
    const int index = static_cast<int>(q.game.loot().cases().size()) - 1;
    const vec3 middle = q.game.loot().middle(index);
    q.game.sim().motor().teleport(c.spot.position + yawForward(c.spot.yaw) * 1.2f + vec3(0, 0.1f, 0));
    LootInput in;
    in.feet = c.spot.position + yawForward(c.spot.yaw) * 1.2f;
    in.eye = in.feet + vec3(0, 1.6f, 0);
    in.forward = glm::normalize(middle - in.eye);
    for (int i = 0; i < 400 && q.game.loot().cases()[static_cast<size_t>(index)].sealed; ++i) in.use = i == 0, q.game.loot().step(in, kDt);
    REQUIRE_FALSE(q.game.loot().cases()[static_cast<size_t>(index)].sealed);
    q.step();
    CHECK(news().empty());
}

TEST_CASE("happenings: nothing falls on your head") {
    Play p;
    const RaidDeal d = only(HapKind::Load);
    p.out(d);
    p.game.sim().motor().teleport(d.happenings.front().way.front());
    p.run(14.0f);
    CHECK(p.loads() == 0);
    p.game.sim().motor().teleport(d.happenings.front().way.front() + vec3(8.0f, 0.5f, 0.0f));
    p.run(3.0f);
    CHECK(p.loads() == 1);
}

TEST_CASE("happenings: Larks sweep the flats and stay at the site") {
    Play p;
    const RaidDeal d = only(HapKind::Flight);
    const Happening& h = d.happenings.front();
    p.out(d);
    const size_t before = p.game.sim().robots().size();
    p.run(12.0f);
    REQUIRE(p.game.sim().robots().size() == before + 3);
    p.run(20.0f);
    const auto at = [&](size_t i) { return p.game.sim().robots()[before + i]->position(); };
    const float gone = flat(at(1), h.way.front());
    CHECK(gone > 90.0f);
    CHECK(gone < 160.0f);
    p.run(static_cast<float>(h.to - h.from) + 5.0f);
    CHECK(p.game.happenings().stage(0) == Happenings::Stage::Over);
    for (size_t i = 0; i < 3; ++i) CHECK(flat(at(i), h.way.back()) < 70.0f);
}

TEST_CASE("happenings: a test car stops at the skip and can be ridden, and the skip still works afterwards") {
    Play p;
    const RaidDeal d = only(HapKind::TestCar);
    p.out(d);
    size_t skip = 0;
    for (size_t i = 0; i < p.game.raid()->exits(); ++i)
        if (p.game.raid()->place(i).name == d.happenings.front().site) skip = i;
    p.run(8.0f);
    CHECK(p.said("Company test"));
    CHECK(p.game.raid()->exit(skip).state == Raid::ExitState::Idle);
    p.run(7.0f);
    CHECK_FALSE(p.game.raid()->sendCar(skip, 40.0f)); // one at a time
    CHECK(p.game.raid()->exit(skip).state == Raid::ExitState::Here);
    CHECK(p.said("A test car stands at"));
    p.profile.raid = p.game.checkpoint();
    p.run(45.0f);
    CHECK(p.game.raid()->exit(skip).state == Raid::ExitState::Idle);
    CHECK(p.game.raid()->open(skip));

    Play q;
    q.profile = p.profile;
    std::string error;
    REQUIRE_MESSAGE(q.game.resume(q.profile, &error), error);
    q.game.sim().motor().teleport(q.game.raid()->place(skip).board + vec3(0.0f, 0.1f, 0.0f));
    q.run(5.0f);
    CHECK_FALSE(q.game.running());
    CHECK(q.game.raid()->result().how == RaidEnd::Left);
}

TEST_CASE("happenings: in a squall machines see and hear less, and as before afterwards") {
    Play p;
    const RaidDeal d = only(HapKind::Squall);
    const Happening& h = d.happenings.front();
    p.out(d);
    p.run(8.0f);
    CHECK(p.game.sim().context().clear == doctest::Approx(1.0f));
    p.run(25.0f);
    CHECK(p.game.sim().context().clear < 0.7f);
    CHECK(p.game.happenings().squall(p.game.raid()->seconds()) == doctest::Approx(1.0f));
    p.game.skipAhead(static_cast<float>(h.to - h.from));
    p.run(0.1f);
    CHECK(p.game.sim().context().clear == doctest::Approx(1.0f));
    CHECK(p.game.happenings().soaked(p.game.raid()->seconds()) > 0.3f);
    CHECK(p.said("The squall is over"));
}
