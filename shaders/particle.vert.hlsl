// Particle quads: six vertices per instance, built from the particle buffer (no vertex
// buffers). Billboards face the camera and turn by the particle's rotation; stretched
// particles lie along their velocity as seen from the camera (sparks, rain); upright ones
// stand on end and only turn sideways to it (splashes), level ones lie flat (rings on water).
#include "common.hlsli"

struct Particle {
    float4 positionSize;     // world centre, size (m)
    float4 color;            // linear rgb (HDR), alpha
    float4 velocityRotation; // world velocity (m/s), rotation (rad)
    float4 frame;            // x flipbook frame, y the next one, z how far towards it, w 1 = flipped left to right
};

StructuredBuffer<Particle> Particles : register(t0, space0);

cbuffer ParticleVS : register(b0, space1) {
    float4x4 ViewProj;
    float4 CameraRight;    // xyz, w = mode (0 billboard, 1 stretched, 2 upright, 3 level)
    float4 CameraUp;       // xyz, w = stretch (seconds of motion)
    float4 CameraPosition; // xyz, w = first instance of this draw
    float4 Flipbook;       // x columns, y rows, zw the point of the quad that sits on the particle (-1..1)
};

struct VSOutput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;       // into the texture (flipbook frame)
    float2 local : TEXCOORD1;    // -1..1 across the quad
    float4 color : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
    float4 frames : TEXCOORD4;   // column and row of the frame, and of the one it fades into
    float3 inFrame : TEXCOORD5;  // place in the frame 0..1, and how far it has faded into the next
    float2 seen : TEXCOORD6;     // -1..1 to the right and up as the camera sees it, however the quad is turned
};

float2 frameCell(float frame, float cols, float rows) {
    frame = fmod(max(frame, 0.0), cols * rows);
    return float2(fmod(frame, cols), floor(frame / cols));
}

VSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID) {
    Particle p = Particles[(uint)CameraPosition.w + instanceId];

    // Two triangles: (0,1,2) (2,1,3) of the corners (-1,-1) (1,-1) (-1,1) (1,1).
    uint corner = vertexId < 3u ? vertexId : (vertexId == 3u ? 2u : (vertexId == 4u ? 1u : 3u));
    float2 c = float2((corner & 1u) != 0u ? 1.0 : -1.0, (corner & 2u) != 0u ? 1.0 : -1.0);

    float3 center = p.positionSize.xyz;
    float halfSize = p.positionSize.w * 0.5;
    float3 axisX, axisY;
    float2 extent = float2(halfSize, halfSize);
    if (CameraRight.w > 2.5) {
        float s = sin(p.velocityRotation.w), co = cos(p.velocityRotation.w);
        axisX = float3(co, 0.0, s);
        axisY = float3(-s, 0.0, co);
    } else if (CameraRight.w > 1.5) {
        axisY = float3(0.0, 1.0, 0.0);
        float3 across = cross(axisY, CameraPosition.xyz - center);
        float len = length(across);
        axisX = len > 1e-4 ? across / len : CameraRight.xyz;
    } else if (CameraRight.w > 0.5) {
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
    float3 world = center + axisX * ((c.x - Flipbook.z) * extent.x) + axisY * ((c.y - Flipbook.w) * extent.y);

    // Flipbook: frames left to right, top to bottom.
    float cols = max(Flipbook.x, 1.0), rows = max(Flipbook.y, 1.0);
    float2 cell = frameCell(p.frame.x, cols, rows);
    float2 uv01 = float2((p.frame.w > 0.5 ? -c.x : c.x) * 0.5 + 0.5, 0.5 - c.y * 0.5);

    VSOutput o;
    o.position = mul(ViewProj, float4(world, 1.0));
    o.uv = (uv01 + cell) / float2(cols, rows);
    o.local = c;
    o.color = p.color;
    o.worldPos = world;
    o.frames = float4(cell, frameCell(p.frame.y, cols, rows));
    o.inFrame = float3(uv01, p.frame.z);
    float3 away = axisX * c.x + axisY * c.y;
    o.seen = float2(dot(away, CameraRight.xyz), dot(away, CameraUp.xyz));
    return o;
}
