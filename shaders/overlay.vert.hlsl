#include "common.hlsli"

cbuffer OverlayVS : register(b0, space1) {
    float4x4 Projection;  // pixel space, origin top-left
};

struct VSInput {
    float2 position : TEXCOORD0;
    float4 color : TEXCOORD1;
};

struct VSOutput {
    float4 position : SV_Position;
    float4 color : TEXCOORD0;
};

VSOutput main(VSInput input) {
    VSOutput o;
    o.position = mul(Projection, float4(input.position, 0.0, 1.0));
    o.color = input.color;
    return o;
}
