// tests/test_gpu_descriptors.cpp: one cell of a 64 x 64 picture, and a number out of a buffer.
StructuredBuffer<float4> Numbers : register(t0, space0);

cbuffer CellVS : register(b0, space1) {
    uint Cell;
};

struct VSOutput {
    float4 position : SV_Position;
    nointerpolation float number : TEXCOORD0;
};

VSOutput main(uint vertexId : SV_VertexID) {
    float2 cell = float2(Cell % 64u, Cell / 64u) + float2(vertexId & 1u, vertexId >> 1u);
    VSOutput o;
    o.position = float4(cell.x / 32.0 - 1.0, 1.0 - cell.y / 32.0, 0.0, 1.0);
    o.number = Numbers[Cell % 256u].x;
    return o;
}
