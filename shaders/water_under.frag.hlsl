// The camera is inside a water volume: everything seen is tinted and veiled by the water
// between it and the eye, and wobbles a little.
#include "frame.hlsli"
#include "post.hlsli"
#include "liquid_look.hlsli"

SD_TEXTURE2D(SceneColor, 0);   // the frame so far (a copy)
SD_TEXTURE2D(SceneDepth, 1);

cbuffer UnderwaterFS : register(b1, space3) {
    LiquidLook Look;
    float4 Volume;   // x surface height at the camera (world Y), y depth of the volume (m)
};

float4 main(PSInput input) : SV_Target0 {
    float time = timeSeconds();
    float2 wobble = float2(sin(input.uv.y * 31.0 + time * 1.7), cos(input.uv.x * 27.0 + time * 1.3)) * 0.0018 * Look.params.z;
    float2 uv = clamp(input.uv + wobble, 0.001, 0.999);
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float3 world = worldFromDepth(uv, min(depth, 0.99999), InvViewProj);
    float dist = min(length(world - CameraPos.xyz), 400.0);
    float3 scene = SceneColor.SampleLevel(SceneColorSampler, uv, 0).rgb;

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
