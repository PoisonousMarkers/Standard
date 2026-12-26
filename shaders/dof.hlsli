// Depth of field: dof_coc -> dof_prefilter -> dof_gather at half resolution, mixed in by camerafx.
#ifndef SD_DOF_HLSLI
#define SD_DOF_HLSLI
#include "frame.hlsli"

// Circle of confusion in pixels of the full image: negative in front of the focus plane.
float circleOfConfusion(float depth) {
    float z = linearDepth(depth);
    // w: 0 disabled, 1 both sides, 2 near only, 3 far only.
    const float radius = (1.0 / DepthOfField.x - 1.0 / z) * DepthOfField.y;
    if (DepthOfField.w > 2.5) return clamp(radius, 0.0, DepthOfField.z);
    return clamp(radius, -DepthOfField.z, DepthOfField.w > 1.5 ? 0.0 : DepthOfField.z);
}
#endif
