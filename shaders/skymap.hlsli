// The sky alone as a picture of all directions (skymap.frag.hlsl draws it, the renderer keeps it up to
// date, a share of it each frame): clouds as they are now, no sun disk, nothing of the scene; alpha: how much
// of the sun's disk gets through there. An octahedral map: straight up is its middle, the horizon the diamond
// through the middles of its sides, straight down its corners. Its smaller mips are the same sky blurred, for
// rough surfaces and for haze; the last one is the light that falls on a surface facing that way.
// SKY_HAZE and skyMapSmooth are left out with SKYMAP_DIRECTIONS. The includer declares SD_TEXTURE2D(SkyMap, slot) and includes frame.hlsli first.
#ifndef SD_SKYMAP_HLSLI
#define SD_SKYMAP_HLSLI

#define kSkyMapSize SkyMapParams.x

float2 skyMapUv(float3 dir) {
    float2 p = dir.xz / (abs(dir.x) + abs(dir.y) + abs(dir.z));
    if (dir.y < 0.0) p = (1.0 - abs(p.yx)) * float2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    return p * 0.5 + 0.5;
}
float3 skyMapDirection(float2 uv) {
    float2 p = uv * 2.0 - 1.0;
    float3 d = float3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y);
    if (d.y < 0.0) d.xz = (1.0 - abs(d.zx)) * float2(d.x >= 0.0 ? 1.0 : -1.0, d.z >= 0.0 ? 1.0 : -1.0);
    return normalize(d);
}
// The mip whose texels are as wide as a cone of this half angle's tangent (0: a mirror).
float skyMapLod(float spread) { return clamp(log2(max(spread, 1e-4) * SkyMapParams.x * 0.5), 0.0, max(SkyMapParams.y - 1.0, 0.0)); }
// Where to look for what is in a direction now: the clouds have moved on a little since the map was drawn.
float3 skyMapMoved(float3 dir) {
    if (dir.y <= 0.0) return dir;
    dir.xz += SkyMapParams.zw * (dir.y / 900.0);  // kCloudHeight
    return normalize(dir);
}
#define SKY_MAP(dir, lod) SkyMap.SampleLevel(SkyMapSampler, skyMapUv(skyMapMoved(dir)), lod)
#ifndef SKYMAP_DIRECTIONS
// Between four texels of the map a straight line shows as a staircase where a cloud ends, or as a facet in haze.
// This goes through them in a smooth curve (a cubic B-spline out of four samples that lie between texels).
float4 skyMapSmooth(float3 dir, float lod) {
    float size = max(kSkyMapSize * exp2(-lod), 1.0);
    float2 at = skyMapUv(dir) * size - 0.5;
    float2 i = floor(at), f = at - i;
    float2 w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0, w1 = (4.0 - 3.0 * f * f * (2.0 - f)) / 6.0, w3 = f * f * f / 6.0;
    float2 w2 = 1.0 - w0 - w1 - w3, g0 = w0 + w1, g1 = w2 + w3;
    float2 a = (i - 0.5 + w1 / g0) / size, b = (i + 1.5 + w3 / g1) / size;
    return (SkyMap.SampleLevel(SkyMapSampler, a, lod) * g0.x + SkyMap.SampleLevel(SkyMapSampler, float2(b.x, a.y), lod) * g1.x) * g0.y +
           (SkyMap.SampleLevel(SkyMapSampler, float2(a.x, b.y), lod) * g0.x + SkyMap.SampleLevel(SkyMapSampler, b, lod) * g1.x) * g1.y;
}
// The colour that far things fade into: the sky behind them, blurred.
#define SKY_HAZE(dir) skyMapSmooth(normalize(float3((dir).x, max((dir).y, 0.12), (dir).z)), max(SkyMapParams.y - 2.0, 0.0)).rgb

// The broad sky average can be brighter than the horizon, leaving a pale cutout of a roof even in
// opaque fog. As the roof disappears, match the sky pass's direction, without its sun disk or glare.
float3 surfaceHaze(float3 dir, float left) {
    float3 broad = SKY_HAZE(dir);
    float horizon = (1.0 - smoothstep(0.04, 0.12, abs(dir.y))) * (1.0 - smoothstep(0.0, 0.65, left));
    if (horizon <= 0.0) return broad;
    float3 low = float3(dir.x, max(dir.y, 0.004), dir.z);
    return lerp(broad, SKY_MAP(low, 0.0).rgb, horizon);
}
#endif

#endif
