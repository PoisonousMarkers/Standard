// Lays the volumetric fog over the opaque picture, before the particles: each of those has its own depth and
// brings its own share of fog. Blended with ONE / SRC_ALPHA: colour is what the fog adds, alpha what it lets through.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Fog, 0);
SD_TEXTURE2D(SceneDepth, 1);
SD_TEXTURE2D(SkyMap, 2);
#include "skymap.hlsli"
#include "haze.hlsli"

// Depth-aware upsample of the half-resolution fog.
float4 main(PSInput input) : SV_Target0 {
    float device = SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r;
    float depth = linearDepth(device);
    float2 halfSize = floor(RenderSize.xy * 0.5);
    float2 pos = input.uv * halfSize - 0.5;
    float2 base = floor(pos), f = pos - base;
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 o = float2(i & 1, i >> 1);
        float2 uv = (base + o + 0.5) / halfSize;
        float z = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
        float w = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y) * exp(-abs(z - depth) / (0.1 * depth + 0.05)) + 1e-4;
        sum += Fog.SampleLevel(FogSampler, uv, 0) * w;
        weight += w;
    }
    float4 fog = sum / weight;
    // A wire in front of the sky can fall between the four, or be what only one of them saw: then it has the sky's share,
    // which is none, and would stand there black in the thickest fog. It gets the plain haze of its own distance.
    if (SkyLight.y > 0.5 && device < 1.0) {
        float3 ray = worldFromDepth(input.uv, device, InvViewProj) - CameraPos.xyz;
        float metres = length(ray);
        float3 dir = ray / max(metres, 1e-4);
        float left = hazeLeft(CameraPos.xyz, dir, metres);
        if (fog.a - left > 0.15) fog = lerp(fog, float4(surfaceHaze(dir, left) * (1.0 - left), left), smoothstep(0.15, 0.35, fog.a - left));
    }
    return fog;
}
