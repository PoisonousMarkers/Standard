#pragma once
#include "Tuning.h"

namespace wl {
struct PlayerPose;

enum class Device { Archive, Relay, Single, Double, Optics, Intake, Return, Press, Count };

// All controls face +Z. Anchor is the fixed pivot in world space. Equal states give the resting transform.
struct WorkMotion {
    Device device = Device::Archive;
    vec3 anchor{0.0f};
    float t = 0.0f; // seconds since approaching the control
    int before = 0, after = 1;

    float duration() const;
    void pose(PlayerPose& p) const;
    Transform control() const;
};
} // namespace wl
