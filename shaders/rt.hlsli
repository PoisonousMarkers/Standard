// Shared by the ray tracing passes (engine/src/render/RayTracingD3D12.cpp). These are plain
// Direct3D 12 compute shaders (shader model 6.6): SDL's GPU API has no ray tracing, so they
// don't follow its binding rules. Textures and buffers come straight from the descriptor heap;
// their indices are in the root constants.
#ifndef SD_RT_HLSLI
#define SD_RT_HLSLI
#include "frame.hlsli"

// Must match the root parameters in RayTracingD3D12.cpp. b0 in space 3 is FrameFS (frame.hlsli).
#define RT_ROOT                                                                                   \
    "RootFlags(CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED), RootConstants(num32BitConstants=32, b0), "     \
    "CBV(b0, space=3), SRV(t0), SRV(t1), "                                                        \
    "StaticSampler(s0, filter=FILTER_MIN_MAG_MIP_LINEAR), "                                       \
    "StaticSampler(s1, filter=FILTER_MIN_MAG_MIP_LINEAR, addressU=TEXTURE_ADDRESS_CLAMP, "        \
    "addressV=TEXTURE_ADDRESS_CLAMP, addressW=TEXTURE_ADDRESS_CLAMP)"

cbuffer PassConstants : register(b0) {
    uint4 In[3];      // descriptor indices read
    uint4 Out[2];     // descriptor indices written
    float4 Params[3]; // per pass
};
SamplerState LinearWrap : register(s0);
SamplerState LinearClamp : register(s1);

Texture2D<float4> inTex(uint i) { return ResourceDescriptorHeap[In[i / 4][i % 4]]; }
RWTexture2D<float4> outTex(uint i) { return ResourceDescriptorHeap[Out[i / 4][i % 4]]; }

// --- Random numbers: white noise, as Ray Reconstruction asks for (PCG) ---
struct Rng {
    uint state;
    float next() {
        state = state * 747796405u + 2891336453u;
        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        word = (word >> 22u) ^ word;
        return (word >> 8) * (1.0 / 16777216.0);
    }
    float2 next2() {
        float a = next();
        return float2(a, next());
    }
};
uint hashUint(uint v) {
    v = v * 747796405u + 2891336453u;
    uint w = ((v >> ((v >> 28u) + 4u)) ^ v) * 277803737u;
    return (w >> 22u) ^ w;
}
Rng makeRng(uint2 pixel, uint frame) {
    Rng r;
    r.state = hashUint(pixel.x + hashUint(pixel.y + hashUint(frame)));
    return r;
}

// --- Directions ---
// Orthonormal basis around n (Duff et al. 2017).
void basis(float3 n, out float3 t, out float3 b) {
    float s = n.z >= 0.0 ? 1.0 : -1.0;
    float a = -1.0 / (s + n.z);
    float c = n.x * n.y * a;
    t = float3(1.0 + s * n.x * n.x * a, s * c, -s * n.x);
    b = float3(c, s + n.y * n.y * a, -n.y);
}
float3 cosineDirection(float3 n, float2 u) {
    float r = sqrt(u.x), phi = 2.0 * PI * u.y;
    float3 t, b;
    basis(n, t, b);
    return normalize(t * (r * cos(phi)) + b * (r * sin(phi)) + n * sqrt(max(1.0 - u.x, 0.0)));
}
// A direction within a cone around d.
float3 coneDirection(float3 d, float cosMax, float2 u) {
    float c = lerp(cosMax, 1.0, u.x), s = sqrt(max(1.0 - c * c, 0.0)), phi = 2.0 * PI * u.y;
    float3 t, b;
    basis(d, t, b);
    return normalize(t * (s * cos(phi)) + b * (s * sin(phi)) + d * c);
}
float3 sphereDirection(float2 u) {
    float z = 1.0 - 2.0 * u.x, r = sqrt(max(1.0 - z * z, 0.0)), phi = 2.0 * PI * u.y;
    return float3(r * cos(phi), r * sin(phi), z);
}
// A visible GGX normal (Dupuy & Benyoub 2023). v is in tangent space, z along the normal.
float3 sampleVndf(float3 v, float a, float2 u) {
    float3 vs = normalize(float3(v.xy * a, v.z));
    float phi = 2.0 * PI * u.x;
    float z = (1.0 - u.y) * (1.0 + vs.z) - vs.z;
    float s = sqrt(saturate(1.0 - z * z));
    float3 h = float3(s * cos(phi), s * sin(phi), z) + vs;
    return normalize(float3(h.xy * a, max(h.z, 1e-6)));
}

// --- GGX, the same model as mesh.frag.hlsl ---
float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * d * d + 1e-7);
}
float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}
float3 F_Schlick(float3 f0, float VoH) { return f0 + (1.0 - f0) * pow5(1.0 - VoH); }
float2 envBRDFApprox(float roughness, float NoV) {
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// What a pixel of the G-buffer shows, from the alpha of its emissive target (GBUFFER in mesh.frag.hlsl).
bool isGlass(float kind) { return kind > 0.3 && kind < 0.5; }
bool isTerrain(float kind) { return kind > 0.1 && kind < 0.3; }

struct Surface {
    float3 diffuse;     // albedo of the diffuse part
    float3 f0;
    float3 specAlbedo;  // directional albedo of the specular part (energy compensated)
    float3 energy;      // multiple scattering compensation
    float roughness;
};
Surface makeSurface(float3 albedo, float metallic, float roughness, float NoV) {
    Surface s;
    s.roughness = clamp(roughness, 0.02, 1.0);
    s.diffuse = albedo * (1.0 - metallic);
    s.f0 = lerp(0.04, albedo, metallic);
    float2 ab = envBRDFApprox(s.roughness, NoV);
    s.energy = 1.0 + s.f0 * (1.0 / max(ab.x + ab.y, 1e-3) - 1.0);
    s.specAlbedo = max((s.f0 * ab.x + ab.y) * s.energy, 1e-3);
    return s;
}

// The sky as a lat-long map, with more rows near the horizon, where it changes fastest.
float2 skyMapUv(float3 d) {
    float e = asin(clamp(d.y, -1.0, 1.0)) * (2.0 * INV_PI);
    return float2(atan2(d.z, d.x) * (0.5 * INV_PI) + 0.5, 0.5 - 0.5 * sign(e) * sqrt(abs(e)));
}
float3 skyMapDirection(float2 uv) {
    float v = 1.0 - 2.0 * uv.y;
    float e = sign(v) * v * v * (0.5 * PI), phi = (uv.x - 0.5) * 2.0 * PI;
    return float3(cos(e) * cos(phi), sin(e), cos(e) * sin(phi));
}

float3 clampLuminance(float3 c, float limit) {
    float l = luminance(c);
    return l > limit ? c * (limit / l) : c;
}

#endif
