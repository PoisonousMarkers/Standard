#pragma once

namespace wl {

// Viewer offsets only. Distances in centimetres, angles in degrees.
struct PoseAdjustments {
    float handSpacing = 0, handHeight = 0, handForward = 0;
    float elbowFlare = 0, shoulderLift = 0, shoulderForward = 0;
    float plateOut = 0, plateUp = 0;
    float gunRight = 0, gunUp = 0, gunForward = 0;
    float gunPitch = 0, gunYaw = 0, gunRoll = 0;
    float idleSway = 0;
};

struct PoseDial {
    const char* label;
    float PoseAdjustments::*value;
    float low, high;
};

inline constexpr PoseDial kPoseDials[] = {
    {"Hands out (cm)", &PoseAdjustments::handSpacing, -8, 8},
    {"Hands up (cm)", &PoseAdjustments::handHeight, -10, 10},
    {"Hands forward (cm)", &PoseAdjustments::handForward, -12, 12},
    {"Elbow flare (deg)", &PoseAdjustments::elbowFlare, -45, 45},
    {"Shoulders up (deg)", &PoseAdjustments::shoulderLift, -12, 12},
    {"Shoulders forward (deg)", &PoseAdjustments::shoulderForward, -12, 12},
    {"Plates out (cm)", &PoseAdjustments::plateOut, -3, 3},
    {"Plates up (cm)", &PoseAdjustments::plateUp, -3, 3},
    {"Gun right (cm)", &PoseAdjustments::gunRight, -10, 10},
    {"Gun up (cm)", &PoseAdjustments::gunUp, -10, 10},
    {"Gun forward (cm)", &PoseAdjustments::gunForward, -15, 15},
    {"Gun pitch (deg)", &PoseAdjustments::gunPitch, -25, 25},
    {"Gun yaw (deg)", &PoseAdjustments::gunYaw, -25, 25},
    {"Gun roll (deg)", &PoseAdjustments::gunRoll, -35, 35},
    {"Idle sway (cm)", &PoseAdjustments::idleSway, -5, 5},
};

} // namespace wl
