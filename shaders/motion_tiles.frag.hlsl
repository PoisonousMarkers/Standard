// The longest smear in and around each tile of the picture, so that camerafx.frag.hlsl knows how far to
// look for something that moves past a pixel.
#include "motionblur.hlsli"
#include "post.hlsli"

float2 main(PSInput input) : SV_Target0 {
    const float2 middle = floor(input.position.xy) * TILE + 0.5 * TILE;
    float2 longest = 0.0;
    float most = 0.0;
    [loop] for (int i = 0; i < 144; ++i) {
        const float2 uv = clamp((middle + (float2(i % 12, i / 12) - 5.5) * 4.0) * RenderSize.zw, 0.0, 1.0);
        const float2 v = smear(uv, SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
        const float size = dot(v, v);
        if (size > most) { most = size; longest = v; }
    }
    return longest;
}
