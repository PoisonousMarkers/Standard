// Reflection probe prefilter: one face of one mip of the filtered cube map. Each mip holds
// the captured scene convolved with the GGX lobe of a roughness (mip / last mip), importance
// sampled, reading blurrier source mips for sparse samples (Karis 2013; Filament).
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURECUBE(Source, 0);

cbuffer FilterFS : register(b0, space3) {
    float4 FilterParams;  // x face, y roughness, z source face size, w source mip count
};

float3 cubeDirection(float2 uv, int face) {
    float2 p = uv * 2.0 - 1.0;  // uv runs top-down
    float3 d;
    if (face == 0) d = float3(1.0, -p.y, -p.x);
    else if (face == 1) d = float3(-1.0, -p.y, p.x);
    else if (face == 2) d = float3(p.x, 1.0, p.y);
    else if (face == 3) d = float3(p.x, -1.0, -p.y);
    else if (face == 4) d = float3(p.x, -p.y, 1.0);
    else d = float3(-p.x, -p.y, -1.0);
    return normalize(d);
}

float2 hammersley(uint i, uint n) {
    uint b = i;
    b = (b << 16u) | (b >> 16u);
    b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u);
    b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u);
    b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u);
    b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u);
    return float2(float(i) / float(n), float(b) * 2.3283064365386963e-10);
}

float4 main(PSInput input) : SV_Target0 {
    int face = (int)FilterParams.x;
    float roughness = FilterParams.y;
    float3 N = cubeDirection(input.uv, face);
    if (roughness <= 0.0) return float4(Source.SampleLevel(SourceSampler, N, 0).rgb, 1.0);

    float a = roughness * roughness;
    float a2 = a * a;
    float3 up = abs(N.y) < 0.999 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 T = normalize(cross(up, N));
    float3 B = cross(N, T);
    // Solid angle of one source texel at mip 0.
    float texelSolidAngle = 4.0 * PI / (6.0 * FilterParams.z * FilterParams.z);

    const uint kSamples = 48u;
    float3 sum = 0.0;
    float weight = 0.0;
    [loop] for (uint i = 0u; i < kSamples; ++i) {
        float2 xi = hammersley(i, kSamples);
        float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a2 - 1.0) * xi.y));
        float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
        float phi = 2.0 * PI * xi.x;
        float3 H = T * (sinTheta * cos(phi)) + B * (sinTheta * sin(phi)) + N * cosTheta;
        float3 L = 2.0 * dot(N, H) * H - N;  // V = N
        float NoL = dot(N, L);
        if (NoL <= 0.0) continue;
        // pdf of L (= D * NoH / (4 VoH), with V = N) picks the source mip.
        float NoH = cosTheta;
        float d = (NoH * a2 - NoH) * NoH + 1.0;
        float D = a2 / (PI * d * d);
        float pdf = D * 0.25;
        float sampleSolidAngle = 1.0 / (kSamples * pdf + 1e-6);
        float lod = clamp(0.5 * log2(sampleSolidAngle / texelSolidAngle) + 1.0, 0.0, FilterParams.w - 1.0);
        float3 c = Source.SampleLevel(SourceSampler, L, lod).rgb;
        sum += min(c, 256.0) * NoL;
        weight += NoL;
    }
    return float4(sum / max(weight, 1e-4), 1.0);
}
