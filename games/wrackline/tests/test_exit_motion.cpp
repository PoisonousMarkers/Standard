#include "ExitMotion.h"
#include "PlayerModel.h"
#include "Footwork.h"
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

TEST_CASE("exits: planted boots travel with the moving deck") {
    for (ExitKind kind : {ExitKind::Skip, ExitKind::Boat}) {
        ExitPlace e;
        e.kind = kind;
        Footwork boots;
        Gait g;
        MotionTuning tuning;
        std::array<vec3, 2> local;
        for (int frame = 0; frame < 60; ++frame) {
            g.feet = ridePosition(e, -1.0f, 0.0f, 1.0f + static_cast<float>(frame) / 30.0f);
            boots.step(g, tuning, 1.0f / 30.0f);
            for (int s = 0; s < 2; ++s) {
                const vec3 contact = boots.foot(s).at - g.feet;
                if (!frame) local[static_cast<size_t>(s)] = contact;
                CHECK(glm::distance(contact, local[static_cast<size_t>(s)]) < 0.001f);
            }
        }
    }
}

TEST_CASE("exits: the free hand targets the moving plate and the bell grip") {
    ExitPlace e;
    e.board = {0.0f, 0.0f, 1.8f};
    for (ExitKind kind : {ExitKind::Gate, ExitKind::Boat}) {
        e.kind = kind;
        const auto m = exitFilm(e, 2, 0.0f, 0.94f);
        PlayerPose p;
        m.pose(e, 0.0f, p);
        CHECK(p.search.kind == SearchView::Kind::Control);
        CHECK(p.search.at == (kind == ExitKind::Gate ? m.gateButton(e) : m.bellGrip(e, 0.0f)));
        CHECK(glm::distance(p.search.at, p.feet + 1.4f * math::kUp) < 0.70f);
    }
}
