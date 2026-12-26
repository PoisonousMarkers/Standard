#include "ExitMotion.h"
#include "PlayerModel.h"
#include <cmath>
#include <doctest/doctest.h>

using namespace wl;

namespace {
ExitPlace northHoist() {
    ExitPlace e;
    e.kind = ExitKind::Hoist;
    e.at = {80, 4, -202};
    e.board = {78.55f, 4, -203.35f};
    e.yaw = math::kPi;
    return e;
}
} // namespace

TEST_CASE("exits: North Hoist plunger stays under the palm and springs back") {
    const auto e = northHoist();
    for (float seconds : {0.56f, 0.74f, 0.88f, 1.02f}) {
        const auto m = exitFilm(e, 4, -5.0f, seconds);
        PlayerPose p;
        m.pose(e, -5.0f, p);
        CHECK(p.search.contact == SearchView::Contact::PushDown);
        CHECK(p.search.id == 4);
        CHECK(glm::distance(p.search.at, e.at + vec3(0, 1.31f - 0.05f * m.hoistPress(), 0)) < 0.001f);
        CHECK(glm::distance(p.feet, p.search.at - 1.31f * math::kUp) < 0.68f);
    }
    CHECK(exitFilm(e, 4, -5.0f, 0.74f).hoistPress() == 1.0f);
    CHECK(exitFilm(e, 4, -5.0f, 1.02f).hoistPress() == 0.0f);
}

TEST_CASE("exits: North Hoist boots clear the sill and one stays planted throughout boarding") {
    const auto e = northHoist();
    for (float approach : {1.28f, 1.58f}) {
        auto m = exitFilm(e, 4, -5.0f, 5.0f);
        m.start = e.board + vec3(0, 0, approach);
        for (int frame = 0; frame <= 94; ++frame) {
            m.left = static_cast<float>(frame) / 100.0f;
            PlayerPose p;
            m.pose(e, -5.0f, p);
            CHECK(m.hoistHeight() == 0.0f);
            bool planted = false;
            for (const auto& boot : p.boots) {
                const vec3 sole = boot.at - e.board;
                if (sole.z < 1.13f) CHECK(sole.y > 0.159f);
                if (std::abs(sole.y - (sole.z < 0.95f ? 0.16f : 0.0f)) < 0.001f) planted = true;
            }
            CHECK(planted);
        }
    }
}

TEST_CASE("exits: North Hoist lifts both boots and grip together to meet the bridge") {
    const auto e = northHoist();
    CHECK(exitFilm(e, 4, -5.0f, 0.0f).hoistHeight() == 9.0f);
    CHECK(exitFilm(e, 4, -5.0f, 4.65f).hoistHeight() == 0.0f);
    float previous = 0.0f;
    for (int frame = 0; frame <= 120; ++frame) {
        const auto m = exitFilm(e, 4, -5.0f, 6.0f + static_cast<float>(frame) / 60.0f);
        PlayerPose p;
        m.pose(e, -5.0f, p);
        const vec3 floor = e.board + math::kUp * (0.16f + m.hoistHeight());
        CHECK(m.hoistHeight() >= previous);
        previous = m.hoistHeight();
        CHECK(p.search.handles.has_value());
        CHECK(glm::distance(p.search.at, floor + vec3(-0.48f, 1.36f, -0.60f)) < 0.001f);
        CHECK(glm::distance(p.search.at, p.feet + 1.36f * math::kUp) < 0.64f);
        CHECK(glm::distance(p.boots[0].at, floor + vec3(-0.34f, 0, -0.24f)) < 0.001f);
        CHECK(glm::distance(p.boots[1].at, floor + vec3(0, 0, 0.02f)) < 0.001f);
        for (const auto& boot : p.boots) CHECK(boot.weight == 1.0f);
    }
    CHECK(previous == 9.0f);
}
