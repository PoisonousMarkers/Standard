#include "ExitMotion.h"
#include "PlayerModel.h"
#include <algorithm>
#include <doctest/doctest.h>

using namespace wl;

TEST_CASE("exits: car lowers, boat approaches on the water, each carries the runner away") {
    for (ExitKind kind : {ExitKind::Skip, ExitKind::Boat}) {
        ExitPlace e;
        e.kind = kind;
        e.board = {7.0f, -3.0f, 1.0f};
        const float sea = kind == ExitKind::Skip ? -5.0f : 2.0f;
        const vec3 deck = ridePosition(e, sea, 0.0f, -1.0f);
        CHECK(deck.y == std::max(sea, e.board.y));
        CHECK(glm::distance(deck, ridePosition(e, sea, 4.0f, -1.0f)) > 8.0f);
        CHECK(glm::distance(deck, ridePosition(e, sea, 0.0f, 0.95f)) < 0.001f);
        PlayerPose p;
        auto m = exitFilm(e, 1, sea, 0.72f);
        m.pose(e, sea, p);
        CHECK(p.search.kind == SearchView::Kind::Control);
        CHECK(p.search.id == 1);
        m = exitFilm(e, 1, sea, 7.9f);
        p = PlayerPose{};
        m.pose(e, sea, p);
        const vec3 ride = ridePosition(e, sea, m.until, m.left);
        CHECK(glm::distance(deck, ride) > 6.0f);
        CHECK(glm::distance(p.feet, ride) < 0.23f);
    }
}

TEST_CASE("exits: the gate and hatch close after the runner clears them") {
    ExitPlace e;
    e.board = {0.0f, 0.0f, 1.0f};
    for (ExitKind kind : {ExitKind::Gate, ExitKind::Hatch}) {
        e.kind = kind;
        const auto open = [&](float seconds) {
            const auto m = exitFilm(e, 0, -5.0f, seconds);
            return kind == ExitKind::Gate ? m.gate() : m.lid();
        };
        CHECK(open(0.0f) == 0.0f);
        CHECK(open(1.8f) == 1.0f);
        CHECK(open(3.39f) == 0.0f);
        PlayerPose p;
        exitFilm(e, 0, -5.0f, 3.39f).pose(e, -5.0f, p);
        if (kind == ExitKind::Gate) CHECK(p.feet.z < -3.0f);
        else CHECK(p.feet.y < -2.0f);
    }
}
