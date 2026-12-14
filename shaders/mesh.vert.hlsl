// Mesh vertex shader. mesh_skinned.vert.hlsl compiles this file again with SD_SKINNED
// defined, for meshes deformed by a skeleton.
#include "common.hlsli"

struct Instance {
    float4x4 model;
    float4x4 normalMatrix;
    float4 color;     // linear rgb + alpha
    float4 emissive;  // linear rgb * intensity, w = 1 for unlit
    float4 surface;   // metallic, roughness, normalScale, occlusionStrength
    float4 flags;     // has normal / metal-rough / occlusion / emissive map
    float4 variation; // anti-tiling, macro variation, detail scale, detail strength
    float4 wet;       // wetness, puddles, puddle scale
};

StructuredBuffer<Instance> Instances : register(t0, space0);

#ifdef SD_SKINNED
// Skin matrices (joint * inverse bind, model space) of every skinned draw of the frame.
struct JointMatrix {
    float4x4 m;
};
StructuredBuffer<JointMatrix> Joints : register(t1, space0);
#endif

cbuffer FrameVS : register(b0, space1) {
    float4x4 ViewProj;
    uint4 Batch; // x = first instance of this draw in Instances, y = its first matrix in Joints (skinned)
};

struct VSInput {
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
#ifdef SD_SKINNED
    uint4 joints : TEXCOORD3;   // indices into this draw's skin matrices
    float4 weights : TEXCOORD4; // sum to 1
#endif
    uint instanceId : SV_InstanceID;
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
    Instance inst = Instances[Batch.x + input.instanceId];
#ifdef SD_SKINNED
    float4x4 skin = Joints[Batch.y + input.joints.x].m * input.weights.x +
                    Joints[Batch.y + input.joints.y].m * input.weights.y +
                    Joints[Batch.y + input.joints.z].m * input.weights.z +
                    Joints[Batch.y + input.joints.w].m * input.weights.w;
    float3 localPosition = mul(skin, float4(input.position, 1.0)).xyz;
    float3 localNormal = mul((float3x3)skin, input.normal);
#else
    float3 localPosition = input.position;
    float3 localNormal = input.normal;
#endif
    float4 world = mul(inst.model, float4(localPosition, 1.0));

    VSOutput o;
    o.position = mul(ViewProj, world);
    o.worldPos = world.xyz;
    o.normal = mul((float3x3)inst.normalMatrix, localNormal);
    o.uv = input.uv;
    o.color = inst.color;
    o.emissive = inst.emissive;
    o.surface = inst.surface;
    o.flags = inst.flags;
    o.variation = inst.variation;
    o.wet = inst.wet;
    return o;
}
