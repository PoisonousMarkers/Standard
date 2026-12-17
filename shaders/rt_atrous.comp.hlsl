// Denoiser for when Ray Reconstruction isn't there, part 2: an edge-aware blur that widens with
// every iteration (a-trous wavelet), guided by normals, depth and the measured noise.
// In: 0 depth, 1 surface (oct normal, distance, roughness), 6 diffuse, 7 specular, 10 moments.
#include "rt.hlsli"

static const float kKernel[3] = {0.375, 0.25, 0.0625};

// The first iteration reads rt_temporal's output, whose alpha is the number of frames blended;
// later ones carry the variance of the blurred light there.
float variance(float2 moments, float4 light) {
    float v = max(moments.y - moments.x * moments.x, 0.0);
    if (light.a < 4.0) v = max(v, pow2(luminance(light.rgb)) * (4.0 / max(light.a, 1.0)));  // too little history to tell
    return v / max(light.a, 1.0);
}

[RootSignature(RT_ROOT)]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID) {
    const int2 size = (int2)RenderSize.xy;
    if (any((int2)id >= size)) return;
    const int stride = (int)Params[0].x;
    const bool first = stride == 1;
    RWTexture2D<float4> outDiffuse = outTex(0), outSpecular = outTex(1);
    float4 d0 = inTex(6)[id], s0 = inTex(7)[id];
    if (inTex(0)[id].r >= 1.0) {
        outDiffuse[id] = 0.0;
        outSpecular[id] = 0.0;
        return;
    }
    if (first) {
        float4 m = inTex(10)[id];
        d0.a = variance(m.xy, d0);
        s0.a = variance(m.zw, s0);
    }
    const float4 center = inTex(1)[id];
    const float3 n = decodeNormal(center.xy);
    const float ld = luminance(d0.rgb), ls = luminance(s0.rgb);
    const float sigmaD = 4.0 * sqrt(d0.a) + 0.01 * ld + 1e-4, sigmaS = 4.0 * sqrt(s0.a) + 0.01 * ls + 1e-4;
    const float specularReach = saturate(center.w * 3.0 - 0.1);  // sharp reflections stay sharp
    float4 sumD = d0, sumS = s0;
    float wD = 1.0, wS = 1.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            if (x == 0 && y == 0) continue;
            int2 q = (int2)id + int2(x, y) * stride;
            if (any(q < 0) || any(q >= size)) continue;
            float4 g = inTex(1)[q];
            float w = kKernel[abs(x)] * kKernel[abs(y)] / (kKernel[0] * kKernel[0]);
            w *= pow(saturate(dot(decodeNormal(g.xy), n)), 64.0);
            w *= exp(-abs(g.z - center.z) / (0.01 * center.z * length(float2(x, y) * stride) + 0.01));
            if (w < 1e-4) continue;
            float4 d = inTex(6)[q], s = inTex(7)[q];
            if (first) {
                float4 m = inTex(10)[q];
                d.a = variance(m.xy, d);
                s.a = variance(m.zw, s);
            }
            float a = w * exp(-abs(luminance(d.rgb) - ld) / sigmaD);
            float b = w * exp(-abs(luminance(s.rgb) - ls) / sigmaS) * specularReach * exp(-abs(g.w - center.w) * 10.0);
            sumD += float4(d.rgb * a, d.a * a * a);
            sumS += float4(s.rgb * b, s.a * b * b);
            wD += a;
            wS += b;
        }
    outDiffuse[id] = float4(sumD.rgb / wD, sumD.a / (wD * wD));
    outSpecular[id] = float4(sumS.rgb / wS, sumS.a / (wS * wS));
}
