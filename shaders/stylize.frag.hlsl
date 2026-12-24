// The finished picture shown another way (PostProcess::style): drawn, printed, or seen through some machine.
// It reads the tonemapped picture, and the depth and normals under it for outlines and shapes. Everything is
// worked out in display-encoded values, and sizes are in pixels of a picture 1080 lines high.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Picture, 0);
SD_TEXTURE2D(SceneDepth, 1);
SD_TEXTURE2D(Normals, 2); // oct normal, roughness, metallic

cbuffer StylizeFS : register(b0, space3) {
    float4x4 InvViewProj; // without the jitter
    float4 Size;    // 1 / width, 1 / height, width, height
    float4 Style;   // which (PictureStyle), how much, seconds, 1 = the picture is stored display-encoded
    float4 Ink;     // sRGB
    float4 Paper;   // sRGB
    float4 Proj;    // proj[2][2], proj[3][2], 1 = orthographic
    float4 Jitter;  // where this frame's jitter moved depth and normals (uv), 1 / their size
    float4 Eye;     // world
};

#define OLD_FILM 1
#define COMIC 2
#define CARTOON 3
#define PENCIL 4
#define ENGRAVING 5
#define PIXELS 6
#define ONE_BIT 7
#define TAPE 8
#define TUBE 9
#define NIGHT_VISION 10
#define HEAT 11
#define SURVEY 12
#define LETTERS 13
#define MINIATURE 14
#define WARM_ONLY 15
#define TWO_TONE 16

static const float kFar = 400.0; // metres: from here on it is sky or as good as

float3 pictureAt(float2 uv) {
    const float3 c = SAMPLE_LOD(Picture, uv, 0).rgb;
    return Style.w > 0.5 ? c : linearToSrgb(c);
}
float noise2(float2 p) {
    const float2 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(hash13(float3(i, 1.0)), hash13(float3(i + float2(1, 0), 1.0)), u.x),
                lerp(hash13(float3(i + float2(0, 1), 1.0)), hash13(float3(i + float2(1, 1), 1.0)), u.x), u.y);
}
float3 saturated(float3 c, float by) { return max(lerp(luminance(c), c, by), 0.0); }
float3 contrasted(float3 c, float by) { return saturate((c - 0.5) * by + 0.5); }
// The drawn looks have few tones, and would make one black patch of all that is dark: this spreads the shade out
// first, so that what stands in it can still be seen. The light half stays as it is.
float opened(float l) { return lerp(pow(max(l, 0.0), 0.58), l, smoothstep(0.0, 0.55, l)); }
float3 opened(float3 c) {
    const float l = luminance(c);
    return c * (opened(l) / max(l, 0.004));
}
float2 turned(float2 p, float angle) {
    const float s = sin(angle), c = cos(angle);
    return float2(c * p.x - s * p.y, s * p.x + c * p.y);
}

// Between four texels by hand: the depth's format need not be filterable, and without it the jitter would show as
// lines that tremble.
float depthAt(float2 uv) {
    const float2 pos = (uv + Jitter.xy) / Jitter.zw - 0.5, i = floor(pos), f = pos - i;
    const float a = SAMPLE_LOD(SceneDepth, (i + 0.5) * Jitter.zw, 0).r, b = SAMPLE_LOD(SceneDepth, (i + float2(1.5, 0.5)) * Jitter.zw, 0).r;
    const float c = SAMPLE_LOD(SceneDepth, (i + float2(0.5, 1.5)) * Jitter.zw, 0).r, d = SAMPLE_LOD(SceneDepth, (i + 1.5) * Jitter.zw, 0).r;
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}
// One over the distance: straight along any flat thing, so only its ends bend it.
float nearness(float z) { return Proj.z > 0.5 ? Proj.x / (Proj.y - z) : -min(z + Proj.x, -1e-6) / abs(Proj.y); }
float3 normalAt(float2 uv) { return decodeNormal(SAMPLE_LOD(Normals, uv + Jitter.xy, 0).xy); }

// Which way the surface faces a step to one side: the mean of six spots there.
float3 sideOf(float2 uv, float2 out_, float2 along) {
    float3 sum = 0.0;
    [unroll] for (int i = 0; i < 6; ++i) sum += normalAt(uv + out_ * (i < 3 ? 1.0 : 2.2) + along * (i % 3 - 1) * 1.5);
    return normalize(sum + 1e-5);
}

// Outlines, 0..1: x where one thing stands in front of another, y where a surface turns. `width` in pixels.
float2 outlines(float2 uv, float width) {
    const float2 w = width * Size.xy;
    const float at = nearness(depthAt(uv)), least = 1.0 / kFar;
    const float left = nearness(depthAt(uv - float2(w.x, 0))), right = nearness(depthAt(uv + float2(w.x, 0)));
    const float up = nearness(depthAt(uv - float2(0, w.y))), down = nearness(depthAt(uv + float2(0, w.y)));
    const float bend = max(abs(left + right - 2.0 * at), abs(up + down - 2.0 * at));
    float front = smoothstep(0.05, 0.16, bend / (max(at, max(max(left, right), max(up, down))) + least));
    // Only round what can be seen: no line gives away a thing that fog or water hides.
    const float a = luminance(pictureAt(uv - 2.0 * w)), b = luminance(pictureAt(uv + 2.0 * w));
    const float c = luminance(pictureAt(uv + float2(2.0, -2.0) * w)), d = luminance(pictureAt(uv + float2(-2.0, 2.0) * w));
    front *= smoothstep(0.006, 0.030, max(max(a, b), max(c, d)) - min(min(a, b), min(c, d)));
    // Each side is the mean of a few spots: the grain of rough concrete would cover a wall with specks.
    const float2 x = float2(w.x, 0), y = float2(0, w.y);
    const float turned_ = 1.0 - min(dot(sideOf(uv, -x, y), sideOf(uv, x, y)), dot(sideOf(uv, -y, x), sideOf(uv, y, x)));
    const float turn = smoothstep(0.22, 0.70, turned_) * saturate(at * 26.0 - 0.15);
    return float2(front, turn);
}

// The calmest of the four corners round a pixel (Kuwahara): flat patches with clean edges. 36 samples.
float3 flattened(float2 uv, float radius) {
    float3 best = 0.0;
    float calm = 1e9;
    const float2 s = radius * 0.5 * Size.xy;
    [unroll] for (int q = 0; q < 4; ++q) {
        const float2 way = float2(q & 1, q >> 1) * 2.0 - 1.0;
        float3 sum = 0.0, squares = 0.0;
        [unroll] for (int i = 0; i < 9; ++i) {
            const float3 c = pictureAt(uv + way * float2(i % 3, i / 3) * s);
            sum += c;
            squares += c * c;
        }
        sum /= 9.0;
        const float spread = dot(abs(squares / 9.0 - sum * sum), float3(1.0, 1.0, 1.0));
        if (spread < calm) calm = spread, best = sum;
    }
    return best;
}

// 0..1 in 4 x 4 or, finer, 8 x 8 steps.
float bayer2(float2 p) { p = fmod(p, 2.0); return p.x * 2.0 + p.y * 3.0 - 4.0 * p.x * p.y; }
float bayer4(float2 p) { return (4.0 * bayer2(p) + bayer2(floor(p * 0.5)) + 0.5) / 16.0; }
float bayer8(float2 p) { return (16.0 * bayer2(p) + 4.0 * bayer2(floor(p * 0.5)) + bayer2(floor(p * 0.25)) + 0.5) / 64.0; }

// --- As on old film -------------------------------------------------------------------------

float3 oldFilm(float2 uv, float px) {
    const float frame = floor(Style.z * 18.0);
    uv += (float2(hash13(float3(frame, 3.1, 0)), hash13(float3(frame, 7.7, 0))) - 0.5) * float2(0.0007, 0.0013);
    float3 c = pictureAt(uv);
    const float2 p = uv * Size.zw / px;
    const float2 seed = float2(hash13(float3(frame, 1.3, 2.0)), hash13(float3(frame, 5.9, 2.0))) * 700.0;
    const float grain = noise2(p / max(1.7, 1.2 / px) + seed) + 0.6 * noise2(p / 4.1 + seed.yx) - 0.8;
    const float l = luminance(c);
    c += grain * 0.12 * (0.35 + 0.65 * (1.0 - abs(2.0 * l - 1.0)));
    c *= 1.0 + 0.05 * (hash13(float3(frame, 9.0, 0)) - 0.5) + 0.025 * sin(Style.z * 5.1);
    // Dust: at most one speck or hair in each part of the picture, and in few of them.
    const float2 cell = floor(p / 210.0), in01 = frac(p / 210.0);
    const float3 r = float3(hash13(float3(cell, frame)), hash13(float3(cell, frame + 0.37)), hash13(float3(cell, frame + 0.71)));
    if (r.x < 0.035) {
        float2 d = turned((in01 - 0.2 - 0.6 * r.yz) * 210.0, r.y * 40.0);
        d.x += 0.02 * d.y * d.y * (r.z - 0.5);
        const bool hair = r.z > 0.6;
        const float speck = hair ? smoothstep(1.3, 0.4, abs(d.x)) * step(abs(d.y), 14.0) : smoothstep(3.6, 1.6, length(d * float2(1.0, 0.6 + r.y)));
        c = lerp(c, r.y > 0.5 ? 0.92 : 0.06, speck * 0.75);
    }
    // Two scratches that come and go along the film.
    [unroll] for (int i = 0; i < 2; ++i) {
        const float part = floor(Style.z * 0.7 + i * 0.5);
        const float x = hash13(float3(part, i, 4.0)) * Size.z / px + (noise2(float2(Style.z * 3.0, i * 9.0)) - 0.5) * 7.0;
        const float on = step(hash13(float3(part, i, 8.0)), 0.45) * (0.4 + 0.6 * noise2(float2(p.y / 90.0, frame)));
        c += 0.20 * on * smoothstep(1.1, 0.2, abs(p.x - x));
    }
    return saturate(c);
}

// --- Drawn ----------------------------------------------------------------------------------

float3 comic(float2 uv, float px) {
    float3 c = saturated(opened(flattened(uv, 4.0 * px)), 1.75);
    c = lerp(c, contrasted(c, 1.25), smoothstep(0.15, 0.45, luminance(c)));  // not in the shade, which it would cut off
    const float l = max(luminance(c), 1e-3), steps = 4.0;
    const float s = l * steps, at = floor(s) + smoothstep(0.42, 0.58, frac(s));
    c = saturate(c / l * max(at / steps, 0.13));
    // Dots in the shade, larger where it is darker.
    const float2 g = frac(turned(uv * Size.zw, 0.7854) / (6.5 * px)) - 0.5;
    const float shade = saturate((0.60 - l) / 0.45), dots = smoothstep(0.08, -0.08, length(g) - 0.52 * sqrt(shade) * step(0.02, shade));
    c *= lerp(1.0, float3(0.60, 0.62, 0.78), dots);
    const float2 e = outlines(uv, 1.5 * px);
    const float ink = max(max(e.x, e.y * 0.9), smoothstep(0.045, 0.01, l));
    return lerp(c, float3(0.035, 0.03, 0.05), ink);
}

float3 cartoon(float2 uv, float px) {
    float3 c = saturated(opened(flattened(uv, 7.0 * px)), 1.65);
    const float l = max(luminance(c), 1e-3), s = l * 5.0;
    c = saturate(c / l * (floor(s) + smoothstep(0.25, 0.75, frac(s)) + 0.35) / 5.0);
    const float2 e = outlines(uv, 1.1 * px);
    return lerp(c, c * float3(0.22, 0.17, 0.24), max(e.x, e.y * 0.75) * 0.92);
}

// One layer of pencil strokes: 0 paper .. 1 graphite.
float strokes(float2 p, float angle, float apart, float dark) {
    float2 q = turned(p, angle);
    q.y += 3.0 * (noise2(q / float2(120.0, 40.0)) - 0.5);
    const float row = floor(q.y / apart), across = abs(frac(q.y / apart) - 0.5) * 2.0;
    const float pressed = noise2(float2(q.x / 34.0 + hash13(float3(row, angle, 1.0)) * 91.0, row * 7.3));
    return smoothstep(1.0, 0.35, across + 0.55 * (1.0 - pressed)) * dark;
}
float3 pencil(float2 uv, float px) {
    const float2 p = uv * Size.zw / px;
    const float2 bent = uv + (float2(noise2(p / 26.0), noise2(p / 26.0 + 40.0)) - 0.5) * 2.6 * px * Size.xy; // no line is quite straight
    const float3 c = flattened(bent, 3.0 * px);
    const float l = saturate((opened(luminance(c)) - 0.5) * 1.35 + 0.54);
    const float tooth = noise2(p / 1.6) * 0.6 + noise2(p / 3.7 + 9.0) * 0.4;
    float g = strokes(p, 0.72, 5.0, smoothstep(0.66, 0.40, l) * 0.55);
    g = max(g, strokes(p, -0.62, 5.6, smoothstep(0.42, 0.22, l) * 0.72));
    g = max(g, strokes(p, 1.45, 4.4, smoothstep(0.24, 0.06, l) * 0.90));
    g = max(g, 0.62 * smoothstep(0.30, 0.02, l));
    const float2 e = outlines(bent, lerp(1.1, 2.1, saturate(9.0 * nearness(depthAt(bent)))) * px), again = outlines(bent + float2(1.8, -1.2) * px * Size.xy, 0.8 * px); // gone over twice
    g = max(g, max(max(e.x, e.y * 0.75) * 1.1, again.x * 0.45));
    g *= 0.62 + 0.62 * tooth;
    const float3 sheet = Paper.rgb * (0.965 + 0.06 * tooth);
    // A little colour rubbed in under the lines.
    const float3 wash = lerp(1.0, saturate(saturated(c, 1.7) / max(luminance(c), 0.12)), 0.42);
    return lerp(sheet * lerp(1.0, wash, saturate(1.25 - l)), Ink.rgb, saturate(g));
}

float3 engraving(float2 uv, float px) {
    const float2 p = uv * Size.zw / px;
    const float l = saturate((opened(luminance(flattened(uv, 6.0 * px))) - 0.5) * 1.4 + 0.64);
    const float at = nearness(depthAt(uv));
    // The lines lean with the surface they lie on.
    const float3 n = normalAt(uv);
    const float lean = at > 1.0 / kFar ? (n.x * 0.8 + n.z * 0.6 + n.y * 0.3) * 8.0 : 5.0 * sin(p.x / 150.0);
    const float apart = 6.6;
    const float a = abs(frac((turned(p, 0.30).y + lean) / apart) - 0.5) * 2.0;
    const float b = abs(frac((turned(p, -0.85).y - lean) / apart) - 0.5) * 2.0;
    const float soft = 0.24;
    float ink = smoothstep(-soft, soft, (1.0 - l) * 1.12 - 0.06 - a);
    ink = max(ink, smoothstep(-soft, soft, saturate(0.46 - l) * 1.9 - b));
    const float2 e = outlines(uv, 1.1 * px);
    ink = max(ink, max(e.x, e.y * 0.6));
    const float3 sheet = Paper.rgb * (0.97 + 0.05 * noise2(p / 2.3));
    return lerp(sheet, Ink.rgb, saturate(ink) * 0.96);
}

// --- Few colours ----------------------------------------------------------------------------

float3 blockAt(float2 middle, float size) { // four samples, so that nothing thin flickers in and out
    const float2 o = 0.25 * size * Size.xy;
    return 0.25 * (pictureAt(middle + o) + pictureAt(middle - o) + pictureAt(middle + float2(o.x, -o.y)) + pictureAt(middle + float2(-o.x, o.y)));
}
static const float3 kPalette[32] = {
    float3(0.055, 0.055, 0.090), float3(0.118, 0.125, 0.180), float3(0.180, 0.200, 0.263), float3(0.259, 0.290, 0.345),
    float3(0.349, 0.388, 0.427), float3(0.455, 0.494, 0.518), float3(0.573, 0.612, 0.620), float3(0.698, 0.733, 0.729),
    float3(0.820, 0.843, 0.824), float3(0.945, 0.949, 0.918), float3(0.169, 0.129, 0.125), float3(0.271, 0.208, 0.180),
    float3(0.388, 0.314, 0.259), float3(0.514, 0.435, 0.357), float3(0.647, 0.573, 0.471), float3(0.784, 0.722, 0.608),
    float3(0.353, 0.133, 0.118), float3(0.557, 0.200, 0.141), float3(0.776, 0.341, 0.169), float3(0.914, 0.545, 0.224),
    float3(0.973, 0.780, 0.400), float3(0.125, 0.224, 0.212), float3(0.200, 0.341, 0.294), float3(0.325, 0.463, 0.345),
    float3(0.510, 0.604, 0.420), float3(0.110, 0.200, 0.333), float3(0.157, 0.325, 0.490), float3(0.259, 0.494, 0.643),
    float3(0.478, 0.698, 0.784), float3(0.710, 0.855, 0.882), float3(0.310, 0.196, 0.353), float3(0.529, 0.341, 0.467)};
float3 pixels(float2 uv, float px) {
    const float size = max(round(4.0 * px), 2.0);
    const float2 cell = floor(uv * Size.zw / size), middle = (cell + 0.5) * size * Size.xy;
    float3 c = contrasted(saturated(blockAt(middle, size), 1.45), 1.15);
    c += (bayer4(cell) - 0.5) * 0.085;
    float3 best = 0.0;
    float least = 1e9;
    for (int i = 0; i < 32; ++i) {
        const float3 d = kPalette[i] - c;
        const float far = dot(d * d, float3(0.30, 0.50, 0.20)) + 0.5 * pow2(dot(d, float3(0.30, 0.59, 0.11)));
        if (far < least) least = far, best = kPalette[i];
    }
    return best;
}

float3 oneBit(float2 uv, float px) {
    const float size = max(round(2.0 * px), 1.0);
    const float2 cell = floor(uv * Size.zw / size), middle = (cell + 0.5) * size * Size.xy;
    const float l = opened(luminance(blockAt(middle, size)));
    const float line_ = outlines(middle, 1.0 * size).x;
    float on = step(bayer8(cell), saturate((l - 0.5) * 1.6 + 0.58));
    if (line_ > 0.5) on = l < 0.20 ? 1.0 : 0.0; // dark on light, and light where all is dark
    return lerp(Ink.rgb, Paper.rgb, on);
}

float3 twoTone(float2 uv) {
    const float l = saturate((luminance(pictureAt(uv)) - 0.5) * 1.3 + 0.5);
    const float3 middle = lerp(Ink.rgb, Paper.rgb, 0.5) * float3(1.12, 0.92, 1.05);
    return l < 0.5 ? lerp(Ink.rgb, middle, smoothstep(0.0, 1.0, l * 2.0)) : lerp(middle, Paper.rgb, smoothstep(0.0, 1.0, l * 2.0 - 1.0));
}

float3 warmOnly(float2 uv) {
    const float3 c = pictureAt(uv);
    const float most = max(c.r, max(c.g, c.b)), least = min(c.r, min(c.g, c.b));
    const float colour = (most - least) / max(most, 0.04);
    const float warm = smoothstep(0.24, 0.42, colour) * smoothstep(0.0, 0.06, c.r - max(c.g * 0.98, c.b)) * smoothstep(0.10, 0.25, most);
    const float3 grey = contrasted(luminance(c), 1.3) * float3(0.97, 0.99, 1.03);
    return lerp(grey, saturate(saturated(c, 2.0) * 1.2), warm);
}

// --- Seen through a machine -----------------------------------------------------------------

float3 tape(float2 uv, float px) {
    const float frame = floor(Style.z * 30.0), t = Style.z;
    const float2 p = uv * Size.zw / px;
    const float row = floor(p.y / 2.25);
    float shift = (hash13(float3(row, frame, 1.0)) - 0.5) * 1.6 + 1.3 * sin(p.y / 31.0 + t * 2.1) * noise2(float2(p.y / 60.0, t));
    const float band = 1.0 - smoothstep(0.0, 0.035, abs(uv.y - frac(0.35 - t * 0.055) * 1.3 + 0.15)); // wanders up now and then
    shift += band * (10.0 * noise2(float2(row * 0.6, frame)) + 4.0);
    const float foot = smoothstep(0.982, 0.992, uv.y); // where the heads change over
    shift += foot * (26.0 + 22.0 * noise2(float2(row, frame)));
    const float x = shift * px * Size.x, one = px * Size.x;
    float luma = 0.0;
    float3 colour = 0.0;
    [unroll] for (int i = -1; i <= 1; ++i) luma += luminance(pictureAt(uv + float2(x + i * 1.5 * one, 0.0))) * (i == 0 ? 0.5 : 0.25);
    const float ghost = luminance(pictureAt(uv + float2(x - 7.0 * one, 0.0)));
    luma += 0.30 * (luma - ghost) * 0.6; // rings after an edge
    [unroll] for (int j = -3; j <= 3; ++j) {
        const float3 c = pictureAt(uv + float2(x + (j * 4.0 - 5.0) * one, 1.5 * px * Size.y));
        colour += c - luminance(c);
    }
    colour /= 7.0;
    const float snow = hash13(float3(floor(p.x / 2.6), row, frame));
    float3 c = luma * 0.90 + 0.055 + colour * 1.75;
    c += (snow - 0.5) * (0.085 + 0.5 * band + 0.35 * foot);
    c += step(0.985, hash13(float3(floor(p.x / 30.0), row, frame + 0.5))) * step(0.25, band) * 0.5;
    c *= 0.94 + 0.06 * cos(p.y / 2.25 * 6.2832);
    return saturate(c * float3(1.02, 0.99, 1.04));
}

float3 tube(float2 uv, float px) {
    const float2 d = uv - 0.5;
    const float2 at = 0.5 + d * (1.0 + 0.09 * dot(d, d));
    if (any(abs(at - 0.5) > 0.5)) return 0.0;
    // Lines and dots lie straight on the glass: bent with the picture they would beat against the screen's own pixels.
    const float2 p = uv * Size.zw / px;
    const float high = max(round(4.0 * px), 3.0), row = uv.y * Size.w / high, y = at.y + ((floor(row) + 0.5) * high * Size.y - uv.y); // 270 lines
    float3 c = 0.0, glow = 0.0;
    [unroll] for (int i = -2; i <= 2; ++i) {
        const float3 s = pictureAt(float2(at.x + i * 1.4 * px * Size.x, y));
        c += s * (i == 0 ? 0.36 : abs(i) == 1 ? 0.22 : 0.10);
        glow += pictureAt(at + float2(i, 1.7 * i * ((i & 1) * 2.0 - 1.0)) * 7.0 * px * Size.xy);
    }
    glow /= 5.0;
    c = pow(c, 1.25);
    const float lit = luminance(c), across = abs(frac(row) - 0.5) * 2.0;
    const float beam = lerp(1.0, smoothstep(1.15, 0.15, across), 0.85 - 0.45 * lit); // bright lines are fatter
    const float third = fmod(floor(uv.x * Size.z), 3.0);
    const float3 mask = lerp(1.0, float3(third == 0.0, third == 1.0, third == 2.0) * 3.0, 0.30);
    c = saturated(c, 1.35) * beam * mask * 1.95 + glow * glow * 0.35;
    c *= 1.0 + 0.02 * sin(Style.z * 40.0 + uv.y * 5.0);
    const float2 rim = smoothstep(0.5, 0.485, abs(at - 0.5));
    return saturate(c * rim.x * rim.y * (1.0 - 1.1 * pow2(dot(d, d) * 2.0)));
}

float3 nightVision(float2 uv, float px) {
    const float2 p = uv * Size.zw / px, d = (uv - 0.5) * float2(Size.z / Size.w, 1.0);
    const float frame = floor(Style.z * 40.0);
    float l = 0.0, glow = 0.0;
    [unroll] for (int i = 0; i < 4; ++i) {
        const float2 o = float2(i & 1, i >> 1) * 2.0 - 1.0;
        l += luminance(pictureAt(uv + o * 0.6 * px * Size.xy));
        glow += pow2(luminance(pictureAt(uv + o * 9.0 * px * Size.xy)));
    }
    l = pow(saturate(l * 0.25), 1.15) * 0.92 + glow * 0.25 * 0.30;
    const float2 seed = float2(hash13(float3(frame, 1, 1)), hash13(float3(frame, 2, 2))) * 500.0;
    l += (noise2(p / 1.5 + seed) - 0.5) * 0.20 + step(0.9986, hash13(float3(floor(p / 2.0), frame))) * 0.5;
    const float2 g = turned(p, 0.5236) / 5.0; // the fibres that carry the picture
    l *= 0.96 + 0.04 * cos(g.x * 6.2832) * cos(g.y * 6.2832);
    l *= 1.0 - 0.88 * smoothstep(0.62, 0.98, length(d));
    const float3 c = Paper.rgb * saturate(l * 1.12 + 0.02);
    return saturate(c + pow(saturate(l - 0.62), 1.4) * 0.9);
}

float3 heatColour(float h) {
    h = saturate(h);
    const float3 k[7] = {float3(0.02, 0.02, 0.09), float3(0.10, 0.06, 0.36), float3(0.42, 0.07, 0.52), float3(0.78, 0.17, 0.36),
                         float3(0.96, 0.44, 0.12), float3(1.00, 0.80, 0.22), float3(1.00, 0.99, 0.88)};
    const float at = h * 5.999;
    const int i = (int)floor(at);
    return lerp(k[i], k[i + 1], at - i);
}
float3 heat(float2 uv, float px) {
    float metal = 0.0, l = 0.0, glow = 0.0;
    [unroll] for (int i = 0; i < 9; ++i) { // a coarse eye
        const float2 at = uv + (float2(i % 3, i / 3) - 1.0) * 1.8 * px * Size.xy;
        const float3 c = pictureAt(at);
        metal += SAMPLE_LOD(Normals, at + Jitter.xy, 0).w / 9.0;
        l += luminance(c) / 9.0;
        glow += saturate((c.r - c.b - 0.28) * 2.6) / 9.0;
    }
    const float at = nearness(depthAt(uv));
    if (at < 1.0 / kFar) return heatColour(0.02 + 0.13 * l);
    float h = 0.07 + 0.46 * l + 0.42 * smoothstep(0.15, 0.85, metal) * (0.55 + 0.6 * l) + 0.55 * glow;
    h = lerp(0.16, h, exp(-1.0 / (at * 160.0)));
    h += (hash13(float3(floor(uv * Size.zw / (2.0 * px)), floor(Style.z * 25.0))) - 0.5) * 0.022;
    return heatColour(h);
}

float3 survey(float2 uv, float px) {
    const float z = depthAt(uv), at = nearness(z);
    const float2 e = outlines(uv, 1.0 * px);
    const float l = luminance(pictureAt(uv));
    const float3 sheet = Ink.rgb * (0.80 + 0.45 * uv.y);
    if (at < 1.0 / kFar) return lerp(sheet, Paper.rgb, max(e.x * 0.9, 0.10 * l));
    const float3 here = worldFromDepth(uv, z, InvViewProj);
    const float3 right = worldFromDepth(uv + float2(px * Size.x, 0), depthAt(uv + float2(px * Size.x, 0)), InvViewProj);
    const float3 below = worldFromDepth(uv + float2(0, px * Size.y), depthAt(uv + float2(0, px * Size.y)), InvViewProj);
    const float3 wide = max(max(abs(right - here), abs(below - here)), 1e-4); // metres to the next pixel
    // A line every half metre of height, a strong one every two and a half; and a faint net of ten metres.
    // (Not at whole metres, where floors lie, and none on what is dead level.)
    const float high = here.y + 0.17, sloping = saturate(wide.y * 1500.0 - 0.3);
    const float fine = sloping * saturate(1.35 - abs(frac(high / 0.5 + 0.5) - 0.5) * 0.5 / wide.y) * saturate(0.16 / wide.y - 0.35);
    const float strong = sloping * saturate(1.7 - abs(frac(high / 2.5 + 0.5) - 0.5) * 2.5 / wide.y) * saturate(0.8 / wide.y - 0.35);
    const float2 net = saturate(1.2 - abs(frac(here.xz / 10.0 + 0.5) - 0.5) * 10.0 / wide.xz) * saturate(2.0 / wide.xz - 0.35);
    const float far = length(here - Eye.xyz), fade = exp(-far / 170.0);
    // A pulse that runs out over the ground.
    const float ring = far - frac(Style.z / 4.5) * 110.0;
    const float pulse = exp(-pow2(ring / 0.7)) + 0.30 * exp(ring / 7.0) * step(ring, 0.0);
    float lines = max(max(fine * 0.42, strong * 0.80), max(net.x, net.y) * 0.28) * (0.25 + 0.75 * fade);
    lines = max(lines, max(e.x, e.y * 0.8) * (0.45 + 0.55 * fade));
    lines += 0.13 * l * fade + pulse * (0.10 + 0.55 * lines) * exp(-far / 60.0);
    return lerp(sheet, Paper.rgb, saturate(lines));
}

float3 letters(float2 uv, float px) {
    static const uint kLetters[11] = {0u, 131072u, 131200u, 14336u, 145536u, 459200u, 27070835u, 11512810u, 15580014u, 22511061u, 31520686u};
    const float2 cell = float2(7.0, 9.0) * max(round(px * 2.0), 1.0);
    const float2 which = floor(uv * Size.zw / cell), middle = (which + 0.5) * cell * Size.xy;
    const float3 c = opened(0.5 * (blockAt(middle, cell.x) + blockAt(middle, cell.y)));
    const float2 e = outlines(middle, cell.x * 0.5);
    float l = saturate((luminance(c) - 0.5) * 1.35 + 0.55 + 0.30 * max(e.x, e.y));
    const uint shape = kLetters[(uint)min(l * 11.0, 10.0)];
    const float2 in_ = floor((uv * Size.zw - which * cell) / (cell / float2(7.0, 9.0)));
    const float2 dot_ = float2(in_.x - 1.0, floor((in_.y - 1.0) * 5.0 / 7.0));
    float on = 0.0;
    if (dot_.x >= 0.0 && dot_.x < 5.0 && dot_.y >= 0.0 && dot_.y < 5.0) on = (float)((shape >> (uint)(dot_.y * 5.0 + dot_.x)) & 1u);
    const float3 tint = Paper.rgb * lerp(1.0, saturate(saturated(c, 1.8) / max(luminance(c), 0.1)), 0.45);
    return lerp(Ink.rgb + tint * 0.20 * l * l, tint * (0.50 + 0.65 * l), on);
}

float3 miniature(float2 uv, float px) {
    const float away = abs(uv.y - 0.54), blur = smoothstep(0.13, 0.46, away) * 15.0 * px;
    float3 sum = pictureAt(uv);
    float total = 1.0;
    const float turn = hash13(float3(uv * Size.zw, 1.0)) * 1.2;
    if (blur > 0.4)
        [loop] for (int i = 1; i < 28; ++i) {
            const float r = sqrt(i / 28.0), a = i * 2.39996 + turn;
            const float3 c = pictureAt(uv + float2(cos(a), sin(a)) * r * blur * Size.xy);
            const float w = 0.25 + pow2(luminance(c)) * 2.0; // what is bright spreads
            sum += c * w;
            total += w;
        }
    return contrasted(saturated(sum / total, 1.75), 1.14) * 1.04;
}

float4 main(PSInput input) : SV_Target0 {
    const float2 uv = input.uv;
    const float px = Size.w / 1080.0;
    const int style = (int)(Style.x + 0.5);
    float3 c = 0.0;
    if (style == OLD_FILM) c = oldFilm(uv, px);
    else if (style == COMIC) c = comic(uv, px);
    else if (style == CARTOON) c = cartoon(uv, px);
    else if (style == PENCIL) c = pencil(uv, px);
    else if (style == ENGRAVING) c = engraving(uv, px);
    else if (style == PIXELS) c = pixels(uv, px);
    else if (style == ONE_BIT) c = oneBit(uv, px);
    else if (style == TAPE) c = tape(uv, px);
    else if (style == TUBE) c = tube(uv, px);
    else if (style == NIGHT_VISION) c = nightVision(uv, px);
    else if (style == HEAT) c = heat(uv, px);
    else if (style == SURVEY) c = survey(uv, px);
    else if (style == LETTERS) c = letters(uv, px);
    else if (style == MINIATURE) c = miniature(uv, px);
    else if (style == WARM_ONLY) c = warmOnly(uv);
    else if (style == TWO_TONE) c = twoTone(uv);
    else c = pictureAt(uv);
    if (Style.y < 1.0) c = lerp(pictureAt(uv), c, Style.y);
    c = saturate(c);
    return float4(Style.w > 0.5 ? c : srgbToLinear(c), 1.0);
}
