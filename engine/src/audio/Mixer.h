#pragma once
// Software mixer behind Audio: a fixed set of voice slots mixed into five buses,
// a reverb aux send and a limited master, in float32 stereo. Audio drives it from
// the main thread and renders it from SDL's audio callback; tests render it into
// plain buffers. It never allocates after construction.
//
// Not thread-safe by itself: Audio serialises every call with a mutex that the
// audio callback holds only while one block (kBlock frames) is mixed.
#include "audio/AudioDsp.h"
#include "core/Types.h"
#include <array>
#include <string_view>
#include <vector>

namespace sd {

// Mixer buses. Every voice plays on one of Music, Ambience, Sfx or Voice (dialogue
// and UI); those and the reverb return sum into Master.
enum class Bus : u8 { Master, Music, Ambience, Sfx, Voice, Count };
inline constexpr int kBusCount = static_cast<int>(Bus::Count);

// "master", "music", "ambience", "sfx", "voice".
const char* busName(Bus bus);
// Case-insensitive; also accepts "ui" and "dialogue" for Voice. False if unknown.
bool busFromName(std::string_view name, Bus& out);

// What one slot plays, as of the next block. Gains and rate are ramped across a
// block, so changing them every frame never clicks.
struct MixerVoiceParams {
    float gainLeft = 1.0f;
    float gainRight = 1.0f;
    float rate = 1.0f;          // source frames per output frame (resampling * pitch * doppler)
    float lowPassHz = 22000.0f; // >= ~0.45 * sample rate: no filtering
    float reverbSend = 0.0f;    // amount of the voice sent to the reverb
    Bus bus = Bus::Sfx;
    bool loop = false;
    bool spatial = false;       // stereo sources are folded to mono and panned
};

class Mixer {
public:
    static constexpr int kBlock = 256; // frames mixed per step (ramps run over one block)

    Mixer(int sampleRate, int slotCount);
    int sampleRate() const { return m_sampleRate; }
    int slotCount() const { return static_cast<int>(m_slots.size()); }

    // A free slot (not playing, not fading out), or -1.
    int findFreeSlot() const;
    // Start playing interleaved float samples (1 or 2 channels) from `startFrame`.
    // The data must stay alive until slotBusy() returns false.
    void start(int slot, const float* samples, i64 frames, int channels, double startFrame,
               const MixerVoiceParams& params);
    void setParams(int slot, const MixerVoiceParams& params);
    // Fade out over one block, then free the slot (at once if it is already silent).
    void release(int slot);
    // Playing or still fading out (its data is still read).
    bool slotBusy(int slot) const;
    // Reached the end of a non-looping sound (cleared by start()).
    bool slotEnded(int slot) const;
    // Read position in source frames.
    double slotPosition(int slot) const;

    // Linear gain per bus (mute = 0); ramped per block.
    void setBusGain(Bus bus, float gain);
    float busGain(Bus bus) const { return m_busTarget[static_cast<size_t>(bus)]; }
    // Smoothed toward these per block.
    void setReverb(const ReverbParams& params) { m_reverbTarget = params; }
    const ReverbParams& reverb() const { return m_reverbCurrent; }

    // Mix `frames` frames of interleaved stereo into out (overwrites it).
    void render(float* out, int frames);

    float peak() const { return m_peak; }           // largest output sample of the last render
    float limiterGain() const { return m_limiter.gain(); }

    // Level meters: the largest sample and the mean square of each bus's output (after
    // its gain; Master = the final output) since the last call, which resets them.
    // frames = 0 when nothing was rendered since then.
    struct BusLevels {
        std::array<float, kBusCount> peak{};
        std::array<float, kBusCount> meanSquare{};
        i64 frames = 0;
    };
    BusLevels takeBusLevels();

private:
    enum class SlotState : u8 { Free, Playing, Releasing };
    struct Slot {
        SlotState state = SlotState::Free;
        bool ended = false;
        const float* data = nullptr;
        i64 frames = 0;
        int channels = 1;
        double position = 0.0;
        MixerVoiceParams target;
        float gainLeft = 0.0f, gainRight = 0.0f; // current (ramped)
        float rate = 1.0f;
        float lowPassA = 1.0f;
        dsp::LowPass filterLeft, filterRight;
    };
    void renderBlock(float* out, int frames);
    void mixSlot(Slot& slot, int frames);

    int m_sampleRate;
    std::vector<Slot> m_slots;
    std::array<float, kBusCount> m_busTarget{};
    std::array<float, kBusCount> m_busCurrent{};
    std::array<std::array<float, kBlock * 2>, kBusCount> m_busBuffers{};
    std::array<float, kBlock> m_send{};
    ReverbParams m_reverbTarget{};
    ReverbParams m_reverbCurrent{};
    dsp::Reverb m_reverb;
    dsp::Limiter m_limiter;
    float m_peak = 0.0f;
    std::array<float, kBusCount> m_meterPeak{};
    std::array<double, kBusCount> m_meterSum{};
    i64 m_meterFrames = 0;
};

} // namespace sd
