// The four raids that teach the game, on the real Flats: what the file says of them, that each can be done, failed and
// tried again, that you can stop in the middle, that none of the first three costs you anything, and when hints come.
#include "Campaign.h"
#include "FlatsLand.h"
#include "GunMods.h"
#include "TownFiles.h"
#include "assets/Assets.h"
#include "save/SaveSystem.h"
#include <cmath>
#include <doctest/doctest.h>
#include <filesystem>
#include <functional>

using namespace wl;
namespace fs = std::filesystem;

namespace {
constexpr float kDt = 1.0f / 60.0f;

const Campaign::Data& shipped() {
    static const Campaign::Data d = [] {
        TownFiles f = shippedTown();
        Campaign::Data all{std::move(f.items), std::move(f.data), RaidRules{}};
        std::string error;
        REQUIRE_MESSAGE(parseRaidRules(all.rules, dataText("raid.json"), &error), error);
        REQUIRE_MESSAGE(all.firsts.parse(dataText("first_raids.json"), all.items, &error), error);
        return all;
    }();
    return d;
}
const FirstRaid& raidOf(int n) { return shipped().firsts.raids.at(static_cast<size_t>(n - 1)); }

// The shipped map, read once.
std::shared_ptr<const FlatsLand> land() {
    static const std::shared_ptr<const FlatsLand> l = [] {
        assets::setRoot(std::string(WL_DATA_DIR) + "/../");
        return FlatsLand::load((fs::temp_directory_path() / "wrackline-test-first-ways").string());
    }();
    return l;
}
vec3 place(const char* site, float x, float z) {
    const auto p = SitePlace{site, {x, z}}.position(*land());
    REQUIRE(p);
    return *p;
}
float across(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

struct Folder {
    fs::path dir;
    explicit Folder(const char* name) : dir(fs::temp_directory_path() / (std::string("wrackline-first-") + name)) { fs::remove_all(dir); }
    ~Folder() { fs::remove_all(dir); }
};

// One start of the game.
struct Start {
    SaveSystem saves;
    Campaign game;
    Campaign::File file;
    explicit Start(const Folder& d) : saves(d.dir.string()), game(saves, shipped()) {
        game.seed = 7;
        file = game.open();
        if (file == Campaign::File::None) REQUIRE(game.startNew());
    }
    // As if the raids before it had been done.
    void to(int raid) {
        Json j = game.first.save();
        j["next"] = raidOf(raid).id;
        REQUIRE(game.first.load(j));
        REQUIRE(game.save());
    }
};

// The ground of the raid that is due, and you on it.
struct Ground {
    Campaign& g;
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning;
    RaidRules rules;
    RaidGame raid;
    std::map<std::string, int> told; // hints, and how often each came
    std::string shows;
    bool hints = true;

    explicit Ground(Campaign& c, bool blind = true) : g(c), tuning(blind ? sleepy() : Tuning{}), rules(c.rules()), raid(world, physics, nav, tuning, rules, c.data.items, art, land()) {
        GunModCatalog mods = raid.sim().loadout().catalog();
        std::string error;
        REQUIRE_MESSAGE(parseGunMods(mods, dataText("gun_mods.json"), &error), error);
        raid.sim().setGunMods(std::move(mods));
    }
    static Tuning sleepy() { // machines that see nobody
        Tuning t;
        RobotTuning& r = t.robots;
        r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
        return t;
    }
    void out() {
        g.goOut(raid);
        REQUIRE(g.save());
    }
    void step(bool use = false, const PlayerInput& in = {}) {
        raid.step(in, {use, true, -1}, kDt);
        physics.step(kDt);
        if (!raid.running()) return;
        g.first.step(g.first.look(raid), kDt, hints);
        const FirstRaid::Hint* h = g.first.hint();
        if (h && h->id != shows) ++told[h->id];
        shows = h ? h->id : "";
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds && raid.running(); t += kDt) step();
    }
    void stand(const vec3& at) {
        raid.sim().motor().teleport(at + vec3(0, 0.05f, 0));
        run(0.5f);
    }
    vec3 feet() const { return raid.sim().motor().feet(); }
    // On foot, by the ways of machines, or straight ahead: machines have none in a ditch. True: there, or out.
    bool go(const vec3& to, float near, bool low, float seconds, const std::function<void()>& each = {}, bool straight = false) {
        std::vector<vec3> path;
        vec3 last = feet();
        float still = 0.0f;
        int n = 0;
        for (float t = 0.0f; t < seconds && raid.running(); t += kDt, ++n) {
            const vec3 at = feet();
            if (across(at, to) < near && std::abs(at.y - to.y) < 2.5f) return true;
            if (n % 15 == 0) {
                path.clear();
                for (const Navigation* by : {static_cast<const Navigation*>(&nav), static_cast<const Navigation*>(raid.sim().context().smallNav)}) {
                    if (!path.empty() || !by || straight) continue;
                    const auto from = by->nearestPoint(at, vec3(3.0f, 2.0f, 3.0f)), end = by->nearestPoint(to, vec3(3.0f, 2.5f, 3.0f));
                    if (from && end) path = by->findPath(*from, *end);
                }
                still = across(at, last) < 0.3f ? still + 0.25f : 0.0f;
                last = at;
            }
            const auto next = std::find_if(path.begin(), path.end(), [&](const vec3& p) { return across(p, at) > 0.7f; });
            const vec3 way = (next == path.end() || across(at, to) < 2.0f ? to : *next) - at;
            PlayerInput in;
            raid.sim().setLook(std::atan2(-way.x, -way.z), 0.0f);
            in.yaw = std::atan2(-way.x, -way.z);
            in.move = {0.0f, 1.0f};
            in.jumpHeld = still > 0.4f; // it is climbed
            in.jumpPressed = in.jumpHeld && n % 30 == 0;
            in.crouchPressed = low != raid.sim().motor().crouched() && n % 30 == 0;
            step(false, in);
            if (each) each();
        }
        return !raid.running();
    }
    const std::string& line() const { return g.first.goal()->line; }

    size_t exit(const std::string& name) const {
        for (size_t i = 0; i < raid.map().exits.size(); ++i)
            if (raid.map().exits[i].name == name) return i;
        FAIL("there is no way out ", name);
        return 0;
    }
    void gate() {
        stand(raid.map().exits[exit("Causeway gate")].at);
        run(2.0f);
    }
    // Calls the skip or lights the buoy, waits, and gets in.
    void ride(const std::string& name) {
        const size_t i = exit(name);
        const ExitPlace& p = raid.map().exits[i];
        if (const double opens = raid.raid()->window(i).from; opens > raid.raid()->seconds()) raid.skipAhead(static_cast<float>(opens - raid.raid()->seconds()) + 1.0f);
        stand(raid.raid()->afloat(p.at));
        step(true);
        REQUIRE(raid.raid()->exit(i).state == Raid::ExitState::Coming);
        for (float t = 0.0f; t < 90.0f && raid.raid()->exit(i).state != Raid::ExitState::Here; t += kDt) step();
        for (float t = 0.0f; t < 15.0f && raid.running(); t += kDt) {
            raid.sim().motor().teleport(raid.raid()->afloat(p.board));
            step();
        }
    }
    // Opens the case of this raid that the file puts there, and takes all of it.
    void openCase() {
        const Loot& l = raid.loot();
        int at = -1;
        const FirstRaid::Case& c = g.first.due()->cases.front();
        for (size_t i = 0; i < l.cases().size(); ++i)
            if (l.cases()[i].site == c.site && l.cases()[i].sealed && l.cases()[i].holds.count(c.holds.front().id) > 0) at = static_cast<int>(i);
        REQUIRE(at >= 0);
        const Spot s = l.cases()[static_cast<size_t>(at)].spot;
        while (raid.water() > s.position.y && raid.raid()->phase() == Phase::Ebb) raid.skipAhead(5.0f); // it lies in the sea still
        stand(s.position + yawForward(s.yaw) * 1.0f);
        raid.sim().setLook(std::atan2(yawForward(s.yaw).x, yawForward(s.yaw).z), -0.5f);
        step();
        REQUIRE(l.target().type != Loot::Target::Type::None);
        step(true);
        for (float t = 0.0f; t < 10.0f && l.cases()[static_cast<size_t>(at)].sealed; t += kDt) step();
        for (float t = 0.0f; t < 20.0f && l.searching(l.cases()[static_cast<size_t>(at)]); t += kDt) {
            raid.step({}, {false, false, at}, kDt);
            physics.step(kDt);
        }
        for (const KitItem& k : c.holds)
            for (int slot = 0; slot < 12; ++slot)
                if (raid.loot().at({Loot::Where::Case, slot}, at).item == k.id) raid.loot().moveAny({Loot::Where::Case, slot}, Loot::Where::Pack, 999, at);
        for (const KitItem& k : c.holds) REQUIRE(l.pack.count(k.id) >= k.count);
        step();
    }
    void fall() {
        raid.hurt(1000.0f, feet() + vec3(0, 0, 3));
        run(1.0f);
        REQUIRE(raid.raid()->ended());
        REQUIRE(raid.raid()->result().how == RaidEnd::Down);
    }
    RaidReport report() {
        REQUIRE(raid.raid()->ended());
        RaidReport r = g.finish(raid);
        REQUIRE(g.save());
        REQUIRE(r.first.has_value());
        return r;
    }
};

// Gets the raid that is due done, as the goals say.
void play(Ground& a) {
    const std::string id = a.g.first.due()->id;
    if (id == "causeway") {
        a.openCase();
        a.gate();
    } else if (id == "drover") {
        a.stand(place("Pumphouse Nine", 0.0f, -30.0f));
        a.openCase();
        a.ride("Skip A");
    } else if (id == "way_back") {
        a.gate();
    } else {
        a.ride("Bell buoy B");
    }
}
bool out(const Campaign& g) { return g.out(); }
} // namespace

TEST_CASE("first raids: the file has the four, each with all that the page and the display ask for") {
    const FirstRaidData& d = shipped().firsts;
    REQUIRE(d.raids.size() == 4);
    CHECK(d.raids[0].name == "The Causeway");
    CHECK(d.raids[1].name == "Follow the Drover");
    CHECK(d.raids[2].name == "The way back");
    CHECK(d.raids[3].name == "The whole tide");
    for (const FirstRaid& r : d.raids) {
        CAPTURE(r.id);
        CHECK_FALSE(r.about.empty());
        CHECK_FALSE(r.done.empty());
        CHECK_FALSE(r.hints.empty());
        for (const std::string& text : {r.about, r.done, r.failed}) CHECK(text.find("\xe2\x80\x94") == std::string::npos); // no em-dashes
        for (const FirstRaid::Hint& h : r.hints)
            for (const bool pad : {false, true}) {
                const std::string says = keyText(h.text, pad, {});
                CHECK(says.find('{') == std::string::npos);
                CHECK(std::count(says.begin(), says.end(), '[') == std::count(says.begin(), says.end(), ']'));
                CHECK_MESSAGE(std::count(says.begin(), says.end(), ' ') < 16, says); // nobody reads more than that on the run
            }
    }
    // The first three can cost nothing; the last is a raid like any other, 25 minutes with everything in it.
    CHECK((d.raids[0].safe && d.raids[1].safe && d.raids[2].safe));
    const FirstRaid& last = d.raids[3];
    CHECK_FALSE(last.safe);
    CHECK((last.allMachines && last.allLoot && last.exits.empty() && last.length == 0.0f));
    const auto lent = [](const FirstRaid& r, const char* item) { return std::any_of(r.kit.begin(), r.kit.end(), [&](const KitItem& k) { return k.id == item; }); };
    CHECK_FALSE(lent(d.raids[0], "bodkin")); // no gun in the first
    CHECK(lent(d.raids[2], "decoy_bell"));

    const FirstRaidData::HintTimes code, &file = d.times; // the numbers in the code are the shipped ones
    CHECK(code.untilNext == file.untilNext);
    CHECK(code.atLeast == file.atLeast);
    CHECK(code.stays == file.stays);
    CHECK(code.again == file.again);
    CHECK(code.most == file.most);

    std::string error; // and the Flats have all that it names
    CHECK_MESSAGE(d.fits(*land(), shipped().items, &error), error);
    CHECK_FALSE(d.fits(*greyLand(), shipped().items, &error));
    CHECK_MESSAGE(error.find("The Long Flats") != std::string::npos, error);
}

TEST_CASE("first raids: a mistake in the file is said, and changes nothing") {
    const std::string good = dataText("first_raids.json");
    const auto with = [&](const std::string& a, const std::string& b) {
        std::string t = good;
        REQUIRE(t.find(a) != std::string::npos);
        t.replace(t.find(a), a.size(), b);
        return t;
    };
    for (const auto& [text, says] : {std::pair<std::string, std::string>{with("\"have radio_valve\"", "\"has radio_valve\""), "has radio_valve"},
                                     {with("\"kind\": \"Drover\"", "\"kind\": \"Rover\""), "Rover"},
                                     {with("\"leave\": [\"Bell buoy A\"", "\"exits\": [\"Bell buoy A\""), "exits"},
                                     {with("\"radio_valve\": 1, \"bolts\"", "\"radio_tube\": 1, \"bolts\""), "radio_tube"},
                                     {with("{sprint}", "{fly}"), "sprint"},
                                     {with("there 5 or gate 30", "there 5 or"), "number"},
                                     {with("\"mark\": \"place\"", "\"mark\": \"plaice\""), "plaice"},
                                     {with("\"until\": \"have radio_valve\"", "\"until\": \"there 5\""), "there"},
                                     {with("\"notice\": 1.5", "\"notise\": 1.5"), "notise"},
                                     {with("\"slack\": 3", "\"slack\": 6"), "order"},
                                     {std::string("{"), "JSON"}}) {
        CAPTURE(says);
        FirstRaidData d = shipped().firsts;
        std::string error;
        CHECK_FALSE(d.parse(text, shipped().items, &error));
        CHECK_MESSAGE(error.find(says) != std::string::npos, error);
        CHECK(d.raids.size() == 4);
    }
}

TEST_CASE("first raids: a hint names the key of the device in use, and what the settings make of it") {
    ControlSettings c;
    c.crouchHold = true;
    CHECK(keyText("{crouch} to crouch", false, c) == "Hold [Ctrl] to crouch");
    CHECK(keyText("{crouch} to crouch", true, c) == "Hold [B] to crouch");
    c.crouchHold = false;
    CHECK(keyText("{crouch} to crouch", false, c) == "Press [Ctrl] to crouch");
    CHECK(keyText("Go. {crouch}, then {open}.", false, c) == "Go. Press [Ctrl], then press [E].");
    CHECK(keyText("{aim} to aim, {fire} to shoot", true, c) == "Hold [LT] to aim, [RT] to shoot");
    c.aimToggle = true;
    CHECK(plainText(keyText("{aim} to aim", false, c)) == "Press Right mouse to aim");
}

TEST_CASE("first raids: a new game plays the four in turn, and then the usual raids") {
    Folder d("all");
    Start a(d);
    std::map<std::string, int> told;
    i64 money = a.game.town.money();
    for (int n = 1; n <= 4; ++n) {
        CAPTURE(n);
        REQUIRE(a.game.first.due());
        CHECK(a.game.first.number() == n);
        const FirstRaid r = *a.game.first.due();
        Ground g(a.game);
        g.out();
        CHECK(g.line() == r.goals.front().line);
        g.run(4.0f);
        play(g);
        const RaidReport report = g.report();
        CHECK(report.first->met);
        CHECK(report.first->name == r.name);
        CHECK(report.first->says == r.done);
        CHECK(report.first->last == (n == 4));
        CHECK(a.game.town.money() == money + r.money);
        money = a.game.town.money();
        for (const auto& [id, times] : g.told) told[id] += times;
        CHECK_FALSE(out(a.game));
        CHECK(Start(d).game.first.number() == n + 1); // and so says the file
    }
    CHECK_FALSE(a.game.first.due());
    CHECK(told.size() >= 6);
    for (const auto& [id, times] : told) CHECK_MESSAGE(times <= shipped().firsts.times.most, id);

    CHECK(a.game.home.count("radio_valve") == 0); // the town has it
    CHECK(a.game.home.count("bodkin") == 1);      // and you the gun that you found, not the one that was lent

    // As the raids were before there were these.
    CHECK(a.game.rules().rules(Difficulty::Fair).minutes == shipped().rules.rules(Difficulty::Fair).minutes);
    CHECK(a.game.rules().rules(Difficulty::Fair).name == shipped().rules.rules(Difficulty::Fair).name);
    Ground g(a.game);
    a.game.goOut(g.raid);
    CHECK(g.raid.map().exits.size() == land()->map().exits.size());
    CHECK(g.raid.sim().robots().size() == g.raid.ground().field().posts.size());
    g.fall();
    CHECK_FALSE(a.game.finish(g.raid).first.has_value());
}

TEST_CASE("first raids: going down in one of the first three costs nothing of yours, and it can be tried again") {
    for (int n = 1; n <= 3; ++n) {
        CAPTURE(n);
        Folder d("down");
        Start a(d);
        a.to(n);
        a.game.home.add("halyard", 1); // your own, some of it packed
        a.game.home.add("bandage", 4);
        REQUIRE(a.game.home.send({Where::Storage, 0}, 1) > 0);
        REQUIRE(a.game.save());
        const Json storage = a.game.home.storage.slots.empty() ? Json() : a.game.home.save()["storage"], pack = a.game.home.save()["pack"];
        const i64 money = a.game.town.money();
        for (int again = 0; again < (n == 1 ? 2 : 1); ++again) {
            Ground g(a.game);
            g.out();
            CHECK(g.raid.loot().pack.count("halyard") == 0);
            g.raid.loot().pack.bag.add(shipped().items, "copper_cable", 2);
            g.run(1.0f);
            g.fall();
            const RaidReport r = g.report();
            CHECK_FALSE(r.first->met);
            CHECK(r.first->says == raidOf(n).failed);
            CHECK(r.first->gives.empty());
            CHECK(a.game.first.number() == n);
            CHECK(a.game.home.save()["storage"] == storage);
            CHECK(a.game.home.save()["pack"] == pack);
            CHECK(a.game.town.money() == money);
            CHECK_FALSE(a.game.profile.pack.has_value()); // nothing to fetch
            CHECK(a.game.home.count("copper_cable") == 0); // what you had found is lost
        }
        Ground g(a.game);
        g.out();
        play(g);
        CHECK(g.report().first->met);
        CHECK(a.game.first.number() == n + 1);
    }
}

TEST_CASE("first raids: the last is about what is yours, and only a boat ends it") {
    Folder d("tide");
    Start a(d);
    a.to(4);
    a.game.home.add("halyard", 1);
    REQUIRE(a.game.home.send({Where::Storage, 0}, 1) > 0);
    {
        Ground g(a.game);
        g.out();
        CHECK(g.raid.loot().pack.count("halyard") == 1);
        CHECK(g.raid.raid()->times().length == doctest::Approx(1500.0f));
        g.gate(); // home, but on foot
        CHECK_FALSE(g.report().first->met);
        CHECK(a.game.first.number() == 4);
        CHECK(a.game.home.count("halyard") + a.game.home.pack.count("halyard") == 1);
    }
    for (int i = 0; i < static_cast<int>(a.game.home.storage.slots.size()); ++i)
        if (a.game.home.storage.slots[static_cast<size_t>(i)].item == "halyard") a.game.home.send({Where::Storage, i}, 1);
    REQUIRE(a.game.home.pack.count("halyard") == 1);
    {
        Ground g(a.game);
        g.out();
        g.stand(place("Causeway", -20.0f, 0.0f));
        g.fall();
        CHECK_FALSE(g.report().first->met);
        CHECK(a.game.home.count("halyard") == 0);
        CHECK(a.game.profile.pack.has_value());
    }
    Ground g(a.game);
    g.out();
    CHECK(g.raid.raid()->lostPack().has_value());
    play(g);
    CHECK(g.report().first->last);
}

TEST_CASE("first raids: into the last you take what the town gave, without having packed a thing") {
    Folder d("gifts");
    Start a(d);
    a.to(3);
    a.game.home.add("bodkin", 1); // from the second, and it is on you
    REQUIRE(a.game.home.send({Where::Storage, 0}, 1) > 0);
    {
        Ground g(a.game);
        g.out();
        play(g);
        CHECK(g.report().first->met);
    }
    const Pack& pack = a.game.home.pack;
    CHECK(pack.count("bodkin") == 1);
    CHECK(pack.count("gaff") == 1);
    CHECK(pack.count("halyard_round") == 48);
    CHECK(pack.count("bodkin_round") == 36);
    CHECK(pack.count("bandage") == 2);
    CHECK(pack.count("small_pack") == 1);
    CHECK(pack.carries == doctest::Approx(shipped().items.find("small_pack")->most));
    CHECK(a.game.home.count("bodkin_round") == 0); // none is there twice
}

TEST_CASE("first raids: leaving without what the raid is about is no end to it") {
    Folder d("empty");
    Start a(d);
    {
        Ground g(a.game);
        g.out();
        g.gate();
        CHECK_FALSE(g.report().first->met);
        CHECK(a.game.first.number() == 1);
    }
    a.to(2);
    Ground g(a.game);
    g.out();
    g.ride("Skip A");
    CHECK_FALSE(g.report().first->met);
    CHECK(a.game.first.number() == 2);
}

TEST_CASE("first raids: stopped in the middle, each goes on where it was") {
    for (int n = 1; n <= 4; ++n) {
        CAPTURE(n);
        Folder d("middle");
        std::set<std::string> before;
        std::string line;
        {
            Start a(d);
            a.to(n);
            Ground g(a.game);
            g.out();
            g.run(6.0f);
            if (n <= 2) {
                if (n == 2) g.stand(place("Pumphouse Nine", 0.0f, -30.0f));
                g.openCase();
                CHECK(g.line() == raidOf(n).goals.back().line);
            }
            for (const auto& [id, times] : g.told) before.insert(id);
            line = g.line();
            a.game.keep(g.raid);
            REQUIRE(a.game.save());
        }
        Start b(d);
        REQUIRE(b.game.out());
        CHECK(b.game.where().find(raidOf(n).name) != std::string::npos);
        Ground g(b.game);
        std::string error;
        REQUIRE_MESSAGE(b.game.resume(g.raid, &error), error);
        CHECK(g.raid.map().exits.size() == (raidOf(n).exits.empty() ? land()->map().exits.size() : raidOf(n).exits.size()));
        if (const FirstRaid::Hint* h = b.game.first.hint()) g.shows = h->id; // the one that was on the screen
        g.run(1.0f);
        CHECK(g.line() == line);
        g.run(15.0f);
        for (const std::string& id : before) CHECK_MESSAGE(!g.told.contains(id), id); // not again so soon
        if (n <= 2) n == 1 ? g.gate() : g.ride("Skip A");
        else play(g);
        CHECK(g.report().first->met);
        CHECK(b.game.first.number() == n + 1);
    }
}

TEST_CASE("first raids: a game from before there were any is past them, and so is one that skips them") {
    Folder d("old");
    Start a(d);
    Json old = a.game.profile.toJson();
    CHECK_FALSE(old.contains("first"));
    CHECK(a.game.first.load(Json())); // what the file of an old game says of them: nothing
    CHECK_FALSE(a.game.first.due());

    REQUIRE(a.game.startNew());
    REQUIRE(a.game.first.due());
    a.game.first.skip();
    REQUIRE(a.game.save());
    Start b(d);
    CHECK_FALSE(b.game.first.due());
    CHECK(b.game.ready().count("bodkin") == 1); // the free kit, as ever
    REQUIRE(b.game.startNew());
    CHECK(b.game.first.number() == 1); // a new game begins with them again
}

TEST_CASE("first raids: hints can be off, and one you don't need is not said") {
    Folder d("hints");
    Start a(d);
    Ground g(a.game);
    g.hints = false;
    g.out();
    g.run(8.0f);
    CHECK(g.told.empty());
    CHECK(g.line() == raidOf(1).goals.front().line); // the goal stays

    // By numbers alone: who sprints before the hint for it comes never gets it.
    FirstRaids f(shipped().firsts);
    f.begin();
    FirstRaids::Facts now;
    std::map<std::string, int> said;
    std::string was;
    const auto step = [&](float seconds, const char* does = nullptr, float pace = 0.0f) {
        for (float t = 0.0f; t < seconds; t += 0.1f) {
            now.seconds += 0.1;
            now.feet.z -= 0.1f * pace;
            now.does.clear();
            if (does) now.does.insert(does);
            f.step(now, 0.1f);
            const std::string id = f.hint() ? f.hint()->id : "";
            if (!id.empty() && id != was) ++said[id];
            was = id;
        }
    };
    step(2.0f, "sprinted", 4.0f);
    step(40.0f, nullptr, 4.0f);
    CHECK(said["walk"] == 1);
    CHECK(said["sprint"] == 0);

    // What you don't do is said again after a while, and not for ever. What only tells you something is said once.
    now.searching = true;
    step(300.0f);
    CHECK(said["case"] == shipped().firsts.times.most);
    now.searching = false;
    now.has["radio_valve"] = 1;
    step(300.0f);
    CHECK(said["home"] == 1);

    // Done once it never comes back, not in the next try either; what only tells you something does.
    f.begin();
    said.clear(), was.clear();
    now = {};
    now.searching = true;
    step(20.0f);
    now.has["radio_valve"] = 1;
    step(120.0f);
    CHECK(said["case"] == 0);
    CHECK(said["home"] == 1);
}

TEST_CASE("first raids: what can't wait takes the place of the hint that shows") {
    FirstRaids f(shipped().firsts);
    REQUIRE(f.load({{"next", "drover"}, {"known", Json::array()}, {"said", Json::object()}, {"did", Json::array()}, {"walked", 0.0f}, {"hint", ""}, {"hintTime", 0.0f}}));
    FirstRaids::Facts now;
    now.machine = 30.0f;
    const auto until = [&](const char* id, float seconds) {
        for (float t = 0.0f; t < seconds; t += 0.1f) {
            f.step(now, 0.1f);
            if (f.hint() && f.hint()->id == id) return t;
        }
        return seconds;
    };
    CHECK(until("crouch", 5.0f) < 4.0f);
    now.pack = true; // but none hides behind the pack: it is said again when that is closed
    f.step(now, 0.1f);
    CHECK_FALSE(f.hint());
    CHECK(until("crouch", 30.0f) >= 30.0f);
    now.pack = false;
    CHECK(until("crouch", 5.0f) < 1.0f);
    now.has["bodkin"] = 1; // out of the crate without its rounds
    CHECK(until("rounds", 5.0f) < shipped().firsts.times.atLeast + 0.2f);
    now.has["bodkin_round"] = 36;
    now.gunPacked = now.searching = true; // the key that would put it in your hands puts it back into the case
    CHECK(until("packed", 5.0f) >= 5.0f);
    now.searching = false;
    CHECK(until("packed", 5.0f) < shipped().firsts.times.atLeast + 0.2f);
    now.gunPacked = false;
    now.notice = 0.5f;
    CHECK(until("notice", 5.0f) < shipped().firsts.times.atLeast + 0.2f);
}

TEST_CASE("first raids: the first has one Drover far off, no gun, only the gate, and the valve in the lightship") {
    Folder d("one");
    Start a(d);
    Ground g(a.game, false);
    g.out();
    CHECK(g.raid.map().exits.size() == 1);
    REQUIRE(g.raid.sim().robots().size() == 1);
    const Robot& r = *g.raid.sim().robots().front();
    CHECK(r.kind() == RobotKind::Drover);
    CHECK(g.raid.sim().guns().bare());
    CHECK(g.raid.raid()->times().length < 0.5f * shipped().rules.times.length);
    const std::optional<vec3> valve = a.game.first.mark(g.raid);
    REQUIRE(valve);
    CHECK(land()->siteAt(*valve) == "Marigold lightship");
    // To the lightship and back on foot it is never near, and never notices you. But it is there to be seen.
    float nearest = 1.0e9f;
    const float before = static_cast<float>(g.raid.raid()->seconds());
    CHECK(g.go(*valve - vec3(0, 1.2f, 0), 2.5f, false, 200.0f, [&] { nearest = std::min(nearest, glm::length(r.position() - g.feet())); }));
    const float there = static_cast<float>(g.raid.raid()->seconds()) - before;
    MESSAGE("to the valve in ", there, " s, the Drover ", nearest, " m away at least");
    CHECK(there < 110.0f);
    g.openCase();
    CHECK(g.line() == raidOf(1).goals.back().line);
    CHECK(g.go(g.raid.map().exits.front().at, 0.2f, false, 200.0f, [&] { nearest = std::min(nearest, glm::length(r.position() - g.feet())); }));
    CHECK(nearest > 50.0f);
    CHECK(r.mood() != Mood::Hostile);
    CHECK(g.raid.sim().health() > 99.0f);
    CHECK(g.told.contains("drover"));
    CHECK(g.told.contains("home"));
    CHECK(g.told.contains("gate"));
    CHECK(g.report().first->met);
}

TEST_CASE("first raids: every machine of the file gets to every stop of its round") {
    for (int n = 1; n <= 3; ++n) {
        CAPTURE(n);
        Folder d("rounds");
        Start a(d);
        a.to(n);
        Ground g(a.game); // it sees nobody
        g.out();
        const std::vector<FirstRaid::Machine>& all = raidOf(n).machines;
        REQUIRE(all.size() == g.raid.sim().robots().size());
        std::vector<std::vector<float>> nearest;
        for (const FirstRaid::Machine& m : all) nearest.emplace_back(m.round.size(), 1.0e9f);
        for (int t = 0; t < 260; ++t) {
            g.run(1.0f);
            for (size_t m = 0; m < all.size(); ++m)
                for (size_t i = 0; i < all[m].round.size(); ++i) nearest[m][i] = std::min(nearest[m][i], glm::length(g.raid.sim().robots()[m]->position() - *all[m].round[i].position(*land())));
        }
        for (size_t m = 0; m < all.size(); ++m)
            for (size_t i = 0; i < nearest[m].size(); ++i) {
                CAPTURE(i);
                CHECK(nearest[m][i] < 2.5f);
            }
    }
}

TEST_CASE("first raids: the Drover of the second leads you to Pumphouse Nine, and you can stay behind it") {
    Folder d("two");
    Start a(d);
    a.to(2);
    Ground g(a.game, false);
    g.out();
    REQUIRE(g.raid.sim().robots().size() == 1);
    const Robot& r = *g.raid.sim().robots().front();
    MESSAGE("it stands ", across(r.position(), g.feet()), " m from where you start");
    CHECK(across(r.position(), g.feet()) > 50.0f); // not in its sight at once
    float worst = 0.0f, last = 0.0f;
    // As a player would: after it, 28 m behind, and low when near.
    for (int i = 0; i < 260 && land()->siteAt(g.feet()) != "Pumphouse Nine"; ++i) {
        const float far = across(r.position(), g.feet());
        if (far > 28.0f) g.go(r.position(), 27.0f, false, 1.0f);
        else g.run(1.0f);
        worst = std::max(worst, r.notice());
        last = static_cast<float>(i);
    }
    MESSAGE("there after ", last, " s; it noticed you by ", worst);
    CHECK(land()->siteAt(g.feet()) == "Pumphouse Nine");
    CHECK(land()->siteAt(r.position()) == "Pumphouse Nine");
    CHECK(last < 200.0f);
    CHECK(r.mood() != Mood::Hostile);
    CHECK(g.line() == raidOf(2).goals[1].line);
    // Into the hall, and with the gun to the skip.
    const std::optional<vec3> gun = a.game.first.mark(g.raid);
    REQUIRE(gun);
    CHECK(g.go(*gun, 2.5f, false, 90.0f));
    g.openCase();
    CHECK(g.line() == raidOf(2).goals[2].line);
    const std::optional<vec3> skip = a.game.first.mark(g.raid);
    REQUIRE(skip);
    CHECK(across(*skip, g.raid.map().exits[g.exit("Skip A")].at) < 1.0f);
    CHECK(g.go(*skip, 2.0f, false, 120.0f));
}

TEST_CASE("first raids: the Drover of the third stays before the gate, and shows its back") {
    Folder d("three");
    Start a(d);
    a.to(3);
    Ground g(a.game, false);
    g.out();
    REQUIRE(g.raid.sim().robots().size() == 1);
    const Robot& r = *g.raid.sim().robots().front();
    const vec3 gate = g.raid.map().exits.front().at;
    CHECK(across(g.feet(), gate) > 90.0f);
    float shut = 0.0f, open = 0.0f, farthest = 0.0f;
    for (int i = 0; i < 120 * 4; ++i) {
        g.run(0.25f);
        farthest = std::max(farthest, glm::length(r.position() - gate));
        r.louvre() > 0.9f ? open += 0.25f : shut += 0.25f;
    }
    CHECK(farthest < 70.0f);
    CHECK(open > 8.0f); // its weak point is bare at each stop
    CHECK(shut > 8.0f);
    CHECK(r.mood() != Mood::Hostile);
}

TEST_CASE("first raids: in the third the ditch leads past the Drover to the gate") {
    Folder d("past");
    Start a(d);
    a.to(3);
    Ground g(a.game, false);
    g.out();
    const Robot& r = *g.raid.sim().robots().front();
    float worst = 0.0f;
    const auto watch = [&] { worst = std::max(worst, r.notice()); };
    const std::optional<vec3> ditch = a.game.first.mark(g.raid);
    REQUIRE(ditch);
    CHECK(g.go(*ditch, 2.0f, false, 90.0f, watch));
    CHECK(g.line() == raidOf(3).goals.back().line);
    const float bank = g.raid.map().exits.front().at.y;
    for (const vec2 leg : {vec2(49.0f, -9.2f), vec2(38.0f, -9.0f), vec2(14.0f, -8.0f), vec2(9.0f, -8.4f)}) {
        CAPTURE(leg.x);
        CHECK(g.go(place("Causeway", leg.x, leg.y), 0.6f, true, 40.0f, watch, true));
    }
    MESSAGE("in the ditch, ", bank - g.feet().y, " m below the road, noticed by ", worst);
    CHECK(g.feet().y < bank - 1.2f);
    // Out when it walks away from the wall.
    for (float t = 0.0f; t < 90.0f && !(r.position().z > place("Causeway", 0.0f, 14.0f).z && std::cos(r.yaw()) < -0.7f); t += kDt) g.step(), watch();
    CHECK(g.go(place("Causeway", 9.0f, -12.0f), 0.7f, false, 10.0f, watch, true)); // up
    CHECK(g.feet().y > bank - 0.3f);
    CHECK(g.go(g.raid.map().exits.front().at, 0.2f, false, 30.0f, watch));
    REQUIRE(g.raid.raid()->ended());
    MESSAGE("out at the gate, noticed by ", worst);
    CHECK(g.raid.raid()->result().how == RaidEnd::Left);
    CHECK(r.mood() != Mood::Hostile);
    CHECK(g.raid.sim().health() > 99.0f);
}
