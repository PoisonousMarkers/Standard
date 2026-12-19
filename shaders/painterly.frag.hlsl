// Painted storybook, step 2: the picture repainted (PostProcess::painterly).
//
//  - Stroke direction: along the picture's edges where it has any (the structure tensor of
//    paint_tensor.frag.hlsl); on plain colour, around the form (across the depth gradient, so
//    strokes wrap round a ball and lie flat along the ground) and, on the sky, a slow sweep.
//  - Brush strokes: a screen-fixed layer of overlapping dabs laid along that direction. Each
//    pixel belongs to one dab and takes its colour from a little nearer the dab's middle, so
//    colour gathers into stroke-shaped patches and shapes get brushy edges. Each dab also has
//    its own slight value and warm / cool shift, bristle streaks that run its length and dry
//    out towards its end, and a wet rim.
//  - Flattening: an anisotropic Kuwahara filter with polynomial sector weights (Kyprianidis,
//    Kang and Döllner 2009; Kyprianidis 2011) along the stroke, then the shading gathered into
//    a few soft tonal bands whose borders follow the dabs (gouache).
//  - Pigment pooling where colours meet, ink lines on silhouettes and creases (from depth and
//    normals) with a pressure that swells, thins and lifts off, paper grain, and a hand-drawn
//    wobble.
//  - Detail (PostProcess::detail): where the picture is busy or far away the brush gets
//    smaller (one of three dab sizes and a smaller filter), the fine structure the filter
//    took out is put back as seen from the dab, the tones step finer, gentler creases get a
//    line and far lines thin out. Dabs turn a little away from the common direction and differ
//    in length, width, colour and how loaded the brush was; short touches cross the calm areas;
//    the sky is laid in broader and wetter. At 0 the pass paints with the one brush size.
//  - Pixels whose paint has flaked off (paintmask.frag.hlsl) are left as rendered: crisp and
//    clean, the made thing showing through the painting. Painted pixels never take colour from
//    them either.
//
// Everything is fixed to the page (no per-frame noise); only the wobble is redrawn, when
// PostProcess::boil asks for it. Works on the HDR image before bloom and exposure, in an
// exposed, compressed space (c / (1 + c)) so that it behaves the same in a dark room as in
// sunlight; the result is put back unexposed.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(Tensor, 1);
SD_TEXTURE2D(SceneDepth, 2);
SD_TEXTURE2D(Normals, 3);
SD_TEXTURE2D(PaintMask, 4);
SD_TEXTURE2D(ExposureTex, 5);

cbuffer PainterlyFS : register(b0, space3) {
    float4 Brush;    // x strength, y stroke radius (px), z bristle streaks, w sample stride (px)
    float4 Ink;      // x line strength, y line width (px), z pigment edges, w paper grain
    float4 InkColor; // rgb linear ink colour, w wobble (px)
    float4 Size;     // xy scene texel size, z wobble seed, w pixels per 1080p pixel
    float4 Proj;     // x proj[2][2], y proj[3][2], z 1 = orthographic, w manual exposure (EV)
    float4 Detail;   // x detail (0 one brush size everywhere .. 1 small strokes where the picture is busy)
};

float3 compress(float3 c) { return c / (1.0 + c); }
float3 expand(float3 c) { return c / max(1.0 - c, 1e-4); }

float3 exposedSample(float2 uv, float k) { return compress(Scene.SampleLevel(SceneSampler, uv, 0).rgb * k); }

// Distance along the view (metres for perspective; depth units for orthographic).
float viewDepth(float2 uv) {
    float z = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    if (Proj.z > 0.5) return z * 100.0;
    return Proj.y / min(z + Proj.x, -1e-6);
}

float3 normalAt(float2 uv) { return decodeNormal(Normals.SampleLevel(NormalsSampler, uv, 0).xy); }

// Smoothed structure tensor (E, F, G): a small tent over the half-resolution tensor.
float3 tensorAt(float2 uv) {
    float2 d = Size.xy * 3.0;
    float3 t = Tensor.SampleLevel(TensorSampler, uv, 0).xyz * 2.0;
    t += Tensor.SampleLevel(TensorSampler, uv + float2(d.x, d.y), 0).xyz;
    t += Tensor.SampleLevel(TensorSampler, uv + float2(-d.x, d.y), 0).xyz;
    t += Tensor.SampleLevel(TensorSampler, uv + float2(d.x, -d.y), 0).xyz;
    t += Tensor.SampleLevel(TensorSampler, uv + float2(-d.x, -d.y), 0).xyz;
    return t / 6.0;
}

// Anisotropic Kuwahara with polynomial weights over 8 sectors. dir: the stroke direction
// (unit, along the edges); a, b: the ellipse's half axes along and across it, in pixels.
// fallback: the colour to use if every sample turns out to be bare.
float3 kuwahara(float2 uv, float2 dir, float a, float b, float stride, float k, bool masked, float3 fallback) {
    const int N = 8;
    float4 m[N];
    float3 s[N];
    [unroll] for (int n = 0; n < N; ++n) {
        m[n] = 0.0;
        s[n] = 0.0;
    }
    const float zeta = 0.33;  // sector overlap
    const float eta = (zeta + 0.92387953) / (0.38268343 * 0.38268343);  // (zeta + cos(pi/8)) / sin^2(pi/8)
    int nx = (int)ceil(sqrt(a * a * dir.x * dir.x + b * b * dir.y * dir.y) / stride);
    int ny = (int)ceil(sqrt(a * a * dir.y * dir.y + b * b * dir.x * dir.x) / stride);
    nx = min(nx, 8);
    ny = min(ny, 8);
    float2 inv = float2(0.5 / a, 0.5 / b);
    [loop] for (int j = -ny; j <= ny; ++j) {
        [loop] for (int i = -nx; i <= nx; ++i) {
            float2 d = float2(i, j) * stride;
            // Into the unit ellipse: along the stroke, then across it.
            float2 v = float2(dot(d, dir), dot(d, float2(-dir.y, dir.x))) * inv;
            float r2 = dot(v, v);
            if (r2 > 0.25) continue;
            float2 tuv = uv + d * Size.xy;
            float3 c = exposedSample(tuv, k);
            float g = exp(-3.125 * r2);
            if (masked) g *= 1.0 - PaintMask.SampleLevel(PaintMaskSampler, tuv, 0).r;  // never smear the bare surface in
            float w[N];
            float sum = 0.0;
            float vxx = zeta - eta * v.x * v.x;
            float vyy = zeta - eta * v.y * v.y;
            float z;
            z = max(0.0, v.y + vxx);  w[0] = z * z;
            z = max(0.0, -v.x + vyy); w[2] = z * z;
            z = max(0.0, -v.y + vxx); w[4] = z * z;
            z = max(0.0, v.x + vyy);  w[6] = z * z;
            float2 u = 0.70710678 * float2(v.x - v.y, v.x + v.y);
            vxx = zeta - eta * u.x * u.x;
            vyy = zeta - eta * u.y * u.y;
            z = max(0.0, u.y + vxx);  w[1] = z * z;
            z = max(0.0, -u.x + vyy); w[3] = z * z;
            z = max(0.0, -u.y + vxx); w[5] = z * z;
            z = max(0.0, u.x + vyy);  w[7] = z * z;
            [unroll] for (int n2 = 0; n2 < N; ++n2) sum += w[n2];
            g /= max(sum, 1e-6);
            float3 cc = c * c;
            [unroll] for (int n3 = 0; n3 < N; ++n3) {
                float wk = w[n3] * g;
                m[n3] += float4(c * wk, wk);
                s[n3] += cc * wk;
            }
        }
    }
    // The calmer a sector, the more it counts (q = 8).
    float4 o = 0.0;
    [unroll] for (int n4 = 0; n4 < N; ++n4) {
        if (m[n4].w <= 1e-6) continue;
        float3 mean = m[n4].rgb / m[n4].w;
        float3 var = abs(s[n4] / m[n4].w - mean * mean);
        float sigma2 = (var.r + var.g + var.b) * 255.0;
        float w = 1.0 / (1.0 + sigma2 * sigma2 * sigma2 * sigma2);
        o += float4(mean * w, w);
    }
    return o.w > 1e-6 ? o.rgb / o.w : fallback;
}

// Four random numbers per cell.
float4 hash42(float2 p) {
    float4 p4 = frac(p.xyxy * float4(0.1031, 0.1030, 0.0973, 0.1099));
    p4 += dot(p4, p4.wzxy + 33.33);
    return frac((p4.xxyz + p4.yzzw) * p4.zywx);
}

// Smooth 2D value noise in [0, 1].
float noise2(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash42(i).x, b = hash42(i + float2(1, 0)).x;
    float c = hash42(i + float2(0, 1)).x, d = hash42(i + float2(1, 1)).x;
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

// The dab of paint a pixel belongs to.
struct Dab {
    float covered;  // 0 between dabs (the underpainting shows) .. 1 inside one; soft at its outline
    float2 offset;  // from the dab's middle to the pixel, in pixels
    float along;    // -1 .. 1 from the dab's start to its end
    float across;   // -1 .. 1 across it
    float edge;     // 0 in the middle .. 1 at the outline
    float4 rnd;     // the dab's own random numbers
};

// Two staggered layers of dabs, each a tapered ellipse along `dir` about `size` pixels long;
// the pixel gets the topmost one over it. Bristles lift off at different lengths, so the
// ends are ragged. spread: how far (radians, end to end) each dab may turn away from `dir`;
// vary: 0 dabs much alike .. 1 short and long, thin and fat ones mixed.
Dab dabAt(float2 pixel, float2 dir, float size, float bristle, float spread, float vary) {
    Dab best;
    best.covered = 0.0;
    best.offset = 0.0;
    best.along = 0.0;
    best.across = 0.0;
    best.edge = 1.0;
    best.rnd = 0.5;
    float top = -1.0;
    float2 perp0 = float2(-dir.y, dir.x);
    [unroll] for (int layer = 0; layer < 2; ++layer) {
        float2 g = pixel / size + layer * float2(0.5, 0.5);
        float2 id = floor(g);
        [unroll] for (int j = -1; j <= 1; ++j) {
            [unroll] for (int i = -1; i <= 1; ++i) {
                float2 cell = id + float2(i, j);
                float4 h = hash42(cell + layer * 71.0);
                float2 d = (g - (cell + 0.5 + (h.xy - 0.5) * 0.8)) * size;
                // The dab's own turn (a small-angle rotation is enough).
                float2 along = normalize(dir + perp0 * (frac(h.x * 13.7 + h.y * 5.3) - 0.5) * spread);
                float u = dot(d, along), v = dot(d, float2(-along.y, along.x));
                float len = size * 0.85 * (0.75 + 0.55 * h.z) * lerp(1.0, 0.55 + 0.9 * frac(h.z * 5.9), vary);
                float wid = size * 0.29 * (0.75 + 0.5 * h.w) * lerp(1.0, 0.7 + 0.6 * frac(h.w * 9.1), vary);
                float vn = v / wid;
                // Each bristle has its own length.
                float lift = noise2(float2(vn * 3.0 + h.z * 91.0, h.w * 57.0));
                float un = u / (len * (1.0 - 0.3 * bristle * lift));
                float e = un * un * abs(un) + vn * vn;
                float order = frac(h.z * 7.31 + h.w * 3.17) + (1 - layer);
                if (e < 1.0 && order > top) {
                    top = order;
                    best.covered = 1.0 - smoothstep(0.72, 1.0, e);
                    best.offset = d;
                    best.along = un;
                    best.across = vn;
                    best.edge = e;
                    best.rnd = h;
                }
            }
        }
    }
    return best;
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float2 pixel = input.position.xy;
    float px = Size.w;  // output pixels per 1080p pixel
    float k = exp2(ExposureTex.SampleLevel(ExposureTexSampler, float2(0.5, 0.5), 0).r + Proj.w);
    float4 original = Scene.SampleLevel(SceneSampler, uv, 0);
    float3 originalE = compress(original.rgb * k);
    float bare = PaintMask.SampleLevel(PaintMaskSampler, uv, 0).r;
    if (Brush.x <= 0.0 || bare >= 0.999) return original;

    // Hand-drawn wobble: every edge shifts a little, smoothly, as if traced by hand.
    float2 wp = pixel / (38.0 * px);
    float2 wobble = float2(valueNoise(float3(wp, Size.z)), valueNoise(float3(wp + 19.7, Size.z + 3.3))) - 0.5;
    float2 wuv = uv + wobble * 2.0 * InkColor.w * px * Size.xy;

    // Depth here and one line width to each side: the form for the strokes, and the ink.
    float D = saturate(Detail.x);
    float lineW = Ink.y * px;
    float dc = viewDepth(wuv);
    // A finer pen for what is far away: the line keeps its weight against the thing it draws.
    if (Proj.z < 0.5) lineW *= lerp(1.0, clamp(14.0 / max(dc, 1e-3), 0.5, 1.0), D);
    // With detail, gentler folds get a line too (planks, stones, roof slates).
    float creaseLo = lerp(0.25, 0.12, D), creaseHi = lerp(0.7, 0.5, D);
    float3 nc = normalAt(wuv);
    float dn[8];
    float turn = 0.0, stepBack = 0.0;
    [unroll] for (int i = 0; i < 8; ++i) {
        // Four taps along the axes, four on the diagonals.
        float2 o = i < 4 ? float2(i == 0 ? 1.0 : i == 1 ? -1.0 : 0.0, i == 2 ? 1.0 : i == 3 ? -1.0 : 0.0)
                         : float2(i < 6 ? 0.7071 : -0.7071, (i & 1) ? 0.7071 : -0.7071);
        o *= lineW * Size.xy;
        dn[i] = viewDepth(wuv + o);
        turn += smoothstep(creaseLo, creaseHi, 1.0 - dot(nc, normalAt(wuv + o)));
    }
    [unroll] for (int e = 0; e < 8; ++e) {
        // How much of the ring round the pixel lies well behind it: the line is full beside
        // the edge and tapers off one line width away. Measured against the tap opposite, so
        // that ground running away to the horizon is not taken for an edge.
        int opposite = e < 4 ? (e ^ 1) : 11 - e;
        float lean = 0.5 * abs(dn[e] - dn[opposite]);  // the surface's own slope raises the bar
        stepBack += smoothstep(0.03, 0.09, (dn[e] + dn[opposite] - 2.0 * dc - lean) / max(dc, 1e-3));
    }
    float sky = smoothstep(0.995, 0.9999, SceneDepth.SampleLevel(SceneDepthSampler, wuv, 0).r);

    // Stroke direction and shape from the structure tensor. Where the picture is plain the
    // tensor says nothing, so two weak tensors stand in: the depth gradient (strokes run
    // across it, round the form) and a slowly turning sweep.
    float3 t = tensorAt(wuv);
    float3 tHere = Tensor.SampleLevel(TensorSampler, wuv, 0).xyz;  // unsmoothed: a narrow rim for the pigment
    float edgeStrength = sqrt(max(tHere.x + tHere.z, 0.0));
    // How busy the picture is here (before the stand-in tensors are added). Far things are
    // small and hazy, so they count as busy sooner. Busy places get a smaller brush: shorter
    // dabs from one of three sizes, picked with a slow jitter so that sizes mix at the borders.
    float energy = sqrt(max(t.x + t.z, 0.0));
    float farAway = Proj.z > 0.5 ? 0.0 : smoothstep(8.0, 50.0, dc) * (1.0 - sky);
    float busy = smoothstep(0.006, 0.045, energy * (1.0 + 1.5 * farAway));
    float fine = D * busy;
    float2 slope = float2(dn[0] - dn[1], dn[2] - dn[3]) / max(dc, 1e-3);
    float slopeLen = length(slope);
    if (slopeLen > 1e-6 && sky < 0.5) {
        float2 s = slope / slopeLen;
        t += float3(s.x * s.x, s.x * s.y, s.y * s.y) * 2.5e-4 * saturate(slopeLen / (0.004 * lineW));
    }
    float sweep = 0.35 + (noise2(pixel / (260.0 * px)) - 0.5) * 2.4;
    float2 sw = float2(-sin(sweep), cos(sweep));
    t += float3(sw.x * sw.x, sw.x * sw.y, sw.y * sw.y) * 4e-5;
    float E = t.x, F = t.y, G = t.z;
    float root = sqrt(max((E - G) * (E - G) + 4.0 * F * F, 0.0));
    float l1 = 0.5 * (E + G + root), l2 = 0.5 * (E + G - root);
    float2 dir = float2(l1 - E, -F);
    dir = dot(dir, dir) > 1e-14 ? normalize(dir) : float2(1.0, 0.0);
    float A = l1 + l2 > 1e-9 ? (l1 - l2) / (l1 + l2) : 0.0;  // 0 isotropic .. 1 a clean edge
    float radius = max(Brush.y, 1.0);
    float brush = max(radius * lerp(1.0, 0.32, fine), min(radius, 1.5));
    float a = brush * clamp(1.0 + A, 0.1, 2.0);
    float b = brush * clamp(1.0 / (1.0 + A), 0.1, 2.0);
    float stride = max(1.0, Brush.w * brush / radius);
    float level = clamp(floor(fine * 2.6 + noise2(pixel / (radius * 5.0) + 13.7) * 0.8 - 0.2), 0.0, 2.0);
    float dabSize = radius * 3.2 * (level > 1.5 ? 0.36 : level > 0.5 ? 0.6 : 1.0);
    dabSize *= 1.0 + 0.5 * D * sky * (1.0 - busy);  // the sky is laid in with a broad brush

    // The dab this pixel belongs to; its colour comes from nearer the dab's middle.
    Dab dab = dabAt(pixel, dir, dabSize, Brush.z, D * lerp(1.3, 0.3, A) * (1.0 - 0.75 * sky), D);
    float2 puv = wuv - dab.offset * 0.4 * dab.covered * Size.xy;

    // Is any bare surface within reach? Then the strokes must not pick it up.
    float nearBare = max(bare, PaintMask.SampleLevel(PaintMaskSampler, puv, 0).r);
    [unroll] for (int m = 0; m < 12; ++m) {
        float ang = m * 0.5235988 + (m >= 6 ? 0.2617994 : 0.0);
        float2 o = float2(cos(ang), sin(ang)) * radius * (m >= 6 ? 1.0 : 2.0);
        nearBare = max(nearBare, PaintMask.SampleLevel(PaintMaskSampler, puv + o * Size.xy, 0).r);
    }

    float3 paint = kuwahara(puv, dir, a, b, stride, k, nearBare > 0.001, originalE);

    // The small things the flattening took out go back in, as far as `detail` asks: the
    // picture's own fine structure, seen from the dab (so it still breaks along the strokes).
    if (D > 0.0 && nearBare <= 0.001) {
        float3 seen = exposedSample(puv, k);
        paint += (seen - paint) * D * (0.2 + 0.45 * busy);
    }

    // However the strokes below lighten it, the paint stays within reach of what was there:
    // a quarter of the headroom, so near-white never tips over into a glare.
    float brightest = max(paint.r, max(paint.g, paint.b));
    float ceiling = brightest + 0.25 * (1.0 - brightest);

    // Gouache: the shading gathers into a few flat tones. Each dab steps to the next tone at
    // its own moment, so the bands meet along brush strokes.
    {
        float tones = 7.0 + 5.0 * D;
        float l = max(luminance(paint), 1e-4);
        float x = sqrt(l) * tones + (dab.rnd.x - 0.5) * 0.18 * dab.covered;
        float f = frac(x);
        float lq = (floor(x) + smoothstep(0.3, 0.7, f)) / tones;
        lq = max(lq, 0.35 / tones);
        paint *= lerp(1.0, lq * lq / l, 0.5 * (1.0 - sky) * (1.0 - 0.6 * fine));
    }

    // The dab's own colour: a touch lighter or darker, warmer or cooler than its neighbours.
    {
        float value = (dab.rnd.y - 0.5) * dab.covered;
        float warm = (dab.rnd.w - 0.5) * dab.covered;
        float amount = 1.0 - lerp(0.45, 0.65, D) * sky;
        paint *= 1.0 + (0.09 + 0.09 * D) * amount * value;
        paint *= 1.0 + (0.08 + 0.08 * D) * amount * warm * float3(1.0, 0.15, -1.0);
        // The paint was mixed in batches: broad, slow drifts of value and warmth under the dabs.
        float batch = noise2(pixel / (70.0 * px) + 5.3) * 0.65 + noise2(pixel / (23.0 * px) + 41.0) * 0.35 - 0.5;
        paint *= 1.0 + 0.10 * D * amount * batch * float3(1.2, 1.0, 0.6);
        // Small touches over the top: here and there a short lighter or darker stroke, so calm
        // areas (grass, plaster, a hillside) are worked rather than filled.
        if (D > 0.0) {
            // They cross the strokes under them where nothing in the picture gives them a direction.
            float2 across = float2(-dir.y, dir.x);
            float2 touchDir = normalize(lerp(across, dir, smoothstep(0.15, 0.5, A)));
            Dab touch = dabAt(pixel + 37.0, touchDir, radius * 2.1, Brush.z, 1.6, 1.0);
            float on = step(0.5, touch.rnd.x) * touch.covered * (1.0 - sky);
            paint *= 1.0 + 0.7 * D * on * (touch.rnd.y - 0.42);
            paint *= 1.0 + 0.3 * D * on * (touch.rnd.w - 0.4) * float3(1.0, 0.15, -1.0);
        }
        // Thick paint: each stroke catches the light on one flank and shades the other.
        float flank = dab.across * dot(float2(-dir.y, dir.x), float2(-0.6, -0.8));
        paint *= 1.0 + 0.07 * D * Brush.z * flank * dab.covered * (1.0 - 0.7 * sky);
        // Between the dabs the paint is thin and the warm paper shows through a little.
        paint = lerp(paint, float3(0.80, 0.74, 0.62), 0.025 * (1.0 - dab.covered));
    }

    // Bristle streaks: fine lines the length of the dab, drying out towards its end.
    if (Brush.z > 0.0) {
        float lines = noise2(float2(dab.across * 4.5 + dab.rnd.z * 37.0, dab.along * 0.6 + dab.rnd.w * 11.0));
        float fineLines = noise2(float2(dab.across * 11.0 + dab.rnd.w * 53.0, dab.along * 1.1));
        float hair = noise2(float2(dab.across * 26.0 + dab.rnd.x * 29.0, dab.along * 1.6 + dab.rnd.y * 7.0));
        float streak = lerp(lines * 0.6 + fineLines * 0.4, lines * 0.42 + fineLines * 0.33 + hair * 0.25, D) - 0.5;
        float dry = 0.55 + 0.45 * smoothstep(-0.2, 1.0, dab.along);
        // Some dabs were loaded with paint and lie smooth, some were nearly dry; the sky is laid in wet.
        float load = lerp(1.0, (0.45 + 1.1 * dab.rnd.x) * (1.0 - 0.6 * sky), D);
        paint *= 1.0 + Brush.z * 0.4 * streak * dry * load * dab.covered;
        // The wet rim of the dab, where it overlaps the one under it.
        paint *= 1.0 - Brush.z * 0.06 * smoothstep(0.4, 0.8, dab.edge) * dab.covered;
    }

    // Pigment pooling: paint gathers and darkens where one colour meets another.
    if (Ink.z > 0.0) {
        float edge = smoothstep(0.012, 0.09, edgeStrength) * (1.0 - 0.6 * sky);
        float l = luminance(paint);
        paint = lerp(paint, l + (paint - l) * 1.3, edge * Ink.z * 0.6) * (1.0 - Ink.z * 0.3 * edge);
    }

    // Ink: silhouettes (a big step back in depth beside this pixel) and creases (a sharp turn
    // of the surface), drawn on the near side. The pen's pressure swells and thins along the
    // line, and now and then it lifts off the page.
    if (Ink.x > 0.0) {
        float silhouette = saturate(stepBack / 1.6);
        float crease = saturate(turn / 1.6);
        float pressure = valueNoise(float3(pixel / (30.0 * px), 2.7)) * 0.7 + valueNoise(float3(pixel / (9.0 * px), 6.1)) * 0.3;
        float lifted = smoothstep(0.22, 0.4, pressure);
        float ink = saturate(max(silhouette, crease * 0.55) * (0.55 + 1.3 * pressure) * lifted * Ink.x) * (1.0 - sky);
        float3 inkTone = InkColor.rgb * (0.5 + 1.6 * paint);  // the ink takes on the paint under it
        paint = lerp(paint, min(inkTone, paint), ink);
    }

    // Paper: fibres and a faint weave showing through the paint, fixed to the page.
    if (Ink.w > 0.0) {
        float2 p = pixel / px;
        float fibres = valueNoise(float3(p * 0.45, 1.3)) * 0.5 + valueNoise(float3(p * 1.3, 7.7)) * 0.3 +
                       valueNoise(float3(float2(p.x * 0.08, p.y * 2.2), 5.1)) * 0.2;
        float weave = sin(p.x * 1.7) * sin(p.y * 1.7) * 0.5 + 0.5;
        float grain = fibres * 0.8 + weave * 0.2 - 0.5;
        // Less of it in the sky with detail on: an even grain there reads as noise, not paper.
        grain *= 1.0 - 0.45 * D * sky;
        paint *= 1.0 + Ink.w * 0.35 * grain;
        // A dry brush leaves the paper's tooth lighter in the dark paint.
        paint += Ink.w * 0.05 * saturate(grain) * (1.0 - luminance(paint));
    }

    paint = clamp(paint, 0.0, lerp(1.0, ceiling, D));
    float3 result = lerp(paint, originalE, bare);
    result = lerp(originalE, result, saturate(Brush.x));
    return float4(expand(min(result, 0.9999)) / k, original.a);
}
