// Painted storybook, step 1 (half resolution): the structure tensor of the picture, which
// gives each pixel the direction its brush stroke runs in (along the edges) and how strongly
// directional it is. painterly.frag.hlsl smooths and reads it.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(ExposureTex, 1);

cbuffer PaintTensorFS : register(b0, space3) {
    float4 Params;  // xy scene texel size, z manual exposure (EV), w unused
};

float3 exposed(float2 uv, float k) {
    float3 c = Scene.SampleLevel(SceneSampler, uv, 0).rgb * k;
    return c / (1.0 + c);  // compressed: highlights don't dominate the gradients
}

float4 main(PSInput input) : SV_Target0 {
    float k = exp2(ExposureTex.SampleLevel(ExposureTexSampler, float2(0.5, 0.5), 0).r + Params.z);
    // One half-resolution texel is two scene pixels; bilinear taps between them smooth a little.
    float2 d = Params.xy * 2.0;
    float2 uv = input.uv;
    float3 c00 = exposed(uv + float2(-d.x, -d.y), k), c10 = exposed(uv + float2(0, -d.y), k), c20 = exposed(uv + float2(d.x, -d.y), k);
    float3 c01 = exposed(uv + float2(-d.x, 0), k),                                           c21 = exposed(uv + float2(d.x, 0), k);
    float3 c02 = exposed(uv + float2(-d.x, d.y), k), c12 = exposed(uv + float2(0, d.y), k), c22 = exposed(uv + float2(d.x, d.y), k);
    // Sobel.
    float3 fx = (c20 + 2.0 * c21 + c22 - c00 - 2.0 * c01 - c02) * 0.25;
    float3 fy = (c02 + 2.0 * c12 + c22 - c00 - 2.0 * c10 - c20) * 0.25;
    return float4(dot(fx, fx), dot(fx, fy), dot(fy, fy), 1.0);
}
