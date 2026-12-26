// Depth of field: dof_coc -> dof_prefilter -> dof_gather at half resolution, mixed in by camerafx.
#ifndef SD_DOF_HLSLI
#define SD_DOF_HLSLI
#include "frame.hlsli"

// Circle of confusion in pixels of the full image: negative in front of the focus plane.
float circleOfConfusion(float depth) {
    float z = linearDepth(depth);
    // w: 0 disabled, 1 both sides, 2 near only, 3 far only, 4 + protected metres: band.
    if (DepthOfField.w >= 4.0) {
        // Keep the gather radius independent of how far away the target is. The width of the
        // sharp region controls the transition. Positive on both sides so no blur can spread
        // onto a nearer sharp surface (such as the weapon) or a sharp target.
        const float guard = DepthOfField.w - 4.0;
        const float gap = max(max(DepthOfField.y - z, z - DepthOfField.x), 0.0);
        const float width = max(DepthOfField.x - DepthOfField.y, max(2.0 * guard, 0.01));
        return DepthOfField.z * gap / (width + gap) * smoothstep(guard, guard + max(guard, 0.01), z);
    }
    const float radius = (1.0 / DepthOfField.x - 1.0 / z) * DepthOfField.y;
    if (DepthOfField.w > 2.5) return clamp(radius, 0.0, DepthOfField.z);
    return clamp(radius, -DepthOfField.z, DepthOfField.w > 1.5 ? 0.0 : DepthOfField.z);
}
#endif
