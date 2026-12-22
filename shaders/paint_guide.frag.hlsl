// Painted storybook, step 2 (half resolution): how to paint each place. Which way the stroke
// runs, how clearly the picture asks for that, how busy it is there and how steeply the
// surface is seen. paint_flat.frag.hlsl and painterly.frag.hlsl read it.
//
//  - Stroke direction: along the picture's edges where it has any (the structure tensor of
//    paint_tensor.frag.hlsl); on plain colour, around the form (across the depth gradient, so
//    strokes wrap round a ball and lie flat along the ground) and otherwise a slow sweep.
//
// Output: xy the direction as a double angle (so opposite directions blend) times how clear it
// is, z how busy the picture is, w how squarely the surface faces the camera (1 square, 0 edge on).
#include "painterly.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(Tensor, 0);
SD_TEXTURE2D(SceneDepth, 1);

float distanceAt(float2 uv) { return viewDistance(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r); }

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

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float z = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float dc = viewDistance(z);
    float sky = skyAt(z, dc);
    float3 t = tensorAt(uv);
    // Far things are small and hazy, so they count as busy sooner.
    float energy = sqrt(max(t.x + t.z, 0.0));
    float farAway = Proj.z > 0.5 ? 0.0 : smoothstep(8.0, 50.0, dc) * (1.0 - sky);
    float busy = smoothstep(0.006, 0.045, energy * (1.0 + 1.5 * farAway));

    Anchor anchor = worldAnchor(uv, z, dc);
    float facing = 1.0;
    // Two weak tensors stand in where the picture is plain: the depth gradient and the sweep.
    if (z < 0.999999) {
        float step = 2.0 * max(Size.w, 0.5);
        float2 o = step * Size.xy;
        float l = distanceAt(uv - float2(o.x, 0)) - dc, r = distanceAt(uv + float2(o.x, 0)) - dc;
        float u = distanceAt(uv - float2(0, o.y)) - dc, d = distanceAt(uv + float2(0, o.y)) - dc;
        // The gentler side of each pair: the surface's own slope, not the step at its edge.
        float2 slope = float2(abs(l) < abs(r) ? -l : r, abs(u) < abs(d) ? -u : d) / (step * anchor.unit);
        float len = length(slope); // metres into the picture per metre across it
        facing = 1.0 / sqrt(1.0 + len * len);
        if (len > 1e-3) {
            float2 s = slope / len;
            t += float3(s.x * s.x, s.x * s.y, s.y * s.y) * 2.5e-4 * saturate(len * 0.4) * (1.0 - sky);
        }
    }
    float sweep = 0.35 + (valueNoise(anchor.q * (z >= 0.999999 ? 0.12 : 0.6)) - 0.5) * 2.4;
    float2 sw = float2(-sin(sweep), cos(sweep));
    t += float3(sw.x * sw.x, sw.x * sw.y, sw.y * sw.y) * 4e-5;

    float E = t.x, F = t.y, G = t.z;
    float root = sqrt(max((E - G) * (E - G) + 4.0 * F * F, 0.0));
    float l1 = 0.5 * (E + G + root);
    float2 dir = float2(l1 - E, -F);
    dir = dot(dir, dir) > 1e-14 ? normalize(dir) : float2(1.0, 0.0);
    float A = E + G > 1e-9 ? root / (E + G) : 0.0;  // 0 isotropic .. 1 a clean edge
    // Never quite zero, so that the direction survives.
    return float4(float2(dir.x * dir.x - dir.y * dir.y, 2.0 * dir.x * dir.y) * max(A, 0.02), busy, facing);
}
