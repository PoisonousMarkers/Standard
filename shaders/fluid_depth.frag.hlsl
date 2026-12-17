// Particle liquid, pass 1: the nearest sphere surface per pixel. Writes its linear view
// depth (0 = no liquid) and the real depth, so the depth test keeps the nearest.
#include "common.hlsli"

SD_TEXTURE2D(SceneDepth, 0);

cbuffer FluidFS : register(b0, space3) {
    float4x4 Proj;
    float4 Params;  // x unused, y camera near, z camera far, w thickness scale
    float4 Size;    // xy 1 / target size
};

struct PSInput {
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    float3 viewCentre : TEXCOORD1;
    float2 foamRadius : TEXCOORD2;
};

struct PSOutput {
    float linearDepth : SV_Target0;
    float depth : SV_Depth;
};

PSOutput main(PSInput input) {
    float r2 = dot(input.local, input.local);
    if (r2 > 1.0) discard;
    float3 viewPos = input.viewCentre + float3(input.local, sqrt(1.0 - r2)) * input.foamRadius.y;
    float linearZ = -viewPos.z;
    // Behind the scene, or in front of the near plane: not there.
    float n = Params.y, f = Params.z;
    float sceneZ = n * f / (f - SceneDepth.SampleLevel(SceneDepthSampler, input.position.xy * Size.xy, 0).r * (f - n));
    if (linearZ > sceneZ || linearZ < n) discard;
    float4 clip = mul(Proj, float4(viewPos, 1.0));
    PSOutput o;
    o.linearDepth = linearZ;
    o.depth = clip.z / clip.w;
    return o;
}
