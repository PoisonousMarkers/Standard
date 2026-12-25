// The Locker's ground: a lane as wide as its strip of marks, cover its rockets can't pass, and a way
// round on both sides to its back.
#include "YardWorld.h"
#include <map>

using namespace wl;

namespace {
constexpr float kNorth = -72.0f, kSouth = -60.0f; // the lane's walls, z
constexpr float kEye = 0.69f;                     // the Locker's
const vec3 kBack{-58.0f, 0, -66.0f};              // behind it, where it starts

float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

struct Ground : YardWorld {
    using YardWorld::YardWorld;
    RayHit ray(const vec3& from, const vec3& way, float reach) { return physics.raycast(Ray{from, glm::normalize(way)}, reach, kLayerWorld); }
    bool sees(const vec3& from, const vec3& to) { return !ray(from, to - from, glm::length(to - from)); }
    vec3 eye(size_t point) const { return yard.lockerRoute[point] + vec3(0, kEye, 0); }

    // Everything that stands on it, found by looking straight down.
    struct Block { float height = 0.0f; vec2 min{1.0e9f}, max{-1.0e9f}; };
    std::map<Entity, Block> blocks() {
        std::map<Entity, Block> out;
        for (float x = -59.9f; x < -8.0f; x += 0.2f)
            for (float z = -89.9f; z < -41.0f; z += 0.2f) {
                const RayHit hit = ray({x, 6, z}, {0, -1, 0}, 10.0f);
                REQUIRE(hit); // no hole in the floor
                if (std::abs(hit.point.y) < 0.01f) continue;
                Block& b = out[hit.entity];
                b.height = hit.point.y;
                b.min = glm::min(b.min, vec2(x, z));
                b.max = glm::max(b.max, vec2(x, z));
            }
        return out;
    }
};
} // namespace

TEST_CASE("the Locker's lane is 12 m wide, 20 to 45 m long and open to both sides") {
    Ground g;
    for (const float side : {-1.0f, 1.0f}) {
        CAPTURE(side);
        const float wall = side < 0.0f ? kNorth : kSouth;
        float first = 1.0e9f, last = -1.0e9f, gap = 0.0f;
        int gaps = 0;
        for (float x = -59.95f; x < -8.0f; x += 0.1f) {
            // From a metre inside the lane, above the low cover: the wall is there or it is not.
            const RayHit hit = g.ray({x, 2.0f, wall - side}, {0, 0, side}, 1.5f);
            if (!hit) {
                gap += 0.1f;
                continue;
            }
            CHECK(hit.point.z == doctest::Approx(wall).epsilon(0.0001));
            if (first < 1.0e8f && gap > 0.05f) {
                ++gaps;
                CHECK(gap > 2.5f); // room for the robot too
            }
            gap = 0.0f;
            first = std::min(first, x);
            last = std::max(last, x);
        }
        CHECK(gaps >= 1);
        CHECK(last - first > 20.0f);
        CHECK(last - first < 45.0f);
    }
    CHECK(kSouth - kNorth == doctest::Approx(g.tuning.locker.strip));
}

TEST_CASE("everything that stands on the Locker's ground stops its rockets") {
    Ground g;
    const auto blocks = g.blocks();
    std::vector<Ground::Block> lane;
    for (const auto& [e, b] : blocks) {
        CAPTURE(b.min.x);
        CAPTURE(b.min.y);
        CHECK(b.height > 1.199f);
        CHECK(b.height > g.tuning.locker.rocketHeight);
        CHECK(b.height < 2.6f); // no roofs
        if (b.min.y > kNorth && b.max.y < kSouth) lane.push_back(b);
    }
    // Along the lane: some low, some high, and never far to the next one.
    std::sort(lane.begin(), lane.end(), [](const auto& a, const auto& b) { return a.max.x > b.max.x; });
    REQUIRE(lane.size() >= 4);
    CHECK(std::any_of(lane.begin(), lane.end(), [](const auto& b) { return b.height < 1.25f; }));
    CHECK(std::any_of(lane.begin() + 1, lane.end(), [](const auto& b) { return b.height > 2.4f; })); // besides the one at the start
    for (size_t i = 1; i < lane.size(); ++i) {
        CAPTURE(i);
        const float x = lane[i - 1].min.x - lane[i].max.x, z = 0.5f * (lane[i - 1].min.y + lane[i - 1].max.y - lane[i].min.y - lane[i].max.y);
        CHECK(x > 2.5f);
        CHECK(glm::length(vec2(x, z)) < 8.0f);
    }
    // And on both ways round.
    for (const bool north : {true, false}) {
        CAPTURE(north);
        CHECK(std::count_if(blocks.begin(), blocks.end(), [&](const auto& b) { return north ? b.second.max.y < kNorth - 1.0f : b.second.min.y > kSouth + 1.0f; }) >= 3);
    }
}

TEST_CASE("you start hidden from the Locker, and it sees down the lane") {
    Ground g;
    const vec3 start = g.yard.start(wl::Area::Locker).position;
    CHECK(flat(start, g.yard.lockerRoute[0]) == doctest::Approx(43.0f).epsilon(0.02));
    for (size_t i = 0; i < g.yard.lockerRoute.size(); ++i) {
        CAPTURE(i);
        for (const float y : {0.1f, 0.9f, 1.8f})
            for (const float side : {-0.35f, 0.0f, 0.35f}) CHECK_FALSE(g.sees(g.eye(i), start + vec3(0, y, side)));
    }
    // Out from behind the first block it has a clear line at any distance it fires from.
    for (float x = -17.5f; x > -45.0f; x -= 1.0f) {
        CAPTURE(x);
        CHECK(g.sees(g.eye(0), {x, 1.15f, -66.0f}));
    }
}

TEST_CASE("the Locker's ground is closed in, and open above") {
    Ground g;
    // Above all cover, below the top of the walls.
    for (const vec3& from : {vec3(-34, 4, -65), vec3(-59, 4, -89), vec3(-9, 4, -89), vec3(-59, 4, -42), vec3(-9, 4, -42)})
        for (int i = 0; i < 720; ++i) {
            const float a = math::kTau * (static_cast<float>(i) + 0.5f) / 720.0f;
            const RayHit hit = g.ray(from, {std::cos(a), 0, std::sin(a)}, 90.0f);
            REQUIRE(hit);
            const vec3 p = hit.point;
            const float off = std::min({std::abs(p.x + 60.0f), std::abs(p.x + 8.0f), std::abs(p.z + 90.0f), std::abs(p.z + 41.0f)});
            CHECK(off < 0.02f); // on one of the four walls
            CHECK((p.x > -60.05f && p.x < -7.95f && p.z > -90.05f && p.z < -40.95f));
        }
}

TEST_CASE("the Locker's route and both ways round to its back can be walked") {
    Ground g(true);
    const vec3 start = g.yard.start(wl::Area::Locker).position;
    const auto walk = [&](const vec3& a, const vec3& b, const std::function<bool(const vec3&)>& inside) {
        CAPTURE(b.x);
        CAPTURE(b.z);
        const auto on = g.nav.nearestPoint(b);
        REQUIRE(on);
        CHECK(flat(*on, b) < 0.15f);
        REQUIRE(g.nav.isReachable(a, b));
        const std::vector<vec3> path = g.nav.findPath(a, b);
        REQUIRE(path.size() >= 2);
        float length = 0.0f;
        for (size_t i = 1; i < path.size(); ++i) length += flat(path[i - 1], path[i]);
        CHECK(length < 1.25f * flat(a, b)); // there, not some long way about
        for (const vec3& p : path) CHECK(inside(p));
    };
    const auto anywhere = [](const vec3&) { return true; };
    const auto& route = g.yard.lockerRoute;
    REQUIRE(route.size() >= 3);
    for (size_t i = 0; i < route.size(); ++i) {
        CAPTURE(i);
        CHECK(g.yard.locker.contains(route[i]));
        CHECK(g.nav.isReachable(start, route[i]));
        walk(route[i], route[(i + 1) % route.size()], anywhere);
    }
    // Down the lane, then beside it on either side without coming into it.
    walk(start, kBack, [](const vec3& p) { return p.z > kNorth && p.z < kSouth; });
    walk(start, {-10.5f, 0, -78}, anywhere);
    walk({-10.5f, 0, -78}, {-50, 0, -78}, [](const vec3& p) { return p.z < kNorth; });
    walk({-50, 0, -78}, kBack, anywhere);
    walk(start, {-10.5f, 0, -54}, anywhere);
    walk({-10.5f, 0, -54}, {-50, 0, -54}, [](const vec3& p) { return p.z > kSouth; });
    walk({-50, 0, -54}, kBack, anywhere);
}

TEST_CASE("the Locker's ground takes nothing from the other areas") {
    using A = wl::Area;
    YardWorld y;
    for (int i = 0; i < static_cast<int>(A::Count); ++i) {
        CAPTURE(i);
        CHECK(y.yard.areaAt(y.yard.start(static_cast<A>(i)).position) == static_cast<A>(i));
        CHECK_FALSE(std::string(areaName(static_cast<A>(i))).empty());
        CHECK_FALSE(std::string(areaHint(static_cast<A>(i))).empty());
    }
    // Its own corners, and the first step over each border.
    for (const vec3& p : {vec3(-59.5f, 0, -89.5f), vec3(-8.5f, 0, -89.5f), vec3(-59.5f, 0, -41.5f), vec3(-8.5f, 0, -41.5f)}) CHECK(y.yard.areaAt(p) == A::Locker);
    CHECK(y.yard.areaAt({-7.0f, 0, -66}) == A::Locker);
    CHECK(y.yard.areaAt({-6.0f, 0, -66}) == A::Heavy);
    CHECK(y.yard.areaAt({-4.5f, 0, -42}) == A::Heavy);
    CHECK(y.yard.areaAt({-30, 0, -38}) == A::Range); // the other side of its south wall
    for (const vec3& p : y.yard.lockerRoute) CHECK(y.yard.areaAt(p) == A::Locker);
    for (const vec3& p : y.yard.heavyRoute) CHECK(y.yard.areaAt(p) == A::Heavy);
    for (const vec3& p : y.yard.penRoute) CHECK(y.yard.areaAt(p) == A::Pen);
    for (const vec3& p : y.yard.arenaRoute) CHECK(y.yard.areaAt(p) == A::Arena);
    for (const vec3& p : y.yard.targetSpots) CHECK(y.yard.areaAt(p) == A::Range);
    // One bandage here, after all the others.
    const auto& spots = y.yard.bandageSpots;
    CHECK(std::count_if(spots.begin(), spots.end(), [&](const vec3& p) { return y.yard.areaAt(p) == A::Locker; }) == 1);
    CHECK(y.yard.locker.contains(spots.back()));
}
