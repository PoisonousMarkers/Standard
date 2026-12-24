// Who in the town talks to you: who is near, one line for each time you come, and where it stands on the screen.
#include "StaitheTalk.h"
#include "TownFiles.h"
#include "Story.h"
#include <doctest/doctest.h>
#include <map>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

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

StaitheFile shippedStaithe() {
    std::string why;
    auto f = readStaithe(dataText("../town/staithe.json"), &why);
    REQUIRE_MESSAGE(f, why);
    return std::move(*f);
}
StaitheNow all() { return {[](const std::string&) { return 3; }, 99, 4}; }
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
    const StaitheFile f = shippedStaithe();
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
                    const vec2 at = captionAt({x, y}, size, screen);
                    if (at.x < 0.0f || at.x + size.x > screen.x || at.y < 125.0f || at.y + size.y > screen.y - 170.0f) FAIL("off at ", x, ", ", y);
                    // Never over a face.
                    if (x > 0.0f && x < screen.x && y > 130.0f && y < screen.y - 200.0f && x > at.x && x < at.x + size.x && y > at.y && y < at.y + size.y) FAIL("over the head at ", x, ", ", y);
                }
    const vec2 at = captionAt({900.0f, 500.0f}, {200.0f, 60.0f}, {1920.0f, 1080.0f});
    CHECK(at.x == doctest::Approx(800.0f)); // over the middle of the head
    CHECK(at.y + 60.0f < 500.0f);
}
