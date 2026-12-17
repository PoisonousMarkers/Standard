// Denoiser for when Ray Reconstruction isn't there, part 1 (after SVGF, Schied et al. 2017):
// blend the traced light with last frame's where the same surface was visible, and track how
// noisy it is.
#include "rt.hlsli"

[RootSignature(RT_ROOT)]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID) {
    const int2 size = (int2)RenderSize.xy;
    if (any((int2)id >= size)) return;
    RWTexture2D<float4> outDiffuse = outTex(0), outSpecular = outTex(1), outMoments = outTex(2), outSurface = outTex(3);
    float depth = inTex(0)[id].r;
    float4 gNormal = inTex(1)[id];
    float3 diffuse = inTex(6)[id].rgb;
    float3 specular = inTex(7)[id].rgb;
    float2 motion = inTex(4)[id].xy;
    float z = linearDepth(min(depth, 0.999999));
    float3 n = decodeNormal(gNormal.xy);
    outSurface[id] = float4(gNormal.xy, z, gNormal.z);
    if (depth >= 1.0) {
        outDiffuse[id] = 0.0;
        outSpecular[id] = 0.0;
        outMoments[id] = 0.0;
        return;
    }

    float4 oldDiffuse = 0.0, oldSpecular = 0.0, oldMoments = 0.0;
    float weight = 0.0;
    if (Temporal.x > 0.5) {
        float2 p = ((id + 0.5) * RenderSize.zw + motion) * RenderSize.xy - 0.5;
        float2 base = floor(p), f = p - base;
        for (int k = 0; k < 4; ++k) {
            int2 o = int2(k & 1, k >> 1), q = (int2)base + o;
            if (any(q < 0) || any(q >= size)) continue;
            float4 old = inTex(11)[q];
            // The same surface: its distance and its orientation agree.
            if (abs(old.z - z) > 0.03 * z + 0.05 || dot(decodeNormal(old.xy), n) < 0.85) continue;
            float w = (o.x ? f.x : 1.0 - f.x) * (o.y ? f.y : 1.0 - f.y);
            oldDiffuse += inTex(8)[q] * w;
            oldSpecular += inTex(9)[q] * w;
            oldMoments += inTex(10)[q] * w;
            weight += w;
        }
    }
    float frames = 1.0, specularFrames = 1.0;
    if (weight > 0.05) {
        oldDiffuse /= weight;
        oldSpecular /= weight;
        oldMoments /= weight;
        frames = min(oldDiffuse.a + 1.0, 48.0);
        // Reflections slide over the surface as the camera moves: the smoother, the shorter the memory.
        float moving = saturate(length(motion * RenderSize.xy) * 0.5);
        specularFrames = min(oldSpecular.a + 1.0, lerp(48.0, lerp(4.0, 24.0, gNormal.z), moving));
    }
    float ld = luminance(diffuse), ls = luminance(specular);
    float4 moments = float4(ld, ld * ld, ls, ls * ls);
    outDiffuse[id] = float4(lerp(oldDiffuse.rgb, diffuse, 1.0 / frames), frames);
    outSpecular[id] = float4(lerp(oldSpecular.rgb, specular, 1.0 / specularFrames), specularFrames);
    outMoments[id] = float4(lerp(oldMoments.xy, moments.xy, 1.0 / frames), lerp(oldMoments.zw, moments.zw, 1.0 / specularFrames));
}
