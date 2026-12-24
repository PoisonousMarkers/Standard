// High Staithe as a place to walk in, without a screen: the file that ships, and a body that goes about in it.
#include "Staithe.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;
const std::string kAssets = std::string(WL_DATA_DIR) + "/..";

std::string shipped() {
    std::ifstream in(kAssets + "/town/staithe.json");
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
StaitheNow grown(int level, int morale) {
    return {[level](const std::string&) { return level; }, morale};
}

struct Walk {
    StaitheFile file;
    World world;
    PhysicsWorld physics{world};
    Tuning tuning;
    std::unique_ptr<StaitheWalk> walk;

    explicit Walk(const StaitheNow& now) {
        std::string why;
        auto read = readStaithe(shipped(), &why);
        REQUIRE_MESSAGE(read, why);
        file = std::move(*read);
        walk = std::make_unique<StaitheWalk>(world, physics, file, now, tuning);
        run({}, false, 20);
    }
    vec3 feet() const { return walk->motor().feet(); }
    void run(vec2 move, bool fast, int steps) {
        for (int i = 0; i < steps; ++i) {
            walk->step(move, fast, kDt);
            physics.step(kDt);
        }
    }
    void turn(const vec3& to) {
        const vec3 way = to - feet();
        walk->look({-math::degrees(std::remainder(std::atan2(-way.x, -way.z) - walk->yaw(), math::kTau)), 0.0f});
    }
    // Straight there on foot, in at most that many seconds.
    bool go(const vec3& to, float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) {
            const vec3 left = (to - feet()) * vec3(1, 0, 1);
            if (glm::length(left) < 0.35f) return true;
            turn(to);
            run({0.0f, 1.0f}, true, 1);
        }
        return false;
    }
};
} // namespace

TEST_CASE("staithe: the file that ships is whole") {
    std::string why;
    const auto f = readStaithe(shipped(), &why);
    REQUIRE_MESSAGE(f, why);
    CHECK(f->name == "High Staithe");
    for (const StaitheFile::Model& m : f->models) CHECK_MESSAGE(std::filesystem::exists(kAssets + "/" + m.file), m.file);
    std::set<std::string> who;
    for (const StaitheFile::Person& p : f->folk) {
        CHECK_MESSAGE(std::filesystem::exists(kAssets + "/models/town/folk_" + p.who + ".glb"), p.who);
        CHECK_MESSAGE(who.insert(p.who).second, p.who << " is in two places");
    }
    std::set<std::string> keys;
    for (const StaitheFile::Place& p : f->places) {
        CAPTURE(p.key);
        CHECK(keys.insert(p.key).second);
        CHECK(!p.name.empty());
        CHECK(glm::length(p.look - p.eye) > 0.5f);
        CHECK(f->hall.contains(p.eye));
    }
    for (const char* k : {"breaker", "gunsmith", "chandler", "gun_bench", "net_loft", "winch_room", "radio_room", "boathouse", "stores", "notices", "out"}) CHECK_MESSAGE(keys.count(k), k);
}

TEST_CASE("staithe: a file that is no use says why") {
    std::string why;
    CHECK(!readStaithe("", &why));
    CHECK(!why.empty());
    why.clear();
    CHECK(!readStaithe("{\"name\": 3}", &why));
    CHECK(!why.empty());
}

TEST_CASE("staithe: things that are only there from some point on") {
    const StaitheFile::Since always{}, bench{"gun_bench", 2}, morale{"morale", 10};
    CHECK(always(grown(0, 0)));
    CHECK(always(StaitheNow{}));
    CHECK(!bench(StaitheNow{}));
    CHECK(!bench(grown(1, 99)));
    CHECK(bench(grown(2, 0)));
    CHECK(!morale(grown(3, 9)));
    CHECK(morale(grown(0, 10)));
    const StaitheFile::Since act{"act", 3};
    StaitheNow later = grown(9, 99);
    later.act = 2;
    CHECK(!act(later)); // it is no workshop
    CHECK(!act(StaitheNow{}));
    later.act = 3;
    CHECK(act(later));
    later.act = 4;
    CHECK(act(later));
    const auto f = readStaithe(R"({"hall": {"lo": [0, 0, 0], "hi": [1, 1, 1]}, "start": {"at": [0, 0, 0]}, "back": {"at": [0, 0, 0]},
        "folk": [{"who": "ames", "does": "stand", "at": [0, 0, 0], "since": "act 3"}]})");
    REQUIRE(f);
    CHECK(f->folk[0].since.of == "act");
    CHECK(f->folk[0].since.least == 3);
}

TEST_CASE("staithe: every page finds its place") {
    const auto f = readStaithe(shipped());
    REQUIRE(f);
    CHECK(f->place("Trade", "chandler")->key == "chandler");
    CHECK(f->place("Workshops", "winch_room")->key == "winch_room");
    CHECK(f->place("Trade", "nobody")->page == "Trade"); // one of them, rather than none
    CHECK(f->place("Storage")->key == "stores");
    CHECK(f->place("Nothing") == nullptr);
}

TEST_CASE("staithe: in front of each place it is the one offered, and nothing stands there") {
    for (const int level : {0, 3}) {
        Walk w(grown(level, level * 30));
        for (const StaitheFile::Place& p : w.file.places) {
            CAPTURE(p.key);
            CAPTURE(level);
            w.walk->face(p);
            const vec3 at = w.feet();
            w.run({}, false, 30);
            CHECK(glm::length(w.feet() - at) < 0.1f); // not pushed out of anything
            const StaitheFile::Place* got = w.file.reach(w.feet(), w.walk->yaw());
            REQUIRE(got);
            CHECK(got->key == p.key);
        }
    }
}

TEST_CASE("staithe: every place can be walked to from where you begin and from the ramp") {
    for (const int level : {0, 3}) {
        Walk w(grown(level, level * 30));
        for (const vec3& from : {w.file.start, w.file.back})
            for (const StaitheFile::Place& p : w.file.places) {
                CAPTURE(p.key);
                CAPTURE(level);
                // Along the middle, or close to the stalls where the tables are in the way; then in.
                bool there = false;
                for (const float off : {1.7f, 3.7f}) {
                    const float side = p.at.x < 0.0f ? -off : off;
                    w.walk->put(from, 0.0f);
                    there = there || (w.go({side, 0.0f, from.z}, 5.0f) && w.go({side, 0.0f, p.at.z}, 14.0f) && w.go(p.at, 6.0f));
                }
                CHECK(there);
            }
    }
}

TEST_CASE("staithe: nobody walks out of it") {
    Walk w(grown(3, 90));
    for (int i = 0; i < 24; ++i) {
        const float a = math::kTau * static_cast<float>(i) / 24.0f;
        CAPTURE(i);
        w.walk->put(i % 2 ? w.file.start : w.file.back, a);
        w.run({0.0f, 1.0f}, true, 60 * 12);
        CHECK(w.feet().y > -0.5f); // the ramp goes down a little
        CHECK(w.feet().y < 0.3f);
        CHECK(w.feet().x > w.file.hall.min.x);
        CHECK(w.feet().x < w.file.hall.max.x);
        CHECK(w.feet().z > w.file.hall.min.z - 2.6f);
        CHECK(w.feet().z < w.file.hall.max.z);
    }
}

TEST_CASE("staithe: the walkers' ways are clear, and nobody stands inside a wall") {
    const auto f = readStaithe(shipped());
    REQUIRE(f);
    const auto inside = [&](const vec3& p, float by) {
        for (const StaitheFile::Solid& s : f->solids)
            if (p.x > s.lo.x - by && p.x < s.hi.x + by && p.z > s.lo.z - by && p.z < s.hi.z + by && s.hi.y > 0.3f && s.lo.y < 1.0f) return true;
        return false;
    };
    for (const StaitheFile::Person& p : f->folk) {
        CAPTURE(p.who);
        if (p.does != "sit" && p.does != "sit_work" && p.does != "bench") CHECK(!inside(p.at, 0.0f));
        for (size_t i = 1; i < p.route.size(); ++i)
            for (float a = 0.0f; a <= 1.0f; a += 0.02f) {
                const vec3 at = math::lerp(p.route[i - 1], p.route[i], a);
                CAPTURE(at.x);
                CAPTURE(at.z);
                CHECK(!inside(at, 0.2f));
            }
    }
}
