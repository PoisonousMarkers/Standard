// Particle shading: texture (or a soft round dot) times the particle colour, optional
// ambient / sun / point-light tint, soft fade into the scene depth, analytic fog.
// Output colour is premultiplied: additive particles are blended with ONE/ONE, alpha and
// premultiplied ones with ONE/ONE_MINUS_SRC_ALPHA. Output alpha is the coverage: the
// target's alpha is multiplied by 1 - coverage, and the volumetric fog composite
// (taa.frag) fogs that share of the pixel at the depth behind and leaves the rest to the
// particle, which has fogged itself at its own depth.
#include "frame.hlsli"

SD_TEXTURE2D(ParticleTex, 0);
SD_TEXTURE2D(SceneDepth, 1);

cbuffer ParticleFS : register(b1, space3) {
    float4 Params; // x blend (0 additive, 1 alpha, 2 premultiplied), y soft distance (m), z lit 0..1, w has texture
    float4 Params2; // x flipbook columns, y rows, z 1 = blend frames, w roundness 0..1
};

struct PSInput {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 local : TEXCOORD1;
    float4 color : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
    float4 frames : TEXCOORD4;
    float3 inFrame : TEXCOORD5;
    float2 seen : TEXCOORD6;
};

float3 lighting(float3 worldPos, float2 seen) {
    // Particles have no normal: wrap the light half way round (a sprite seen in a volume). A round
    // one is a ball of it: brighter towards the sun and the sky, darker on the other side.
    float3 n = mul(float3(seen, sqrt(saturate(1.0 - dot(seen, seen)))), (float3x3)View); // view to world
    float3 light = Ambient.rgb * lerp(1.0, 0.8 + 0.3 * n.y, Params2.w);
    if (SunDirection.w > 0.5) light += SunColor.rgb * INV_PI * lerp(0.5, saturate(0.4 + 0.5 * dot(n, SunDirection.xyz)), Params2.w);
    int count = (int)FogParams.w;
    [loop] for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
        if (i >= count) break;
        Light l = Lights[i];
        float3 toLight = l.positionRadius.xyz - worldPos;
        float dist = length(toLight);
        if (dist >= l.positionRadius.w) continue;
        float atten = lightFalloff(dist, l.positionRadius.w, Ambient.w) * spotFactor(l, toLight / max(dist, 1e-4));
        light += l.colorIntensity.rgb * l.colorIntensity.a * atten * 0.5;
    }
    return light;
}

float4 main(PSInput input) : SV_Target0 {
    float4 tex;
    float2 dx = ddx(input.inFrame.xy), dy = ddy(input.inFrame.xy);
    if (Params.w > 0.5 && Params2.z > 0.5) {
        // Half a texel of the mip in use stays between the sample and the edge, so the frames next to
        // this one never show.
        float2 edge = min(0.5 * max(abs(dx), abs(dy)), 0.5);
        float2 at = clamp(input.inFrame.xy, edge, 1.0 - edge), size = 1.0 / Params2.xy;
        float2 gx = dx * size, gy = dy * size;
        tex = lerp(ParticleTex.SampleGrad(ParticleTexSampler, (at + round(input.frames.xy)) * size, gx, gy),
                   ParticleTex.SampleGrad(ParticleTexSampler, (at + round(input.frames.zw)) * size, gx, gy), input.inFrame.z);
    } else if (Params.w > 0.5) {
        tex = ParticleTex.Sample(ParticleTexSampler, input.uv);
    } else {
        // Soft round dot.
        float r2 = dot(input.local, input.local);
        float a = saturate(1.0 - r2);
        tex = float4(1.0, 1.0, 1.0, a * a);
    }
    float3 tint = Params.z > 0.0 ? lerp(float3(1.0, 1.0, 1.0), lighting(input.worldPos, input.seen), Params.z) : float3(1.0, 1.0, 1.0);

    // Soft particles: fade out where the particle comes close to the surface behind it.
    float fade = 1.0;
    if (Params.y > 0.0) {
        float2 screenUv = input.position.xy * RenderSize.zw;
        float sceneZ = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, screenUv, 0).r);
        float particleZ = linearDepth(input.position.z);
        fade = saturate((sceneZ - particleZ) / Params.y);
    }

    // Fog between the camera and the particle (analytic, also when the fog is volumetric).
    float fogT = 1.0;
    if (FogParams.z > 0.5) {
        float dist = length(CameraPos.xyz - input.worldPos);
        fogT = exp(-FogColor.w * max(dist - FogParams.x, 0.0));
    }

    float alpha = input.color.a * tex.a * fade;
    if (Params.x > 0.5) alpha = saturate(alpha); // a colour's alpha over 1 makes a thin picture thicker, not brighter
    float3 premul;
    if (Params.x > 1.5) premul = input.color.rgb * tex.rgb * (input.color.a * fade); // texture rgb carries its alpha
    else premul = input.color.rgb * tex.rgb * alpha;
    premul *= tint;

    // Additive: light only, faded by fog.
    if (Params.x < 0.5) return float4(max(premul * fogT, 0.0), saturate(alpha));
    premul = premul * fogT + FogColor.rgb * ((1.0 - fogT) * alpha);
    return float4(max(premul, 0.0), saturate(alpha));
}
