// Game UI quads (ui/UiDraw.h): rounded rectangles, shadows, images and SDF text.
#include "common.hlsli"

cbuffer UiVS : register(b0, space1) {
    float4x4 Projection; // pixel space, origin top-left
};

struct VSInput {
    float2 position : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float4 color : TEXCOORD2;
    float2 local : TEXCOORD3;
    float2 halfSize : TEXCOORD4;
    float4 params : TEXCOORD5;
    float4 borderColor : TEXCOORD6;
};

struct VSOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : TEXCOORD1;
    float4 shape : TEXCOORD2; // xy = local, zw = half size
    float4 params : TEXCOORD3;
    float4 borderColor : TEXCOORD4;
};

VSOutput main(VSInput input) {
    VSOutput o;
    o.position = mul(Projection, float4(input.position, 0.0, 1.0));
    o.uv = input.uv;
    o.color = input.color;
    o.shape = float4(input.local, input.halfSize);
    o.params = input.params;
    o.borderColor = input.borderColor;
    return o;
}
