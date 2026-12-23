// Game UI quads (ui/UiDraw.h). params: x = corner radius, y = border width,
// z = softness (shadow blur), w = mode (0 shape, 1 shadow, 2 SDF text, 3 arc).
// An arc: shape.xy = from the centre, turned so that its middle is straight up; shape.z = radius of its middle,
// shape.w = half its thickness; params.x = half its angle.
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

// Signed distance to a piece of a ring whose ends point at the centre.
float ringPiece(float2 p, float radius, float halfWide, float halfAngle) {
    float r = length(p);
    float d = abs(r - radius) - halfWide;
    if (halfAngle < 3.1415) {
        p.x = abs(p.x);
        float s, c;
        sincos(halfAngle, s, c);
        float past = p.x * c + p.y * s;   // across the end, positive beyond it
        float along = p.x * s - p.y * c;  // along the end, negative on the far side of the centre
        d = max(d, along < 0.0 ? (past < 0.0 ? -r : r) : past);
    }
    return d;
}

float4 main(PSInput input) : SV_Target0 {
    float mode = input.params.w;
    float4 c;
    if (mode > 2.5) {
        float d = ringPiece(input.shape.xy, input.shape.z, input.shape.w, input.params.x);
        float4 fill = input.color;
        if (input.params.y > 0.0) fill = lerp(input.borderColor, fill, saturate(0.5 - (d + input.params.y)));
        c = float4(fill.rgb, fill.a * saturate(0.5 - d));
    } else if (mode > 1.5) {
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
