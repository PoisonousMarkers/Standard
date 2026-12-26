#pragma once
// The joints of the figure between and beyond the nineteen that PlayerModel poses: neck, a second
// spine joint, collarbones, toes, fingers, the twist joints and the half-bent helpers at elbow and
// knee, and what hangs on the body. All follow from the nineteen and from the few numbers in RigLife.
// All frames are those of the file's joints, in the world; in the file's rest pose none is turned.
#include "animation/Skeleton.h"
#include <array>
#include <string>
#include <string_view>
#include <vector>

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

// The same finger by finger: radians each of its joints is bent, for index, middle, ring and little finger and the thumb.
struct HandBends {
    static constexpr int kFingers = 5, kThumb = 4;
    std::array<std::array<float, 3>, kFingers> of{};
    static HandBends from(const HandShape& shape);
};

// A plate of an armour that turns with a limb, but not as far (assets/models/stage-03/wracker.json, "plates").
struct PlateRule {
    std::string joint, follows, against; // the plate; the limb; what the turn of the limb is measured from
    float share = 0.5f;                  // of that turn
    bool twist = false;                  // the limb's roll as well
    float most = 90.0f;                  // degrees
    vec3 slide{0.0f};                    // metres it moves out of the way, seen from `against`
    float slideAt = 90.0f;               // at so many degrees of the limb
};
std::vector<PlateRule> readPlates(const std::string& json); // none when it is no such file

struct RigLife {
    std::array<float, 2> toe{};       // radians the front of the boot is bent up; left, right as everywhere
    std::array<HandBends, 2> hands{};
    quat pack{1.0f, 0.0f, 0.0f, 0.0f};                 // swing against the chest
    std::array<quat, 2> pouches{quat(1, 0, 0, 0), quat(1, 0, 0, 0)}; // against the hips
    vec3 hose{0.0f};                  // metres its middle lags behind
    vec2 shoulderPlate{0.0f};          // metres outward and upward in collarbone space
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
    // Joints a figure may have beyond those: a third joint for thumb, index and middle finger, ring and little finger,
    // and the plates of `rules`. By name, in the order of `solveOwn`.
    void takeOwn(const Skeleton& skeleton, const std::vector<PlateRule>& rules);
    const std::vector<std::string>& own() const { return m_ownNames; }
    std::vector<JointFrame> solveOwn(const std::array<JointFrame, kMain>& main, const std::array<JointFrame, kMore>& more, const RigLife& life) const;
    // The joints of a finger and its tip, for a hand that stands so. `out`: 1 the right one, -1 the left.
    std::array<vec3, 4> finger(int which, size_t side, const JointFrame& hand, const std::array<float, 3>& bends) const;
    std::array<JointFrame, kMore> solve(const std::array<JointFrame, kMain>& main, const RigLife& life) const;
    const vec3& rest(Main j) const { return m_main[j]; }
    const vec3& rest(More j) const { return m_more[j]; }

private:
    std::array<vec3, kMain> m_main{};
    std::array<vec3, kMore> m_more{};
    struct Plate { size_t name; vec3 rest; PlateRule rule; int follows, against; }; // the last two: Main, or kMain + More
    std::array<JointFrame, 3> bones(int which, size_t side, const JointFrame& hand, const std::array<float, 3>& bends) const;
    std::vector<std::string> m_ownNames;
    std::array<std::array<std::array<vec3, 3>, HandBends::kFingers>, 2> m_fingers{}; // left, right; where the joints are at rest
    std::array<std::array<std::array<int, 3>, HandBends::kFingers>, 2> m_ownFinger{}; // which of the own ones each is; -1: none, or one of `More`
    std::vector<Plate> m_plates;
    bool m_ready = false;
};

// The part of `turn` that goes round `axis`.
quat twistAbout(const quat& turn, const vec3& axis);

} // namespace wl
