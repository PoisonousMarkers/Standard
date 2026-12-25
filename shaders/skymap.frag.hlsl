// The sky in all directions, see skymap.hlsli. Only a strip or two of it each frame (Renderer::passSkyMap): a cloud
// takes a second to change as much as one texel.
#include "frame.hlsli"
#include "post.hlsli"
SD_TEXTURE3D(CloudNoise, 0);
#define CLOUD_NOISE 1
#include "atmosphere.hlsli"
#define SKYMAP_DIRECTIONS 1  // it draws the map and does not read it
#include "skymap.hlsli"

float4 main(PSInput input) : SV_Target0 {
    float3 dir = skyMapDirection(input.uv);
    // Below the horizon: wet ground, for what looks down there in a reflection.
    // It is lit by the sun as well, through the gaps: this is what fills the shadow side of a wall.
    float3 ground = GroundColor.rgb * (CloudColor.rgb * 0.7 + SunColor.rgb * (INV_PI * max(SunDirection.y, 0.0) * (1.0 - 0.7 * CloudParams.w * CloudParams.x)));
    if (CloudParams.x >= 0.25 && dir.y <= -0.25) return float4(ground * SkyParams.y, 0.0);
    float3 viewT;
    float3 sky = skyWithoutSun(dir, SunDirection.xyz, SunColor.rgb * INV_PI, viewT);
    if (CloudParams.x > 0.0 && dir.y < 0.0) sky = lerp(sky, ground, smoothstep(0.02, 0.25, -dir.y));
    return float4(sky * SkyParams.y, dot(viewT, 1.0 / 3.0));
}
