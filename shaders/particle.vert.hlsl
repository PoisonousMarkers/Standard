// Particle quads: six vertices per instance, built from the particle buffer (no vertex
// buffers). Billboards face the camera and turn by the particle's rotation; stretched
// particles lie along their velocity as seen from the camera (sparks, rain); upright ones
// stand on end and only turn sideways to it (splashes), level ones lie flat (rings on water).
//
// The light is gathered here, once per corner: smoke is soft, and a corner costs nothing next to
// the many pixels under it. The fragment shader only shares it out over the picture.
#define SD_TEXTURE_SPACE space0
#define SD_FRAME_REGISTER register(b1, space1)
#include "frame.hlsli"

SD_TEXTURECUBEARRAY(ShadowMaps, 0);
SD_TEXTURE2DARRAY(SunShadow, 1);
#include "sun.hlsli"
#include "weather.hlsli"
#include "haze.hlsli"
SD_TEXTURE2D(SkyMap, 2);
SD_TEXTURE3D(RoomLight, 3);
#include "skymap.hlsli"
#include "rooms.hlsli"

struct Particle {
    float4 positionSize;     // world centre, size (m)
    float4 color;            // linear rgb (HDR), alpha
    float4 velocityRotation; // world velocity (m/s), rotation (rad)
    float4 frame;            // x flipbook frame, y the next one, z how far towards it, w 1 = flipped left to right
};

StructuredBuffer<Particle> Particles : register(t4, space0);

cbuffer ParticleVS : register(b0, space1) {
    float4 CameraRight;    // xyz, w = mode (0 billboard, 1 stretched, 2 upright, 3 level)
    float4 CameraUp;       // xyz, w = stretch (seconds of motion)
    float4 First;          // x first instance of this draw, y 1 = lit
    float4 Flipbook;       // x columns, y rows, zw the point of the quad that sits on the particle (-1..1)
};

struct VSOutput {
    float4 position : SV_Position;
    float4 color : TEXCOORD0;
    float4 frames : TEXCOORD1;   // column and row of the frame, and of the one it fades into
    float4 inFrame : TEXCOORD2;  // place in the frame 0..1, how far it has faded into the next, metres from the camera
    float4 sky : TEXCOORD3;      // light from the sky and the lamps; w how much of it the fog lets through
    float3 sun : TEXCOORD4;      // light from the sun, shadows and clouds taken off
    nointerpolation float3 sunWay : TEXCOORD5; // towards the sun: x right and y up in the picture, z out of it
    nointerpolation float3 upWay : TEXCOORD6;  // the same for straight up
    float3 haze : TEXCOORD7;     // the colour of the fog in that direction
};

float2 frameCell(float frame, float cols, float rows) {
    frame = fmod(max(frame, 0.0), cols * rows);
    return float2(fmod(frame, cols), floor(frame / cols));
}

// Share of the sun that reaches the cloud of smoke round a point: a few samples through its depth, so that
// it goes into a shadow softly instead of all at once.
float sunThrough(float3 p, float size) {
    float lit = 0.0;
    [unroll] for (int i = 0; i < 6; ++i) {
        float3 off = float3(kPoisson16[i], kPoisson16[i + 6].x);
        lit += sampleSunShadow(p + off * (0.45 * size), 0.0, 0.0, 1);
    }
    return lit / 6.0 * cloudShadow(p);
}

float3 lamps(float3 p) {
    float3 light = 0.0;
    int count = (int)FogParams.w;
    [loop] for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
        if (i >= count) break;
        Light l = Lights[i];
        float3 toLight = l.positionRadius.xyz - p;
        float dist = length(toLight);
        if (dist >= l.positionRadius.w) continue;
        float atten = lightFalloff(max(dist, 0.6), l.positionRadius.w, Ambient.w) * spotFactor(l, toLight / max(dist, 1e-4));
        light += l.colorIntensity.rgb * l.colorIntensity.a * atten;
    }
    return light * 0.5;
}

VSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID) {
    Particle p = Particles[(uint)First.x + instanceId];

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
        float3 across = cross(axisY, CameraPos.xyz - center);
        float len = length(across);
        axisX = len > 1e-4 ? across / len : CameraRight.xyz;
    } else if (CameraRight.w > 0.5) {
        // Stretched: the long axis is the velocity projected onto the view plane.
        float3 toCamera = normalize(CameraPos.xyz - center);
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
    if (Flipbook.w < 0.0 && c.y < 0.0) c.y = -1.35; // room under its foot for the bow of the near side (particle.frag)
    float3 world = center + axisX * ((c.x - Flipbook.z) * extent.x) + axisY * ((c.y - Flipbook.w) * extent.y);

    // Flipbook: frames left to right, top to bottom.
    float cols = max(Flipbook.x, 1.0), rows = max(Flipbook.y, 1.0);
    float flip = p.frame.w > 0.5 ? -1.0 : 1.0;

    VSOutput o;
    o.position = mul(ViewProj, float4(world, 1.0));
    if (Flipbook.w < 0.0) { // stands on its foot: the near side of that is in front of the water or ground there
        float3 nearer = CameraPos.xyz - world;
        float4 closer = mul(ViewProj, float4(world + nearer * min(0.7 * p.positionSize.w / max(length(nearer), 1e-3), 0.5), 1.0));
        o.position.z = closer.z / closer.w * o.position.w;
    }
    o.color = p.color;
    o.frames = float4(frameCell(p.frame.x, cols, rows), frameCell(p.frame.y, cols, rows));
    o.inFrame = float4(flip * c.x * 0.5 + 0.5, 0.5 - c.y * 0.5, p.frame.z, length(CameraPos.xyz - world));
    o.sky = float4(1.0, 1.0, 1.0, 1.0);
    float3 ray = world - CameraPos.xyz;
    float metres = max(length(ray), 1e-3);
    if (FogParams.z > 1.5) o.sky.w = hazeLeft(CameraPos.xyz, ray / metres, metres);
    else if (FogParams.z > 0.5) o.sky.w = exp(-FogColor.w * max(metres - FogParams.x, 0.0));
    o.haze = SkyLight.y > 0.5 ? SKY_HAZE(ray / metres) : FogColor.rgb;
    o.sun = 0.0;
    float3 axisZ = cross(axisX, axisY);
    if (dot(axisZ, CameraPos.xyz - center) < 0.0) axisZ = -axisZ;
    o.sunWay = float3(flip * dot(axisX, SunDirection.xyz), dot(axisY, SunDirection.xyz), dot(axisZ, SunDirection.xyz));
    o.upWay = float3(flip * axisX.y, axisY.y, axisZ.y);
    if (First.y > 0.5) {
        float3 inside = lerp(center, world, 0.7);
        float3 ambient = Ambient.rgb;
        if (SkyLight.x > 0.0) ambient = lerp(ambient, SkyMap.SampleLevel(SkyMapSampler, float2(0.5, 0.5), SkyMapParams.y).rgb, SkyLight.x);
        if (RoomParams.x > 0.0) {
            RoomDay day = roomDay(inside);
            ambient *= lerp(1.0, day.amount, day.inside);
        }
        o.sky.rgb = ambient + lamps(inside);
        if (SunDirection.w > 0.5) o.sun = SunColor.rgb * (INV_PI * sunThrough(inside, p.positionSize.w));
    }
    return o;
}
