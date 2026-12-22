// Screen-space ambient occlusion (normal-oriented hemisphere), half resolution.
#include "frame.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURE2D(Normals, 1);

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
    return lerp(1.0, pow(saturate(ao), 1.6), fade);
}
