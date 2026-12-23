// The camera is inside a water volume: everything seen is tinted and veiled by the water
// between it and the eye, and wobbles a little.
#include "frame.hlsli"
#include "post.hlsli"
#include "liquid_look.hlsli"

SD_TEXTURE2D(SceneColor, 0);   // the frame so far (a copy)
SD_TEXTURE2D(SceneDepth, 1);
SD_TEXTURE2D(SkyMap, 2);
SD_TEXTURE3D(RoomLight, 3);
#include "skymap.hlsli"
#include "rooms.hlsli"

cbuffer UnderwaterFS : register(b1, space3) {
    LiquidLook Look;
    float4 Volume;   // x surface height at the camera (world Y), y depth of the volume (m), z 1 = open sea: silty, lit by the live sky
};

float4 main(PSInput input) : SV_Target0 {
    float time = timeSeconds();
    float2 wobble = float2(sin(input.uv.y * 31.0 + time * 1.7), cos(input.uv.x * 27.0 + time * 1.3)) * 0.0018 * Look.params.z;
    float2 uv = clamp(input.uv + wobble, 0.001, 0.999);
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float3 world = worldFromDepth(uv, min(depth, 0.99999), InvViewProj);
    float dist = min(length(world - CameraPos.xyz), 400.0);
    float3 scene = SceneColor.SampleLevel(SceneColorSampler, uv, 0).rgb;

    if (Volume.z > 0.5) {
        // Silt in the water: an even, dull light that is stronger from above, and in it things pale and end
        // after a few metres. The grains drift by and make it uneven.
        float3 dir = normalize(world - CameraPos.xyz);
        float3 sky = SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb;
        if (SkyLight.x <= 0.0) sky = Ambient.rgb;
        if (RoomParams.x > 0.0) {
            RoomDay day = roomDay(CameraPos.xyz);
            sky *= lerp(1.0, day.amount, day.inside);
        }
        if (SunDirection.w > 0.5) sky += SunColor.rgb * INV_PI * 0.4 * max(SunDirection.y, 0.0);
        const float3 clears = float3(1.0, 1.12, 1.45) / max(Look.tint.a * 3.6, 0.01);  // farther than from above, or nobody finds the way
        float deep = max(Volume.x - CameraPos.y, 0.0);
        float clouds = valueNoise(CameraPos.xyz * 0.35 + dir * 1.6 + float3(time * 0.05, time * 0.02, 0.0));
        float3 veil = max(Look.tint.rgb, 0.002) * sky * (0.75 + 0.5 * clouds) * (0.35 + 1.5 * pow(0.5 + 0.5 * dir.y, 3.0)) * exp(-clears * (deep * 0.8));
        float3 left = exp(-clears * dist * (0.85 + 0.3 * clouds));
        return float4(max(scene * left + veil * float3(4.2, 4.6, 3.3) * (1.0 - left), 0.0), 1.0);  // weed and silt: olive
    }

    float3 tint = max(Look.tint.rgb, 0.002);
    float tintDistance = max(Look.tint.a, 0.01);
    float opacity = saturate(Look.params.x);
    float3 transmit = exp(log(tint) * (dist / tintDistance));
    float cover = 1.0 - (1.0 - opacity) * exp(-dist * max(opacity, 0.02) * 8.0 / tintDistance);

    // Daylight fades with the depth of the camera below the surface.
    float below = max(Volume.x - CameraPos.y, 0.0);
    float3 light = Ambient.rgb + (SunDirection.w > 0.5 ? SunColor.rgb * INV_PI * 0.5 : float3(0.0, 0.0, 0.0));
    light *= exp(log(tint) * (below / (tintDistance * 2.0)));
    float3 color = lerp(scene * transmit, tint * light * 0.6, cover) + Look.emissive.rgb * cover;
    return float4(max(color, 0.0), 1.0);
}
