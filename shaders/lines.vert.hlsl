// World-space debug lines (Renderer::drawLines).
#include "common.hlsli"

cbuffer LinesVS : register(b0, space1) {
    float4x4 ViewProj; // unjittered
};

struct VSInput {
    float3 position : TEXCOORD0;
    float4 color : TEXCOORD1; // linear
};

struct VSOutput {
    float4 position : SV_Position;
    float4 color : TEXCOORD0;
};

VSOutput main(VSInput input) {
    VSOutput o;
    o.position = mul(ViewProj, float4(input.position, 1.0));
    o.color = input.color;
    return o;
}
