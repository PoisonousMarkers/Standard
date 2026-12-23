// Loot in the yard: supply cases, things on the ground, what machines leave, saving, and the weight on your back.
#include "Fight.h"
#include "Loot.h"
#include "LootFiles.h"
#include "Sim.h"
#include <array>
#include <cmath>
#include <map>
#include <nlohmann/json.hpp>
#include <set>

namespace wl {

namespace {

using Ev = LootEvent::Type;

// The yard with loot in it and someone who stands wherever a test says.
struct Raid : YardWorld {
    LootData data = shippedLoot();
    std::unique_ptr<Loot> loot;
    LootInput in;
    std::vector<LootEvent> events;
    std::vector<Noise> noises;

    explicit Raid(bool navmesh = false) : YardWorld(navmesh) { loot = std::make_unique<Loot>(world, physics, art, data, navmesh ? &nav : nullptr); }

    void stand(const vec3& feet, const vec3& lookAt) {
        in.feet = feet;
        in.eye = feet + vec3(0, 1.65f, 0);
        in.forward = glm::normalize(lookAt - in.eye);
    }
    // Before the front of a case, `out` metres from it.
    void standAt(int index, float out = 0.6f) {
        const Spot& s = loot->cases()[static_cast<size_t>(index)].spot;
        stand(s.position + yawForward(s.yaw) * (0.4f + out), s.position + vec3(0, 0.4f, 0));
    }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            loot->step(in, kDt);
            in.use = false;
            physics.step(kDt);
            world.flushDestroyed();
            events.insert(events.end(), loot->events.begin(), loot->events.end());
            noises.insert(noises.end(), loot->noises.begin(), loot->noises.end());
            loot->events.clear();
            loot->noises.clear();
        }
    }
    void use() {
        in.use = in.useHeld = true;
        step();
        in.useHeld = false;
    }
    void open(int index) {
        standAt(index);
        in.use = in.useHeld = true;
        step(190);
        in.useHeld = false;
        step();
        REQUIRE_FALSE(loot->cases()[static_cast<size_t>(index)].sealed);
    }
    int count(Ev e) const {
        return static_cast<int>(std::count_if(events.begin(), events.end(), [&](const LootEvent& x) { return x.type == e; }));
    }
    int entities() {
        int n = 0;
        for ([[maybe_unused]] auto e : world.registry().view<Transform>()) ++n;
        return n;
    }
    const Loot::Item& lying(int i = 0) const { return loot->ground().at(static_cast<size_t>(i)); }
};

std::string contents(const Loot& l) { // where every case is and what is in it
    std::string s;
    for (const Loot::Case& c : l.cases()) s += c.site + std::to_string(c.spot.position.x) + "," + std::to_string(c.spot.position.z) + c.holds.save().dump() + "\n";
    return s;
}

const vec3 kField(-20, 0, -35); // the empty lane

} // namespace

// --- Supply cases ------------------------------------------------------------------------------

TEST_CASE("cases: the same seed gives the same raid, another seed another") {
    Raid a, b;
    const std::vector<Loot::Site> yard = {{"yard", vec3(0.0f)}};
    a.loot->start(1234, yard);
    b.loot->start(99, yard); // what came before makes no difference
    b.loot->start(1234, yard);
    CHECK(contents(*a.loot) == contents(*b.loot));
    CHECK(a.loot->seed() == 1234);
    std::set<std::string> raids;
    std::set<size_t> sizes;
    std::set<float> places;
    int cases = 0, mods = 0;
    std::array<int, 4> tiers{};
    for (u64 seed = 0; seed < 300; ++seed) {
        a.loot->start(seed, yard);
        raids.insert(contents(*a.loot));
        const auto& all = a.loot->cases();
        sizes.insert(all.size());
        REQUIRE(all.size() >= 3);
        REQUIRE(all.size() <= 5);
        for (size_t i = 0; i < all.size(); ++i) {
            for (size_t k = 0; k < i; ++k) REQUIRE(all[i].spot.position != all[k].spot.position);
            places.insert(all[i].spot.position.x);
            CHECK(all[i].sealed);
            int stacks = 0, mod = 0;
            for (const Stack& s : all[i].holds.slots) {
                if (s.empty()) continue;
                const ItemDef* d = a.data.find(s.item);
                REQUIRE(d);
                CHECK(d->inCases);
                CHECK(s.count <= d->stack);
                (d->kind == ItemKind::Mod ? mod : stacks) += 1;
                if (d->kind == ItemKind::Mod) ++tiers[static_cast<size_t>(d->tier - 1)];
            }
            REQUIRE(stacks >= 1); // two or more finds; two of the same can share a slot
            REQUIRE(stacks <= 4);
            REQUIRE(mod <= 1);
            ++cases;
            mods += mod;
        }
    }
    CHECK(raids.size() == 300);
    CHECK(sizes == std::set<size_t>{3, 4, 5});
    CHECK(places.size() == a.data.sites.at("yard").places.size()); // every place gets its turn
    const float share = static_cast<float>(mods) / static_cast<float>(cases);
    MESSAGE(cases, " cases, ", share * 100.0f, "% with a gun mod");
    CHECK(share == doctest::Approx(0.33f).epsilon(0.12));
    MESSAGE("tier 1 to 4: ", tiers[0], ", ", tiers[1], ", ", tiers[2], ", ", tiers[3]);
    for (size_t i = 0; i < tiers.size(); ++i) {
        const float want = a.data.rules.modTiers[i] / 100.0f, spread = std::sqrt(want * (1.0f - want) / static_cast<float>(mods));
        CHECK(std::abs(static_cast<float>(tiers[i]) / static_cast<float>(mods) - want) < 3.5f * spread);
    }
}

TEST_CASE("cases: a tier with no share never turns up, nor one with nothing in it") {
    Raid r;
    r.data.rules.modChance = 1.0f;
    r.data.rules.modTiers = {0.0f, 1.0f, 1.0f, 0.0f};
    std::erase_if(r.data.items, [](const ItemDef& d) { return d.kind == ItemKind::Mod && d.tier == 3; });
    for (u64 seed = 0; seed < 40; ++seed) {
        r.loot->start(seed, {{"yard", vec3(0.0f)}});
        for (const Loot::Case& c : r.loot->cases()) {
            int mods = 0;
            for (const Stack& s : c.holds.slots)
                if (const ItemDef* d = s.empty() ? nullptr : r.data.find(s.item); d && d->kind == ItemKind::Mod) {
                    ++mods;
                    CHECK(d->tier == 2);
                }
            CHECK(mods == 1);
        }
    }
}

TEST_CASE("cases: each site stands on its own ground and has its own chance") {
    Raid r;
    r.loot->start(5, {{"yard", vec3(0.0f)}});
    const std::string alone = contents(*r.loot);
    const size_t n = r.loot->cases().size();
    r.loot->start(5, {{"yard", vec3(0.0f)}, {"keelyard", vec3(1000, 2, -500)}, {"causeway", vec3(0.0f)}, {"no_such_site", vec3(0.0f)}});
    CHECK(contents(*r.loot).rfind(alone, 0) == 0); // more sites leave the yard as it was
    CHECK(r.loot->cases().size() >= n + 3);
    for (size_t i = n; i < r.loot->cases().size(); ++i) {
        const Loot::Case& c = r.loot->cases()[i];
        CHECK(c.site == "keelyard");
        const auto& places = r.data.sites.at("keelyard").places;
        CHECK(std::any_of(places.begin(), places.end(), [&](const Spot& p) { return glm::distance(p.position + vec3(1000, 2, -500), c.spot.position) < 0.01f; }));
    }
}

TEST_CASE("cases: every place in the yard is free, on the ground, and can be opened from its front") {
    Raid r(true);
    const std::vector<Spot> places = r.data.sites.at("yard").places;
    for (size_t i = 0; i < places.size(); ++i) {
        const Spot& p = places[i];
        const quat turn = glm::angleAxis(p.yaw, math::kUp);
        INFO("place ", i, " at ", p.position.x, ", ", p.position.z);
        CHECK(r.physics.overlapBox(p.position + vec3(0, 0.42f, 0), {0.6f, 0.4f, 0.4f}, turn, kLayerWorld).empty());
        for (const vec3& corner : {vec3(0.55f, 0.5f, 0.35f), vec3(-0.55f, 0.5f, 0.35f), vec3(0.55f, 0.5f, -0.35f), vec3(-0.55f, 0.5f, -0.35f)}) {
            const RayHit ground = r.physics.raycast(Ray{p.position + turn * corner, vec3(0, -1, 0)}, 2.0f, kLayerWorld);
            REQUIRE(ground);
            CHECK(ground.distance == doctest::Approx(0.5f).epsilon(0.02));
        }
        CHECK(r.yard.footing(p.position).waterSurface < -100.0f);
        for (const vec3& b : r.yard.bandageSpots) CHECK(flat(b, p.position) > 1.2f);
        for (int a = 0; a < static_cast<int>(Area::Count); ++a) CHECK(flat(r.yard.start(static_cast<Area>(a)).position, p.position) > 2.0f);
    }
    // All of them at once.
    const vec3 start = r.yard.start(Area::Course).position;
    std::vector<vec3> open; // where something as wide as a Drover gets to from there
    for (const vec3& p : {r.yard.start(Area::Water).position, r.yard.start(Area::Pen).position, r.yard.start(Area::Arena).position, r.yard.start(Area::Heavy).position,
                          r.yard.start(Area::Show).position, r.yard.penRoute[0], r.yard.arenaRoute[0], r.yard.heavyRoute[0]})
        if (r.nav.isReachable(start, p)) open.push_back(p);
    CHECK(open.size() >= 6);
    r.data.rules.casesMin = r.data.rules.casesMax = static_cast<int>(places.size());
    r.loot->start(1, {{"yard", vec3(0.0f)}});
    r.nav.updateTiles();
    REQUIRE(r.loot->cases().size() == places.size());
    for (int i = 0; i < static_cast<int>(places.size()); ++i) {
        const Spot& p = r.loot->cases()[static_cast<size_t>(i)].spot;
        INFO("case at ", p.position.x, ", ", p.position.z);
        r.standAt(i);
        // Room for a person there, and a way to within a few steps of it even for something as wide as a Drover.
        CHECK(r.physics.overlapBox(r.in.feet + vec3(0, 0.95f, 0), {0.3f, 0.85f, 0.3f}, quat(1, 0, 0, 0), kLayerWorld).empty());
        const auto near = r.nav.nearestPoint(p.position + yawForward(p.yaw) * 1.6f, {2.5f, 1.0f, 2.5f});
        REQUIRE(near);
        CHECK(r.nav.isReachable(start, *near));
        r.in.use = r.in.useHeld = true;
        r.step();
        CHECK(r.loot->opening() == i);
        r.in.useHeld = false;
        r.step();
        CHECK(r.loot->opening() == -1);
    }
    // They close no way.
    for (const vec3& p : open) {
        INFO("to ", p.x, ", ", p.z);
        CHECK(r.nav.isReachable(start, p));
    }
}

TEST_CASE("cases: solid while they are there, and gone without a trace") {
    Raid r(true);
    const int before = r.entities();
    r.loot->start(3, {{"yard", vec3(0.0f)}});
    r.loot->place({"bolts", 3}, kField + vec3(0, 1, 0));
    r.nav.updateTiles();
    const vec3 at = r.loot->cases()[0].spot.position;
    CHECK(r.physics.raycast(Ray{at + vec3(0, 3, 0), vec3(0, -1, 0)}, 5.0f, kLayerWorld).distance == doctest::Approx(2.2f).epsilon(0.01));
    const auto on = r.nav.nearestPoint(at, {0.3f, 0.3f, 0.3f});
    CHECK((!on || flat(*on, at) > 0.4f)); // machines drive round it
    CHECK(r.entities() > before);
    r.loot.reset();
    r.world.flushDestroyed();
    r.physics.sync();
    r.nav.updateTiles();
    CHECK(r.entities() == before);
    CHECK(r.physics.raycast(Ray{at + vec3(0, 3, 0), vec3(0, -1, 0)}, 5.0f, kLayerWorld).distance == doctest::Approx(3.0f).epsilon(0.01));
    const auto free = r.nav.nearestPoint(at, {0.3f, 0.3f, 0.3f});
    REQUIRE(free);
    CHECK(flat(*free, at) < 0.05f);
}

TEST_CASE("cases: three seconds with the key held, heard from 15 m all the while") {
    Raid r;
    r.loot->start(8, {{"yard", vec3(0.0f)}});
    r.standAt(0);
    r.step();
    CHECK(r.loot->target().type == Loot::Target::Type::Case);
    CHECK(r.loot->target().index == 0);
    CHECK(r.noises.empty()); // standing by is quiet
    CHECK(r.loot->store(Loot::Where::Case, 0) == nullptr); // sealed
    r.in.use = r.in.useHeld = true;
    int steps = 0;
    while (r.loot->cases()[0].sealed && steps < 1000) {
        r.step();
        ++steps;
        if (steps == 90) CHECK(r.loot->openProgress() == doctest::Approx(0.5f).epsilon(0.02));
    }
    CHECK(static_cast<float>(steps) * kDt == doctest::Approx(3.0f).epsilon(0.006));
    CHECK(r.count(Ev::CaseStarted) == 1);
    CHECK(r.count(Ev::CaseOpened) == 1);
    CHECK(r.count(Ev::CaseStopped) == 0);
    REQUIRE(r.noises.size() == static_cast<size_t>(steps));
    for (const Noise& n : r.noises) {
        CHECK(n.radius == 15.0f);
        CHECK_FALSE(n.gunfire);
        CHECK(flat(n.position, r.loot->cases()[0].spot.position) < 0.01f);
    }
    r.step(60); // open now, whatever the key does
    CHECK(r.noises.size() == static_cast<size_t>(steps));
    CHECK(r.loot->opening() == -1);
    CHECK(r.loot->store(Loot::Where::Case, 0) != nullptr);
    CHECK(r.loot->store(Loot::Where::Case, 1) == nullptr);
    CHECK(r.loot->store(Loot::Where::Case, -1) == nullptr);
    CHECK(r.loot->store(Loot::Where::Case, 99) == nullptr);
    r.in.useHeld = false;
    r.use(); // the next press looks inside
    CHECK(r.count(Ev::CaseLooked) == 1);
    CHECK(r.count(Ev::CaseStarted) == 1);
}

TEST_CASE("cases: letting go, walking off or losing your hands starts it over") {
    Raid r;
    r.loot->start(8, {{"yard", vec3(0.0f)}});
    r.standAt(0);
    r.in.use = r.in.useHeld = true;
    r.step(170);
    REQUIRE(r.loot->opening() == 0);
    SUBCASE("letting go") { r.in.useHeld = false; }
    SUBCASE("walking off") { r.standAt(0, 2.2f); }
    SUBCASE("going down") { r.in.able = false; }
    SUBCASE("swimming") { r.in.afloat = true; }
    r.step();
    CHECK(r.loot->opening() == -1);
    CHECK(r.loot->openProgress() == 0.0f);
    CHECK(r.count(Ev::CaseStopped) == 1);
    const size_t heard = r.noises.size();
    r.in.able = true;
    r.in.afloat = false;
    r.standAt(0);
    r.in.useHeld = true;
    r.step(60); // holding on is not enough: it takes a new press
    CHECK(r.loot->opening() == -1);
    CHECK(r.noises.size() == heard);
    r.in.use = true;
    r.step(170);
    CHECK(r.loot->cases()[0].sealed);
    r.step(15);
    CHECK_FALSE(r.loot->cases()[0].sealed);
}

TEST_CASE("cases: with \"Case Keeps Progress\" it goes on where you left it") {
    Raid r;
    r.data.rules.keepProgress = true;
    r.loot->start(8, {{"yard", vec3(0.0f)}});
    r.standAt(0);
    r.in.use = r.in.useHeld = true;
    r.step(120);
    r.in.useHeld = false;
    r.step(200);
    CHECK(r.loot->cases()[0].sealed);
    r.in.use = r.in.useHeld = true;
    r.step(55);
    CHECK(r.loot->cases()[0].sealed);
    r.step(10);
    CHECK_FALSE(r.loot->cases()[0].sealed);
}

TEST_CASE("cases: taking things out, only from close by") {
    Raid r;
    r.loot->start(8, {{"yard", vec3(0.0f)}});
    r.open(0);
    Store* box = r.loot->store(Loot::Where::Case, 0);
    REQUIRE(box);
    int before = 0;
    for (const Stack& s : box->slots) before += s.count;
    REQUIRE(before > 0);
    const float kg = box->weight(r.data);
    using W = Loot::Where;
    for (int i = 0; i < static_cast<int>(box->slots.size()); ++i) r.loot->moveAny({W::Case, i}, W::Pack, 99, 0);
    CHECK(box->empty());
    CHECK(r.loot->carried() == doctest::Approx(kg));
    CHECK(r.loot->move({W::Pack, 0}, {W::Case, 5}, 1, 0) == 1); // and back in
    r.standAt(0, 2.5f);
    r.step();
    CHECK(r.loot->move({W::Case, 5}, {W::Pack, 19}, 1, 0) == 0);
    CHECK(r.loot->moveAny({W::Case, 5}, W::Pack, 1, 0) == 0);
    CHECK(r.loot->drop({W::Case, 5}, 1, 0) == 0);
    CHECK(r.loot->at({W::Case, 5}, 0).empty());
}

// --- Who hears it ------------------------------------------------------------------------------

TEST_CASE("cases: a Drover hears one being opened at 14 m and not at 16") {
    for (const float metres : {14.0f, 16.0f}) {
        Fight f;
        LootData data = shippedLoot();
        data.sites["lane"].places = {{vec3(0.0f), 0.0f}};
        data.rules.casesMin = data.rules.casesMax = 1;
        Loot loot(f.world, f.physics, f.art, data);
        loot.start(1, {{"lane", vec3(-10, 0, -35)}});
        REQUIRE(loot.cases().size() == 1);
        Robot& d = f.add(RobotKind::Drover, vec3(-10.0f + metres, 0, -35), kEast, kOpen);
        f.run(0.5f);
        REQUIRE(d.mood() == Mood::Working);
        REQUIRE(flat(d.position(), loot.cases()[0].spot.position) == doctest::Approx(metres).epsilon(0.01));
        LootInput in;
        in.feet = {-10, 0, -36}; // the Drover's own idea of the player stays far away
        in.eye = in.feet + vec3(0, 1.65f, 0);
        in.forward = glm::normalize(vec3(-10, 0.4f, -35) - in.eye);
        in.use = in.useHeld = true;
        bool heard = false;
        for (int i = 0; i < 200; ++i) {
            loot.step(in, kDt);
            in.use = false;
            f.ctx.noises.insert(f.ctx.noises.end(), loot.noises.begin(), loot.noises.end());
            loot.noises.clear();
            f.step();
            heard = heard || d.mood() == Mood::Curious;
        }
        CHECK_FALSE(loot.cases()[0].sealed);
        INFO("at ", metres, " m");
        CHECK(heard == (metres < 15.0f));
        CHECK(d.mood() != Mood::Hostile);
    }
}

TEST_CASE("sim: a noise from outside reaches the machines in the next step") {
    for (const float metres : {14.0f, 16.0f}) {
        World world;
        PhysicsWorld physics{world};
        Navigation nav{world, physics};
        Art art;
        Tuning tuning;
        Sim sim{world, physics, nav, tuning, art, 7};
        sim.start(Area::Pen);
        PlayerInput in;
        const auto step = [&] {
            sim.step(in, kDt);
            nav.step(kDt);
            physics.step(kDt);
            world.flushDestroyed();
        };
        step();
        const Robot* d = nullptr;
        for (const auto& r : sim.robots())
            if (r->kind() == RobotKind::Drover && sim.yard().pen.contains(r->position())) d = r.get();
        REQUIRE(d);
        REQUIRE(d->mood() == Mood::Working);
        sim.makeNoise({d->position() + vec3(metres, 0, 0), 15.0f, false});
        step();
        INFO("at ", metres, " m");
        CHECK((d->mood() == Mood::Curious) == (metres < 15.0f));
        CHECK(sim.lastNoise() == doctest::Approx(15.0f));
        step();
        CHECK(sim.lastNoise() < 15.0f); // once
    }
}

// --- On the ground -----------------------------------------------------------------------------

TEST_CASE("ground: pick it up, put it down, pick it up again") {
    Raid r;
    r.loot->place({"bolts", 6}, kField + vec3(0, 0.5f, -1));
    r.stand(kField, kField + vec3(0, 0, -1));
    r.step(60);
    REQUIRE(r.loot->target().type == Loot::Target::Type::Item);
    r.use();
    CHECK(r.loot->ground().empty());
    CHECK(r.count(Ev::PickedUp) == 1);
    CHECK(r.loot->carried() == doctest::Approx(6.0f));
    CHECK(r.loot->pack.bag.slots[0] == Stack{"bolts", 6});
    CHECK_FALSE(r.loot->notice.empty());
    CHECK(r.loot->drop({Loot::Where::Pack, 0}, 2, -1) == 2);
    CHECK(r.loot->pack.bag.slots[0] == Stack{"bolts", 4});
    REQUIRE(r.loot->ground().size() == 1);
    CHECK(r.lying().stack == Stack{"bolts", 2});
    r.step(90);
    CHECK(r.count(Ev::Dropped) == 1);
    const vec3 at = r.loot->position(r.lying());
    CHECK(at.z < kField.z - 0.5f); // in front of you
    CHECK(flat(at, kField) < r.data.rules.reach);
    r.use();
    CHECK(r.loot->pack.bag.slots[0] == Stack{"bolts", 6});
    CHECK(r.loot->drop({Loot::Where::Pack, 7}, 1, -1) == 0); // an empty slot
    CHECK(r.loot->ground().empty());
}

TEST_CASE("ground: what doesn't all fit stays, and you are told why") {
    Raid r;
    r.stand(kField, kField + vec3(0, 0, -1));
    Store& bag = r.loot->pack.bag;
    SUBCASE("some of it") {
        bag.add(r.data, "capacitor_bank", 7); // 42 kg
        r.loot->place({"bolts", 8}, kField + vec3(0, 0.3f, -1));
        r.step(60);
        r.use();
        CHECK(r.loot->carried() == doctest::Approx(45.0f));
        CHECK(r.lying().stack == Stack{"bolts", 5});
        CHECK(r.count(Ev::PickedUp) == 1);
        CHECK(r.loot->notice.find("3 of 8") != std::string::npos);
        r.use(); // and now it is full
        CHECK(r.lying().stack == Stack{"bolts", 5});
        CHECK(r.count(Ev::NoRoom) == 1);
        CHECK(r.loot->notice.find("heavy") != std::string::npos);
    }
    SUBCASE("no slot") {
        for (Stack& s : bag.slots) s = {"weapon_drawing", 1};
        r.loot->place({"medicine", 1}, kField + vec3(0, 0.3f, -1));
        r.step(60);
        r.use();
        CHECK(r.count(Ev::NoRoom) == 1);
        CHECK(r.loot->notice.find("slot") != std::string::npos);
        CHECK(r.loot->ground().size() == 1);
    }
    SUBCASE("weight that doesn't limit") {
        r.data.rules.weightIsLimit = false;
        bag.add(r.data, "capacitor_bank", 7);
        r.loot->place({"capacitor_bank", 1}, kField + vec3(0, 0.3f, -1));
        r.step(60);
        r.use();
        CHECK(r.loot->carried() == doctest::Approx(48.0f));
    }
}

TEST_CASE("ground: the one you look at, within reach, with your hands free") {
    Raid r;
    r.loot->place({"bolts", 1}, kField + vec3(-0.8f, 0.3f, -1));
    r.loot->place({"medicine", 1}, kField + vec3(0.8f, 0.3f, -1));
    r.stand(kField, kField + vec3(-0.8f, 0, -1));
    r.step(60);
    CHECK(r.loot->target().index == 0);
    r.stand(kField, kField + vec3(0.8f, 0, -1));
    r.step();
    CHECK(r.loot->target().index == 1);
    r.in.able = false;
    r.use();
    CHECK(r.loot->ground().size() == 2);
    CHECK(r.loot->target().type == Loot::Target::Type::None);
    r.in.able = true;
    r.stand(kField, kField + vec3(0, 1.65f, 5)); // looking the other way
    r.step();
    CHECK(r.loot->target().type == Loot::Target::Type::None);
    r.stand(kField + vec3(0, 0, 2), kField + vec3(0.8f, 0, -1)); // 3 m off
    r.step();
    CHECK(r.loot->target().type == Loot::Target::Type::None);
}

TEST_CASE("ground: swimming leaves a hand for things, none for cases") {
    Raid r;
    r.loot->start(8, {{"yard", vec3(0.0f)}});
    r.standAt(0);
    r.in.afloat = true;
    r.step();
    CHECK(r.loot->target().type == Loot::Target::Type::None);
    r.loot->place({"bolts", 2}, kField + vec3(0, 0.3f, -1));
    r.stand(kField, kField + vec3(0, 0, -1));
    r.step(60);
    r.use();
    CHECK(r.loot->ground().empty());
    CHECK(r.loot->carried() == doctest::Approx(2.0f));
}

TEST_CASE("sorting: a refusal gives the reason that holds") {
    Raid r;
    using W = Loot::Where;
    Store &bag = r.loot->pack.bag, &pouch = r.loot->pack.pouch;
    const auto why = [&](Loot::Slot from, Loot::Slot to, int count) {
        r.loot->notice.clear();
        CHECK(r.loot->move(from, to, count, -1) == 0);
        return r.loot->notice;
    };
    bag.slots[1] = {"tools", 1};
    bag.slots[2] = {"bolts", 10};
    bag.slots[3] = {"bolts", 4};
    pouch.slots[0] = {"medicine", 5};
    CHECK(why({W::Pouch, 0}, {W::Pack, 1}, 5) == "Too big for the dry pouch: Tools");
    CHECK(why({W::Pack, 1}, {W::Pouch, 1}, 1) == "Too big for the dry pouch: Tools");
    CHECK(why({W::Pouch, 0}, {W::Pack, 1}, 2) == "That slot is taken");
    CHECK(why({W::Pack, 3}, {W::Pack, 2}, 4) == "That stack is full");
    CHECK(why({W::Pack, 3}, {W::Pouch, 0}, 4) == "These two can't change places"); // four bolts are 4 kg
    bag.slots[4] = {"capacitor_bank", 1};
    bag.slots[5] = {"capacitor_bank", 1};
    bag.slots[6] = {"capacitor_bank", 1};
    bag.slots[7] = {"power_cell", 2};
    bag.slots[8] = {"wheel_motor", 1}; // 43 kg
    bag.slots[9] = {"tools", 1};       // 45
    CHECK(why({W::Pouch, 0}, {W::Pack, 10}, 5) == "Too heavy for the pack: Medicine");
}

TEST_CASE("ground: nothing is reached through a wall") {
    Raid r;
    // The pen's west wall runs from x -52.4 to -52. Room on both sides.
    const vec3 inside(-51.55f, 0, -10), outside(-52.75f, 0, -10);
    r.loot->place({"bolts", 1}, outside + vec3(0, 0.3f, 0));
    r.stand(inside, outside);
    r.step(60);
    REQUIRE(flat(r.loot->position(r.lying()), inside) < r.data.rules.reach);
    CHECK(r.loot->target().type == Loot::Target::Type::None);
    r.stand(outside + vec3(-0.8f, 0, 0), outside); // from its own side
    r.step();
    CHECK(r.loot->target().type == Loot::Target::Type::Item);

    r.data.sites["wall"].places = {{vec3(0.0f), 0.5f * math::kPi}};
    r.data.rules.casesMin = r.data.rules.casesMax = 1;
    r.loot->start(1, {{"wall", vec3(-52.85f, 0, -10)}});
    r.stand(inside, r.loot->cases()[0].spot.position + vec3(0, 0.4f, 0));
    r.use();
    CHECK(r.loot->nearCase(0));
    CHECK(r.loot->opening() == -1);
}

TEST_CASE("ground: whatever you drop, wherever you stand, lands on your side of the wall and lies still") {
    Raid r;
    int n = 0;
    for (const ItemDef& d : r.data.items) {
        for (const float gap : {0.36f, 0.6f, 0.95f}) { // from your middle to the wall
            r.loot->start(1, {});
            r.loot->pack.lose();
            // A full stack, as big as it comes.
            REQUIRE(r.loot->pack.bag.add(r.data, d.id, d.stack) == d.stack);
            const vec3 feet(-52.0f + gap, 0, -10);
            r.stand(feet, feet + vec3(-1, 0.8f, ++n % 3 == 0 ? 0.6f : 0.0f));
            r.step();
            REQUIRE(r.loot->drop({Loot::Where::Pack, 0}, d.stack, -1) == d.stack);
            r.step(150);
            const vec3 a = r.loot->position(r.lying());
            r.step(60);
            const vec3 b = r.loot->position(r.lying());
            INFO(d.id, " dropped ", gap, " m from the wall lies at ", b.x, ", ", b.y, ", ", b.z);
            CHECK(b.x > -52.0f);
            CHECK(b.y > 0.0f);
            CHECK(b.y < 0.6f);
            CHECK(glm::distance(a, b) < 0.03f);
            CHECK(glm::distance(b, feet) < 1.9f); // you can pick it up again
        }
    }
}

TEST_CASE("ground: thrown hard at the floor nothing slips through, and what leaves the world comes back") {
    Raid r;
    for (int i = 0; i < 12; ++i) r.loot->place({"ledger_page", 1}, kField + vec3(static_cast<float>(i) * 0.7f, 2.0f, 0), vec3(0, -60, 0));
    r.step(120);
    for (const Loot::Item& i : r.loot->ground()) CHECK(r.loot->position(i).y > 0.0f);
    r.loot->start(1, {});
    r.loot->place({"bolts", 1}, vec3(200, 1, 0)); // beside the map
    float lowest = 0.0f;
    bool back = false;
    for (int i = 0; i < 400; ++i) {
        r.step();
        const float y = r.loot->position(r.lying()).y;
        back = back || (lowest < -25.0f && y > 0.0f);
        lowest = std::min(lowest, y);
    }
    CHECK(back);
    CHECK(lowest > -32.0f);
}

// --- Broken machines ---------------------------------------------------------------------------

TEST_CASE("machines: each pays out once, and the same for the same seed") {
    Raid a, b;
    a.loot->start(77, {});
    b.loot->start(77, {});
    const auto broken = [](const std::string& kind, int i) { return BrokenMachine{kind, kind + std::to_string(i), kField + vec3(static_cast<float>(i), 0, 0)}; };
    std::map<std::string, int> found;
    int stacks = 0;
    for (int i = 0; i < 20; ++i) stacks += a.loot->machineBroke(broken("drover", i));
    CHECK(static_cast<int>(a.loot->ground().size()) == stacks);
    for (int i = 0; i < 20; ++i) CHECK(a.loot->machineBroke(broken("drover", i)) == 0);
    CHECK(static_cast<int>(a.loot->ground().size()) == stacks);
    for (const Loot::Item& i : a.loot->ground()) {
        ++found[i.stack.item];
        const ItemDef* d = a.data.find(i.stack.item);
        CHECK(i.stack.count >= d->foundMin);
        CHECK(i.stack.count <= d->foundMax);
    }
    CHECK(found["shell_plate"] == 20); // always
    CHECK(found["wheel_motor"] > 8);
    CHECK(found["wheel_motor"] < 20);
    CHECK(found["gun_barrels"] > 3);
    CHECK(found["gun_barrels"] < 17);
    CHECK(found.size() == 3);

    // In whatever order they break.
    for (int i = 19; i >= 0; --i) b.loot->machineBroke(broken("drover", i));
    std::multiset<std::string> x, y;
    for (const Loot::Item& i : a.loot->ground()) x.insert(i.stack.item + std::to_string(i.stack.count) + " " + std::to_string(i.from.x));
    for (const Loot::Item& i : b.loot->ground()) y.insert(i.stack.item + std::to_string(i.stack.count) + " " + std::to_string(i.from.x));
    CHECK(x == y);

    CHECK(a.loot->machineBroke({"toaster", "toaster1", kField}) == 0);
    for (const char* kind : {"lark", "picker", "locker", "bulwark", "gantry"}) {
        int most = 0;
        for (int i = 0; i < 8; ++i) most = std::max(most, a.loot->machineBroke(broken(kind, i)));
        INFO(kind);
        CHECK(most > 0);
    }
    a.loot->start(78, {}); // a new raid: they are whole again
    CHECK(a.loot->machineBroke(broken("drover", 0)) > 0);
}

TEST_CASE("machines: what falls out by a wall stays on this side of it, within reach") {
    Raid r;
    for (int i = 0; i < 30; ++i) r.loot->machineBroke({"drover", std::to_string(i), vec3(-51.0f, 0, -21.0f + 0.65f * static_cast<float>(i))});
    r.step(240);
    REQUIRE(r.loot->ground().size() > 40);
    for (const Loot::Item& i : r.loot->ground()) {
        const vec3 p = r.loot->position(i);
        INFO(i.stack.item, " at ", p.x, ", ", p.y, ", ", p.z);
        CHECK(p.x > -52.0f);
        CHECK(p.y > 0.0f);
        CHECK(p.y < 1.7f);
    }
}

// --- The lost pack and saving ------------------------------------------------------------------

TEST_CASE("the lost pack: a bag you can take everything back out of") {
    Raid r;
    r.loot->pack.bag.add(r.data, "bolts", 12);
    r.loot->pack.bag.add(r.data, "wheel_motor", 1);
    r.loot->pack.pouch.add(r.data, "medicine", 2);
    const std::vector<Stack> gone = r.loot->pack.lose();
    CHECK(r.loot->carried() == doctest::Approx(0.4f));
    const int bag = r.loot->leaveBag("Your pack", {kField, 0.0f}, gone);
    CHECK(r.loot->cases()[static_cast<size_t>(bag)].bag);
    CHECK_FALSE(r.loot->cases()[static_cast<size_t>(bag)].sealed);
    r.stand(kField + vec3(0, 0, 1), kField + vec3(0, 0.2f, 0));
    r.use();
    CHECK(r.count(Ev::CaseLooked) == 1);
    CHECK(r.noises.empty()); // it isn't locked
    for (int i = 0; i < 3; ++i) CHECK(r.loot->moveAny({Loot::Where::Case, i}, Loot::Where::Pack, 99, bag) == gone[static_cast<size_t>(i)].count);
    CHECK(r.loot->carried() == doctest::Approx(15.4f));
    // One with more in it than a case has slots.
    const std::vector<Stack> much(20, Stack{"weapon_drawing", 1});
    const int big = r.loot->leaveBag("Your pack", {kField + vec3(5, 0, 0), 0.0f}, much);
    CHECK(r.loot->cases()[static_cast<size_t>(big)].holds.slots == much);
}

namespace {
// A raid in the middle: something in every place things can be.
void play(Raid& r) {
    r.loot->start(0xfedcba9876543210ull, {{"yard", vec3(0.0f)}});
    r.open(1);
    for (int i = 0; i < 2; ++i) r.loot->moveAny({Loot::Where::Case, i}, Loot::Where::Pack, 99, 1);
    r.loot->pack.pouch.add(r.data, "medicine", 4);
    r.loot->pack.bag.slots[17] = {"bolts", 9};
    r.loot->drop({Loot::Where::Pack, 17}, 4, -1);
    r.loot->machineBroke({"drover", "drover/3", kField});
    r.loot->leaveBag("Your pack", {kField + vec3(6, 0, 0), 1.0f}, {{"tools", 2}, {"books", 1}});
    r.step(40); // some of it still in the air
}
} // namespace

TEST_CASE("saving: written out, read back in another world, and nothing is different") {
    Raid a;
    play(a);
    const std::string text = a.loot->save().dump();
    Raid b(true);
    b.loot->start(5, {{"yard", vec3(0.0f)}}); // whatever was there goes
    b.loot->place({"tools", 1}, kField);
    std::string error;
    const bool ok = b.loot->load(Json::parse(text), &error);
    REQUIRE_MESSAGE(ok, error);
    b.world.flushDestroyed();
    CHECK(b.loot->save().dump() == text);
    CHECK(b.loot->seed() == 0xfedcba9876543210ull);
    CHECK(b.loot->carried() == a.loot->carried());
    CHECK(b.loot->cases().size() == a.loot->cases().size());
    CHECK(b.loot->ground().size() == a.loot->ground().size());
    CHECK(b.loot->machineBroke({"drover", "drover/3", kField}) == 0); // already emptied
    // And it goes on: settle, reach into the open case, open another.
    b.step(200);
    for (const Loot::Item& i : b.loot->ground()) CHECK(b.loot->position(i).y > 0.0f);
    b.standAt(1);
    b.step();
    CHECK(b.loot->store(Loot::Where::Case, 1) != nullptr);
    b.open(0);
    // The next machine gives the same in both.
    const size_t na = a.loot->ground().size(), nb = b.loot->ground().size();
    CHECK(a.loot->machineBroke({"bulwark", "bulwark/1", kField}) == b.loot->machineBroke({"bulwark", "bulwark/1", kField}));
    for (size_t i = 0; na + i < a.loot->ground().size(); ++i) CHECK(a.loot->ground()[na + i].stack == b.loot->ground()[nb + i].stack);
}

TEST_CASE("saving: a half-opened case starts over") {
    Raid a, b;
    a.loot->start(8, {{"yard", vec3(0.0f)}});
    a.standAt(0);
    a.in.use = a.in.useHeld = true;
    a.step(100);
    REQUIRE(b.loot->load(a.loot->save()));
    CHECK(b.loot->opening() == -1);
    CHECK(b.loot->cases()[0].sealed);
    CHECK(b.loot->cases()[0].progress == 0.0f);
    REQUIRE(a.loot->load(a.loot->save())); // over itself, while it is being opened
    CHECK(a.loot->opening() == -1);
    a.step(5);
}

TEST_CASE("saving: a broken save says why and changes nothing") {
    Raid a, b;
    play(a);
    const Json good = a.loot->save();
    b.loot->start(5, {{"yard", vec3(0.0f)}});
    b.loot->pack.bag.add(b.data, "tools", 2);
    b.loot->place({"bolts", 2}, kField + vec3(0, 1, 0));
    const std::string before = b.loot->save().dump();
    using Break = std::function<void(Json&)>;
    const std::pair<const char*, Break> breaks[] = {
        {"nothing", [](Json& j) { j = Json(); }},
        {"a list", [](Json& j) { j = Json::array(); }},
        {"later version", [](Json& j) { j["version"] = 3; }},
        {"no such version", [](Json& j) { j["version"] = 0; }},
        {"no kit", [](Json& j) { j.erase("kit"); }},
        {"worn", [](Json& j) { j["worn"] = "yes"; }},
        {"no version", [](Json& j) { j.erase("version"); }},
        {"no seed", [](Json& j) { j.erase("seed"); }},
        {"no pack", [](Json& j) { j.erase("pack"); }},
        {"pack", [](Json& j) { j["pack"] = "full"; }},
        {"slot", [](Json& j) { j["pack"][0]["slot"] = -1; }},
        {"far slot", [](Json& j) { j["pack"][0]["slot"] = 100000000; }},
        {"count", [](Json& j) { j["pack"][0]["count"] = 0; }},
        {"pouch count", [](Json& j) { j["pouch"][0]["count"] = -5; }},
        {"same slot", [](Json& j) { j["pack"].push_back(j["pack"][0]); }},
        {"machines", [](Json& j) { j["machines"] = {1, 2}; }},
        {"ground place", [](Json& j) { j["ground"][0]["at"] = {1, 2}; }},
        {"ground turn", [](Json& j) { j["ground"][0]["turn"] = {0, 0, 0, 0}; }},
        {"ground count", [](Json& j) { j["ground"][0]["count"] = 0; }},
        {"ground null", [](Json& j) { j["ground"][0]["at"][1] = nullptr; }},
        {"ground beyond numbers", [](Json& j) { j["ground"][0]["at"][0] = 1e39; }},
        {"case turned beyond numbers", [](Json& j) { j["cases"][0]["yaw"] = 1e39; }},
        {"case size", [](Json& j) { j["cases"][0]["size"] = -1; }},
        {"case sealed", [](Json& j) { j["cases"][0]["sealed"] = "yes"; }},
        {"last case", [](Json& j) { j["cases"].back().erase("holds"); }},
    };
    for (const auto& [what, spoil] : breaks) {
        Json j = good;
        spoil(j);
        std::string error;
        INFO(what);
        CHECK_FALSE(b.loot->load(j, &error));
        CHECK_FALSE(error.empty());
        CHECK(b.loot->save().dump() == before);
    }
    CHECK_FALSE(b.loot->load(Json()));
    CHECK(b.loot->load(good));
}

TEST_CASE("saving: things that no longer exist are left out, the rest is kept") {
    Raid a, b;
    a.loot->start(8, {{"yard", vec3(0.0f)}});
    a.loot->pack.bag.slots[2] = {"tools", 1};
    a.loot->pack.bag.slots[3] = {"bolts", 3};
    a.loot->pack.pouch.slots[0] = {"medicine", 1};
    a.loot->place({"bolts", 1}, kField + vec3(0, 1, 0));
    a.loot->place({"tools", 1}, kField + vec3(2, 1, 0));
    Json j = a.loot->save();
    j["pack"][0]["item"] = j["pouch"][0]["item"] = j["ground"][1]["item"] = "old_thing";
    REQUIRE(b.loot->load(j));
    CHECK(b.loot->pack.bag.slots[2].empty());
    CHECK(b.loot->pack.bag.slots[3] == Stack{"bolts", 3});
    CHECK(b.loot->pack.pouch.empty());
    REQUIRE(b.loot->ground().size() == 1);
    CHECK(b.lying().stack.item == "bolts");
    CHECK(b.loot->cases().size() == a.loot->cases().size());
}

// --- Weight ------------------------------------------------------------------------------------

namespace {
struct Walker {
    World world;
    PhysicsWorld physics{world};
    MovementTuning t;
    std::unique_ptr<PlayerMotor> motor;
    Footing footing;
    PlayerInput in;

    Walker() {
        const Entity e = world.create(Transform{{0, -0.5f, 0}, quat(1, 0, 0, 0), {400, 1, 400}});
        world.add<RigidBody>(e, RigidBody::fixed());
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
        physics.sync();
        motor = std::make_unique<PlayerMotor>(physics, vec3(0.0f), world.create("Player"), t);
        run(20);
        in.move = {0, 1};
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            motor->step(in, footing, 0.0f, false, kDt);
            physics.step(kDt);
            in.jumpPressed = in.crouchPressed = in.rollPressed = false;
        }
    }
    // Speed after a second and a half with this much on your back in all.
    float speed(float kg, bool sprint) {
        motor->setLoad(kg - t.carried);
        in.sprint = sprint;
        run(90);
        return motor->horizontalSpeed();
    }
};
} // namespace

TEST_CASE("weight: nothing changes until someone sets a load") {
    Walker a, b;
    CHECK(a.motor->carried() == a.t.carried);
    CHECK(a.motor->loadFactor() == 1.0f);
    b.motor->setLoad(0.0f);
    for (int i = 0; i < 300; ++i) {
        for (Walker* w : {&a, &b}) {
            w->in.sprint = i > 60;
            w->in.jumpPressed = i == 100;
            w->in.crouchPressed = i == 200;
            w->run(1);
        }
        REQUIRE(a.motor->feet() == b.motor->feet());
        REQUIRE(a.motor->stamina() == b.motor->stamina());
    }
}

TEST_CASE("weight: slower from 15 kg, no slide past 30, walking only past 45") {
    Walker w;
    CHECK(w.speed(8.0f, false) == doctest::Approx(4.4f).epsilon(0.01));
    CHECK(w.speed(15.0f, false) == doctest::Approx(4.4f).epsilon(0.01));
    CHECK(w.speed(22.5f, false) == doctest::Approx(4.4f * 0.94f).epsilon(0.01));
    CHECK(w.speed(30.0f, false) == doctest::Approx(4.4f * 0.88f).epsilon(0.01));
    CHECK(w.speed(45.0f, false) == doctest::Approx(4.4f * 0.88f).epsilon(0.01));
    CHECK(w.speed(60.0f, false) == doctest::Approx(4.4f * 0.88f).epsilon(0.01));
    CHECK(w.speed(15.0f, true) == doctest::Approx(6.6f).epsilon(0.01));
    const float full = w.speed(30.0f, true), heavy = w.speed(31.0f, true);
    CHECK(full == doctest::Approx(6.6f * 0.88f).epsilon(0.01));
    CHECK(heavy <= 5.4f + 0.01f);
    CHECK(heavy > 4.4f * 0.88f + 0.3f); // still a sprint
    CHECK(w.motor->sprinting());
    w.speed(45.1f, true);
    CHECK_FALSE(w.motor->sprinting());
    w.in.rollPressed = true;
    w.run(3);
    CHECK(w.motor->state() != MoveState::Roll);
    // Sliding: at 30 kg yes, at 31 no.
    for (const float kg : {30.0f, 31.0f}) {
        Walker s;
        s.speed(kg, true);
        s.in.crouchPressed = true;
        s.run(3);
        INFO(kg, " kg");
        CHECK((s.motor->state() == MoveState::Slide) == (kg <= 30.0f));
    }
    // Put it down and you are as quick as before.
    Walker q;
    q.speed(50.0f, true);
    CHECK(q.speed(8.0f, true) == doctest::Approx(6.6f).epsilon(0.01));
}

TEST_CASE("weight: swimming loses 0.2 m/s for every 10 kg past 15") {
    for (const float kg : {8.0f, 15.0f, 25.0f, 45.0f}) {
        Walker w;
        w.footing.waterSurface = 2.5f;
        w.speed(kg, false);
        w.run(200);
        INFO(kg, " kg");
        REQUIRE(w.motor->state() == MoveState::Swim);
        CHECK(w.motor->horizontalSpeed() == doctest::Approx(1.8f - 0.02f * std::max(kg - 15.0f, 0.0f)).epsilon(0.03));
    }
}

} // namespace wl
