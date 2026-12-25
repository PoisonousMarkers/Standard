// What the weather and the tide do to surfaces, on top of what each material says itself:
// wetness, puddles, the line the sea has left, rings of falling rain, and rooms the sky
// does not reach. Everything is off while its constants are 0. Include frame.hlsli first.
#ifndef SD_WEATHER_HLSLI
#define SD_WEATHER_HLSLI

// x: how far inside a room without sky a surface is, 0..1; y: how dark it is there, 0..1.
// Half a metre along the normal decides, so a wall is dark on its inner side only.
float2 roomAt(float3 P, float3 n) {
    float2 room = 0.0;
    int count = (int)RoomParams.x;
    [loop] for (int i = 0; i < MAX_DARK_ROOMS; ++i) {
        if (i >= count) break;
        float3 p = P + n * 0.5;
        float3 d = min(p - RoomMin[i].xyz, RoomMax[i].xyz - p);
        float inside = saturate(min(d.x, min(d.y, d.z)) * 1.6 + 1.0);
        // Daylight reaches a few metres in from the sides.
        float deep = lerp(0.5, 1.0, saturate(min(d.x, d.z) * 0.25));
        room = max(room, float2(inside, inside * deep * RoomMin[i].w));
    }
    return room;
}

// Slope of the rings that drops make on a flat wet surface (up at y). Two layers of cells,
// one drop at a time in each.
float2 rainRings(float2 xz, float time, float amount) {
    float2 slope = 0.0;
    [unroll] for (int i = 0; i < 2; ++i) {
        float2 p = xz * (i == 0 ? 3.1 : 4.7) + i * 7.3;
        float2 cell = floor(p);
        float h = hash13(float3(cell, 3.7 + i));
        float clock = time * (0.9 + 0.5 * h) + h * 11.0;
        float beat = floor(clock);
        float age = clock - beat;
        float h2 = hash13(float3(cell, beat + i * 0.5));
        if (h2 > amount * 0.6) continue;  // no drop here this time
        float2 centre = 0.3 + 0.4 * float2(frac(h2 * 57.3), frac(h2 * 91.7));
        float2 d = p - cell - centre;
        float r = length(d);
        float ring = (r - age * 0.34) * 34.0;
        float wave = sin(ring) * exp(-ring * ring * 0.08) * (1.0 - age) * saturate((0.5 - max(abs(p.x - cell.x - 0.5), abs(p.y - cell.y - 0.5))) * 8.0);
        slope += d / max(r, 1e-3) * wave;
    }
    return slope * 0.18;
}

// Slope of the small waves that the wind draws over standing water, and in `lost` the spread of those too small
// for the pixel, which make it duller instead of making it flicker. A few trains of waves, bent so that none
// runs straight, in gusts: a pool is a mirror here and rough there, and glitters where it is rough.
float2 windRipples(float2 xz, float time, float pixel, out float lost) {
    // Each layer: two trains that cross, bent by its own slow noise so that no crest runs straight or far.
    static const float4 kLayers[3] = {float4(0.91, 0.41, 17.0, 2.6), float4(0.99, -0.16, 34.0, 4.0), float4(0.72, 0.69, 71.0, 6.2)};  // direction, radians per metre and second
    float gust = smoothstep(0.30, 0.75, valueNoise(float3(xz * 0.11 - float2(0.22, 0.09) * time, time * 0.06)));
    float2 slope = 0.0;
    lost = 0.0;
    [unroll] for (int i = 0; i < 3; ++i) {
        float4 t = kLayers[i];
        float keep = saturate(2.0 - pixel * t.z / 1.5708);
        lost += 0.5 * (1.0 - keep * keep);
        if (keep <= 0.0) continue;
        float2 side = float2(-t.y, t.x);
        float2 q = float2(dot(xz, t.xy), dot(xz, side)) * t.z * 0.16 - float2(t.w * 0.16 * time, 0.0);
        float bent = valueNoise(float3(q.x * 0.9, q.y * 0.5, i * 7.0 + time * 0.2)) * 6.0;
        float size = valueNoise(float3(q.x * 0.6, q.y * 0.35, i * 5.0 + 3.0)) * 1.6;  // they come in groups
        float along = dot(xz, t.xy) * t.z - t.w * time, across = dot(xz, side) * t.z;
        slope += size * keep * (normalize(t.xy + 0.35 * side) * cos(along + 0.35 * across + bent) + normalize(t.xy - 0.45 * side) * 0.7 * cos(along * 0.93 - 0.42 * across + bent * 0.7 + 1.9));
    }
    float steep = lerp(0.005, 0.030, gust);
    lost *= steep * steep;
    return slope * steep;
}

// How well the ground holds water at its surface: 1 mud, slabs and all that is not said otherwise; 0 loose sand, which
// drains between two tides, so that a creek stands out as the bright line in it.
static float gHolds = 1.0;
// 1 where the ground's own material is as smooth as water: a creek that still runs, whatever the weather is.
static float gStream = 0.0;

// 0 on what walks about: the last tide did not go over it, so only rain makes it wet.
static float gStood = 1.0;

struct WeatherWet {
    float wet;     // 0 dry .. 1 soaked: darker and glossier
    float damp;    // 0..1: only darker, as round a puddle
    float puddle;  // 0..1: under standing water
    float2 slope;  // of that water, from the rain and the wind
    float rough;   // the spread of slopes too small to be seen one by one
    float roofed;  // 0..1: in a room
};

// flatness: 1 on ground that can hold a puddle, 0 on things that move and on grass. relief: how high this spot
// stands in the material's own bumps, 0 a dent .. 1 a crest: water lies in the dents and leaves the crests dry.
WeatherWet weatherWet(float3 P, float3 geomN, float flatness, float relief) {
    WeatherWet w;
    float footprint = length(fwidth(P.xz));
    float blur = min(footprint * WetParams.w * 0.5, 0.3);  // a pixel far off sees many edges of pools at once
    w.wet = w.damp = w.puddle = 0.0;
    w.slope = 0.0;
    w.rough = 0.0;
    w.roofed = RoomParams.x > 0.0 ? roomAt(P, geomN).x : 0.0;
    if (WetParams.x + WetParams.y + WetLine.z <= 0.0) return w;
    float open = 1.0 - w.roofed;
    float upward = saturate((geomN.y - 0.75) * 4.0);
    float stays = lerp(0.45, 1.0, upward);  // it runs off a wall and leaves it damp, not under a film
    w.wet = WetParams.x * open * stays;
    float pools = WetParams.y * open;
    if (WetLine.z > 0.0) {
        float ragged = (valueNoise(P * float3(0.7, 0.2, 0.7)) - 0.5) * WetLine.y * 1.5;
        float below = 1.0 - smoothstep(WetLine.x - WetLine.y, WetLine.x + WetLine.y, P.y + ragged);
        w.wet = max(w.wet, below * WetLine.z * stays * gStood);
        pools = max(pools, below * WetLine.w * lerp(0.6, 1.0, open));  // a floor under a roof drips dry
    }
    w.wet *= lerp(0.40, 1.0, gHolds);
    pools *= lerp(0.30, 1.0, gHolds);
    if (max(pools, gStream) * upward * flatness > 0.0) {
        // Water finds the lowest places: wide sinks, pools in them, and an edge that follows every bump.
        float2 q = P.xz * WetParams.w;
        float m = valueNoise(float3(q * 0.31, 8.1)) * 0.36 + valueNoise(float3(q, 1.7)) * 0.38 + valueNoise(float3(q.y * 3.1, q.x * 2.3, 4.2)) * 0.26;
        float level = lerp(0.80, 0.40, pools);
        float deep = m - level + (0.5 - relief) * 0.17;
        float hold = smoothstep(0.90, 0.992, geomN.y) * flatness;  // water runs off a slope
        float runs = gStream * smoothstep(0.86, 0.97, geomN.y) * flatness * open;
        w.puddle = max(smoothstep(-0.008 - blur, 0.05 + blur, deep) * hold, runs);  // thins out into what is only damp
        w.damp = smoothstep(-0.20 - blur, 0.0, deep) * hold;
        float wide = max(smoothstep(0.02, 0.16, deep) * w.puddle * open, runs * 0.8);  // the wind gets at wide water, not into the dents
        if (wide > 0.01) {
            w.slope = windRipples(P.xz, timeSeconds(), footprint * 0.7, w.rough) * wide;
            w.rough *= wide * wide;
        }
        float close = saturate(1.8 - length(P - CameraPos.xyz) * 0.1);  // to 18 m; the rings are too small beyond
        if (WetParams.z * open * w.puddle * close > 0.0) w.slope += rainRings(P.xz, timeSeconds(), WetParams.z * open) * close;
    }
    return w;
}

// How much of its shine wet ground keeps. Damp concrete is no mirror towards a low sun: water stands in its pores
// and not over its grains, which shade one another. Without this damp slabs look like snow against the light.
static float gShine = 1.0;
static float gSilt = 1.0;  // the same for the open ground, which keeps more of it

// Water in the pores of rough things (concrete, silt, cloth) makes them darker; smooth hard
// ones only get glossier (Lagarde, "Water drop"). moves: a machine's shell stays light.
void applyWeather(inout float3 albedo, inout float roughness, inout float3 normal, inout float occlusion, float metallic,
                  float3 P, float3 geomN, float flatness, float relief) {
    float drowned = saturate((Sea.x - P.y) * 60.0);  // under the sea: soaked, and without a film or pools that shine
    if (drowned >= 1.0) {
        float soaks = (1.0 - metallic) * saturate((roughness - 0.45) / 0.35);
        albedo *= lerp(1.0, 0.64, soaks * lerp(0.5, 1.0, flatness));
        roughness = 0.9;
        return;
    }
    WeatherWet w = weatherWet(P, geomN, flatness, relief);
    if (w.wet + w.puddle + w.damp + w.roofed <= 0.0) return;
    float porous = (1.0 - metallic) * saturate((roughness - 0.45) / 0.35);
    // Darker sooner than glossier: a half-wet edge must not shine more than what is wet through.
    float soaked = max(max(w.damp, w.puddle), w.wet * (2.0 - w.wet));
    // Floors that nobody has swept since the sea was here: dull all over, or their dry parts look like snow in lamplight.
    soaked = lerp(soaked, 0.55 + 0.45 * soaked, w.roofed * flatness);
    albedo *= lerp(1.0, lerp(1.0, 0.70, porous * lerp(0.5, 1.0, flatness)), soaked);
    roughness = lerp(roughness, min(roughness, lerp(0.22, 0.42, porous)), smoothstep(0.3, 0.9, max(w.wet, w.damp * 0.8)));
    // Wet ground far off and seen flat: only the wet crests show, level with one another, and mirror the sky.
    float3 toEye = CameraPos.xyz - P;
    float grazing = 1.0 - saturate(abs(toEye.y) / max(length(toEye), 0.1) * 5.0);
    // It does not lie everywhere: bands of shine and of bare sand, drawn out along the shore, one behind the other.
    float bands = grazing * w.wet * flatness <= 0.0 ? 0.0 : smoothstep(0.36, 0.60, valueNoise(float3(P.x * 0.022, P.z * 0.075, 5.0)) * 0.62 + valueNoise(float3(P.x * 0.09, P.z * 0.31, 9.0)) * 0.38);
    float film = w.wet * bands * lerp(0.08, 1.0, gHolds) * grazing * smoothstep(0.93, 0.995, geomN.y) * flatness;
    roughness = lerp(roughness, min(roughness, 0.14), film * 0.85);
    normal = normalize(lerp(normal, geomN, film * 0.6));
    // The water itself is level whatever the ground under it does.
    roughness = lerp(roughness, max(0.03, pow(2.0 * w.rough, 0.25)), w.puddle);
    normal = normalize(lerp(normal, float3(-w.slope.x, 1.0, -w.slope.y), w.puddle));
    occlusion = lerp(occlusion, 1.0, w.puddle);
    gSilt = lerp(lerp(0.12, 0.42, gHolds), 1.0, max(w.puddle, film));
    gShine = lerp(1.0, 0.24, (1.0 - metallic) * flatness * (1.0 - w.puddle));
}

#endif
