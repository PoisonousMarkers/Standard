// The sky in all directions, see skymap.hlsli.
#include "frame.hlsli"
#include "post.hlsli"
#include "atmosphere.hlsli"
#include "skymap.hlsli"

float4 main(PSInput input) : SV_Target0 {
    float3 viewT;
    float3 sky = skyWithoutSun(skyMapDirection(input.uv), SunDirection.xyz, SunColor.rgb * INV_PI, viewT);
    return float4(sky * SkyParams.y, 1.0);
}
