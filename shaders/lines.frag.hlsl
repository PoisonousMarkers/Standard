// World-space debug lines, drawn on the final image. Depth-tested by hand against
// the prepass depth (which may be at a lower resolution than the target).
#include "common.hlsli"

SD_TEXTURE2D(SceneDepth, 0);

cbuffer LinesFS : register(b0, space3) {
    float4 Target; // xy = 1 / target size, z = 1 when the shader must apply gamma
    float4 Planes; // x = near, y = far
};

struct PSInput {
    float4 position : SV_Position;
    float4 color : TEXCOORD0;
};

float linearDepth(float d) {
    return Planes.x * Planes.y / max(Planes.y - d * (Planes.y - Planes.x), 1e-6);
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.position.xy * Target.xy;
    float scene = linearDepth(SAMPLE_LOD(SceneDepth, uv, 0.0).r);
    float self = linearDepth(input.position.z);
    // A little slack so lines on a surface (collision shapes) aren't half hidden.
    if (self > scene * 1.004 + 0.02) discard;
    float3 c = input.color.rgb;
    if (Target.z > 0.5) c = linearToSrgb(c);
    return float4(c, input.color.a);
}
