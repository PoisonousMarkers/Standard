// Final image: chromatic aberration, sharpening, bloom, exposure, white balance,
// contrast/saturation, tonemapping (AgX / ACES / Reinhard), lift-gamma-gain, split toning,
// vignette, film grain and dithering. Upscales from the render resolution.
// What happens to the lens for a moment (drops, a shock ring, swaying, dark edges) is here too: it costs
// nothing while it is off.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(Bloom, 1);
SD_TEXTURE2D(ExposureTex, 2);
SD_TEXTURE2D(Glare, 3);     // a small, wide level of the bloom
SD_TEXTURE2D(LensDirt, 4);  // r smudges, g specks

cbuffer CompositeFS : register(b0, space3) {
    float4 ExposureParams;  // x manual EV, y bloom intensity, z tonemapper, w debug (1 = raw)
    float4 Grade;           // contrast, saturation, temperature, tint
    float4 Lift;            // rgb, w vignette
    float4 GammaG;          // rgb, w film grain
    float4 Gain;            // rgb, w chromatic aberration
    float4 ShadowTint;      // rgb, w sharpen
    float4 HighlightTint;   // rgb, w time
    float4 Output;          // x shader applies sRGB encoding, y frame, zw scene texel size
    float4 Flags;           // x grading on, y bloom on, z aspect ratio, w 1 = crisp filters
    float4 Lens;            // x dirt, y halo, z the brightness both begin at, w radial blur
    float4 Shock;           // xy middle (uv), z radius of the ring (picture heights), w strength
    float4 Wet;             // x drops, y their clock, z swaying
    float4 Shade;           // xy the side the dark comes from, z strength
};

// --- AgX (Troy Sobotka; fit by Benjamin Wrensch) ---
float3 agxContrast(float3 x) {
    float3 x2 = x * x;
    float3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}
float3 tonemapAgX(float3 c) {
    const float3x3 inset = float3x3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                                    0.0784335999999992, 0.878468636469772, 0.0784336,
                                    0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const float3x3 outset = float3x3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                                     -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                                     -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    const float minEv = -12.47393, maxEv = 4.026069;
    c = mul(c, inset);
    c = clamp(log2(max(c, 1e-10)), minEv, maxEv);
    c = (c - minEv) / (maxEv - minEv);
    c = agxContrast(c);
    c = mul(c, outset);
    return pow(max(c, 0.0), 2.2);  // linear display
}

// --- ACES (Stephen Hill's fit of the RRT + sRGB ODT) ---
float3 tonemapACES(float3 c) {
    const float3x3 inMat = float3x3(0.59719, 0.35458, 0.04823, 0.07600, 0.90834, 0.01566, 0.02840, 0.13383, 0.83777);
    const float3x3 outMat = float3x3(1.60475, -0.53108, -0.07367, -0.10208, 1.10813, -0.00605, -0.00327, -0.07276, 1.07602);
    c = mul(inMat, c * 1.4);
    float3 a = c * (c + 0.0245786) - 0.000090537;
    float3 b = c * (0.983729 * c + 0.4329510) + 0.238081;
    return saturate(mul(outMat, a / b));
}

float3 tonemapReinhard(float3 c) {
    float l = luminance(c);
    return c / (1.0 + l);
}

float hash12(float2 p) {
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

// How far drops on the glass bend the picture here. Two sizes of them, slowly running down; the middle, where
// you aim, stays all but dry.
float2 dropsBend(float2 uv) {
    float2 p = (uv - 0.5) * float2(Flags.z, 1.0);
    float amount = Wet.x * smoothstep(0.10, 0.45, length(p));
    float2 bend = 0.0;
    [unroll] for (int layer = 0; layer < 2; ++layer) {
        const float cells = layer == 0 ? 7.0 : 15.0;
        float2 q = p * cells;
        q.y -= Wet.y * (layer == 0 ? 1.1 : 0.35);                       // down the glass
        q.x += 0.25 * sin(q.y * 0.9 + layer * 2.0);                     // not in straight lines
        const float2 cell = floor(q);
        const float2 r = float2(hash12(cell + 17.0 * layer), hash12(cell.yx + 41.3 + 9.0 * layer));
        const float radius = 0.16 + 0.26 * r.x * r.x;
        float2 d = frac(q) - 0.5 - (r - 0.5) * 0.2;
        d.y *= d.y < 0.0 ? 0.45 : 0.9;                                   // round below, with a tail above
        const float body = saturate(1.0 - dot(d, d) / (radius * radius)); // thick in the middle, no edge to see
        const float there = step(1.0 - 0.55 * amount, hash12(cell * 1.7 + 5.0));
        bend -= d * body * body * there * (layer == 0 ? 0.20 : 0.11);     // like a small lens, upside down
    }
    // The film of water between them.
    bend += float2(sin(p.y * 23.0 + Wet.y * 3.0), cos(p.x * 19.0 - Wet.y * 2.3)) * 0.0035 * amount * Wet.x;
    return bend / float2(Flags.z, 1.0);
}

// Where the picture at `uv` comes from.
float2 lensBend(float2 uv) {
    const float2 square = float2(Flags.z, 1.0);
    float2 from = uv;
    if (Wet.z > 0.0) from += float2(sin(uv.y * 9.0 + Wet.y * 1.9), cos(uv.x * 7.0 + Wet.y * 1.4)) * 0.0045 * Wet.z;
    if (Wet.x > 0.0) from += dropsBend(uv);
    if (Shock.w > 0.0) {
        float2 d = (uv - Shock.xy) * square;
        const float r = max(length(d), 1e-3);
        from -= d / r * exp(-pow2((r - Shock.z) / 0.08)) * 0.016 * Shock.w / square;
    }
    return from;
}

// Catmull-Rom through five linear samples, in a tonemapped space so that nothing bright rings: a picture
// smaller than the window stays sharp when it is enlarged.
float3 sceneSharp(float2 uv, float2 texel) {
    const float2 pos = uv / texel, mid = floor(pos - 0.5) + 0.5, f = pos - mid;
    const float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (1.5 * f - 2.5);
    const float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (0.5 * f - 0.5);
    const float2 w12 = w1 + w2, a = (mid - 1.0) * texel, b = (mid + w2 / w12) * texel, c = (mid + 2.0) * texel;
    const float2 at[5] = {float2(b.x, a.y), float2(a.x, b.y), b, float2(c.x, b.y), float2(b.x, c.y)};
    const float w[5] = {w12.x * w0.y, w0.x * w12.y, w12.x * w12.y, w3.x * w12.y, w12.x * w3.y};
    float3 sum = 0.0;
    float total = 0.0;
    [unroll] for (int i = 0; i < 5; ++i) {
        const float3 s = SAMPLE_LOD(Scene, at[i], 0).rgb;
        sum += s / (1.0 + luminance(s)) * w[i];
        total += w[i];
    }
    sum = max(sum / total, 0.0);
    return sum / max(1.0 - luminance(sum), 1e-3);
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = lensBend(input.uv);
    float2 t = Output.zw;

    const bool crisp = Flags.w > 0.5;
    float3 center = crisp ? sceneSharp(uv, t) : SAMPLE_LOD(Scene, uv, 0).rgb;
    float3 color = center;
    float ca = Gain.w;
    if (ca > 0.0) {
        float2 d = (uv - 0.5);
        float2 off = d * dot(d, d) * ca * 0.05;
        color.r = SAMPLE_LOD(Scene, uv - off, 0).r;
        color.b = SAMPLE_LOD(Scene, uv + off, 0).b;
    }
    float sharpen = ShadowTint.w;
    if (sharpen > 0.0) {
        const float3 up = SAMPLE_LOD(Scene, uv + float2(0, -t.y), 0).rgb, down = SAMPLE_LOD(Scene, uv + float2(0, t.y), 0).rgb;
        const float3 left = SAMPLE_LOD(Scene, uv + float2(-t.x, 0), 0).rgb, right = SAMPLE_LOD(Scene, uv + float2(t.x, 0), 0).rgb;
        float3 n = up + down + left + right;
        // Limit in a tonemapped space so bright edges don't ring.
        float3 tc = center / (1.0 + center), tn = n / (4.0 + n);
        float k = sharpen * 0.5;
        float3 sharpT = saturate(tc + (tc - tn) * k * 4.0 * 0.25);
        if (crisp) { // no brighter or darker than what is around it, but for a little
            float3 lo = min(min(min(up, down), min(left, right)), center), hi = max(max(max(up, down), max(left, right)), center);
            lo /= 1.0 + lo;
            hi /= 1.0 + hi;
            sharpT = clamp(sharpT, lo - (hi - lo) * 0.12, hi + (hi - lo) * 0.12);
            sharpT = saturate(sharpT);
        }
        float3 sharp = sharpT / max(1.0 - sharpT, 1e-3);
        color += sharp - center;
        color = max(color, 0.0);
    }
    if (Lens.w > 0.0) { // away from the blast, and only towards the edges
        const float2 way = uv - Shock.xy;
        const float amount = Lens.w * smoothstep(0.25, 0.75, length((uv - 0.5) * float2(Flags.z, 1.0)));
        float3 sum = color;
        [unroll] for (int i = 1; i <= 5; ++i) sum += SAMPLE_LOD(Scene, uv - way * (0.018 * i * amount), 0).rgb;
        color = lerp(color, sum / 6.0, saturate(amount * 4.0));
    }

    if (Flags.y > 0.5) color = lerp(color, SAMPLE_LOD(Bloom, uv, 0).rgb, ExposureParams.y);

    if (ExposureParams.w > 0.5) {  // debug view: raw values
        float3 o = saturate(color);
        return float4(Output.x > 0.5 ? linearToSrgb(o) : o, 1.0);
    }

    float ev = SAMPLE_LOD(ExposureTex, float2(0.5, 0.5), 0).r + ExposureParams.x;
    color *= exp2(ev);
    if (Lens.x + Lens.y > 0.0) { // only what is far brighter than the rest gets here
        const float3 wide = max(SAMPLE_LOD(Glare, uv, 0).rgb * exp2(ev) - Lens.z, 0.0);
        const float3 glow = wide / (1.0 + 0.35 * luminance(wide));
        const float2 dirt = SAMPLE_LOD(LensDirt, input.uv, 0).rg;
        color += glow * (dirt.r * 0.10 + dirt.g * 0.30) * Lens.x;
        if (Lens.y > 0.0) {
            float3 streak = 0.0;
            [unroll] for (int i = -4; i <= 4; ++i)
                streak += max(SAMPLE_LOD(Glare, uv + float2(i * 0.045 / Flags.z, 0.0), 0).rgb * exp2(ev) - Lens.z, 0.0) * (1.0 - abs(i) / 5.0);
            streak /= 5.0;
            color += streak / (1.0 + 0.35 * luminance(streak)) * float3(0.92, 0.97, 1.0) * 0.12 * Lens.y;
        }
    }

    if (Flags.x > 0.5) {
        // White balance (simple warm/cool and green/magenta gains, luminance-preserving).
        float3 wb = float3(1.0 + 0.18 * Grade.z, 1.0 - 0.12 * Grade.w, 1.0 - 0.18 * Grade.z);
        wb /= luminance(wb);
        color *= wb;
        // Contrast around middle grey, in log space.
        const float grey = 0.18;
        color = grey * exp2((log2(max(color, 1e-6) / grey)) * Grade.x);
        float l = luminance(color);
        color = max(lerp(l, color, Grade.y), 0.0);
    }

    int tm = (int)ExposureParams.z;
    float3 display;
    if (tm == 0) display = tonemapAgX(color);
    else if (tm == 1) display = tonemapACES(color);
    else if (tm == 2) display = tonemapReinhard(color);
    else display = saturate(color);

    float3 e = linearToSrgb(saturate(display));  // display-encoded from here on

    if (Flags.x > 0.5) {
        e = pow(max(Gain.rgb * (e + Lift.rgb * (1.0 - e)), 0.0), 1.0 / max(GammaG.rgb, 0.01));
        float le = luminance(e);
        e += ShadowTint.rgb * pow2(1.0 - le) * 0.35 + HighlightTint.rgb * le * le * 0.35;
    }

    // Vignette (cos^4-like falloff, aspect-corrected).
    if (Lift.w > 0.0) {
        float2 d = (uv - 0.5) * float2(Flags.z, 1.0);
        float r2 = dot(d, d);
        float v = 1.0 / pow2(1.0 + r2 * Lift.w * 1.6);
        e *= v;
    }

    // Dark edges for a moment. In shares of the picture's sides, so that a wide screen is no darker, and
    // nothing at all in the middle half (see edgeShadeAt in RenderSettings.h).
    if (Shade.z > 0.0) {
        const float2 d = (input.uv - 0.5) * 2.0;
        const float rim = smoothstep(0.5, 1.45, length(d));
        const float side = saturate(dot(d, Shade.xy)) * rim * 1.6;
        e *= 1.0 - saturate(Shade.z * lerp(rim, min(side, 1.0), saturate(length(Shade.xy))));
    }

    // Film grain: stronger in the mids and shadows, as on film.
    float frame = Output.y;
    if (GammaG.w > 0.0) {
        float2 p = input.position.xy;
        float g = (hash12(p + frac(frame * 0.6180339) * 1000.0) + hash12(p * 1.37 + frac(frame * 0.4142) * 1000.0)) - 1.0;
        float le = luminance(saturate(e));
        float response = (1.0 - le) * 0.75 + 0.25;
        e += g * GammaG.w * response;
    }

    // Triangular dither, kills banding in dark fog gradients.
    float2 q = input.position.xy;
    float dither = hash12(q + frame * 3.17) + hash12(q.yx + frame * 1.93) - 1.0;
    e = saturate(e + dither / 255.0);

    return float4(Output.x > 0.5 ? e : srgbToLinear(e), 1.0);
}
