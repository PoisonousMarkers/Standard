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

struct WeatherWet {
    float wet;     // 0 dry .. 1 soaked: darker and glossier
    float damp;    // 0..1: only darker, as round a puddle
    float puddle;  // 0..1: under standing water
    float2 slope;  // of that water, from the rain
};

// flat: 1 on ground that can hold a puddle, 0 on things that move and on grass.
WeatherWet weatherWet(float3 P, float3 geomN, float flatness) {
    WeatherWet w;
    w.wet = w.damp = w.puddle = 0.0;
    w.slope = 0.0;
    if (WetParams.x + WetParams.y + WetLine.z <= 0.0) return w;
    float open = RoomParams.x > 0.0 ? 1.0 - roomAt(P, geomN).x : 1.0;
    float upward = saturate((geomN.y - 0.75) * 4.0);
    float stays = lerp(0.45, 1.0, upward);  // it runs off a wall and leaves it damp, not under a film
    w.wet = WetParams.x * open * stays;
    float pools = WetParams.y * open;
    if (WetLine.z > 0.0) {
        float ragged = (valueNoise(P * float3(0.7, 0.2, 0.7)) - 0.5) * WetLine.y * 1.5;
        float below = 1.0 - smoothstep(WetLine.x - WetLine.y, WetLine.x + WetLine.y, P.y + ragged);
        w.wet = max(w.wet, below * WetLine.z * stays);
        pools = max(pools, below * WetLine.w);
    }
    if (pools * upward * flatness > 0.0) {
        float2 q = P.xz * WetParams.w;
        float m = valueNoise(float3(q, 1.7)) * 0.62 + valueNoise(float3(q.y * 3.1, q.x * 2.3, 4.2)) * 0.38;
        float level = lerp(0.86, 0.36, pools);
        float hold = smoothstep(0.9, 1.0, geomN.y) * flatness;  // water runs off a slope
        w.puddle = smoothstep(level, level + 0.05, m) * hold;
        w.damp = smoothstep(level - 0.18, level, m) * hold * 0.9;
        float close = saturate(1.8 - length(P - CameraPos.xyz) * 0.1);  // to 18 m; the rings are too small beyond
        if (WetParams.z * open * w.puddle * close > 0.0) w.slope = rainRings(P.xz, timeSeconds(), WetParams.z * open) * close;
    }
    return w;
}

// Water in the pores of rough things (concrete, silt, cloth) makes them darker; smooth hard
// ones only get glossier (Lagarde, "Water drop"). moves: a machine's shell stays light.
void applyWeather(inout float3 albedo, inout float roughness, inout float3 normal, inout float occlusion, float metallic,
                  float3 P, float3 geomN, float flatness) {
    WeatherWet w = weatherWet(P, geomN, flatness);
    if (w.wet + w.puddle <= 0.0) return;
    float porous = (1.0 - metallic) * saturate((roughness - 0.45) / 0.35);
    // Darker sooner than glossier: a half-wet edge must not shine more than what is wet through.
    float soaked = max(max(w.damp, w.puddle), w.wet * (2.0 - w.wet));
    albedo *= lerp(1.0, lerp(1.0, 0.42, porous * lerp(0.5, 1.0, flatness)), soaked);
    roughness = lerp(roughness, min(roughness, lerp(0.22, 0.36, porous)), smoothstep(0.3, 0.9, w.wet));
    roughness = lerp(roughness, 0.045, w.puddle);
    normal = normalize(lerp(normal, geomN - float3(w.slope.x, 0.0, w.slope.y), w.puddle));
    occlusion = lerp(occlusion, 1.0, w.puddle);
}

#endif
