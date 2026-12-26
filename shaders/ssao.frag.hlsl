// Screen-space ambient occlusion (normal-oriented hemisphere), half resolution.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURE2D(Normals, 1);

#define MAX_UNDERSIDES 16  // Renderer::kMaxUndersides

// Undersides of what moves (Renderer::addUnderside): rectangles by their middle and half sides.
cbuffer UndersidesFS : register(b1, space3) {
    float4 Middle[MAX_UNDERSIDES];  // xyz, w its area; the first one with 0 ends the list
    float4 Across[MAX_UNDERSIDES];
    float4 Along[MAX_UNDERSIDES];
};

// The share of the sky, weighted as the ground receives it, that a rectangle hides: its form factor (Lambert).
float hidden(float3 P, float3 N, float3 middle, float3 across, float3 along) {
    const float3 to = middle - P;
    if (dot(to, cross(across, along)) <= 0.0) return 0.0;  // not below it; across x along points up
    const float3 c[4] = {normalize(to - across - along), normalize(to + across - along),
                         normalize(to + across + along), normalize(to - across + along)};
    float sum = 0.0;
    [unroll] for (int i = 0; i < 4; ++i) {
        const float3 a = c[i], b = c[(i + 1) & 3], x = cross(a, b);
        sum += acos(clamp(dot(a, b), -1.0, 1.0)) * dot(N, x) / max(length(x), 1e-5);
    }
    return saturate(sum / (2.0 * PI));
}

float main(PSInput input) : SV_Target0 {
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r;
    if (depth >= 1.0) return 1.0;
    float3 P = worldFromDepth(input.uv, depth, InvViewProj);
    float3 N = decodeNormal(Normals.SampleLevel(NormalsSampler, input.uv, 0).xy);
    float pLin = linearDepth(depth);
    // Far off, the radius is under a pixel and a step of the depth buffer is larger than the
    // 0.015 m threshold below, so rounding alone would shade the surface, differently each frame.
    float fade = 1.0 - smoothstep(60.0, 100.0, pLin);
    if (fade <= 0.0) return 1.0;

    float under = 1.0;
    [loop] for (int u = 0; u < MAX_UNDERSIDES; ++u) {
        if (Middle[u].w <= 0.0) break;
        const float3 to = Middle[u].xyz - P;
        if (dot(to, to) > 60.0 * Middle[u].w) continue;  // it hides less than a hundredth from there
        under *= 1.0 - 0.9 * hidden(P, N, Middle[u].xyz, Across[u].xyz, Along[u].xyz);
    }
    float radius = 0.55;
    int samples = (int)Options3.w;
    float noise = ign(input.position.xy, frameIndex());
    float noise2 = ign(input.position.yx + 17.0, frameIndex());
    float3 up = abs(N.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 T = normalize(cross(up, N));
    float3 B = cross(N, T);

    float occlusion = 0.0;
    [loop] for (int i = 0; i < samples; ++i) {
        // Cosine-weighted hemisphere point on a golden-angle spiral, rotated per pixel.
        float fi = (i + noise2) / samples;
        float phi = i * 2.39996323 + noise * 6.2831853;
        float r = sqrt(fi);
        float3 h = float3(cos(phi) * r, sin(phi) * r, sqrt(saturate(1.0 - fi)));
        float scale = lerp(0.1, 1.0, fi * fi);
        float3 S = P + (T * h.x + B * h.y + N * h.z) * radius * scale + N * 0.02;
        float3 proj = projectToUv(S, ViewProj);
        if (any(proj.xy < 0.0) || any(proj.xy > 1.0)) continue;
        float sceneLin = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, proj.xy, 0).r);
        float sLin = linearDepth(proj.z);
        float rangeCheck = smoothstep(0.0, 1.0, radius / max(abs(pLin - sceneLin), 1e-3));
        occlusion += (sceneLin < sLin - 0.015 ? 1.0 : 0.0) * rangeCheck;
    }
    float ao = 1.0 - occlusion / max(samples, 1);
    return lerp(1.0, pow(saturate(ao), 1.6) * under, fade);
}
