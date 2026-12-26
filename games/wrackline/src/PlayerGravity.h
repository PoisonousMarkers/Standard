#pragma once

namespace wl {

// A faster takeoff and its square in gravity preserve the apex at 80% of the airtime.
inline constexpr float kPlayerJumpRate = 1.25f;
inline constexpr float kPlayerGravityScale = kPlayerJumpRate * kPlayerJumpRate;
inline constexpr float kPlayerGravity = 9.81f * kPlayerGravityScale;

} // namespace wl
