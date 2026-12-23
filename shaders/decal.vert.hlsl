// Decal boxes (render/RendererDecals.cpp): 36 vertices per instance, built from the decal
// buffer. Only the box is drawn here; the pixel shader finds the surface inside it.
#include "common.hlsli"

struct Decal {
    float4 centerStrength; // world middle, strength at the start (v0)
    float4 across;         // unit axis along u, half width (m)
    float4 along;          // unit axis along v, half length (m)
    float4 uv;             // u0, v0, u1, v1 in the atlas
    float4 shape;          // half depth (m), cut at the start and at the end (slope), strength at the end
};

StructuredBuffer<Decal> Decals : register(t0, space0);

cbuffer DecalVS : register(b0, space1) {
    float4x4 ViewProj;
    float4 First; // x first instance of this draw
};

struct VSOutput {
    float4 position : SV_Position;
    nointerpolation float4 centerStrength : TEXCOORD0;
    nointerpolation float4 across : TEXCOORD1;
    nointerpolation float4 along : TEXCOORD2;
    nointerpolation float4 uv : TEXCOORD3;
    nointerpolation float4 shape : TEXCOORD4;
};

VSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID) {
    Decal d = Decals[(uint)First.x + instanceId];

    // Six faces, two triangles each, anticlockwise from outside: the axis the face looks along and its side.
    uint face = vertexId / 6u, k = vertexId % 6u;
    float side = (face & 1u) != 0u ? 1.0 : -1.0;
    uint corner = k < 3u ? k : (k == 3u ? 2u : (k == 4u ? 1u : 3u)); // (0,1,2) (2,1,3)
    float a = (corner & 1u) != 0u ? 1.0 : -1.0, b = (corner & 2u) != 0u ? 1.0 : -1.0;
    a *= side;
    float3 c = face < 2u ? float3(side, a, b) : face < 4u ? float3(b, side, a) : float3(a, b, side);

    // A cut end reaches further on one side: the box holds all of it.
    float reach = c.y * (d.along.w + d.across.w * abs(c.y < 0.0 ? d.shape.y : d.shape.z));
    float3 normal = cross(d.across.xyz, d.along.xyz);
    float3 world = d.centerStrength.xyz + d.across.xyz * (c.x * d.across.w) + d.along.xyz * reach + normal * (c.z * d.shape.x);

    VSOutput o;
    o.position = mul(ViewProj, float4(world, 1.0));
    o.centerStrength = d.centerStrength;
    o.across = d.across;
    o.along = d.along;
    o.uv = d.uv;
    o.shape = d.shape;
    return o;
}
