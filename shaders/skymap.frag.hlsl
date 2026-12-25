// The sky in all directions, see skymap.hlsli. Only one block of texels in so many each frame: a cloud takes
// a second to change as much as one texel.
#include "frame.hlsli"
#include "post.hlsli"
SD_TEXTURE3D(CloudNoise, 0);
#define CLOUD_NOISE 1
#include "atmosphere.hlsli"
#define SKYMAP_DIRECTIONS 1  // it draws the map and does not read it
#include "skymap.hlsli"

float4 main(PSInput input) : SV_Target0 {
    const float share = Options.x, shares = Options.y;  // which of how many (1: all at once)
    if (shares > 1.5) {
        float2 block = floor(input.position.xy / 8.0);
        if (abs(fmod(block.x * 5.0 + block.y * 3.0 + floor(block.y / 8.0), shares) - share) > 0.5) discard;
    }
    float3 dir = skyMapDirection(input.uv);
    float3 viewT;
    float3 sky = skyWithoutSun(dir, SunDirection.xyz, SunColor.rgb * INV_PI, viewT);
    // Below the horizon: wet ground, for what looks down there in a reflection.
    // It is lit by the sun as well, through the gaps: this is what fills the shadow side of a wall.
    if (CloudParams.x > 0.0 && dir.y < 0.0) {
        float3 ground = GroundColor.rgb * (CloudColor.rgb * 0.7 + SunColor.rgb * (INV_PI * max(SunDirection.y, 0.0) * (1.0 - 0.7 * CloudParams.w * CloudParams.x)));
        sky = lerp(sky, ground, smoothstep(0.02, 0.25, -dir.y));
    }
    return float4(sky * SkyParams.y, dot(viewT, 1.0 / 3.0));
}
