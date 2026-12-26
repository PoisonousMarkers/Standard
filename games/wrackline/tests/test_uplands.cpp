// A second ground shares the pack, motor and save system with the Flats.
#include "Campaign.h"
#include "FlatsLand.h"
#include "LootFiles.h"
#include "OwnTemp.h"
#include "assets/Assets.h"
#include "save/SaveSystem.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <initializer_list>

using namespace wl;

namespace {
void useAssets() { assets::setRoot(std::string(WL_DATA_DIR) + "/../"); }

std::shared_ptr<const FlatsLand> hills() {
    useAssets();
    static const auto land = FlatsLand::load("", true);
    return land;
}

size_t gate(const Raid& raid, const std::string& name) {
    for (size_t i = 0; i < raid.exits(); ++i)
        if (raid.place(i).name == name) return i;
    FAIL("missing gate ", name);
    return 0;
}

// A flood anywhere would shut all three gates. Even a query for its timing is a mistake.
struct NoSea : RaidTide {
    float height(double) const override {
        FAIL_CHECK("a dry raid sampled the tide");
        return 100.0f;
    }
    double reaches(float, double) const override {
        FAIL_CHECK("a dry raid scheduled a flood");
        return 0;
    }
};

vec3 approach(Device d) {
    const auto& s = Raid::station(d);
    return {s.anchor.x, s.floor, s.anchor.z + 1.2f};
}

struct Controls {
    RaidGame& game;
    PhysicsWorld& physics;
    static constexpr float dt = 1.0f / 60;

    void tick(bool press = false, PlayerInput input = {}) {
        game.step(input, {.pressed = press}, dt);
        physics.step(dt);
    }
    void arrive(Device d) {
        game.sim().motor().teleport(approach(d));
        // Teleport starts in the air. Let the motor find the floor before touching the panel.
        for (int i = 0; i < 10; ++i) tick();
        REQUIRE(game.sim().motor().state() == MoveState::Ground);
        REQUIRE(game.raid()->deviceAt(game.sim().motor().feet()) == d);
        REQUIRE_FALSE(game.prompt().empty());
    }
    void start(Device d) {
        arrive(d);
        tick(true);
        REQUIRE(game.motion());
        REQUIRE(game.motion()->device == d);
        CHECK(game.raid()->control(d).before == game.motion()->before);
    }
    void finish() {
        REQUIRE(game.motion());
        const auto move = *game.motion();
        const float duration = move.duration();
        REQUIRE(duration > 0);
        int frames = 0;
        // Allow the motor time to step up to the machine before the hand motion begins.
        while (game.motion() && frames * dt < duration + 1.1f) {
            tick();
            ++frames;
        }
        REQUIRE_FALSE(game.motion());
        CHECK(frames * dt >= duration - 2 * dt);
        CHECK(game.raid()->control(move.device).before == move.after);
    }
    void operate(Device d) {
        CAPTURE(std::string(Raid::station(d).name));
        start(d);
        finish();
    }
};

struct Run {
    RaidRules rules;
    NoSea sea;
    StandInPack pack;
    RaidMap map = hills()->map();
    Raid raid{rules, Difficulty::Fair, sea, map, pack, 1};
    size_t south = gate(raid, "South Trail"), east = gate(raid, "East Service"), west = gate(raid, "West Service");
    void use(Device d) { raid.step({approach(d), true, true}, 1); }
    void use(const vec3& terminal) { raid.step({terminal + vec3(0, 0, 1), true, true}, 1); }
};
} // namespace

TEST_CASE("uplands: a dry field with a separate chart, sites, loot and ways") {
    const auto land = hills();
    REQUIRE(std::string(land->key()) == kUplands);
    CHECK(land->chart() == kUplands);
    CHECK_FALSE(land->hazard());
    CHECK(land->field().dry);
    CHECK(land->map().lockdown);
    CHECK(land->waysShipped());
    CHECK(land->siteAt(Raid::archive) == "Field Lab");
    CHECK(land->siteAt(Raid::relay) == "Rolling Mill");
    CHECK(land->height(0, 0) > land->start().position.y);
    for (const auto& plan : sitePlans(true)) {
        CAPTURE(plan.key);
        const auto* site = land->site(plan.key);
        REQUIRE(site);
        REQUIRE_FALSE(site->models.empty());
        for (const auto& model : site->models) CHECK_MESSAGE(std::filesystem::exists(assets::path(model)), model);
        CHECK_FALSE(site->solids.empty());
    }
    CHECK_FALSE(land->lootSites().empty());
    CHECK_FALSE(land->field().posts.empty());
    const auto flats = FlatsLand::load();
    CHECK(flats->chart() == kFlatsLand);
    CHECK(flats->hazard());
    CHECK_FALSE(flats->field().dry);
    CHECK_FALSE(flats->map().lockdown);
    CHECK_FALSE(flats->site("rolling-mill"));
}

TEST_CASE("uplands: a low crossing between separate wooded shoulders and dry hollows") {
    const auto land = hills();
    const float crossing = land->height(9, 43);
    const float base = land->start().position.y;
    CHECK(crossing < base + 4);
    CHECK(land->height(-58, 52) > crossing + 1);
    CHECK(land->height(52, 83) > crossing + 1);
    CHECK(land->height(40, -35) > crossing + 1);
    CHECK(land->height(1, -75) < base);
    CHECK(land->height(-90, 43) < base);
    const auto map = land->map();
    for (const auto& e : map.exits) {
        CAPTURE(e.name);
        CHECK(land->height(e.board.x, e.board.z) == doctest::Approx(e.board.y).epsilon(.001));
    }
}

TEST_CASE("uplands: a working route to both consoles and every gate on the shipped ground") {
    const auto land = hills();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics);
    Tuning tuning;
    RaidRules rules;
    const auto items = shippedLoot();
    Art art;
    RaidGame game(world, physics, nav, tuning, rules, items, art, land);
    RaidProfile profile;
    game.begin(profile, RaidGame::Kit::Free, 48);
    REQUIRE(profile.ground == kUplands);
    REQUIRE(game.raid()->lockdown());
    const auto walk = [&](const vec3& at) {
        const auto on = nav.nearestPoint(at, vec3(1.4f, 1, 1.4f));
        REQUIRE_MESSAGE(on, at.x, ", ", at.z);
        return *on;
    };
    const auto start = walk(land->start().position);
    const auto lab = walk(Raid::archive + vec3(0, 0, 1.5f));
    const auto mill = walk(Raid::relay + vec3(0, 0, 1.5f));
    CHECK(nav.isReachable(start, lab));
    CHECK(nav.isReachable(start, mill));
    CHECK(nav.isReachable(lab, mill));
    CHECK(nav.isReachable(lab, start));
    CHECK(nav.isReachable(mill, start));
    CHECK(nav.isReachable(mill, lab));
    for (Device d : {Device::Archive, Device::Relay, Device::Single, Device::Double,
                     Device::Optics, Device::Intake, Device::Return, Device::Press}) {
        CAPTURE(std::string(Raid::station(d).name));
        const auto spot = walk(approach(d));
        CHECK(game.raid()->deviceAt(spot) == d);
        const auto& local = d == Device::Relay || d >= Device::Intake ? mill : lab;
        CHECK(nav.isReachable(local, spot));
        CHECK(nav.isReachable(spot, local));
    }
    // A blocked trail could still return a path via the other side of the map.
    // Check each leg in both directions and allow room for local detours.
    const auto ground = [&](float x, float z) { return walk({x, land->height(x, z), z}); };
    const auto leg = [&](const vec3& a, const vec3& b) {
        INFO("trail leg ", a.x, ", ", a.z, " to ", b.x, ", ", b.z);
        const auto path = nav.findPath(a, b);
        REQUIRE_FALSE(path.empty());
        float length = 0;
        for (size_t i = 1; i < path.size(); ++i) length += glm::distance(path[i - 1], path[i]);
        CHECK(length < 1.6f * glm::distance(a, b) + 5);
    };
    const auto route = [&](std::initializer_list<vec3> stops) {
        auto previous = *stops.begin();
        for (auto it = stops.begin() + 1; it != stops.end(); ++it) {
            leg(previous, *it);
            leg(*it, previous);
            previous = *it;
        }
    };
    const auto westGate = walk(game.raid()->place(gate(*game.raid(), "West Service")).board);
    const auto eastGate = walk(game.raid()->place(gate(*game.raid(), "East Service")).board);
    const auto trail = walk(game.raid()->place(gate(*game.raid(), "South Trail")).board);
    route({trail, start, ground(3, 130), ground(24, 97), ground(9, 43), ground(-11, 15),
           ground(8, -30), ground(1, -75), ground(-11, -116)});
    route({start, ground(-12, 143), ground(-69, 121), ground(-165, 68), ground(-152, 16),
           ground(-177, -27), ground(-181, -95), westGate});
    route({start, ground(35, 146), ground(103, 115), ground(175, 54), ground(161, 15),
           ground(179, -34), ground(180, -95), eastGate});
    route({westGate, ground(-159, -152), ground(-85, -175),
           ground(79, -180), ground(143, -160), eastGate});
    route({ground(-112, 25), ground(-72, 73), ground(-31, 45), ground(9, 43), ground(53, 70),
           ground(99, 68), ground(118, 54), ground(89, 11)});
    route({ground(-165, 68), ground(-183, 57), walk(game.raid()->place(gate(*game.raid(), "West Culvert")).board)});
    route({ground(79, -180), ground(80, -192), walk(game.raid()->place(gate(*game.raid(), "North Hoist")).board)});
    REQUIRE(game.map().exits.size() == 5);
    for (const auto& e : game.map().exits) {
        CAPTURE(e.name);
        CHECK(nav.isReachable(start, walk(e.board)));
        const auto board = walk(e.board);
        const auto from = e.name == "South Trail" ? lab : mill;
        CHECK(nav.isReachable(from, board));
        CHECK(nav.isReachable(board, from));
    }
    Controls controls{game, physics};
    // This route starts with the guards alive. Clear each work area before committing both hands.
    const auto clearRoom = [&](vec3 where) {
        for (const auto& r : game.sim().robots()) {
            if (glm::distance(where, r->position()) > 15.0f) continue;
            for (int hit = 0; hit < 400 && !r->dead(); ++hit)
                r->hit(game.sim().context(), kNullEntity, 0, 1000.0f, 1.0f, r->position() + vec3(0, 0.6f, 0), {1, 0, 0});
            REQUIRE(r->dead());
        }
    };
    clearRoom(lab);
    controls.operate(Device::Archive);
    REQUIRE(game.raid()->archived());
    profile.raid = game.checkpoint();
    SaveSystem saves((ownTemp() / "uplands-live").string());
    RaidStore store(saves);
    REQUIRE(store.write(profile));
    RaidProfile resumed;
    REQUIRE(store.read(resumed));
    REQUIRE(resumed.ground == kUplands);
    std::string why;
    REQUIRE_MESSAGE(game.resume(resumed, &why), why);
    CHECK(game.raid()->archived());
    CHECK_FALSE(game.raid()->linked());
    CHECK_FALSE(game.sim().context().tide);
    clearRoom(mill);
    controls.operate(Device::Relay);
    REQUIRE(game.raid()->linked());
    const auto& west = game.raid()->place(gate(*game.raid(), "West Service"));
    game.sim().motor().teleport(glm::mix(west.at, west.board, .45f));
    game.step({}, {}, 1.0f / 60);
    REQUIRE(game.raid()->ended());
    CHECK(game.raid()->result().how == RaidEnd::Left);
    CHECK(game.raid()->result().exit == west.name);
}

TEST_CASE("uplands: leave by any gate with loot and both terminals untouched") {
    for (const char* name : {"South Trail", "East Service", "West Service"}) {
        CAPTURE(name);
        Run r;
        Raid& raid = r.raid;
        const auto i = gate(raid, name);
        REQUIRE(raid.open(i));
        CHECK_FALSE(raid.archived());
        CHECK_FALSE(raid.linked());
        r.pack.put({"bolts", 2});
        raid.step({raid.place(i).at}, 1);
        REQUIRE(raid.ended());
        CHECK(raid.result().how == RaidEnd::Left);
        CHECK(raid.result().exit == name);
        CHECK_FALSE(raid.result().home.empty());
    }
}

TEST_CASE("uplands: the archive is optional and does not change gate availability") {
    Run r;
    auto& raid = r.raid;
    CHECK(raid.untilFlooded(-100) == kNever);
    CHECK(raid.water() < -100);
    const vec3 spawn = hills()->start().position;
    CHECK(glm::distance(spawn, raid.place(r.south).at) > 30.0f);
    raid.step({spawn}, 1);
    REQUIRE_FALSE(raid.ended());
    for (size_t i = 0; i < raid.exits(); ++i) CHECK(raid.open(i));
    raid.step({Raid::archive}, 1);
    raid.step({Raid::archive + vec3(0, 0, 10), true, true}, 1);
    CHECK_FALSE(raid.archived());
    r.use(Raid::archive);
    CHECK_FALSE(raid.terminal(Raid::archive));
    REQUIRE_FALSE(raid.events.empty());
    CHECK(raid.events.back().noise > 0.0f);
    CHECK(raid.open(r.south));
    CHECK(raid.open(r.east));
    CHECK(raid.open(r.west));
    r.pack.put({"bolts", 2});
    raid.step({raid.place(r.south).at}, 1);
    REQUIRE(raid.ended());
    CHECK(raid.result().how == RaidEnd::Left);
    CHECK(raid.result().exit == "South Trail");
    CHECK_FALSE(raid.result().home.empty());
}

TEST_CASE("uplands: relay first, resume in the mill and leave before the last gate seals") {
    Run first;
    first.use(Raid::relay);
    REQUIRE(first.raid.linked());
    CHECK_FALSE(first.raid.archived());
    CHECK(first.raid.open(first.west));
    const auto checkpoint = first.raid.save();
    Run r;
    auto& raid = r.raid;
    REQUIRE(raid.load(checkpoint));
    CHECK(raid.linked());
    CHECK_FALSE(raid.archived());
    r.use(Raid::archive);
    REQUIRE(raid.open(r.south));
    REQUIRE(raid.open(r.east));
    REQUIRE(raid.open(r.west));
    const auto valid = raid.save();
    auto broken = valid;
    broken["security"].erase("archive");
    CHECK_FALSE(raid.load(broken));
    CHECK(raid.save() == valid);
    raid.events.clear();
    const auto until = [&](double time) { raid.step({}, static_cast<float>(time - raid.seconds())); };
    const double south = raid.window(r.south).to, east = raid.window(r.east).to, west = raid.window(r.west).to;
    REQUIRE(south < east);
    REQUIRE(east < west);
    CHECK(west == raid.times().length);
    until(south);
    CHECK_FALSE(raid.open(r.south));
    CHECK(raid.status(r.south) == "Sealed");
    CHECK(raid.open(r.east));
    until(east);
    CHECK_FALSE(raid.open(r.east));
    CHECK(raid.open(r.west));
    REQUIRE(raid.events.size() >= 2);
    for (const auto& event : raid.events) CHECK(event.type == RaidFx::News);
    SUBCASE("leave") {
        raid.step({raid.place(r.west).at}, 1);
        REQUIRE(raid.ended());
        CHECK(raid.result().how == RaidEnd::Left);
    }
    SUBCASE("miss the deadline") {
        r.pack.put({"bolts", 2});
        raid.step({Raid::relay}, static_cast<float>(raid.left()));
        REQUIRE(raid.ended());
        CHECK(raid.result().how == RaidEnd::Locked);
        REQUIRE(raid.result().pack);
        CHECK(raid.result().pack->at == Raid::relay);
        for (const auto& event : raid.events) CHECK(event.type != RaidFx::SeaTook);
    }
}

TEST_CASE("uplands: standalone version 2 still resumes a Flats checkpoint without security fields") {
    useAssets();
    SaveSystem saves((ownTemp() / "uplands-raid").string());
    RaidRules rules;
    StandInTide tide(rules.times, rules.tide);
    StandInPack pack;
    const auto map = FlatsLand::load()->map();
    Raid old(rules, Difficulty::Fair, tide, map, pack, 4);
    old.step({}, 77);
    RaidProfile profile;
    profile.ground = kFlatsLand;
    profile.raids = 4;
    profile.raid = saveCheckpoint(old, pack, {});
    REQUIRE_FALSE(profile.raid["raid"].contains("security"));
    SaveData file;
    file.meta.gameVersion = 2;
    file.meta.dataOnly = true;
    file.game = profile.toJson();
    REQUIRE(saves.write(RaidStore::kSlot, file).ok());
    RaidProfile read;
    REQUIRE(RaidStore(saves).read(read));
    CHECK(read.ground == kFlatsLand);
    Raid resumed(rules, Difficulty::Fair, tide, map, pack, 4);
    REQUIRE(loadCheckpoint(read.raid, resumed, pack, {}));
    CHECK(resumed.seconds() == 77);
    CHECK(resumed.water() == tide.height(77));
    CHECK_FALSE(resumed.terminal(Raid::archive));
}

TEST_CASE("uplands: a version 1 campaign still opens with its storage and Flats history") {
    useAssets();
    SaveSystem saves((ownTemp() / "uplands-campaign").string());
    Campaign::Data data;
    std::string why;
    REQUIRE_MESSAGE(data.load(&why), why);
    Home home(data.items);
    home.add("bolts", 9);
    SaveData file;
    file.meta.gameVersion = 1;
    file.meta.dataOnly = true;
    RaidProfile profile;
    profile.ground = kFlatsLand;
    profile.raids = 5;
    auto raid = profile.toJson();
    raid["boat"] = "";
    file.game["sections"] = {{"home", home.save()}, {"raid", raid}};
    REQUIRE(saves.write(Campaign::kSlot, file).ok());
    Campaign campaign(saves, std::move(data));
    REQUIRE_MESSAGE(campaign.open(&why) == Campaign::File::Read, why);
    CHECK(campaign.home.count("bolts") == 9);
    CHECK(campaign.profile.ground == kFlatsLand);
    CHECK(campaign.profile.raids == 5);
    CHECK_FALSE(campaign.deal(*hills()));
    REQUIRE(campaign.save());
    CHECK(saves.gameVersion() == 0);
    Run active;
    campaign.profile.raid = saveCheckpoint(active.raid, active.pack, {});
    campaign.profile.ground = kUplands;
    CHECK(campaign.where().find("Uplands, Standard security") != std::string::npos);
    CHECK(campaign.where().find("Tide") == std::string::npos);
    campaign.profile.ground = kFlatsLand;
    CHECK(campaign.where().find("security") == std::string::npos);
}

TEST_CASE("uplands: previewing another destination projects the lost pack without moving the original") {
    const auto hillsLand = hills();
    const auto flats = FlatsLand::load();
    RaidRules rules;
    RaidProfile p;
    CHECK_FALSE(p.packAt(*hillsLand, rules));
    const vec3 fell{111, 4, -43};
    p.pack = LostPack{fell, Json::array(), 1};
    p.ground = kFlatsLand;
    CHECK(p.packAt(*hillsLand, rules) == hillsLand->start().position);
    CHECK(p.packAt(*flats, rules) == fell);
    p.ground = kUplands;
    const auto shore = flats->map().wrack(flats->start().position, rules.times.wrackLine);
    CHECK(p.packAt(*flats, rules) == shore);
    CHECK(p.packAt(*hillsLand, rules) == fell);
    CHECK(p.pack->at == fell);
}

TEST_CASE("uplands: each control can only be used on its floor and from the working side") {
    Run r;
    for (Device d : {Device::Archive, Device::Relay, Device::Single, Device::Double,
                     Device::Optics, Device::Intake, Device::Return, Device::Press}) {
        CAPTURE(std::string(Raid::station(d).name));
        const vec3 feet = approach(d);
        CHECK(r.raid.deviceAt(feet) == d);
        CHECK_FALSE(r.raid.deviceAt(feet + vec3(0, 0, -2)));
        CHECK_FALSE(r.raid.deviceAt(feet + vec3(0, 1, 0)));
        CHECK_FALSE(r.raid.deviceAt(feet + vec3(2, 0, 0)));
    }
}

TEST_CASE("uplands: the drawer follows both specimen counts and a dial can wrap past its mark") {
    Run first;
    first.use(Device::Optics);
    CHECK(first.raid.control(Device::Optics).before == 0);
    first.use(Device::Double);
    first.use(Device::Double);
    CHECK_FALSE(first.raid.ready(Device::Optics));
    first.use(Device::Single);
    CHECK(first.raid.ready(Device::Optics));
    first.use(Device::Double);
    CHECK_FALSE(first.raid.ready(Device::Optics));
    Run r;
    REQUIRE(r.raid.load(first.raid.save()));
    CHECK(r.raid.control(Device::Double).before == 1);
    CHECK(r.raid.control(Device::Single).before == 2);
    r.use(Device::Double);
    r.use(Device::Optics);
    CHECK(r.raid.control(Device::Optics).before == 0);
    r.use(Device::Double);
    REQUIRE(r.raid.ready(Device::Optics));
    r.use(Device::Optics);
    CHECK_FALSE(r.raid.ready(Device::Optics));
    CHECK_FALSE(r.raid.archived());
    CHECK_FALSE(r.raid.linked());
    CHECK(r.raid.open(r.south));
    for (Device d : {Device::Single, Device::Double, Device::Optics}) CHECK_FALSE(r.raid.deviceAt(approach(d)));
    CHECK(r.raid.deviceAt(approach(Device::Press)) == Device::Press);
}

TEST_CASE("uplands: reverse valve order vents the accumulator, closing and reopening the return retries") {
    Run first;
    first.use(Device::Return);
    first.use(Device::Intake);
    CHECK_FALSE(first.raid.ready(Device::Press));
    first.use(Device::Press);
    CHECK(first.raid.control(Device::Press).before == 0);
    Run r;
    REQUIRE(r.raid.load(first.raid.save()));
    CHECK_FALSE(r.raid.ready(Device::Press));
    CHECK(r.raid.control(Device::Intake).before == 1);
    CHECK(r.raid.control(Device::Return).before == 1);
    r.use(Device::Return);
    CHECK_FALSE(r.raid.ready(Device::Press));
    r.use(Device::Return);
    REQUIRE(r.raid.ready(Device::Press));
    r.use(Device::Intake);
    CHECK_FALSE(r.raid.ready(Device::Press));
    r.use(Device::Intake);
    CHECK_FALSE(r.raid.ready(Device::Press));
    r.use(Device::Return);
    r.use(Device::Return);
    Run resumed;
    REQUIRE(resumed.raid.load(r.raid.save()));
    REQUIRE(resumed.raid.ready(Device::Press));
    resumed.use(Device::Press);
    CHECK_FALSE(resumed.raid.ready(Device::Press));
    CHECK_FALSE(resumed.raid.linked());
    for (Device d : {Device::Intake, Device::Return, Device::Press}) CHECK_FALSE(resumed.raid.deviceAt(approach(d)));
}

TEST_CASE("uplands: pre-puzzle checkpoints default to idle and invalid puzzle states are rejected") {
    Run r;
    r.use(Device::Archive);
    auto old = r.raid.save();
    old["security"].erase("bench");
    r.use(Device::Single);
    r.use(Device::Intake);
    REQUIRE(r.raid.load(old));
    CHECK(r.raid.archived());
    CHECK(r.raid.control(Device::Single).before == 1);
    CHECK(r.raid.control(Device::Intake).before == 0);
    const auto valid = r.raid.save();
    for (const char* key : {"single", "double", "charged", "press", "optics"}) {
        CAPTURE(key);
        auto broken = valid;
        auto& b = broken["security"]["bench"];
        if (std::string(key) == "single") b[key] = 0;
        else if (std::string(key) == "double") b[key] = 4;
        else b[key] = true;
        CHECK_FALSE(r.raid.load(broken));
        CHECK(r.raid.save() == valid);
    }
}

TEST_CASE("uplands: cancelled work gives nothing and each optional reward survives a reload exactly once") {
    const auto land = hills();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics);
    Tuning tuning;
    RaidRules rules;
    const auto items = shippedLoot();
    Art art;
    RaidGame game(world, physics, nav, tuning, rules, items, art, land);
    // Keep the two long sequences independent of patrol timing.
    RaidPlan plan;
    plan.posts = std::vector<Post>{};
    game.plan(plan);
    RaidProfile profile;
    game.begin(profile, RaidGame::Kit::Free, 48);
    Controls controls{game, physics};
    const auto reload = [&] {
        profile.raid = game.checkpoint();
        std::string why;
        REQUIRE_MESSAGE(game.resume(profile, &why), why);
        REQUIRE_FALSE(game.motion());
    };
    const auto loose = [&](const char* id) {
        int n = 0;
        for (const auto& item : game.loot().ground())
            if (item.stack.item == id) n += item.stack.count;
        return n;
    };
    constexpr auto sight = "halyard_sight_magnified_3";
    constexpr auto barrel = "halyard_barrel_long_3";
    for (Device d : {Device::Optics, Device::Press}) {
        controls.arrive(d);
        controls.tick(true);
        CHECK_FALSE(game.motion());
    }
    controls.start(Device::Single);
    controls.tick();
    controls.tick(true);
    REQUIRE_FALSE(game.motion());
    CHECK(game.raid()->control(Device::Single).before == 1);
    controls.start(Device::Intake);
    controls.tick(false, {.move = {1, 0}});
    REQUIRE_FALSE(game.motion());
    CHECK(game.raid()->control(Device::Intake).before == 0);

    for (bool line : {false, true}) {
        controls.start(Device::Single);
        for (int i = 0; i < 30; ++i) controls.tick();
        game.sim().gadgetInput.held = !line;
        game.sim().lineInput.held = line;
        controls.tick();
        CHECK(static_cast<bool>(game.motion()) == line); // only the gadget interrupts work
        CHECK(game.raid()->control(Device::Single).before == 1);
        if (line) controls.tick(true); // stop the work before the next control
        game.sim().gadgetInput = {.cancel = true};
        game.sim().lineInput = {.cancel = true};
        controls.tick();
        game.sim().gadgetInput = {};
        game.sim().lineInput = {};
        for (int i = 0; i < 60; ++i) controls.tick();
    }

    controls.start(Device::Relay);
    for (int i = 0; i < 55; ++i) controls.tick();
    REQUIRE(game.motion());
    game.hurt(20, approach(Device::Relay) + vec3(1, 0, 0));
    controls.tick();
    CHECK_FALSE(game.motion());
    CHECK_FALSE(game.raid()->linked());

    controls.start(Device::Double);
    for (int i = 0; i < 24; ++i) controls.tick();
    REQUIRE(game.motion());
    reload();
    CHECK(game.raid()->control(Device::Double).before == 1);
    controls.operate(Device::Double);
    controls.operate(Device::Intake);
    reload();
    CHECK(game.raid()->control(Device::Double).before == 2);
    CHECK(game.raid()->control(Device::Intake).before == 1);
    controls.operate(Device::Double);
    controls.operate(Device::Single);
    controls.operate(Device::Return);
    REQUIRE(game.raid()->ready(Device::Optics));
    REQUIRE(game.raid()->ready(Device::Press));
    for (Device d : {Device::Optics, Device::Press}) {
        const auto id = d == Device::Optics ? sight : barrel;
        CAPTURE(id);
        controls.start(d);
        for (int i = 0; i < 12; ++i) controls.tick();
        controls.tick(true);
        REQUIRE_FALSE(game.motion());
        CHECK(game.raid()->ready(d));
        CHECK(loose(id) == 0);
        controls.operate(d);
        REQUIRE(loose(id) == 1);
        reload();
        REQUIRE(loose(id) == 1);
        CHECK_FALSE(game.raid()->deviceAt(approach(d)));
        CHECK_FALSE(game.raid()->ready(d));
        controls.tick(true);
        CHECK_FALSE(game.motion());
        // A second use may pick the loose part up. It must never create another.
        CHECK(loose(id) + game.loot().pack.count(id) == 1);
    }
    CHECK_FALSE(game.raid()->archived());
    CHECK_FALSE(game.raid()->linked());
}

TEST_CASE("uplands: the three original gates allow departure immediately without either terminal") {
    for (const auto* name : {"South Trail", "West Service", "East Service"}) {
        Run r;
        const auto i = gate(r.raid, name);
        REQUIRE(r.raid.open(i));
        r.raid.step({r.raid.place(i).at}, 0.01f);
        REQUIRE(r.raid.ended());
        CHECK(r.raid.result().exit == name);
        CHECK_FALSE(r.raid.archived());
        CHECK_FALSE(r.raid.linked());
    }
}

TEST_CASE("uplands: the culvert needs a low approach inside the opening before the early seal") {
    Run r;
    auto& raid = r.raid;
    const auto i = gate(raid, "West Culvert");
    const auto& e = raid.place(i);
    REQUIRE(e.kind == ExitKind::Breach);
    REQUIRE(raid.open(i));
    CHECK(raid.window(i).to == raid.window(r.south).to);
    raid.step({e.board + vec3(0, 0, 1.1f), true, true, true}, .1f);
    CHECK_FALSE(raid.ended());
    raid.step({e.board, true, true}, .1f);
    REQUIRE_FALSE(raid.ended());
    CHECK(raid.prompt({e.board}).find("Crouch") != std::string::npos);
    SUBCASE("low") {
        raid.step({e.board, true, true, true}, .1f);
        REQUIRE(raid.ended());
        CHECK(raid.result().exit == e.name);
    }
    SUBCASE("sealed") {
        raid.step({e.board, true, true, true}, static_cast<float>(raid.window(i).to));
        CHECK_FALSE(raid.ended());
        CHECK(raid.status(i) == "Sealed");
    }
}

TEST_CASE("uplands: a single hoist call survives a checkpoint and requires stepping onto the deck") {
    Run first;
    const auto i = gate(first.raid, "North Hoist");
    const auto& e = first.raid.place(i);
    REQUIRE(e.kind == ExitKind::Hoist);
    REQUIRE(first.raid.open(i));
    Run late;
    late.raid.step({e.at, true, true}, static_cast<float>(late.raid.window(i).to));
    CHECK_FALSE(late.raid.open(i));
    CHECK(late.raid.exit(i).state == Raid::ExitState::Idle);
    first.raid.step({e.at, true, true}, 1);
    REQUIRE(first.raid.exit(i).state == Raid::ExitState::Coming);
    CHECK(first.raid.exit(i).comes == 1 + Raid::kHoistWait);
    Run r;
    auto& raid = r.raid;
    REQUIRE(raid.load(first.raid.save()));
    raid.step({e.at}, static_cast<float>(Raid::kHoistWait));
    REQUIRE(raid.exit(i).state == Raid::ExitState::Here);
    raid.step({e.board + vec3(1.05f, 0, 0)}, 1);
    REQUIRE_FALSE(raid.ended());
    SUBCASE("board") {
        raid.step({e.board + vec3(0, 0, 1.28f)}, 1);
        REQUIRE(raid.ended());
        CHECK(raid.result().exit == e.name);
    }
    SUBCASE("miss") {
        raid.step({e.at}, static_cast<float>(Raid::kHoistStay));
        raid.step({e.at, true, true}, 1);
        CHECK_FALSE(raid.open(i));
        CHECK(raid.exit(i).state == Raid::ExitState::Used);
        CHECK_FALSE(raid.ended());
    }
}

TEST_CASE("uplands: a three-gate checkpoint restores only the original named gates") {
    Run r;
    r.use(Device::Relay);
    auto old = r.raid.save();
    auto& exits = old["exits"];
    REQUIRE(exits.size() == 5);
    exits.erase(4);
    Run next;
    CHECK_FALSE(next.raid.load(old));
    exits.erase(3);
    REQUIRE(next.raid.load(old));
    CHECK(next.raid.linked());
    CHECK_FALSE(next.raid.archived());
    CHECK(next.raid.exits() == 5);
    CHECK(next.raid.open(3));
    CHECK(next.raid.open(4));
    const auto before = next.raid.save();
    exits[1]["name"] = "West Service";
    CHECK_FALSE(next.raid.load(old));
    CHECK(next.raid.save() == before);
    exits[1]["name"] = "East Service";
    exits[1]["state"] = static_cast<int>(Raid::ExitState::Here);
    CHECK_FALSE(next.raid.load(old));
    CHECK(next.raid.save() == before);
}

TEST_CASE("uplands: a three-gate checkpoint goes on standing on the hills as they are now") {
    const auto land = hills();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics);
    Tuning tuning;
    RaidRules rules;
    const auto items = shippedLoot();
    Art art;
    RaidGame game(world, physics, nav, tuning, rules, items, art, land);
    RaidProfile profile;
    game.plan({.posts = std::vector<Post>{}});
    game.begin(profile, RaidGame::Kit::Free, 48);
    Controls controls{game, physics};
    controls.operate(Device::Intake);
    controls.arrive(Device::Single); // on the lab's gallery, which is where it was
    profile.raid = game.checkpoint();
    const vec3 gallery = game.sim().motor().feet();
    REQUIRE(gallery.y > land->height(gallery.x, gallery.z) + 4);

    const auto resume = [&](const vec3& feet, bool threeGates = true) {
        auto& exits = profile.raid["raid"]["exits"];
        REQUIRE(exits.size() == 5);
        if (threeGates) exits.erase(4), exits.erase(3);
        profile.raid["parts"]["game"]["feet"] = toSave(feet);
        profile.raid["parts"]["game"]["health"] = 30.0f; // a fall of 7 m would be the end
        SaveSystem saves((ownTemp() / "uplands-three-gates").string());
        RaidStore store(saves);
        REQUIRE(store.write(profile));
        RaidProfile read;
        REQUIRE(store.read(read));
        std::string why;
        REQUIRE_MESSAGE(game.resume(read, &why), why);
        const Json now = game.checkpoint();
        CHECK(now["raid"]["exits"].size() == 5);
        CHECK(now["raid"]["seconds"] == read.raid["raid"]["seconds"]);
        CHECK(now["raid"]["security"] == read.raid["raid"]["security"]);
        CHECK(now["carried"] == read.raid["carried"]);
        CHECK(now["parts"]["loot"] == read.raid["parts"]["loot"]);
        CHECK(game.raid()->control(Device::Intake).before == 1);
    };
    const auto settles = [&] {
        const vec3 from = game.sim().motor().feet();
        for (int i = 0; i < 90; ++i) controls.tick();
        const vec3 feet = game.sim().motor().feet();
        CHECK(game.running());
        CHECK(game.sim().motor().state() == MoveState::Ground);
        CHECK(game.sim().health() == 30.0f);
        CHECK(glm::distance(from, feet) < 0.3f);
        CHECK(feet.y > land->height(feet.x, feet.z) - 0.1f);
    };
    SUBCASE("under a hill that rose, or over one that was cut away") {
        vec3 old{0.0f};
        SUBCASE("rose") { old = {151.171875f, 2.7f, 21.09375f}; }
        SUBCASE("fell") { old = {3.515625f, 12.064f, 73.828125f}; }
        CAPTURE(old.x);
        REQUIRE(std::abs(land->height(old.x, old.z) - old.y) > 6);
        resume(old);
        const vec3 feet = game.sim().motor().feet();
        CHECK(feet.x == doctest::Approx(old.x));
        CHECK(feet.z == doctest::Approx(old.z));
        CHECK(std::abs(feet.y - land->height(old.x, old.z)) < 0.1f);
        settles();
    }
    SUBCASE("where a tree stands now") {
        vec3 old{-178.96f, 0, 67.13f};
        old.y = land->height(old.x, old.z) + 0.02f;
        REQUIRE_FALSE(game.sim().motor().roomAt(old, 1.8f));
        resume(old);
        const vec3 feet = game.sim().motor().feet();
        CHECK(glm::distance(feet, old) < 4);
        CHECK(game.sim().motor().roomAt(feet + vec3(0, 0.15f, 0), 1.6f));
        settles();
    }
    SUBCASE("stepping up to the gallery must leave headroom for the placement offset") {
        const vec3 old = gallery - vec3(0, 0.25f, 0);
        const vec3 middle = old + vec3(0, 0.78f, 0);
        const RayHit floor = physics.sphereCast(middle, 0.28f, -math::kUp, 1.0f, kLayerWorld);
        REQUIRE(floor);
        const float deck = middle.y - floor.distance - 0.28f;
        REQUIRE(deck > old.y + 0.1f);
        // Standing on the deck would fit. Setting the feet 3 cm above it would not.
        const float ceiling = deck + tuning.move.standHeight + 0.015f;
        const Entity beam = world.create(Transform{{old.x, ceiling + 0.05f, old.z}, quat(1, 0, 0, 0), {1, 0.1f, 1}});
        world.add<RigidBody>(beam, RigidBody::fixed());
        world.add<CollisionShape>(beam, CollisionShape::box(vec3(0.5f)));
        physics.sync();
        profile.raid["parts"]["game"]["crouched"] = false;
        resume(old);
        const vec3 feet = game.sim().motor().feet();
        const bool underBeam = std::abs(feet.x - old.x) < 0.5f && std::abs(feet.z - old.z) < 0.5f;
        const bool hitsBeam = underBeam && feet.y + tuning.move.standHeight > ceiling && feet.y < ceiling + 0.1f;
        CHECK_FALSE(hitsBeam);
    }
    SUBCASE("a floor that is still there is left exactly as saved") {
        resume(gallery);
        CHECK(game.sim().motor().feet() == gallery);
        settles();
    }
    SUBCASE("a checkpoint of today is never moved") {
        const vec3 up = land->start().position + vec3(0, 2, 0);
        resume(up, false);
        CHECK(game.sim().motor().feet() == up);
    }
}

TEST_CASE("uplands: actual motor and use input leave by culvert or hoist from a fresh deployment") {
    const auto land = hills();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics);
    Tuning tuning;
    RaidRules rules;
    const auto items = shippedLoot();
    Art art;
    RaidGame game(world, physics, nav, tuning, rules, items, art, land);
    RaidProfile profile;
    game.plan({.posts = std::vector<Post>{}});
    game.begin(profile, RaidGame::Kit::Free, 48);
    Controls controls{game, physics};
    const auto stand = [&](vec3 at) {
        game.sim().motor().teleport(at + vec3(0, 0.03f, 0));
        for (int n = 0; n < 16 && game.running(); ++n) controls.tick();
    };
    for (int n = 0; n < 60; ++n) controls.tick();
    REQUIRE(game.running());
    const Raid& raid = *game.raid();
    CHECK_FALSE(raid.archived());
    CHECK_FALSE(raid.linked());
    SUBCASE("crouch and lift") {
        const auto& e = raid.place(gate(raid, "West Culvert"));
        stand(e.board);
        REQUIRE(game.running());
        REQUIRE_FALSE(game.prompt().empty());
        controls.tick(true);
        REQUIRE(game.running());
        controls.tick(false, {.crouchPressed = true});
        for (int n = 0; n < 16; ++n) controls.tick();
        REQUIRE(game.sim().motor().crouched());
        controls.tick(true);
        REQUIRE(raid.ended());
        CHECK(raid.result().exit == e.name);
    }
    SUBCASE("call and board") {
        const auto i = gate(raid, "North Hoist");
        const auto& e = raid.place(i);
        stand(e.at + vec3(-0.28f, 0, 0.59f));
        REQUIRE_FALSE(game.prompt().empty());
        controls.tick(true);
        REQUIRE(raid.exit(i).state == Raid::ExitState::Coming);
        game.skipAhead(12.25f);
        REQUIRE(game.running());
        REQUIRE(raid.exit(i).state == Raid::ExitState::Here);
        stand(e.board + vec3(0, 0, 0.84f));
        REQUIRE(raid.ended());
        CHECK(raid.result().exit == e.name);
    }
}

TEST_CASE("uplands: the hoist holds clear of someone under the cab") {
    Run r;
    auto& raid = r.raid;
    const auto i = gate(raid, "North Hoist");
    const auto& e = raid.place(i);
    raid.step({e.at, true, true}, 0.1f);
    raid.step({e.board}, 13);
    REQUIRE_FALSE(raid.ended());
    REQUIRE(raid.exit(i).state == Raid::ExitState::Coming);
    CHECK(raid.exit(i).obstructed);
    CHECK(raid.exit(i).comes - raid.seconds() > 1.7);
    raid.step({e.at}, 2);
    REQUIRE(raid.exit(i).state == Raid::ExitState::Here);
    CHECK_FALSE(raid.exit(i).obstructed);
    raid.step({e.board + vec3(0, 0, 1.45f)}, 0.1f);
    REQUIRE(raid.ended());
    CHECK(raid.result().exit == e.name);
}
