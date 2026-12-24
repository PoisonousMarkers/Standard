// Reflections found in the picture itself, for wet ground (mesh.frag.hlsl) and water (water.frag.hlsl). The includer
// declares SceneDepth and PrevColor and includes frame.hlsli first.
#ifndef SD_SSR_HLSLI
#define SD_SSR_HLSLI

// Walk along the reflected ray over the picture, from pixel to pixel in growing
// steps, and read last frame's image where the ray goes behind something. What is not found is for the caller
// to fill with the sky, which is also what most rays outdoors end in: so every end here fades into it.
float3 traceReflection(float3 P, float3 N, float3 V, float roughness, float noise, float selfBias, out float confidence) {
    confidence = 0.0;
    float3 R = reflect(-V, N);
    static const float kReach = 140.0;  // m
    float4 from = mul(ViewProj, float4(P, 1.0)), way = mul(ViewProj, float4(R, 0.0));
    float reach = way.w < 0.0 ? min(kReach, (from.w - Jitter.z * 2.0) / -way.w) : kReach;  // as far as the eye, when it comes back
    if (reach <= 0.05) return 0.0;
    float4 to = from + way * reach;
    float2 uv0 = float2(from.x, -from.y) / from.w * 0.5 + 0.5, uv1 = float2(to.x, -to.y) / to.w * 0.5 + 0.5;
    float k0 = 1.0 / from.w, k1 = 1.0 / to.w;  // 1 / depth is linear over the picture
    float2 delta = uv1 - uv0;
    // One by one: Direct3D's compiler takes no vector before a ?, and glslang knows no select().
    float2 safe = float2(abs(delta.x) > 1e-7 ? delta.x : 1e-7, abs(delta.y) > 1e-7 ? delta.y : 1e-7);
    float2 leave = (float2(delta.x > 0.0 ? 1.0 : 0.0, delta.y > 0.0 ? 1.0 : 0.0) - uv0) / safe;
    float last = saturate(min(leave.x, leave.y));
    float pixels = length(delta * RenderSize.xy) * last;
    if (pixels < 2.0) return 0.0;

    // Seen at a low angle one pixel covers metres of ground: without this it would mirror itself.
    // selfBias: 1 for what is in the depth picture itself, less for water, which is drawn over it.
    float bias = 0.02 + selfBias * 0.0010 * from.w / max(dot(N, V), 0.01);
    float steps = Options.w;
    float before = 0.0, zBefore = from.w, hit = -1.0, sure = 1.0;
    float zClear = from.w;  // how far off the ray was when last seen in front of everything
    [loop] for (float i = 0.0; i < steps; i += 1.0) {
        float x = (i + 0.35 + 0.65 * noise) / steps;
        float s = last * min(max(x * x * 0.9 + x * 0.1, (i + 1.0) / pixels), 1.0);
        float z = 1.0 / lerp(k0, k1, s);
        float sceneZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv0 + delta * s, 0).r);
        float thickness = 0.35 + 0.02 * z;
        if (max(z, zBefore) > sceneZ + bias && min(z, zBefore) < sceneZ + thickness) {
            float a = before, b = s;
            [unroll] for (int k = 0; k < 6; ++k) {
                float m = (a + b) * 0.5;
                if (1.0 / lerp(k0, k1, m) > linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv0 + delta * m, 0).r) + bias * 0.5) b = m; else a = m;
            }
            // A ray that only passed behind an edge does not end there.
            float off = 1.0 / lerp(k0, k1, b) - linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv0 + delta * b, 0).r);
            if (off < thickness) {
                hit = b;
                sure = saturate(2.0 - 2.0 * off / thickness);  // one that only just touches it, half: no speckled edge between a hit and none
                break;
            }
        }
        if (z <= sceneZ + bias) {
            zClear = z;
        } else if (z > sceneZ + thickness && sceneZ > zClear + bias) {
            // Out from behind something nearer, and already beyond this: it went through while nobody could see.
            // Without this the wall behind a machine is lost under the machine, and bright sky lies there instead.
            hit = s;
            break;
        }
        before = s;
        zBefore = z;
        if (s >= last) break;
    }
    // Out of the picture: what stands at its edge goes on beyond more often than it gives way to open sky, and the
    // sky would lie on the ground as a white wedge in the corner, or a white slab in front of a hall.
    float beside = 1.0;
    if (hit < 0.0) {
        if (selfBias < 1.0 || last >= 1.0) return 0.0;  // water shows the seam
        hit = last * 0.998;
        float z = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv0 + delta * hit, 0).r);
        beside = saturate(2.0 - z / (0.5 * kReach));
        // Over the top the ray still has to climb to there: the further that is, the less likely it stands so high.
        if (leave.x > leave.y) beside *= saturate(1.6 - 0.8 * z * lerp(k0, k1, hit));
        if (beside <= 0.0) return 0.0;
    }

    float2 hitUv = uv0 + delta * hit;
    float3 hitWorld = worldFromDepth(hitUv, SceneDepth.SampleLevel(SceneDepthSampler, hitUv, 0).r, InvViewProj);
    if (beside < 1.0 || hit == last * 0.998) beside *= saturate((hitWorld.y - P.y) * 2.5 - 0.5);  // ground is no wall
    float2 prevUv = projectToUv(hitWorld, PrevViewProj).xy;
    float2 edge = float2(1.0, (beside < 1.0 ? 1.0 : smoothstep(0.0, 0.05, min(hitUv.y, 1.0 - hitUv.y)))) * float2(1.0, (beside < 1.0 ? 1.0 : smoothstep(0.0, 0.02, min(prevUv.y, 1.0 - prevUv.y))));
    confidence = edge.x * edge.y * sure * beside;
    confidence *= saturate(1.0 - (roughness - 0.25) / 0.35);                   // fade out on rough surfaces
    confidence *= saturate(1.0 + way.w * 3.0);                                 // what faces away from the eye is not in the picture
    confidence *= saturate((1.0 - length(hitWorld - P) / kReach) * 4.0);
    float3 c = PrevColor.SampleLevel(PrevColorSampler, prevUv, 0).rgb;
    return min(c, 64.0);  // tame fireflies
}

// For those four pixels (sharedByFour): two numbers 0..1 that cover the square evenly between them, others each frame.
float2 fourOf(float2 pixel, float frame) {
    uint2 p = uint2(pixel), one = p & 1u;
    float2 block = float2(p >> 1u);
    float turn = float(one.x + 2u * one.y) * 0.25;
    float wide = float((one.x ^ one.y) + 2u * one.x) * 0.25;
    return frac(float2(ign(block.yx + 47.0, frame) * 0.25 + turn, ign(block + 113.0, frame) * 0.25 + wide));
}

// The average over the two by two pixels that are shaded together: four rays for the price of one. rgb already times a.
float4 sharedByFour(float4 mine, float2 pixel) {
    float2 other = 0.5 - float2(uint2(pixel) & 1u);  // half way to the neighbour in the block
    mine += ddx_fine(mine) * other.x;
    return mine + ddy_fine(mine) * other.y;
}

#endif
