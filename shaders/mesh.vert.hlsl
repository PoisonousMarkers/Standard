#include "common.hlsli"

struct Instance {
    float4x4 model;
    float4x4 normalMatrix;
    float4 color;     // linear rgb + alpha
    float4 emissive;  // linear rgb, w = 1 for unlit
};

StructuredBuffer<Instance> Instances : register(t0, space0);

cbuffer FrameVS : register(b0, space1) {
    float4x4 ViewProj;
    uint4 Batch; // x = first instance of this draw in Instances
};

struct VSInput {
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    uint instanceId : SV_InstanceID;
};

struct VSOutput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float4 color : TEXCOORD3;
    float4 emissive : TEXCOORD4;
};

VSOutput main(VSInput input) {
    Instance inst = Instances[Batch.x + input.instanceId];
    float4 world = mul(inst.model, float4(input.position, 1.0));

    VSOutput o;
    o.position = mul(ViewProj, world);
    o.worldPos = world.xyz;
    o.normal = mul((float3x3)inst.normalMatrix, input.normal);
    o.uv = input.uv;
    o.color = inst.color;
    o.emissive = inst.emissive;
    return o;
}
