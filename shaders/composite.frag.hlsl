// Final image: chromatic aberration, sharpening, bloom, exposure, white balance,
// contrast/saturation, tonemapping (AgX / ACES / Reinhard), lift-gamma-gain, split toning,
// vignette, film grain and dithering. Upscales from the render resolution.
#include "common.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(Bloom, 1);
SD_TEXTURE2D(ExposureTex, 2);

cbuffer CompositeFS : register(b0, space3) {
    float4 ExposureParams;  // x manual EV, y bloom intensity, z tonemapper, w debug (1 = raw)
    float4 Grade;           // contrast, saturation, temperature, tint
    float4 Lift;            // rgb, w vignette
    float4 GammaG;          // rgb, w film grain
    float4 Gain;            // rgb, w chromatic aberration
    float4 ShadowTint;      // rgb, w sharpen
    float4 HighlightTint;   // rgb, w time
    float4 Output;          // x shader applies sRGB encoding, y frame, zw scene texel size
    float4 Flags;           // x grading on, y bloom on, z aspect ratio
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

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float2 t = Output.zw;

    float3 center = SAMPLE_LOD(Scene, uv, 0).rgb;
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
        float3 n = SAMPLE_LOD(Scene, uv + float2(0, -t.y), 0).rgb + SAMPLE_LOD(Scene, uv + float2(0, t.y), 0).rgb +
                   SAMPLE_LOD(Scene, uv + float2(-t.x, 0), 0).rgb + SAMPLE_LOD(Scene, uv + float2(t.x, 0), 0).rgb;
        // Limit in a tonemapped space so bright edges don't ring.
        float3 tc = center / (1.0 + center), tn = n / (4.0 + n);
        float k = sharpen * 0.5;
        float3 sharpT = saturate(tc + (tc - tn) * k * 4.0 * 0.25);
        float3 sharp = sharpT / max(1.0 - sharpT, 1e-3);
        color += sharp - center;
        color = max(color, 0.0);
    }

    if (Flags.y > 0.5) color = lerp(color, SAMPLE_LOD(Bloom, uv, 0).rgb, ExposureParams.y);

    if (ExposureParams.w > 0.5) {  // debug view: raw values
        float3 o = saturate(color);
        return float4(Output.x > 0.5 ? linearToSrgb(o) : o, 1.0);
    }

    float ev = SAMPLE_LOD(ExposureTex, float2(0.5, 0.5), 0).r + ExposureParams.x;
    color *= exp2(ev);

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
