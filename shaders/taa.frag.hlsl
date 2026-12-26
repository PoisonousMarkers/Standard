// Composite volumetric fog over the lit scene, then temporal anti-aliasing:
// reproject last frame through the depth buffer, clip it to this frame's neighbourhood
// (YCoCg variance clipping) and blend. Output is HDR and becomes next frame's history.
#include "frame.hlsli"
#include "post.hlsli"

// Temporal.y: 0 no TAA (the fog only), 1 on, 2 with the sharper history filter (RenderSettings::crisp).
SD_TEXTURE2D(Scene, 0);
SD_TEXTURE2D(Fog, 1);
SD_TEXTURE2D(SceneDepth, 2);
SD_TEXTURE2D(History, 3);
SD_TEXTURE2D(Motion, 4);  // of what moves by itself (motion.frag.hlsl); far above 1 elsewhere

float3 toYCoCg(float3 c) {
    return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0.0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25)));
}
float3 fromYCoCg(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Depth-aware upsample of the half-resolution fog.
float4 sampleFog(float2 uv, float depthLin) {
    if (FogParams.z < 1.5) return float4(0, 0, 0, 1);
    float2 halfSize = floor(RenderSize.xy * 0.5);
    float2 pos = uv * halfSize - 0.5;
    float2 base = floor(pos);
    float2 f = pos - base;
    float4 sum = 0.0;
    float wsum = 0.0;
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 o = float2(i & 1, i >> 1);
        float2 tuv = (base + o + 0.5) / halfSize;
        float bw = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y);
        float z = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, tuv, 0).r);
        float w = bw * exp(-abs(z - depthLin) / (0.1 * depthLin + 0.05)) + 1e-4;
        sum += Fog.SampleLevel(FogSampler, tuv, 0) * w;
        wsum += w;
    }
    return sum / wsum;
}

// Scene alpha is 1 minus the particle coverage (meshes leave it at 1): only the uncovered
// share is fogged at the opaque depth; particles have fogged themselves at their own.
float3 sceneColor(float2 uv) {
    float depth = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float4 fog = sampleFog(uv, linearDepth(depth));
    float4 scene = Scene.SampleLevel(SceneSampler, uv, 0);
    float transmittance = fog.a + (1.0 - fog.a) * (1.0 - scene.a);
    return scene.rgb * transmittance + fog.rgb * scene.a;
}

// Karis: weight by 1/(1+luma) so bright fireflies don't dominate the resolve.
float3 tonemapWeight(float3 c) { return c / (1.0 + luminance(c)); }
float3 untonemapWeight(float3 c) { return c / max(1.0 - luminance(c), 1e-4); }

// Catmull-Rom through five linear samples: read linearly again every frame, the history would go soft as soon
// as the view moves. It comes back weighted, as the clipping wants it.
float3 historySharp(float2 uv) {
    float2 size;
    History.GetDimensions(size.x, size.y);
    const float2 texel = 1.0 / size, pos = uv * size, mid = floor(pos - 0.5) + 0.5, f = pos - mid;
    const float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (1.5 * f - 2.5);
    const float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (0.5 * f - 0.5);
    const float2 w12 = w1 + w2, a = (mid - 1.0) * texel, b = (mid + w2 / w12) * texel, c = (mid + 2.0) * texel;
    const float2 at[5] = {float2(b.x, a.y), float2(a.x, b.y), b, float2(c.x, b.y), float2(b.x, c.y)};
    const float w[5] = {w12.x * w0.y, w0.x * w12.y, w12.x * w12.y, w3.x * w12.y, w12.x * w3.y};
    float3 sum = 0.0;
    float total = 0.0;
    [unroll] for (int i = 0; i < 5; ++i) {
        sum += tonemapWeight(History.SampleLevel(HistorySampler, at[i], 0).rgb) * w[i];
        total += w[i];
    }
    return max(sum / total, 0.0);
}

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float3 current = sceneColor(uv);
    if (Temporal.y < 0.5) return float4(current, 1.0);

    // Neighbourhood statistics, and the closest depth (dilates moving edges).
    float2 texel = RenderSize.zw;
    float3 m1 = 0.0, m2 = 0.0, least = 1e9, most = -1e9;
    float closest = 1.0;
    float2 closestUv = uv;
    [unroll] for (int y = -1; y <= 1; ++y)
    [unroll] for (int x = -1; x <= 1; ++x) {
        float2 suv = uv + float2(x, y) * texel;
        float3 c = (x == 0 && y == 0) ? current : sceneColor(suv);
        c = toYCoCg(tonemapWeight(c));
        m1 += c;
        m2 += c * c;
        least = min(least, c);
        most = max(most, c);
        float d = SceneDepth.SampleLevel(SceneDepthSampler, suv, 0).r;
        if (d < closest) { closest = d; closestUv = suv; }
    }
    float3 mean = m1 / 9.0;
    float3 sigma = sqrt(max(m2 / 9.0 - mean * mean, 0.0));

    // Reproject with the closest depth. Jitter.xy is where this frame's jitter moved the image
    // (uv units), so the unjittered position of this pixel is uv - Jitter.xy.
    float3 world = worldFromDepth(closestUv, min(closest, 0.999999), InvViewProj);
    float2 velocity = projectToUv(world, PrevViewProj).xy - (closestUv - Jitter.xy);
    const float2 own = Motion.SampleLevel(MotionSampler, closestUv, 0).xy;
    if (abs(own.x) < 0.95) velocity = own;
    float2 prevUv = uv + velocity;

    if (Temporal.x < 0.5 || any(prevUv < 0.0) || any(prevUv > 1.0)) return float4(current, 1.0);

    float3 h = toYCoCg(Temporal.y > 1.5 ? historySharp(prevUv) : tonemapWeight(History.SampleLevel(HistorySampler, prevUv, 0).rgb));
    // Clip towards the mean (tighter when moving).
    float motion = length(velocity * RenderSize.xy);
    float gamma = lerp(1.25, 0.75, saturate(motion / 8.0));
    float3 boxMin = max(mean - gamma * sigma, least);  // beside a bright sky the first alone lets it go darker than anything there
    float3 boxMax = min(mean + gamma * sigma, most);
    float3 center = 0.5 * (boxMax + boxMin);
    float3 extent = 0.5 * (boxMax - boxMin) + 1e-5;
    float3 offset = h - center;
    float3 ts = abs(offset / extent);
    float tmax = max(ts.x, max(ts.y, ts.z));
    if (tmax > 1.0) h = center + offset / tmax;

    float3 c = toYCoCg(tonemapWeight(current));
    // After a cut the average of the frames there are: with a fixed share the first ones would show for half a second.
    float blend = min(lerp(0.92, 0.8, saturate(motion / 16.0)), Temporal.x / (Temporal.x + 1.0));
    float3 result = untonemapWeight(fromYCoCg(lerp(c, h, blend)));
    return float4(max(result, 0.0), 1.0);
}
