// Motion vectors for DLSS: the G-buffer's, and the camera's own for the sky behind it.
#include "rt.hlsli"

[RootSignature(RT_ROOT)]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID) {
    if (any(id >= (uint2)RenderSize.xy)) return;
    float depth = inTex(0)[id].r;
    float2 motion = inTex(4)[id].xy;
    if (depth >= 1.0) {
        float2 uv = (id + 0.5) * RenderSize.zw;
        motion = projectToUv(worldFromDepth(uv, 1.0, InvViewProj), PrevViewProj).xy - (uv - Jitter.xy);
    }
    RWTexture2D<float4> result = outTex(0);
    result[id] = float4(motion, 0.0, 0.0);
}
