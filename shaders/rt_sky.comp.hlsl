// The sky without the sun disk, as a small lat-long map that missed rays look up.
#include "rt.hlsli"
#include "atmosphere.hlsli"

[RootSignature(RT_ROOT)]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID) {
    RWTexture2D<float4> sky = outTex(0);
    float3 dir = skyMapDirection((id + 0.5) * Params[0].xy);  // 1 / map size
    float3 viewT;
    sky[id] = float4(skyWithoutSun(dir, SunDirection.xyz, SunColor.rgb * INV_PI, viewT) * SkyParams.y, 1.0);
}
