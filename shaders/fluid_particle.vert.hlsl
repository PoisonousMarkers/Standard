// Particle liquid: one camera-facing quad per particle, large enough for the sphere the
// fragment shaders cut out of it. Six vertices per instance, no vertex buffers.
struct VSOutput {
    float4 position : SV_Position;
    float2 local : TEXCOORD0;       // -1..1 across the quad
    float3 viewCentre : TEXCOORD1;  // the particle in view space
    float2 foamRadius : TEXCOORD2;  // x foam 0..1, y the sphere's radius (m)
};

// xyz world position; w holds two 16-bit numbers: foam (low) and size (high), see
// FluidParticle in engine/src/render/Liquid.h.
StructuredBuffer<float4> Particles : register(t0, space0);

cbuffer FluidVS : register(b0, space1) {
    float4x4 View;
    float4x4 Proj;
    float4 Params;  // x full sphere radius (m), y first particle of this liquid
};

VSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID) {
    float4 p = Particles[(uint)Params.y + instanceId];
    uint corner = vertexId < 3u ? vertexId : (vertexId == 3u ? 2u : (vertexId == 4u ? 1u : 3u));
    float2 c = float2((corner & 1u) != 0u ? 1.0 : -1.0, (corner & 2u) != 0u ? 1.0 : -1.0);
    float3 centre = mul(View, float4(p.xyz, 1.0)).xyz;

    VSOutput o;
    o.local = c;
    o.viewCentre = centre;
    uint bits = asuint(p.w);
    float radius = Params.x * ((float)(bits >> 16u) / 65535.0);
    o.foamRadius = float2((float)(bits & 0xffffu) / 65535.0, radius);
    o.position = mul(Proj, float4(centre + float3(c * radius, 0.0), 1.0));
    return o;
}
