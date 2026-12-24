// Haze between the eye and a thing: how much of the thing is left, and what replaces it. Exact for haze that
// thins out upwards, so it needs no steps and never flickers. With SkyLight.y the haze has the colour of the sky
// behind the thing, and so never ends in a step against it. Include frame.hlsli first; the includer may declare SkyMap.
#ifndef SD_HAZE_HLSLI
#define SD_HAZE_HLSLI

// Metres of full haze up to a height over its top, for a ray that climbs one metre.
float hazeColumn(float over) {
    float k = FogParams2.y;
    return over <= 0.0 || k <= 0.0 ? over : (1.0 - exp(-over * k)) / k;
}

// Metres of full haze from the eye along dir.
float hazeMetres(float3 eye, float3 dir, float metres) {
    float from = FogParams.x * 0.75;  // clear round the eye
    float along = max(metres - from, 0.0);
    float a = eye.y + dir.y * from - FogParams2.z, b = a + dir.y * along;
    if (abs(dir.y) * along < 0.02) return along * exp(-max(a, 0.0) * FogParams2.y);
    return (hazeColumn(b) - hazeColumn(a)) / dir.y;
}

float hazeLeft(float3 eye, float3 dir, float metres) { return exp(-FogColor.w * hazeMetres(eye, dir, metres)); }

#endif
