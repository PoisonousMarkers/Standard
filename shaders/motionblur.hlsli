// How far a pixel is smeared: shared by motion_tiles.frag.hlsl and camerafx.frag.hlsl.
#ifndef SD_MOTIONBLUR_HLSLI
#define SD_MOTIONBLUR_HLSLI
#include "frame.hlsli"
SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURE2D(Motion, 1);  // xy last frame's uv - this frame's; far above 1 where nothing moves by itself

#define TILE 16  // pixels; must match Renderer::ensureEffectTargets

// In pixels, over the time the shutter is open. What only the camera moves is smeared by a share of that
// (Temporal.w): the eye follows a turn of the view, and the whole picture going soft hides what is in it.
// What keeps still on the screen while the view turns, like the player's own figure, stays sharp.
float2 smear(float2 uv, float depth) {
    const float2 here = uv - Jitter.xy;
    const float2 turned = here - projectToUv(worldFromDepth(uv, min(depth, 0.999999), InvViewProj), PrevViewProj).xy;
    const float2 own = Motion.SampleLevel(MotionSampler, uv, 0).xy;
    float2 v = turned * RenderSize.xy;
    float share = Temporal.w;
    if (abs(own.x) < 0.95) {
        const float2 all = -own * RenderSize.xy;
        share = lerp(share, 1.0, saturate(length(all - v) / max(length(all), 1e-3)));
        v = all;
    }
    v *= share * Temporal.z;
    const float most = RenderSize.y / 27.0;  // 40 pixels at 1080p
    return v * min(1.0, most / max(length(v), 1e-3));
}
#endif
