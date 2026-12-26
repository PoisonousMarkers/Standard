// Mobility, Tech and Combat: the file, earning steps, the save, what each gain does in a real raid, the marks, and the page.
#include "Ears.h"
#include "GunMods.h"
#include "SkillScreen.h"
#include "TownFiles.h"
#include "YardWorld.h"
#include "RaidGame.h"

using namespace wl;

namespace {
const SkillData& shipped() {
    static const SkillData d = [] {
        SkillData s;
        std::string error;
        REQUIRE_MESSAGE(parseSkills(s, dataText("skills.json"), &error), error);
        return s;
    }();
    return d;
}
const LootData& loot() {
    static const LootData d = shippedLoot();
    return d;
}
Skills all(int step) {
    Skills s(shipped());
    for (const Skill k : {Skill::Mobility, Skill::Tech, Skill::Combat}) s.set(k, step);
    return s;
}
std::string changed(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}
Tuning blinded() {
    Tuning t;
    RobotTuning& r = t.robots;
    r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
    return t;
}
// A raid on the grey ground with these skills, and machines that see nobody.
struct Out {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art; // nothing is drawn
    Tuning tuning = blinded();
    RaidRules rules;
    RaidGame game;
    PlayerInput in;
    RaidUse use;

    explicit Out(const Skills& s, bool begin = true) : game(world, physics, nav, tuning, rules, loot(), art) {
        game.help.skills = s.effects();
        game.help.practice = s.data().rules;
        RaidProfile p;
        if (begin) game.begin(p, RaidGame::Kit::Free, 5);
    }
    void step() {
        game.step(in, use, kDt);
        physics.step(kDt);
        in.jumpPressed = in.reloadPressed = in.healPressed = false;
        use.pressed = false;
        game.events.clear();
        game.sim().fx.clear();
        game.loot().events.clear();
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds && game.running(); t += kDt) step();
    }
    int done(Deed d) const { return game.work().deeds()[static_cast<size_t>(d)]; }
    const Robot& machine(RobotKind k) const {
        for (const auto& r : game.sim().robots())
            if (r->kind() == k) return *r;
        FAIL("no such machine");
        return *game.sim().robots().front();
    }
    void stand(const vec3& at) {
        game.sim().motor().teleport(at + vec3(0, 0.2f, 0));
        run(0.4f);
    }
};
} // namespace

// --- The file -----------------------------------------------------------------------------------

TEST_CASE("skills: the shipped file has three times eight steps, and every one gives something") {
    const SkillData& d = shipped();
    REQUIRE(d.ready());
    for (size_t s = 0; s < kSkills; ++s) {
        CHECK(d.lines[s].steps.size() == 8);
        // A step that lets you do something new half way and at the end; the rest are better numbers.
        CHECK_FALSE(d.lines[s].steps[3].fresh.empty());
        CHECK_FALSE(d.lines[s].steps[7].fresh.empty());
        SkillEffects was;
        for (int n = 1; n <= kSkillSteps; ++n) {
            Skills one(d);
            one.set(static_cast<Skill>(s), n);
            CHECK_FALSE(one.effects() == was);
            was = one.effects();
        }
    }
    for (size_t i = 1; i < d.needs.size(); ++i) CHECK(d.needs[i] > d.needs[i - 1]);
    // Every gain there is has a step that gives it.
    for (const SkillGain& g : skillGains()) CHECK_MESSAGE(all(8).effects().*g.value != SkillEffects{}.*g.value, g.key);
}
TEST_CASE("skills: no sound is said to carry further than it does") {
    const Json sounds = Json::parse(dataText("../audio/sounds.json"))["sounds"];
    const SkillRules& r = shipped().rules;
    for (const auto& [kind, loop] : {std::pair{RobotKind::Lark, "lark_fly"}, {RobotKind::Picker, "picker_run"}, {RobotKind::Drover, "drover_drive"}, {RobotKind::Locker, "locker_drive"}, {RobotKind::Bulwark, "bulwark_drive"}, {RobotKind::Gantry, "gantry_idle"}})
        CHECK(soundCarries(r, kind) <= sounds[loop]["farthest"].get<float>());
    for (const RobotKind k : {RobotKind::Skua, RobotKind::Rookery, RobotKind::Lurcher, RobotKind::Mantlet, RobotKind::Bailiff, RobotKind::Heron, RobotKind::Gannet, RobotKind::Urchin, RobotKind::Conger}) {
        CAPTURE(robotName(k)); // ears know the second set too
        CHECK(soundCarries(r, k) > 0.0f);
    }
    CHECK(heavyMachine(RobotKind::Mantlet));
    CHECK_FALSE(heavyMachine(RobotKind::Lurcher));
}
TEST_CASE("skills: a file with a mistake is refused as a whole, and says where") {
    const std::string good = dataText("skills.json");
    const auto refused = [&](const std::string& from, const std::string& to, const char* says) {
        SkillData d = shipped();
        std::string error;
        CHECK_FALSE(parseSkills(d, changed(good, from, to), &error));
        CHECK_MESSAGE(error.find(says) != std::string::npos, error);
        CHECK(d.lines[0].steps.size() == 8); // as it was
    };
    refused("\"sprint cost\": 0.85", "\"sprnt cost\": 0.85", "step 1 of \"mobility\"");
    refused("\"sprint cost\": 0.85", "\"reload time\": 0.85", "another skill");
    refused("\"sprint cost\": 0.85", "\"sprint cost\": 1.5", "from 0 to 1");
    refused("\"sprint cost\": 0.7}", "\"sprint cost\": 0.9}", "no better");
    refused("\"swim\":    {", "\"swimming\":    {", "nobody counts");
    refused("\"most steps in a raid\": 1", "\"most steps in a raid\": 0", "whole number");
    refused("[12, 24,", "[12,", "8 numbers");
    refused("\"picker\": 28", "\"picker\": -1", "picker");
    refused("{", "", "not applied");
}

// --- Earning ------------------------------------------------------------------------------------

TEST_CASE("skills: a raid brings points for what was done, up to a limit, and one step at most") {
    Skills s(shipped());
    Deeds d{};
    d[static_cast<size_t>(Deed::Site)] = 4;
    CHECK(s.earn(d, false).line(Skill::Mobility).points == doctest::Approx(8));
    CHECK(s.step(Skill::Mobility) == 0);
    CHECK(s.points(Skill::Mobility) == doctest::Approx(8));
    CHECK(s.points(Skill::Combat) == 0.0f);
    s.earn(d, true); // got out: a quarter more
    CHECK(s.step(Skill::Mobility) == 1);
    CHECK(s.points(Skill::Mobility) == doctest::Approx(8 + 10 - 12));
    CHECK(s.last().line(Skill::Mobility).before == 0);
    CHECK(s.last().line(Skill::Mobility).after == 1);

    Skills busy(shipped());
    d.fill(1000);
    busy.earn(d, true);
    for (const Skill k : {Skill::Mobility, Skill::Tech, Skill::Combat}) {
        CHECK(busy.step(k) == 1);
        CHECK(busy.points(k) >= busy.needed(k)); // nothing is lost: the next raid brings the next step
    }
    CHECK(busy.last().line(Skill::Mobility).held);
    busy.earn({}, false);
    CHECK(busy.step(Skill::Mobility) == 2);
    // None of the three can be earned much faster than the others.
    const auto most = [&](Skill k) { return busy.last().line(k).points; };
    busy.earn(d, true);
    for (const Skill k : {Skill::Tech, Skill::Combat}) CHECK(most(k) == doctest::Approx(most(Skill::Mobility)).epsilon(0.2));
    CHECK(busy.last().done[static_cast<size_t>(Deed::Site)] == shipped().rules.deeds[static_cast<size_t>(Deed::Site)].most);
}
TEST_CASE("skills: nothing is ever taken away, and the last step is the end") {
    Skills s(shipped());
    Deeds d{};
    d[static_cast<size_t>(Deed::Search)] = 12;
    int was = 0, raids = 0;
    for (; raids < 500 && s.step(Skill::Tech) < kSkillSteps; ++raids) {
        s.earn(d, false);
        CHECK(s.step(Skill::Tech) >= was);
        was = s.step(Skill::Tech);
    }
    CHECK(raids < 500);
    CHECK(s.needed(Skill::Tech) == 0.0f);
    CHECK(s.share(Skill::Tech) == 1.0f);
    s.earn(d, true);
    CHECK(s.step(Skill::Tech) == kSkillSteps);
    s.earn({}, false);
    CHECK(s.step(Skill::Tech) == kSkillSteps);
}
TEST_CASE("skills: about fifty good raids for all of it, and the first step with the first") {
    Skills s(shipped());
    int raids = 0;
    while (s.step(Skill::Tech) < kSkillSteps && raids < 200) {
        s.earn({3, 2, 1, 0, 1, 6, 1, 2, 1, 2, 1, 3, 1}, true);
        if (++raids == 1) CHECK(s.step(Skill::Tech) == 1);
    }
    CHECK(raids >= 40);
    CHECK(raids <= 75);
}
TEST_CASE("skills: saved and read again, and what is damaged is refused") {
    Skills s(shipped());
    s.set(Skill::Tech, 4, 33.5f);
    s.earn({4, 1, 1, 0, 2, 9, 2, 4, 1, 3, 1, 3, 0}, true);
    const Json j = Json::parse(s.save().dump());
    Skills t(shipped());
    REQUIRE(t.load(j));
    CHECK(t.save() == s.save());
    CHECK(t.last().line(Skill::Mobility).points == s.last().line(Skill::Mobility).points);
    for (const auto& [where, to] : {std::pair<const char*, Json>{"/mobility/step", 9}, {"/mobility/step", 1.5}, {"/tech/points", -1}, {"/combat", nullptr}, {"/last/done", 3}, {"/last/mobility/after", "two"}}) {
        Json bad = j;
        bad[Json::json_pointer(where)] = to;
        std::string error;
        CHECK_FALSE(t.load(bad, &error));
        CHECK(error == "the skills are damaged");
        CHECK(t.save() == s.save());
    }
    REQUIRE(t.load(Json())); // a new game, or a file from before there were skills
    CHECK(t.step(Skill::Tech) == 0);
    CHECK_FALSE(t.last().any);
}

TEST_CASE("skills: a file from Legs, Hands and Ears goes on as Mobility, Combat and Tech") {
    Skills s(shipped());
    const Json was = Json::parse(R"({"legs": {"step": 3, "points": 12.5}, "hands": {"step": 5, "points": 1}, "ears": {"step": 2, "points": 0},
        "last": {"out": true, "done": {"site": 3, "reload": 2}, "legs": {"points": 7.5, "before": 2, "after": 3, "held": false},
                 "hands": {"points": 2.5, "before": 5, "after": 5, "held": false}, "ears": {"points": 0, "before": 2, "after": 2, "held": false}}})");
    REQUIRE(s.load(was));
    CHECK(s.step(Skill::Mobility) == 3);
    CHECK(s.points(Skill::Mobility) == 12.5f);
    CHECK(s.step(Skill::Combat) == 5);
    CHECK(s.step(Skill::Tech) == 2);
    CHECK_FALSE(s.last().any); // other deeds earned it
    CHECK(s.save().contains("mobility"));
    CHECK_FALSE(s.save().contains("legs"));
    Json bad = was;
    bad.erase("ears");
    CHECK_FALSE(s.load(bad));
    CHECK(s.step(Skill::Combat) == 5);
}

// --- What they change -----------------------------------------------------------------------------

TEST_CASE("skills: without any, a raid is as it was") {
    Tuning t = blinded();
    const auto text = [](Tuning& x) { return writeTuning(x, "movement") + writeTuning(x, "weapons"); };
    const std::string before = text(t);
    Skills(shipped()).effects().on(t);
    CHECK(text(t) == before);
    CHECK(t.reload.practice == 1.0f);
    CHECK_FALSE(t.move.freeClimb);
    CHECK_FALSE(t.health.bandageAtJog);
}
TEST_CASE("skills: longer sprints, and a climb when you are out of breath") {
    const auto breath = [](int step) { // s of sprinting until you can't
        YardWorld y;
        Skills s(shipped());
        s.set(Skill::Mobility, step);
        s.effects().on(y.tuning);
        y.place({0, 0, 0});
        y.motor->setStamina(100.0f);
        y.in.move = {0, 1}, y.in.sprint = true;
        int n = 0, sprinted = 0;
        for (; n < 1800 && !y.motor->exhausted(); ++n) {
            if (n % 60 == 0) y.motor->body().setFeet({0, 0.02f, 0}); // the yard is not that long
            y.stepPlayer();
            sprinted += y.motor->sprinting();
        }
        return static_cast<float>(sprinted) * kDt;
    };
    const float none = breath(0), first = breath(1), sixth = breath(6);
    CHECK(none == doctest::Approx(10).epsilon(0.1));
    CHECK(first == doctest::Approx(none / 0.85f).epsilon(0.08));
    CHECK(sixth == doctest::Approx(none / 0.7f).epsilon(0.08));
}
TEST_CASE("skills: you open, search and reload faster, and a magazine that is in counts") {
    const auto opening = [](int step) {
        Out o(all(step));
        const auto& cases = o.game.loot().cases();
        const Spot& s = cases.front().spot;
        const vec3 front = glm::angleAxis(s.yaw, math::kUp) * vec3(0, 0, -1);
        o.stand(s.position + front * 1.2f);
        o.game.sim().setLook(std::atan2(front.x, front.z), -0.5f);
        o.run(0.1f);
        o.use.pressed = true;
        int n = 0;
        for (; n < 300 && cases.front().sealed; ++n) o.step();
        return static_cast<float>(n) * kDt;
    };
    const float slow = opening(0), quick = opening(5);
    CHECK(slow == doctest::Approx(1.0f).epsilon(0.06));
    CHECK(quick == doctest::Approx(0.7f).epsilon(0.06));

    const auto reload = [](int step) {
        Tuning t;
        all(step).effects().on(t);
        GunRack rack(t);
        PlayerInput in;
        in.firePressed = in.fireHeld = true;
        rack.step(in, {}, kDt);
        in = {};
        for (int i = 0; i < 20; ++i) rack.step(in, {}, kDt);
        in.reloadPressed = true;
        int n = 0;
        for (; n < 400; ++n) {
            const bool done = rack.step(in, {}, kDt).reloadDone;
            in = {};
            if (done) break;
        }
        return static_cast<float>(n + 1) * kDt;
    };
    CHECK(reload(0) == doctest::Approx(2.2f).epsilon(0.02));
    CHECK(reload(8) == doctest::Approx(2.2f * 0.75f).epsilon(0.02));
    CHECK(all(4).effects().magazineCounts == 1.0f);
}
TEST_CASE("skills: you jog while you bandage only with the last step of Combat") {
    const auto pace = [](int step) {
        Out o(all(step));
        o.stand({0, 5, -20});
        o.game.sim().setHealth(20.0f);
        o.in.healPressed = true;
        o.in.move = {0, 1};
        float most = 0.0f;
        for (int i = 0; i < 60; ++i) o.step(), most = std::max(most, o.game.sim().motor().horizontalSpeed());
        CHECK(o.game.sim().bandaging());
        return most;
    };
    CHECK(pace(7) < 2.6f);
    CHECK(pace(8) > 3.8f);
}

TEST_CASE("skills: Combat aims and changes guns faster and shoots steadier, and Tech lets bells ring longer") {
    const auto with = [](Skill k, int step) {
        Tuning t;
        Skills s(shipped());
        s.set(k, step);
        s.effects().on(t);
        return t;
    };
    const Tuning plain;
    // Walking with the gun up, the shots of a Halyard spread half as much more.
    const auto spread = [](const Tuning& t, float speed) {
        GunRack rack(t);
        PlayerInput in;
        in.aim = true;
        Stance s;
        s.speed = speed, s.jogSpeed = t.move.jogSpeed;
        for (int i = 0; i < 60; ++i) rack.step(in, s, kDt);
        return rack.spread(s);
    };
    const Tuning walk = with(Skill::Combat, 3), last = with(Skill::Combat, 8), bells = with(Skill::Tech, 7);
    CHECK(spread(walk, 0.0f) == doctest::Approx(spread(plain, 0.0f)));
    CHECK(spread(walk, 2.4f) - spread(walk, 0.0f) == doctest::Approx(0.5f * (spread(plain, 2.4f) - spread(plain, 0.0f))));
    for (size_t g = 0; g < plain.weapons.size(); ++g) {
        CHECK(last.weapons[g].aimTime == doctest::Approx(0.7f * plain.weapons[g].aimTime));
        CHECK(last.weapons[g].swapTime == doctest::Approx(0.7f * plain.weapons[g].swapTime));
        CHECK(last.weapons[g].damage == plain.weapons[g].damage); // a habit, not a gun
    }
    CHECK(last.shooting.spreadSettle > 1.5f * plain.shooting.spreadSettle);
    CHECK(bells.gadgets.bellTime == doctest::Approx(1.5f * plain.gadgets.bellTime));
    CHECK(bells.gadgets.fogTime == doctest::Approx(1.5f * plain.gadgets.fogTime));
}

TEST_CASE("skills: a container you open and the water you wade in are heard less far") {
    const Tuning plain;
    Tuning t;
    all(8).effects().on(t);
    CHECK(t.move.noiseWade == doctest::Approx(0.5f * plain.move.noiseWade));
    const auto heard = [](int step) { // m, while it is opened
        Out o(all(step));
        const Spot& s = o.game.loot().cases().front().spot;
        const vec3 front = glm::angleAxis(s.yaw, math::kUp) * vec3(0, 0, -1);
        o.stand(s.position + front * 1.2f);
        o.game.sim().setLook(std::atan2(front.x, front.z), -0.5f);
        o.run(0.1f);
        o.use.pressed = true;
        o.step();
        return o.game.loot().hands.heard * loot().rules.openNoise;
    };
    CHECK(heard(1) == doctest::Approx(15.0f));
    CHECK(heard(2) == doctest::Approx(6.0f));
}
TEST_CASE("skills: Combat never makes a gun of a high level slower to aim") {
    for (int g = 0; g < static_cast<int>(Tuning{}.weapons.size()); ++g) {
        CAPTURE(g);
        const auto aim = [&](int step, int level) {
            Tuning t;
            Skills s(shipped());
            s.set(Skill::Combat, step);
            s.effects().on(t);
            GunLoadout guns(t);
            guns.setLevels(shippedTown().data.gunLevels);
            guns.setLevel(g, level);
            return guns.weapon(g).aimTime;
        };
        CHECK(aim(8, 4) <= aim(8, 3) + 1e-4f);
        CHECK(aim(8, 4) < aim(0, 4));
    }
}

// --- What counts ----------------------------------------------------------------------------------

TEST_CASE("skills: what you do in a raid is counted once for each place, machine and container") {
    Out o(all(0));
    CHECK(o.game.work().deeds() == Deeds{});
    const auto& sites = o.game.ground().sites();
    REQUIRE(sites.size() > 1);
    // Next to a machine that doesn't notice: heard once, and passed once.
    const Robot& r = o.machine(RobotKind::Drover);
    const vec3 beside = r.position() + vec3(26.0f, 0.5f, 0.0f); // nearer, it hears you land
    o.stand(beside);
    CHECK(o.done(Deed::Heard) >= 1);
    const int heard = o.done(Deed::Heard);
    o.run(1.0f);
    CHECK(o.done(Deed::Heard) == heard);
    CHECK(o.done(Deed::Past) == 0);
    o.stand({0, 5, -4});
    CHECK(o.done(Deed::Past) >= 1);
    const int past = o.done(Deed::Past);
    o.stand(beside);
    o.stand({0, 5, -4});
    CHECK(o.done(Deed::Past) == past);
    // Standing about counts nothing, however long.
    const Deeds then = o.game.work().deeds();
    o.in.jumpHeld = true;
    for (int i = 0; i < 600; ++i) o.in.jumpPressed = i % 40 == 0, o.in.reloadPressed = i % 90 == 0, o.step();
    CHECK(o.game.work().deeds() == then);
}
TEST_CASE("skills: a machine counts once when a part comes off and once when it goes down, and only if it was you") {
    Out o(all(0));
    const auto hit = [&](Robot& r, int part, float damage) {
        r.hit(o.game.sim().context(), kNullEntity, part, damage, 1.0f, r.position(), vec3(0, 0, 1));
    };
    std::vector<Robot*> lot;
    for (const auto& r : o.game.sim().robots())
        if (r->kind() == RobotKind::Drover) lot.push_back(r.get());
    REQUIRE(lot.size() > 1);
    o.step();
    const auto part = [](const Robot& r, PartKind k) {
        const auto& all = r.body().parts;
        return static_cast<int>(std::find_if(all.begin(), all.end(), [&](const BodyPart& p) { return p.kind == k; }) - all.begin());
    };
    lot[0]->firstHitAt = o.game.sim().time();
    lot[0]->partShot = true; // as Sim says when a shot of yours breaks one
    hit(*lot[0], part(*lot[0], PartKind::Part), 1000.0f);
    o.step();
    CHECK(o.done(Deed::Part) == 1);
    hit(*lot[0], part(*lot[0], PartKind::Core), 10000.0f);
    REQUIRE(lot[0]->dead());
    o.run(0.5f);
    CHECK(o.done(Deed::Down) == 1);
    CHECK(o.done(Deed::Part) == 1);
    hit(*lot[1], part(*lot[1], PartKind::Core), 10000.0f); // by something else: you never touched it
    REQUIRE(lot[1]->dead());
    o.run(0.5f);
    CHECK(o.done(Deed::Down) == 1);
    Out p(all(0)); // nothing but its core: what falls off the wreck is not your work
    p.step();
    for (const auto& r : p.game.sim().robots())
        if (r->kind() == RobotKind::Drover) {
            r->firstHitAt = p.game.sim().time();
            r->hit(p.game.sim().context(), kNullEntity, part(*r, PartKind::Core), 10000.0f, 1.0f, r->position(), vec3(0, 0, 1));
            break;
        }
    p.run(3.0f);
    CHECK(p.done(Deed::Down) == 1);
    CHECK(p.done(Deed::Part) == 0);
}
TEST_CASE("skills: a gadget counts when a machine is near, and not when none is") {
    const auto thrown = [](vec3 off, bool near) {
        Out o(all(0));
        o.stand(near ? o.machine(RobotKind::Drover).position() + off : off);
        for (int i = 0; i < 120 && !o.game.sim().hands().free; ++i) o.step(); // it may have to climb out of something first
        REQUIRE(o.game.sim().hands().free);
        REQUIRE(o.game.loot().pack.bag.add(loot(), "decoy_bell", 1) == 1);
        o.game.sim().gadgetInput.held = true;
        o.run(0.2f);
        o.game.sim().gadgetInput.held = false;
        o.run(0.2f);
        REQUIRE(o.game.sim().gadgets().things().size() == 1);
        const int once = o.done(Deed::Gadget);
        o.run(1.0f);
        CHECK(o.done(Deed::Gadget) == once);
        return once;
    };
    CHECK(thrown({0.0f, 0.5f, 26.0f}, true) == 1);
    CHECK(thrown({0.0f, 5.0f, -4.0f}, false) == 0);
}
TEST_CASE("skills: what counted so far is in the checkpoint, and an older one without it can be gone on with") {
    Out o(all(3));
    o.stand(o.machine(RobotKind::Drover).position() + vec3(12.0f, 0.5f, 0.0f));
    REQUIRE(o.done(Deed::Heard) > 0);
    RaidProfile p;
    p.ground = o.game.ground().key();
    p.raids = 1;
    p.raid = Json::parse(o.game.checkpoint().dump());
    Out again(all(3), false);
    std::string error;
    REQUIRE_MESSAGE(again.game.resume(p, &error), error);
    CHECK(again.game.work().save() == o.game.work().save());
    CHECK(again.tuning.move.sprintCost == doctest::Approx(o.tuning.move.sprintCost)); // once, not twice
    again.run(0.5f);
    CHECK(again.done(Deed::Heard) == o.done(Deed::Heard)); // not told again

    p.raid["parts"].erase("skills");
    Out old(all(3), false);
    REQUIRE(old.game.resume(p, &error));
    CHECK(old.game.work().deeds() == Deeds{});
    p.raid["parts"]["skills"] = 5;
    Out bad(all(3), false);
    CHECK_FALSE(bad.game.resume(p, &error));
}

// --- The marks ------------------------------------------------------------------------------------

TEST_CASE("ears: a mark says only what you know, and never comes from further than the sound") {
    const auto marksAt = [](int step, float metres) {
        Out o(all(step));
        const vec3 at = o.machine(RobotKind::Drover).position();
        o.stand(at + vec3(metres, 0.5f, 0.0f));
        Ears ears;
        for (int i = 0; i < 60; ++i) {
            o.step();
            ears.update(o.game, o.game.help.skills, o.game.help.practice, kDt);
        }
        const auto& all = ears.marks();
        const auto it = std::find_if(all.begin(), all.end(), [&](const HeardMark& m) { return m.kind == HeardMark::Kind::Machine && m.id == o.machine(RobotKind::Drover).id(); });
        return it == all.end() ? std::optional<HeardMark>{} : *it;
    };
    CHECK_FALSE(marksAt(0, 10.0f));
    const auto first = marksAt(1, 15.0f);
    REQUIRE(first);
    CHECK(first->shown == doctest::Approx(1.0f));
    CHECK(first->weight == HeardMark::Weight::Unknown);
    CHECK(first->name.empty());
    CHECK(marksAt(3, 15.0f)->weight == HeardMark::Weight::Heavy);
    CHECK(marksAt(4, 15.0f)->name == robotName(RobotKind::Drover));
    CHECK_FALSE(marksAt(8, 56.0f)); // its sound ends at 45 m, though the ears reach 60
}
TEST_CASE("ears: the machine that notices you has no mark here") {
    Out o(all(8));
    const Robot& r = o.machine(RobotKind::Drover);
    o.stand(r.position() + vec3(15.0f, 0.5f, 0.0f));
    Ears ears;
    const auto update = [&] { ears.update(o.game, o.game.help.skills, o.game.help.practice, kDt); };
    const auto shown = [&] { return std::any_of(ears.marks().begin(), ears.marks().end(), [&](const HeardMark& m) { return m.kind == HeardMark::Kind::Machine && m.id == r.id(); }); };
    for (int i = 0; i < 60; ++i) update();
    CHECK(shown());
    o.game.sim().robots(); // it hears you now
    for (const auto& one : o.game.sim().robots())
        if (one->id() == r.id()) one->alert(o.game.sim().context(), o.game.sim().motor().feet());
    REQUIRE(r.mood() != Mood::Working);
    for (int i = 0; i < 60; ++i) update();
    CHECK_FALSE(shown());
}
TEST_CASE("ears: while a machine fights you none has a mark") {
    Out o(all(8));
    const Robot& r = o.machine(RobotKind::Drover);
    o.stand(r.position() + vec3(15.0f, 0.5f, 0.0f));
    Ears ears;
    const auto machines = [&] {
        for (int i = 0; i < 60; ++i) ears.update(o.game, o.game.help.skills, o.game.help.practice, kDt);
        return std::count_if(ears.marks().begin(), ears.marks().end(), [](const HeardMark& m) { return m.kind == HeardMark::Kind::Machine; });
    };
    CHECK(machines() > 0);
    Robot* other = nullptr; // another one, wherever it is
    for (const auto& one : o.game.sim().robots())
        if (one->id() != r.id() && !one->dead() && one->kind() == RobotKind::Picker) other = one.get();
    REQUIRE(other);
    other->feels(o.game.sim().context());
    REQUIRE(other->mood() == Mood::Hostile);
    REQUIRE(r.mood() == Mood::Working);
    CHECK(machines() == 0);
}
TEST_CASE("ears: on a walk across the whole ground the marks don't flicker") {
    Out o(all(8));
    o.game.skipAhead(400.0f);
    Ears ears;
    struct Seen { int since = 0, says = 0, way = 0, changed = 0, turned = 0; };
    std::map<std::pair<int, int>, Seen> now;
    int came = 0, blinks = 0, jumps = 0, turns = 0;
    const int frames = 90 * 60; // a minute and a half at a jog
    for (int i = 0; i < frames; ++i) {
        const float t = static_cast<float>(i) / frames, z = math::lerp(-30.0f, -400.0f, t), x = 25.0f * std::sin(9.0f * t);
        o.game.sim().motor().teleport({x, o.game.ground().height(x, z) + 0.1f, z});
        o.step();
        ears.update(o.game, o.game.help.skills, o.game.help.practice, kDt);
        std::map<std::pair<int, int>, Seen> next;
        for (const HeardMark& m : ears.marks()) {
            const std::pair key(static_cast<int>(m.kind), m.id);
            const auto was = now.find(key);
            Seen s = was == now.end() ? Seen{i, m.metres, m.way, -1000, -1000} : was->second;
            came += was == now.end();
            if (m.metres != s.says) jumps += i - s.changed < 20, s.says = m.metres, s.changed = i;
            if (m.way != s.way) turns += i - s.turned < 40, s.way = m.way, s.turned = i;
            next[key] = s;
        }
        for (const auto& [key, s] : now) blinks += !next.contains(key) && i - s.since < 60;
        now = std::move(next);
    }
    CHECK(came > 8);
    CHECK(blinks == 0); // gone again within a second
    CHECK(jumps == 0);  // the metres changed twice within a third of one
    CHECK(turns == 0);
}

// --- The page -------------------------------------------------------------------------------------

namespace {
struct Page {
    Scene scene;
    Skills skills{shipped()};
    Tuning tuning;
    SkillScreen screen;
    Input in;
    Page() {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        UiNode& page = scene.ui().root().add<UiNode>();
        page.setSize(percent(100), percent(100));
        screen.build(scene, skills, tuning, loot(), page);
    }
    void frame() {
        scene.ui().update(in, {1920.0f, 1080.0f}, 1.0f / 60.0f);
        screen.update();
        in.beginFrame();
    }
    void open() {
        screen.show(true);
        for (int i = 0; i < 3; ++i) frame();
        scene.ui().setFocusVisible(true);
    }
    void key(Key k) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frame();
    }
    bool reads(const std::string& t) {
        bool found = false;
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            found = found || n.text().find(t) != std::string::npos;
            for (const auto& c : n.children()) walk(*c);
        };
        walk(scene.ui().root());
        return found;
    }
};
} // namespace

TEST_CASE("skills page: opens on the next step, and says in seconds what it brings") {
    Page p;
    p.open();
    CHECK(p.screen.skill() == Skill::Mobility);
    CHECK(p.screen.step() == 1);
    CHECK(p.reads("Step 1 of Mobility, 12 points to go"));
    CHECK(p.reads("10.0 s"));
    CHECK(p.reads("11.8 s"));
    CHECK(p.reads("One step a raid is the most"));
}
TEST_CASE("skills page: arrow keys go through all steps of all three") {
    Page p;
    p.open();
    for (int n = 2; n <= kSkillSteps; ++n) {
        p.key(SDL_SCANCODE_DOWN);
        CHECK(p.screen.step() == n);
    }
    CHECK(p.reads("No machine hears you climb"));
    p.key(SDL_SCANCODE_RIGHT);
    CHECK(p.screen.skill() == Skill::Tech);
    CHECK(p.screen.step() == 8);
    CHECK(p.reads("still hold a core"));
    p.key(SDL_SCANCODE_RIGHT);
    CHECK(p.screen.skill() == Skill::Combat);
    CHECK(p.reads("jogging while you put on a bandage"));
}
TEST_CASE("skills page: after a raid it opens on the step that came, and says what the raid brought") {
    Page p;
    p.skills.set(Skill::Tech, 1, 20.0f);
    p.skills.earn({0, 0, 0, 0, 0, 10, 0, 0, 1, 0, 0, 0, 0}, true);
    REQUIRE(p.skills.step(Skill::Tech) == 2);
    p.open();
    CHECK(p.screen.skill() == Skill::Tech);
    CHECK(p.screen.step() == 2);
    CHECK(p.reads("Last raid: 15 points and step 2"));
    CHECK(p.reads("10 / 12"));
}

TEST_CASE("skills page: saved points explain both the raid limit and a step earned with no new points") {
    Page p;
    Deeds busy{};
    busy.fill(1000);
    p.skills.earn(busy, true);
    REQUIRE(p.skills.last().line(Skill::Mobility).held);
    p.open();
    CHECK(p.reads("applies next raid"));
    CHECK(p.reads("points saved. Step 2 unlocks after next raid"));
    p.key(SDL_SCANCODE_DOWN);
    CHECK(p.reads("Step 2 of Mobility, unlocks after next raid"));
    CHECK_FALSE(p.reads("0 points to go"));

    p.screen.show(false);
    p.skills.earn({}, false);
    p.open();
    CHECK(p.screen.step() == 2);
    CHECK(p.reads("Last raid: step 2 from saved points"));
}

TEST_CASE("skills page: a completed skill keeps its benefits and hides earning instructions") {
    Page p;
    p.skills.set(Skill::Mobility, kSkillSteps);
    p.open();
    CHECK(p.screen.step() == kSkillSteps);
    CHECK(p.reads("Mobility complete"));
    CHECK(p.reads("No machine hears you climb"));
    CHECK_FALSE(p.reads("Earn Mobility points"));
    CHECK_FALSE(p.reads("Getting out adds"));
    p.key(SDL_SCANCODE_RIGHT);
    CHECK(p.reads("Earn Tech points"));
    CHECK_FALSE(p.reads("Mobility complete"));
}
