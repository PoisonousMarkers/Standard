#pragma once

namespace wl {
struct PlayerPose;
namespace viewer {
int clipCount();
const char* clipName(int index);
const char* clipGroup(int index);
float clipDuration(int index);
// Seconds from the start. Supply a fresh pose with the selected kit and camera settings.
void sample(PlayerPose& p, int index, float time);
}
}
