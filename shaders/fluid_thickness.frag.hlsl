// Particle liquid, pass 2: how much liquid each pixel looks through. Every sphere adds the
// length of the view ray inside it (additive blending); g collects the same weighted by
// the particles' foam.
#include "common.hlsli"

SD_TEXTURE2D(SceneDepth, 0);

cbuffer FluidFS : register(b0, space3) {
    float4x4 Proj;
    float4 Params;  // x unused, y camera near, z camera far, w thickness scale
    float4 Size;    // xy 1 / target size
};

struct PSInput {
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    float3 viewCentre : TEXCOORD1;
    float2 foamRadius : TEXCOORD2;
};

float4 main(PSInput input) : SV_Target0 {
    float r2 = dot(input.local, input.local);
    if (r2 > 1.0) discard;
    float nz = sqrt(1.0 - r2);
    float linearZ = -(input.viewCentre.z + nz * input.foamRadius.y);
    float n = Params.y, f = Params.z;
    float sceneZ = n * f / (f - SceneDepth.SampleLevel(SceneDepthSampler, input.position.xy * Size.xy, 0).r * (f - n));
    if (linearZ > sceneZ || linearZ < n) discard;
    // Spheres overlap: Params.w scales the sum back to metres of liquid.
    float chord = 2.0 * nz * input.foamRadius.y * Params.w;
    return float4(chord, chord * input.foamRadius.x, 0.0, 0.0);
}
