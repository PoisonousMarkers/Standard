#include "ExitMotion.h"
#include "PlayerModel.h"
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>

using namespace wl;

namespace {
ExitPlace culvert() {
    ExitPlace e;
    e.kind = ExitKind::Breach;
    e.at = {-200.0f, 4.0f, 56.0f};
    e.yaw = -0.5f * math::kPi;
    e.board = {-198.75f, 4.0f, 56.0f};
    return e;
}
} // namespace

TEST_CASE("West Culvert: both hands follow the bar and both boots brace for the lift") {
    const ExitPlace e = culvert();
    PlayerPose p;
    const auto start = exitFilm(e, 3, 0.0f, 0.0f);
    CHECK(start.grille() == 0.0f);
    start.pose(e, 0.0f, p);
    CHECK(glm::distance(p.feet, e.board) < 0.02f);
    CHECK(glm::dot(yawForward(p.yaw), yawForward(e.yaw)) < -0.999f);
    const auto brace = exitFilm(e, 3, 0.0f, 0.92f);
    brace.pose(e, 0.0f, p);
    CHECK(brace.grille() == 0.0f);
    CHECK(p.crouch > 0.95f);
    const auto planted = p.boots;
    for (float t : {0.56f, 0.71f, 0.85f, 0.99f}) {
        const auto m = exitFilm(e, 3, 0.0f, t + 0.4f);
        m.pose(e, 0.0f, p);
        REQUIRE(p.search.handles.has_value());
        CHECK(p.search.id == 3);
        CHECK(p.search.kind == SearchView::Kind::Control);
        const vec3 bar = e.at + vec3(0.18f, 0.48f + 1.54f * m.grille(), 0.0f);
        CHECK(glm::distance(p.search.at, bar) < 0.001f);
        CHECK(glm::distance(p.search.handles->span, vec3(0, 0, -0.235f)) < 0.001f);
        for (size_t i = 0; i < 2; ++i)
            CHECK(glm::distance(p.boots[i].at, planted[i].at) < 0.001f);
    }
}

TEST_CASE("West Culvert: pass under a fully raised screen then close behind the pack") {
    const ExitPlace e = culvert();
    ExitMotion m;
    m.index = 3;
    // Start from a corner of the live trigger. A cut must never put a boot in the pier.
    m.start = e.at + vec3(0.48f, 0.1f, 1.32f);
    PlayerPose p;
    vec3 previous = m.start;
    int crossing = 0;
    for (int frame = 0; frame <= 180; ++frame) {
        m.left = float(frame) / 60.0f;
        m.pose(e, 0.0f, p);
        vec3 eye, look;
        m.view(e, 0.0f, eye, look);
        CHECK(eye.x > e.at.x + 1.4f);
        CHECK(look.x < eye.x);
        if (frame) CHECK(glm::distance(p.feet, previous) < 0.05f);
        previous = p.feet;
        CHECK(p.boots[0].weight == 1.0f);
        CHECK(p.boots[1].weight == 1.0f);
        CHECK(std::min(p.boots[0].at.y, p.boots[1].at.y) == doctest::Approx(e.at.y + 0.009f));
        for (const auto& boot : p.boots)
            CHECK(std::abs(boot.at.z - e.at.z) < 0.75f);
        if (std::abs(p.feet.x - e.at.x) < 0.46f) {
            ++crossing;
            CHECK(p.crouch > 0.99f);
            CHECK(m.grille() == 1.0f);
            CHECK_FALSE(p.search.handles.has_value());
        }
    }
    CHECK(crossing > 20);
    CHECK(m.grille() == 0.0f);
    for (const auto& boot : p.boots) CHECK(boot.at.x < e.at.x - 1.4f);
}

TEST_CASE("West Culvert: keep the live crouch through the camera cut") {
    const auto e = culvert();
    ExitMotion m;
    m.index = 3;
    m.start = e.at + vec3(1.25f, 0.0f, 0.48f);
    PlayerPose p;
    for (int frame = 0; frame <= 30; ++frame) {
        m.left = static_cast<float>(frame) / 60.0f;
        m.pose(e, 0.0f, p);
        CHECK(p.crouch > 0.95f);
        CHECK(glm::distance(m.start, p.feet) < 0.75f);
    }
}
