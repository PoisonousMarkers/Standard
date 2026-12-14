#include "animation/Skeleton.h"
#include <algorithm>
#include <cmath>

namespace sd {

int Skeleton::find(std::string_view name) const {
    for (size_t i = 0; i < joints.size(); ++i)
        if (joints[i].name == name) return static_cast<int>(i);
    return -1;
}

Pose Skeleton::restPose() const {
    Pose pose;
    pose.joints.reserve(joints.size());
    for (const Joint& j : joints) pose.joints.push_back(j.rest);
    return pose;
}

quat nlerpShortest(const quat& a, const quat& b, float t) {
    const float sign = glm::dot(a, b) < 0.0f ? -1.0f : 1.0f;
    quat q = a * (1.0f - t) + b * (sign * t);
    const float len = glm::length(q);
    return len > 1e-8f ? q / len : a;
}

quat slerpShortest(const quat& a, const quat& b, float t) {
    float cosTheta = glm::dot(a, b);
    quat end = b;
    if (cosTheta < 0.0f) {
        end = -b;
        cosTheta = -cosTheta;
    }
    // Nearly parallel: sin(theta) is too small to divide by, and nlerp is exact enough.
    if (cosTheta > 0.9995f) return nlerpShortest(a, end, t);
    const float theta = std::acos(std::min(cosTheta, 1.0f));
    const float s = std::sin(theta);
    return glm::normalize(a * (std::sin((1.0f - t) * theta) / s) + end * (std::sin(t * theta) / s));
}

namespace {

// Finds the keys around `time`. Returns false when the track holds a single value
// or `time` lies outside it; `i0` is then the key to use as is.
bool findKeys(const std::vector<float>& times, size_t count, float time, size_t& i0, size_t& i1, float& t) {
    i0 = i1 = 0;
    t = 0.0f;
    if (count <= 1 || time <= times[0]) return false;
    if (time >= times[count - 1]) {
        i0 = count - 1;
        return false;
    }
    // First key after `time`; the one before it starts the segment.
    const auto begin = times.begin();
    const auto it = std::upper_bound(begin, begin + static_cast<std::ptrdiff_t>(count), time);
    i1 = static_cast<size_t>(it - begin);
    i0 = i1 - 1;
    const float span = times[i1] - times[i0];
    t = span > 1e-9f ? (time - times[i0]) / span : 0.0f;
    return true;
}

} // namespace

vec3 sampleTrack(const Track<vec3>& track, float time) {
    const size_t count = std::min(track.times.size(), track.values.size());
    if (count == 0) return vec3(0.0f);
    size_t i0, i1;
    float t;
    if (!findKeys(track.times, count, time, i0, i1, t) || track.interpolation == Interpolation::Step)
        return track.values[i0];
    return glm::mix(track.values[i0], track.values[i1], t);
}

quat sampleTrack(const Track<quat>& track, float time) {
    const size_t count = std::min(track.times.size(), track.values.size());
    if (count == 0) return quat(1.0f, 0.0f, 0.0f, 0.0f);
    size_t i0, i1;
    float t;
    if (!findKeys(track.times, count, time, i0, i1, t) || track.interpolation == Interpolation::Step)
        return glm::normalize(track.values[i0]);
    return slerpShortest(track.values[i0], track.values[i1], t);
}

void AnimationClip::sample(float time, Pose& pose) const {
    time = std::clamp(time, 0.0f, std::max(duration, 0.0f));
    for (const JointChannel& c : channels) {
        if (c.joint < 0 || static_cast<size_t>(c.joint) >= pose.joints.size()) continue;
        Transform& local = pose.joints[static_cast<size_t>(c.joint)];
        if (!c.translation.empty()) local.position = sampleTrack(c.translation, time);
        if (!c.rotation.empty()) local.rotation = sampleTrack(c.rotation, time);
        if (!c.scale.empty()) local.scale = sampleTrack(c.scale, time);
    }
}

float wrapClipTime(float time, float duration, bool loop) {
    if (duration <= 0.0f) return 0.0f;
    if (!loop) return std::clamp(time, 0.0f, duration);
    float t = std::fmod(time, duration);
    if (t < 0.0f) t += duration;
    return t < duration ? t : 0.0f; // fmod rounding can land exactly on duration
}

void blendPoses(const Pose& a, const Pose& b, float t, Pose& out) {
    const size_t count = std::min(a.joints.size(), b.joints.size());
    if (&out != &a && &out != &b) out.joints.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const Transform& ta = a.joints[i];
        const Transform& tb = b.joints[i];
        Transform r;
        r.position = glm::mix(ta.position, tb.position, t);
        r.rotation = nlerpShortest(ta.rotation, tb.rotation, t);
        r.scale = glm::mix(ta.scale, tb.scale, t);
        out.joints[i] = r;
    }
    if (out.joints.size() > count) out.joints.resize(count);
}

void blendPoses(std::span<const Pose* const> poses, std::span<const float> weights, Pose& out) {
    const size_t n = std::min(poses.size(), weights.size());
    if (n == 0) {
        out.joints.clear();
        return;
    }
    float total = 0.0f;
    for (size_t i = 0; i < n; ++i) total += std::max(weights[i], 0.0f);
    if (total <= 1e-8f) {
        if (&out != poses[0]) out = *poses[0];
        return;
    }
    size_t count = poses[0]->joints.size();
    for (size_t i = 1; i < n; ++i) count = std::min(count, poses[i]->joints.size());

    // Accumulate into a scratch pose so `out` may be one of the inputs.
    std::vector<Transform> result(count);
    for (size_t j = 0; j < count; ++j) {
        vec3 position(0.0f), scale(0.0f);
        quat rotation(0.0f, 0.0f, 0.0f, 0.0f);
        bool haveReference = false;
        quat reference(1.0f, 0.0f, 0.0f, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            const float w = std::max(weights[i], 0.0f) / total;
            if (w <= 0.0f) continue;
            const Transform& t = poses[i]->joints[j];
            position += t.position * w;
            scale += t.scale * w;
            // Keep every rotation on the same side as the first one, so opposite-signed
            // quaternions for the same orientation don't cancel.
            if (!haveReference) {
                reference = t.rotation;
                haveReference = true;
            }
            rotation += t.rotation * (glm::dot(reference, t.rotation) < 0.0f ? -w : w);
        }
        const float len = glm::length(rotation);
        result[j].position = position;
        result[j].scale = scale;
        result[j].rotation = len > 1e-8f ? rotation / len : reference;
    }
    out.joints = std::move(result);
}

void computeJointMatrices(const Skeleton& skeleton, const Pose& pose, std::vector<mat4>& out) {
    const size_t count = skeleton.joints.size();
    out.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const Joint& joint = skeleton.joints[i];
        const mat4 local = joint.preTransform * (i < pose.joints.size() ? pose.joints[i] : joint.rest).matrix();
        // Parents come first; a bad parent index is treated as a root.
        const bool hasParent = joint.parent >= 0 && static_cast<size_t>(joint.parent) < i;
        out[i] = hasParent ? out[static_cast<size_t>(joint.parent)] * local : local;
    }
}

void computeSkinMatrices(const Skeleton& skeleton, std::span<const mat4> jointMatrices, std::vector<mat4>& out) {
    const size_t count = std::min(skeleton.joints.size(), jointMatrices.size());
    out.resize(count);
    for (size_t i = 0; i < count; ++i) out[i] = jointMatrices[i] * skeleton.joints[i].inverseBind;
}

} // namespace sd
