#include "audio/AudioDsp.h"
#include <algorithm>
#include <cmath>

namespace sd::dsp {

StereoGain equalPowerPan(float pan) {
    const float p = math::clamp(pan, -1.0f, 1.0f);
    const float theta = (p + 1.0f) * (math::kPi * 0.25f);
    return {std::cos(theta), std::sin(theta)};
}

float distanceGain(Rolloff rolloff, float distance, float minDistance, float maxDistance) {
    const float minD = std::max(minDistance, 1e-3f);
    const float maxD = std::max(maxDistance, minD + 1e-3f);
    const float d = std::max(distance, 0.0f);
    if (d <= minD) return 1.0f;
    if (d >= maxD) return 0.0f;
    switch (rolloff) {
    case Rolloff::Linear: return 1.0f - (d - minD) / (maxD - minD);
    case Rolloff::Exponential:
    case Rolloff::Inverse: {
        float g = minD / d;
        if (rolloff == Rolloff::Exponential) g *= g;
        // Fade out over the last 10% of the range so the sound really ends at maxDistance.
        const float fadeStart = maxD - 0.1f * (maxD - minD);
        if (d > fadeStart) g *= (maxD - d) / (maxD - fadeStart);
        return g;
    }
    }
    return 0.0f;
}

float dopplerRatio(const vec3& listenerPos, const vec3& listenerVel, const vec3& sourcePos, const vec3& sourceVel,
                   float dopplerFactor, float speedOfSound) {
    if (dopplerFactor <= 0.0f || speedOfSound <= 0.0f) return 1.0f;
    const vec3 rel = sourcePos - listenerPos;
    const float dist = glm::length(rel);
    if (dist < 1e-4f) return 1.0f;
    const vec3 u = rel / dist; // listener -> source
    const float limit = speedOfSound * 0.5f;
    // Listener moving toward the source and source moving away are both positive.
    const float vl = math::clamp(glm::dot(listenerVel, u) * dopplerFactor, -limit, limit);
    const float vs = math::clamp(glm::dot(sourceVel, u) * dopplerFactor, -limit, limit);
    return (speedOfSound + vl) / (speedOfSound + vs);
}

float airAbsorptionCutoff(float distance, float amount) {
    if (amount <= 0.0f) return 22000.0f;
    // About 13 kHz at 20 m, 7.3 kHz at 50 m, 4.4 kHz at 100 m.
    return 22000.0f / (1.0f + std::max(distance, 0.0f) * amount / 30.0f);
}

float lowPassCoefficient(float cutoffHz, float sampleRate) {
    if (sampleRate <= 0.0f || cutoffHz >= 0.45f * sampleRate) return 1.0f;
    return 1.0f - std::exp(-math::kTau * std::max(cutoffHz, 10.0f) / sampleRate);
}

float softClip(float x) {
    if (!std::isfinite(x)) return 0.0f;
    const float a = std::abs(x);
    if (a <= 0.9f) return x;
    const float y = 0.9f + 0.0999f * std::tanh((a - 0.9f) / 0.1f); // tops out just below 1
    return x < 0.0f ? -y : y;
}

// --- Limiter ---------------------------------------------------------------------------

void Limiter::init(float sampleRate, float threshold, float releaseSeconds) {
    m_threshold = math::clamp(threshold, 0.1f, 0.95f);
    m_release = std::exp(-1.0f / (std::max(releaseSeconds, 1e-3f) * std::max(sampleRate, 1.0f)));
    m_gain = 1.0f;
}

void Limiter::process(float* stereo, int frames) {
    for (int i = 0; i < frames; ++i) {
        float& l = stereo[2 * i];
        float& r = stereo[2 * i + 1];
        if (!std::isfinite(l)) l = 0.0f;
        if (!std::isfinite(r)) r = 0.0f;
        const float peak = std::max(std::abs(l), std::abs(r));
        const float wanted = peak > m_threshold ? m_threshold / peak : 1.0f;
        if (wanted < m_gain) m_gain = wanted; // instant attack: no peak gets through
        else m_gain = wanted + (m_gain - wanted) * m_release;
        l = softClip(l * m_gain);
        r = softClip(r * m_gain);
    }
}

// --- Reverb ------------------------------------------------------------------------------

namespace {
// Freeverb's tunings at 44.1 kHz; the right channel is offset for width.
constexpr int kCombTuning[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
constexpr int kAllpassTuning[4] = {556, 441, 341, 225};
constexpr int kStereoSpread = 23;
constexpr float kInputGain = 0.015f;

inline float flushDenormal(float v) { return std::abs(v) < 1e-20f ? 0.0f : v; }
} // namespace

void Reverb::init(float sampleRate) {
    m_sampleRate = std::max(sampleRate, 8000.0f);
    const float scale = m_sampleRate / 44100.0f;
    for (int ch = 0; ch < 2; ++ch) {
        const int spread = ch * kStereoSpread;
        for (int i = 0; i < kCombs; ++i) {
            const size_t len = static_cast<size_t>(std::max(1.0f, (kCombTuning[i] + spread) * scale));
            m_combs[ch][i].buffer.assign(len, 0.0f);
            m_combs[ch][i].index = 0;
            m_combs[ch][i].store = 0.0f;
        }
        for (int i = 0; i < kAllpasses; ++i) {
            const size_t len = static_cast<size_t>(std::max(1.0f, (kAllpassTuning[i] + spread) * scale));
            m_allpasses[ch][i].buffer.assign(len, 0.0f);
            m_allpasses[ch][i].index = 0;
        }
    }
    setParams(m_params);
}

void Reverb::setParams(const ReverbParams& params) {
    m_params.decay = math::clamp(params.decay, 0.1f, 20.0f);
    m_params.wet = math::clamp(params.wet, 0.0f, 1.0f);
    m_params.damping = math::clamp(params.damping, 0.0f, 1.0f);
    m_damp = m_params.damping * 0.4f;
    // Each comb's feedback so that its echoes fall by 60 dB over `decay` seconds.
    for (auto& channel : m_combs)
        for (Comb& c : channel) {
            if (c.buffer.empty()) continue;
            const float loopSeconds = static_cast<float>(c.buffer.size()) / m_sampleRate;
            c.feedback = std::min(0.98f, std::pow(0.001f, loopSeconds / m_params.decay));
        }
}

void Reverb::clear() {
    for (auto& channel : m_combs)
        for (Comb& c : channel) {
            std::fill(c.buffer.begin(), c.buffer.end(), 0.0f);
            c.store = 0.0f;
        }
    for (auto& channel : m_allpasses)
        for (Allpass& a : channel) std::fill(a.buffer.begin(), a.buffer.end(), 0.0f);
}

void Reverb::process(const float* monoIn, float* stereoOut, int frames) {
    if (m_combs[0][0].buffer.empty()) return; // not initialised
    const float wet = m_params.wet * 3.0f; // Freeverb's wet scale
    const float damp1 = m_damp, damp2 = 1.0f - m_damp;
    for (int i = 0; i < frames; ++i) {
        const float input = monoIn[i] * kInputGain;
        float out[2];
        for (int ch = 0; ch < 2; ++ch) {
            float acc = 0.0f;
            for (Comb& c : m_combs[ch]) {
                const float y = c.buffer[c.index];
                c.store = flushDenormal(y * damp2 + c.store * damp1);
                c.buffer[c.index] = input + c.store * c.feedback;
                if (++c.index >= c.buffer.size()) c.index = 0;
                acc += y;
            }
            for (Allpass& a : m_allpasses[ch]) {
                const float b = a.buffer[a.index];
                a.buffer[a.index] = flushDenormal(acc + b * 0.5f);
                acc = b - acc;
                if (++a.index >= a.buffer.size()) a.index = 0;
            }
            out[ch] = acc;
        }
        // Mostly each channel's own tail, a little of the other for a wide but coherent image.
        stereoOut[2 * i] += wet * (out[0] * 0.85f + out[1] * 0.15f);
        stereoOut[2 * i + 1] += wet * (out[1] * 0.85f + out[0] * 0.15f);
    }
}

} // namespace sd::dsp
