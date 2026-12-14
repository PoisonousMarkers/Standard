// Game UI quads (ui/UiDraw.h). params: x = corner radius, y = border width,
// z = softness (shadow blur), w = mode (0 shape, 1 shadow, 2 SDF text).
#include "common.hlsli"

SD_TEXTURE2D(UiTexture, 0);

cbuffer UiFS : register(b0, space3) {
    float4 Output; // x = 1 when the shader must apply gamma (non-sRGB target)
};

struct PSInput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : TEXCOORD1;
    float4 shape : TEXCOORD2;
    float4 params : TEXCOORD3;
    float4 borderColor : TEXCOORD4;
};

// Signed distance to a rounded box centred on the origin (negative inside).
float roundBox(float2 p, float2 halfSize, float radius) {
    float2 q = abs(p) - halfSize + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

float4 main(PSInput input) : SV_Target0 {
    float mode = input.params.w;
    float4 c;
    if (mode > 1.5) {
        // SDF text: 0.5 is the glyph edge; fwidth keeps the edge one pixel wide at any size.
        float dist = SAMPLE(UiTexture, input.uv).a;
        float w = max(fwidth(dist) * 0.7, 1e-4);
        c = input.color;
        c.a *= smoothstep(0.5 - w, 0.5 + w, dist);
    } else if (mode > 0.5) {
        float d = roundBox(input.shape.xy, input.shape.zw, input.params.x);
        float blur = input.params.z;
        c = input.color;
        c.a *= 1.0 - smoothstep(-blur, blur, d);
    } else {
        float d = roundBox(input.shape.xy, input.shape.zw, input.params.x);
        float coverage = saturate(0.5 - d);
        float4 fill = input.color * SAMPLE(UiTexture, input.uv);
        float border = input.params.y;
        if (border > 0.0) {
            float inner = saturate(0.5 - (d + border));
            fill = lerp(input.borderColor, fill, inner);
        }
        c = float4(fill.rgb, fill.a * coverage);
    }
    float3 rgb = c.rgb;
    if (Output.x > 0.5) rgb = linearToSrgb(rgb);
    return float4(rgb, c.a);
}
