#pragma once
// The joints of the figure between and beyond the nineteen that PlayerModel poses: neck, a second
// spine joint, collarbones, toes, fingers, the twist joints and the half-bent helpers at elbow and
// knee, and what hangs on the body. All follow from the nineteen and from the few numbers in RigLife.
// All frames are those of the file's joints, in the world; in the file's rest pose none is turned.
#include "animation/Skeleton.h"
#include <array>
#include <string_view>

namespace wl {
using namespace sd;

struct JointFrame {
    vec3 at{0.0f};
    quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    vec3 point(const vec3& local) const { return at + turn * local; }
};

// How far each part of a hand is closed: 0 open and flat, 1 a closed fist.
struct HandShape {
    float grip = 0.0f, index = 0.0f, thumb = 0.0f;
};

struct RigLife {
    std::array<float, 2> toe{};       // radians the front of the boot is bent up; left, right as everywhere
    std::array<HandShape, 2> hands{};
    quat pack{1.0f, 0.0f, 0.0f, 0.0f};                 // swing against the chest
    std::array<quat, 2> pouches{quat(1, 0, 0, 0), quat(1, 0, 0, 0)}; // against the hips
    vec3 hose{0.0f};                  // metres its middle lags behind
};

class Rig {
public:
    enum Main { Pelvis, Chest, Head, ThighL, ThighR, ShinL, ShinR, FootL, FootR, ArmL, ArmR, ForeL, ForeR, HandL, HandR, kMain };
    enum More { Spine, Spine2, Neck, ClavL, ClavR, ArmTwistL, ArmTwistR, ElbowL, ElbowR, ForeTwistL, ForeTwistR,
                Thumb1L, Thumb1R, Thumb2L, Thumb2R, Index1L, Index1R, Index2L, Index2R, Grip1L, Grip1R, Grip2L, Grip2R,
                ThighTwistL, ThighTwistR, KneeL, KneeR, ToeL, ToeR, Pack, Hose, PouchL, PouchR, kMore };
    static std::string_view name(More j);
    static std::string_view name(Main j);

    // False when the skeleton lacks any of them; then there is nothing to solve.
    bool take(const Skeleton& skeleton);
    bool ready() const { return m_ready; }
    std::array<JointFrame, kMore> solve(const std::array<JointFrame, kMain>& main, const RigLife& life) const;
    const vec3& rest(Main j) const { return m_main[j]; }
    const vec3& rest(More j) const { return m_more[j]; }

private:
    std::array<vec3, kMain> m_main{};
    std::array<vec3, kMore> m_more{};
    bool m_ready = false;
};

// The part of `turn` that goes round `axis`.
quat twistAbout(const quat& turn, const vec3& axis);

} // namespace wl
