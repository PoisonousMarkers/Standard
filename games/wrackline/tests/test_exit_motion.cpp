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

TEST_CASE("exits: the shutter clears the pack before the runner crosses the threshold") {
    ExitPlace e;
    e.board = {0.0f, 0.0f, -1.8f};
    for (int frame = 0; frame <= 180; ++frame) {
        const auto m = exitFilm(e, 0, -5.0f, 0.4f + static_cast<float>(frame) / 60.0f);
        PlayerPose p;
        m.pose(e, -5.0f, p);
        if (m.press() > 0.99f) {
            CHECK(p.search.kind == SearchView::Kind::Control);
            CHECK(glm::distance(p.search.at, vec3(0.0f, 1.23f, 0.235f)) < 0.001f);
        }
        if (std::abs(p.feet.z - 0.35f) < 0.47f) CHECK(4.01f * m.gate() > 2.0f);
    }
}

TEST_CASE("exits: the free hand follows the lock and the second boot stays on the collar") {
    ExitPlace e;
    e.kind = ExitKind::Hatch;
    e.yaw = 1.1f;
    for (float time : {0.34f, 0.54f, 0.72f}) {
        const auto m = exitFilm(e, 3, -5.0f, time + 0.4f);
        PlayerPose p;
        m.pose(e, -5.0f, p);
        const vec3 local = glm::angleAxis(-e.yaw, math::kUp) * (p.search.at - e.at);
        const vec3 onBar = glm::inverse(m.lockTurn()) * (local - m.lockCentre());
        CHECK(glm::distance(onBar, vec3(0.26f, 0.04f, 0.0f)) < 0.001f);
    }
    PlayerPose p;
    exitFilm(e, 3, -5.0f, 1.70f).pose(e, -5.0f, p);
    CHECK(glm::distance(p.boots[0].at, e.at) < 0.5f);
    CHECK(glm::distance(p.boots[1].at, e.at) > 0.85f);
    CHECK(std::abs(p.boots[1].at.y - 0.117f) < 0.001f);
}

TEST_CASE("exits: the approach clears the call post and the buoy") {
    for (ExitKind kind : {ExitKind::Skip, ExitKind::Boat}) {
        ExitPlace e;
        e.kind = kind;
        const bool boat = kind == ExitKind::Boat;
        e.board = boat ? vec3(4.6f, 0.0f, 0.0f) : vec3(2.4f, 0.0f, 2.0f);
        for (int frame = 0; frame < 150; ++frame) {
            const auto m = exitFilm(e, 1, 0.0f, static_cast<float>(frame) / 30.0f);
            PlayerPose p;
            m.pose(e, 0.0f, p);
            CHECK(glm::length(vec2(p.feet.x, p.feet.z)) > (boat ? 0.80f : 0.48f));
            if (!boat && m.reaching()) CHECK(std::abs(p.search.at.y - m.skipButton() - 0.10f) < 0.001f);
        }
    }
}

TEST_CASE("exits: both boots clear the gunwale and stay fixed to the travelling deck") {
    for (ExitKind kind : {ExitKind::Skip, ExitKind::Boat}) {
        ExitPlace e;
        e.kind = kind;
        e.yaw = 0.77f;
        e.board = vec3(5.0f, -1.0f, 7.0f);
        const bool boat = kind == ExitKind::Boat;
        for (float side : {-1.0f, 1.0f}) {
            ExitMotion m;
            m.index = 1;
            m.start = e.board + yawRight(e.yaw) * (side * 1.75f) - math::kUp * (boat ? 1.05f : 0.0f);
            std::array<vec3, 2> planted{};
            for (int frame = 0; frame <= 180; ++frame) {
                m.left = static_cast<float>(frame) / 60.0f;
                PlayerPose p;
                m.pose(e, -1.0f, p);
                const vec3 ride = ridePosition(e, -1.0f, 0.0f, m.left);
                for (size_t i = 0; i < 2; ++i) {
                    const vec3 boot = p.boots[i].at - ride;
                    const float x = glm::dot(boot, yawRight(e.yaw)) * side;
                    if (boat && x > 0.95f && x < 1.25f) CHECK(boot.y > 0.616f);
                    if (frame == 69) planted[i] = boot;
                    if (frame >= 69) {
                        CHECK(p.boots[i].weight == 1.0f);
                        CHECK(glm::distance(boot, planted[i]) < 0.001f);
                        CHECK(std::abs(boot.y - (boat ? 0.20f : 0.12f)) < 0.001f);
                    }
                }
                if (!boat && frame >= 69) {
                    CHECK(p.search.contact == SearchView::Contact::Handle);
                    CHECK(std::abs(p.search.at.y - ride.y - 1.89f) < 0.001f);
                }
            }
        }
    }
}

TEST_CASE("exits: live departures start clear of the hull, skip posts, gate jamb and hatch lamp") {
    ExitPlace e;
    e.yaw = 1.17f;
    const vec3 front = yawForward(e.yaw), right = yawRight(e.yaw);
    ExitMotion m;
    m.index = 0;
    for (int frame = 0; frame <= 30; ++frame) {
        m.left = static_cast<float>(frame) / 60.0f;
        e.kind = ExitKind::Boat;
        for (float end : {-1.75f, 0.0f, 1.75f}) {
            m.start = e.board + front * end - math::kUp;
            PlayerPose p;
            m.pose(e, 0.0f, p);
            CHECK(std::abs(glm::dot(p.feet, right)) > 1.32f);
            CHECK(std::abs(glm::dot(p.feet, front)) <= 0.901f);
        }
        e.kind = ExitKind::Skip;
        m.start = 1.26f * (front + right);
        PlayerPose skip;
        m.pose(e, 0.0f, skip);
        CHECK(glm::distance(skip.feet, 1.05f * (front + right)) > 0.60f);
        e.kind = ExitKind::Hatch;
        m.start = -2.5f * front;
        PlayerPose hatch;
        m.pose(e, 0.0f, hatch);
        CHECK(glm::dot(hatch.feet, front) > 0.85f);
        CHECK(glm::length(hatch.velocity) < 1.2f);
        e.kind = ExitKind::Gate;
        e.board = front * 1.8f;
        m.start = front + 1.7f * right;
        PlayerPose gate;
        m.pose(e, 0.0f, gate);
        CHECK(glm::length(gate.velocity) < 3.6f);
        e.board = vec3(0.0f);
    }
}

TEST_CASE("exits: the lanyard travels around the buoy and returns to rest after a far-side pull") {
    ExitPlace e;
    e.kind = ExitKind::Boat;
    ExitMotion m;
    m.index = 1;
    m.start = yawRight(e.yaw) * 1.15f;
    const vec3 rest = m.bellGrip(e, 0.0f);
    vec3 previous = rest;
    for (int frame = 0; frame <= 51; ++frame) {
        m.call = static_cast<float>(frame) / 60.0f;
        const vec3 grip = m.bellGrip(e, 0.0f);
        CHECK(glm::distance(previous, grip) < 0.31f);
        CHECK(glm::length(vec2(grip.x, grip.z)) > 0.72f);
        if (frame == 30) CHECK(grip.x > 0.72f);
        previous = grip;
    }
    CHECK(glm::distance(previous, rest) < 0.001f);
}

TEST_CASE("exits: the gate reach leaves room for the helmet and settles on the button") {
    ExitPlace e;
    e.board = vec3(0.0f, 0.0f, -1.8f);
    Searching search;
    for (int frame = 0; frame <= 60; ++frame) {
        const auto m = exitFilm(e, 0, -1.0f, static_cast<float>(frame) / 60.0f);
        PlayerPose p;
        p.motion.fluid = true;
        m.pose(e, -1.0f, p);
        search.begin(p, 1.0f / 60.0f);
        TrunkPose body;
        search.trunk(body);
        CHECK(body.chest.x < 0.16f);
        CHECK(body.ahead < 0.05f);
        const vec3 shoulder = p.feet + vec3(0.15f, 1.40f, 0.09f);
        Grasp hand;
        hand.at = shoulder - 0.48f * math::kUp;
        HandShape shape{};
        search.work(0, hand, shape, shoulder, 0.68f);
        if (frame >= 56) {
            CHECK(search.holding(0));
            CHECK(glm::distance(hand.at, m.gateButton(e)) < 0.01f);
        }
    }
}

TEST_CASE("exits: the approach camera keeps the runner in frame beside the descending car") {
    ExitPlace e;
    e.kind = ExitKind::Skip;
    e.board = {2.4f, 0.0f, 2.0f};
    for (int frame = 0; frame < 240; ++frame) {
        const auto m = exitFilm(e, 1, 0.0f, static_cast<float>(frame) / 30.0f);
        PlayerPose p;
        m.pose(e, 0.0f, p);
        vec3 eye, look;
        m.view(e, 0.0f, eye, look);
        const vec3 forward = glm::normalize(look - eye);
        const vec3 right = glm::normalize(glm::cross(forward, math::kUp));
        const vec3 toChest = p.feet + 1.15f * math::kUp - eye;
        const float halfHeight = glm::dot(forward, toChest) * std::tan(math::radians(25.0f));
        CHECK(std::abs(glm::dot(toChest, right)) < 0.90f * halfHeight * 16.0f / 9.0f);
        CHECK(std::abs(glm::dot(toChest, glm::cross(right, forward))) < 0.90f * halfHeight);
        if (m.left >= 1.0f) CHECK(eye.y > p.feet.y);
    }
}
