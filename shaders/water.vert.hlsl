// Water volume surface: a grid of quads made from the vertex index (no vertex buffers),
// laid over the volume and lifted by the waves.
#define WATER_REGISTER register(b0, space1)
#include "water.hlsli"

struct VSOutput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
};

VSOutput main(uint id : SV_VertexID) {
    uint n = (uint)WaterTurn.z;
    uint quad = id / 6u;
    uint k = id % 6u;
    // Two triangles: (0,1,2) (2,1,3) of the corners (0,0) (1,0) (0,1) (1,1).
    uint corner = k < 3u ? k : (k == 3u ? 2u : (k == 4u ? 1u : 3u));
    float2 g = float2((float)(quad % n + (corner & 1u)), (float)(quad / n + (corner >> 1u)));
    float2 local = (g / (float)n * 2.0 - 1.0) * WaterShape.xy;
    float2 xz = waterWorld(local);
    float cell = 2.0 * max(WaterShape.x, WaterShape.y) / (float)n;
    float2 slope;
    float height = waterWaves(xz, cell * 3.0, slope);

    VSOutput o;
    o.worldPos = float3(xz.x, WaterCentre.y + height, xz.y);
    o.position = mul(WaterViewProj, float4(o.worldPos, 1.0));
    return o;
}
