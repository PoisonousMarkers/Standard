#include "Rig.h"
#include <nlohmann/json.hpp>
#include <algorithm>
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
constexpr std::string_view kFingerNames[HandBends::kFingers] = {"index", "grip", "ring", "little", "thumb"};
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
    for (const size_t s : {size_t(0), size_t(1)}) {
        const auto at1 = [&](More j) { return m_more[static_cast<size_t>(j) + s]; };
        const vec3 lower = glm::normalize(m_main[HandL + s] - m_main[ForeL + s]);
        const std::array<std::array<vec3, 2>, 5> known{{{at1(Index1L), at1(Index2L)}, {at1(Grip1L), at1(Grip2L)}, {at1(Grip1L), at1(Grip2L)}, {at1(Grip1L), at1(Grip2L)}, {at1(Thumb1L), at1(Thumb2L)}}};
        for (size_t f = 0; f < known.size(); ++f) m_fingers[s][f] = {known[f][0], known[f][1], known[f][1] + lower * 0.028f}, m_ownFinger[s][f] = {-1, -1, -1};
    }
    return m_ready = true;
}

void Rig::takeOwn(const Skeleton& skeleton, const std::vector<PlateRule>& rules) {
    m_ownNames.clear(), m_plates.clear();
    if (!m_ready) return;
    std::vector<mat4> at;
    computeJointMatrices(skeleton, skeleton.restPose(), at);
    const auto take = [&](const std::string& name) {
        const int j = skeleton.find(name);
        if (j < 0) return std::pair<int, vec3>{-1, vec3(0.0f)};
        m_ownNames.push_back(name);
        return std::pair<int, vec3>{static_cast<int>(m_ownNames.size()) - 1, vec3(at[static_cast<size_t>(j)][3])};
    };
    for (const size_t s : {size_t(0), size_t(1)})
        for (size_t f = 0; f < std::size(kFingerNames); ++f)
            for (size_t n = f == 2 || f == 3 ? 0 : 2; n < 3; ++n) {
                const auto [own, rest] = take(std::string(kFingerNames[f]) + std::to_string(n + 1) + (s ? "_R" : "_L"));
                m_ownFinger[s][f][n] = own;
                if (own >= 0) m_fingers[s][f][n] = rest;
            }
    const auto known = [&](const std::string& n) {
        if (const auto m = std::find(std::begin(kMainNames), std::end(kMainNames), n); m != std::end(kMainNames)) return static_cast<int>(m - std::begin(kMainNames));
        if (const auto m = std::find(std::begin(kMoreNames), std::end(kMoreNames), n); m != std::end(kMoreNames)) return static_cast<int>(kMain) + static_cast<int>(m - std::begin(kMoreNames));
        return -1;
    };
    for (const PlateRule& r : rules) {
        const int follows = known(r.follows), against = known(r.against);
        if (follows < 0 || against < 0) continue;
        if (const auto [own, rest] = take(r.joint); own >= 0) m_plates.push_back({static_cast<size_t>(own), rest, r, follows, against});
    }
}

HandBends HandBends::from(const HandShape& shape) {
    HandBends b;
    const float one = math::radians(80.0f), two = math::radians(105.0f), three = math::radians(66.0f);
    b.of[0] = {one * shape.index, two * shape.index, three * shape.index};
    for (size_t f = 1; f < 4; ++f) b.of[f] = {one * shape.grip, two * shape.grip, three * shape.grip};
    b.of[kThumb] = {math::radians(35.0f) * shape.thumb, math::radians(50.0f) * shape.thumb, math::radians(45.0f) * shape.thumb};
    return b;
}

std::array<JointFrame, 3> Rig::bones(int which, size_t s, const JointFrame& hand, const std::array<float, 3>& bends) const {
    // Fingers close towards the palm, which looks down in the file; the thumb comes across.
    const std::array<vec3, 3>& rest = m_fingers[s][static_cast<size_t>(which)];
    const float out = s ? 1.0f : -1.0f;
    vec3 axis(0.0f, 0.0f, -out);
    if (which == HandBends::kThumb) {
        const vec3 lower = glm::normalize(m_main[HandL + s] - m_main[ForeL + s]), along = glm::normalize(rest[1] - rest[0]), palm = glm::normalize(glm::cross(lower, vec3(0, 0, out)));
        axis = glm::normalize(glm::cross(along, palm)); // bends it down over the palm
    }
    std::array<JointFrame, 3> b;
    b[0] = {hand.point(rest[0] - m_main[HandL + s]), hand.turn * glm::angleAxis(bends[0], axis)};
    b[1] = {b[0].point(rest[1] - rest[0]), b[0].turn * glm::angleAxis(bends[1], axis)};
    b[2] = {b[1].point(rest[2] - rest[1]), b[1].turn * glm::angleAxis(bends[2], axis)};
    return b;
}

std::array<vec3, 4> Rig::finger(int which, size_t side, const JointFrame& hand, const std::array<float, 3>& bends) const {
    const std::array<JointFrame, 3> b = bones(which, side, hand, bends);
    const std::array<vec3, 3>& rest = m_fingers[side][static_cast<size_t>(which)];
    return {b[0].at, b[1].at, b[2].at, b[2].point((rest[2] - rest[1]) * 0.8f)};
}

std::vector<JointFrame> Rig::solveOwn(const std::array<JointFrame, kMain>& main, const std::array<JointFrame, kMore>& more, const RigLife& life) const {
    std::vector<JointFrame> out(m_ownNames.size());
    for (const size_t s : {size_t(0), size_t(1)})
        for (int f = 0; f < HandBends::kFingers; ++f) {
            const std::array<int, 3>& own = m_ownFinger[s][static_cast<size_t>(f)];
            if (own[0] < 0 && own[1] < 0 && own[2] < 0) continue;
            const std::array<JointFrame, 3> b = bones(f, s, main[HandL + s], life.hands[s].of[static_cast<size_t>(f)]);
            for (size_t n = 0; n < 3; ++n)
                if (own[n] >= 0) out[static_cast<size_t>(own[n])] = b[n];
        }
    const auto frame = [&](int j) -> const JointFrame& { return j < kMain ? main[static_cast<size_t>(j)] : more[static_cast<size_t>(j - kMain)]; };
    const auto restOf = [&](int j) { return j < kMain ? m_main[static_cast<size_t>(j)] : m_more[static_cast<size_t>(j - kMain)]; };
    for (const Plate& p : m_plates) {
        const JointFrame &limb = frame(p.follows), &base = frame(p.against);
        quat turn = glm::inverse(base.turn) * limb.turn;
        if (!p.rule.twist) {
            // The limb's own line: to the next joint of it.
            const int next = p.follows == ArmL || p.follows == ArmR ? p.follows + 2 : p.follows == ThighL || p.follows == ThighR || p.follows == ShinL || p.follows == ShinR || p.follows == ForeL || p.follows == ForeR ? p.follows + 2 : -1;
            if (next >= 0) turn = turn * glm::inverse(twistAbout(turn, glm::normalize(restOf(next) - restOf(p.follows))));
        }
        if (turn.w < 0.0f) turn = -turn;
        const float angle = glm::degrees(glm::angle(turn)), share = angle > 1e-3f ? std::min(p.rule.share, p.rule.most / angle) : p.rule.share;
        // The collarbone turns towards the shoulder but cannot stretch as the arm yields to the rifle.
        // Carry the shell with the arm joint while keeping the slide in the collarbone frame.
        const bool shoulder = p.follows == ArmL || p.follows == ArmR;
        const vec3 anchor = shoulder ? limb.at : base.at;
        const vec3 offset = p.rest - restOf(shoulder ? p.follows : p.against);
        const vec3 slide = p.rule.slide * math::saturate(angle / std::max(p.rule.slideAt, 1.0f));
        out[p.name] = {anchor + base.turn * (offset + slide), base.turn * part(turn, share)};
        if (shoulder && (life.shoulderPlate.x != 0.0f || life.shoulderPlate.y != 0.0f)) {
            const float side = p.follows == ArmR ? 1.0f : -1.0f;
            out[p.name].at += base.turn * vec3(side * life.shoulderPlate.x, life.shoulderPlate.y, 0.0f);
        }
    }
    return out;
}

std::vector<PlateRule> readPlates(const std::string& text) {
    std::vector<PlateRule> all;
    const auto j = nlohmann::json::parse(text, nullptr, false, true);
    if (!j.is_object() || !j.contains("plates") || !j["plates"].is_array()) return all;
    for (const auto& p : j["plates"]) {
        if (!p.is_object() || !p.contains("joint") || !p["joint"].is_string() || !p.contains("follows") || !p["follows"].is_string() || !p.contains("against") || !p["against"].is_string()) continue;
        PlateRule r;
        r.joint = p["joint"], r.follows = p["follows"], r.against = p["against"];
        const auto number = [&](const char* n, float& to) { if (p.contains(n) && p[n].is_number()) to = p[n].get<float>(); };
        number("share", r.share), number("most", r.most), number("slideAt", r.slideAt);
        if (p.contains("twist") && p["twist"].is_boolean()) r.twist = p["twist"];
        if (p.contains("slide") && p["slide"].is_array() && p["slide"].size() == 3)
            for (int i = 0; i < 3; ++i)
                if (p["slide"][static_cast<size_t>(i)].is_number()) r.slide[i] = p["slide"][static_cast<size_t>(i)].get<float>();
        all.push_back(r);
    }
    return all;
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

        const std::array<std::pair<int, More>, 3> fingers{{{0, Index1L}, {1, Grip1L}, {HandBends::kThumb, Thumb1L}}};
        for (const auto& [which, first] : fingers) {
            const std::array<JointFrame, 3> b = bones(which, s, hand, life.hands[s].of[static_cast<size_t>(which)]);
            out[k(first)] = b[0], out[k(static_cast<More>(first + 2))] = b[1];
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
