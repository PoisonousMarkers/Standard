// High Staithe as a place to walk in, without a screen: the file that ships, and a body that goes about in it.
#include "StaitheFiles.h"
#include "TownFiles.h"
#include "render/Model.h"
#include <algorithm>
#include <doctest/doctest.h>
#include <filesystem>
#include <set>

using namespace wl;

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

TEST_CASE("staithe: a picture can show everybody, also who comes late in the story") {
    const auto f = readStaithe(shipped());
    REQUIRE(f);
    bool late = false;
    for (const StaitheFile::Person& p : f->folk) {
        CAPTURE(p.who);
        Place at(shippedTown());
        Json town = at.town.save();
        p.since.grow(town, at.data);
        std::string why;
        REQUIRE_MESSAGE(at.town.load(town, &why), why);
        CHECK(p.since(staitheNow(at.town)));
        CHECK(at.town.act() == (p.since.of == "act" ? p.since.least : 1)); // and no further
        late = late || p.since.of == "act";
    }
    CHECK(late);
    Place at(shippedTown());
    Json town = at.town.save();
    StaitheFile::Since{"net_loft", 2}.grow(town, at.data);
    REQUIRE(at.town.load(town));
    CHECK(at.town.level("net_loft") == 2);
}

namespace {
// Somebody on their way, and you in it.
struct Stroll {
    StaitheFile file = *readStaithe(shipped());
    StaitheNow now = grown(3, 90, 3);
    size_t who = 0;
    Stroller on;
    std::vector<bool> reached; // of the route
    float still = 0.0f, longest = 0.0f, nearest = 100.0f; // s they stand, and m from you while they walk

    explicit Stroll(const std::string& name) {
        while (file.folk[who].who != name) ++who;
        on.at = file.folk[who].at, on.yaw = file.folk[who].yaw;
        reached.resize(file.folk[who].route.size());
    }
    bool step(const std::optional<vec3>& you, bool speaks = false) {
        const bool walks = on.step(file, who, now, you, speaks, kDt);
        still = walks ? 0.0f : still + kDt;
        longest = std::max(longest, still);
        if (walks && you) nearest = std::min(nearest, glm::length((*you - on.at) * vec3(1, 0, 1)));
        for (size_t i = 0; i < reached.size(); ++i)
            if (glm::length((file.folk[who].route[i] - on.at) * vec3(1, 0, 1)) < 0.4f) reached[i] = true;
        if (!file.room(on.at, 0.1f, now)) FAIL("in a wall at ", on.at.x, ", ", on.at.z);
        return walks;
    }
    void run(float seconds, const std::optional<vec3>& you = {}) {
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) step(you);
    }
    bool all() const { return std::count(reached.begin(), reached.end(), true) == static_cast<std::ptrdiff_t>(reached.size()); }
};
} // namespace

TEST_CASE("staithe: who walks goes all the way there and back") {
    for (const char* name : {"carrier", "sweeper"}) {
        CAPTURE(name);
        Stroll s(name);
        s.run(150.0f);
        CHECK(s.all());
        CHECK(s.longest < 4.0f);
        std::fill(s.reached.begin(), s.reached.end(), false);
        s.run(150.0f);
        CHECK(s.all());
    }
}

TEST_CASE("staithe: who walks stops to say something, turns to you, and goes on") {
    for (const char* name : {"carrier", "sweeper"}) {
        CAPTURE(name);
        Stroll s(name);
        s.run(5.0f);
        // At their side, so that nothing but the talk keeps them.
        const vec3 ahead(std::sin(s.on.yaw), 0.0f, std::cos(s.on.yaw));
        const vec3 you = s.on.at + vec3(ahead.z, 0.0f, -ahead.x) * 1.5f, at = s.on.at;
        for (int i = 0; i < static_cast<int>((Stroller::kStops - 0.5f) / kDt); ++i) CHECK(!s.step(you, true));
        CHECK(glm::length(s.on.at - at) < 0.05f);
        const vec3 to = glm::normalize(you - s.on.at);
        CHECK(glm::dot(to, vec3(std::sin(s.on.yaw), 0.0f, std::cos(s.on.yaw))) > 0.99f);
        for (int i = 0; i < static_cast<int>(4.0f / kDt); ++i) s.step(you, true); // the line is still up
        CHECK(glm::length(s.on.at - at) > 1.0f);
        CHECK(s.step(you, true));
    }
}

TEST_CASE("staithe: who walks waits for you, but does not stay stuck when you never move") {
    for (const char* name : {"carrier", "sweeper"}) {
        const std::vector<vec3> route = Stroll(name).file.folk[Stroll(name).who].route;
        for (size_t leg = 1; leg < route.size(); ++leg)
            for (const float share : {0.0f, 0.1f, 0.3f, 0.5f, 0.7f, 0.9f, 0.97f}) {
                const vec3 you = math::lerp(route[leg - 1], route[leg], share);
                CAPTURE(name);
                CAPTURE(you.x);
                CAPTURE(you.z);
                Stroll s(name);
                if (glm::length(s.on.at - you) < 0.5f) continue; // they don't begin inside you
                bool waited = false;
                for (int i = 0; i < static_cast<int>(420.0f / kDt); ++i) {
                    s.step(you);
                    waited = waited || (s.still > 1.0f && glm::length(you - s.on.at) < Stroller::kPassBy);
                }
                CHECK(waited);
                CHECK(s.longest < Stroller::kPatience + 4.5f);
                CHECK(s.nearest > 0.5f);
                // Both ends, and every corner but one that you stand on. Between two who stand and talk there is no way past
                // you, and they turn back.
                const auto stands = [&](const StaitheFile::Person& p) { return p.route.empty() && glm::length((p.at - you) * vec3(1, 0, 1)) < 1.3f; };
                const bool closed = std::count_if(s.file.folk.begin(), s.file.folk.end(), stands) >= 2;
                for (size_t i = 0; i < route.size(); ++i) {
                    CAPTURE(i);
                    CHECK((s.reached[i] || glm::length(route[i] - you) < 0.95f || (closed && i + 1 == route.size())));
                }
            }
    }
}

TEST_CASE("staithe: who walks turns back where there is no way round you") {
    StaitheFile f;
    f.hall = {{-5, 0, -20}, {5, 3, 20}};
    f.solids = {{{-2.0f, 0.0f, -20.0f}, {-0.6f, 2.5f, 20.0f}, {}}, {{0.6f, 0.0f, -20.0f}, {2.0f, 2.5f, 20.0f}, {}}};
    f.folk.push_back({.who = "x", .does = "walk", .route = {{0, 0, 0}, {0, 0, 10}}});
    Stroller on;
    const StaitheNow now;
    const vec3 you(0.0f, 0.0f, 5.0f);
    float most = 0.0f, left = 100.0f;
    int home = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        on.step(f, 0, now, you, false, kDt);
        most = std::max(most, on.at.z);
        if (most > 3.0f) left = std::min(left, on.at.z);
        home += on.at.z < 0.3f && i > 600;
    }
    CHECK(most < 4.0f);
    CHECK(left < 0.3f);
    CHECK(home > 0);
    for (int i = 0; i < 60 * 30; ++i) on.step(f, 0, now, {}, false, kDt), most = std::max(most, on.at.z); // you have gone
    CHECK(most > 9.7f);
}

TEST_CASE("staithe: the top of a head is where the figure's own head is") {
    const auto f = readStaithe(shipped());
    REQUIRE(f);
    for (const StaitheFile::Person& p : f->folk) {
        CAPTURE(p.who);
        const auto model = gltf::parseFile(kAssets + "/models/town/folk_" + p.who + ".glb", gltf::Images::None);
        REQUIRE(model);
        AABB bounds = model->parts.front().mesh.bounds();
        for (const ModelData::Part& part : model->parts) bounds.min = glm::min(bounds.min, part.mesh.bounds().min), bounds.max = glm::max(bounds.max, part.mesh.bounds().max);
        const auto clip = std::find_if(model->animations.begin(), model->animations.end(), [&](const AnimationClip& c) { return c.name == p.does; });
        REQUIRE(clip != model->animations.end());
        Pose pose = model->skeleton.restPose();
        clip->sample(0.3f * clip->duration, pose);
        std::vector<mat4> joints, skin;
        computeJointMatrices(model->skeleton, pose, joints);
        computeSkinMatrices(model->skeleton, joints, skin);
        const int head = model->skeleton.find("head");
        REQUIRE(head >= 0);
        const vec3 crown = crownOf(model->skeleton, bounds, joints[static_cast<size_t>(head)]);
        // Of the skin itself, as it is drawn: the highest point about there.
        float top = 0.0f;
        for (const ModelData::Part& part : model->parts)
            for (size_t i = 0; i < part.mesh.skin.size(); ++i) {
                vec4 at(0.0f);
                for (int k = 0; k < 4; ++k) at += part.mesh.skin[i].weights[k] * (skin[part.mesh.skin[i].joints[k]] * vec4(part.mesh.vertices[i].position, 1.0f));
                if (glm::length(vec2(at.x - crown.x, at.z - crown.z)) < 0.25f) top = std::max(top, at.y);
            }
        CHECK(std::abs(crown.y - top) < 0.05f);
        if (p.who == "cass") CHECK(crown.y == doctest::Approx(1.33f).epsilon(0.05));
        if (p.does == "sit") CHECK(crown.y < 1.5f);
    }
}
