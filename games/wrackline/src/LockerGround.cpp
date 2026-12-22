// The Locker's ground, 52 by 49 m behind the firing lane: a lane as wide as the strip its rockets
// sweep, solid cover along it, and a way round on both sides to its back. No roofs: its rockets fly
// flat, so they would change nothing.
#include "Yard.h"

namespace wl {

namespace {
const vec3 kGround = color::hex(0x8b8d88), kWall = color::hex(0xa9aaa4), kClimb = color::hex(0xe0b43a); // as in Yard.cpp
const vec3 kCover = color::hex(0x8f9aa0), kRuin = color::hex(0xb0a798);
} // namespace

void Yard::lockerGround() {
    const float x0 = -60, x1 = -8, z0 = -90, z1 = -41, h = 4.5f; // the yard's own wall closes the south side
    box({x0, -3, z0}, {x1, 0, z1}, kGround);
    box({x0 - 1, 0, z0 - 1}, {x1 + 1, h, z0}, kWall);
    box({x0 - 1, 0, z0}, {x0, h, z1}, kWall);
    box({x1, 0, z0}, {x1 + 1, h, z1}, kWall);
    // The lane, z -72 to -60 and x -46 to -12. Its walls have two gaps each, never two facing each other.
    const float north = -72, south = -60, thick = 0.4f, high = 2.5f;
    for (const vec2& w : {vec2(-46, -36), vec2(-32.5f, -23), vec2(-19.5f, -12)}) box({w.x, 0, north - thick}, {w.y, high, north}, kRuin);
    for (const vec2& w : {vec2(-46, -42), vec2(-38.5f, -30), vec2(-26.5f, -12)}) box({w.x, 0, south}, {w.y, high, south + thick}, kRuin);
    // High cover: in front of the start, half way along the lane, and one on each way round.
    for (const vec4& b : {vec4(-15, -68, -14, -64), vec4(-34.5f, -65, -33, -62.5f), vec4(-26, -83, -24.5f, -80), vec4(-27, -50, -25.5f, -47)}) box({b.x, 0, b.y}, {b.z, high, b.w}, kCover);
    // Low cover, just high enough to stop a rocket: three in the lane, three on each way
    // round. Those in the lane stand to its sides in turn, so the Locker sees down the middle.
    for (const vec4& b : {vec4(-22, -65, -21, -62.5f), vec4(-28, -69.5f, -27, -67), vec4(-41, -69.5f, -40, -67),
                          vec4(-18, -79, -17, -76), vec4(-35, -79, -34, -76), vec4(-44, -84, -43, -81),
                          vec4(-18, -56, -17, -53), vec4(-35, -56, -34, -53), vec4(-44, -51, -43, -48)}) {
        box({b.x, 0, b.y}, {b.z, 1.2f, b.w}, kCover);
        edge({b.x - 0.01f, 1.1f, b.y - 0.01f}, {b.z + 0.01f, 1.205f, b.w + 0.01f}, kClimb);
    }
    lockerRoute = {{-53.5f, 0, -66}, {-51.5f, 0, -76}, {-56.5f, 0, -70}, {-51.5f, 0, -56}}; // the open west end
    bandageSpots.push_back({-22.5f, 0, -81.5f}); // on the north way round, behind the high block
}

} // namespace wl
