#include "common.hlsli"

cbuffer OverlayFS : register(b0, space3) {
    float4 Output;  // x = 1 when the shader must apply gamma (non-sRGB target)
};

struct PSInput {
    float4 position : SV_Position;
    float4 color : TEXCOORD0;
};

float4 main(PSInput input) : SV_Target0 {
    float3 c = input.color.rgb;
    if (Output.x > 0.5) c = linearToSrgb(c);
    return float4(c, input.color.a);
}
