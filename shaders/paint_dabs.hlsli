// The dabs of paint, shared by paint_dabs.frag.hlsl (which finds them) and painterly.frag.hlsl
// (which draws them). Include after declaring the PaintAnchor texture.
#ifndef SD_PAINT_DABS_HLSLI
#define SD_PAINT_DABS_HLSLI
#include "painterly.hlsli"

// Moving meshes carry their paint along: the pattern is laid out in the mesh's own space, and
// how that lies on the screen is read from the neighbouring pixels.
void anchorToMesh(inout Anchor a, float2 uv) {
    float4 c = PaintAnchor.SampleLevel(PaintAnchorSampler, uv, 0);
    if (c.w < 0.5) return;
    float4 l = PaintAnchor.SampleLevel(PaintAnchorSampler, uv - float2(Size.x, 0), 0);
    float4 r = PaintAnchor.SampleLevel(PaintAnchorSampler, uv + float2(Size.x, 0), 0);
    float4 u = PaintAnchor.SampleLevel(PaintAnchorSampler, uv - float2(0, Size.y), 0);
    float4 d = PaintAnchor.SampleLevel(PaintAnchorSampler, uv + float2(0, Size.y), 0);
    float3 dl = c.xyz - l.xyz, dr = r.xyz - c.xyz, du = c.xyz - u.xyz, dd = d.xyz - c.xyz;
    float3 gx = l.w > 0.5 && (r.w < 0.5 || dot(dl, dl) < dot(dr, dr)) ? dl : dr;
    float3 gy = u.w > 0.5 && (d.w < 0.5 || dot(du, du) < dot(dd, dd)) ? du : dd;
    a.q = c.xyz + 100.0;
    float xx = dot(gx, gx), xy = dot(gx, gy), yy = dot(gy, gy);
    float det = xx * yy - xy * xy;
    float3 n = cross(gx, gy);
    if (det <= 0.02 * xx * yy || dot(n, n) <= 0.0) return; // edge on: the world's axes will do
    a.rx = (gx * yy - gy * xy) / det;
    a.ry = (gy * xx - gx * xy) / det;
    a.rz = normalize(n);
}

// How the dabs lie at a pixel.
struct DabStyle {
    float2 dir;    // the stroke direction
    float level;   // dabs come in cells of 2^level (and the next size up) ...
    float f;       // ... and this is how far the smaller size has given way to the larger
    float spread;  // how far (radians, end to end) a dab may turn away from `dir`
    float vary;    // 0 dabs much alike .. 1 short and long, thin and fat ones mixed
    float across;  // how far the touches turn across the strokes under them
};

DabStyle dabStyle(Anchor a, float4 guide, float sky) {
    float D = saturate(Detail.x);
    float A = saturate(length(guide.xy));  // 0 isotropic .. 1 a clean edge
    float angle = 0.5 * atan2(guide.y, guide.x);
    DabStyle s;
    s.dir = float2(cos(angle), sin(angle));
    float size = max(Brush.y, 1.0) * 3.6 * lerp(1.0, 0.4, D * guide.z);
    size *= 1.0 + 0.5 * D * sky * (1.0 - guide.z);  // the sky is laid in with a broad brush
    float lod = log2(size * a.unit);
    s.level = floor(lod);
    s.f = lod - s.level;
    s.spread = D * lerp(1.3, 0.3, A) * (1.0 - 0.75 * sky);
    s.vary = D;
    // They cross where nothing in the picture gives the strokes a direction.
    s.across = 0.75 * D * (1.0 - smoothstep(0.15, 0.5, A)) * (1.0 - sky);
    return s;
}

// The dab of paint a pixel belongs to.
struct Dab {
    float covered;  // 0 between dabs (the underpainting shows) .. 1 inside one; soft at its outline
    float2 offset;  // from the dab's middle to the pixel, in pixels
    float along;    // -1 .. 1 from the dab's start to its end
    float across;   // -1 .. 1 across it
    float edge;     // 0 in the middle .. 1 at the outline
    float4 rnd;     // the dab's own random numbers
    float touch;    // 1: one of the bold touches over the rest
    float order;    // the topmost dab wins
    float code;     // which one it is, for the pixels around (0 .. 255)
};

Dab noDab() {
    Dab d;
    d.covered = 0.0;
    d.offset = 0.0;
    d.along = 0.0;
    d.across = 0.0;
    d.edge = 1.0;
    d.rnd = 0.5;
    d.touch = 0.0;
    d.order = -1.0;
    d.code = 0.0;
    return d;
}

float mod4(float x) { return x - 4.0 * floor(x * 0.25); }

// Dabs are ellipsoids scattered in 3D, seen where the painted surface cuts them. They sit in
// grids whose cells are a factor of two apart: around the brush's size, the smaller ones
// shrink away and the larger ones grow in one by one as the camera comes closer, so there is
// no moment at which the painting changes. Takes the dab of cell `id` if it covers the
// anchor and lies over `best`. larger: 0 or 1 sizes up; grid: 0 or 1, half a cell apart.
void takeDab(Anchor a, DabStyle s, float larger, float grid, float3 p, float3 id, inout Dab best) {
    float level = s.level + larger;
    float4 h = hash43(id + level * 31.0 + grid * 71.0);
    // Coming in or going out: the dab's own moment for it.
    float when = frac(h.x * 7.7 + h.w * 3.1);
    float grown = saturate((larger > 0.5 ? 1.6 * s.f - when : when - (1.6 * s.f - 0.6)) * 4.0);
    float touch = step(0.8, frac(h.y * 9.1 + h.z * 4.3));
    float order = frac(h.z * 7.31 + h.w * 3.17) + touch;
    if (grown <= 0.0 || order <= best.order) return;
    float cell = exp2(level);
    float cellPx = cell / a.unit;
    float3 d = (p - (id + 0.5 + (h.xyz - 0.5) * 0.5)) * cell;
    float2 o = float2(dot(d, a.rx), dot(d, a.ry));
    float2 perp = float2(-s.dir.y, s.dir.x);
    float turned = (frac(h.x * 13.7 + h.y * 5.3) - 0.5) * (s.spread + 1.2 * touch);
    float2 along = normalize(lerp(s.dir, perp, touch * s.across) + perp * turned);
    float len = cellPx * 0.74 * grown * lerp(0.85 + 0.15 * h.z, 0.55 + 0.45 * frac(h.z * 5.9), s.vary);
    float wid = cellPx * 0.36 * grown * (0.75 + 0.5 * h.w) * lerp(1.0, 0.7 + 0.55 * frac(h.w * 9.1), s.vary) * (1.0 - 0.45 * touch);
    float vn = dot(o, float2(-along.y, along.x)) / wid;
    // Bristles lift off at different lengths, so the ends are ragged.
    float lift = 0.5 + 0.5 * sin(vn * 9.0 + h.z * 91.0) * cos(vn * 4.3 + h.w * 57.0);
    float un = dot(o, along) / (len * (1.0 - 0.3 * Brush.z * lift));
    float w = dot(d, a.rz) / (cell * 0.72);
    float e = un * un * abs(un) + vn * vn + w * w;
    if (e >= 1.0) return;
    best.covered = 1.0 - smoothstep(0.72, 1.0, e);
    best.offset = o;
    best.along = un;
    best.across = vn;
    best.edge = e;
    best.rnd = h;
    best.touch = touch;
    best.order = order;
    best.code = mod4(id.x) + 4.0 * mod4(id.y) + 16.0 * mod4(id.z) + 64.0 * grid + 128.0 * (level - 2.0 * floor(level * 0.5));
}

// The topmost dab over the anchor, out of every one that could reach it.
Dab findDab(Anchor a, DabStyle s) {
    Dab best = noDab();
    [unroll] for (int layer = 0; layer < 4; ++layer) {
        float larger = layer >> 1, grid = layer & 1;
        float3 p = a.q / exp2(s.level + larger) + grid * 0.5;
        float3 base = floor(p - 0.5);
        [unroll] for (int i = 0; i < 8; ++i) takeDab(a, s, larger, grid, p, base + float3(i & 1, (i >> 1) & 1, i >> 2), best);
    }
    return best;
}

// The same for the one dab a neighbour found: its cell is the nearest with that code.
void tryDab(Anchor a, DabStyle s, float code, inout Dab best) {
    code = floor(code + 0.5);
    float odd = floor(code / 128.0);
    code -= odd * 128.0;
    float grid = floor(code / 64.0);
    code -= grid * 64.0;
    float3 m;
    m.z = floor(code / 16.0);
    m.y = floor((code - m.z * 16.0) / 4.0);
    m.x = code - m.z * 16.0 - m.y * 4.0;
    float larger = abs(odd - (s.level - 2.0 * floor(s.level * 0.5)));
    float3 p = a.q / exp2(s.level + larger) + grid * 0.5;
    takeDab(a, s, larger, grid, p, m + 4.0 * floor((p - 0.5 - m) * 0.25 + 0.5), best);
}
#endif
