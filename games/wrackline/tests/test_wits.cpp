// How machines find their way round each other, look for you, choose their ground and take turns: first the
// thinking by itself, then robots in the yard that use it.
#include "Fight.h"
#include "Flight.h"
#include "Gantry.h"
#include "Hearing.h"
#include "Places.h"
#include "Rockets.h"
#include "Search.h"
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
Mate mate(int id, const vec3& at, const vec3& velocity = vec3(0.0f), float radius = 1.0f, float weight = 1.0f) {
    Mate m;
    m.id = id;
    m.at = m.goal = at;
    m.velocity = velocity;
    m.radius = radius;
    m.weight = weight;
    return m;
}
const auto kAnywhere = [](const vec3&) { return true; };

// A wall seen from above, for places and searches without a world.
struct Walls {
    std::vector<std::array<vec2, 2>> all; // from, to
    bool clear(const vec3& a, const vec3& b) const {
        const vec2 p(a.x, a.z), r = vec2(b.x, b.z) - p;
        for (const auto& w : all) {
            const vec2 s = w[1] - w[0], q = w[0] - p;
            const float d = r.x * s.y - r.y * s.x;
            if (std::abs(d) < 1.0e-6f) continue;
            const float t = (q.x * s.y - q.y * s.x) / d, u = (q.x * r.y - q.y * r.x) / d;
            if (t > 0.0f && t < 1.0f && u >= 0.0f && u <= 1.0f) return false;
        }
        return true;
    }
};

// The yard with a crowd that knows of each other, as on the raid's ground.
struct Crowd : Fight {
    void step() {
        ctx.crew.clear();
        for (const auto& r : robots) ctx.crew.push_back(r->mate());
        Fight::step();
    }
    float nearest(const Robot& a, const Robot& b) const { return flat(a.position(), b.position()); }
};
} // namespace

// --- Round each other -----------------------------------------------------------------------

TEST_CASE("wits: nobody in the way, nothing changes") {
    const std::vector<Mate> crew{mate(1, {0, 0, 0}), mate(2, {20, 0, 0}), mate(3, {3, 0, 0}, {5, 0, 0})};
    const vec3 want(3, 0, 0);
    CHECK(keepsClear(crew, 1, {0, 0, 0}, 1.0f, 1.0f, want, want, kAnywhere) == want);
    CHECK(keepsClear({}, 1, {0, 0, 0}, 1.0f, 1.0f, want, want, kAnywhere) == want);
}

TEST_CASE("wits: two that meet head-on pass each other without touching, in the open and with a light one") {
    for (const float heavy : {1.0f, 8.0f}) {
        CAPTURE(heavy);
        std::vector<Mate> crew{mate(1, {-10, 0, 0}, {3, 0, 0}), mate(2, {10, 0, 0.1f}, {-3, 0, 0}, 1.0f, heavy)};
        const std::array<vec3, 2> goals{vec3(10, 0, 0), vec3(-10, 0, 0)};
        float nearest = 1.0e9f, aside = 0.0f;
        for (int i = 0; i < 900; ++i) {
            const std::vector<Mate> now = crew;
            for (size_t k = 0; k < 2; ++k) {
                Mate& m = crew[k];
                const vec3 to = goals[k] - m.at;
                if (glm::length(to) < 0.3f) {
                    m.velocity = vec3(0.0f);
                    continue;
                }
                m.velocity = keepsClear(now, m.id, m.at, m.radius, m.weight, glm::normalize(to) * 3.0f, m.velocity, kAnywhere);
                m.at += m.velocity / 60.0f;
            }
            nearest = std::min(nearest, flat(crew[0].at, crew[1].at));
            aside = std::max(aside, std::abs(crew[1].at.z - 0.1f));
        }
        CHECK(nearest > 1.95f);
        CHECK(flat(crew[0].at, goals[0]) < 0.4f);
        CHECK(flat(crew[1].at, goals[1]) < 0.4f);
        if (heavy > 2.0f) CHECK(aside < 1.0f); // the light one goes round
    }
}

TEST_CASE("wits: who makes room, and who is in the line of fire") {
    const Mate small = mate(2, {5, 0, 0}, {}, 1.0f, 1.0f), big = mate(3, {5, 0, 0}, {}, 1.0f, 8.0f);
    CHECK(givesWay(1.0f, 1, big));
    CHECK_FALSE(givesWay(8.0f, 1, small));
    CHECK_FALSE(givesWay(1.0f, 1, small)); // of two alike the one with the higher number
    CHECK(givesWay(1.0f, 9, small));
    Mate m = mate(2, {5, 0, 0});
    m.height = 1.4f;
    CHECK(firesThrough(std::vector{m}, 1, {0, 1, 0}, {10, 1, 0}));
    CHECK_FALSE(firesThrough(std::vector{m}, 1, {0, 1, 3}, {10, 1, 3}));
    CHECK_FALSE(firesThrough(std::vector{m}, 1, {0, 4, 0}, {10, 4, 0})); // over it
    CHECK_FALSE(firesThrough(std::vector{m}, 2, {0, 1, 0}, {10, 1, 0})); // itself
    m.dead = true;
    CHECK_FALSE(firesThrough(std::vector{m}, 1, {0, 1, 0}, {10, 1, 0}));
}

TEST_CASE("wits: Drovers that cross each other's way in the yard don't drive through each other, and get there") {
    Crowd f;
    const std::vector<vec3> there{{-40, 0, -35}, {20, 0, -35}}, back{{20, 0, -35}, {-40, 0, -35}};
    Robot& a = f.add(RobotKind::Drover, there[0], kEast, kOpen, {there[1], there[0]});
    Robot& b = f.add(RobotKind::Drover, back[0], -kEast, kOpen, {back[1], back[0]});
    bool aThere = false, bThere = false;
    float nearest = 1.0e9f;
    for (float t = 0.0f; t < 60.0f; t += kDt) {
        f.step();
        nearest = std::min(nearest, f.nearest(a, b));
        aThere = aThere || flat(a.position(), there[1]) < 1.5f;
        bThere = bThere || flat(b.position(), back[1]) < 1.5f;
    }
    CHECK(aThere);
    CHECK(bThere);
    CHECK(nearest > 1.8f); // each is 1.05 m to its corners
}

// --- Looking for you ------------------------------------------------------------------------

TEST_CASE("wits: a search begins where it lost you, goes on where you went, and leaves out what it can see") {
    Walls walls;
    walls.all = {{vec2(-20, 5), vec2(20, 5)}}; // it stands on this side of it
    std::mt19937 rng(3);
    Search s;
    Search::Ask ask;
    ask.lost = {0, 0, 4};
    ask.way = {4, 0, 0};
    ask.from = {0, 1.2f, -10};
    ask.since = 4.0f;
    ask.stands = [](const vec3& p) { return std::optional<vec3>(p); };
    ask.clear = [&](const vec3& a, const vec3& b) { return walls.clear(a, b); };
    int beyond = 0, onward = 0, all = 0;
    for (int i = 0; i < 20; ++i) {
        s.begin(ask, rng);
        REQUIRE(s.begun());
        CHECK(s.next(ask.from)->at == ask.lost);
        for (size_t k = 1; k < s.spots().size(); ++k) {
            const vec3 at = s.spots()[k].at;
            ++all, beyond += at.z > 5.0f, onward += at.x > 0.0f;
            CHECK(flat(at, ask.lost) < 21.0f);
            for (size_t n = 1; n < k; ++n) CHECK(flat(at, s.spots()[n].at) >= 4.9f);
        }
    }
    CHECK(all >= 60);
    CHECK(beyond > all * 6 / 10);
    CHECK(onward > all * 6 / 10);
    // A place is done when it was looked at, and not when something is in the way or it lies behind.
    s.begin(ask, rng);
    s.sees({0, 1, 0}, {0, 0, 1}, 100.0f, 16.0f, ask.clear);
    CHECK_FALSE(s.spots()[0].done); // where it lost you it goes itself
    for (const Search::Spot& p : s.spots())
        if (p.at.z > 5.0f) CHECK_FALSE(p.done);
    CHECK_FALSE(s.over());
    while (s.next({0, 0, 0})) s.done();
    CHECK(s.over());
}

TEST_CASE("wits: two that look for you share out the places") {
    std::mt19937 rng(5);
    Search::Ask ask;
    ask.since = 5.0f;
    ask.stands = [](const vec3& p) { return std::optional<vec3>(p); };
    ask.clear = [](const vec3&, const vec3&) { return true; };
    ask.id = 1;
    Mate other = mate(2, {10, 0, 0});
    other.searches = true;
    const std::vector<Mate> crew{other};
    int near = 0, nearAlone = 0;
    for (int i = 0; i < 40; ++i) {
        Search s;
        ask.crew = crew;
        s.begin(ask, rng);
        for (size_t k = 1; k < s.spots().size(); ++k) near += flat(s.spots()[k].at, other.at) < 6.0f;
        ask.crew = {};
        s.begin(ask, rng);
        for (size_t k = 1; k < s.spots().size(); ++k) nearAlone += flat(s.spots()[k].at, other.at) < 6.0f;
    }
    CHECK(nearAlone > 5);
    CHECK(near * 3 < nearAlone);
}

TEST_CASE("wits: a search comes back from a save, and a damaged one is refused") {
    std::mt19937 rng(9);
    Search s;
    Search::Ask ask;
    ask.since = 5.0f;
    ask.stands = [](const vec3& p) { return std::optional<vec3>(p); };
    ask.clear = [](const vec3&, const vec3&) { return true; };
    s.begin(ask, rng);
    s.next({0, 0, 0});
    s.done();
    s.next({0, 0, 0});
    Search b;
    REQUIRE(b.load(Json::parse(s.save().dump())));
    CHECK(b.save() == s.save());
    CHECK(b.next({5, 0, 5})->at == s.next({5, 0, 5})->at);
    for (const char* bad : {"[]", "{}", R"({"going":0,"spots":3})", R"({"going":0,"spots":[{"at":[0,0],"done":true}]})", R"({"going":99,"spots":[]})"}) CHECK_FALSE(b.load(Json::parse(bad)));
    CHECK(b.save() == s.save());
}

TEST_CASE("wits: a Drover that lost you looks at more than one place, gives up, and has not forgotten") {
    Crowd f;
    Robot& r = f.add(RobotKind::Drover, {-40, 0, -35}, kEast, kOpen, {{-40, 0, -35}, {-20, 0, -35}});
    f.me.feet = {-25, 0, -35};
    REQUIRE(f.until([&] { return r.mood() == Mood::Hostile; }, 6.0f) >= 0.0f);
    f.me.feet = {0, 0, 38};
    REQUIRE(f.until([&] { return r.mood() == Mood::Searching; }, 12.0f) >= 0.0f);
    float farthest = 0.0f;
    const vec3 lost{-25, 0, -35};
    const float took = f.until([&] { farthest = std::max(farthest, flat(r.position(), lost)); return r.mood() == Mood::Working; }, 40.0f);
    CHECK(took > 6.0f);
    CHECK(took <= f.tuning.robots.searchTime + 0.1f);
    CHECK(farthest > 3.0f);
    CHECK(r.wary());
    f.run(30.0f);
    CHECK_FALSE(r.wary());
}

TEST_CASE("wits: it follows you out of its area for a while, then goes back, and a shot brings it after you again") {
    Crowd f;
    f.ctx.chase = 20.0f;
    const Zone home{{-45, -45}, {-25, -25}};
    Robot& r = f.add(RobotKind::Drover, {-35, 0, -35}, kEast, home, {{-40, 0, -35}, {-30, 0, -35}});
    f.me.feet = {0, 0, -35};
    REQUIRE(f.until([&] { return r.mood() == Mood::Hostile; }, 8.0f) >= 0.0f);
    float out = 0.0f;
    const auto outside = [&] { return flat(r.position(), home.clamp(r.position(), 0.0f)); };
    for (float t = 0.0f; t < 30.0f; t += kDt) {
        f.me.feet = {std::min(-10.0f + t, 5.0f), 0, -35};
        f.step();
        out = std::max(out, outside());
    }
    CHECK(out > 2.0f);
    CHECK(out < 20.5f);
    f.me.feet = {5, 0, -35};
    f.run(45.0f);
    CHECK(outside() < 1.0f);
}

// --- Choosing ground ------------------------------------------------------------------------

TEST_CASE("wits: a place with a clear shot from behind something, on a side of you that is free") {
    PlaceAsk ask;
    ask.at = {0, 0, -18};
    ask.you = {0, 0, 0};
    ask.gun = 1.2f, ask.hull = 0.6f;
    ask.stands = [](const vec3& p) { return std::optional<vec3>(p); };
    ask.clear = [](const vec3&, const vec3&) { return true; };
    const float open = judge(ask, {8, 0, -16}).score;
    // A low wall: it hides what is under 0.9 m.
    ask.clear = [](const vec3& a, const vec3& b) { return std::min(a.y, b.y) > 0.9f; };
    CHECK(judge(ask, {8, 0, -16}).covered);
    CHECK(judge(ask, {8, 0, -16}).score > open + 1.0f);
    ask.clear = [](const vec3&, const vec3&) { return false; };
    CHECK(judge(ask, {8, 0, -16}).score < open - 3.0f);

    // Another one fights from the south: it takes another side.
    ask.clear = [](const vec3&, const vec3&) { return true; };
    Mate other = mate(2, {0, 0, -17});
    other.fights = true;
    const std::vector<Mate> crew{other};
    ask.crew = crew;
    ask.id = 1;
    std::mt19937 rng(11);
    int aside = 0;
    for (int i = 0; i < 40; ++i) {
        const auto p = bestPlace(ask, rng);
        REQUIRE(p);
        const float off = std::abs(std::remainder(std::atan2(p->at.x, -p->at.z), math::kTau));
        aside += off > math::radians(35.0f);
        CHECK(flat(p->at, {0, 0, 0}) > 11.0f);
        CHECK(flat(p->at, {0, 0, 0}) < 27.0f);
    }
    CHECK(aside > 34);
}

TEST_CASE("wits: hiding is behind a wall and not far") {
    Walls walls;
    walls.all = {{vec2(3, -8), vec2(3, -2)}};
    PlaceAsk ask;
    ask.at = {0, 0, -5};
    ask.you = {-60, 0, -5};
    ask.near = 0.0f, ask.far = 1.0e6f;
    ask.hides = true;
    ask.stands = [](const vec3& p) { return std::optional<vec3>(p); };
    ask.clear = [&](const vec3& a, const vec3& b) { return walls.clear(a, b); };
    std::mt19937 rng(2);
    for (int i = 0; i < 20; ++i) {
        const auto p = bestPlace(ask, rng, 120);
        REQUIRE(p);
        CHECK_FALSE(p->sees);
        CHECK(p->at.x > 3.0f);
        CHECK(flat(p->at, ask.at) < 16.0f);
    }
}

// --- In the air -----------------------------------------------------------------------------

TEST_CASE("wits: what flies goes round a wall and not into it, and two keep apart") {
    World world;
    PhysicsWorld physics{world};
    const Entity e = world.create(Transform{{0, 5, 0}, quat(1, 0, 0, 0), {1, 10, 14}});
    world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    world.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
    physics.sync();
    FlightAsk ask;
    ask.at = {-12, 6, 1};
    ask.radius = 0.7f;
    const vec3 goal{12, 6, 1};
    float least = 1.0e9f, t = 0.0f;
    for (; t < 20.0f && glm::length(goal - ask.at) > 1.0f; t += kDt) {
        ask.want = glm::normalize(goal - ask.at) * 6.0f;
        ask.now = math::damp(ask.now, fliesRound(physics, ask), 3.0f, kDt);
        ask.at += ask.now * kDt;
        ask.at += offWalls(physics, ask.at, 0.7f) * (6.0f * kDt);
        const vec3 out = glm::max(glm::abs(ask.at - vec3(0, 5, 0)) - vec3(0.5f, 5.0f, 7.0f), vec3(0.0f));
        least = std::min(least, glm::length(out));
    }
    CHECK(t < 19.0f);
    CHECK(least > 0.4f);
    // Nothing near: as it wanted.
    ask.at = {-40, 20, 0};
    ask.want = {3, 0, 0};
    CHECK(fliesRound(physics, ask) == ask.want);
    Mate other = mate(2, ask.at + vec3(0, 0, 1));
    other.flies = true;
    const std::vector<Mate> crew{other};
    ask.id = 1;
    ask.crew = crew;
    CHECK(fliesRound(physics, ask).z < -0.5f);
}

// --- Taking turns ---------------------------------------------------------------------------

TEST_CASE("wits: behind your back they attack one at a time, and not while one in front does") {
    Tuning tuning;
    RobotContext c;
    c.tuning = &tuning;
    c.player.looks = true; // north, at -z
    c.time = 10.0f;
    CHECK(c.mayAttack({0, 0, 15}));
    CHECK_FALSE(c.mayAttack({5, 0, 15}));
    CHECK(c.mayAttack({0, 0, -15})); // that one you see
    c.time = 11.5f;
    CHECK_FALSE(c.mayAttack({5, 0, 15}));
    CHECK(c.mayAttack({3, 0, -15}));
    c.time = 12.6f;
    CHECK(c.mayAttack({5, 0, 15}));
    // Where it is not known where you look, as in the yard, only the number a second counts.
    c.player.looks = false;
    c.time = 20.0f;
    CHECK(c.mayAttack({0, 0, 15}));
    CHECK(c.mayAttack({0, 0, 15}));
    CHECK_FALSE(c.mayAttack({0, 0, 15}));
}

// --- What a critic saw ----------------------------------------------------------------------

TEST_CASE("wits: a search that goes on looks somewhere else, and not where it began") {
    std::mt19937 rng(4);
    Search s;
    Search::Ask ask;
    ask.since = 5.0f;
    ask.most = 3;
    ask.stands = [](const vec3& p) { return std::optional<vec3>(p); };
    ask.clear = [](const vec3&, const vec3&) { return true; };
    s.begin(ask, rng);
    const std::vector<Search::Spot> before(s.spots().begin(), s.spots().end());
    ask.again = true;
    s.begin(ask, rng);
    REQUIRE(s.begun());
    for (const Search::Spot& p : s.spots()) {
        CHECK(flat(p.at, ask.lost) > 2.4f);
        for (const Search::Spot& b : before) CHECK(flat(p.at, b.at) >= 4.9f);
    }
}

TEST_CASE("wits: a Lark that is shot while it knows nothing of you turns on you") {
    Fight f;
    const Zone home{{-50, -50}, {30, -10}};
    Robot& l = f.add(RobotKind::Lark, {-15, 9, -35}, 0.0f, home);
    f.run(1.0f);
    REQUIRE(l.mood() == Mood::Working);
    f.me.feet = {-15, 0, 0};
    f.hit(l, "body", 1.0f);
    CHECK(l.mood() != Mood::Working);
    CHECK(l.mood() != Mood::Curious);
}

TEST_CASE("wits: a Lark ends its dive although its range ends behind you, and comes back") {
    Fight f;
    f.ctx.chase = 20.0f;
    const Zone home{{-50, -45}, {-33, -25}};
    Robot& l = f.add(RobotKind::Lark, {-40, 9, -35}, kEast, home);
    f.me.feet = {-15, 0, -35}; // 2 m from the edge
    REQUIRE(f.until([&] { return f.count(Fx::LarkWarning) > 0; }, 20.0f) >= 0.0f);
    f.shots.clear();
    f.run(6.0f);
    CHECK(f.shots.size() == static_cast<size_t>(2 * f.tuning.robots.larkPairs)); // all of its pairs
    f.me.feet = {0, 0, 38};
    f.run(20.0f);
    CHECK(l.position().x < -12.9f);
}

TEST_CASE("wits: a Drover on its way to where you were doesn't drive into your face when it sees you") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-45, 0, -35}, kEast, kOpen);
    f.me.feet = {-25, 0, -35};
    REQUIRE(f.until([&] { return d.mood() == Mood::Hostile; }, 6.0f) >= 0.0f);
    f.me.feet = {0, 0, 38};
    f.run(3.5f); // it goes to look
    REQUIRE(d.mood() == Mood::Hostile);
    f.me.feet = d.position() + yawForward(d.yaw()) * 15.0f;
    float nearest = 1.0e9f;
    for (float t = 0.0f; t < 6.0f; t += kDt) {
        f.step();
        nearest = std::min(nearest, flat(d.position(), f.me.feet));
    }
    CHECK(nearest > 0.7f * f.tuning.robots.droverNear);
}

TEST_CASE("wits: what stands aside for another stays turned as it was") {
    Crowd f;
    Robot& small = f.add(RobotKind::Picker, {-20, 0, -35}, 0.5f * kEast, kOpen);
    Robot& big = f.add(RobotKind::Drover, {-34, 0, -35}, kEast, kOpen, {{-6, 0, -35}, {-34, 0, -35}});
    float still = 0.0f, turned = 0.0f, last = small.yaw();
    vec3 at = small.position();
    for (float t = 0.0f; t < 14.0f; t += kDt) {
        f.step();
        if (flat(at, small.position()) < 1.0e-4f) still += kDt, turned += std::abs(std::remainder(small.yaw() - last, math::kTau));
        last = small.yaw(), at = small.position();
    }
    CHECK(still > 1.0f);
    CHECK(turned < 2.2f); // to drive off once, no more
    CHECK(flat(big.position(), {-34, 0, -35}) > 5.0f);
}

// --- The Gantry's ears ----------------------------------------------------------------------

TEST_CASE("wits: a Gantry hears a shot, comes along its round to where that was nearest, and goes back to work") {
    Fight f;
    Rockets rockets;
    f.ctx.rockets = &rockets;
    f.me.feet = {0, 0, 38};
    const Zone home{{0, -80}, {60, -40}};
    Robot& r = f.add(RobotKind::Gantry, {18, 0, -66}, 0.0f, home, {{18, 0, -66}, {44, 0, -66}});
    f.run(0.5f);
    CHECK(r.hears());
    const auto noise = [&](const vec3& at, float radius, bool gunfire) { f.ctx.noises.push_back({at, radius, gunfire, gunfire ? wl::Sound::Gunfire : wl::Sound::Body}); };
    noise({30, 0, -50}, 10.0f, true); // too far off for it
    f.step();
    CHECK(r.mood() == Mood::Working);
    noise({19, 0, -60}, 15.0f, false); // your steps
    f.step();
    CHECK(r.mood() == Mood::Working);
    const vec3 shot{40, 0, -50};
    noise(shot, 80.0f, true);
    f.step();
    REQUIRE(r.mood() == Mood::Searching);
    const float far = flat(r.position(), shot);
    f.run(16.0f);
    CHECK(flat(r.position(), shot) < far - 5.0f);
    CHECK(std::abs(r.position().z + 66.0f) < 0.6f); // it never leaves its round
    CHECK(f.until([&] { return r.mood() == Mood::Working; }, 10.0f) >= 0.0f);
}
