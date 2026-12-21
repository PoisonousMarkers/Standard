// Painted storybook, step 3 (half resolution): the picture flattened into patches of paint.
//
// An anisotropic Kuwahara filter with polynomial sector weights (Kyprianidis, Kang and
// Döllner 2009; Kyprianidis 2011) along the stroke. It is by far the most samples of the
// painterly passes and leaves nothing finer than half a stroke, so half the resolution will
// do; painterly.frag.hlsl puts the edges and the fine structure back.
//
// Output: rgb the flattened picture (exposed, compressed), a = 1 where bare surface (flaked
// paint) is within a stroke's reach.
#include "painterly.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(Guide, 1);
SD_TEXTURE2D(PaintMask, 2);
SD_TEXTURE2D(ExposureTex, 3);

float3 exposedSample(float2 uv, float k) { return compress(Scene.SampleLevel(SceneSampler, uv, 0).rgb * k); }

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

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float k = exp2(ExposureTex.SampleLevel(ExposureTexSampler, float2(0.5, 0.5), 0).r + Proj.w);
    float4 guide = Guide.SampleLevel(GuideSampler, uv, 0);
    float A = saturate(length(guide.xy));
    float angle = 0.5 * atan2(guide.y, guide.x);
    float2 dir = float2(cos(angle), sin(angle));

    // Busy places get a smaller brush.
    float fine = saturate(Detail.x) * guide.z;
    float radius = max(Brush.y, 1.0);
    float brush = max(radius * lerp(1.0, 0.32, fine), min(radius, 1.5));
    float a = brush * clamp(1.0 + A, 0.1, 2.0);
    float b = brush * clamp(1.0 / (1.0 + A), 0.1, 2.0);
    float stride = max(1.0, Brush.w * brush / radius);

    // Is any bare surface within reach? Then the strokes must not pick it up.
    float nearBare = 0.0;
    if (Detail.y > 0.5) {
        nearBare = PaintMask.SampleLevel(PaintMaskSampler, uv, 0).r;
        [unroll] for (int m = 0; m < 12; ++m) {
            float ang = m * 0.5235988 + (m >= 6 ? 0.2617994 : 0.0);
            float2 o = float2(cos(ang), sin(ang)) * radius * (m >= 6 ? 1.0 : 2.0);
            nearBare = max(nearBare, PaintMask.SampleLevel(PaintMaskSampler, uv + o * Size.xy, 0).r);
        }
    }
    float3 here = exposedSample(uv, k);
    return float4(kuwahara(uv, dir, a, b, stride, k, nearBare > 0.001, here), nearBare > 0.001 ? 1.0 : 0.0);
}
