#pragma once
// Audio DSP building blocks used by the mixer (audio/Mixer.h) and the 3D voice
// code in Audio: pan law, distance curves, doppler, filters, limiter and reverb.
// Plain functions and small classes on float buffers, so they can be tested
// without an audio device.
#include "core/Types.h"
#include "math/Math.h"
#include <vector>

namespace sd {

// How a 3D sound gets quieter with distance. Every curve is 1 up to minDistance
// and reaches 0 at maxDistance.
enum class Rolloff : u8 {
    Inverse,     // minDistance / d (natural; most sounds), faded out over the last 10% before max
    Linear,      // straight line from 1 at minDistance to 0 at maxDistance
    Exponential, // (minDistance / d)^2: falls off quickly, for small close-up sounds
};

// Reverb settings; ReverbZone components blend between these.
struct ReverbParams {
    float decay = 1.5f;   // seconds for the tail to fall by 60 dB
    float wet = 0.0f;     // 0 = dry, 1 = full reverb return
    float damping = 0.5f; // 0 = bright tail, 1 = dark tail (high frequencies die first)
};

namespace dsp {

inline constexpr float kSpeedOfSound = 343.0f; // m/s

struct StereoGain {
    float left = 1.0f;
    float right = 1.0f;
};

// Equal-power pan law: pan -1 = hard left, 0 = centre (both -3 dB), 1 = hard right.
// left^2 + right^2 == 1 everywhere.
StereoGain equalPowerPan(float pan);

// Gain 0..1 for a sound `distance` metres away (see Rolloff).
float distanceGain(Rolloff rolloff, float distance, float minDistance, float maxDistance);

// Pitch ratio heard by the listener (>1 approaching, <1 receding). dopplerFactor
// scales the effect (0 = off). Velocities in m/s.
float dopplerRatio(const vec3& listenerPos, const vec3& listenerVel, const vec3& sourcePos, const vec3& sourceVel,
                   float dopplerFactor, float speedOfSound = kSpeedOfSound);

// Low-pass cutoff (Hz) that air absorption leaves at `distance` metres; amount
// scales the effect (0 = none: 22 kHz everywhere).
float airAbsorptionCutoff(float distance, float amount = 1.0f);

// Coefficient of a one-pole low-pass at cutoffHz (1 = passes everything).
float lowPassCoefficient(float cutoffHz, float sampleRate);

// Two cascaded one-pole low-passes (12 dB per octave). Set `a` with lowPassCoefficient.
struct LowPass {
    float a = 1.0f;
    float z1 = 0.0f;
    float z2 = 0.0f;
    float process(float x) {
        z1 += a * (x - z1);
        z2 += a * (z1 - z2);
        return z2;
    }
    void reset() { z1 = z2 = 0.0f; }
};

// Soft clip: identity up to 0.9, then bends smoothly toward (but never reaches) 1.
// NaN and infinity become 0.
float softClip(float x);

// Master-bus peak limiter: instant attack, smooth release, then softClip, so the
// output never reaches full scale.
class Limiter {
public:
    void init(float sampleRate, float threshold = 0.89f, float releaseSeconds = 0.15f);
    // Interleaved stereo, in place.
    void process(float* stereo, int frames);
    float gain() const { return m_gain; } // current gain reduction (1 = none)

private:
    float m_threshold = 0.89f;
    float m_release = 0.999f;
    float m_gain = 1.0f;
};

// Freeverb-style reverb (8 parallel damped combs into 4 series all-passes per
// channel). Buffers are allocated by init(), never while processing.
class Reverb {
public:
    void init(float sampleRate);
    // Takes effect at once; the mixer smooths the values it passes in.
    void setParams(const ReverbParams& params);
    const ReverbParams& params() const { return m_params; }
    // Adds the reverberated mono input to interleaved stereo `out` (scaled by wet).
    void process(const float* monoIn, float* stereoOut, int frames);
    void clear();

private:
    struct Comb {
        std::vector<float> buffer;
        size_t index = 0;
        float store = 0.0f;
        float feedback = 0.5f;
    };
    struct Allpass {
        std::vector<float> buffer;
        size_t index = 0;
    };
    static constexpr int kCombs = 8;
    static constexpr int kAllpasses = 4;
    Comb m_combs[2][kCombs];
    Allpass m_allpasses[2][kAllpasses];
    float m_sampleRate = 48000.0f;
    float m_damp = 0.2f;
    ReverbParams m_params;
};

} // namespace dsp
} // namespace sd
