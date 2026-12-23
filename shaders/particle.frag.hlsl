// Particle shading: a texture (or a soft round dot) times the particle colour, or smoke that was simulated
// and is lit here ("gas"), soft fade into the scene depth, fog at the particle's own depth.
// Output colour is premultiplied: additive particles are blended with ONE/ONE, alpha and
// premultiplied ones with ONE/ONE_MINUS_SRC_ALPHA. The volumetric fog lies on the picture already
// (fog_over.frag), so nothing is fogged a second time.
#include "frame.hlsli"

SD_TEXTURE2D(ParticleTex, 0);
SD_TEXTURE2D(SceneDepth, 1);
SD_TEXTURE2D(Fog, 2);

cbuffer ParticleFS : register(b1, space3) {
    float4 Params;  // x blend (0 additive, 1 alpha, 2 premultiplied), y soft distance (m), z lit 0..1, w has texture
    float4 Params2; // x flipbook columns, y rows, z 1 = blend frames, w roundness 0..1
    float4 Params3; // x 1 = gas, y how bright its heat shines, z how far up the picture its foot is (what stands on end)
};

struct PSInput {
    float4 position : SV_Position;
    float4 color : TEXCOORD0;
    float4 frames : TEXCOORD1;
    float4 inFrame : TEXCOORD2;
    float4 sky : TEXCOORD3;
    float3 sun : TEXCOORD4;
    nointerpolation float3 sunWay : TEXCOORD5;
    nointerpolation float3 upWay : TEXCOORD6;
    float3 haze : TEXCOORD7;
};

static const float3 kEmber = float3(1.0, 0.30, 0.115);  // heat that is nearly gone
static const float3 kFire = float3(1.0, 0.76, 0.50);    // and at its hottest: cream, never the amber of a weak point

// Light from a direction that comes out of the smoke towards the camera. x right, y up, z out of the picture.
float throughGas(float3 way, float side, float top, float a) {
    float mean = 1.0 - 0.45 * a;                          // thin smoke is lit through from both sides
    float x = saturate(mean + (way.x > 0.0 ? side : -side) * 1.1);
    float y = way.y > 0.0 ? top : 0.10 + 0.75 * (1.0 - top) * (1.0 - 0.6 * a);
    float z = way.z > 0.0 ? 0.55 + 0.35 * top : 1.7 * (1.0 - a) * (1.0 - a) + 0.12;  // behind it: only the thin edge glows
    float3 w = way * way;
    return w.x * x + w.y * y + w.z * z;
}

float4 picture(float4 inFrame, float4 frames) {
    if (Params.w < 0.5) {  // soft round dot
        float2 l = inFrame.xy * 2.0 - 1.0;
        float a = saturate(1.0 - dot(l, l));
        return float4(1.0, 1.0, 1.0, a * a);
    }
    float2 size = 1.0 / Params2.xy;
    float2 dx = ddx(inFrame.xy), dy = ddy(inFrame.xy), gx = dx * size, gy = dy * size;
    if (Params2.z < 0.5) return ParticleTex.SampleGrad(ParticleTexSampler, (inFrame.xy + round(frames.xy)) * size, gx, gy);
    // Half a texel of the mip in use stays between the sample and the edge, so the frames next to this one never show.
    float2 edge = min(0.5 * max(abs(dx), abs(dy)), 0.5);
    float2 at = clamp(inFrame.xy, edge, 1.0 - edge);
    float4 now = ParticleTex.SampleGrad(ParticleTexSampler, (at + round(frames.xy)) * size, gx, gy);
    if (inFrame.z <= 0.0) return now;
    return lerp(now, ParticleTex.SampleGrad(ParticleTexSampler, (at + round(frames.zw)) * size, gx, gy), inFrame.z);
}

float4 main(PSInput input) : SV_Target0 {
    // What stands on the ground or on water is round and the picture is flat: seen from above, the side towards
    // us stands lower, so its foot is a bow and not a straight cut. It thins out into what it stands on.
    float4 inFrame = input.inFrame;
    float foot = 1.0;
    if (Params3.z > 0.0) {
        float across = (inFrame.x - 0.5) / 0.34;
        float bow = (0.26 * saturate(input.upWay.z)) * step(0.3, input.upWay.y) * sqrt(saturate(1.0 - across * across));
        float up = 1.0 - Params3.z - inFrame.y; // over the foot
        inFrame.y -= bow * saturate(1.0 - up / 0.35);
        foot = smoothstep(-0.005, 0.055, 1.0 - Params3.z - inFrame.y);
        if (inFrame.y > 1.0) return 0.0;
    }
    float4 tex = picture(inFrame, input.frames);
    float2 screenUv = input.position.xy * RenderSize.zw;

    // Soft particles: fade out where the particle comes close to the surface behind it, and where it comes close to the eye.
    float fade = 1.0;
    if (Params.y > 0.0) {
        float sceneZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, screenUv, 0).r);
        float particleZ = linearDepth(input.position.z);
        fade = saturate((sceneZ - particleZ) / Params.y);
        fade *= fade * (3.0 - 2.0 * fade);
        if (Params.z > 0.0) fade *= saturate((particleZ - 0.25) / (0.4 + 1.5 * Params.y));
    }

    float3 light = float3(1.0, 1.0, 1.0), fire = 0.0;
    if (Params3.x > 0.5) {
        float side = tex.r * 2.0 - 1.0, top = tex.g;
        light = input.sky.rgb * (0.30 + 0.75 * throughGas(input.upWay, side, top, tex.a)) + input.sun * throughGas(input.sunWay, side, top, tex.a);
        fire = lerp(kEmber, kFire, tex.b) * (tex.b * tex.b * Params3.y);
        tex.rgb = 1.0;
        // What fades is eaten away from its thin places, instead of paling all over.
        float gone = max(0.4 * (1.0 - saturate(input.color.a)), 0.75 * (1.0 - foot));
        tex.a = saturate((tex.a - gone) / (1.0 - gone));
    } else if (Params.z > 0.0) {
        // No normal: the light is wrapped half way round (a sprite seen in a volume). A round one is a ball of it.
        float2 l = float2(input.inFrame.x * 2.0 - 1.0, 1.0 - input.inFrame.y * 2.0);
        float3 n = float3(l, sqrt(saturate(1.0 - dot(l, l))));
        light = input.sky.rgb * lerp(1.0, 0.8 + 0.3 * dot(n, input.upWay), Params2.w) + input.sun * lerp(0.5, saturate(0.4 + 0.5 * dot(n, input.sunWay)), Params2.w);
        light = lerp(float3(1.0, 1.0, 1.0), light, Params.z);
    }

    float alpha = input.color.a * tex.a * fade;
    if (Params.x > 0.5) alpha = saturate(alpha); // a colour's alpha over 1 makes a thin picture thicker, not brighter
    float3 premul;
    if (Params.x > 1.5) premul = input.color.rgb * tex.rgb * (input.color.a * fade); // texture rgb carries its alpha
    else premul = (input.color.rgb * tex.rgb * light + fire) * alpha;
    if (Params.x > 1.5) premul *= light;

    // Fog between the camera and the particle.
    float left = input.sky.w;
    if (Params.x < 0.5) return float4(max(premul * left, 0.0), saturate(alpha)); // light only
    float3 haze = input.haze;
    if (FogParams.z > 1.5) { // the colour that the fog has just there, lamps and shafts of light with it
        float4 fog = Fog.SampleLevel(FogSampler, screenUv, 0);
        haze = lerp(haze, fog.rgb / max(1.0 - fog.a, 0.02), saturate((1.0 - fog.a) * 12.0 - 0.2));
    }
    premul = premul * left + haze * ((1.0 - left) * alpha);
    return float4(max(premul, 0.0), saturate(alpha));
}
