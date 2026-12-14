// Shadow cube face: store distance to the light / radius as depth.
#include "common.hlsli"

cbuffer ShadowFS : register(b0, space3) {
    float4 LightPosRadius;  // xyz world position, w radius
};

struct PSInput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
};

float main(PSInput input) : SV_Depth {
    return saturate(length(input.worldPos - LightPosRadius.xyz) / LightPosRadius.w);
}
