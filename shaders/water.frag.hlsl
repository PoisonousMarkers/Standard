// Water volume surface (see liquid.hlsli for the shading): wave, ripple and detail normals,
// shore foam, and the underside when the camera is under water.
#include "frame.hlsli"
SD_TEXTURE2D(SkyMap, 8);
SD_TEXTURE3D(RoomLight, 9);
#define LIQUID_SKY
#include "liquid.hlsli"
#include "weather.hlsli"
#include "ssr.hlsli"
SD_TEXTURE2D(RippleTex, 6);     // r = interactive ripple height (m)
SD_TEXTURE2D(DetailTex, 7);     // rg = slope of small ripples, b = foam pattern; tiles
#define WATER_REGISTER register(b1, space3)
#include "water.hlsli"
SD_TEXTURE2DARRAY(SeaTiles, 10);  // slope x, slope z, their squares' sum, height (SeaWaves.h)
SD_TEXTURE2D(SeaBed, 11);
SD_TEXTURE2D(FoamTex, 12);        // r lace, g bubbles, b blotches; tiles
#include "sea.hlsli"

struct PSInput {
    float4 position : SV_Position;
    float3 worldPos : TEXCOORD0;
};

struct PSOutput {
    float4 color : SV_Target0;
    float depth : SV_Target1;   // device depth: the water is the scene from here on (fog, particles, reflections)
};

static const float3 kSeaClears = float3(1.0, 1.12, 1.45);  // how fast silty water swallows red, green and blue, to one another
static const float kSeaFinest = 0.0022;                    // spread of the slopes too small for the tiles (squared)

static const float kSeaRings = 1.8;                        // rings and wakes, stronger than life: under a grey sky the real ones hardly show

// Slopes of the faces of rough water that can be seen, along the view: at a low angle those that lean away are
// hidden behind those that lean here, so far water shows more of the higher, darker sky and less of a mirror.
// t: tangent of the angle the water is seen at; s: spread of the slopes along the view.
float seenSlope(float t, float s) {
    float c = t / s;
    float density = 0.39894 * exp(-0.5 * c * c), share = 1.0 / (1.0 + exp(-1.702 * c));  // the normal distribution and its sum
    return s * s * share / max(t * share + s * density, 1e-5);
}

// White water: lace that thins out where there is little of it instead of going pale.
float seaFoam(float2 xz, float2 slope, float cover, float dist) {
    if (cover <= 0.004) return 0.0;
    float2 at = xz + slope * 0.35;
    float3 a = FoamTex.Sample(FoamTexSampler, at * 0.9 + SeaWind.xy * WaterCentre.w * 0.012).rgb;
    float3 b = FoamTex.Sample(FoamTexSampler, float2(at.y, -at.x) * 2.7).rgb;
    float lace = a.r * 0.62 + b.r * 0.2 + b.g * 0.18;
    float soft = 0.16 + 0.25 * saturate(dist * 0.02);
    return smoothstep(1.0 - cover - soft, 1.0 - cover + soft, lace) * (0.65 + 0.35 * b.g) * saturate(cover * 6.0);
}

// Colour of the open sea (linear HDR). Silty water: the ground shows through the first few decimetres, then
// there is only the water's own dull light, and over it the sky, as each small wave turns it.
float4 seaSurface(float2 pixel, float3 P, float3 V, float dist, float viewDepth, float2 ripple, float rippleHeight) {
    float2 xz = P.xz;
    float time = WaterCentre.w;
    float2 uv = pixel * RenderSize.zw;
    float noise = ign(pixel, frameIndex());
    float depth = max(P.y - seaGround(xz), 0.0);
    float2 shallows = seaShallows(WaterCentre.y - seaGround(xz));

    // Slopes: the long trains, the two tiles, rings, rain. What a pixel cannot show goes into `rest`.
    float lost;
    float2 trains = waterSlope(xz, ddx(xz), ddy(xz), lost) * shallows.x;
    lost *= shallows.x * shallows.x;
    float ruffle = seaRuffle(xz, time) * SeaWind.z;
    float4 wide = SeaTiles.Sample(SeaTilesSampler, float3(xz / kSeaTile.x, 0.0));
    float4 fine = SeaTiles.Sample(SeaTilesSampler, float3(xz / kSeaTile.y, 1.0));
    wide.xyw *= kSeaRange; fine.xyw *= kSeaRange;
    wide.z *= kSeaRange * kSeaRange; fine.z *= kSeaRange * kSeaRange;
    float2 much = float2(SeaWind.z * shallows.x, ruffle * 1.25 * shallows.y);
    float2 slope = trains + wide.xy * much.x * (1.0 + 0.22 * clamp(wide.w, -2.0, 2.5)) + fine.xy * much.y * (1.0 + 0.25 * clamp(wide.w, -2.0, 2.5)) + ripple * kSeaRings;
    // Close by there are wrinkles a hand wide and less: the short waves once more, a quarter of their size and turned.
    float close = 1.0 - smoothstep(4.0, 14.0, dist);
    if (close > 0.0) {
        float2 turned = float2(dot(xz, float2(0.819, 0.574)), dot(xz, float2(-0.574, 0.819)));
        float2 least = SeaTiles.Sample(SeaTilesSampler, float3(turned / (kSeaTile.y * 0.23), 1.0)).xy * (kSeaRange * 0.55 * much.y * close);
        slope += float2(dot(least, float2(0.819, -0.574)), dot(least, float2(0.574, 0.819)));
    }
    float rest = kSeaFinest + 2.0 * lost + max(wide.z - dot(wide.xy, wide.xy), 0.0) * much.x * much.x + max(fine.z - dot(fine.xy, fine.xy), 0.0) * much.y * much.y;
    if (WetParams.z > 0.0) {
        slope += rainRings(xz, time, WetParams.z) * saturate(1.8 - dist * 0.1);
        rest += WetParams.z * (0.012 + 0.030 * WetParams.z) * saturate(dist * 0.07 - 0.2);  // beaten matt
    }
    float3 N = normalize(float3(-slope.x, 1.0, -slope.y));

    // The face that stands for all that can be seen in this pixel.
    float flatV = max(length(V.xz), 1e-3);
    float3 here = float3(V.x, 0.0, V.z) / flatV;
    float spread = sqrt(rest * 0.5);
    float tilt = seenSlope(max(dot(N, V), 0.0) / flatV + 0.004, spread);
    float3 F = normalize(N + here * tilt);
    float NoV = saturate(dot(F, V));
    float mirror = 0.02 + 0.98 * pow5(1.0 - NoV);

    // What lies under it, seen where the waves bend the view to.
    float metresPerDepth = dist / max(viewDepth, 1e-3);
    float behindHere = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
    float room = max(behindHere - viewDepth, 0.0) * metresPerDepth;
    float3 viewN = mul((float3x3)View, N - float3(0.0, 1.0, 0.0));
    float2 bent = clamp(uv - viewN.xy * float2(1.0, -1.0) * (0.10 * saturate(room * 2.0) * min(1.0, 2.5 / viewDepth)), 0.002, 0.998);
    float behind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, bent, 0).r);
    if (behind < viewDepth) { bent = uv; behind = behindHere; }
    float path = max(behind - viewDepth, 0.0) * metresPerDepth;
    float under = path * abs(V.y);  // metres of water over what is seen there
    float3 clears = kSeaClears / max(WaterLook.tint.a, 0.01);
    float3 through = exp(-clears * (path + under));  // to the eye, and the daylight down to it before
    float3 below = SceneColor.SampleLevel(SceneColorSampler, bent, 0).rgb;

    float3 specular;
    float rough = pow(rest, 0.25);
    float3 light = liquidLight(P, F, V, rough, noise, specular);
    float film = saturate(0.55 + depth * 22.0);  // at its very edge it is what the wet ground beside it is: a mirror too
    float3 silt = max(WaterLook.tint.rgb, 0.002);
    // Thin crests with the light behind them glow a little.
    float3 body = below * through + silt * light * (1.0 - exp(-clears * (path * 1.6))) * (1.0 + 0.25 * clamp(wide.w, -1.0, 2.0) * shallows.x);

    // The mirror: up and down along the view its image is drawn out, as the faces lean.
    float3 R = reflect(-V, F);
    R.y = abs(R.y) + 0.004;
    float3 seen = 0.0;
    if (SkyLight.x > 0.0) {
        float lod = skyMapLod(spread * 1.3);
        [unroll] for (int i = -1; i <= 1; ++i) {
            float3 r = normalize(R + float3(0.0, i * spread * 1.7 * (1.0 - R.y), 0.0));
            seen += liquidSkySeen(P, float3(r.x, abs(r.y), r.z), lod) * (i == 0 ? 0.44 : 0.28);
        }
    } else {
        seen = Probe.w > 0.0 ? liquidProbe(P, R, rough * Probe.w) * ProbeParams.x : Ambient.rgb;
    }
    if (Options.y > 0.5) {
        float found;
        float lean = (ign(pixel.yx + 17.0, frameIndex()) - 0.5) * 0.9 * spread;
        float3 image = traceReflection(P, normalize(F + here * lean), V, 0.0, noise, 0.03, found);
        float4 found4 = sharedByFour(float4(image, 1.0) * found, pixel);
        seen = seen * (1.0 - found4.a) + max(found4.rgb, 0.0);
    }
    mirror *= film;
    float3 color = body * (1.0 - mirror) + seen * mirror + specular * film;

    // Foam: along the edge, on small waves that break in the shallows, round what stands in the water, in
    // strips the wind draws out, and where something splashes.
    float amount = WaterLook.params.w;
    if (amount > 0.0) {
        float2 along = float2(dot(xz, SeaWind.xy) - time * 0.25, dot(xz, float2(-SeaWind.y, SeaWind.x)));
        float some = valueNoise(float3(xz * 0.45, 3.0 + time * 0.03));
        float edge = exp(-depth / 0.022) * smoothstep(0.35, 0.8, some) * 0.62;
        float breaks = smoothstep(0.5, 1.9, wide.w) * saturate(1.0 - depth / 0.22) * saturate(depth * 40.0) * 0.5 * smoothstep(0.3, 0.7, some);
        float stands = saturate(1.0 - max(behindHere - viewDepth, 0.0) * metresPerDepth * abs(V.y) / 0.10) * saturate(depth * 8.0 - 0.4) * (0.3 + 0.35 * some);
        float strips = smoothstep(0.60, 0.80, valueNoise(float3(along.x * 0.045, along.y * 0.62 + valueNoise(float3(along * 0.09, 5.0)) * 3.0, 1.0 + time * 0.01)))
                     * smoothstep(0.45, 0.7, valueNoise(float3(along * 0.03, 9.0))) * saturate(depth * 4.0) * (0.12 + 0.36 * valueNoise(float3(xz * 0.8, 2.0)));
        float splash = saturate(abs(rippleHeight) * 14.0 - 0.35) * 0.8;
        float left = 0.0;
        [loop] for (int i = 0; i < 8 && Froth[i].z > 0.0; ++i) {
            float out01 = length(xz - Froth[i].xy) / Froth[i].z;
            if (out01 < 1.5) left = max(left, Froth[i].w * smoothstep(1.0, 0.35, out01 + (valueNoise(float3(xz * 1.7, 4.0)) - 0.5) * 0.7));
        }
        splash = max(splash, left * 0.62);
        float cover = saturate(max(max(edge, breaks), max(stands, max(strips, splash))) * amount * 2.0);
        float foam = seaFoam(xz, slope, cover, dist);
        color = lerp(color, float3(0.52, 0.51, 0.47) * light, foam * 0.8 * saturate(depth * 120.0));
    }
    return float4(max(color, 0.0), 1.0);
}

PSOutput main(PSInput input) {
    float2 pixel = input.position.xy;
    float2 xz = input.worldPos.xz;
    float time = WaterCentre.w;
    float3 toCamera = CameraPos.xyz - input.worldPos;
    float dist = length(toCamera);
    float3 V = toCamera / max(dist, 1e-4);

    // Large water is seen from far away: there the waves a pixel cannot show make it duller
    // instead of making it flicker.
    bool large = WaterGridCell.x > 0.0;
    LiquidLook look = WaterLook;
    float2 slope;
    if (large) {
        float lost;
        slope = waterSlope(xz, ddx(xz), ddy(xz), lost);
        look.params.y = pow(pow(look.params.y, 4.0) + 2.0 * lost, 0.25);  // roughness^4 = 2 * variance of the slope
    } else {
        waterWaves(xz, 0.0, slope);
    }

    float2 trains = slope;
    float rippleHeight = 0.0;
    if (Ripple.z > 0.0) {
        float2 uv = ((xz - Ripple.xy) / Ripple.z + 0.5) / Ripple.w;
        float t = 1.0 / Ripple.w;
        float l = RippleTex.SampleLevel(RippleTexSampler, uv - float2(t, 0.0), 0).r;
        float r = RippleTex.SampleLevel(RippleTexSampler, uv + float2(t, 0.0), 0).r;
        float d = RippleTex.SampleLevel(RippleTexSampler, uv - float2(0.0, t), 0).r;
        float u = RippleTex.SampleLevel(RippleTexSampler, uv + float2(0.0, t), 0).r;
        slope += float2(r - l, u - d) / (2.0 * Ripple.z);
        rippleHeight = 0.25 * (l + r + d + u);
    }

    bool underside = CameraPos.y < input.worldPos.y;
    if (SeaWind.z > 0.0 && !underside) {
        PSOutput sea;
        sea.color = seaSurface(pixel, input.worldPos, V, dist, linearDepth(input.position.z), slope - trains, rippleHeight);
        sea.depth = input.position.z;
        return sea;
    }

    // Small ripples: two layers of a tiling slope map drifting across each other. They
    // fade with distance, where they would only shimmer.
    float detail = SeaWind.z > 0.0 ? 0.0 : WaterTurn.w * saturate(30.0 / max(dist, 1.0));
    float2 drift = WaterFlow.xy * time;
    float3 d1 = DetailTex.Sample(DetailTexSampler, (xz - drift) * 0.37 + float2(0.031, 0.017) * time).rgb;
    float3 d2 = DetailTex.Sample(DetailTexSampler, (float2(xz.y, -xz.x) - drift.yx) * 0.21 + float2(-0.012, 0.027) * time).rgb;
    slope += ((d1.xy - 0.5) + (d2.xy - 0.5)) * 0.9 * detail;

    if (SeaWind.z > 0.0) {  // seen from below
        slope += SeaTiles.Sample(SeaTilesSampler, float3(xz / kSeaTile.x, 0.0)).xy * (kSeaRange * SeaWind.z);
        slope += SeaTiles.Sample(SeaTilesSampler, float3(xz / kSeaTile.y, 1.0)).xy * (kSeaRange * SeaWind.z);
    }
    if (WetParams.z > 0.0 && dist < 18.0) slope += rainRings(xz, time, WetParams.z) * saturate(1.8 - dist * 0.1);

    float3 N = normalize(float3(-slope.x, 1.0, -slope.y));

    LiquidHit h;
    h.P = input.worldPos;
    h.N = underside ? -N : N;
    h.V = V;
    h.uv = pixel * RenderSize.zw;
    h.viewDepth = linearDepth(input.position.z);
    h.thickness = -1.0;  // down to whatever is under the water
    h.maxThickness = WaterShape.z / max(abs(V.y), 0.25);
    h.noise = ign(pixel, frameIndex());
    // On a bed that slopes 1 in 50 the constant bend of level water would show the bed
    // several metres nearer to the shore, with a line where that runs out of water.
    h.rest = large ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 0.0);

    // Foam where the water is shallow (shores, things standing in it) and where a splash
    // has thrown the surface up, broken up by a drifting pattern.
    float sceneBehind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, h.uv, 0).r);
    float under = max(sceneBehind - h.viewDepth, 0.0) * (dist / max(h.viewDepth, 1e-3)) * abs(V.y);  // metres of water below, roughly
    float pattern = 0.25 + 0.75 * smoothstep(0.35, 0.75, d1.b * 0.7 + d2.b * 0.5);
    float foamAmount = WaterLook.params.w;
    float shore = saturate(1.0 - under / max(0.3 * foamAmount, 1e-3)) * saturate(under * 30.0);
    float splash = saturate(abs(rippleHeight) * 9.0 - 0.55);
    h.foam = underside ? 0.0 : saturate((shore * 0.9 + splash) * pattern * step(0.001, foamAmount));

    PSOutput o;
    if (underside) {
        // From below: the world above through Snell's window, or a mirror of the deep
        // beyond the critical angle. The water between is added by water_under.frag.
        float3 refracted = refract(-V, h.N, 1.33);
        float3 light = Ambient.rgb + (SunDirection.w > 0.5 ? SunColor.rgb * INV_PI * 0.5 : float3(0.0, 0.0, 0.0));
        if (SkyLight.x > 0.0) light = lerp(light, liquidSkyLight(h.P, float3(0.0, 1.0, 0.0)), SkyLight.x);
        float3 deep = max(WaterLook.tint.rgb, 0.002) * light * 0.6;
        float3 color = deep;
        if (dot(refracted, refracted) > 0.0) {
            float3 viewN = mul((float3x3)View, h.N);
            float2 uv = clamp(h.uv + viewN.xy * float2(1.0, -1.0) * 0.12 * WaterLook.params.z, 0.002, 0.998);
            float behind = linearDepth(SceneDepth.SampleLevel(SceneDepthSampler, uv, 0).r);
            if (behind < h.viewDepth) uv = h.uv;
            float fresnel = 0.02 + 0.98 * pow5(1.0 - saturate(dot(h.N, V)));
            color = lerp(SceneColor.SampleLevel(SceneColorSampler, uv, 0).rgb, deep, fresnel);
        }
        o.color = float4(color, 1.0);
    } else {
        o.color = float4(shadeLiquid(look, h), 1.0);
    }
    o.depth = input.position.z;
    return o;
}
