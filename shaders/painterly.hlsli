// What the painterly passes share (paint_guide, paint_flat, painterly .frag.hlsl): their
// uniforms, the camera, and the way patterns are laid on the world instead of on the screen.
#ifndef SD_PAINTERLY_HLSLI
#define SD_PAINTERLY_HLSLI
#include "common.hlsli"

cbuffer PainterlyFS : register(b0, space3) {
    float4 Brush;    // x strength, y stroke radius (px), z bristle streaks, w sample stride (px)
    float4 Ink;      // x line strength, y line width (px), z pigment edges, w paper grain
    float4 InkColor; // rgb linear ink colour, w wobble (px)
    float4 Size;     // xy scene texel size, z wobble seed, w pixels per 1080p pixel
    float4 Proj;     // x proj[2][2], y proj[3][2], z 1 = orthographic, w manual exposure (EV)
    float4 Detail;   // x detail (0 one brush size everywhere .. 1 small strokes where the picture is busy),
                     // y 1 = the paint mask holds something bare, z 1 = PaintAnchor holds moving meshes
    float4 CamPos;   // xyz the camera (perspective: where the rays start)
    float4 CamRight; // xyz unit right, w half the view's width at distance 1 (orthographic: half its width)
    float4 CamUp;    // xyz unit up, w the same for its height
    float4 CamFwd;   // xyz unit forward, w world size of a pixel at distance 1 (orthographic: anywhere)
    float4 Jitter;   // xy where this frame's jitter moved the picture (uv)
};

float3 compress(float3 c) { return c / (1.0 + c); }
float3 expand(float3 c) { return c / max(1.0 - c, 1e-4); }

// Distance along the view (metres) of a depth buffer value.
float viewDistance(float z) {
    if (Proj.z > 0.5) return (Proj.y - z) / Proj.x;
    return Proj.y / min(z + Proj.x, -1e-6);
}

// Where nothing was drawn, and the haze far behind it: painted broad and calm, without ink.
float skyAt(float z, float dist) {
    return z >= 0.999999 ? 1.0 : Proj.z > 0.5 ? 0.0 : smoothstep(50.0, 220.0, dist);
}

// From the camera through a pixel, one unit along the view.
float3 viewRay(float2 uv) {
    uv -= Jitter.xy;
    return CamFwd.xyz + CamRight.xyz * ((uv.x * 2.0 - 1.0) * CamRight.w) + CamUp.xyz * ((1.0 - uv.y * 2.0) * CamUp.w);
}

// The point a pixel's pattern is fixed to. Strokes, paper and pressure are laid out around it
// in 3D, so they stay on the ground, the walls and the sky while the camera moves.
struct Anchor {
    float3 q;   // the point: in the world, in the mesh's own space where that moves, or a direction in the sky
    float3 rx;  // dot(rx, offset from q) = pixels to the right on screen
    float3 ry;  // ... pixels down
    float3 rz;  // unit vector into the picture
    float unit; // the size of a pixel in q's units
};

Anchor worldAnchor(float2 uv, float z, float dist) {
    Anchor a;
    float3 ray = viewRay(uv);
    if (z >= 0.999999 && Proj.z < 0.5) { // the sky turns with the view but is too far away to pass by
        a.q = normalize(ray) * 40.0;
        a.unit = CamFwd.w * 40.0;
    } else if (Proj.z > 0.5) {
        a.q = CamPos.xyz + ray - CamFwd.xyz + CamFwd.xyz * dist;
        a.unit = CamFwd.w;
    } else {
        a.q = CamPos.xyz + ray * dist;
        a.unit = CamFwd.w * dist;
    }
    a.unit = max(a.unit, 1e-5);
    a.rx = CamRight.xyz / a.unit;
    a.ry = -CamUp.xyz / a.unit;
    a.rz = CamFwd.xyz;
    return a;
}

// Four random numbers per 3D cell.
float4 hash43(float3 p) {
    float4 p4 = frac(p.xyzx * float4(0.1031, 0.1030, 0.0973, 0.1099));
    p4 += dot(p4, p4.wzxy + 33.33);
    return frac((p4.xxyz + p4.yzzw) * p4.zywx);
}

// Noise fixed to the world whose grain stays about `size` pixels across at any distance: two
// octaves a factor of two apart, one fading out as the other fades in while you walk closer.
float anchoredNoise(Anchor a, float size) {
    float lod = log2(size * a.unit);
    float level = floor(lod), f = lod - level;
    float cell = exp2(level);
    float n = lerp(valueNoise(a.q / cell + level * 17.0), valueNoise(a.q / (cell * 2.0) + (level + 1.0) * 17.0), f) - 0.5;
    return 0.5 + n / sqrt(f * f + (1.0 - f) * (1.0 - f)); // the mix keeps its contrast
}
#endif
