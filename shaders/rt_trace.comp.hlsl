// Path traced lighting of what the camera sees. The G-buffer is the first hit; from there
//   - one shadow ray per light that reaches the pixel (lights have a size: soft shadows),
//   - per sample, one path from the diffuse and one from the specular lobe, with a light
//     sampled at every hit.
// Output is split into diffuse and specular light with the surface's own colour divided out
// (rt_composite.comp.hlsl puts it back), so a denoiser doesn't smear textures.
#include "rt.hlsli"

// Must match GpuInstance in RayTracingD3D12.cpp.
struct RtInstance {
    float4 normalMatrix[3];  // rows
    float4 color;
    float4 emissive;         // w = 1 unlit
    float4 surface;          // metallic, roughness, index of refraction (0 = not glass), tint distance
    uint vertices, indices;                      // buffers (descriptor indices)
    uint albedoMap, metalRoughMap, emissiveMap;  // textures, ~0u = none
    uint pad0, pad1, pad2;
};
RaytracingAccelerationStructure Scene : register(t0);
StructuredBuffer<RtInstance> Instances : register(t1);

#define MASK_VISIBLE 1
#define MASK_SHADOW 2
#define MASK_GROUND 4  // the stand-in for a terrain
static const uint kNone = 0xffffffff;
static const float kFar = 65504.0;

#define SAMPLES ((uint)Params[0].x)
#define BOUNCES ((uint)Params[0].y)
#define PIXEL_CONE (Params[0].z)    // radians one pixel covers
#define SKY_ON (Params[0].w > 0.5)
#define MAX_RADIANCE (Params[1].x)  // per path; keeps fireflies out
#define FRAME ((uint)Params[1].y)

// How much light gets through. Glass lets it pass straight on, tinted and a little weaker for
// each surface it crosses: light bent together into caustics is not worth its noise here.
float3 transmittance(float3 origin, float3 dir, float tMax, float tMin = 0.0) {
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
    RayDesc ray = {origin, tMin, dir, tMax};
    q.TraceRayInline(Scene, RAY_FLAG_NONE, MASK_SHADOW, ray);
    float3 through = 1.0;
    while (q.Proceed()) {  // only stops at glass, everything else is opaque
        RtInstance inst = Instances[NonUniformResourceIndex(q.CandidateInstanceID())];
        through *= 0.86 * sqrt(inst.color.rgb);
    }
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 0.0 : through;
}

// Keeps rays off the surface they leave: the depth buffer and float precision both get worse
// with distance.
float3 offsetOrigin(float3 p, float3 n) { return p + n * (0.0015 + 0.0004 * length(p - CameraPos.xyz)); }

// Whether light from a direction gets to a point whose triangle faces n. On a round mesh the
// triangles near the edge of its own shadow already face away from a light that the smooth
// normals still see, which would draw that edge in steps: there the ray starts behind the
// mesh's own surface instead. curve = the radius of the smooth surface (mesh.frag.hlsl), 0 = flat.
float3 reaches(float3 origin, float3 d, float tMax, float3 n, float curve) {
    float s = dot(d, n);
    if (s > 0.0) return transmittance(origin, d, tMax);
    if (curve <= 0.0 || s < -0.17) return 0.0;
    float skip = curve * (0.35 - 2.0 * s);
    if (skip >= tMax) return 1.0;
    return transmittance(offsetOrigin(offsetOrigin(origin, -n), -n), d, tMax, skip);
}

// --- Direct light ---
struct Incoming {
    float3 radiance;  // at the surface, before shadows
    float3 l;
    float size;       // the emitter's angular size, widens highlights
};
bool lightAt(int i, float3 P, out Incoming o) {
    o = (Incoming)0;
    Light light = Lights[i];
    float3 toLight = light.positionRadius.xyz - P;
    float dist = length(toLight);
    if (dist >= light.positionRadius.w) return false;
    o.l = toLight / max(dist, 1e-4);
    float atten = lightFalloff(dist, light.positionRadius.w, Ambient.w) * spotFactor(light, o.l);
    o.radiance = light.colorIntensity.rgb * light.colorIntensity.a * PI * atten;
    o.size = light.params.w / (2.0 * max(dist, 0.05));
    return atten > 0.0;
}
Incoming sunLight() {
    Incoming o = {SunColor.rgb, SunDirection.xyz, SunParams.z * 0.5};
    return o;
}
float3 lightVisibility(int i, float3 origin, float3 n, float curve, inout Rng rng) {
    Light light = Lights[i];
    if (light.params.y < -1.5) return 1.0;  // doesn't cast shadows
    float3 d = light.positionRadius.xyz + sphereDirection(rng.next2()) * light.params.w - origin;
    float dist = length(d);
    d /= max(dist, 1e-4);
    return reaches(origin, d, max(dist - 0.02, 0.0), n, curve);
}
float3 sunVisibility(float3 origin, float3 n, float curve, inout Rng rng) {
    if (SkyParams.w < 0.5) return 1.0;  // the sun casts no shadows
    float3 d = coneDirection(SunDirection.xyz, cos(max(SunParams.z, 1e-4)), rng.next2());
    return reaches(origin, d, 1e5, n, curve);
}
// Reflected light, split: diffuse without its albedo, specular as it is.
void shadeLight(Surface s, float3 n, float3 v, Incoming i, out float3 diffuse, out float3 specular) {
    diffuse = specular = 0.0;
    float NoL = dot(n, i.l);
    if (NoL <= 0.0) return;
    float a = s.roughness * s.roughness;
    float NoV = max(dot(n, v), 1e-4);
    float3 h = normalize(i.l + v);
    float aLight = saturate(a + i.size);
    float3 F = F_Schlick(s.f0, saturate(dot(v, h)));
    diffuse = i.radiance * (1.0 - F) * (INV_PI * NoL);
    specular = i.radiance * F * s.energy *
               (D_GGX(saturate(dot(n, h)), aLight) * pow2(a / max(aLight, 1e-4)) * V_SmithGGXCorrelated(NoV, NoL, a) * NoL);
}

// --- Ray hits ---
struct Hit {
    float3 position, normal, geometric;
    float3 albedo, emission;
    float metallic, roughness, distance;
    bool unlit;
    float ior, tintDistance;  // ior > 0: glass
    bool inside;              // the ray came from behind the surface
};

float4 sampleMap(uint index, float2 uv, float triangleLod) {
    Texture2D<float4> map = ResourceDescriptorHeap[NonUniformResourceIndex(index)];
    float w, h;
    map.GetDimensions(w, h);
    return map.SampleLevel(LinearWrap, uv, triangleLod + 0.5 * log2(w * h));
}

bool traceHit(float3 origin, float3 dir, float coneWidth, float coneSpread, out Hit hit) {
    hit = (Hit)0;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    RayDesc ray = {origin, 0.0, dir, 1e5};
    q.TraceRayInline(Scene, RAY_FLAG_NONE, MASK_VISIBLE, ray);
    q.Proceed();
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return false;

    RtInstance inst = Instances[q.CommittedInstanceID()];
    ByteAddressBuffer vertices = ResourceDescriptorHeap[NonUniformResourceIndex(inst.vertices)];
    ByteAddressBuffer indices = ResourceDescriptorHeap[NonUniformResourceIndex(inst.indices)];
    uint3 tri = indices.Load3(q.CommittedPrimitiveIndex() * 12) * 32;
    float3 p0 = vertices.Load<float3>(tri.x), p1 = vertices.Load<float3>(tri.y), p2 = vertices.Load<float3>(tri.z);
    float3 n0 = vertices.Load<float3>(tri.x + 12), n1 = vertices.Load<float3>(tri.y + 12), n2 = vertices.Load<float3>(tri.z + 12);
    float2 t0 = vertices.Load<float2>(tri.x + 24), t1 = vertices.Load<float2>(tri.y + 24), t2 = vertices.Load<float2>(tri.z + 24);
    float2 bc = q.CommittedTriangleBarycentrics();
    float3 w = float3(1.0 - bc.x - bc.y, bc);

    float3x4 toWorld = q.CommittedObjectToWorld3x4();
    float3 area = cross(mul((float3x3)toWorld, p1 - p0), mul((float3x3)toWorld, p2 - p0));
    float areaLength = max(length(area), 1e-12);  // twice the triangle's area
    hit.distance = q.CommittedRayT();
    hit.position = mul(toWorld, float4(p0 * w.x + p1 * w.y + p2 * w.z, 1.0));
    hit.geometric = area / areaLength;
    float3 n = n0 * w.x + n1 * w.y + n2 * w.z;
    n = float3(dot(inst.normalMatrix[0].xyz, n), dot(inst.normalMatrix[1].xyz, n), dot(inst.normalMatrix[2].xyz, n));
    hit.normal = dot(n, n) > 1e-12 ? normalize(n) : hit.geometric;
    hit.ior = inst.surface.z;
    hit.tintDistance = inst.surface.w;
    hit.inside = dot(hit.geometric, dir) > 0.0;
    if (hit.inside) hit.geometric = -hit.geometric;
    if (dot(hit.normal, hit.geometric) < 0.0) hit.normal = -hit.normal;

    // Mip level from a ray cone (Akenine-Moller et al. 2019).
    float2 uv = t0 * w.x + t1 * w.y + t2 * w.z;
    float2 d1 = t1 - t0, d2 = t2 - t0;
    float uvArea = max(abs(d1.x * d2.y - d1.y * d2.x), 1e-12);
    float width = coneWidth + coneSpread * hit.distance;
    float lod = 0.5 * log2(uvArea / areaLength) + log2(max(width, 1e-6) / max(abs(dot(hit.geometric, dir)), 0.05));

    hit.albedo = inst.color.rgb;
    hit.metallic = inst.surface.x;
    hit.roughness = inst.surface.y;
    hit.emission = inst.emissive.rgb;
    hit.unlit = inst.emissive.w > 0.5;
    if (inst.albedoMap != kNone) hit.albedo *= sampleMap(inst.albedoMap, uv, lod).rgb;
    if (inst.metalRoughMap != kNone) {
        float4 mr = sampleMap(inst.metalRoughMap, uv, lod);
        hit.roughness *= mr.g;
        hit.metallic *= mr.b;
    }
    if (inst.emissiveMap != kNone) hit.emission *= sampleMap(inst.emissiveMap, uv, lod).rgb;
    return true;
}

float3 missRadiance(float3 dir) {
    if (!SKY_ON) return Ambient.rgb * (0.8 + 0.2 * dir.y);
    return inTex(5).SampleLevel(LinearClamp, skyMapUv(dir), 0).rgb;
}

// --- Glass ---
// Reflectance between two clear materials, for unpolarized light. eta = index the ray is in / index ahead.
float fresnelGlass(float cosI, float eta) {
    float sin2 = eta * eta * (1.0 - cosI * cosI);
    if (sin2 >= 1.0) return 1.0;  // total internal reflection
    float cosT = sqrt(1.0 - sin2);
    float s = (eta * cosI - cosT) / (eta * cosI + cosT), p = (cosI - eta * cosT) / (cosI + eta * cosT);
    return 0.5 * (s * s + p * p);
}
float3 glassOrigin(Hit hit, bool through) {  // walls are thin: start much closer than offsetOrigin does
    return hit.position + hit.geometric * ((through ? -1.0 : 1.0) * (2e-5 + 1e-5 * length(hit.position - CameraPos.xyz)));
}
#define MAX_GLASS 14  // surfaces of glass along one path

// Light arriving along a ray.
float3 tracePath(float3 origin, float3 dir, float coneWidth, float coneSpread, inout Rng rng, out float firstDistance) {
    float3 result = 0.0, throughput = 1.0;
    firstDistance = kFar;
    const uint bounces = BOUNCES;
    uint glass = 0;
    [loop] for (uint bounce = 0; bounce < bounces; ++bounce) {
        Hit hit;
        if (!traceHit(origin, dir, coneWidth, coneSpread, hit)) {
            result += throughput * missRadiance(dir);
            break;
        }
        if (firstDistance >= kFar) firstDistance = hit.distance;
        if (hit.ior > 0.0) {  // glass: on along the bent or the reflected ray, which is no bounce
            if (++glass > MAX_GLASS) break;
            if (hit.inside) throughput *= pow(max(hit.albedo, 1e-3), hit.distance / hit.tintDistance);
            const float eta = hit.inside ? hit.ior : 1.0 / hit.ior;
            const float F = fresnelGlass(saturate(dot(-dir, hit.normal)), eta);
            const float3 bent = refract(dir, hit.normal, eta);
            // Faint reflections are left out: one path in twenty carrying them is only noise.
            bool through = F < 0.12 || rng.next() > F;
            if (!any(bent)) through = false;
            dir = through ? bent : reflect(dir, hit.normal);
            if ((dot(dir, hit.geometric) < 0.0) != through) dir -= 2.0 * dot(dir, hit.geometric) * hit.geometric;
            origin = glassOrigin(hit, through);
            coneWidth += coneSpread * hit.distance;
            --bounce;
            continue;
        }
        if (hit.unlit) {
            result += throughput * (hit.albedo + hit.emission);
            break;
        }
        result += throughput * hit.emission;
        coneWidth += coneSpread * hit.distance;

        float3 v = -dir;
        Surface s = makeSurface(hit.albedo, hit.metallic, hit.roughness, max(dot(hit.normal, v), 1e-4));
        float3 from = offsetOrigin(hit.position, hit.geometric);

        // One of the lights, picked in proportion to what it would add (weighted reservoir).
        int count = min((int)FogParams.w, MAX_POINT_LIGHTS), chosen = -1;
        float total = 0.0, chosenWeight = 1.0;
        float3 chosenLight = 0.0;
        [loop] for (int i = 0; i < count; ++i) {
            Incoming inc;
            if (!lightAt(i, hit.position, inc)) continue;
            float3 d, sp;
            shadeLight(s, hit.normal, v, inc, d, sp);
            float3 c = d * s.diffuse + sp;
            float weight = luminance(c);
            if (weight <= 0.0) continue;
            total += weight;
            if (rng.next() * total < weight) {
                chosen = i;
                chosenWeight = weight;
                chosenLight = c;
            }
        }
        if (chosen >= 0)
            result += throughput * chosenLight * (total / chosenWeight * lightVisibility(chosen, from, hit.geometric, 0.0, rng));
        if (SunDirection.w > 0.5) {
            float3 d, sp;
            shadeLight(s, hit.normal, v, sunLight(), d, sp);
            float3 c = d * s.diffuse + sp;
            if (any(c > 0.0)) result += throughput * c * sunVisibility(from, hit.geometric, 0.0, rng);
        }

        // Polished metal seen in a mirror or a polished floor reflects in turn. Anything else
        // carries on as if it were matte: cheap, quiet, and hard to tell after a bounce.
        const bool mirror = hit.metallic > 0.5 && s.roughness < 0.4 && coneSpread < 0.2;
        throughput *= mirror ? s.specAlbedo : saturate(s.diffuse + s.specAlbedo);
        if (bounce + 1 == bounces) {
            result += throughput * Ambient.rgb * (0.8 + 0.2 * hit.normal.y);  // everything further on
            break;
        }
        if (bounce > 0 || !mirror) {  // Russian roulette: dim paths stop early, the rest make up for them
            float keep = clamp(luminance(throughput), 0.1, bounce > 0 ? 0.95 : 0.5);
            if (rng.next() > keep) break;
            throughput /= keep;
        }
        if (mirror) {
            float3 t, b;
            basis(hit.normal, t, b);
            const float3 vt = float3(dot(v, t), dot(v, b), max(dot(v, hit.normal), 1e-4));
            const float a = s.roughness * s.roughness;
            const float3 h = s.roughness < 0.05 ? float3(0.0, 0.0, 1.0) : sampleVndf(vt, a, rng.next2());
            const float3 l = reflect(-vt, h);
            dir = t * l.x + b * l.y + hit.normal * l.z;
            coneSpread += a * 0.5;
        } else {
            dir = cosineDirection(hit.normal, rng.next2());
            coneSpread = max(coneSpread, 0.35);
        }
        if (dot(dir, hit.geometric) <= 0.0) break;
        origin = from;
    }
    return clampLuminance(result, MAX_RADIANCE);
}

[RootSignature(RT_ROOT)]
[numthreads(8, 8, 1)]
void main(uint2 id : SV_DispatchThreadID) {
    if (any(id >= (uint2)RenderSize.xy)) return;
    RWTexture2D<float4> outDiffuse = outTex(0), outSpecular = outTex(1);
    float depth = inTex(0)[id].r;
    if (depth >= 1.0 || inTex(3)[id].a > 0.5) {  // sky, unlit
        outDiffuse[id] = float4(0.0, 0.0, 0.0, kFar);
        outSpecular[id] = float4(0.0, 0.0, 0.0, kFar);
        return;
    }
    float4 gNormal = inTex(1)[id];
    float4 gAlbedo = inTex(2)[id];
    float3 P = worldFromDepth((id + 0.5) * RenderSize.zw, depth, InvViewProj);
    float3 toCamera = CameraPos.xyz - P;
    float dist = length(toCamera);
    float3 v = toCamera / max(dist, 1e-4);
    float3 geometric = decodeNormal(inTex(4)[id].zw);
    float3 n = decodeNormal(gNormal.xy);
    float facing = dot(n, v);
    if (facing < 0.02) n = normalize(n + v * (0.02 - facing));  // normal maps can point away
    float NoV = max(dot(n, v), 1e-4);
    Surface s = makeSurface(gAlbedo.rgb, gNormal.w, gNormal.z, NoV);
    float a = s.roughness * s.roughness;

    Rng rng = makeRng(id, FRAME);
    float3 origin = offsetOrigin(P, geometric);
    const float kind = inTex(3)[id].a, curve = max(-kind, 0.0);
    if (isTerrain(kind)) {  // terrain: drawn coarser with distance than it is traced, so start from the traced one
        const float reach = 1.0 + 0.05 * dist;
        RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
        RayDesc down = {P + float3(0.0, reach, 0.0), 0.0, float3(0.0, -1.0, 0.0), 2.0 * reach};
        q.TraceRayInline(Scene, RAY_FLAG_NONE, MASK_GROUND, down);
        q.Proceed();
        if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
            origin = offsetOrigin(float3(P.x, down.Origin.y - q.CommittedRayT(), P.z), geometric);
    }
    float3 diffuse = 0.0, specular = 0.0;
    const bool glass = isGlass(kind);
    if (glass) s = makeSurface(0.0, 0.0, max(gNormal.z, 0.03), NoV);  // for the lights' highlights

    // Direct light: every light in reach.
    int count = min((int)FogParams.w, MAX_POINT_LIGHTS);
    [loop] for (int i = 0; i < count; ++i) {
        Incoming inc;
        if (!lightAt(i, P, inc)) continue;
        float3 d, sp;
        shadeLight(s, n, v, inc, d, sp);
        if (!any(d + sp > 0.0)) continue;
        float3 visible = lightVisibility(i, origin, geometric, curve, rng);
        diffuse += d * visible;
        specular += sp * visible;
    }
    if (SunDirection.w > 0.5) {
        float3 d, sp;
        shadeLight(s, n, v, sunLight(), d, sp);
        if (any(d + sp > 0.0)) {
            float3 visible = sunVisibility(origin, geometric, curve, rng);
            diffuse += d * visible;
            specular += sp * visible;
        }
    }

    float cone = PIXEL_CONE * dist;
    if (glass) {
        // From the eye again: the depth buffer is too coarse to tell the sides of thin glass apart.
        Hit hit;
        float d, distance = 0.0;
        const uint samples = SAMPLES * 2;
        if (traceHit(CameraPos.xyz, -v, 0.0, PIXEL_CONE, hit) && hit.ior > 0.0) {
            const float eta = hit.inside ? hit.ior : 1.0 / hit.ior, F = fresnelGlass(NoV, eta);
            const float3 bent = refract(-v, n, eta), mirrored = reflect(-v, n);
            [loop] for (uint k = 0; k < samples; ++k) {
                if (any(bent)) specular += (1.0 - F) / samples * tracePath(glassOrigin(hit, true), bent, cone, PIXEL_CONE, rng, d);
                if (dot(mirrored, hit.geometric) > 0.0) specular += F / samples * tracePath(glassOrigin(hit, false), mirrored, cone, PIXEL_CONE, rng, d);
            }
        } else {  // the edge of it
            [loop] for (uint k = 0; k < samples; ++k) specular += tracePath(CameraPos.xyz, -v, 0.0, PIXEL_CONE, rng, d) / samples;
        }
        if (any(isnan(specular)) || any(isinf(specular))) specular = 0.0;
        outDiffuse[id] = float4(0.0, 0.0, 0.0, distance);
        outSpecular[id] = float4(min(specular, 65000.0), distance);
        return;
    }

    // Indirect light.
    float3 indirectDiffuse = 0.0, indirectSpecular = 0.0;
    float hitDistance = kFar;
    const bool sharesDiffuse = s.roughness > 0.75 && gNormal.w < 0.5;  // lobes this wide look alike
    const bool hasDiffuse = any(s.diffuse > 0.004) || sharesDiffuse;
    float3 tangent, bitangent;
    basis(n, tangent, bitangent);
    const float3 vt = float3(dot(v, tangent), dot(v, bitangent), NoV);
    // A mirror shows the noise of whatever it reflects at full contrast, and has no other light to trace.
    const uint samples = SAMPLES * (!hasDiffuse && s.roughness < 0.1 ? 4 : 1);
    [loop] for (uint k = 0; k < samples; ++k) {
        float d;
        if (hasDiffuse) {
            float3 dir = cosineDirection(n, rng.next2());
            if (dot(dir, geometric) > 0.0) {
                float3 l = tracePath(origin, dir, cone, 0.25, rng, d);
                indirectDiffuse += l;
                if (sharesDiffuse) {
                    indirectSpecular += l;
                    hitDistance = min(hitDistance, d);
                }
            }
        }
        if (!sharesDiffuse) {
            float3 h = s.roughness < 0.05 ? float3(0.0, 0.0, 1.0) : sampleVndf(vt, a, rng.next2());
            float3 lt = reflect(-vt, h);
            float3 dir = tangent * lt.x + bitangent * lt.y + n * lt.z;
            if (lt.z > 0.0 && dot(dir, geometric) > 0.0) {
                // Weight = F * G2 / G1.
                float a2 = a * a;
                float gv = sqrt(NoV * NoV * (1.0 - a2) + a2), gl = sqrt(lt.z * lt.z * (1.0 - a2) + a2);
                float g1 = 2.0 * NoV / (NoV + gv);
                float g2 = 2.0 * NoV * lt.z / max(lt.z * gv + NoV * gl, 1e-6);
                float3 weight = F_Schlick(s.f0, saturate(dot(vt, h))) * s.energy * (g2 / max(g1, 1e-4));
                indirectSpecular += tracePath(origin, dir, cone, PIXEL_CONE + a * 0.5, rng, d) * weight / s.specAlbedo;
                hitDistance = min(hitDistance, d);
            }
        }
    }
    const float ao = gAlbedo.a;  // baked: creases too small for the geometry
    diffuse += indirectDiffuse * (ao / samples);
    specular = specular / s.specAlbedo + indirectSpecular * (lerp(ao, 1.0, 1.0 - s.roughness) / samples);
    if (any(isnan(diffuse)) || any(isinf(diffuse))) diffuse = 0.0;
    if (any(isnan(specular)) || any(isinf(specular))) specular = 0.0;
    outDiffuse[id] = float4(min(diffuse, 65000.0), hitDistance);
    outSpecular[id] = float4(min(specular, 65000.0), hitDistance);
}
