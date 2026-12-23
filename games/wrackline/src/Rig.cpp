#include "Rig.h"
#include <string>

namespace wl {

namespace {
constexpr std::string_view kMainNames[Rig::kMain] = {"pelvis", "chest", "head", "thigh_L", "thigh_R", "shin_L", "shin_R", "foot_L", "foot_R", "arm_L", "arm_R", "fore_L", "fore_R", "hand_L", "hand_R"};
constexpr std::string_view kMoreNames[Rig::kMore] = {"spine", "spine2", "neck", "clav_L", "clav_R", "arm_twist_L", "arm_twist_R", "elbow_L", "elbow_R", "fore_twist_L", "fore_twist_R",
                                                     "thumb1_L", "thumb1_R", "thumb2_L", "thumb2_R", "index1_L", "index1_R", "index2_L", "index2_R", "grip1_L", "grip1_R", "grip2_L", "grip2_R",
                                                     "thigh_twist_L", "thigh_twist_R", "knee_L", "knee_R", "toe_L", "toe_R", "pack", "hose", "pouch_L", "pouch_R"};
const quat kStraight(1, 0, 0, 0);

quat between(const quat& a, const quat& b, float t) { return glm::slerp(a, glm::dot(a, b) < 0.0f ? -b : b, t); }
quat part(const quat& turn, float t) { return between(kStraight, turn, t); }
} // namespace

std::string_view Rig::name(More j) { return kMoreNames[j]; }
std::string_view Rig::name(Main j) { return kMainNames[j]; }

quat twistAbout(const quat& turn, const vec3& axis) {
    const vec3 v = axis * glm::dot(vec3(turn.x, turn.y, turn.z), axis);
    const quat t(turn.w, v.x, v.y, v.z);
    const float l = glm::length(t);
    return l > 1e-5f ? t / l : kStraight;
}

bool Rig::take(const Skeleton& skeleton) {
    m_ready = false;
    std::vector<mat4> at;
    computeJointMatrices(skeleton, skeleton.restPose(), at);
    const auto find = [&](std::string_view n, vec3& to) {
        const int j = skeleton.find(n);
        if (j >= 0) to = vec3(at[static_cast<size_t>(j)][3]);
        return j >= 0;
    };
    for (size_t i = 0; i < m_main.size(); ++i)
        if (!find(kMainNames[i], m_main[i])) return false;
    for (size_t i = 0; i < m_more.size(); ++i)
        if (!find(kMoreNames[i], m_more[i])) return false;
    return m_ready = true;
}

std::array<JointFrame, Rig::kMore> Rig::solve(const std::array<JointFrame, kMain>& main, const RigLife& life) const {
    std::array<JointFrame, kMore> out;
    // Where a joint sits on the one that carries it.
    const auto on = [&](More j, Main parent) { return main[parent].point(m_more[j] - m_main[parent]); };
    const JointFrame &pelvis = main[Pelvis], &chest = main[Chest], &head = main[Head];

    // The back bends a third at each joint.
    out[Spine] = {on(Spine, Pelvis), between(pelvis.turn, chest.turn, 0.34f)};
    out[Spine2] = {(out[Spine].point(m_more[Spine2] - m_more[Spine]) + chest.point(m_more[Spine2] - m_main[Chest])) * 0.5f, between(pelvis.turn, chest.turn, 0.67f)};
    out[Neck] = {on(Neck, Chest), between(chest.turn, head.turn, 0.45f)};

    for (const size_t s : {size_t(0), size_t(1)}) {
        const auto m = [s](Main j) { return static_cast<Main>(static_cast<size_t>(j) + s); };
        const auto k = [s](More j) { return static_cast<More>(static_cast<size_t>(j) + s); };
        const JointFrame &arm = main[m(ArmL)], &fore = main[m(ForeL)], &hand = main[m(HandL)], &thigh = main[m(ThighL)], &shin = main[m(ShinL)], &foot = main[m(FootL)];

        // The collarbone points at the shoulder, wherever the pose has put that.
        JointFrame& clav = out[k(ClavL)];
        clav.at = on(k(ClavL), Chest);
        const vec3 was = glm::normalize(m_main[m(ArmL)] - m_more[k(ClavL)]), is = glm::inverse(chest.turn) * (arm.at - clav.at);
        clav.turn = chest.turn * (glm::length(is) > 1e-4f ? glm::rotation(was, glm::normalize(is)) : kStraight);

        // Twist joints give back most of what a limb rolls against the body, so the cloth there doesn't wring.
        const vec3 upper = glm::normalize(m_main[m(ForeL)] - m_main[m(ArmL)]), lower = glm::normalize(m_main[m(HandL)] - m_main[m(ForeL)]);
        const vec3 leg = glm::normalize(m_main[m(ShinL)] - m_main[m(ThighL)]);
        const quat rollArm = twistAbout(glm::inverse(clav.turn) * arm.turn, upper);
        out[k(ArmTwistL)] = {arm.point(m_more[k(ArmTwistL)] - m_main[m(ArmL)]), arm.turn * part(glm::inverse(rollArm), 0.75f)};
        const quat rollThigh = twistAbout(glm::inverse(pelvis.turn) * thigh.turn, leg);
        out[k(ThighTwistL)] = {thigh.point(m_more[k(ThighTwistL)] - m_main[m(ThighL)]), thigh.turn * part(glm::inverse(rollThigh), 0.75f)};
        const quat rollHand = twistAbout(glm::inverse(fore.turn) * hand.turn, lower);
        out[k(ForeTwistL)] = {fore.point(m_more[k(ForeTwistL)] - m_main[m(ForeL)]), fore.turn * part(rollHand, 0.65f)};
        out[k(ElbowL)] = {fore.at, between(arm.turn, fore.turn, 0.5f)};
        out[k(KneeL)] = {shin.at, between(thigh.turn, shin.turn, 0.5f)};

        // Fingers close towards the palm, which looks down in the file; the thumb comes across.
        const float out1 = s ? 1.0f : -1.0f;
        const HandShape& shape = life.hands[s];
        const auto finger = [&](More first, More second, float closed, float a, float b) {
            const quat one = glm::angleAxis(-out1 * a * closed, vec3(0, 0, 1)), two = glm::angleAxis(-out1 * b * closed, vec3(0, 0, 1));
            JointFrame &f = out[k(first)], &g = out[k(second)];
            f = {hand.point(m_more[k(first)] - m_main[m(HandL)]), hand.turn * one};
            g = {f.point(m_more[k(second)] - m_more[k(first)]), f.turn * two};
        };
        finger(Index1L, Index2L, shape.index, math::radians(80.0f), math::radians(105.0f));
        finger(Grip1L, Grip2L, shape.grip, math::radians(80.0f), math::radians(105.0f));
        {
            const vec3 along = glm::normalize(m_more[k(Thumb2L)] - m_more[k(Thumb1L)]), palm = glm::normalize(glm::cross(lower, vec3(0, 0, out1)));
            const vec3 across = glm::normalize(glm::cross(along, palm)); // bends it down over the palm
            JointFrame &f = out[k(Thumb1L)], &g = out[k(Thumb2L)];
            f = {hand.point(m_more[k(Thumb1L)] - m_main[m(HandL)]), hand.turn * glm::angleAxis(math::radians(35.0f) * shape.thumb, across)};
            g = {f.point(m_more[k(Thumb2L)] - m_more[k(Thumb1L)]), f.turn * glm::angleAxis(math::radians(50.0f) * shape.thumb, across)};
        }

        out[k(ToeL)] = {foot.point(m_more[k(ToeL)] - m_main[m(FootL)]), foot.turn * glm::angleAxis(life.toe[s], vec3(1, 0, 0))};
        out[k(PouchL)] = {on(k(PouchL), Pelvis), pelvis.turn * life.pouches[s]};
    }

    out[Pack] = {on(Pack, Chest), chest.turn * life.pack};
    // The middle of the hose: between its two ends, one on the pack and one on the helmet.
    const vec3 byPack = out[Pack].point(m_more[Hose] - m_more[Pack]), byHead = head.point(m_more[Hose] - m_main[Head]);
    out[Hose] = {(byPack * 0.65f + byHead * 0.35f) + life.hose, between(out[Pack].turn, head.turn, 0.35f)};
    return out;
}

} // namespace wl
