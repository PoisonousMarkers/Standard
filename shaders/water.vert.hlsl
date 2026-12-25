// Water volume surface: a grid of quads made from the vertex index (no vertex buffers),
// laid over the volume and lifted by the waves. On large water its lines are close together
// around the camera and spread out with distance: engine/src/render/WaterGrid.h has the maths.
#define SD_TEXTURE_SPACE space0
#define WATER_REGISTER register(b0, space1)
#include "common.hlsli"
#include "water.hlsli"
SD_TEXTURE2DARRAY(SeaTiles, 0);
SD_TEXTURE2D(SeaBed, 1);
#include "sea.hlsli"

struct VSOutput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
};

// The volume's own coordinates of a grid point, and the width of the cells there.
float2 gridPoint(float2 g, float2 n, out float cell) {
    if (WaterGridCell.x <= 0.0) {
        cell = 2.0 * max(WaterShape.x, WaterShape.y) / n.x;
        return (g / n * 2.0 - 1.0) * WaterShape.xy;
    }
    float2 k = g - WaterGrid.zw;
    float2 outer = exp(max(abs(k) - WaterGridCell.y, 0.0) * WaterGridCell.z);
    float2 reach = (min(abs(k), WaterGridCell.y) + (outer - 1.0) / WaterGridCell.z) * WaterGridCell.x;
    cell = WaterGridCell.x * max(outer.x, outer.y);
    return clamp(WaterGrid.xy + sign(k) * reach, -WaterShape.xy, WaterShape.xy);
}

VSOutput main(uint id : SV_VertexID) {
    uint n = (uint)WaterTurn.z; // cells along x
    uint quad = id / 6u;
    uint k = id % 6u;
    // Two triangles: (0,1,2) (2,1,3) of the corners (0,0) (1,0) (0,1) (1,1).
    uint corner = k < 3u ? k : (k == 3u ? 2u : (k == 4u ? 1u : 3u));
    float2 g = float2((float)(quad % n + (corner & 1u)), (float)(quad / n + (corner >> 1u)));
    float cell;
    float2 xz = waterWorld(gridPoint(g, float2(WaterTurn.z, WaterFlow.z), cell));
    float2 slope;
    float height = waterWaves(xz, cell * 3.0, slope);
    if (SeaWind.z > 0.0) {
        float2 shallows = seaShallows(WaterCentre.y - seaGround(xz));
        float lod = max(log2(cell * 2.0 * 128.0 / kSeaTile.x), 0.0);
        float wind = SeaTiles.SampleLevel(SeaTilesSampler, float3(xz / kSeaTile.x, 0.0), lod).a * kSeaRange * SeaWind.w;
        height = height * shallows.x + wind * shallows.x * waterEdge(waterLocal(xz));
    }

    VSOutput o;
    o.worldPos = float3(xz.x, WaterCentre.y + height, xz.y);
    o.position = mul(WaterViewProj, float4(o.worldPos, 1.0));
    return o;
}
