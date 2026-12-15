// Grass: one tuft mesh drawn many times from an instance buffer. Tufts sway in the wind
// (more toward the tip), turn darker toward the ground and shrink away at the cull
// distance, so nothing pops. Outputs what mesh.frag.hlsl reads (FOLIAGE variants).
#include "common.hlsli"

struct GrassInstance {
    float4 positionScale;  // xyz position of the root in terrain space, w scale
    float4 params;         // x rotation (rad), y random 0..1
};

StructuredBuffer<GrassInstance> Instances : register(t0, space0);

cbuffer FoliageVS : register(b0, space1) {
    float4x4 ViewProj;
    float4 Camera;   // xyz position, w time (s)
    float4 Fade;     // x cull distance, y fade start, z wind strength, w first instance
    float4 Tint;     // rgb linear colour, a colour variation
    float4 Wind;     // xy direction (xz), z speed, w roughness
    float4 Origin;   // xyz world position of the terrain's corner
};

struct VSInput {
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;       // y = height along the blade (0 root .. 1 tip)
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
    GrassInstance inst = Instances[(uint)Fade.w + input.instanceId];
    float3 root = Origin.xyz + inst.positionScale.xyz;
    float dist = length(root - Camera.xyz);
    float fade = saturate((Fade.x - dist) / max(Fade.x - Fade.y, 1e-3));
    float scale = inst.positionScale.w * fade;

    float sn = sin(inst.params.x), cs = cos(inst.params.x);
    float3 local = float3(input.position.x * cs + input.position.z * sn, input.position.y,
                          -input.position.x * sn + input.position.z * cs) * scale;
    float3 n = float3(input.normal.x * cs + input.normal.z * sn, input.normal.y, -input.normal.x * sn + input.normal.z * cs);

    // Wind: a slow gust travelling across the field plus a faster flutter per tuft.
    float bend = input.uv.y * input.uv.y * Fade.z * scale;
    float phase = dot(root.xz, Wind.xy) * 0.35 + Camera.w * Wind.z;
    float gust = sin(phase) * 0.6 + sin(phase * 2.7 + inst.params.y * 6.28) * 0.25 + 0.35;
    float3 world = root + local;
    world.xz += Wind.xy * gust * bend * 0.35;
    world.y -= abs(gust) * bend * 0.08;

    VSOutput o;
    o.position = mul(ViewProj, float4(world, 1.0));
    o.worldPos = world;
    o.normal = normalize(float3(n.x * 0.35, 1.0, n.z * 0.35));  // mostly up: soft, even lighting
    o.uv = input.uv;
    float shade = lerp(0.45, 1.0, input.uv.y) * (1.0 - Tint.a * inst.params.y);
    o.color = float4(Tint.rgb * shade, 1.0);
    o.emissive = 0.0;
    o.surface = float4(0.0, Wind.w, 1.0, 1.0);
    o.flags = 0.0;
    o.variation = 0.0;
    o.wet = 0.0;
    return o;
}
