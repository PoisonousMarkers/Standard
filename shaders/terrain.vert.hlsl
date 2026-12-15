// Terrain chunk: a flat 33 x 33 grid patch lifted by the height texture. One draw per
// chunk; the chunk's place and vertex spacing come in the uniforms, so every chunk and
// every level of detail shares the same vertex buffer. Outputs what mesh.frag.hlsl reads.
#include "common.hlsli"

SD_COMBINED Texture2D<float4> HeightMap : register(t0, space0);
SD_COMBINED SamplerState HeightMapSampler : register(s0, space0);

cbuffer TerrainVS : register(b0, space1) {
    float4x4 ViewProj;
    float4 Origin;  // xyz world position of the terrain's corner, w height scale (m)
    float4 Grid;    // xy metres between samples, z 1 / resolution, w unused
    float4 Chunk;   // xy first sample of the chunk, z samples between vertices, w unused
};

struct VSInput {
    float2 position : TEXCOORD0;  // 0..32 across the patch
};

struct VSOutput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 color : TEXCOORD3;
    float4 emissive : TEXCOORD4;
    nointerpolation float4 surface : TEXCOORD5;
    nointerpolation float4 flags : TEXCOORD6;
    nointerpolation float4 variation : TEXCOORD7;
    nointerpolation float4 wet : TEXCOORD8;
};

VSOutput main(VSInput input) {
    float2 texel = Chunk.xy + input.position * Chunk.z;
    // Nearest sampling at the texel centre: the exact stored height.
    float h = HeightMap.SampleLevel(HeightMapSampler, (texel + 0.5) * Grid.z, 0).r * Origin.w;
    float3 world = Origin.xyz + float3(texel.x * Grid.x, h, texel.y * Grid.y);

    VSOutput o;
    o.position = mul(ViewProj, float4(world, 1.0));
    o.worldPos = world;
    o.normal = float3(0.0, 1.0, 0.0);  // the fragment shader reads the real one from the heightmap
    o.uv = texel * Grid.z;
    o.color = 1.0;
    o.emissive = 0.0;
    o.surface = float4(0.0, 0.9, 1.0, 1.0);
    o.flags = 0.0;
    o.variation = 0.0;
    o.wet = 0.0;
    return o;
}
