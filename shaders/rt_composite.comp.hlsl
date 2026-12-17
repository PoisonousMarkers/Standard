// Puts the surface colours back into the traced light, over the sky already in the target, and
// writes the guide images Ray Reconstruction wants next to the noisy picture.
#include "rt.hlsli"

[RootSignature(RT_ROOT)]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID) {
    if (any(id >= (uint2)RenderSize.xy)) return;
    const bool guides = Params[0].x > 0.5;
    RWTexture2D<float4> outColor = outTex(0);
    RWTexture2D<float4> outDiffuse = outTex(1), outSpecular = outTex(2), outNormal = outTex(3), outDistance = outTex(4);
    float depth = inTex(0)[id].r;
    if (depth >= 1.0) {
        if (guides) {  // what the integration guide recommends for the sky
            outDiffuse[id] = float4(0.5, 0.5, 0.5, 0.0);
            outSpecular[id] = 0.0;
            outNormal[id] = 0.0;
            outDistance[id] = 65504.0;
        }
        return;
    }
    float4 gNormal = inTex(1)[id];
    float4 gAlbedo = inTex(2)[id];
    float4 gEmissive = inTex(3)[id];
    float3 P = worldFromDepth((id + 0.5) * RenderSize.zw, depth, InvViewProj);
    float3 toCamera = CameraPos.xyz - P;
    float dist = length(toCamera);
    float3 v = toCamera / max(dist, 1e-4);
    float3 n = decodeNormal(gNormal.xy);
    float facing = dot(n, v);
    if (facing < 0.02) n = normalize(n + v * (0.02 - facing));
    Surface s = makeSurface(gAlbedo.rgb, gNormal.w, gNormal.z, max(dot(n, v), 1e-4));
    const bool unlit = gEmissive.a > 0.5;
    if (isGlass(gEmissive.a)) {  // what it reflects and what is seen through it, both in the specular part
        s.diffuse = 0.0;
        s.specAlbedo = 1.0;
    }
    float3 color = gEmissive.rgb;
    if (!unlit) color += inTex(6)[id].rgb * s.diffuse + inTex(7)[id].rgb * s.specAlbedo;
    if (FogParams.z > 0.5 && FogParams.z < 1.5) {  // the analytic fog of mesh.frag.hlsl
        float t = exp(-FogColor.w * max(dist - FogParams.x, 0.0));
        color = color * t + FogColor.rgb * (1.0 - t);
    }
    outColor[id] = float4(clamp(color, 0.0, 65000.0), 1.0);
    if (guides) {
        outDiffuse[id] = float4(unlit ? 0.5 : s.diffuse, 0.0);
        outSpecular[id] = float4(unlit ? 0.0 : min(s.specAlbedo, 1.0), 0.0);
        outNormal[id] = float4(n, s.roughness);
        outDistance[id] = inTex(7)[id].a;
    }
}
