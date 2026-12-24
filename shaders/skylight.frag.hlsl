// The light of the whole sky, and of the ground under it, on a surface facing each way (divided by pi):
// becomes the last mip of the sky map (skymap.hlsli).
#include "frame.hlsli"
#include "post.hlsli"
SD_TEXTURE2D(SkyMap, 0);
#include "skymap.hlsli"

static const int kLooks = 96;

// Directions spread evenly over the sphere (a Fibonacci spiral).
float3 look(int i) {
    float y = 1.0 - (2.0 * i + 1.0) / kLooks;
    float a = i * 2.39996323, r = sqrt(1.0 - y * y);
    return float3(cos(a) * r, y, sin(a) * r);
}

float4 main(PSInput input) : SV_Target0 {
    float3 n = skyMapDirection(input.uv);
    float lod = max(SkyMapParams.y - 3.0, 0.0);
    float3 up = 0.0, facing = 0.0;
    float upWeight = 0.0, below = 0.0, weight = 0.0;
    [loop] for (int i = 0; i < kLooks; ++i) {
        float3 d = look(i);
        float w = max(dot(d, n), 0.0);
        weight += w;
        if (d.y <= 0.0) { below += w; continue; }
        float3 sky = SkyMap.SampleLevel(SkyMapSampler, skyMapUv(d), lod).rgb;
        up += sky * d.y;
        upWeight += d.y;
        facing += sky * w;
    }
    float3 ground = GroundColor.rgb * (up / upWeight + SunColor.rgb * INV_PI * saturate(SunDirection.y) * 0.5);
    return float4((facing + ground * below) / weight, 1.0);
}
