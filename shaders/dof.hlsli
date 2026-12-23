// Depth of field: dof_coc -> dof_prefilter -> dof_gather at half resolution, mixed in by camerafx.
#ifndef SD_DOF_HLSLI
#define SD_DOF_HLSLI
#include "frame.hlsli"

// Circle of confusion in pixels of the full image: negative in front of the focus plane.
float circleOfConfusion(float depth) {
    float z = linearDepth(depth);
    const float most = DepthOfField.w > 1.5 ? 0.0 : DepthOfField.z; // PostProcess::focusNearOnly: nothing behind it
    return clamp((1.0 / DepthOfField.x - 1.0 / z) * DepthOfField.y, -DepthOfField.z, most);
}
#endif
