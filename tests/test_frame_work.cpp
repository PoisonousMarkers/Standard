// What keeps a frame's work small: matrices worked out once, bodies that stay, work done ahead.
#include <doctest/doctest.h>
#include "core/Jobs.h"
#include "physics/PhysicsWorld.h"
#include "scene/World.h"
#include <atomic>
#include <stdexcept>

using namespace sd;

namespace {
constexpr float kDt = 1.0f / 60.0f;

float apart(const mat4& a, const mat4& b) {
    float most = 0.0f;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) most = std::max(most, std::abs(a[c][r] - b[c][r]));
    return most;
}
} // namespace

TEST_CASE("a Transform's matrix is translation, rotation, scale; affineMul is the product") {
    const Transform t{{1.0f, -2.0f, 3.0f}, glm::angleAxis(0.7f, glm::normalize(vec3(1, 2, 3))), {2.0f, 0.5f, -1.5f}};
    const mat4 slow = glm::scale(glm::translate(mat4(1.0f), t.position) * glm::mat4_cast(t.rotation), t.scale);
    CHECK(apart(t.matrix(), slow) < 1e-6f);
    const Transform u{{-4.0f, 0.3f, 9.0f}, glm::angleAxis(-2.1f, vec3(0, 1, 0)), vec3(0.8f)};
    CHECK(apart(affineMul(t.matrix(), u.matrix()), t.matrix() * u.matrix()) < 1e-5f);
}

TEST_CASE("WorldMatrices says what the World says, for every link of a chain, asked in any order") {
    World w;
    std::vector<Entity> chain;
    for (int i = 0; i < 90; ++i) {
        const float f = static_cast<float>(i);
        const Entity e = w.create(Transform{{0.1f * f, 0.2f, -0.3f}, glm::angleAxis(0.05f * f, vec3(0, 0, 1)), vec3(1.0f + 0.001f * f)});
        if (i % 30) w.setParent(e, chain.back(), false);
        chain.push_back(e);
    }
    const Entity bare = w.create(Transform{});
    w.remove<Transform>(bare); // has a place in the hierarchy, but none in the world
    const Entity under = w.create(Transform{{5, 6, 7}});
    w.setParent(under, bare, false);
    chain.push_back(under);
    w.snapshotTransforms();
    for (const Entity e : chain) w.get<Transform>(e).position.x += 0.25f;
    WorldMatrices at;
    for (const float alpha : {-1.0f, 0.0f, 0.4f, 1.0f}) {
        at.begin(w, alpha);
        for (size_t i = chain.size(); i-- > 0;) {
            const mat4 one = alpha < 0.0f ? w.worldMatrix(chain[i]) : w.interpolatedWorldMatrix(chain[i], alpha);
            CHECK(apart(at(chain[i]), one) < 1e-4f);
        }
    }
    // Another moment, another answer.
    w.get<Transform>(chain[0]).position.y += 3.0f;
    at.begin(w);
    CHECK(apart(at(chain[29]), w.worldMatrix(chain[29])) < 1e-4f);
}

TEST_CASE("a part that hangs on something turning keeps its body") {
    World w;
    PhysicsWorld physics(w);
    const Entity hub = w.create(Transform{});
    const Entity arm = w.create(Transform{{2.0f, 0.0f, 0.0f}, {1, 0, 0, 0}, {0.3f, 0.7f, 1.1f}});
    w.setParent(arm, hub, false);
    RigidBody body;
    body.type = RigidBody::Type::Kinematic;
    w.add<RigidBody>(arm, body);
    w.add<CollisionShape>(arm, CollisionShape::box(vec3(0.5f)));
    physics.step(kDt);
    for (int i = 1; i < 60; ++i) {
        w.get<Transform>(hub).rotation = glm::angleAxis(0.02f * static_cast<float>(i), glm::normalize(vec3(0.2f, 1.0f, 0.1f)));
        physics.step(kDt);
        // It is swept there: a body made anew in this step would stand still.
        CHECK(glm::length(physics.linearVelocity(arm)) > 1.0f);
        const RayHit hit = physics.raycast({vec3(w.worldMatrix(arm)[3]) + vec3(0, 5, 0), {0, -1, 0}}, 10.0f);
        CHECK(hit.entity == arm);
    }
    // A real change of scale still makes another body.
    w.get<Transform>(hub).rotation = quat(1, 0, 0, 0);
    w.get<Transform>(arm).scale = vec3(0.3f, 4.0f, 1.1f);
    physics.step(kDt);
    const RayHit hit = physics.raycast({vec3(w.worldMatrix(arm)[3]) + vec3(0, 9, 0), {0, -1, 0}}, 20.0f);
    REQUIRE(hit);
    CHECK(hit.distance == doctest::Approx(7.0f));
}

TEST_CASE("work ahead: done once, by a worker or by whoever needs it first") {
    AheadJob none;
    none.finish(); // nothing was asked for
    std::atomic<int> times{0};
    {
        AheadJob alone;
        alone.start(nullptr, [&] { ++times; });
        CHECK(times == 0);
        alone.finish();
        alone.finish();
        CHECK(times == 1);
    }
    JobSystem jobs(2);
    for (int i = 0; i < 300; ++i) {
        AheadJob job;
        job.start(&jobs, [&] { ++times; });
        job.finish();
        CHECK(times == 2 + i);
    }
    // What goes wrong in it comes out where it is needed, once, and nobody waits for ever.
    for (JobSystem* const with : {static_cast<JobSystem*>(nullptr), &jobs}) {
        AheadJob job;
        job.start(with, [] { throw std::runtime_error("no room"); });
        CHECK_THROWS_AS(job.finish(), std::runtime_error);
        job.finish();
    }
}
