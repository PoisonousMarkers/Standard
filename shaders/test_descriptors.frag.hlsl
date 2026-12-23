// tests/test_gpu_descriptors.cpp: the first and the last of 13 textures (as many as mesh.frag has), and
// alpha 1 if those between them are the ones they should be: 7 more each time, modulo 256.
#include "common.hlsli"

SD_TEXTURE2D(T0, 0);
SD_TEXTURE2D(T1, 1);
SD_TEXTURE2D(T2, 2);
SD_TEXTURE2D(T3, 3);
SD_TEXTURE2D(T4, 4);
SD_TEXTURE2D(T5, 5);
SD_TEXTURE2D(T6, 6);
SD_TEXTURE2D(T7, 7);
SD_TEXTURE2D(T8, 8);
SD_TEXTURE2D(T9, 9);
SD_TEXTURE2D(T10, 10);
SD_TEXTURE2D(T11, 11);
SD_TEXTURE2D(T12, 12);

struct VSOutput {
    float4 position : SV_Position;
    nointerpolation float number : TEXCOORD0;
};

#define VALUE(name) floor(name.Sample(name##Sampler, float2(0.5, 0.5)).x * 255.0 + 0.5)

float4 main(VSOutput i) : SV_Target0 {
    float v[13] = {VALUE(T0), VALUE(T1), VALUE(T2), VALUE(T3), VALUE(T4), VALUE(T5), VALUE(T6),
                   VALUE(T7), VALUE(T8), VALUE(T9), VALUE(T10), VALUE(T11), VALUE(T12)};
    float right = 1.0;
    for (int k = 1; k < 13; ++k) {
        float want = fmod(v[0] + 7.0 * k, 256.0);
        if (abs(v[k] - want) > 0.5) right = 0.0;
    }
    return float4(v[0] / 255.0, v[12] / 255.0, i.number, right);
}
