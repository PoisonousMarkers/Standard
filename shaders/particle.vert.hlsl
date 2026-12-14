// Particle quads: six vertices per instance, built from the particle buffer (no vertex
// buffers). Billboards face the camera and turn by the particle's rotation; stretched
// particles lie along their velocity as seen from the camera (sparks, rain).
#include "common.hlsli"

struct Particle {
    float4 positionSize;     // world centre, size (m)
    float4 color;            // linear rgb (HDR), alpha
    float4 velocityRotation; // world velocity (m/s), rotation (rad)
    float4 frame;            // x flipbook frame
};

StructuredBuffer<Particle> Particles : register(t0, space0);

cbuffer ParticleVS : register(b0, space1) {
    float4x4 ViewProj;
    float4 CameraRight;    // xyz, w = mode (0 billboard, 1 stretched)
    float4 CameraUp;       // xyz, w = stretch (seconds of motion)
    float4 CameraPosition; // xyz, w = first instance of this draw
    float4 Flipbook;       // x columns, y rows
};

struct VSOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;       // into the texture (flipbook frame)
    float2 local : TEXCOORD1;    // -1..1 across the quad
    float4 color : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};

VSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID) {
    Particle p = Particles[(uint)CameraPosition.w + instanceId];

    // Two triangles: (0,1,2) (2,1,3) of the corners (-1,-1) (1,-1) (-1,1) (1,1).
    uint corner = vertexId < 3u ? vertexId : (vertexId == 3u ? 2u : (vertexId == 4u ? 1u : 3u));
    float2 c = float2((corner & 1u) != 0u ? 1.0 : -1.0, (corner & 2u) != 0u ? 1.0 : -1.0);

    float3 center = p.positionSize.xyz;
    float halfSize = p.positionSize.w * 0.5;
    float3 axisX, axisY;
    float2 extent = float2(halfSize, halfSize);
    if (CameraRight.w > 0.5) {
        // Stretched: the long axis is the velocity projected onto the view plane.
        float3 toCamera = normalize(CameraPosition.xyz - center);
        float3 v = p.velocityRotation.xyz;
        float3 along = v - toCamera * dot(v, toCamera);
        float len = length(along);
        if (len > 1e-4) {
            axisY = along / len;
            axisX = normalize(cross(axisY, toCamera));
            extent.y = halfSize + 0.5 * len * CameraUp.w;
        } else {
            axisX = CameraRight.xyz;
            axisY = CameraUp.xyz;
        }
    } else {
        float s = sin(p.velocityRotation.w), co = cos(p.velocityRotation.w);
        axisX = CameraRight.xyz * co + CameraUp.xyz * s;
        axisY = CameraUp.xyz * co - CameraRight.xyz * s;
    }
    float3 world = center + axisX * (c.x * extent.x) + axisY * (c.y * extent.y);

    // Flipbook: frames left to right, top to bottom.
    float cols = max(Flipbook.x, 1.0), rows = max(Flipbook.y, 1.0);
    float frame = fmod(max(p.frame.x, 0.0), cols * rows);
    float col = fmod(frame, cols);
    float row = floor(frame / cols);
    float2 uv01 = float2(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5);

    VSOutput o;
    o.position = mul(ViewProj, float4(world, 1.0));
    o.uv = (uv01 + float2(col, row)) / float2(cols, rows);
    o.local = c;
    o.color = p.color;
    o.worldPos = world;
    return o;
}
