// Shared shader declarations.
//
// SDL GPU resource binding rules (both DXIL and SPIR-V):
//   vertex   stage: textures/storage buffers in space0 (t), uniform buffers in space1 (b)
//   fragment stage: textures/storage buffers in space2 (t), uniform buffers in space3 (b)
// A vertex shader that wants the SD_TEXTURE* macros defines SD_TEXTURE_SPACE as space0 first.
// Each fragment texture tN is paired with sampler sN (SDL binds them as combined
// texture-samplers), so declare textures with the SD_TEXTURE* macros below.
// Vertex inputs use TEXCOORD<n>, where n is the vertex attribute location.
// Matrices are column-major (matching GLM); transform with mul(M, v).
#ifndef SD_COMMON_HLSLI
#define SD_COMMON_HLSLI

#define MAX_POINT_LIGHTS 32 // Renderer::kMaxPointLights
#define PI 3.14159265359
#define INV_PI 0.31830988618

#ifdef SD_DXC_SPIRV
#define SD_COMBINED [[vk::combinedImageSampler]]
#else
#define SD_COMBINED
#endif

#ifndef SD_TEXTURE_SPACE
#define SD_TEXTURE_SPACE space2
#endif

#define SD_TEXTURE2D(name, slot) \
    SD_COMBINED Texture2D<float4> name : register(t##slot, SD_TEXTURE_SPACE); \
    SD_COMBINED SamplerState name##Sampler : register(s##slot, SD_TEXTURE_SPACE)

#define SD_TEXTURECUBEARRAY(name, slot) \
    SD_COMBINED TextureCubeArray<float4> name : register(t##slot, SD_TEXTURE_SPACE); \
    SD_COMBINED SamplerState name##Sampler : register(s##slot, SD_TEXTURE_SPACE)

#define SD_TEXTURE2DARRAY(name, slot) \
    SD_COMBINED Texture2DArray<float4> name : register(t##slot, SD_TEXTURE_SPACE); \
    SD_COMBINED SamplerState name##Sampler : register(s##slot, SD_TEXTURE_SPACE)

#define SD_TEXTURE3D(name, slot) \
    SD_COMBINED Texture3D<float4> name : register(t##slot, SD_TEXTURE_SPACE); \
    SD_COMBINED SamplerState name##Sampler : register(s##slot, SD_TEXTURE_SPACE)

#define SD_TEXTURECUBE(name, slot) \
    SD_COMBINED TextureCube<float4> name : register(t##slot, SD_TEXTURE_SPACE); \
    SD_COMBINED SamplerState name##Sampler : register(s##slot, SD_TEXTURE_SPACE)

#define SAMPLE(name, uv) name.Sample(name##Sampler, uv)
#define SAMPLE_LOD(name, uv, lod) name.SampleLevel(name##Sampler, uv, lod)

// Exact sRGB transfer functions.
float3 linearToSrgb(float3 c) {
    c = max(c, 0.0);
    return lerp(c * 12.92, 1.055 * pow(c, 1.0 / 2.4) - 0.055, step(0.0031308, c));
}
float3 srgbToLinear(float3 c) {
    c = max(c, 0.0);
    return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
}

float luminance(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float pow2(float x) { return x * x; }
float pow5(float x) { float x2 = x * x; return x2 * x2 * x; }

// Interleaved gradient noise (Jimenez 2014): cheap, well-distributed per-pixel noise
// that TAA resolves nicely. Pass the frame index to animate it.
float ign(float2 pixel, float frame) {
    pixel += 5.588238 * fmod(frame, 64.0);
    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

float hash13(float3 p) {
    p = frac(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}

// Smooth 3D value noise in [0, 1].
float valueNoise(float3 p) {
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(i);
    float n100 = hash13(i + float3(1, 0, 0));
    float n010 = hash13(i + float3(0, 1, 0));
    float n110 = hash13(i + float3(1, 1, 0));
    float n001 = hash13(i + float3(0, 0, 1));
    float n101 = hash13(i + float3(1, 0, 1));
    float n011 = hash13(i + float3(0, 1, 1));
    float n111 = hash13(i + float3(1, 1, 1));
    return lerp(lerp(lerp(n000, n100, f.x), lerp(n010, n110, f.x), f.y),
                lerp(lerp(n001, n101, f.x), lerp(n011, n111, f.x), f.y), f.z);
}

// Octahedral normal encoding (unit vector <-> [-1,1]^2).
float2 octWrap(float2 v) { return (1.0 - abs(v.yx)) * float2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0); }
float2 encodeNormal(float3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    n.xy = n.z >= 0.0 ? n.xy : octWrap(n.xy);
    return n.xy;
}
float3 decodeNormal(float2 e) {
    float3 n = float3(e.x, e.y, 1.0 - abs(e.x) - abs(e.y));
    float t = saturate(-n.z);
    n.x += n.x >= 0.0 ? -t : t;
    n.y += n.y >= 0.0 ? -t : t;
    return normalize(n);
}

// Clip-space depth (0..1) + uv to world position. uv has +y down (texture space).
float3 worldFromDepth(float2 uv, float depth, float4x4 invViewProj) {
    float4 clip = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
    float4 w = mul(invViewProj, clip);
    return w.xyz / w.w;
}

// World position to texture uv (xy) and depth (z).
float3 projectToUv(float3 world, float4x4 viewProj) {
    float4 clip = mul(viewProj, float4(world, 1.0));
    clip.xyz /= clip.w;
    return float3(clip.x * 0.5 + 0.5, 0.5 - clip.y * 0.5, clip.z);
}

// --- Lighting data shared by the lit mesh shader and the volumetric fog ---

struct Light {
    float4 positionRadius;  // xyz world position, w radius (reaches zero here)
    float4 colorIntensity;  // rgb linear colour, a intensity
    float4 directionCos;    // xyz spot direction, w cos(outer half angle); <= -1 for omni lights
    float4 params;          // x cos(inner half angle), y shadow slot (-1 none), z volumetric, w source radius
};

// Distance attenuation. mode 0 = physical inverse-square, 1 = legacy smooth curve.
float lightFalloff(float dist, float radius, float mode) {
    float x = saturate(dist / max(radius, 0.001));
    if (mode > 0.5) {
        float a = 1.0 - x * x;
        return a * a;
    }
    float x2 = x * x;
    float window = saturate(1.0 - x2 * x2);
    return window * window / max(dist * dist, 0.05);
}

float spotFactor(Light light, float3 l) {
    float cosOuter = light.directionCos.w;
    if (cosOuter <= -1.0) return 1.0;
    float cd = dot(-l, light.directionCos.xyz);
    float t = saturate((cd - cosOuter) / max(light.params.x - cosOuter, 1e-4));
    return t * t;
}

#endif
