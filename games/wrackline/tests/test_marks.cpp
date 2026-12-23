#include "Marks.h"
#include "Fight.h"

using namespace wl;

namespace {
struct Ground0 { // an empty world and the marks in it
    World world;
    Marks marks;
    Ground0() { marks.begin(world); }
    // One wheel along a line at a speed, looked at this many times a second.
    void drive(const vec3& from, const vec3& way, float metres, float speed, float fps, int robot = 1, int wheel = 0, float width = 0.13f) {
        const int frames = static_cast<int>(std::lround(metres / speed * fps));
        for (int i = 0; i <= frames; ++i) marks.roll({robot, wheel, from + way * (metres * static_cast<float>(i) / static_cast<float>(frames)), width});
    }
    void lift(int robot = 1, int wheel = 0) {
        Marks::WheelAt w{robot, wheel};
        w.down = false;
        marks.roll(w);
    }
    std::vector<DecalInstance> all() { return marks.seen({0, 1.0f, 0}, vec3(0.0f), 0.0f); }
    float metres() {
        float sum = 0.0f;
        for (const DecalInstance& d : all()) sum += 2.0f * d.alongHalfLength.w;
        return sum;
    }
    // How many pieces of track there are over a place.
    int over(const vec3& p) {
        int n = 0;
        for (const DecalInstance& d : all()) {
            const vec3 to = p - vec3(d.centerStrength);
            const float x = glm::dot(to, vec3(d.acrossHalfWidth)), y = glm::dot(to, vec3(d.alongHalfLength));
            n += std::abs(x) < d.acrossHalfWidth.w && y >= -d.alongHalfLength.w + x * d.shape.y && y < d.alongHalfLength.w + x * d.shape.z;
        }
        return n;
    }
};
} // namespace

TEST_CASE("bullet marks: a cap that follows the detail, and the oldest goes first, with a fade") {
    Ground0 g;
    for (int i = 0; i < 256; ++i) g.marks.bullet({static_cast<float>(i) * 0.01f, 0, 0}, {0, 0, 1}, Ground::Concrete, 0.075f);
    CHECK(g.marks.count().surfaces == 256);
    CHECK(g.all().size() == 256);
    g.marks.bullet({-1.0f, 0, 0}, {0, 0, 1}, Ground::Steel, 0.075f);
    CHECK(g.marks.count().surfaces == 256);
    auto drawn = g.all();
    REQUIRE(drawn.size() == 257); // the first is still going
    CHECK(drawn.front().centerStrength.x == 0.0f);
    const float before = drawn.front().centerStrength.w;
    g.marks.update(0.3f);
    drawn = g.all();
    CHECK(drawn.front().centerStrength.x == 0.0f);
    CHECK(drawn.front().centerStrength.w < 0.6f * before);
    CHECK(drawn[1].centerStrength.w == doctest::Approx(before));
    g.marks.update(0.4f);
    drawn = g.all();
    REQUIRE(drawn.size() == 256);
    CHECK(drawn.front().centerStrength.x == doctest::Approx(0.01f));
    CHECK(drawn.back().centerStrength.x == -1.0f);
    // However many at once: never more than twice the cap.
    for (int i = 0; i < 3000; ++i) g.marks.bullet({0, 0, 0}, {0, 1, 0}, Ground::Silt, 0.075f);
    CHECK(g.all().size() == 512);
    g.marks.setDetail(0.25f);
    CHECK(g.marks.count().surfaces == 64);
    g.marks.update(1.0f);
    CHECK(g.all().size() == 64);
    // They stay for minutes, not for ever.
    for (int i = 0; i < 5 * 60; ++i) g.marks.update(1.0f);
    CHECK(g.marks.count().surfaces == 64);
    for (int i = 0; i < 2 * 60; ++i) g.marks.update(1.0f);
    CHECK(g.all().empty());
}

TEST_CASE("a mark lies flat on what it hit, and far ones and those behind you are left out") {
    Ground0 g;
    for (const vec3& n : {vec3(0, 1, 0), vec3(0, -1, 0), vec3(1, 0, 0), glm::normalize(vec3(1, 2, -3))}) {
        g.marks.clear();
        g.marks.bullet({0, 0, 0}, n, Ground::Concrete, 0.075f);
        const DecalInstance d = g.all().front();
        CHECK(glm::length(glm::cross(vec3(d.acrossHalfWidth), vec3(d.alongHalfLength)) - n) < 1.0e-4f);
        CHECK(glm::length(vec3(d.acrossHalfWidth)) == doctest::Approx(1.0f));
    }
    CHECK(g.marks.seen({0, 0, 5}, {0, 0, -1}, 0.8f).size() == 1);
    CHECK(g.marks.seen({0, 0, 5}, {0, 0, 1}, 0.8f).empty());
    CHECK(g.marks.seen({0, 0, 200}, {0, 0, -1}, 0.8f).empty());
}

TEST_CASE("footprints: left and right mirrored, toes where the foot points, gone after about a minute") {
    Ground0 g;
    g.marks.step({0, 0, 0}, 0.5f, {0, 1, 0}, true);
    g.marks.step({0.2f, 0, 0}, 0.5f, {0, 1, 0}, false);
    const auto d = g.all();
    REQUIRE(d.size() == 2);
    CHECK((d[0].uv.x > d[0].uv.z) != (d[1].uv.x > d[1].uv.z));
    for (const DecalInstance& f : d) {
        CHECK(glm::dot(vec3(f.alongHalfLength), yawForward(0.5f)) > 0.999f);
        CHECK(f.uv.y > f.uv.w); // the heel is at the bottom of the picture
    }
    for (int i = 0; i < 30; ++i) g.marks.update(1.0f);
    CHECK(g.all()[0].centerStrength.w == doctest::Approx(d[0].centerStrength.w));
    for (int i = 0; i < 25; ++i) g.marks.update(1.0f);
    CHECK(g.all()[0].centerStrength.w < 0.6f * d[0].centerStrength.w);
    for (int i = 0; i < 25; ++i) g.marks.update(1.0f);
    CHECK(g.all().empty());
}

TEST_CASE("tyre tracks are laid by distance: the same at any frame rate and speed") {
    std::vector<DecalInstance> first;
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        for (const float speed : {0.5f, 4.0f}) {
            CAPTURE(fps);
            CAPTURE(speed);
            Ground0 g;
            g.drive({0, 0, 0}, {0, 0, -1}, 10.02f, speed, fps);
            CHECK(g.metres() == doctest::Approx(10.0f).epsilon(0.01));
            CHECK(g.marks.count().tracks >= 9);
            CHECK(g.marks.count().tracks <= 11);
            const auto d = g.all();
            if (first.empty()) first = d;
            REQUIRE(std::abs(static_cast<int>(d.size()) - static_cast<int>(first.size())) <= 1);
            for (size_t i = 0; i + 2 < std::min(d.size(), first.size()); ++i) CHECK(glm::length(vec3(d[i].centerStrength) - vec3(first[i].centerStrength)) < 0.08f * static_cast<float>(i + 1));
        }
    }
    Ground0 still; // a wheel that stands leaves nothing, for however long
    for (int i = 0; i < 1000; ++i) still.marks.roll({1, 0, {0, 0, 0}});
    CHECK(still.all().empty());
}

TEST_CASE("a track goes round a bend without a gap or a double part, and its picture runs on") {
    for (const float radius : {0.8f, 3.0f}) {
        CAPTURE(radius);
        Ground0 g;
        for (float a = 0.0f; a < 4.0f; a += 0.02f / radius) g.marks.roll({1, 0, vec3(std::cos(a), 0, std::sin(a)) * radius, 0.22f});
        g.lift();
        int holes = 0, twice = 0, places = 0;
        for (float a = 0.1f; a < 3.8f; a += 0.013f)
            for (const float off : {-0.07f, 0.0f, 0.07f}) {
                const int n = g.over(vec3(std::cos(a), 0, std::sin(a)) * (radius + off));
                ++places, holes += n == 0, twice += n > 1;
            }
        CHECK(places > 500);
        CHECK(holes == 0);
        CHECK(twice == 0);
        const auto d = g.all();
        for (size_t i = 1; i < d.size(); ++i) {
            const float jump = d[i].uv.y - d[i - 1].uv.w;
            CHECK(std::abs(jump - std::round(jump)) < 1.0e-3f);
            CHECK(d[i].centerStrength.w == doctest::Approx(d[i - 1].shape.w)); // as strong on both sides of the joint
        }
        CHECK(d.front().centerStrength.w == 0.0f); // fades in, and out
        CHECK(d.back().shape.w == 0.0f);
    }
}

TEST_CASE("a wheel in a track that is there leaves none, one beside it does") {
    Ground0 g;
    g.drive({0, 0, 0}, {0, 0, -1}, 8.0f, 2.0f, 60.0f);
    g.lift();
    const size_t one = g.marks.count().tracks;
    g.drive({0.01f, 0, 0}, {0, 0, -1}, 7.8f, 2.0f, 60.0f, 1, 1);
    g.drive({0.0f, 0, -7.8f}, {0, 0, 1}, 7.6f, 2.0f, 60.0f, 2, 0); // and back again
    CHECK(g.marks.count().tracks == one);
    CHECK(g.over({0, 0, -4.0f}) == 1);
    g.drive({0.4f, 0, 0}, {0, 0, -1}, 8.0f, 2.0f, 60.0f, 1, 2);
    CHECK(g.marks.count().tracks >= 2 * one - 2);
    g.drive({-1, 0, -4.0f}, {1, 0, 0}, 1.8f, 2.0f, 60.0f, 3, 0); // across it: both show
    CHECK(g.over({0, 0, -4.0f}) == 2);
}

TEST_CASE("tracks: a cap, oldest first; put somewhere else a wheel starts anew") {
    Ground0 g;
    for (int i = 0; i < 30; ++i) {
        g.drive({static_cast<float>(i), 0, 0}, {0, 0, -1}, 25.0f, 5.0f, 60.0f);
        CHECK(g.marks.count().tracks <= 512);
        g.marks.update(0.1f);
    }
    for (int i = 0; i < 20; ++i) g.marks.update(0.1f);
    CHECK(g.marks.count().tracks == 512);
    CHECK(g.over({0, 0, -5.5f}) == 0);
    CHECK(g.over({28, 0, -5.5f}) == 1);
    for (const DecalInstance& d : g.all()) CHECK(d.alongHalfLength.w < 0.6f); // none from one line's end to the next one's start
}

TEST_CASE("the sea washes footprints and tracks away, and leaves what is higher") {
    Ground0 g;
    g.marks.step({0, 0.0f, 0}, 0.0f, {0, 1, 0}, true);
    g.marks.step({0, 1.0f, 0}, 0.0f, {0, 1, 0}, true);
    g.drive({1, 0, 0}, {0, 0, -1}, 5.0f, 2.0f, 60.0f);
    g.lift();
    g.drive({1, 1, 0}, {0, 0, -1}, 5.0f, 2.0f, 60.0f, 2);
    g.lift(2);
    g.marks.bullet({0, 0, 0}, {0, 1, 0}, Ground::Concrete, 0.075f);
    const size_t tracks = g.marks.count().tracks;
    g.marks.wash(0.5f);
    CHECK(g.marks.count().feet == 1);
    CHECK(g.marks.count().tracks == tracks / 2);
    CHECK(g.marks.count().surfaces == 1); // a hole in concrete stays
    for (int i = 0; i < 20; ++i) g.marks.update(0.1f);
    for (const DecalInstance& d : g.all())
        if (d.uv.x > 0.5f) CHECK(d.centerStrength.y > 0.9f);
}

TEST_CASE("a mark on a robot sticks to the plate that was hit, moves with it and goes with it") {
    Fight f;
    Robot& d = f.add(RobotKind::Drover, {-42, 0, -37}, kEast, kOpen);
    f.run(0.5f);
    Marks marks;
    marks.begin(f.world);
    // A shot at its nose, which looks east.
    const RayHit hit = f.physics.raycast(Ray{d.position() + vec3(3.0f, 0.865f, 0.0f), vec3(-1, 0, 0)}, 5.0f, kLayerRobotPart);
    REQUIRE(hit);
    const HitShape shape = f.world.get<HitShape>(hit.entity);
    REQUIRE(shape.part == f.part(d, "plate_hull_F"));
    marks.machine(hit.point, {1, 0, 0}, true, 0.05f);
    REQUIRE(marks.count().machines == 1);
    const auto where = [&] { return marks.seen(d.position() + vec3(0, 3, 0), vec3(0.0f), 0.0f).front(); };
    const DecalInstance before = where();
    CHECK(glm::length(vec3(before.centerStrength) - hit.point) < 0.002f);
    CHECK(glm::cross(vec3(before.acrossHalfWidth), vec3(before.alongHalfLength)).x > 0.97f); // the plate's own side
    const vec3 stood = d.position();
    d.alert(f.ctx, {-22, 0, -37});
    f.run(2.0f);
    marks.update(2.0f);
    const vec3 moved = vec3(where().centerStrength) - vec3(before.centerStrength), drove = d.position() - stood;
    CHECK(glm::length(drove) > 1.0f);
    CHECK(glm::length(moved - drove) < 0.25f); // it sways, and turns a little
    marks.machine(d.position() + vec3(0, 5, 0), {1, 0, 0}, true, 0.05f); // nothing of a robot there
    CHECK(marks.count().machines == 1);
    // With its belly hit too, only the plate's goes when the plate does.
    const RayHit belly = f.physics.raycast(Ray{d.position() + vec3(0, 0.1f, 0), vec3(0, 1, 0)}, 3.0f, kLayerRobotPart);
    REQUIRE(belly);
    REQUIRE(f.world.get<HitShape>(belly.entity).part != shape.part);
    marks.machine(belly.point, {0, -1, 0}, false, 0.05f);
    CHECK(marks.count().machines == 2);
    f.hit(d, "plate_hull_F", 10000.0f);
    f.run(0.5f);
    marks.update(kDt);
    CHECK(marks.count().machines == 1);
    d.remove(f.ctx);
    marks.update(kDt);
    CHECK(marks.count().machines == 0);
    for (int i = 0; i < 100; ++i) marks.machine(f.world.create(Transform{}), {0, 0, 0}, {0, 1, 0}, true, 0.05f);
    CHECK(marks.count().machines == 64);
}
