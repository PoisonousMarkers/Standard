// Painted storybook, step 5: the picture repainted (PostProcess::painterly).
//
//  - Flattening: patches of paint from paint_flat.frag.hlsl (half resolution), brought up to
//    full size along the picture's own edges, then the shading gathered into a few soft tonal
//    bands whose borders follow the dabs (gouache).
//  - Brush strokes: overlapping dabs laid along the direction paint_guide.frag.hlsl found.
//    Each pixel belongs to one dab and takes its colour from a little nearer the dab's middle,
//    so colour gathers into stroke-shaped patches and shapes get brushy edges. Each dab also
//    has its own turn, length, slight value and warm / cool shift, bristle streaks that run its
//    length and dry out towards its end, and a wet rim. Some are bold touches across the rest.
//  - Pigment pooling where colours meet, ink lines on silhouettes and creases (from depth and
//    normals) with a pressure that swells, thins and lifts off, paper grain, and a hand-drawn
//    wobble.
//  - Detail (PostProcess::detail): where the picture is busy or far away the brush gets
//    smaller, the fine structure the flattening took out is put back as seen from the dab, the
//    tones step finer, gentler creases get a line and far lines thin out. At 0 the pass paints
//    with the one brush size.
//  - Pixels whose paint has flaked off (paintmask.frag.hlsl) are left as rendered: crisp and
//    clean, the made thing showing through the painting. Painted pixels never take colour from
//    them either.
//
// Nothing is fixed to the screen: a pattern that stays put while the view moves reads as dirt
// on the glass. Dabs, paper and pen pressure are laid out in 3D (Anchor in painterly.hlsli):
// on the world, on the mesh where the mesh moves, and on the sky's directions, in sizes that
// follow the distance so that they stay brush-sized on screen. Works on the HDR image before
// bloom and exposure, in an exposed, compressed space (c / (1 + c)) so that it behaves the
// same in a dark room as in sunlight; the result is put back unexposed.
#include "painterly.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(Tensor, 1);
SD_TEXTURE2D(SceneDepth, 2);
SD_TEXTURE2D(Normals, 3);
SD_TEXTURE2D(PaintMask, 4);
SD_TEXTURE2D(ExposureTex, 5);
SD_TEXTURE2D(Guide, 6);
SD_TEXTURE2D(Flat, 7);
SD_TEXTURE2D(PaintAnchor, 8);
SD_TEXTURE2D(Dabs, 9);
#include "paint_dabs.hlsli"

float3 exposedAt(float2 uv, float k) { return compress(Scene.SampleLevel(SceneSampler, uv, 0).rgb * k); }
float distanceAt(float2 uv) { return viewDistance(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r); }
float3 normalAt(float2 uv) { return decodeNormal(Normals.SampleLevel(NormalsSampler, uv, 0).xy); }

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

// The half-resolution patches at full size: of the four around the point, those that look
// like the picture there count most, so edges stay as sharp as the picture's.
float3 flatAt(float2 uv, float3 seen) {
    float2 t = Size.xy * 2.0;
    float2 g = uv / t - 0.5;
    float2 f = frac(g);
    float2 b = (floor(g) + 0.5) * t;
    float3 sum = 0.0;
    float total = 0.0;
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 c = float2(i & 1, i >> 1);
        float3 p = Flat.SampleLevel(FlatSampler, b + c * t, 0).rgb;
        float3 off = p - seen;
        float2 w2 = lerp(1.0 - f, f, c);
        float w = (w2.x * w2.y + 0.02) / (1e-3 + dot(off, off));
        sum += p * w;
        total += w;
    }
    return sum / total;
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float px = Size.w;  // output pixels per 1080p pixel
    float k = exp2(ExposureTex.SampleLevel(ExposureTexSampler, float2(0.5, 0.5), 0).r + Proj.w);
    float4 original = Scene.SampleLevel(SceneSampler, uv, 0);
    float3 originalE = compress(original.rgb * k);
    float bare = Detail.y > 0.5 ? PaintMask.SampleLevel(PaintMaskSampler, uv, 0).r : 0.0;
    if (Brush.x <= 0.0 || bare >= 0.999) return original;

    // Hand-drawn wobble: every edge shifts a little, smoothly, as if traced by hand. It turns
    // with the view (by direction, not by surface: an edge must not tear where depth jumps).
    float3 ray = Proj.z > 0.5 ? (CamPos.xyz + viewRay(uv)) / CamFwd.w : normalize(viewRay(uv)) / CamFwd.w;
    float3 wp = ray / (38.0 * px) + Size.z;
    float2 wobble = float2(valueNoise(wp), valueNoise(wp + 19.7)) - 0.5;
    float2 wuv = uv + wobble * 2.0 * InkColor.w * px * Size.xy;

    // Depth here and one line width to each side, for the ink.
    float D = saturate(Detail.x);
    float lineW = Ink.y * px;
    float z = SceneDepth.SampleLevel(SceneDepthSampler, wuv, 0).r;
    float dc = viewDistance(z);
    float sky = skyAt(z, dc);
    // A finer pen for what is far away: the line keeps its weight against the thing it draws.
    if (Proj.z < 0.5) lineW *= lerp(1.0, clamp(14.0 / max(dc, 1e-3), 0.5, 1.0), D);

    // The direction and size of the stroke.
    float4 guide = Guide.SampleLevel(GuideSampler, wuv, 0);
    float A = saturate(length(guide.xy));  // 0 isotropic .. 1 a clean edge
    float angle = 0.5 * atan2(guide.y, guide.x);
    float2 dir = float2(cos(angle), sin(angle));
    float busy = guide.z;
    float fine = D * busy;
    float facing = smoothstep(0.02, 0.14, guide.w);  // seen edge on, paper would shimmer
    float radius = max(Brush.y, 1.0);

    Anchor anchor = worldAnchor(wuv, z, dc);
    if (Detail.z > 0.5) anchorToMesh(anchor, wuv);

    // The dab this pixel belongs to: one of those its half-resolution neighbours found
    // (paint_dabs.frag.hlsl). Its colour comes from nearer the dab's middle.
    DabStyle style = dabStyle(anchor, guide, sky);
    Dab dab = noDab();
    float2 near = floor(wuv / (Size.xy * 2.0) - 0.5) + 0.5;
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 found = Dabs.SampleLevel(DabsSampler, (near + float2(i & 1, i >> 1)) * Size.xy * 2.0, 0).xy;
        if (found.y > 0.5) tryDab(anchor, style, found.x * 255.0, dab);
    }
    dab.covered *= facing;
    float2 puv = wuv - dab.offset * 0.4 * dab.covered * Size.xy;

    float3 seen = exposedAt(puv, k);
    float nearBare = Detail.y > 0.5 ? max(Flat.SampleLevel(FlatSampler, puv, 0).a, bare) : 0.0;
    float3 paint = nearBare > 0.0 ? Flat.SampleLevel(FlatSampler, puv, 0).rgb : flatAt(puv, seen);

    // The small things the flattening took out go back in, as far as `detail` asks: the
    // picture's own fine structure, seen from the dab (so it still breaks along the strokes).
    if (nearBare <= 0.0) paint += (seen - paint) * D * (0.2 + 0.45 * busy);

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
        // The paint was mixed in batches: broad, slow drifts of value and warmth under the dabs,
        // the size of a table and of a hand on what is painted. Gone where they get too small to see.
        float drift = (valueNoise(anchor.q * 0.9 + 5.3) - 0.5) * 0.65 * saturate(0.14 / anchor.unit / px - 1.0) +
                      (valueNoise(anchor.q * 3.1 + 41.0) - 0.5) * 0.35 * saturate(0.04 / anchor.unit / px - 1.0);
        paint *= 1.0 + 0.10 * D * amount * drift * float3(1.2, 1.0, 0.6);
        // Bold touches: here and there a short lighter or darker stroke over the rest, so calm
        // areas (grass, plaster, a hillside) are worked rather than filled.
        float on = D * dab.touch * dab.covered * (1.0 - sky);
        paint *= 1.0 + 0.6 * on * (dab.rnd.y - 0.45);
        paint *= 1.0 + 0.25 * on * (dab.rnd.w - 0.4) * float3(1.0, 0.15, -1.0);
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
        float3 t = Tensor.SampleLevel(TensorSampler, wuv, 0).xyz;  // unsmoothed: a narrow rim
        float edge = smoothstep(0.012, 0.09, sqrt(max(t.x + t.z, 0.0))) * (1.0 - 0.6 * sky);
        float l = luminance(paint);
        paint = lerp(paint, l + (paint - l) * 1.3, edge * Ink.z * 0.6) * (1.0 - Ink.z * 0.3 * edge);
    }

    // Ink: silhouettes (a big step back in depth beside this pixel) and creases (a sharp turn
    // of the surface), drawn on the near side. The pen's pressure swells and thins along the
    // line, and now and then it lifts off the page.
    if (Ink.x > 0.0 && sky < 1.0) {
        // With detail, gentler folds get a line too (planks, stones, roof slates).
        float creaseLo = lerp(0.25, 0.12, D), creaseHi = lerp(0.7, 0.5, D);
        float3 nc = normalAt(wuv);
        float turn = 0.0, stepBack = 0.0;
        [unroll] for (int i = 0; i < 4; ++i) {
            // Pairs of opposite taps: along the axes, then the diagonals.
            float2 o = i == 0 ? float2(1.0, 0.0) : i == 1 ? float2(0.0, 1.0) : i == 2 ? float2(0.7071, 0.7071) : float2(0.7071, -0.7071);
            o *= lineW * Size.xy;
            float d0 = distanceAt(wuv + o), d1 = distanceAt(wuv - o);
            // How much of the ring round the pixel lies well behind it: the line is full beside
            // the edge and tapers off one line width away. Measured against the tap opposite, so
            // that ground running away to the horizon is not taken for an edge.
            float lean = 0.5 * abs(d0 - d1);  // the surface's own slope raises the bar
            stepBack += 2.0 * smoothstep(0.03, 0.09, (d0 + d1 - 2.0 * dc - lean) / max(dc, 1e-3));
            turn += smoothstep(creaseLo, creaseHi, 1.0 - dot(nc, normalAt(wuv + o)));
            turn += smoothstep(creaseLo, creaseHi, 1.0 - dot(nc, normalAt(wuv - o)));
        }
        float silhouette = saturate(stepBack / 1.6);
        float crease = saturate(turn / 1.6);
        float stroke = max(silhouette, crease * 0.55);
        if (stroke > 0.0) {
            float pressure = anchoredNoise(anchor, 22.0 * px);
            float lifted = smoothstep(0.2, 0.4, pressure);
            float ink = saturate(stroke * (0.55 + 1.3 * pressure) * lifted * Ink.x) * (1.0 - sky);
            float3 inkTone = InkColor.rgb * (0.5 + 1.6 * paint);  // the ink takes on the paint under it
            paint = lerp(paint, min(inkTone, paint), ink);
        }
    }

    // Paper: its tooth showing through the paint, on the painted things themselves.
    if (Ink.w > 0.0) {
        float grain = (anchoredNoise(anchor, 2.6 * px) - 0.5) * 1.3 * facing;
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
