// Painted storybook, step 4 (half resolution): which dab of paint lies on top at each place.
// The search is the expensive part, so it is done here once for every four pixels;
// painterly.frag.hlsl then draws the dabs found around a pixel, sharply, at full resolution.
//
// Output: x the dab's code (paint_dabs.hlsli) / 255, y 1 = there is one.
#include "painterly.hlsli"
#include "post.hlsli"

SD_TEXTURE2D(SceneDepth, 0);
SD_TEXTURE2D(Guide, 1);
SD_TEXTURE2D(PaintAnchor, 2);
#include "paint_dabs.hlsli"

float4 main(PSInput input) : SV_Target0 {
    float2 uv = input.uv;
    float z = SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r;
    float dist = viewDistance(z);
    Anchor anchor = worldAnchor(uv, z, dist);
    if (Detail.z > 0.5) anchorToMesh(anchor, uv);
    Dab dab = findDab(anchor, dabStyle(anchor, Guide.SampleLevel(GuideSampler, uv, 0), skyAt(z, dist)));
    return float4(dab.code / 255.0, dab.order >= 0.0 ? 1.0 : 0.0, 0.0, 0.0);
}
