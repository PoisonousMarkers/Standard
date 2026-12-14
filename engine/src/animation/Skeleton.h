#pragma once
// Skeletal animation data: a joint hierarchy, animation clips sampled into poses,
// pose blending, and the skinning matrices the renderer needs. Pure CPU code, no GPU.
//
//   Pose pose = skeleton.restPose();
//   clip.sample(time, pose);                          // overwrite the animated joints
//   computeJointMatrices(skeleton, pose, world);      // model-space joint transforms
//   computeSkinMatrices(skeleton, world, skin);       // world * inverseBind, for the shader
//
// Games normally don't call these directly: the Animator component does it.
#include "core/Types.h"
#include "math/Transform.h"
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

// Local transform of every joint of a skeleton (relative to the parent joint).
struct Pose {
    std::vector<Transform> joints;
};

struct Joint {
    std::string name;
    int parent = -1;             // index into Skeleton::joints, always smaller than the joint's own; -1 = root
    mat4 inverseBind{1.0f};      // model space -> joint space in the bind pose
    Transform rest;              // local transform when nothing animates the joint
    mat4 preTransform{1.0f};     // static transform between the parent joint (or the model origin)
                                 // and this joint: glTF nodes above or between joints that are not joints
};

struct Skeleton {
    std::vector<Joint> joints;   // parents come before their children

    bool empty() const { return joints.empty(); }
    // Index of the joint with this name, or -1.
    int find(std::string_view name) const;
    Pose restPose() const;
};

enum class Interpolation : u8 { Linear, Step };

// Keyframes of one property. `times` is ascending, in seconds; one value per time.
template <typename T> struct Track {
    std::vector<float> times;
    std::vector<T> values;
    Interpolation interpolation = Interpolation::Linear;

    bool empty() const { return times.empty() || values.empty(); }
};

// Value of a track at `time`: clamped to the first / last key outside the keyed range.
// Rotations interpolate along the shortest arc and come back normalised.
vec3 sampleTrack(const Track<vec3>& track, float time);
quat sampleTrack(const Track<quat>& track, float time);

// Everything a clip animates on one joint. Empty tracks leave that property alone.
struct JointChannel {
    int joint = -1;
    Track<vec3> translation;
    Track<quat> rotation;
    Track<vec3> scale;
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;       // seconds: the last keyframe time of any channel
    std::vector<JointChannel> channels;

    // Write the animated joints at `time` (seconds, clamped to [0, duration]) into `pose`,
    // which must already hold a full pose (usually Skeleton::restPose()).
    void sample(float time, Pose& pose) const;
};

// Clip time for a playback position: wraps into [0, duration) when looping, otherwise
// clamps to [0, duration]. Negative times wrap from the end (playing backwards).
float wrapClipTime(float time, float duration, bool loop);

// Quaternion interpolation along the shortest arc (b is negated when dot(a, b) < 0).
// nlerp is cheaper and what pose blending uses; slerp keeps constant angular speed.
quat nlerpShortest(const quat& a, const quat& b, float t);
quat slerpShortest(const quat& a, const quat& b, float t);

// out = a blended towards b by t (0 = a, 1 = b). `out` may be `a` or `b`.
void blendPoses(const Pose& a, const Pose& b, float t, Pose& out);
// Weighted blend of several poses. Weights are normalised by their sum; negative
// weights count as 0. If every weight is 0, `out` becomes the first pose.
void blendPoses(std::span<const Pose* const> poses, std::span<const float> weights, Pose& out);

// Model-space transform of every joint: parent * preTransform * local.
void computeJointMatrices(const Skeleton& skeleton, const Pose& pose, std::vector<mat4>& out);
// Skinning matrices: jointMatrix * inverseBind. A vertex in the bind pose is moved by the
// weighted sum of the matrices of its joints. `out` may not alias `jointMatrices`.
void computeSkinMatrices(const Skeleton& skeleton, std::span<const mat4> jointMatrices, std::vector<mat4>& out);

} // namespace sd
