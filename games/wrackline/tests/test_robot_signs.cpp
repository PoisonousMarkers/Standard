// What the robots show: the lamp's rhythm for each mood, marks and motes that stay within their number,
// nothing left over in the next area, and a fight that runs the same whether anybody draws it or not.
#include "Fight.h"
#include "RobotSigns.h"
#include "Rockets.h"

using namespace wl;

namespace {
// The signs of a fight, from a camera that stands near its first robot.
struct Shown {
    RobotSigns signs;
    Camera camera;
    SignsGround ground;

    void frame(Fight& f, float dt = kDt) {
        std::vector<const Robot*> all;
        for (const auto& r : f.robots) all.push_back(r.get());
        if (!all.empty()) camera.position = all.front()->position() + vec3(3, 2, 3);
        signs.update(all, f.world, camera, ground, 1.0f, dt);
    }
    bool bounded() const {
        for (size_t k = 0; k < kMoteKinds; ++k)
            if (signs.motes().count(static_cast<MoteKind>(k)) > RobotMotes::kMost[k]) return false;
        return signs.lights() <= RobotSigns::kMostLights;
    }
    bool empty() const {
        for (size_t k = 0; k < kMoteKinds; ++k)
            if (signs.motes().count(static_cast<MoteKind>(k)) > 0) return false;
        return signs.lamps() == 0 && signs.lights() == 0;
    }
};

bool red(const LampSign& s) { return s.colour.r > 0.8f && s.colour.g < 0.4f && s.colour.b < 0.4f; }
bool white(const LampSign& s) { return s.colour.r > 0.8f && s.colour.g > 0.8f && s.colour.b > 0.8f; }

// How often a lamp gets bright in twelve seconds, and between which powers it goes.
struct Rhythm {
    int beats = 0;
    float least = 1.0e9f, most = 0.0f, turn = 0.0f;
};
Rhythm rhythmOf(Mood mood) {
    Rhythm r;
    for (float t = 0; t < 12.0f; t += kDt) {
        const LampSign s = lampSign(mood, 100.0f, -1.0f, t);
        r.least = std::min(r.least, s.power), r.most = std::max(r.most, s.power), r.turn = std::max(r.turn, std::abs(s.turn));
    }
    const float middle = 0.5f * (r.least + r.most);
    for (float t = kDt; t < 12.0f; t += kDt)
        if (lampSign(mood, 100.0f, -1.0f, t - kDt).power < middle && lampSign(mood, 100.0f, -1.0f, t).power >= middle) ++r.beats;
    return r;
}

// Two Drovers and a Lark: one Drover loses its mast and then dies, the others fight on. All that happened, in numbers.
std::vector<float> fought(Shown* shown, u32 seed) {
    Fight f;
    f.rng.seed(seed);
    f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    f.add(RobotKind::Drover, {-30, 0, -34}, kEast, kOpen);
    f.add(RobotKind::Lark, {-34, 6.0f, -34}, kEast, kOpen);
    f.me.feet = {-20, 0, -35};
    std::vector<float> all;
    const auto note = [&] {
        for (const auto& r : f.robots) {
            const vec3 p = r->position();
            for (const float v : {p.x, p.y, p.z, r->yaw(), r->body().core, static_cast<float>(r->mood()), r->dead() ? 1.0f : 0.0f}) all.push_back(v);
        }
        all.push_back(f.hurt);
        all.push_back(static_cast<float>(f.shots.size() + f.log.size()));
    };
    for (int i = 0; i < 900; ++i) {
        if (i == 30) f.robots[0]->alert(f.ctx, f.me.feet), f.robots[1]->alert(f.ctx, f.me.feet);
        if (i == 200) f.hit(*f.robots[0], "part_mast", 1000.0f);
        if (i == 420) f.hit(*f.robots[0], f.robots[0]->body().parts.front().name.c_str(), 5000.0f);
        f.step();
        // Drawn at another beat than the game's, as on a screen.
        if (shown && i % 3 != 1) shown->frame(f, 0.023f);
        if (i % 10 == 0) note();
    }
    all.push_back(static_cast<float>(f.rng() % 100003u)); // nobody else took a number
    int things = 0;
    for ([[maybe_unused]] auto e : f.world.registry().view<Transform>()) ++things;
    all.push_back(static_cast<float>(things));
    return all;
}
} // namespace

TEST_CASE("a robot's lamp has a rhythm of its own for every mood") {
    const Rhythm works = rhythmOf(Mood::Working), curious = rhythmOf(Mood::Curious), seeks = rhythmOf(Mood::Searching), hostile = rhythmOf(Mood::Hostile);
    CHECK(works.beats == 3); // a breath every four seconds
    CHECK(works.most > 3.0f * works.least);
    CHECK(works.least > 0.1f); // never out
    CHECK(curious.beats >= 5 * works.beats);
    CHECK(seeks.turn > 0.5f);
    CHECK(works.turn + curious.turn + hostile.turn == 0.0f);
    CHECK(hostile.most - hostile.least < 0.01f);
    CHECK(hostile.least >= works.most);
    for (float t = 0; t < 5.0f; t += 0.1f) {
        for (const Mood m : {Mood::Working, Mood::Curious, Mood::Searching}) CHECK(white(lampSign(m, 9.0f, -1.0f, t)));
        CHECK(red(lampSign(Mood::Hostile, 9.0f, -1.0f, t)));
    }
}

TEST_CASE("a robot's lamp rises sharply when it turns on you, and before it attacks") {
    const float steady = lampSign(Mood::Hostile, 9.0f, -1.0f, 0.0f).power;
    CHECK(lampSign(Mood::Hostile, 0.0f, -1.0f, 0.0f).power > 2.5f * steady);
    CHECK(lampSign(Mood::Hostile, 1.0f, -1.0f, 0.0f).power < 1.1f * steady);
    CHECK(lampSign(Mood::Hostile, 9.0f, 0.10f, 0.0f).power > 2.5f * steady); // within a tenth of a second
    for (float t = 0.1f; t < 3.0f; t += 0.1f) CHECK(lampSign(Mood::Hostile, 9.0f, t, 0.0f).power > 2.0f * steady); // and it stays until the shot
    CHECK(red(lampSign(Mood::Working, 9.0f, 0.2f, 0.0f)));
}

TEST_CASE("one light for a living robot near the camera, none far off, none on a wreck") {
    Fight f;
    Shown s;
    for (int i = 0; i < 12; ++i) f.add(RobotKind::Drover, {-48.0f + 2.5f * static_cast<float>(i), 0, i % 2 ? -36.0f : -33.0f}, kEast, kOpen);
    f.step();
    s.frame(f);
    CHECK(s.signs.lamps() == 12);
    CHECK(s.signs.lights() == RobotSigns::kMostLights);

    std::vector<const Robot*> one{f.robots[0].get()};
    s.camera.position = f.robots[0]->position() + vec3(0, 1, RobotSigns::kLightReach + 5.0f);
    s.signs.update(one, f.world, s.camera, s.ground, 1.0f, kDt);
    CHECK(s.signs.lamps() == 1); // it still has its halo
    CHECK(s.signs.lights() == 0);

    f.hit(*f.robots[0], f.robots[0]->body().parts.front().name.c_str(), 5000.0f);
    s.camera.position = f.robots[0]->position() + vec3(3, 2, 3);
    s.signs.update(one, f.world, s.camera, s.ground, 1.0f, kDt);
    CHECK(f.robots[0]->dead());
    CHECK(s.signs.lamps() == 0);
}

TEST_CASE("a wreck smokes for half a minute, sparks, and is done") {
    Fight f;
    Shown s;
    Robot& d = f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    f.step();
    s.frame(f);
    CHECK(s.signs.motes().count(MoteKind::Smoke) == 0);
    f.hit(d, d.body().parts.front().name.c_str(), 5000.0f);
    size_t embers = 0, sparks = 0;
    float smoked = 0.0f;
    for (float t = 0; t < 12.0f; t += kDt) {
        f.step();
        s.frame(f);
        embers = std::max(embers, s.signs.motes().count(MoteKind::Ember));
        sparks = std::max(sparks, s.signs.motes().count(MoteKind::Spark));
        if (s.signs.motes().count(MoteKind::Smoke) > 0) smoked = t;
        CHECK_UNARY(s.bounded());
    }
    CHECK(embers > 3);
    CHECK(sparks > 3);
    CHECK(smoked > 11.0f);
    for (int id = 0; id < 200; ++id) {
        CHECK(RobotSigns::smokesFor(id) >= 20.0f);
        CHECK(RobotSigns::smokesFor(id) <= 40.0f);
    }
    CHECK(burntBy(0.0f) == 0.0f);
    CHECK(burntBy(1.3f) == 1.0f); // in about a second
    CHECK(heatAt(1.0f) > 0.5f);
    CHECK(heatAt(20.0f) == 0.0f);

    f.robots.clear();
    for (float t = 0; t < 10.0f; t += 0.05f) s.frame(f, 0.05f);
    CHECK_UNARY(s.empty());
}

TEST_CASE("motes stay within their number, whatever happens") {
    RobotMotes motes;
    for (size_t k = 0; k < kMoteKinds; ++k) {
        for (int i = 0; i < 1000; ++i) motes.add(static_cast<MoteKind>(k), Mote{});
        CHECK(motes.count(static_cast<MoteKind>(k)) == RobotMotes::kMost[k]);
    }
    motes.update(2.0f);
    for (size_t k = 0; k < kMoteKinds; ++k) CHECK(motes.count(static_cast<MoteKind>(k)) == 0);
}

TEST_CASE("nothing of the robots' signs is left in the next area") {
    Shown s;
    fought(&s, 3);
    CHECK(s.signs.motes().count(MoteKind::Smoke) > 0);
    s.signs.clear();
    CHECK_UNARY(s.empty());
    Fight next; // with a robot of the same number, which is new
    next.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    next.step();
    s.frame(next);
    CHECK(s.signs.lamps() == 1);
}

TEST_CASE("the same seed gives the same robots, with their signs and without") {
    for (const u32 seed : {3u, 11u}) {
        Shown s;
        const std::vector<float> with = fought(&s, seed), without = fought(nullptr, seed);
        REQUIRE(with.size() == without.size());
        size_t other = 0;
        for (size_t i = 0; i < with.size(); ++i) other += with[i] != without[i] ? 1 : 0;
        CHECK(other == 0);
        CHECK_UNARY(s.bounded());
    }
}
