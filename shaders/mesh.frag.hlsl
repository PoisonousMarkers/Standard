#include "common.hlsli"

struct PointLight {
    float4 positionRadius;  // xyz = world position, w = radius (light reaches zero here)
    float4 colorIntensity;  // rgb = linear color, a = intensity
};

cbuffer LightingFS : register(b0, space3) {
    float4 CameraPos;     // xyz
    float4 Ambient;       // rgb
    float4 FogColor;      // rgb
    float4 FogParams;     // x = start, y = end, z = enabled, w = light count
    float4 Output;        // x = 1 when the shader must apply gamma (non-sRGB target)
    PointLight Lights[MAX_POINT_LIGHTS];
};

#ifdef SD_DXC_SPIRV
[[vk::combinedImageSampler]]
#endif
Texture2D<float4> AlbedoTexture : register(t0, space2);
#ifdef SD_DXC_SPIRV
[[vk::combinedImageSampler]]
#endif
SamplerState AlbedoSampler : register(s0, space2);

struct PSInput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 color : TEXCOORD3;
    float4 emissive : TEXCOORD4;
};

float4 main(PSInput input) : SV_Target0 {
    float4 texel = AlbedoTexture.Sample(AlbedoSampler, input.uv);
    float3 albedo = input.color.rgb * texel.rgb;
    float alpha = input.color.a * texel.a;
    float3 result;

    if (input.emissive.w > 0.5) {
        result = albedo + input.emissive.rgb;  // unlit
    } else {
        float3 n = normalize(input.normal);
        float3 v = normalize(CameraPos.xyz - input.worldPos);
        float3 diffuse = Ambient.rgb;
        float3 specular = 0.0;

        int count = (int)FogParams.w;
        for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
            if (i >= count) break;
            float3 toLight = Lights[i].positionRadius.xyz - input.worldPos;
            float dist = length(toLight);
            float radius = max(Lights[i].positionRadius.w, 0.001);
            float3 l = toLight / max(dist, 0.0001);

            // Smooth falloff that reaches exactly zero at the radius.
            float x = saturate(dist / radius);
            float atten = (1.0 - x * x);
            atten *= atten;

            float3 radiance = Lights[i].colorIntensity.rgb * Lights[i].colorIntensity.a * atten;
            diffuse += radiance * saturate(dot(n, l));

            float3 h = normalize(l + v);
            specular += radiance * pow(saturate(dot(n, h)), 32.0) * 0.25;
        }
        result = albedo * diffuse + specular + input.emissive.rgb;
    }

    if (FogParams.z > 0.5) {
        float dist = length(CameraPos.xyz - input.worldPos);
        float f = saturate((dist - FogParams.x) / max(FogParams.y - FogParams.x, 0.0001));
        result = lerp(result, FogColor.rgb, f);
    }

    if (Output.x > 0.5) result = linearToSrgb(result);
    return float4(result, alpha);
}
