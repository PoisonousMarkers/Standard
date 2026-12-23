// The sky alone as a picture of all directions (skymap.frag.hlsl draws it, the renderer keeps it up to
// date, a share of it each frame): clouds as they are now, no sun disk, nothing of the scene; alpha: how much
// of the sun's disk gets through there. An octahedral map: straight up is its middle, the horizon the diamond
// through the middles of its sides, straight down its corners. Its smaller mips are the same sky blurred, for
// rough surfaces and for haze; the last one is the light that falls on a surface facing that way.
// The includer declares SD_TEXTURE2D(SkyMap, slot) and includes frame.hlsli first.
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
// The colour that far things fade into: the sky behind them, blurred.
#define SKY_HAZE(dir) SkyMap.SampleLevel(SkyMapSampler, skyMapUv(normalize(float3((dir).x, max((dir).y, 0.035), (dir).z))), max(SkyMapParams.y - 3.0, 0.0)).rgb

#endif
