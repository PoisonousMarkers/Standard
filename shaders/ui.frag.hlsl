// Game UI quads (ui/UiDraw.h). params: x = corner radius, y = border width,
// z = softness (shadow blur), w = mode (0 shape, 1 shadow, 2 SDF text, 3 arc,
// 8 levels: x = the level, y = the next one, z = pixels for one unit).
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

// A picture of heights (UiDrawList::levels): red is the coarse part of how high it is and green the fine one, together 0 to 1.
// All that lies under the level is washed over, with a line along the edge and thinner ones that follow it, as on engraved
// charts. What lies between the level and the next one is hatched. Lengths are pixels on the screen, so the lines stay fine
// however large the picture is.
float levelOf(int2 at, int2 most) {
    float2 t = UiTexture.Load(int3(clamp(at, int2(0, 0), most), 0)).rg;
    return (t.x * 65280.0 + t.y * 255.0) / 65535.0;
}
float levelAt(float2 uv, float2 size) { // blended by hand: the two parts can't be blended each for itself
    float2 p = uv * size - 0.5;
    int2 at = int2(floor(p)), last = int2(size) - 1;
    float2 f = p - floor(p);
    f = f * f * (3.0 - 2.0 * f) * 0.35 + f * 0.65; // a little rounder than straight
    return lerp(lerp(levelOf(at, last), levelOf(at + int2(1, 0), last), f.x), lerp(levelOf(at + int2(0, 1), last), levelOf(at + int2(1, 1), last), f.x), f.y);
}
float4 levels(float2 uv, float2 local, float level, float next, float unit, float4 fill, float4 edge) {
    float2 size;
    UiTexture.GetDimensions(size.x, size.y);
    float2 perPixel = float2(length(ddx(uv) * size), length(ddy(uv) * size)); // texels
    float2 reach = max(perPixel, 1.0) * 2.5;
    float2 texel = reach / size;
    float h = levelAt(uv, size);
    float2 slope = float2(levelAt(uv + float2(texel.x, 0.0), size) - levelAt(uv - float2(texel.x, 0.0), size), levelAt(uv + float2(0.0, texel.y), size) - levelAt(uv - float2(0.0, texel.y), size));
    slope /= 2.0 * reach / perPixel; // of the height, for a pixel
    float steep = max(length(slope), 1e-6);
    float away = (level - h) / steep / unit; // about how far the edge is, more than 0 in the water
    float inside = saturate(away * unit + 0.5);
    float aa = 0.6 / unit;
    float waves = 0.0;
    for (int i = 1; i <= 3; ++i) {
        float at = 1.0 + 4.6 * i + 0.7 * i * i;
        waves = max(waves, (0.62 - 0.15 * i) * (1.0 - smoothstep(0.35, 0.55 + aa, abs(away - at))));
    }
    float shore = 1.0 - smoothstep(0.9, 1.0 + aa, abs(away - 0.4));
    float deep = saturate((level - h) * 2.2);
    float4 c = float4(fill.rgb, fill.a * (0.78 + 0.32 * deep) * inside);
    float ink = edge.a * max(shore, waves * inside);
    if (next > level) {
        float soon = saturate((next - h) / steep + 0.5) * (1.0 - inside);
        float stripe = abs(frac((local.x + local.y) / (10.0 * unit)) - 0.5) * 10.0; // units from the middle of a stripe
        c.a = max(c.a, fill.a * 0.30 * soon);
        ink = max(ink, edge.a * 0.42 * soon * (1.0 - smoothstep(0.3, 0.55 + aa, stripe)));
        float rim = 1.0 - smoothstep(0.4, 0.6 + aa, abs((next - h) / steep / unit));
        ink = max(ink, edge.a * 0.7 * rim * (1.0 - inside));
    }
    float a = ink + c.a * (1.0 - ink);
    float print = SAMPLE(UiTexture, uv).b; // what is printed there in dark ink stays dark under water
    return float4((edge.rgb * ink + c.rgb * c.a * (1.0 - ink)) / max(a, 1e-4), a * (1.0 - 0.94 * print));
}

float4 main(PSInput input) : SV_Target0 {
    float mode = input.params.w;
    float4 c;
    if (mode > 7.5) {
        c = levels(input.uv, input.shape.xy, input.params.x, input.params.y, max(input.params.z, 0.1), input.color, input.borderColor);
    } else if (mode > 2.5) {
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
