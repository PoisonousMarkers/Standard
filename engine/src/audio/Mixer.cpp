#include "audio/Mixer.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace sd {

const char* busName(Bus bus) {
    switch (bus) {
    case Bus::Master: return "master";
    case Bus::Music: return "music";
    case Bus::Ambience: return "ambience";
    case Bus::Sfx: return "sfx";
    case Bus::Voice: return "voice";
    case Bus::Count: break;
    }
    return "?";
}

bool busFromName(std::string_view name, Bus& out) {
    std::string lower(name);
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (int i = 0; i < kBusCount; ++i) {
        if (lower == busName(static_cast<Bus>(i))) {
            out = static_cast<Bus>(i);
            return true;
        }
    }
    if (lower == "ui" || lower == "dialogue") {
        out = Bus::Voice;
        return true;
    }
    return false;
}

Mixer::Mixer(int sampleRate, int slotCount) : m_sampleRate(std::max(sampleRate, 8000)) {
    m_slots.resize(static_cast<size_t>(std::max(slotCount, 1)));
    m_busTarget.fill(1.0f);
    m_busCurrent.fill(1.0f);
    m_reverb.init(static_cast<float>(m_sampleRate));
    m_limiter.init(static_cast<float>(m_sampleRate));
}

int Mixer::findFreeSlot() const {
    for (size_t i = 0; i < m_slots.size(); ++i)
        if (m_slots[i].state == SlotState::Free) return static_cast<int>(i);
    return -1;
}

namespace {
// An entity at a NaN position ends up here as a NaN gain or rate. A NaN rate would read outside
// the sound, and one NaN sample stays in the reverb for good.
MixerVoiceParams finite(MixerVoiceParams p) {
    if (!std::isfinite(p.gainLeft)) p.gainLeft = 0.0f;
    if (!std::isfinite(p.gainRight)) p.gainRight = 0.0f;
    if (!std::isfinite(p.rate)) p.rate = 1.0f;
    if (!std::isfinite(p.lowPassHz)) p.lowPassHz = 22000.0f;
    if (!std::isfinite(p.reverbSend)) p.reverbSend = 0.0f;
    return p;
}
} // namespace

void Mixer::start(int slot, const float* samples, i64 frames, int channels, double startFrame,
                  const MixerVoiceParams& requested) {
    const MixerVoiceParams params = finite(requested);
    Slot& s = m_slots[static_cast<size_t>(slot)];
    s = Slot{};
    s.state = SlotState::Playing;
    s.data = samples;
    s.frames = frames;
    s.channels = channels == 2 ? 2 : 1;
    s.position = std::clamp(std::isfinite(startFrame) ? startFrame : 0.0, 0.0, static_cast<double>(std::max<i64>(frames - 1, 0)));
    s.target = params;
    s.rate = params.rate;
    s.lowPassA = dsp::lowPassCoefficient(params.lowPassHz, static_cast<float>(m_sampleRate));
    // From the start of a sound the first sample is the attack: play it at full gain.
    // Resumed mid-sound (a virtual voice coming back): ramp up from silence.
    if (startFrame <= 0.0) {
        s.gainLeft = params.gainLeft;
        s.gainRight = params.gainRight;
    }
}

void Mixer::setParams(int slot, const MixerVoiceParams& params) {
    Slot& s = m_slots[static_cast<size_t>(slot)];
    if (s.state == SlotState::Playing) s.target = finite(params);
}

void Mixer::release(int slot) {
    Slot& s = m_slots[static_cast<size_t>(slot)];
    if (s.state != SlotState::Playing) return;
    // Already faded to silence by the caller (the last target is 0): nothing left to fade,
    // let go of the data now. At most the last step of that fade is cut.
    if (std::abs(s.target.gainLeft) < 1e-6f && std::abs(s.target.gainRight) < 1e-6f) {
        s.state = SlotState::Free;
        s.data = nullptr;
    } else {
        s.state = SlotState::Releasing;
    }
}

bool Mixer::slotBusy(int slot) const { return m_slots[static_cast<size_t>(slot)].state != SlotState::Free; }
bool Mixer::slotEnded(int slot) const { return m_slots[static_cast<size_t>(slot)].ended; }
double Mixer::slotPosition(int slot) const { return m_slots[static_cast<size_t>(slot)].position; }

void Mixer::setBusGain(Bus bus, float gain) { m_busTarget[static_cast<size_t>(bus)] = std::max(0.0f, gain); }

void Mixer::render(float* out, int frames) {
    while (frames > 0) {
        const int n = std::min(frames, kBlock);
        renderBlock(out, n);
        out += 2 * n;
        frames -= n;
    }
}

void Mixer::mixSlot(Slot& s, int n) {
    const bool releasing = s.state == SlotState::Releasing;
    const float targetL = releasing ? 0.0f : s.target.gainLeft;
    const float targetR = releasing ? 0.0f : s.target.gainRight;
    const float inv = 1.0f / static_cast<float>(n);
    const float stepL = (targetL - s.gainLeft) * inv;
    const float stepR = (targetR - s.gainRight) * inv;
    const float targetRate = std::clamp(s.target.rate, 0.01f, 16.0f);
    const float stepRate = (targetRate - s.rate) * inv;
    // Filter cutoff: halfway toward the target each block (about 10 ms to settle).
    const float targetA = dsp::lowPassCoefficient(s.target.lowPassHz, static_cast<float>(m_sampleRate));
    s.lowPassA += (targetA - s.lowPassA) * 0.5f;
    const bool filtered = s.lowPassA < 0.999f;
    s.filterLeft.a = s.filterRight.a = s.lowPassA;
    if (!filtered) {
        s.filterLeft.reset();
        s.filterRight.reset();
    }

    const size_t busIndex = static_cast<size_t>(s.target.bus);
    float* bus = m_busBuffers[busIndex].data();
    const float send = s.target.reverbSend * (busIndex == 0 ? 1.0f : m_busCurrent[busIndex]);
    const bool stereo = s.channels == 2;
    const bool foldToMono = stereo && s.target.spatial;
    const i64 frames = s.frames;
    const float* data = s.data;
    float gl = s.gainLeft, gr = s.gainRight, rate = s.rate;
    double pos = s.position;

    for (int i = 0; i < n; ++i) {
        gl += stepL;
        gr += stepR;
        rate += stepRate;
        const i64 i0 = static_cast<i64>(pos);
        const float frac = static_cast<float>(pos - static_cast<double>(i0));
        i64 i1 = i0 + 1;
        bool haveNext = true;
        if (i1 >= frames) {
            if (s.target.loop) i1 = 0;
            else haveNext = false;
        }
        float left, right;
        if (stereo) {
            const float a0 = data[2 * i0], b0 = data[2 * i0 + 1];
            const float a1 = haveNext ? data[2 * i1] : 0.0f, b1 = haveNext ? data[2 * i1 + 1] : 0.0f;
            left = a0 + (a1 - a0) * frac;
            right = b0 + (b1 - b0) * frac;
            if (foldToMono) left = right = 0.5f * (left + right);
        } else {
            const float a0 = data[i0];
            const float a1 = haveNext ? data[i1] : 0.0f;
            left = right = a0 + (a1 - a0) * frac;
        }
        if (filtered) {
            left = s.filterLeft.process(left);
            right = (stereo && !foldToMono) ? s.filterRight.process(right) : left;
        }
        const float outL = left * gl, outR = right * gr;
        bus[2 * i] += outL;
        bus[2 * i + 1] += outR;
        m_send[static_cast<size_t>(i)] += 0.5f * (outL + outR) * send;

        pos += rate;
        if (pos >= static_cast<double>(frames)) {
            if (s.target.loop && frames > 0) {
                pos = std::fmod(pos, static_cast<double>(frames));
            } else {
                s.state = SlotState::Free;
                s.ended = true;
                s.data = nullptr;
                s.position = static_cast<double>(frames);
                return;
            }
        }
    }
    s.gainLeft = gl;
    s.gainRight = gr;
    s.rate = targetRate;
    s.position = pos;
    if (releasing) {
        s.state = SlotState::Free;
        s.data = nullptr;
    }
}

void Mixer::renderBlock(float* out, int n) {
    for (auto& b : m_busBuffers) std::fill(b.begin(), b.begin() + 2 * n, 0.0f);
    std::fill(m_send.begin(), m_send.begin() + n, 0.0f);

    for (Slot& s : m_slots)
        if (s.state != SlotState::Free && s.data) mixSlot(s, n);

    // Sub-buses into the master buffer, each with its gain ramped across the block.
    float* master = m_busBuffers[0].data();
    const float inv = 1.0f / static_cast<float>(n);
    for (size_t b = 1; b < static_cast<size_t>(kBusCount); ++b) {
        const float* src = m_busBuffers[b].data();
        float g = m_busCurrent[b];
        const float step = (m_busTarget[b] - g) * inv;
        float busPeak = m_meterPeak[b];
        double sum = 0.0;
        for (int i = 0; i < n; ++i) {
            g += step;
            const float l = src[2 * i] * g, r = src[2 * i + 1] * g;
            master[2 * i] += l;
            master[2 * i + 1] += r;
            busPeak = std::max(busPeak, std::max(std::abs(l), std::abs(r)));
            sum += 0.5 * (static_cast<double>(l) * l + static_cast<double>(r) * r);
        }
        m_meterPeak[b] = busPeak;
        m_meterSum[b] += sum;
        m_busCurrent[b] = m_busTarget[b];
    }

    // Reverb return (its settings glide toward the target, about 50 ms per step).
    const float k = 0.1f;
    m_reverbCurrent.decay += (m_reverbTarget.decay - m_reverbCurrent.decay) * k;
    m_reverbCurrent.wet += (m_reverbTarget.wet - m_reverbCurrent.wet) * k;
    m_reverbCurrent.damping += (m_reverbTarget.damping - m_reverbCurrent.damping) * k;
    m_reverb.setParams(m_reverbCurrent);
    m_reverb.process(m_send.data(), master, n);

    // Master gain, limiter, output.
    float g = m_busCurrent[0];
    const float step = (m_busTarget[0] - g) * inv;
    for (int i = 0; i < n; ++i) {
        g += step;
        out[2 * i] = master[2 * i] * g;
        out[2 * i + 1] = master[2 * i + 1] * g;
    }
    m_busCurrent[0] = m_busTarget[0];
    m_limiter.process(out, n);
    float peak = 0.0f;
    double sum = 0.0;
    for (int i = 0; i < 2 * n; ++i) {
        peak = std::max(peak, std::abs(out[i]));
        sum += 0.5 * static_cast<double>(out[i]) * out[i];
    }
    m_peak = peak;
    m_meterPeak[0] = std::max(m_meterPeak[0], peak);
    m_meterSum[0] += sum;
    m_meterFrames += n;
}

Mixer::BusLevels Mixer::takeBusLevels() {
    BusLevels levels;
    levels.frames = m_meterFrames;
    for (size_t b = 0; b < static_cast<size_t>(kBusCount); ++b) {
        levels.peak[b] = m_meterPeak[b];
        levels.meanSquare[b] = m_meterFrames > 0 ? static_cast<float>(m_meterSum[b] / static_cast<double>(m_meterFrames)) : 0.0f;
    }
    m_meterPeak.fill(0.0f);
    m_meterSum.fill(0.0);
    m_meterFrames = 0;
    return levels;
}

} // namespace sd
