// Painted storybook: paint flaking off a surface (Material::paintLoss, the PaintLayer
// component). Shared by the mesh shaders (what the bare surface looks like) and the paint
// mask pass (where the painterly post-process must leave the picture crisp).
//
// Flakes are laid out in the mesh's own space, so they stay put on moving and skinned
// meshes. The paint comes off in chips: the cells of a Voronoi pattern, so the holes have
// straight broken edges and sharp corners, not round blobs. Whether a chip is gone depends on
// a slow noise (chips come off in patches that grow with the loss) and on its own luck (a
// few strays ahead of the patch, a few left behind in it). Around each hole a thin rim of
// paint has lifted, and right at the edge the seam can glow.
#ifndef SD_PAINT_HLSLI
#define SD_PAINT_HLSLI

#include "common.hlsli"

struct PaintFlakes {
    float bare;  // 0 painted .. 1 the paint is gone
    float rim;   // the lifted edge of the paint around a hole
    float seam;  // the line where paint meets what is under it
    float grid;  // the bare surface's perfectly regular grid lines
};

float3 paintHash3(float3 p) {
    p = frac(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return frac((p.xxy + p.yxx) * p.zyx);
}

// paint: loss, flakes per metre (local is in metres along the mesh axes), seed, grid amount (InstanceData::paint). footprint:
// fwidth(local), taken by the caller outside any branch (it antialiases the edges).
PaintFlakes paintFlakes(float3 local, float3 footprint, float4 paint) {
    PaintFlakes f;
    f.bare = 0.0;
    f.rim = 0.0;
    f.seam = 0.0;
    f.grid = 0.0;
    float loss = paint.x;
    if (loss <= 0.0) return f;
    const float chips = 3.0;  // chips across one flake
    float3 p = local * paint.y * chips + paint.z * float3(17.13, 31.71, 7.37);
    // The patches' threshold: 0 leaves no flakes, 1 takes everything.
    float t = lerp(0.18, 0.93, loss);
    // Nearest chip that is gone and nearest that is still there.
    float3 cell = floor(p);
    float goneD = 1e9, keptD = 1e9;
    for (int k = -1; k <= 1; ++k) {
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                float3 c = cell + float3(i, j, k);
                float3 h = paintHash3(c);
                float3 site = c + 0.15 + 0.7 * h;
                float hold = valueNoise(site * (0.62 / chips) + 3.1) * 0.7 + hash13(c + 41.7) * 0.3;
                float3 d = p - site;
                float dist = dot(d, d);
                if (hold < t) goneD = min(goneD, dist);
                else keptD = min(keptD, dist);
            }
        }
    }
    // Signed distance to the hole's edge, in chips: positive inside the hole. A little
    // roughness keeps the break from looking cut with a knife.
    float e = (sqrt(keptD) - sqrt(goneD)) * 0.5;
    e += (valueNoise(p * 5.3 + 7.9) - 0.5) * 0.07;
    float aa = max(length(footprint) * paint.y * chips * 0.5, 1e-4);
    if (loss >= 0.999) {
        f.bare = 1.0;
    } else {
        f.bare = smoothstep(-aa, aa, e);
        const float rimWidth = 0.07;
        f.rim = (1.0 - f.bare) * (1.0 - smoothstep(rimWidth - aa, rimWidth + aa, -e));
        // The paint's thickness shades a thin line just inside the hole.
        f.seam = 1.0 - smoothstep(0.0, aa * 1.5 + 0.02, abs(e - 0.015));
    }
    // Grid: thin lines along the three local axes, a fixed few per flake, antialiased. From
    // far away, where a line is finer than a pixel, it fades instead of greying the surface.
    if (paint.w > 0.0) {
        const float lineWidth = 0.035;  // half width, in cells
        float3 g = local * paint.y * 3.0;
        float3 d = abs(frac(g) - 0.5);
        float3 w = footprint * paint.y * 3.0 * 0.75 + lineWidth;
        float3 lines = smoothstep(0.5 - w, 0.5, d) * min(1.0, 2.0 * lineWidth / w);  // 1 on a line
        f.grid = max(max(lines.x, lines.y), lines.z) * paint.w;
    }
    return f;
}

#endif
