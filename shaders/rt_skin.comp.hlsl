// Poses a skinned mesh into its own vertex buffer, which its acceleration structure is built
// from and ray hits are shaded with. The same maths as mesh.vert.hlsl with SD_SKINNED.
#include "rt.hlsli"

struct JointMatrix {
    float4x4 m;
};
StructuredBuffer<JointMatrix> Joints : register(t1);

[RootSignature(RT_ROOT)]
[numthreads(64, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
    const uint vertexCount = asuint(Params[0].x), firstJoint = asuint(Params[0].y);
    if (id >= vertexCount) return;
    ByteAddressBuffer vertices = ResourceDescriptorHeap[In[0].x];
    ByteAddressBuffer skin = ResourceDescriptorHeap[In[0].y];
    RWByteAddressBuffer result = ResourceDescriptorHeap[Out[0].x];
    float3 position = vertices.Load<float3>(id * 32);
    float3 normal = vertices.Load<float3>(id * 32 + 12);
    float2 uv = vertices.Load<float2>(id * 32 + 24);
    uint2 j = skin.Load2(id * 24);
    float4 w = skin.Load<float4>(id * 24 + 8);
    float4x4 m = Joints[firstJoint + (j.x & 0xffff)].m * w.x + Joints[firstJoint + (j.x >> 16)].m * w.y +
                 Joints[firstJoint + (j.y & 0xffff)].m * w.z + Joints[firstJoint + (j.y >> 16)].m * w.w;
    result.Store<float3>(id * 32, mul(m, float4(position, 1.0)).xyz);
    result.Store<float3>(id * 32 + 12, mul((float3x3)m, normal));
    result.Store<float2>(id * 32 + 24, uv);
}
