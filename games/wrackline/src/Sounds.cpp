#include "Sounds.h"
#include "Steps.h"
#include "GunKinds.h"
#include "Hud.h" // Mark
#include <algorithm>
#include <array>
#include <cstring>
#include <map>

namespace wl {

namespace {

constexpr int kRate = 44100;
constexpr size_t kFxCount = static_cast<size_t>(Fx::PlayerDown) + 1;
constexpr size_t kMarkCount = static_cast<size_t>(Mark::Kill) + 1;
constexpr int kMostValues = 24; // weapons, robot kinds and grounds an event can tell apart

// The names sounds.json uses. An event that is not here keeps its made-up sound.
constexpr std::pair<Fx, const char*> kFxNames[] = {
    {Fx::MuzzleFlash, "MuzzleFlash"}, {Fx::RobotMuzzle, "RobotMuzzle"}, {Fx::WallHit, "WallHit"}, {Fx::PlateHit, "PlateHit"},
    {Fx::PlateBreak, "PlateBreak"}, {Fx::CoreHit, "CoreHit"}, {Fx::WeakHit, "WeakHit"}, {Fx::PartBreak, "PartBreak"}, {Fx::Tear, "Tear"},
    {Fx::RobotDown, "RobotDown"}, {Fx::RobotFall, "RobotFall"}, {Fx::RobotWarning, "RobotWarning"}, {Fx::BarrelsSpin, "BarrelsSpin"},
    {Fx::PulseCharge, "PulseCharge"}, {Fx::RobotPulse, "RobotPulse"}, {Fx::RailCharge, "RailCharge"}, {Fx::RailLocked, "RailLocked"},
    {Fx::Rail, "Rail"}, {Fx::Lob, "Lob"}, {Fx::Shell, "Shell"}, {Fx::RobotNotice, "RobotNotice"}, {Fx::RobotHostile, "RobotHostile"},
    {Fx::LarkWarning, "LarkWarning"}, {Fx::PlayerHit, "PlayerHit"}, {Fx::Splash, "Splash"}, {Fx::Melee, "Melee"}, {Fx::BoardDown, "BoardDown"},
    {Fx::BoardUp, "BoardUp"}, {Fx::Footstep, "Footstep"}, {Fx::FootLift, "FootLift"}, {Fx::Jump, "Jump"}, {Fx::Land, "Land"}, {Fx::Slide, "Slide"}, {Fx::Climb, "Climb"},
    {Fx::Roll, "Roll"}, {Fx::Stroke, "Stroke"}, {Fx::DryClick, "DryClick"}, {Fx::ReloadStart, "ReloadStart"}, {Fx::MagazineOut, "MagazineOut"},
    {Fx::ReloadHands, "ReloadHands"}, {Fx::MagazineFree, "MagazineFree"}, {Fx::MagazineIn, "MagazineIn"}, {Fx::BoltBack, "BoltBack"}, {Fx::BoltHome, "BoltHome"},
    {Fx::ShellIn, "ShellIn"}, {Fx::ReloadDone, "ReloadDone"}, {Fx::Swap, "Swap"}, {Fx::BandageStart, "BandageStart"}, {Fx::BandageDone, "BandageDone"},
    {Fx::PickUp, "PickUp"}, {Fx::PodUp, "PodUp"}, {Fx::Rocket, "Rocket"}, {Fx::RocketBurst, "RocketBurst"}, {Fx::GadgetThrow, "GadgetThrow"},
    {Fx::GadgetLand, "GadgetLand"}, {Fx::BellStroke, "BellStroke"}, {Fx::FogBurst, "FogBurst"}, {Fx::LimpetPlace, "LimpetPlace"},
    {Fx::LimpetTick, "LimpetTick"}, {Fx::LimpetBlast, "LimpetBlast"}, {Fx::CableCut, "CableCut"}, {Fx::CrateTip, "CrateTip"},
    {Fx::LineFire, "LineFire"}, {Fx::LineHit, "LineHit"}, {Fx::LineTear, "LineTear"}, {Fx::LineLoose, "LineLoose"},
    {Fx::GantryStep, "GantryStep"}, {Fx::GantryRing, "GantryRing"}, {Fx::GantryMissiles, "GantryMissiles"}, {Fx::GantryKneel, "GantryKneel"},
    {Fx::RobotStep, "RobotStep"}, {Fx::PileDriver, "PileDriver"}, {Fx::Unfolds, "Unfolds"},
    {Fx::PlayerDown, "PlayerDown"}};
constexpr std::pair<Mark, const char*> kMarkNames[] = {{Mark::Hit, "Hit"}, {Mark::Plate, "Plate"}, {Mark::PlateBreak, "PlateBreak"},
                                                       {Mark::Weak, "Weak"}, {Mark::PartBreak, "PartBreak"}, {Mark::Kill, "Kill"}};

// A mono clip being mixed together from simple sources.
class Clip {
public:
    Clip(float seconds, u32 seed) : m_samples(static_cast<size_t>(seconds * kRate), 0.0f), m_rng(seed) {}

    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }

    // Filtered noise that starts at `at`, rises over `attack` and halves every `half` seconds.
    // lowPass and highPass in Hz; lowPassEnd > 0 slides the low-pass there over the sound.
    Clip& noise(float at, float attack, float half, float gain, float lowPass, float highPass = 20.0f, float lowPassEnd = 0.0f) {
        float l1 = 0.0f, l2 = 0.0f, h = 0.0f;
        const float hk = pole(highPass);
        each(at, attack, half, [&](float t, float u, float env) {
            (void)t;
            const float k = pole(lowPassEnd > 0.0f ? lowPass * std::pow(lowPassEnd / lowPass, u) : lowPass);
            l1 += (random(-1.0f, 1.0f) - l1) * k;
            l2 += (l1 - l2) * k;
            h += (l2 - h) * hk;
            return (l2 - h) * env * gain;
        });
        return *this;
    }

    // A sine sliding from f0 to f1 over `slide` seconds. `rough` adds harmonics (0 = pure).
    Clip& tone(float at, float attack, float half, float gain, float f0, float f1, float slide, float rough = 0.0f) {
        float phase = 0.0f;
        each(at, attack, half, [&](float t, float, float env) {
            const float f = f0 * std::pow(f1 / f0, math::saturate(t / std::max(slide, 1e-4f)));
            phase += math::kTau * f / kRate;
            float v = std::sin(phase);
            if (rough > 0.0f) v += rough * (0.5f * std::sin(2.0f * phase) + 0.35f * std::sin(3.0f * phase) + 0.2f * std::sin(5.0f * phase));
            return v * env * gain;
        });
        return *this;
    }

    // Struck metal or glass: partials at uneven multiples, the high ones dying first.
    Clip& ring(float at, float base, float half, float gain, std::initializer_list<float> partials) {
        float n = 0.0f;
        for (const float p : partials) {
            tone(at, 0.0008f, half / (1.0f + 0.45f * n), gain / (1.0f + 0.5f * n), base * p, base * p * 0.998f, half);
            n += 1.0f;
        }
        return *this;
    }

    // Soft clipping: louder without going past full scale.
    Clip& drive(float amount) {
        for (float& v : m_samples) v = std::tanh(v * amount);
        return *this;
    }

    SoundRef make(float peak) {
        // Long enough to avoid a click at the end, scaled to the wanted peak.
        const size_t fade = std::min<size_t>(m_samples.size() / 4, kRate / 50);
        for (size_t i = 0; i < fade; ++i) m_samples[m_samples.size() - 1 - i] *= static_cast<float>(i) / static_cast<float>(fade);
        float top = 1e-6f;
        for (const float v : m_samples) top = std::max(top, std::abs(v));
        for (float& v : m_samples) v *= peak / top;
        std::vector<u8> bytes(m_samples.size() * sizeof(float));
        std::memcpy(bytes.data(), m_samples.data(), bytes.size());
        return Audio::fromPcm(SDL_AudioSpec{SDL_AUDIO_F32, 1, kRate}, std::move(bytes));
    }

private:
    static float pole(float hz) { return 1.0f - std::exp(-math::kTau * hz / kRate); }

    // fn(seconds since the start, share of what is left of the clip, envelope) gives a sample.
    template <typename Fn> void each(float at, float attack, float half, Fn&& fn) {
        const size_t first = static_cast<size_t>(at * kRate);
        if (first >= m_samples.size()) return;
        const float length = static_cast<float>(m_samples.size() - first);
        for (size_t i = first; i < m_samples.size(); ++i) {
            const float n = static_cast<float>(i - first), t = n / kRate;
            const float env = t < attack ? t / attack : std::pow(0.5f, (t - attack) / half);
            m_samples[i] += fn(t, n / length, env);
        }
    }

    std::vector<float> m_samples;
    std::mt19937 m_rng;
};

// How each event is played.
struct Mix {
    float volume = 1.0f, nearest = 2.5f, farthest = 40.0f, pitch = 0.04f;
    int priority = 128;
    bool occlusion = false;
};

Mix mixFor(Fx fx) {
    switch (fx) {
    case Fx::MuzzleFlash: return {1.0f, 6.0f, 300.0f, 0.03f, 220};
    case Fx::RobotMuzzle: return {0.5f, 6.0f, 200.0f, 0.05f, 190, true}; // many in a row
    case Fx::WallHit: return {0.45f, 2.5f, 50.0f, 0.12f, 90};
    case Fx::PlateHit: return {0.75f, 8.0f, 120.0f, 0.07f, 170};
    case Fx::PlateBreak: return {1.0f, 12.0f, 160.0f, 0.03f, 210};
    case Fx::CoreHit: return {0.6f, 8.0f, 90.0f, 0.10f, 150};
    case Fx::WeakHit: return {0.9f, 10.0f, 140.0f, 0.06f, 200};
    case Fx::PartBreak: return {0.95f, 10.0f, 140.0f, 0.05f, 200};
    case Fx::Tear: return {0.65f, 7.0f, 90.0f, 0.10f, 165};
    case Fx::RobotDown: return {0.8f, 8.0f, 120.0f, 0.03f, 190};
    case Fx::RobotFall: return {0.85f, 6.0f, 90.0f, 0.06f, 170};
    case Fx::RobotWarning: return {0.75f, 10.0f, 90.0f, 0.0f, 230, true}; // a warning must be heard
    case Fx::BarrelsSpin: return {0.8f, 10.0f, 90.0f, 0.0f, 230, true}; // so must this one
    case Fx::RailCharge: return {0.95f, 16.0f, 200.0f, 0.0f, 235, true};
    case Fx::RailLocked: return {0.9f, 16.0f, 200.0f, 0.0f, 240, true};
    case Fx::Rail: return {1.0f, 20.0f, 300.0f, 0.02f, 235};
    case Fx::Lob: return {0.8f, 10.0f, 160.0f, 0.05f, 200};
    case Fx::Shell: return {1.0f, 12.0f, 200.0f, 0.05f, 230};
    case Fx::PulseCharge: return {0.8f, 8.0f, 70.0f, 0.02f, 230, true};
    case Fx::RobotPulse: return {0.7f, 6.0f, 120.0f, 0.04f, 190, true};
    case Fx::RobotNotice: return {0.5f, 6.0f, 60.0f, 0.03f, 180, true};
    case Fx::RobotHostile: return {0.75f, 8.0f, 90.0f, 0.02f, 215, true};
    case Fx::LarkWarning: return {0.9f, 14.0f, 160.0f, 0.02f, 230, true};
    case Fx::PodUp: return {0.95f, 16.0f, 160.0f, 0.0f, 232, true}; // the only warning you hear before nine rockets
    case Fx::Rocket: return {0.6f, 9.0f, 200.0f, 0.06f, 195, true}; // nine in a second
    case Fx::RocketBurst: return {0.75f, 8.0f, 160.0f, 0.08f, 205};
    case Fx::GantryStep: return {1.0f, 25.0f, 300.0f, 0.05f, 200}; // felt before it is seen
    case Fx::GantryRing: return {1.0f, 18.0f, 160.0f, 0.0f, 240, true}; // the warning for the beam and for all eighteen
    case Fx::GantryMissiles: return {0.9f, 18.0f, 250.0f, 0.02f, 230, true};
    case Fx::GantryKneel: return {1.0f, 20.0f, 250.0f, 0.03f, 225};
    case Fx::RobotStep: return {0.8f, 6.0f, 80.0f, 0.07f, 125};
    case Fx::PileDriver: return {1.0f, 14.0f, 200.0f, 0.03f, 228};
    case Fx::Unfolds: return {0.9f, 9.0f, 90.0f, 0.02f, 230, true};
    case Fx::PlayerHit: return {0.8f, 4.0f, 30.0f, 0.06f, 235};
    case Fx::Splash: return {0.6f, 3.0f, 40.0f, 0.08f, 130};
    case Fx::Melee: return {0.8f, 4.0f, 50.0f, 0.05f, 200};
    case Fx::BoardDown: return {0.6f, 5.0f, 90.0f, 0.04f, 130};
    case Fx::BoardUp: return {0.4f, 5.0f, 60.0f, 0.04f, 110};
    case Fx::Footstep: return {0.30f, 3.0f, 25.0f, 0.08f, 100};
    case Fx::FootLift: return {0.30f, 3.0f, 15.0f, 0.10f, 90};
    case Fx::Jump: return {0.35f, 3.0f, 25.0f, 0.06f, 120};
    case Fx::Land: return {0.55f, 3.0f, 30.0f, 0.06f, 130};
    case Fx::Slide: return {0.50f, 3.0f, 30.0f, 0.05f, 130};
    case Fx::Climb: return {0.40f, 3.0f, 25.0f, 0.05f, 120};
    case Fx::Roll: return {0.45f, 3.0f, 25.0f, 0.06f, 130};
    case Fx::Stroke: return {0.40f, 3.0f, 25.0f, 0.08f, 120};
    case Fx::DryClick: return {0.40f, 3.0f, 15.0f, 0.02f, 180};
    case Fx::ReloadStart: return {0.35f, 3.0f, 15.0f, 0.03f, 150};
    case Fx::MagazineOut: return {0.40f, 3.0f, 15.0f, 0.03f, 150};
    case Fx::ShellIn: return {0.45f, 3.0f, 15.0f, 0.05f, 150};
    case Fx::ReloadDone: return {0.50f, 3.0f, 15.0f, 0.02f, 160};
    case Fx::ReloadHands: return {0.30f, 3.0f, 15.0f, 0.05f, 145};
    case Fx::MagazineFree: return {0.45f, 3.0f, 15.0f, 0.03f, 155};
    case Fx::MagazineIn: return {0.55f, 3.0f, 15.0f, 0.03f, 160};
    case Fx::BoltBack: return {0.45f, 3.0f, 15.0f, 0.03f, 155};
    case Fx::BoltHome: return {0.55f, 3.0f, 15.0f, 0.02f, 160};
    case Fx::Swap: return {0.35f, 3.0f, 15.0f, 0.03f, 140};
    case Fx::BandageStart: return {0.45f, 3.0f, 15.0f, 0.04f, 170};
    case Fx::BandageDone: return {0.45f, 3.0f, 15.0f, 0.02f, 170};
    case Fx::PickUp: return {0.50f, 3.0f, 15.0f, 0.02f, 170};
    case Fx::GadgetThrow: return {0.45f, 3.0f, 20.0f, 0.06f, 150};
    case Fx::GadgetLand: return {0.55f, 4.0f, 40.0f, 0.08f, 140};
    case Fx::BellStroke: return {0.9f, 12.0f, 75.0f, 0.004f, 200}; // still there where a machine just hears it
    case Fx::FogBurst: return {0.8f, 6.0f, 60.0f, 0.03f, 180};
    case Fx::LimpetPlace: return {0.7f, 4.0f, 30.0f, 0.03f, 180};
    case Fx::LimpetTick: return {0.5f, 5.0f, 35.0f, 0.0f, 190};
    case Fx::LimpetBlast: return {1.0f, 12.0f, 200.0f, 0.04f, 230};
    case Fx::CableCut: return {0.9f, 7.0f, 90.0f, 0.04f, 190};
    case Fx::CrateTip: return {0.95f, 7.0f, 90.0f, 0.05f, 190};
    case Fx::LineFire: return {0.7f, 4.0f, 40.0f, 0.04f, 190};
    case Fx::LineHit: return {0.8f, 5.0f, 50.0f, 0.05f, 190};
    case Fx::LineTear: return {0.95f, 7.0f, 80.0f, 0.04f, 200};
    case Fx::LineLoose: return {0.45f, 4.0f, 30.0f, 0.08f, 170};
    case Fx::PlayerDown: return {0.9f, 6.0f, 60.0f, 0.0f, 240};
    }
    return {};
}

SoundRef rifle(u32 s) { // the Halyard: a hard crack with a short tail
    return Clip(0.9f, s).noise(0.0f, 0.0004f, 0.012f, 1.0f, 12000, 900).noise(0.001f, 0.001f, 0.035f, 1.0f, 3200, 150, 700)
        .tone(0.0f, 0.001f, 0.030f, 0.9f, 190, 70, 0.05f).noise(0.03f, 0.02f, 0.13f, 0.22f, 1500, 120, 350).drive(1.8f).make(0.85f);
}
SoundRef shotgun(u32 s) { // the Scupper: low, wide, long
    return Clip(1.5f, s).noise(0.0f, 0.0008f, 0.030f, 1.0f, 6000, 200).noise(0.002f, 0.002f, 0.085f, 1.3f, 1700, 60, 300)
        .tone(0.0f, 0.002f, 0.085f, 1.3f, 110, 38, 0.12f).noise(0.05f, 0.04f, 0.24f, 0.30f, 900, 60, 220).drive(2.0f).make(0.95f);
}
SoundRef pistol(u32 s) { // the Bodkin: one dry, high snap that rings a little
    return Clip(1.1f, s).noise(0.0f, 0.0003f, 0.008f, 1.2f, 15000, 2200).noise(0.001f, 0.001f, 0.045f, 0.8f, 4600, 420, 1100)
        .tone(0.0f, 0.001f, 0.045f, 0.9f, 320, 105, 0.06f).ring(0.004f, 1450, 0.05f, 0.10f, {1.0f, 1.73f})
        .noise(0.05f, 0.03f, 0.20f, 0.17f, 2200, 250, 500).drive(1.6f).make(0.9f);
}
SoundRef robotShot(u32 s) { // flatter and more electric than anything the player fires
    return Clip(0.7f, s).tone(0.0f, 0.001f, 0.045f, 0.9f, 900, 140, 0.09f, 0.6f).noise(0.0f, 0.0008f, 0.025f, 0.7f, 5000, 500)
        .noise(0.03f, 0.02f, 0.11f, 0.16f, 1200, 150, 400).drive(1.4f).make(0.8f);
}
SoundRef step(u32 s) {
    Clip c(0.16f, s);
    const float f = c.random(0.85f, 1.2f);
    return c.noise(0.0f, 0.003f, 0.018f, 0.8f, 1300 * f, 90).tone(0.0f, 0.002f, 0.020f, 0.7f, 120 * f, 62, 0.04f)
        .noise(0.025f, 0.012f, 0.018f, 0.35f, 4200 * f, 900).make(0.7f);
}
SoundRef clatter(u32 s) { // loose parts landing one after another
    Clip c(1.5f, s);
    float at = 0.0f;
    for (int i = 0; i < 11 && at < 1.2f; ++i) {
        const float g = std::pow(0.86f, static_cast<float>(i));
        c.ring(at, c.random(240.0f, 720.0f), c.random(0.03f, 0.08f), 0.5f * g, {1.0f, 1.62f, 2.41f});
        c.noise(at, 0.001f, 0.02f, 0.8f * g, c.random(1500.0f, 4000.0f), 120);
        at += c.random(0.04f, 0.16f);
    }
    return c.tone(0.0f, 0.002f, 0.07f, 0.9f, 95, 42, 0.1f).make(0.85f);
}
SoundRef click(u32 s, float base, float seconds = 0.09f) { // small mechanical part moving
    return Clip(seconds, s).ring(0.0f, base, 0.010f, 0.5f, {1.0f, 1.9f, 3.1f}).noise(0.0f, 0.0005f, 0.006f, 0.9f, 7000, 700).make(0.75f);
}
SoundRef twoClicks(u32 s, float first, float second, float gap) {
    return Clip(gap + 0.12f, s).ring(0.0f, first, 0.010f, 0.4f, {1.0f, 1.9f}).noise(0.0f, 0.0005f, 0.008f, 0.6f, 5000, 500)
        .ring(gap, second, 0.014f, 0.55f, {1.0f, 1.7f, 2.9f}).noise(gap, 0.0005f, 0.010f, 0.9f, 6000, 400).make(0.8f);
}

} // namespace

// The new reload: each gun with a weight of its own. The rifle is solid, the shotgun's drum big and hollow, the pistol small and quick.
struct Heft {
    float pitch, body, tail; // times the pitch; Hz of the thump under it; times how long it rings
};
constexpr std::array<Heft, 3> kHefts{{{1.0f, 150.0f, 1.0f}, {0.72f, 105.0f, 1.5f}, {1.45f, 230.0f, 0.7f}}};

SoundRef hands(u32 s, const Heft& h) { // a glove shifts on the gun
    Clip c(0.22f, s);
    return c.noise(0.0f, 0.03f, 0.03f, 0.6f, 2400 * h.pitch, 350, 1200).noise(0.07f, 0.003f, 0.012f, 0.5f, 1500, 150).tone(0.07f, 0.002f, 0.015f, 0.35f, h.body, 0.7f * h.body, 0.03f).make(0.55f);
}
SoundRef magazineFree(u32 s, const Heft& h) { // the slide of it out of the well, up to the moment it is clear
    return Clip(0.26f, s).ring(0.0f, 1250 * h.pitch, 0.008f * h.tail, 0.55f, {1.0f, 1.9f, 3.1f}).noise(0.0f, 0.0005f, 0.006f, 0.7f, 6000, 700)
        .noise(0.012f, 0.03f, 0.03f * h.tail, 0.40f, 3600 * h.pitch, 800, 1800).make(0.7f);
}
SoundRef magazineIn(u32 s, const Heft& h) { // a palm behind it, then the catch
    return Clip(0.30f, s).tone(0.0f, 0.001f, 0.022f * h.tail, 0.9f, h.body, 0.55f * h.body, 0.05f).noise(0.0f, 0.0006f, 0.012f, 0.9f, 3200 * h.pitch, 200)
        .ring(0.018f, 980 * h.pitch, 0.014f * h.tail, 0.6f, {1.0f, 1.63f, 2.7f}).noise(0.018f, 0.0005f, 0.006f, 0.5f, 7000, 900).make(0.8f);
}
SoundRef boltBack(u32 s, const Heft& h) { // drawn over the spring, and caught
    return Clip(0.24f, s).noise(0.0f, 0.02f, 0.02f, 0.45f, 4200 * h.pitch, 900, 2200).ring(0.028f, 860 * h.pitch, 0.012f * h.tail, 0.6f, {1.0f, 1.74f, 2.9f})
        .noise(0.028f, 0.0005f, 0.008f, 0.7f, 5200, 400).make(0.75f);
}
SoundRef boltHome(u32 s, const Heft& h) { // steel on steel: the gun is loaded
    return Clip(0.34f, s).noise(0.0f, 0.0004f, 0.010f, 1.0f, 7500, 500).ring(0.0f, 720 * h.pitch, 0.022f * h.tail, 0.7f, {1.0f, 1.51f, 2.36f, 3.4f})
        .tone(0.0f, 0.001f, 0.020f, 0.6f, 1.2f * h.body, 0.7f * h.body, 0.04f).drive(1.3f).make(0.85f);
}

struct Sounds::Impl {
    std::array<SoundGroup, kFxCount> fx;
    std::array<SoundGroup, 3> shots; // by gunLike(), and so the reloads
    std::array<std::array<SoundGroup, 3>, 5> reloads; // from Fx::ReloadHands to Fx::BoltHome
    std::array<SoundGroup, kMarkCount> marks;
    std::map<std::pair<Fx, int>, SoundGroup> recorded;
    struct Distant {
        SoundSpec spec;
        SoundGroup middle, far;
    };
    std::map<std::pair<Fx, int>, Distant> distant; // the same recordings from further off
    std::array<SoundGroup, Sounds::kTails> tails; // what the place gives back of a shot, by Tail
    SoundGroup past; // a rail shot going by
    SoundGroup gear; // straps and cloth, with some of your steps
};

void Sounds::build(JobSystem* jobs) {
    m = std::make_shared<Impl>();
    m_making.start(jobs, [m = m] { make(*m); });
    if (!jobs) m_making.finish();
}

void Sounds::make(Impl& all) {
    Impl* const m = &all;
    u32 seed = 1;
    // Several takes of one sound, each from its own random numbers.
    auto takes = [&](int count, auto&& make) {
        SoundGroup g;
        for (int i = 0; i < count; ++i) g.variants.push_back(make(seed++));
        return g;
    };
    auto set = [&](Fx f, int count, auto&& make) { m->fx[static_cast<size_t>(f)] = takes(count, make); };
    auto mark = [&](Mark k, auto&& make) { m->marks[static_cast<size_t>(k)] = takes(1, make); };

    m->shots[kHalyard] = takes(4, rifle);
    m->shots[kScupper] = takes(2, shotgun);
    m->shots[kBodkin] = takes(2, pistol);
    m->fx[static_cast<size_t>(Fx::MuzzleFlash)] = m->shots[kHalyard];
    set(Fx::RobotMuzzle, 3, robotShot);

    // --- Hits ---
    set(Fx::WallHit, 4, [](u32 s) {
        return Clip(0.22f, s).noise(0.0f, 0.0006f, 0.014f, 1.0f, 5200, 500).noise(0.02f, 0.01f, 0.035f, 0.3f, 3000, 900)
            .tone(0.0f, 0.001f, 0.012f, 0.5f, 260, 120, 0.03f).make(0.7f);
    });
    set(Fx::PlateHit, 4, [](u32 s) { // a dull clang that says "not here"
        Clip c(0.32f, s);
        return c.ring(0.0f, c.random(285.0f, 335.0f), 0.030f, 0.8f, {1.0f, 1.47f, 2.09f, 2.56f}).noise(0.0f, 0.0005f, 0.010f, 0.7f, 2600, 200).make(0.8f);
    });
    set(Fx::PlateBreak, 2, [](u32 s) { // a loud, long ring
        return Clip(1.6f, s).ring(0.0f, 523, 0.26f, 0.7f, {1.0f, 1.51f, 2.32f, 3.17f, 4.45f}).noise(0.0f, 0.0005f, 0.030f, 1.0f, 7000, 300)
            .tone(0.0f, 0.001f, 0.05f, 0.8f, 180, 70, 0.08f).drive(1.2f).make(0.9f);
    });
    set(Fx::CoreHit, 3, [](u32 s) {
        return Clip(0.20f, s).tone(0.0f, 0.001f, 0.026f, 1.0f, 170, 75, 0.05f, 0.3f).noise(0.0f, 0.0008f, 0.014f, 0.7f, 1900, 120).make(0.8f);
    });
    set(Fx::WeakHit, 3, [](u32 s) { // glass
        Clip c(0.6f, s);
        c.noise(0.0f, 0.0003f, 0.010f, 0.9f, 14000, 3000);
        for (int i = 0; i < 9; ++i)
            c.ring(i ? c.random(0.004f, 0.13f) : 0.0f, c.random(2300.0f, 5200.0f), c.random(0.02f, 0.06f), i ? 0.22f : 0.6f, {1.0f, 1.58f});
        return c.tone(0.0f, 0.001f, 0.020f, 0.5f, 420, 210, 0.03f).make(0.8f);
    });
    set(Fx::PartBreak, 2, [](u32 s) {
        Clip c(0.9f, s);
        for (int i = 0; i < 14; ++i) c.noise(c.random(0.0f, 0.22f), 0.0005f, c.random(0.006f, 0.02f), c.random(0.3f, 0.9f), c.random(1500.0f, 5000.0f), 200);
        return c.tone(0.0f, 0.001f, 0.09f, 1.0f, 140, 45, 0.12f, 0.5f).ring(0.03f, 390, 0.08f, 0.35f, {1.0f, 1.37f, 2.2f}).drive(1.5f).make(0.9f);
    });

    set(Fx::Tear, 3, [](u32 s) { // a bracket bends, then snaps
        Clip c(0.5f, s);
        const float f = c.random(240.0f, 330.0f);
        c.tone(0.0f, 0.02f, 0.05f, 0.45f, f, f * 1.7f, 0.10f, 0.9f).noise(0.0f, 0.01f, 0.05f, 0.3f, 2600, 500, 300);
        return c.noise(0.10f, 0.0005f, 0.012f, 0.9f, 6000, 700).ring(0.10f, c.random(700.0f, 1100.0f), 0.07f, 0.5f, {1.0f, 1.43f, 2.3f}).drive(1.2f).make(0.7f);
    });

    // --- Robots ---
    set(Fx::RobotDown, 1, [](u32 s) { // motors winding down
        return Clip(1.2f, s).tone(0.0f, 0.02f, 0.30f, 0.7f, 420, 48, 1.0f, 0.5f).tone(0.0f, 0.02f, 0.25f, 0.35f, 637, 70, 1.0f)
            .noise(0.0f, 0.02f, 0.2f, 0.25f, 1500, 200, 200).make(0.75f);
    });
    set(Fx::RobotFall, 3, clatter);
    set(Fx::RobotWarning, 1, [](u32 s) { // rises for as long as the warning lasts
        Clip c(0.62f, s);
        return c.tone(0.0f, 0.50f, 0.06f, 0.7f, 380, 1750, 0.58f, 0.25f).tone(0.0f, 0.55f, 0.05f, 0.35f, 384, 1790, 0.58f).make(0.75f);
    });
    set(Fx::BarrelsSpin, 1, [](u32 s) { // a motor winding up, then the barrels rattle at full speed
        Clip c(0.95f, s);
        c.tone(0.0f, 0.45f, 0.12f, 0.6f, 90, 640, 0.60f, 0.9f).tone(0.0f, 0.50f, 0.12f, 0.35f, 182, 1290, 0.60f, 0.4f).noise(0.0f, 0.50f, 0.15f, 0.3f, 3200, 600, 700);
        for (int i = 0; i < 26; ++i) { // ticks that come ever faster
            const float at = 0.62f * std::sqrt(static_cast<float>(i) / 26.0f) + 0.02f;
            c.noise(at, 0.0004f, 0.004f, 0.35f, 7000, 1800);
        }
        return c.drive(1.2f).make(0.8f);
    });
    set(Fx::RailCharge, 1, [](u32 s) { // a hum that climbs for as long as it charges
        Clip c(1.6f, s);
        return c.tone(0.0f, 1.1f, 0.10f, 0.7f, 55, 420, 1.45f, 0.8f).tone(0.0f, 1.2f, 0.10f, 0.4f, 110, 1240, 1.45f, 0.4f).tone(0.0f, 1.2f, 0.10f, 0.35f, 111, 1262, 1.45f).drive(1.2f).make(0.8f);
    });
    set(Fx::RailLocked, 1, [](u32 s) { // the line stands still: now or never
        return Clip(0.45f, s).tone(0.0f, 0.002f, 0.03f, 0.9f, 1900, 1900, 0.05f, 0.4f).tone(0.12f, 0.002f, 0.30f, 0.8f, 2350, 2350, 0.28f, 0.4f).make(0.7f);
    });
    set(Fx::Rail, 1, [](u32 s) {
        return Clip(1.4f, s).noise(0.0f, 0.0004f, 0.03f, 1.0f, 9000, 300).tone(0.0f, 0.001f, 0.16f, 1.0f, 210, 38, 0.25f, 0.5f).noise(0.01f, 0.004f, 0.28f, 0.6f, 2600, 120).tone(0.0f, 0.001f, 0.09f, 0.5f, 3200, 500, 0.12f).drive(1.6f).make(0.95f);
    });
    set(Fx::Lob, 2, [](u32 s) {
        return Clip(0.5f, s).tone(0.0f, 0.001f, 0.07f, 1.0f, 190, 60, 0.10f).noise(0.0f, 0.001f, 0.05f, 0.6f, 1400, 90).make(0.85f);
    });
    set(Fx::Shell, 2, [](u32 s) {
        return Clip(1.3f, s).noise(0.0f, 0.0006f, 0.10f, 1.0f, 3800, 40).tone(0.0f, 0.001f, 0.18f, 1.0f, 95, 32, 0.25f, 0.4f).noise(0.05f, 0.01f, 0.30f, 0.5f, 900, 40).drive(1.5f).make(0.95f);
    });
    set(Fx::PulseCharge, 1, [](u32 s) { // chirps that climb
        Clip c(0.75f, s);
        for (int i = 0; i < 6; ++i) {
            const float f = 900.0f * std::pow(1.19f, static_cast<float>(i));
            c.tone(0.1f * static_cast<float>(i), 0.004f, 0.035f, 0.35f + 0.07f * static_cast<float>(i), f, 1.35f * f, 0.05f, 0.25f);
        }
        return c.make(0.75f);
    });
    set(Fx::RobotPulse, 2, [](u32 s) { // a slap with a falling whistle
        return Clip(0.40f, s).tone(0.0f, 0.001f, 0.05f, 0.9f, 1500, 160, 0.10f, 0.5f).noise(0.0f, 0.001f, 0.025f, 0.6f, 5000, 500).tone(0.0f, 0.002f, 0.06f, 0.8f, 120, 60, 0.08f).make(0.8f);
    });
    set(Fx::RobotNotice, 2, [](u32 s) {
        return Clip(0.34f, s).tone(0.0f, 0.005f, 0.05f, 0.7f, 620, 930, 0.08f, 0.15f).tone(0.13f, 0.005f, 0.05f, 0.7f, 780, 1170, 0.08f, 0.15f).make(0.65f);
    });
    set(Fx::RobotHostile, 1, [](u32 s) {
        return Clip(0.75f, s).tone(0.0f, 0.004f, 0.16f, 0.6f, 233, 220, 0.4f, 0.9f).tone(0.0f, 0.004f, 0.16f, 0.5f, 329, 311, 0.4f, 0.7f)
            .noise(0.0f, 0.001f, 0.03f, 0.5f, 3500, 300).drive(1.3f).make(0.8f);
    });
    set(Fx::LarkWarning, 1, [](u32 s) { // its fans howl up for as long as the warning lasts
        Clip c(1.1f, s);
        return c.tone(0.0f, 0.65f, 0.12f, 0.6f, 320, 1180, 0.80f, 0.7f).tone(0.0f, 0.65f, 0.12f, 0.45f, 327, 1215, 0.80f, 0.5f)
            .noise(0.0f, 0.60f, 0.16f, 0.35f, 4200, 700, 1200).drive(1.15f).make(0.8f);
    });
    set(Fx::PodUp, 1, [](u32 s) { // a servo lifts the pod, then it locks with a clank; as long as the warning
        Clip c(1.0f, s);
        c.tone(0.0f, 0.03f, 0.22f, 0.40f, 210, 620, 0.30f, 0.8f).tone(0.0f, 0.03f, 0.20f, 0.20f, 424, 1255, 0.30f, 0.3f).noise(0.0f, 0.04f, 0.10f, 0.20f, 3000, 700);
        c.noise(0.33f, 0.0004f, 0.018f, 1.0f, 7500, 350).ring(0.33f, 372, 0.17f, 0.8f, {1.0f, 1.49f, 2.17f, 3.05f, 4.31f}).tone(0.33f, 0.001f, 0.06f, 1.0f, 170, 62, 0.08f);
        c.noise(0.43f, 0.0004f, 0.010f, 0.5f, 6000, 600).ring(0.43f, 655, 0.07f, 0.35f, {1.0f, 1.62f, 2.7f}); // the latch
        return c.drive(1.3f).make(0.9f);
    });
    set(Fx::Rocket, 3, [](u32 s) { // a hard whoosh: a crack, then hissing away
        Clip c(0.42f, s);
        const float f = c.random(0.9f, 1.12f);
        return c.noise(0.0f, 0.0008f, 0.012f, 0.9f, 9000 * f, 700).noise(0.004f, 0.025f, 0.075f, 1.0f, 5200 * f, 380, 1300).tone(0.0f, 0.001f, 0.04f, 0.6f, 210 * f, 85, 0.07f, 0.3f).drive(1.5f).make(0.8f);
    });
    set(Fx::RocketBurst, 3, [](u32 s) { // a dry crack and a thud
        Clip c(0.55f, s);
        const float f = c.random(0.88f, 1.12f);
        return c.noise(0.0f, 0.0004f, 0.011f, 1.0f, 11000 * f, 900).noise(0.001f, 0.001f, 0.045f, 0.8f, 2400 * f, 90, 600).tone(0.0f, 0.001f, 0.06f, 1.1f, 135 * f, 44, 0.09f, 0.3f)
            .noise(0.05f, 0.02f, 0.06f, 0.18f, 3000, 600).drive(1.6f).make(0.9f);
    });
    set(Fx::GantryStep, 2, [](u32 s) { // tonnes set down on wet ground
        return Clip(0.9f, s).tone(0.0f, 0.004f, 0.11f, 1.2f, 74, 31, 0.16f, 0.2f).noise(0.0f, 0.003f, 0.06f, 0.8f, 700, 40, 200).ring(0.03f, 118, 0.16f, 0.25f, {1.0f, 1.61f, 2.4f}).drive(1.4f).make(0.9f);
    });
    set(Fx::GantryRing, 1, [](u32 s) { // climbs for as long as the ring only warns
        return Clip(1.5f, s).tone(0.0f, 1.3f, 0.1f, 0.7f, 90, 540, 1.45f, 0.7f).tone(0.0f, 1.3f, 0.1f, 0.4f, 91, 552, 1.45f, 0.4f).noise(0.0f, 1.2f, 0.1f, 0.3f, 2600, 400).drive(1.3f).make(0.9f);
    });
    set(Fx::GantryMissiles, 1, [](u32 s) { // the hatches of both banks, one after another
        Clip c(0.7f, s);
        for (int i = 0; i < 9; ++i) c.noise(0.05f * static_cast<float>(i), 0.0006f, 0.02f, 0.8f, 6500, 500).ring(0.05f * static_cast<float>(i), c.random(300.0f, 420.0f), 0.05f, 0.4f, {1.0f, 1.7f});
        return c.drive(1.3f).make(0.85f);
    });
    set(Fx::GantryKneel, 1, [](u32 s) { // steel gives, then all of it comes down on its knees
        Clip c(1.8f, s);
        c.noise(0.0f, 0.001f, 0.05f, 1.0f, 5000, 200).ring(0.0f, 190, 0.35f, 0.7f, {1.0f, 1.43f, 2.1f, 3.3f});
        return c.tone(0.85f, 0.006f, 0.18f, 1.3f, 66, 28, 0.25f, 0.2f).noise(0.85f, 0.004f, 0.12f, 0.8f, 900, 40, 200).drive(1.5f).make(0.95f);
    });
    set(Fx::RobotStep, 4, [](u32 s) { // a steel paw set down
        Clip c(0.28f, s);
        const float f = c.random(0.9f, 1.1f);
        return c.tone(0.0f, 0.002f, 0.030f, 1.0f, 128 * f, 58, 0.05f, 0.2f).noise(0.0f, 0.001f, 0.016f, 0.7f, 2600 * f, 180, 700).ring(0.004f, 520 * f, 0.022f, 0.22f, {1.0f, 1.7f, 2.9f}).make(0.75f);
    });
    set(Fx::PileDriver, 2, [](u32 s) { // the air goes, then the pile hits
        return Clip(0.9f, s).noise(0.0f, 0.03f, 0.03f, 0.5f, 5200, 700).tone(0.05f, 0.001f, 0.09f, 1.4f, 118, 32, 0.12f, 0.3f).noise(0.05f, 0.0005f, 0.03f, 1.0f, 7000, 120, 900).ring(0.05f, 236, 0.22f, 0.45f, {1.0f, 1.52f, 2.37f, 3.6f}).drive(1.7f).make(0.95f);
    });
    set(Fx::Unfolds, 1, [](u32 s) { // six catches let go, one motor lifts the lot
        Clip c(1.0f, s);
        for (int i = 0; i < 6; ++i) c.noise(0.035f * static_cast<float>(i), 0.0006f, 0.012f, 0.8f, 6500, 700).ring(0.035f * static_cast<float>(i), c.random(420.0f, 640.0f), 0.03f, 0.35f, {1.0f, 1.9f});
        return c.tone(0.10f, 0.5f, 0.09f, 0.5f, 120, 410, 0.8f, 0.6f).drive(1.2f).make(0.85f);
    });
    set(Fx::Melee, 2, [](u32 s) {
        return Clip(0.5f, s).noise(0.0f, 0.07f, 0.04f, 0.6f, 900, 200, 2600).tone(0.10f, 0.002f, 0.06f, 1.0f, 120, 42, 0.08f).noise(0.10f, 0.001f, 0.03f, 0.8f, 2200, 100).make(0.85f);
    });
    set(Fx::BoardDown, 2, [](u32 s) {
        return Clip(0.45f, s).noise(0.0f, 0.001f, 0.012f, 0.6f, 4000, 300).tone(0.22f, 0.002f, 0.035f, 1.0f, 190, 95, 0.05f, 0.4f).noise(0.22f, 0.001f, 0.022f, 0.7f, 2500, 150).make(0.8f);
    });
    set(Fx::BoardUp, 1, [](u32 s) {
        return Clip(0.35f, s).noise(0.0f, 0.12f, 0.05f, 0.4f, 1800, 500, 3200).ring(0.22f, 640, 0.016f, 0.6f, {1.0f, 1.8f, 2.7f}).make(0.65f);
    });

    // --- The player ---
    set(Fx::PlayerHit, 3, [](u32 s) {
        return Clip(0.35f, s).tone(0.0f, 0.001f, 0.045f, 1.0f, 150, 55, 0.08f, 0.2f).noise(0.0f, 0.001f, 0.022f, 0.8f, 1500, 80).noise(0.03f, 0.02f, 0.05f, 0.25f, 700, 200).make(0.85f);
    });
    set(Fx::PlayerDown, 1, [](u32 s) {
        return Clip(1.6f, s).tone(0.0f, 0.01f, 0.35f, 0.9f, 165, 41, 1.1f, 0.2f).noise(0.0f, 0.004f, 0.06f, 0.5f, 900, 60).noise(0.35f, 0.003f, 0.05f, 0.5f, 700, 60).make(0.8f);
    });
    set(Fx::Footstep, 6, step);
    set(Fx::FootLift, 2, [](u32 s) { return Clip(0.25f, s).noise(0.0f, 0.08f, 0.03f, 0.4f, 500, 120, 1400).make(0.5f); });
    set(Fx::Jump, 2, [](u32 s) {
        return Clip(0.24f, s).noise(0.0f, 0.02f, 0.035f, 0.7f, 1500, 250, 3000).tone(0.0f, 0.003f, 0.02f, 0.5f, 110, 80, 0.04f).make(0.65f);
    });
    set(Fx::Land, 3, [](u32 s) {
        return Clip(0.35f, s).tone(0.0f, 0.002f, 0.045f, 1.0f, 105, 45, 0.07f).noise(0.0f, 0.002f, 0.028f, 0.8f, 1500, 70).noise(0.03f, 0.015f, 0.04f, 0.25f, 4000, 1000).make(0.8f);
    });
    set(Fx::Slide, 2, [](u32 s) {
        return Clip(0.9f, s).noise(0.0f, 0.03f, 0.24f, 0.8f, 2600, 350, 900).noise(0.0f, 0.01f, 0.20f, 0.4f, 500, 60).make(0.7f);
    });
    set(Fx::Climb, 2, [](u32 s) {
        return Clip(0.5f, s).noise(0.0f, 0.002f, 0.020f, 0.9f, 1400, 100).noise(0.10f, 0.08f, 0.08f, 0.45f, 2400, 500).tone(0.0f, 0.002f, 0.03f, 0.6f, 130, 70, 0.05f).make(0.7f);
    });
    set(Fx::Roll, 2, [](u32 s) {
        // Cloth all the way round, the shoulder early on and the feet near the end.
        return Clip(0.75f, s).noise(0.0f, 0.16f, 0.12f, 0.6f, 1100, 220, 2400).tone(0.13f, 0.004f, 0.040f, 0.8f, 95, 55, 0.06f).noise(0.13f, 0.004f, 0.035f, 0.7f, 900, 70)
            .tone(0.46f, 0.002f, 0.025f, 0.6f, 120, 62, 0.04f).noise(0.46f, 0.003f, 0.022f, 0.6f, 1300, 90).make(0.7f);
    });
    set(Fx::BandageStart, 2, [](u32 s) { // tearing the packet, then cloth drawn off the roll
        Clip c(1.1f, s);
        for (int i = 0; i < 12; ++i) c.noise(0.012f * static_cast<float>(i), 0.001f, 0.006f, c.random(0.4f, 0.9f), 6500, 1200);
        for (const float at : {0.32f, 0.62f}) c.noise(at, 0.10f, 0.05f, 0.45f, 2600, 600, 3800);
        return c.make(0.6f);
    });
    set(Fx::BandageDone, 1, [](u32 s) { // pulled tight, patted down
        return Clip(0.45f, s).noise(0.0f, 0.06f, 0.03f, 0.6f, 2200, 500, 4200).tone(0.15f, 0.003f, 0.03f, 0.7f, 150, 90, 0.05f).noise(0.15f, 0.003f, 0.02f, 0.6f, 1200, 120)
            .tone(0.20f, 0.01f, 0.06f, 0.25f, 660, 880, 0.10f).make(0.6f);
    });
    set(Fx::PickUp, 1, [](u32 s) {
        return Clip(0.4f, s).noise(0.0f, 0.02f, 0.02f, 0.5f, 3000, 500).ring(0.03f, 540, 0.02f, 0.5f, {1.0f, 1.8f}).tone(0.08f, 0.004f, 0.05f, 0.35f, 740, 990, 0.08f).make(0.6f);
    });
    auto water = [](float seconds, float body) {
        return [seconds, body](u32 s) {
            Clip c(seconds, s);
            c.noise(0.0f, 0.012f, seconds * 0.16f, 0.9f, 2600, 250, 900);
            for (int i = 0; i < 7; ++i) { // bubbles
                const float f = c.random(380.0f, 1100.0f);
                c.tone(c.random(0.03f, seconds * 0.55f), 0.004f, 0.018f, 0.22f, f, f * 1.6f, 0.05f);
            }
            return c.tone(0.0f, 0.004f, 0.05f, body, 130, 60, 0.08f).make(0.75f);
        };
    };
    set(Fx::Splash, 3, water(0.7f, 0.7f));
    set(Fx::Stroke, 3, water(0.55f, 0.15f));

    // --- Handling the gun ---
    set(Fx::DryClick, 1, [](u32 s) { return click(s, 2100); });
    set(Fx::ReloadStart, 1, [](u32 s) { return click(s, 1300, 0.12f); });
    set(Fx::MagazineOut, 1, [](u32 s) {
        return Clip(0.28f, s).noise(0.0f, 0.03f, 0.03f, 0.5f, 3500, 900).ring(0.07f, 760, 0.014f, 0.7f, {1.0f, 1.6f, 2.8f}).noise(0.07f, 0.0008f, 0.010f, 0.7f, 4000, 300).make(0.75f);
    });
    set(Fx::ShellIn, 3, [](u32 s) { return twoClicks(s, 900, 620, 0.055f); });
    set(Fx::ReloadDone, 1, [](u32 s) { return twoClicks(s, 1150, 820, 0.11f); });
    set(Fx::Swap, 2, [](u32 s) {
        return Clip(0.3f, s).noise(0.0f, 0.06f, 0.04f, 0.6f, 1800, 400, 3000).ring(0.17f, 980, 0.010f, 0.5f, {1.0f, 1.9f}).noise(0.17f, 0.0008f, 0.008f, 0.6f, 5000, 500).make(0.65f);
    });

    // --- Gadgets ---
    set(Fx::GadgetThrow, 2, [](u32 s) { // a sleeve and what leaves the hand
        return Clip(0.32f, s).noise(0.0f, 0.09f, 0.05f, 0.8f, 1400, 350, 3600).noise(0.0f, 0.02f, 0.03f, 0.3f, 900, 150).make(0.6f);
    });
    set(Fx::GadgetLand, 3, [](u32 s) { // a small heavy can on concrete
        Clip c(0.35f, s);
        const float f = c.random(420.0f, 560.0f);
        return c.ring(0.0f, f, 0.035f, 0.6f, {1.0f, 1.71f, 2.63f}).noise(0.0f, 0.0006f, 0.012f, 0.9f, 3400, 200).tone(0.0f, 0.001f, 0.025f, 0.7f, 170, 80, 0.04f)
            .ring(0.11f, f * 1.1f, 0.02f, 0.22f, {1.0f, 1.71f}).noise(0.11f, 0.0006f, 0.008f, 0.3f, 3000, 300).make(0.75f);
    });
    set(Fx::BellStroke, 2, [](u32 s) { // a hand bell: hum, strike note, the minor third and the high ones that fade first
        Clip c(1.6f, s);
        return c.tone(0.0f, 0.002f, 0.40f, 0.25f, 587, 587, 1.0f).ring(0.0f, 1175, 0.34f, 0.8f, {1.0f, 1.2f, 2.0f, 2.99f, 4.1f}).tone(0.0f, 0.001f, 0.30f, 0.3f, 1179, 1179, 1.0f) // against the strike note: it beats
            .noise(0.0f, 0.0003f, 0.004f, 0.5f, 9000, 2500).make(0.85f);
    });
    set(Fx::FogBurst, 1, [](u32 s) { // the lid pops, then it hisses out
        return Clip(1.9f, s).tone(0.0f, 0.001f, 0.03f, 0.9f, 240, 90, 0.05f).noise(0.0f, 0.0006f, 0.012f, 0.8f, 4000, 300).noise(0.02f, 0.06f, 0.42f, 0.6f, 9000, 1800, 3500)
            .noise(0.02f, 0.10f, 0.35f, 0.35f, 900, 120, 350).make(0.75f);
    });
    set(Fx::LimpetPlace, 2, [](u32 s) { // the magnet takes it out of your hand
        return Clip(0.4f, s).tone(0.0f, 0.001f, 0.035f, 1.0f, 150, 70, 0.05f, 0.3f).noise(0.0f, 0.0005f, 0.010f, 0.8f, 3000, 200).ring(0.0f, 610, 0.045f, 0.5f, {1.0f, 1.52f, 2.4f})
            .ring(0.085f, 1500, 0.012f, 0.35f, {1.0f, 1.9f}).noise(0.085f, 0.0005f, 0.006f, 0.4f, 6000, 800).make(0.8f);
    });
    set(Fx::LimpetTick, 1, [](u32 s) { return Clip(0.09f, s).tone(0.0f, 0.002f, 0.022f, 0.8f, 1760, 1760, 0.05f, 0.25f).make(0.6f); });
    set(Fx::LimpetBlast, 2, [](u32 s) { // sharper and shorter than a shell
        return Clip(1.2f, s).noise(0.0f, 0.0003f, 0.016f, 1.3f, 14000, 1200).noise(0.001f, 0.001f, 0.055f, 1.0f, 3600, 120, 600).tone(0.0f, 0.001f, 0.11f, 1.2f, 125, 36, 0.14f, 0.3f)
            .ring(0.004f, 470, 0.10f, 0.30f, {1.0f, 1.49f, 2.31f}).noise(0.05f, 0.03f, 0.20f, 0.22f, 1100, 60, 260).drive(1.9f).make(0.95f);
    });
    set(Fx::CableCut, 1, [](u32 s) { // a snap, and the end whips away
        Clip c(1.0f, s);
        c.noise(0.0f, 0.0003f, 0.010f, 1.0f, 12000, 1500).tone(0.0f, 0.001f, 0.03f, 0.7f, 260, 90, 0.05f);
        c.tone(0.004f, 0.002f, 0.13f, 0.5f, 2600, 420, 0.38f, 0.5f).tone(0.004f, 0.002f, 0.12f, 0.35f, 2660, 455, 0.36f, 0.3f);
        for (int i = 0; i < 9; ++i) c.noise(c.random(0.03f, 0.35f), 0.0004f, 0.005f, c.random(0.2f, 0.5f), 9000, 2500); // sparks
        return c.drive(1.2f).make(0.85f);
    });
    set(Fx::CrateTip, 2, [](u32 s) { // boards on concrete, then what was in it
        Clip c(1.3f, s);
        c.tone(0.0f, 0.002f, 0.06f, 1.0f, 120, 48, 0.08f, 0.3f).noise(0.0f, 0.001f, 0.035f, 1.0f, 2600, 90);
        for (int i = 0; i < 9; ++i) {
            const float at = i ? c.random(0.02f, 0.55f) : 0.0f, f = c.random(210.0f, 520.0f), g = i ? 0.55f * (1.0f - at) : 0.8f;
            c.tone(at, 0.001f, c.random(0.012f, 0.028f), g, f, f * 0.8f, 0.03f, 0.6f).noise(at, 0.0006f, 0.012f, g, c.random(1800.0f, 3800.0f), 250);
        }
        return c.drive(1.3f).make(0.9f);
    });
    set(Fx::LineFire, 2, [](u32 s) { // air, and the line running off its drum
        return Clip(0.7f, s).tone(0.0f, 0.001f, 0.05f, 1.0f, 190, 60, 0.06f, 0.3f).noise(0.0f, 0.001f, 0.05f, 0.8f, 5000, 250).noise(0.02f, 0.03f, 0.18f, 0.35f, 7000, 1500, 3000).make(0.75f);
    });
    set(Fx::LineHit, 2, [](u32 s) { // steel in steel, and the line sings
        return Clip(0.6f, s).noise(0.0f, 0.0004f, 0.010f, 0.9f, 7000, 500).ring(0.0f, 480, 0.09f, 0.6f, {1.0f, 1.49f, 2.31f}).tone(0.01f, 0.003f, 0.16f, 0.3f, 210, 170, 0.2f, 0.4f).make(0.8f);
    });
    set(Fx::LineTear, 2, [](u32 s) { // it bends, then it comes off all at once
        return Clip(1.0f, s).noise(0.0f, 0.01f, 0.10f, 0.7f, 2600, 200, 900).ring(0.05f, 330, 0.16f, 0.6f, {1.0f, 1.37f, 2.2f, 3.1f}).noise(0.12f, 0.0005f, 0.03f, 1.0f, 9000, 600).drive(1.4f).make(0.9f);
    });
    set(Fx::LineLoose, 2, [](u32 s) { // a light knock and the slack line
        return Clip(0.4f, s).noise(0.0f, 0.0005f, 0.008f, 0.6f, 6000, 700).ring(0.0f, 760, 0.04f, 0.4f, {1.0f, 1.6f}).noise(0.03f, 0.02f, 0.09f, 0.25f, 5000, 1200, 2500).make(0.6f);
    });

    // --- Hit marks: short, clean, told apart by pitch ---
    auto tick = [](float f, float half) {
        return [f, half](u32 s) { return Clip(0.09f, s).tone(0.0f, 0.001f, half, 0.8f, f, f * 0.96f, 0.04f, 0.1f).noise(0.0f, 0.0004f, 0.003f, 0.5f, 9000, 2000).make(0.6f); };
    };
    m->marks[static_cast<size_t>(Mark::None)] = {};
    mark(Mark::Hit, tick(1250, 0.012f));
    mark(Mark::Plate, tick(640, 0.007f));
    mark(Mark::PlateBreak, [](u32 s) { return Clip(0.2f, s).tone(0.0f, 0.001f, 0.022f, 0.7f, 820, 800, 0.05f, 0.2f).tone(0.055f, 0.001f, 0.026f, 0.7f, 1230, 1210, 0.05f, 0.2f).make(0.65f); });
    mark(Mark::Weak, tick(2350, 0.020f));
    mark(Mark::PartBreak, [](u32 s) { return Clip(0.2f, s).tone(0.0f, 0.001f, 0.022f, 0.7f, 1180, 1150, 0.05f, 0.2f).tone(0.055f, 0.001f, 0.026f, 0.7f, 780, 760, 0.05f, 0.2f).make(0.65f); });
    mark(Mark::Kill, [](u32 s) { return Clip(0.3f, s).tone(0.0f, 0.001f, 0.028f, 0.8f, 520, 510, 0.05f, 0.2f).tone(0.085f, 0.001f, 0.045f, 0.8f, 390, 380, 0.08f, 0.2f).make(0.7f); });

    // --- The new reload ---
    for (size_t g = 0; g < kHefts.size(); ++g) {
        size_t row = 0;
        for (const auto make : {hands, magazineFree, magazineIn, boltBack, boltHome})
            m->reloads[row++][g] = takes(2, [&](u32 s) { return make(s, kHefts[g]); });
    }
}

// Its value is a gun. One without a sound of its own takes that of the gun it is like.
static bool ofGun(Fx fx) { return fx == Fx::MuzzleFlash || (fx >= Fx::DryClick && fx <= Fx::Swap); }

void Sounds::use(SoundBank& bank) {
    if (!m) build();
    m_making.finish();
    m->recorded.clear();
    m->distant.clear();
    for (const auto& [fx, name] : kFxNames)
        for (int value = 0; value < kMostValues; ++value) {
            const std::string sound = bank.forEvent(name, ofGun(fx) && !bank.own(name, value) ? gunLike(value) : value);
            const SoundGroup& g = bank.group(sound);
            if (g.empty()) continue;
            m->recorded[{fx, value}] = g;
            if (SoundSpec s = *bank.find(sound); !s.middle.empty() || !s.far.empty()) {
                const SoundGroup middle = bank.group(s.middle), far = bank.group(s.far);
                if (middle.empty()) s.middle.clear(); // a version that cannot be read is not faded to
                if (far.empty()) s.far.clear();
                m->distant[{fx, value}] = {s, middle, far};
            }
        }
    for (const auto& [mark, name] : kMarkNames)
        if (const SoundGroup& g = bank.group(bank.forMark(name)); !g.empty()) m->marks[static_cast<size_t>(mark)] = g;
    static constexpr std::array<const char*, kTails> kTailNames{"tail_open", "tail_small", "tail_tunnel", "tail_indoor", "tail_hull"};
    for (size_t i = 0; i < kTails; ++i) m->tails[i] = bank.group(kTailNames[i]);
    m->past = bank.group("rail_past");
    m->gear = bank.group("gear_move");
}

bool Sounds::recorded(Fx type, int value) const { return m && m->recorded.count({type, std::clamp(value, 0, kMostValues - 1)}) > 0; }

size_t Sounds::count() const {
    if (!m) return 0;
    size_t n = 0;
    for (size_t i = 0; i < m->fx.size(); ++i)
        if (i != static_cast<size_t>(Fx::MuzzleFlash)) n += m->fx[i].variants.size();
    for (const SoundGroup& g : m->shots) n += g.variants.size();
    for (const auto& row : m->reloads)
        for (const SoundGroup& g : row) n += g.variants.size();
    for (const SoundGroup& g : m->marks) n += g.variants.size();
    return n;
}

const SoundGroup& Sounds::sounds(Fx type, int value) const {
    static const SoundGroup none;
    if (!m) return none;
    if (const auto it = m->recorded.find({type, std::clamp(value, 0, kMostValues - 1)}); it != m->recorded.end()) return it->second;
    const size_t gun = static_cast<size_t>(gunLike(std::clamp(value, 0, static_cast<int>(kWeaponCount) - 1)));
    if (type == Fx::MuzzleFlash) return m->shots[gun];
    if (type >= Fx::ReloadHands && type <= Fx::BoltHome) return m->reloads[static_cast<size_t>(type) - static_cast<size_t>(Fx::ReloadHands)][gun];
    return m->fx[static_cast<size_t>(type)];
}

std::vector<Sounds::Heard> Sounds::heard(Fx type, int value, float metres) const {
    const SoundGroup& near = sounds(type, value);
    if (near.empty()) return {};
    const auto it = m->distant.find({type, std::clamp(value, 0, kMostValues - 1)});
    if (it == m->distant.end()) return {{&near}};
    std::vector<Heard> out;
    constexpr float kLeast = 0.08f; // softer than this under the other one is not worth a voice
    const Versions v = it->second.spec.versions(metres);
    if (v.near > kLeast) out.push_back({&near, v.near, 1.0f});
    if (v.middle > kLeast) out.push_back({&it->second.middle, v.middle, 0.35f, 1.8f});
    if (v.far > kLeast) out.push_back({&it->second.far, v.far, 0.15f, 2.8f});
    return out;
}

const SoundGroup& Sounds::markSounds(int mark) const {
    static const SoundGroup none;
    return m && mark >= 0 && mark < static_cast<int>(kMarkCount) ? m->marks[static_cast<size_t>(mark)] : none;
}

int Sounds::heardAs(const FxEvent& e) const {
    // Something heavy going in is another sound than a bullet or a foot. A gadget's splash carries its own number.
    if (e.type == Fx::Splash) return e.strength > 0.5f ? 1 : 0;
    // The value of a hit on a wall is the gun it came from, which makes no difference to the wall.
    if (e.type == Fx::WallHit) return m_surface ? m_surface(e) : Concrete;
    const bool foot = e.type == Fx::Footstep || e.type == Fx::FootLift, body = e.type == Fx::Land || e.type == Fx::Slide || e.type == Fx::Roll;
    if (!foot && !body) return e.value;
    const int on = e.value == Concrete && m_surface ? m_surface(e) : e.value;
    return e.type == Fx::Footstep && on == Silt && e.strength >= steps::kRunning ? SiltRun : on;
}

bool Sounds::railPasses(const FxEvent& rail, const vec3& listener, vec3* at) {
    const float along = glm::dot(listener - rail.position, rail.normal); // its strength is its length
    if (along < kPastFrom || along > rail.strength - kPastFrom) return false;
    const vec3 near = rail.position + rail.normal * along;
    if (at) *at = near;
    return glm::length(listener - near) <= kPastWithin;
}

vec3 Sounds::feltAt(const FxEvent& hit, const vec3& listener) {
    const vec3 way = hit.position - listener;
    return glm::length(way) > 1.0f ? listener + glm::normalize(way) : hit.position;
}

void Sounds::playStep(Audio& audio, const FxEvent& e, const PlayParams& step) {
    const bool heavy = e.type == Fx::Land || e.strength >= steps::kRunning;
    if (!m || m->gear.empty() || (!heavy && std::uniform_real_distribution<float>()(m_rng) > 0.4f)) return;
    PlayParams p = step; // the recordings are as much softer than a step as they should be
    p.priority = 80;
    p.occlusion = false;
    audio.play3D(m->gear, e.position + vec3(0, 1.1f, 0), p);
}

void Sounds::play(Audio& audio, const FxEvent& told, const vec3& listener) {
    FxEvent e = told;
    if (e.type == Fx::PlayerHit) e.position = feltAt(e, listener);
    if (e.type == Fx::Footstep) m_step = e.strength;
    if (e.type == Fx::FootLift && (heardAs(e) != Silt || std::uniform_real_distribution<float>()(m_rng) > steps::pullChance(m_step))) return;
    if (vec3 at(0.0f); e.type == Fx::Rail && m && !m->past.empty() && m_volume > 0.0f && railPasses(e, listener, &at)) {
        PlayParams p;
        p.volume = m_volume;
        p.priority = 236;
        p.minDistance = 0.5f * kPastWithin;
        p.maxDistance = 30.0f;
        p.dopplerFactor = 0.0f;
        audio.play3D(m->past, at, p);
    }
    const Mix mix = mixFor(e.type);
    const float metres = glm::length(e.position - listener);
    if (m_volume <= 0.0f || metres > mix.farthest) return;
    const std::vector<Heard> versions = heard(e.type, heardAs(e), metres);
    if (versions.empty()) return;
    PlayParams p;
    p.volume = mix.volume * m_volume;
    if (e.type == Fx::Footstep || e.type == Fx::Land || e.type == Fx::FootLift || e.type == Fx::Splash || e.type == Fx::RobotStep) p.volume *= math::lerp(0.35f, 1.0f, math::saturate(e.strength));
    if (e.type == Fx::FootLift) p.volume *= math::lerp(0.4f, 1.0f, math::saturate(m_step / 0.6f)); // softly set down, softly taken up
    if (e.type == Fx::Footstep) p.volume *= steps::worn(e.steady);
    if (e.type == Fx::RobotPulse && e.value == static_cast<int>(RobotKind::Picker)) p.volume *= 0.6f; // six in half a second
    p.pitchVariation = mix.pitch;
    p.volumeVariation = 0.06f;
    p.priority = mix.priority;
    p.minDistance = mix.nearest;
    p.maxDistance = mix.farthest;
    p.occlusion = mix.occlusion;
    p.dopplerFactor = 0.0f; // one-shots do not follow anything
    // Nine pellets on one wall are one sound, not nine.
    if (e.type == Fx::WallHit || e.type == Fx::PlateHit || e.type == Fx::CoreHit || e.type == Fx::WeakHit) p.cooldown = 0.03f;
    const float volume = p.volume;
    for (const Heard& h : versions) {
        p.volume = volume * h.volume;
        p.airAbsorption = h.air;
        p.minDistance = mix.nearest * h.carries;
        p.priority = h.volume < 0.7f ? mix.priority - 30 : mix.priority; // the softer of two goes first
        audio.play3D(*h.group, e.position, p);
    }
    if (e.type == Fx::Footstep || e.type == Fx::Land) {
        p.volume = volume;
        playStep(audio, e, p);
    }
    p.volume = volume;
    p.airAbsorption = 1.0f;
    p.minDistance = mix.nearest;
    if (e.type == Fx::MuzzleFlash && !tail().empty()) {
        // Shots in a row share their echo: a new one every so often, never a pile of them.
        p.volume *= 0.5f;
        p.priority = 120;
        p.cooldown = 0.12f;
        p.maxInstances = 3;
        p.spread = 0.7f;
        audio.play3D(tail(), e.position, p);
    }
}

const SoundGroup& Sounds::tailOf(Tail t) const {
    static const SoundGroup none;
    if (!m) return none;
    const auto of = [&](Tail wanted) -> const SoundGroup& { return m->tails[static_cast<size_t>(wanted)]; };
    if (t == Tail::Open || (of(t).empty() && of(Tail::Hall).empty())) return of(Tail::Open);
    return of(t).empty() ? of(Tail::Hall) : of(t);
}

void Sounds::mark(Audio& audio, int mark) {
    const SoundGroup& group = markSounds(mark);
    if (group.empty() || m_volume <= 0.0f) return;
    PlayParams p;
    p.volume = 0.45f * m_volume;
    p.spatial = false;
    p.priority = 225;
    p.cooldown = 0.03f;
    audio.play(group, p);
}

} // namespace wl
