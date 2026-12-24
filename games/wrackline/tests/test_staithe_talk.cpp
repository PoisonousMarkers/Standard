// Who in the town talks to you: who is near, one line for each time you come, and where it stands on the screen.
#include "StaitheFiles.h"
#include "StaitheTalk.h"
#include "TownFiles.h"
#include "Story.h"
#include <doctest/doctest.h>
#include <deque>
#include <map>

using namespace wl;

namespace {
// People in a row, who number their lines.
struct Row {
    StaitheTalk talk;
    std::vector<Neighbour> near;
    std::map<size_t, int> said;
    std::vector<size_t> silent;
    int changes = 0; // of who speaks

    explicit Row(size_t people) {
        for (size_t i = 0; i < people; ++i) near.push_back({.who = i, .far = 20.0f});
    }
    void run(float seconds) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds / kDt)); ++i) {
            const auto before = talk.who();
            talk.step(near, kDt, [&](size_t who) {
                if (std::count(silent.begin(), silent.end(), who)) return std::string();
                return std::to_string(who) + "/" + std::to_string(++said[who]);
            });
            changes += talk.who() != before;
        }
    }
    std::string line() const { return talk.who() ? talk.line() : ""; }
};

StaitheNow all() { return grown(3, 99, 4); }

// You on foot among all who are there, each of them as solid as in the game.
struct Visit : Walk {
    StaitheNow now;
    StaitheTalk talk;

    explicit Visit(const StaitheNow& n) : Walk(n), now(n) {
        for (const StaitheFile::Person& p : file.folk) {
            if (!p.since(now) || !p.route.empty()) continue;
            const Entity e = world.create(Transform{p.at + vec3(0.0f, 0.85f, 0.0f)});
            world.add<RigidBody>(e, RigidBody::fixed(kLayerPlayer));
            world.add<CollisionShape>(e, CollisionShape::box({0.22f, 0.85f, 0.22f}));
        }
    }
    size_t find(const std::string& who) const {
        size_t i = 0;
        while (file.folk.at(i).who != who) ++i;
        return i;
    }
    // Everybody has something to say, so nobody is heard only because another has not. Who walks stands where they begin.
    void listen(float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) {
            std::vector<Neighbour> near;
            for (size_t p = 0; p < file.folk.size(); ++p)
                if (file.folk[p].since(now)) near.push_back(neighbour(file, p, file.folk[p].at, now, feet(), walk->camera(1.0f).eye, walk->yaw()));
            talk.step(near, kDt, [&](size_t who) { return file.folk[who].who; });
            run({}, false, 1);
        }
    }
    std::string speaker() const { return talk.who() ? file.folk[*talk.who()].who : ""; }

    // On foot, round what is in the way.
    bool wander(const vec3& to) {
        constexpr float kCell = 0.2f;
        const auto cell = [&](const vec3& p) { return std::pair(static_cast<int>(std::lround(p.x / kCell)), static_cast<int>(std::lround(p.z / kCell))); };
        const auto free = [&](const std::pair<int, int>& c) {
            const vec3 p(static_cast<float>(c.first) * kCell, 0.0f, static_cast<float>(c.second) * kCell);
            for (const StaitheFile::Person& q : file.folk)
                if (q.since(now) && q.route.empty() && glm::length((q.at - p) * vec3(1, 0, 1)) < 0.65f) return false;
            return file.room(p, 0.4f, now);
        };
        const auto from = cell(feet()), goal = cell(to);
        std::map<std::pair<int, int>, std::pair<int, int>> next{{goal, goal}}; // from there to `to`
        for (std::deque<std::pair<int, int>> open{goal}; !open.empty() && !next.contains(from); open.pop_front())
            for (const auto& [x, z] : {std::pair(1, 0), std::pair(-1, 0), std::pair(0, 1), std::pair(0, -1)})
                if (const std::pair c(open.front().first + x, open.front().second + z); (c == from || free(c)) && next.emplace(c, open.front()).second) open.push_back(c);
        if (!next.contains(from)) return false;
        for (auto c = from; c != goal;) {
            c = next[c];
            if (!go({static_cast<float>(c.first) * kCell, 0.0f, static_cast<float>(c.second) * kCell}, 2.0f)) return false;
        }
        return go(to, 2.0f);
    }
};
} // namespace

TEST_CASE("staithe talk: the nearest in front of you says one line, which stays a little after you leave") {
    Row r(3);
    r.run(1.0f);
    CHECK(r.line().empty());
    CHECK(r.said.empty()); // and no line is used up
    r.near[0].far = 2.4f, r.near[1].far = 1.5f, r.near[2].far = 2.6f;
    r.run(0.1f);
    CHECK(r.line() == "1/1");
    r.run(20.0f);
    CHECK(r.line() == "1/1");
    CHECK(r.said.size() == 1);
    for (Neighbour& n : r.near) n.far = 20.0f;
    r.run(StaitheTalk::kLinger - 0.5f);
    CHECK(r.line() == "1/1");
    r.run(1.0f);
    CHECK(r.line().empty());
}

TEST_CASE("staithe talk: not behind you, nor through a wall") {
    Row r(1);
    r.near[0] = {.who = 0, .far = 1.0f, .ahead = -0.5f};
    r.run(1.0f);
    CHECK(r.line().empty());
    r.near[0] = {.who = 0, .far = 1.0f, .ahead = 1.0f, .clear = false};
    r.run(1.0f);
    CHECK(r.line().empty());
    r.near[0].clear = true;
    r.run(0.1f);
    CHECK(r.line() == "0/1");
    r.near[0].ahead = 0.4f; // half turned away
    r.run(10.0f);
    CHECK(r.line() == "0/1");
    r.near[0].ahead = -1.0f;
    r.run(StaitheTalk::kLinger + 0.5f);
    CHECK(r.line().empty());
    r.near[0].ahead = 1.0f; // you never left, so it is the same
    r.run(0.1f);
    CHECK(r.line() == "0/1");
}

TEST_CASE("staithe talk: another line only when you come back, or after a good while") {
    Row r(1);
    r.near[0].far = 2.0f;
    r.run(1.0f);
    for (int i = 0; i < 20; ++i) { // to and fro over the line
        r.near[0].far = i % 2 ? 2.0f : 4.0f;
        r.run(0.5f);
    }
    r.near[0].far = 4.0f;
    r.run(StaitheTalk::kLinger + 0.5f); // gone, but not for long enough
    CHECK(r.line().empty());
    r.near[0].far = 2.0f;
    r.run(1.0f);
    CHECK(r.line() == "0/1");
    r.near[0].far = 4.0f;
    r.run(StaitheTalk::kAway + 0.5f);
    r.near[0].far = 2.0f;
    r.run(1.0f);
    CHECK(r.line() == "0/2");
    r.run(StaitheTalk::kAnew - 2.0f);
    CHECK(r.line() == "0/2");
    r.run(2.0f);
    CHECK(r.line() == "0/3");
    r.talk.rest(StaitheTalk::kAnew); // a long look at a page
    r.run(0.1f);
    CHECK(r.line() == "0/4");
}

TEST_CASE("staithe talk: it doesn't flicker between two neighbours") {
    Row r(2);
    r.near[0].far = 1.8f, r.near[1].far = 1.9f;
    r.run(0.1f);
    CHECK(r.line() == "0/1");
    r.changes = 0;
    for (int i = 0; i < 600; ++i) { // you shift from one foot to the other
        r.near[0].far = i % 2 ? 1.6f : 2.0f;
        r.near[1].far = i % 2 ? 2.0f : 1.6f;
        r.run(kDt);
    }
    CHECK(r.changes == 0);
    r.near[0].far = 2.4f, r.near[1].far = 1.2f; // clearly with the other one now
    r.run(0.1f);
    CHECK(r.line() == "1/1");
    r.near[0].far = 1.2f, r.near[1].far = 2.4f;
    r.run(1.0f);
    CHECK(r.line() == "1/1"); // there is time to read it
    r.run(StaitheTalk::kRead);
    CHECK(r.line() == "0/1"); // the same as before: you have been here all along
}

TEST_CASE("staithe talk: who has no line stays silent and is in nobody's way") {
    Row r(2);
    r.silent = {0};
    r.near[0].far = 1.0f;
    r.run(5.0f);
    CHECK(r.line().empty());
    r.near[1].far = 2.0f;
    r.run(0.1f);
    CHECK(r.line() == "1/1");
}

TEST_CASE("staithe talk: somebody who is no longer there") {
    Row r(1);
    r.near[0].far = 1.0f;
    r.run(1.0f);
    CHECK(r.line() == "0/1");
    r.near.clear();
    r.run(StaitheTalk::kLinger + 0.5f);
    CHECK(r.line().empty());
}

TEST_CASE("staithe talk: everybody in the town can be talked to, has a name, and something to say") {
    const StaitheFile f = *readStaithe(shipped());
    const TownFiles town = shippedTown();
    StoryData story;
    std::string error;
    REQUIRE_MESSAGE(story.parse(dataText("story.json"), dataText("townspeople.json"), town.data, &error), error);
    for (size_t i = 0; i < f.folk.size(); ++i) {
        const StaitheFile::Person& p = f.folk[i];
        CAPTURE(p.who);
        const Townsperson* is = story.person(p.who);
        REQUIRE(is);
        CHECK(!is->name.empty());
        CHECK(!is->lines.empty());
        const StaitheFile::Spot s = f.before(i, all());
        const Neighbour n = neighbour(f, i, p.at, all(), s.feet, s.feet - 2.0f * yawForward(s.yaw), s.yaw);
        CHECK(n.far <= StaitheTalk::kNear);
        CHECK(n.ahead >= StaitheTalk::kFacing);
        CHECK(n.clear);
        // Not from the other side of the hall, nor with your back to them.
        CHECK(neighbour(f, i, p.at, all(), {-p.at.x, 0.0f, p.at.z + 12.0f}, {-p.at.x, 0.0f, p.at.z + 14.0f}, 0.0f).far > StaitheTalk::kLeave);
        CHECK(neighbour(f, i, p.at, all(), s.feet, s.feet + 2.0f * yawForward(s.yaw), s.yaw + math::kPi).ahead < StaitheTalk::kFacing);
    }
}

TEST_CASE("staithe talk: everybody in the town speaks when you walk up to them") {
    int people = 0;
    for (const StaitheNow& now : {grown(3, 99, 3), grown(0, 0)}) { // late in the game, and in a new one
        const StaitheFile f = *readStaithe(shipped());
        for (size_t i = 0; i < f.folk.size(); ++i) {
            if (!f.folk[i].since(now)) continue;
            CAPTURE(f.folk[i].who);
            CAPTURE(now.morale);
            Visit v(now);
            const StaitheFile::Spot s = f.before(i, now);
            CHECK(v.wander(s.feet));
            v.turn(f.folk[i].at);
            v.listen(0.5f);
            CHECK(v.speaker() == f.folk[i].who);
            v.listen(10.0f); // and nobody cuts in
            CHECK(v.speaker() == f.folk[i].who);
            ++people;
        }
        if (now.morale > 0) CHECK(people == static_cast<int>(f.folk.size()));
    }
}

TEST_CASE("staithe talk: whoever works at the place you could open has the first word") {
    Visit v(grown(3, 99, 3));
    for (const StaitheFile::Place& p : v.file.places) {
        const auto works = std::find_if(v.file.folk.begin(), v.file.folk.end(), [&](const StaitheFile::Person& q) { return !q.role.empty() && q.role == p.detail; });
        if (works == v.file.folk.end()) continue;
        const vec3 front = glm::normalize((p.look - p.at) * vec3(1, 0, 1)), along(front.z, 0.0f, -front.x);
        for (const float aside : {-0.6f, -0.3f, 0.0f, 0.3f, 0.6f}) {
            CAPTURE(p.key);
            CAPTURE(aside);
            v.walk->put(p.at + aside * along, std::atan2(-front.x, -front.z));
            v.turn(works->at);
            v.talk = {};
            v.run({}, false, 5);
            REQUIRE(v.file.reach(v.feet(), v.walk->yaw()) == &p);
            v.listen(0.5f);
            CHECK(v.speaker() == works->who);
        }
    }
}

TEST_CASE("staithe talk: at the chandler's, Winifred at the counter and Cass when you turn to her") {
    Visit v(grown(3, 99, 3));
    const vec3 cass = v.file.folk[v.find("cass")].at, winifred = v.file.folk[v.find("chandler")].at;
    REQUIRE(v.wander({3.45f, 0.0f, -10.0f})); // nearer to the child
    v.turn(winifred);
    v.listen(1.0f);
    CHECK(v.speaker() == "chandler");
    v.turn(cass);
    v.listen(StaitheTalk::kRead + 0.5f);
    CHECK(v.speaker() == "cass");
    v.turn(winifred);
    v.listen(StaitheTalk::kRead + 0.5f);
    CHECK(v.speaker() == "chandler");
}

TEST_CASE("staithe talk: who is faced from close by, who works there, then the nearest") {
    Row r(3);
    r.near[0] = {.who = 0, .far = 1.6f, .facing = 0.3f};
    r.near[1] = {.who = 1, .far = 2.4f, .facing = 0.9f, .works = true};
    r.run(0.1f);
    CHECK(r.line() == "1/1");
    r.near[0].facing = 0.95f;
    r.run(1.0f);
    CHECK(r.line() == "1/1"); // there is time to read it
    r.run(StaitheTalk::kRead);
    CHECK(r.line() == "0/1");
    r.changes = 0;
    for (int i = 0; i < 1200; ++i) { // about the edge of it
        r.near[0].facing = i % 2 ? 0.83f : 0.87f;
        r.run(kDt);
    }
    CHECK(r.changes == 0);
    r.near[0].facing = 0.3f;
    r.run(0.1f);
    CHECK(r.line() == "1/1");
    Row q(2); // nobody works here: one quite at your side counts as further away
    q.near[0] = {.who = 0, .far = 1.8f, .facing = 0.0f};
    q.near[1] = {.who = 1, .far = 2.2f, .facing = 1.0f};
    q.run(0.1f);
    CHECK(q.line() == "1/1");
}

TEST_CASE("staithe talk: a wall is in the way, a counter is not") {
    StaitheFile f;
    f.solids.push_back({{-1.0f, 0.0f, 1.0f}, {1.0f, 2.5f, 1.2f}, {}});
    f.solids.push_back({{-1.0f, 0.0f, 5.0f}, {1.0f, 1.0f, 5.5f}, {}});
    f.solids.push_back({{-1.0f, 0.0f, 9.0f}, {1.0f, 2.5f, 9.2f}, {"act", 3}});
    StaitheNow now;
    CHECK(!f.sees({0, 0, 0}, {0, 0, 2}, now));
    CHECK(f.sees({2, 0, 0}, {2, 0, 2}, now));
    CHECK(f.sees({0, 0, 4}, {0, 0, 6}, now));
    CHECK(f.sees({0, 0, 8}, {0, 0, 10}, now));
    now.act = 3;
    CHECK(!f.sees({0, 0, 8}, {0, 0, 10}, now));
}

TEST_CASE("staithe talk: the words stay on the screen and clear of what stands at its top and bottom") {
    for (const vec2 screen : {vec2(1920, 1080), vec2(2560, 1080), vec2(1440, 1080)})
        for (const vec2 size : {vec2(120, 60), vec2(500, 90)})
            for (float x = -4000.0f; x <= 6000.0f; x += 250.0f)
                for (float y = -4000.0f; y <= 5000.0f; y += 100.0f) {
                    const vec2 at = captionAt({{x, y}}, size, screen);
                    if (at.x < 0.0f || at.x + size.x > screen.x || at.y < 125.0f || at.y + size.y > screen.y - 170.0f) FAIL("off at ", x, ", ", y);
                    // Never over a face.
                    if (x > 0.0f && x < screen.x && y > 130.0f && y < screen.y - 200.0f && x > at.x && x < at.x + size.x && y > at.y && y < at.y + size.y) FAIL("over the head at ", x, ", ", y);
                }
    const vec2 at = captionAt({{900.0f, 500.0f}}, {200.0f, 60.0f}, {1920.0f, 1080.0f});
    CHECK(at.x == doctest::Approx(800.0f)); // over the middle of the head
    CHECK(at.y + 60.0f < 500.0f);
}

TEST_CASE("staithe talk: the words cover neither their face nor your helmet") {
    const vec2 screen(1920.0f, 1080.0f);
    const Head you{{770.0f, 445.0f}, 110.0f};
    const auto apart = [](const vec2& at, const vec2& size, const Head& h) {
        return at.x >= h.top.x + 0.4f * h.high || at.x + size.x <= h.top.x - 0.4f * h.high || at.y >= h.top.y + h.high || at.y + size.y <= h.top.y;
    };
    for (const vec2 size : {vec2(160, 66), vec2(496, 92)})
        for (float x = 200.0f; x <= 1700.0f; x += 10.0f)
            for (float y = 180.0f; y <= 750.0f; y += 10.0f)
                for (const float high : {45.0f, 90.0f, 140.0f}) {
                    const Head of{{x, y}, high};
                    const vec2 at = captionAt(of, size, screen, you);
                    if (!apart(at, size, of) || !apart(at, size, you)) FAIL("on a head at ", x, ", ", y, ", ", high);
                    if (at.x < 0.0f || at.x + size.x > screen.x || at.y < 125.0f || at.y + size.y > screen.y - 170.0f) FAIL("off at ", x, ", ", y);
                }
    // Somebody seated behind your shoulder: still over them, only further to the side.
    const vec2 at = captionAt({{860.0f, 540.0f}, 80.0f}, {496.0f, 92.0f}, screen, you);
    CHECK(at.x > you.top.x + 40.0f);
    CHECK(at.x < 860.0f);
    CHECK(at.y + 92.0f < 540.0f);
}

TEST_CASE("staithe talk: nobody goes on about what is no longer so, nor speaks after you were taken elsewhere") {
    StaitheTalk talk;
    int said = 0;
    const auto say = [&](size_t) { return "line " + std::to_string(++said); };
    const std::vector<Neighbour> here = {{.who = 0, .far = 1.0f}}, gone = {{.who = 0, .far = 20.0f}};
    talk.step(here, 0.1f, say);
    REQUIRE(talk.who());
    CHECK(talk.line() == "line 1");
    talk.check([](size_t, const std::string&) { return true; });
    talk.step(here, 0.1f, say);
    CHECK(talk.line() == "line 1");
    talk.check([](size_t who, const std::string& line) { return who != 0 || line != "line 1"; });
    CHECK(!talk.who());
    talk.step(here, 0.1f, say);
    CHECK(talk.line() == "line 2"); // at once, not after kAnew
    talk.rest(0.1f); // a page, and it leaves you at another place
    talk.step(gone, 0.1f, say);
    CHECK(!talk.who());
    talk.step(here, 0.1f, say); // only a moment later: the same visit
    CHECK(talk.line() == "line 2");
}
