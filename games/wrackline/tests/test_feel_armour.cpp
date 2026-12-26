#include "Rig.h"
#include "Skeletons.h"
#include <cmath>
#include <fstream>
#include <iterator>

using namespace wl;

TEST_CASE("armour: the shoulder shell tracks rifle clearance without losing its lift") {
    const ModelData suit = modelFile("wracker");
    Rig rig;
    REQUIRE(rig.take(suit.skeleton));
    std::ifstream file(std::string(WL_DATA_DIR) + "/../models/stage-03/wracker.json");
    REQUIRE(file.good());
    rig.takeOwn(suit.skeleton, readPlates(std::string(std::istreambuf_iterator<char>(file), {})));

    // Hold the arm at each angle, then change its distance from the collarbone without turning it.
    // A fixed-length collarbone alone would leave the plate behind by exactly the change in length.
    const quat yaw = glm::angleAxis(0.83f, math::kUp);
    for (const bool right : {false, true}) {
        const auto arm = right ? Rig::ArmR : Rig::ArmL;
        const auto clav = right ? Rig::ClavR : Rig::ClavL;
        const auto it = std::find(rig.own().begin(), rig.own().end(), right ? "plate_shoulder_R" : "plate_shoulder_L");
        REQUIRE(it != rig.own().end());
        const size_t plate = static_cast<size_t>(it - rig.own().begin());
        const vec3 outward = yaw * glm::normalize(rig.rest(arm) - rig.rest(clav));
        for (float lift : {0.0f, 1.4f}) {
            std::array<JointFrame, Rig::kMain> joints;
            for (size_t i = 0; i < joints.size(); ++i)
                joints[i] = {yaw * rig.rest(static_cast<Rig::Main>(i)), yaw};
            joints[arm].turn = yaw * glm::angleAxis(right ? -lift : lift, vec3(0, 0, 1));
            const auto shell = [&] { return rig.solveOwn(joints, rig.solve(joints, {}), {})[plate]; };
            const JointFrame rest = shell();
            const vec3 liftAtRest = rest.at - joints[arm].at;
            if (lift > 0.0f) CHECK(liftAtRest.y > 0.01f);
            else CHECK(glm::length(liftAtRest) < 0.0001f);
            for (float distance : {-0.008f, 0.030f, 0.065f}) {
                CAPTURE(right);
                CAPTURE(lift);
                CAPTURE(distance);
                joints[arm].at = yaw * rig.rest(arm) + outward * distance;
                const JointFrame moved = shell();
                CHECK(glm::length(moved.at - joints[arm].at - liftAtRest) < 0.0001f);
                CHECK(std::abs(glm::dot(moved.turn, rest.turn)) > 0.9999f);
            }
        }
    }
}
