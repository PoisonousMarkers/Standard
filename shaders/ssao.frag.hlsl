// Screen-space ambient occlusion at half resolution: how much of the sky over a point is hidden, from
// the horizons found along a few directions (Jimenez et al., "Practical Realtime Strategies for
// Accurate Indirect Occlusion"). It reaches far enough to stand a machine or a crate on the ground.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURE2D(Normals, 1);

#define SLICES 2
#define MAX_UNDERSIDES 16  // Renderer::kMaxUndersides

// Undersides of what moves (Renderer::addUnderside): rectangles by their middle and half sides.
cbuffer UndersidesFS : register(b1, space3) {
    float4 Middle[MAX_UNDERSIDES];  // xyz, w its area; the first one with 0 ends the list
    float4 Across[MAX_UNDERSIDES];
    float4 Along[MAX_UNDERSIDES];
};
#define HALF_PI (0.5 * PI)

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
    const float depth = SceneDepth.SampleLevel(SceneDepthSampler, input.uv, 0).r;
    if (depth >= 1.0) return 1.0;
    const float pLin = linearDepth(depth);
    // Far off, a step of the depth buffer is larger than what is looked for, and rounding alone would shade the surface.
    const float fade = 1.0 - smoothstep(60.0, 100.0, pLin);
    if (fade <= 0.0) return 1.0;
    const float3 P = worldFromDepth(input.uv, depth, InvViewProj);
    const float3 N = decodeNormal(Normals.SampleLevel(NormalsSampler, input.uv, 0).xy);
    const float3 V = normalize(CameraPos.xyz - P);

    const float reach = 1.8;  // m
    const float aspect = RenderSize.x * RenderSize.w;
    // The reach in picture heights: how far a step to the side of that length goes on the screen.
    const float3 side = float3(View[0].x, View[0].y, View[0].z);
    const float across = abs(projectToUv(P + side * 0.1, ViewProj).x - projectToUv(P, ViewProj).x) * 10.0 * aspect;
    const float size = clamp(across * reach, 0.0, 0.35);
    const float least = 2.0 * RenderSize.w;  // nearer than this it would meet itself
    float under = 1.0;
    [loop] for (int u = 0; u < MAX_UNDERSIDES; ++u) {
        if (Middle[u].w <= 0.0) break;
        const float3 to = Middle[u].xyz - P;
        if (dot(to, to) > 60.0 * Middle[u].w) continue;  // it hides less than a hundredth from there
        under *= 1.0 - 0.9 * hidden(P, N, Middle[u].xyz, Across[u].xyz, Along[u].xyz);
    }
    if (size <= least) return lerp(1.0, under, fade);

    const int steps = max((int)Options3.w / (2 * SLICES), 2);
    const float turn = ign(input.position.xy, frameIndex());
    const float shift = ign(input.position.yx + 17.0, frameIndex());
    float seen = 0.0;
    [unroll] for (int i = 0; i < SLICES; ++i) {
        float sn, cs;
        sincos((i + turn) * PI / SLICES, sn, cs);
        const float2 along = float2(cs / aspect, sn);
        // The plane through the eye that this direction spans, and the normal in it.
        const float3 ahead = worldFromDepth(input.uv + along * 0.01, depth, InvViewProj) - P;
        const float3 flat = normalize(ahead - V * dot(ahead, V));
        const float3 axis = cross(flat, V);
        const float3 inPlane = N - axis * dot(N, axis);
        const float weight = length(inPlane);
        const float cosN = clamp(dot(inPlane, V) / max(weight, 1e-4), -1.0, 1.0);
        const float n = (dot(flat, inPlane) < 0.0 ? -1.0 : 1.0) * acos(cosN);
        [unroll] for (int e = 0; e < 2; ++e) {
            const float way = e == 0 ? -1.0 : 1.0;
            const float open = cos(n + way * HALF_PI);  // the horizon of the surface itself
            float highest = open;
            [loop] for (int k = 0; k < steps; ++k) {
                const float t = (k + shift) / steps;
                const float2 uv = input.uv + along * way * (least + (size - least) * t * t);
                if (any(uv <= 0.0) || any(uv >= 1.0)) break;
                const float3 to = worldFromDepth(uv, SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r, InvViewProj) - P;
                const float far = length(to);
                // What is out of reach fades out, and a little always stays open against the grain of the depth.
                const float counts = saturate(2.0 - 2.0 * far / reach);
                highest = max(highest, lerp(open, dot(to, V) / max(far, 1e-4) - 0.03, counts));
            }
            const float h = n + clamp(way * acos(clamp(highest, -1.0, 1.0)) - n, -HALF_PI, HALF_PI);
            seen += weight * 0.25 * (cosN + 2.0 * h * sin(n) - cos(2.0 * h - n));
        }
    }
    return lerp(1.0, saturate(seen / SLICES) * under, fade);
}
