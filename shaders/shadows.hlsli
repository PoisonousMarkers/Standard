// Cube shadow map lookups. The includer declares ShadowMaps (SD_TEXTURECUBEARRAY) and
// includes frame.hlsli first. Each cube stores distance-to-light / radius.
#ifndef SD_SHADOWS_HLSLI
#define SD_SHADOWS_HLSLI

static const float2 kPoisson16[16] = {
    float2(-0.94201624, -0.39906216), float2(0.94558609, -0.76890725), float2(-0.09418410, -0.92938870),
    float2(0.34495938, 0.29387760),   float2(-0.91588581, 0.45771432), float2(-0.81544232, -0.87912464),
    float2(-0.38277543, 0.27676845),  float2(0.97484398, 0.75648379),  float2(0.44323325, -0.97511554),
    float2(0.53742981, -0.47373420),  float2(-0.26496911, -0.41893023), float2(0.79197514, 0.19090188),
    float2(-0.24188840, 0.99706507),  float2(-0.81409955, 0.91437590), float2(0.19984126, 0.78641367),
    float2(0.14383161, -0.14100790)};

// 1 = lit, 0 = in shadow. normal may be zero (fog samples). taps: 1 (hard) .. 16.
float sampleShadow(Light light, float3 worldPos, float3 normal, float noise, int taps) {
    float slot = light.params.y;
    if (slot < 0.0 || Options.z < 0.5) return 1.0;

    float3 toFrag = worldPos - light.positionRadius.xyz;
    float dist = length(toFrag);
    float radius = light.positionRadius.w;
    float res = Options3.x;
    float texel = 2.0 * dist / res;  // world size of one shadow texel at this distance

    // Normal offset (pushes the lookup out of the surface) plus a small constant bias.
    float3 p = worldPos + normal * texel * 1.5;
    float3 v = p - light.positionRadius.xyz;
    float d = length(v);
    float ref = d / radius - (texel * 0.75 + 0.01) / radius;
    float3 dir = v / max(d, 1e-5);

    if (taps <= 1) {
        float stored = ShadowMaps.SampleLevel(ShadowMapsSampler, float4(dir, slot), 0).r;
        return ref <= stored || stored < 0.32 / radius ? 1.0 : 0.0;
    }

    // Poisson disk on the plane perpendicular to the lookup direction, rotated per pixel.
    float3 up = abs(dir.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 t = normalize(cross(up, dir));
    float3 b = cross(dir, t);
    float angle = noise * 6.2831853;
    float s = sin(angle), c = cos(angle);
    // Penumbra widens a little with distance from the light (cheap contact hardening).
    float filterRadius = (2.0 + 1.5 * saturate(dist / radius * 2.0)) * Options2.x / res;
    float lit = 0.0;
    // Lit at a low angle a wall comes towards the lamp within the disk: every tap is held against the wall where the
    // tap meets it, or the wall would lie in its own shadow (a comb under the ceiling lamps).
    float face = dot(normal, v);
    float fitting = min(0.32, 0.5 * dist) / radius;  // the lamp's own casing throws no shadow
    [loop] for (int i = 0; i < taps; ++i) {
        float2 o = kPoisson16[i];
        o = float2(o.x * c - o.y * s, o.x * s + o.y * c) * filterRadius;
        float3 sdir = dir + (t * o.x + b * o.y);
        float stored = ShadowMaps.SampleLevel(ShadowMapsSampler, float4(sdir, slot), 0).r;
        float onto = dot(normal, sdir);
        float at = face < 0.0 && onto < 0.0 ? min(ref, ref * clamp(face * length(sdir) / (d * onto), 0.5, 1.0)) : ref;
        lit += at <= stored || stored < fitting ? 1.0 : 0.0;
    }
    return lit / taps;
}

#endif
