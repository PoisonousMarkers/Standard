#include <ostream> // doctest prints values with operator<<; MSVC needs this for shared_ptr
#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "audio/Audio.h"
#include "audio/AudioComponents.h"
#include "audio/AudioDsp.h"
#include "audio/Mixer.h"
#include "physics/PhysicsComponents.h"
#include "physics/PhysicsWorld.h"
#include "render/Camera.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <vector>

using namespace sd;
namespace fs = std::filesystem;

namespace {
constexpr int kRate = 48000;
constexpr float kDt = 1.0f / 60.0f;

// Mono float sound at the mixer rate: a constant (DC) level, or a sine.
SoundRef makeSound(float seconds, float level, float hz = 0.0f) {
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kRate};
    const int n = static_cast<int>(seconds * kRate);
    std::vector<u8> bytes(static_cast<size_t>(n) * sizeof(float));
    std::vector<float> f(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        f[static_cast<size_t>(i)] = hz > 0.0f ? level * std::sin(math::kTau * hz * static_cast<float>(i) / kRate) : level;
    std::memcpy(bytes.data(), f.data(), bytes.size());
    return Audio::fromPcm(spec, std::move(bytes));
}

AudioConfig offline(int realVoices = 32, int voices = 256) {
    AudioConfig c;
    c.device = false;
    c.sampleRate = kRate;
    c.maxRealVoices = realVoices;
    c.maxVoices = voices;
    return c;
}

// Renders `frames` and returns the mean of each channel.
std::pair<float, float> renderMean(Audio& audio, int frames) {
    std::vector<float> buf(static_cast<size_t>(frames) * 2);
    audio.render(buf.data(), frames);
    double l = 0.0, r = 0.0;
    for (int i = 0; i < frames; ++i) {
        l += buf[static_cast<size_t>(2 * i)];
        r += buf[static_cast<size_t>(2 * i + 1)];
    }
    return {static_cast<float>(l / frames), static_cast<float>(r / frames)};
}

float sineGain(float cutoff, float hz) {
    dsp::LowPass lp;
    lp.a = dsp::lowPassCoefficient(cutoff, kRate);
    double in = 0.0, out = 0.0;
    for (int i = 0; i < kRate; ++i) {
        const float x = std::sin(math::kTau * hz * static_cast<float>(i) / kRate);
        const float y = lp.process(x);
        if (i > kRate / 4) { // skip the settling
            in += static_cast<double>(x) * x;
            out += static_cast<double>(y) * y;
        }
    }
    return static_cast<float>(std::sqrt(out / in));
}

void writeWav(const fs::path& path, float seconds) {
    const int rate = 22050;
    const int n = static_cast<int>(seconds * rate);
    std::ofstream f(path, std::ios::binary);
    auto u32le = [&](u32 v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16le = [&](u16 v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    f.write("RIFF", 4);
    u32le(36 + static_cast<u32>(n) * 2);
    f.write("WAVEfmt ", 8);
    u32le(16);
    u16le(1);
    u16le(1);
    u32le(rate);
    u32le(rate * 2);
    u16le(2);
    u16le(16);
    f.write("data", 4);
    u32le(static_cast<u32>(n) * 2);
    for (int i = 0; i < n; ++i) {
        const auto s = static_cast<int16_t>(8000.0f * std::sin(static_cast<float>(i) * 0.1f));
        f.write(reinterpret_cast<const char*>(&s), 2);
    }
}

struct TempAssets {
    fs::path dir;
    TempAssets() {
        dir = fs::temp_directory_path() /
              ("sd_audio3d_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(dir / "sounds");
        assets::setRoot(dir.string());
    }
    ~TempAssets() {
        assets::setRoot("");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};
} // namespace

TEST_CASE("equal-power pan law") {
    const dsp::StereoGain c = dsp::equalPowerPan(0.0f);
    CHECK(c.left == doctest::Approx(std::sqrt(0.5f)));
    CHECK(c.right == doctest::Approx(std::sqrt(0.5f)));
    const dsp::StereoGain l = dsp::equalPowerPan(-1.0f);
    CHECK(l.left == doctest::Approx(1.0f));
    CHECK(l.right == doctest::Approx(0.0f).epsilon(1e-6));
    const dsp::StereoGain r = dsp::equalPowerPan(1.0f);
    CHECK(r.left == doctest::Approx(0.0f).epsilon(1e-6));
    CHECK(r.right == doctest::Approx(1.0f));
    float lastRight = -1.0f;
    for (float p = -1.0f; p <= 1.0f; p += 0.1f) {
        const dsp::StereoGain g = dsp::equalPowerPan(p);
        CHECK(g.left * g.left + g.right * g.right == doctest::Approx(1.0f)); // constant power
        CHECK(g.right > lastRight);
        lastRight = g.right;
    }
    CHECK(dsp::equalPowerPan(5.0f).right == doctest::Approx(1.0f)); // clamped
}

TEST_CASE("distance attenuation curves") {
    using dsp::distanceGain;
    for (Rolloff r : {Rolloff::Inverse, Rolloff::Linear, Rolloff::Exponential}) {
        CHECK(distanceGain(r, 0.0f, 2.0f, 40.0f) == 1.0f);
        CHECK(distanceGain(r, 2.0f, 2.0f, 40.0f) == 1.0f);
        CHECK(distanceGain(r, 40.0f, 2.0f, 40.0f) == 0.0f);
        CHECK(distanceGain(r, 100.0f, 2.0f, 40.0f) == 0.0f);
        float last = 2.0f;
        for (float d = 2.0f; d <= 40.0f; d += 0.5f) { // never rises with distance
            const float g = distanceGain(r, d, 2.0f, 40.0f);
            CHECK(g <= last);
            last = g;
        }
    }
    CHECK(distanceGain(Rolloff::Inverse, 4.0f, 2.0f, 40.0f) == doctest::Approx(0.5f));
    CHECK(distanceGain(Rolloff::Inverse, 8.0f, 2.0f, 40.0f) == doctest::Approx(0.25f));
    CHECK(distanceGain(Rolloff::Exponential, 4.0f, 2.0f, 40.0f) == doctest::Approx(0.25f));
    CHECK(distanceGain(Rolloff::Linear, 21.0f, 2.0f, 40.0f) == doctest::Approx(0.5f));
    // Inverse fades out over the last 10% of the range: half of 1/d at 95% of the way.
    const float d = 2.0f + 0.95f * 38.0f;
    CHECK(distanceGain(Rolloff::Inverse, d, 2.0f, 40.0f) == doctest::Approx(0.5f * 2.0f / d));
}

TEST_CASE("doppler shift ratio") {
    const vec3 origin{0.0f}, source{0.0f, 0.0f, -50.0f};
    const float c = dsp::kSpeedOfSound;
    // Source approaching at a tenth of the speed of sound.
    CHECK(dsp::dopplerRatio(origin, vec3(0.0f), source, {0, 0, c * 0.1f}, 1.0f) == doctest::Approx(c / (c - 0.1f * c)));
    // Receding.
    CHECK(dsp::dopplerRatio(origin, vec3(0.0f), source, {0, 0, -c * 0.1f}, 1.0f) == doctest::Approx(c / (c + 0.1f * c)));
    // Listener moving toward the source.
    CHECK(dsp::dopplerRatio(origin, {0, 0, -c * 0.1f}, source, vec3(0.0f), 1.0f) == doctest::Approx(1.1f));
    // Sideways motion and a zero factor change nothing.
    CHECK(dsp::dopplerRatio(origin, vec3(0.0f), source, {20, 0, 0}, 1.0f) == doctest::Approx(1.0f));
    CHECK(dsp::dopplerRatio(origin, vec3(0.0f), source, {0, 0, 100}, 0.0f) == 1.0f);
    // The factor scales the effect; extreme speeds stay bounded.
    CHECK(dsp::dopplerRatio(origin, vec3(0.0f), source, {0, 0, c * 0.05f}, 2.0f) == doctest::Approx(c / (c - 0.1f * c)));
    CHECK(dsp::dopplerRatio(origin, vec3(0.0f), source, {0, 0, 10000.0f}, 1.0f) <= 2.0f + 1e-4f);

    // Through Audio: a voice driving toward the listener is pitched up, away down.
    Audio audio(offline());
    audio.setListener(vec3(0.0f), quat(1, 0, 0, 0));
    PlayParams p;
    p.loop = true;
    p.maxDistance = 500.0f;
    const VoiceId v = audio.play3D(makeSound(1.0f, 0.2f), {0, 0, -100}, p);
    for (int i = 0; i < 30; ++i) {
        audio.setVoicePosition(v, {0.0f, 0.0f, -100.0f + 30.0f * kDt * static_cast<float>(i + 1)}); // 30 m/s
        audio.update(kDt);
    }
    CHECK(audio.voiceInfo(v).doppler == doctest::Approx(c / (c - 30.0f)).epsilon(0.01));
    for (int i = 0; i < 60; ++i) {
        audio.setVoicePosition(v, {0.0f, 0.0f, -85.0f - 30.0f * kDt * static_cast<float>(i + 1)});
        audio.update(kDt);
    }
    CHECK(audio.voiceInfo(v).doppler == doctest::Approx(c / (c + 30.0f)).epsilon(0.01));
}

TEST_CASE("low-pass response") {
    CHECK(dsp::lowPassCoefficient(30000.0f, kRate) == 1.0f); // above Nyquist-ish: bypass
    CHECK(sineGain(1000.0f, 100.0f) > 0.95f);
    const float atCutoff = sineGain(1000.0f, 1000.0f);
    CHECK(atCutoff > 0.35f); // two poles: about -6 dB at the cutoff
    CHECK(atCutoff < 0.65f);
    CHECK(sineGain(1000.0f, 8000.0f) < 0.05f);
    // Air absorption darkens with distance.
    CHECK(dsp::airAbsorptionCutoff(0.0f) > 20000.0f);
    CHECK(dsp::airAbsorptionCutoff(50.0f) < dsp::airAbsorptionCutoff(10.0f));
    CHECK(dsp::airAbsorptionCutoff(50.0f, 0.0f) > 20000.0f);
}

TEST_CASE("the limiter keeps peaks under 1") {
    dsp::Limiter lim;
    lim.init(kRate);
    std::vector<float> buf(static_cast<size_t>(kRate) * 2);
    for (int i = 0; i < kRate; ++i) {
        float x = 3.0f * std::sin(static_cast<float>(i) * 0.03f);
        if (i % 997 == 0) x = 40.0f; // spikes
        buf[static_cast<size_t>(2 * i)] = x;
        buf[static_cast<size_t>(2 * i + 1)] = -x;
    }
    buf[10] = std::nanf("");
    lim.process(buf.data(), kRate);
    float peak = 0.0f;
    for (float v : buf) {
        CHECK(std::isfinite(v));
        peak = std::max(peak, std::abs(v));
    }
    CHECK(peak < 1.0f);
    CHECK(peak > 0.8f);
    // Quiet material passes untouched once the gain has recovered.
    std::vector<float> quiet(static_cast<size_t>(kRate) * 2, 0.25f);
    lim.process(quiet.data(), kRate);
    CHECK(quiet.back() == doctest::Approx(0.25f).epsilon(0.01));
    CHECK(dsp::softClip(100.0f) < 1.0f);
    CHECK(dsp::softClip(-100.0f) > -1.0f);
    CHECK(dsp::softClip(0.5f) == 0.5f);

    // The whole mixer with far too many loud voices.
    Audio audio(offline());
    SoundRef loud = makeSound(0.5f, 0.9f, 220.0f);
    for (int i = 0; i < 20; ++i) audio.play(loud, 1.0f);
    std::vector<float> out(4096 * 2);
    audio.render(out.data(), 4096);
    float mixPeak = 0.0f;
    for (float v : out) mixPeak = std::max(mixPeak, std::abs(v));
    CHECK(mixPeak < 1.0f);
    CHECK(mixPeak > 0.5f);
}

TEST_CASE("buses: volume, mute and fades; music and ambience use their buses") {
    Audio audio(offline());
    REQUIRE(audio.available());
    CHECK(audio.sampleRate() == kRate);
    SoundRef dc = makeSound(1.0f, 0.5f);
    PlayParams p;
    p.loop = true;
    const VoiceId v = audio.play(dc, p);
    REQUIRE(v != kNoVoice);
    audio.update(kDt);
    auto [l, r] = renderMean(audio, 1024);
    CHECK(l == doctest::Approx(0.5f).epsilon(0.01));
    CHECK(r == doctest::Approx(0.5f).epsilon(0.01));

    audio.setBusVolume(Bus::Sfx, 0.5f);
    audio.update(kDt);
    renderMean(audio, Mixer::kBlock); // the ramp
    CHECK(renderMean(audio, 1024).first == doctest::Approx(0.25f).epsilon(0.01));

    audio.setMasterVolume(0.5f);
    CHECK(audio.masterVolume() == 0.5f);
    audio.update(kDt);
    renderMean(audio, Mixer::kBlock);
    CHECK(renderMean(audio, 1024).first == doctest::Approx(0.125f).epsilon(0.01));
    audio.setMasterVolume(1.0f);

    // Fade the SFX bus 0.5 -> 0 over one second.
    audio.setBusVolume(Bus::Sfx, 0.0f, 1.0f);
    for (int i = 0; i < 30; ++i) audio.update(kDt);
    CHECK(audio.busVolume(Bus::Sfx) == doctest::Approx(0.25f).epsilon(0.02));
    for (int i = 0; i < 40; ++i) audio.update(kDt);
    CHECK(audio.busVolume(Bus::Sfx) == 0.0f);
    CHECK(audio.isVirtual(v)); // silent: not mixed, still playing
    CHECK(audio.playing(v));
    renderMean(audio, Mixer::kBlock);
    CHECK(std::abs(renderMean(audio, 1024).first) < 1e-4f);

    // Mute keeps the volume.
    audio.setBusVolume(Bus::Sfx, 1.0f);
    audio.setBusMuted(Bus::Sfx, true);
    audio.update(kDt);
    CHECK(audio.busMuted(Bus::Sfx));
    CHECK(audio.busVolume(Bus::Sfx) == 1.0f);
    CHECK(audio.isVirtual(v));
    audio.setBusMuted(Bus::Sfx, false);
    audio.update(kDt);
    CHECK_FALSE(audio.isVirtual(v));

    // Music goes through the Music bus only.
    audio.stop(v);
    audio.playMusic(dc, 1.0f);
    audio.update(kDt);
    renderMean(audio, Mixer::kBlock);
    CHECK(renderMean(audio, 1024).first == doctest::Approx(0.5f).epsilon(0.01));
    audio.setBusVolume(Bus::Sfx, 0.0f);
    audio.setBusVolume(Bus::Music, 0.2f);
    audio.update(kDt);
    renderMean(audio, Mixer::kBlock);
    CHECK(renderMean(audio, 1024).first == doctest::Approx(0.1f).epsilon(0.02));
    audio.playAmbience(dc, 1.0f);
    audio.setBusVolume(Bus::Ambience, 0.4f);
    audio.update(kDt);
    renderMean(audio, Mixer::kBlock);
    CHECK(renderMean(audio, 1024).first == doctest::Approx(0.1f + 0.2f).epsilon(0.02));

    Bus b = Bus::Master;
    CHECK(busFromName("SFX", b));
    CHECK(b == Bus::Sfx);
    CHECK(busFromName("ui", b));
    CHECK(b == Bus::Voice);
    CHECK_FALSE(busFromName("nope", b));
}

TEST_CASE("3D voices pan toward their side and get quieter with distance") {
    Audio audio(offline());
    audio.setListener(vec3(0.0f), quat(1, 0, 0, 0)); // looking down -Z, +X is right
    SoundRef dc = makeSound(1.0f, 0.5f);
    PlayParams p;
    p.loop = true;
    p.minDistance = 1.0f;
    p.maxDistance = 100.0f;
    const VoiceId right = audio.play3D(dc, {5, 0, 0}, p);
    audio.update(kDt);
    renderMean(audio, Mixer::kBlock);
    auto [l, r] = renderMean(audio, 1024);
    CHECK(r > 5.0f * std::max(l, 1e-6f));
    CHECK(r == doctest::Approx(0.5f * 0.2f).epsilon(0.05)); // 1/5 at 5 m, hard right
    audio.stop(right);

    const VoiceId ahead = audio.play3D(dc, {0, 0, -2}, p);
    audio.update(kDt);
    VoiceInfo nearInfo = audio.voiceInfo(ahead);
    CHECK(nearInfo.gainLeft == doctest::Approx(nearInfo.gainRight));
    CHECK(nearInfo.distance == doctest::Approx(2.0f));
    audio.setVoicePosition(ahead, {0, 0, -20});
    audio.update(kDt);
    VoiceInfo farInfo = audio.voiceInfo(ahead);
    CHECK(farInfo.gain < nearInfo.gain);
    CHECK(farInfo.lowPassHz < nearInfo.lowPassHz); // air absorption

    // Turning the listener 90 degrees left puts the source on the right.
    audio.setListener(vec3(0.0f), glm::angleAxis(math::radians(90.0f), math::kUp));
    audio.update(kDt);
    VoiceInfo turned = audio.voiceInfo(ahead);
    CHECK(turned.gainRight > turned.gainLeft * 5.0f);
}

TEST_CASE("virtual voices keep their time and come back in place") {
    Audio audio(offline());
    audio.setListener(vec3(0.0f), quat(1, 0, 0, 0));
    PlayParams p;
    p.loop = true;
    p.maxDistance = 10.0f;
    const VoiceId v = audio.play3D(makeSound(3.0f, 0.3f), {0, 0, -100}, p);
    REQUIRE(v != kNoVoice);
    CHECK(audio.isVirtual(v));
    for (int i = 0; i < 4; ++i) audio.update(0.25f);
    CHECK(audio.isVirtual(v));
    CHECK(audio.voiceInfo(v).time == doctest::Approx(1.0f).epsilon(0.01));
    CHECK(audio.stats().virtualVoices == 1);

    audio.setVoicePosition(v, {0, 0, -2}); // teleport into range
    audio.update(0.0f);
    CHECK_FALSE(audio.isVirtual(v));
    audio.render(std::vector<float>(kRate / 2 * 2).data(), kRate / 2); // half a second mixed
    audio.update(0.0f);
    CHECK(audio.voiceInfo(v).time == doctest::Approx(1.5f).epsilon(0.01));

    // A non-looping virtual voice ends when its time runs out.
    PlayParams once;
    once.maxDistance = 10.0f;
    const VoiceId shortOne = audio.play3D(makeSound(0.5f, 0.3f), {0, 0, -50}, once);
    CHECK(audio.isVirtual(shortOne));
    audio.update(0.3f);
    CHECK(audio.playing(shortOne));
    audio.update(0.3f);
    CHECK_FALSE(audio.playing(shortOne));
}

TEST_CASE("voice limit, priority and stealing") {
    Audio audio(offline(4, 6));
    SoundRef s = makeSound(1.0f, 0.1f);
    std::vector<VoiceId> ids;
    for (int i = 0; i < 6; ++i) {
        PlayParams p;
        p.loop = true;
        p.priority = 10 * (i + 1);
        ids.push_back(audio.play(s, p));
    }
    audio.update(kDt);
    CHECK(audio.activeVoices() == 6);
    CHECK(audio.stats().realVoices == 4);
    CHECK(audio.isVirtual(ids[0])); // priorities 10 and 20 lose their slots
    CHECK(audio.isVirtual(ids[1]));
    for (size_t i = 2; i < 6; ++i) CHECK_FALSE(audio.isVirtual(ids[i]));

    // Full: a lower priority than everything playing is refused...
    PlayParams low;
    low.priority = 5;
    CHECK(audio.play(s, low) == kNoVoice);
    // ...a higher one cuts the lowest.
    PlayParams high;
    high.priority = 100;
    high.loop = true;
    const VoiceId top = audio.play(s, high);
    CHECK(top != kNoVoice);
    CHECK_FALSE(audio.playing(ids[0]));
    audio.update(kDt);
    CHECK_FALSE(audio.isVirtual(top));
    CHECK(audio.isVirtual(ids[2])); // now the lowest of the remaining real ones
    CHECK(audio.activeVoices() == 6);

    // Equal priority: the louder one wins.
    Audio eq(offline(1, 8));
    PlayParams quiet;
    quiet.loop = true;
    quiet.volume = 0.1f;
    PlayParams loud = quiet;
    loud.volume = 0.9f;
    const VoiceId q = eq.play(s, quiet);
    const VoiceId l = eq.play(s, loud);
    eq.update(kDt);
    CHECK(eq.isVirtual(q));
    CHECK_FALSE(eq.isVirtual(l));
}

TEST_CASE("cooldown, instance limit, variation and sound groups") {
    Audio audio(offline());
    audio.setRandomSeed(1234);
    SoundRef s = makeSound(1.0f, 0.1f);
    PlayParams p;
    p.cooldown = 0.2f;
    CHECK(audio.play(s, p) != kNoVoice);
    CHECK(audio.play(s, p) == kNoVoice); // too soon
    audio.update(0.1f);
    CHECK(audio.play(s, p) == kNoVoice);
    audio.update(0.15f);
    CHECK(audio.play(s, p) != kNoVoice);
    audio.stopAllSounds();
    CHECK(audio.activeVoices() == 0);

    PlayParams limited;
    limited.maxInstances = 2;
    const VoiceId a = audio.play(s, limited);
    const VoiceId b = audio.play(s, limited);
    const VoiceId c = audio.play(s, limited);
    CHECK_FALSE(audio.playing(a)); // the oldest made room
    CHECK(audio.playing(b));
    CHECK(audio.playing(c));
    audio.stopAllSounds();

    PlayParams varied;
    varied.pitchVariation = 0.1f;
    varied.volumeVariation = 0.2f;
    float lo = 10.0f, hi = 0.0f;
    for (int i = 0; i < 40; ++i) {
        const VoiceId v = audio.play(s, varied);
        audio.update(0.0f);
        const VoiceInfo info = audio.voiceInfo(v);
        lo = std::min(lo, info.pitchRatio);
        hi = std::max(hi, info.pitchRatio);
        CHECK(info.gain >= 0.8f - 1e-4f);
        CHECK(info.gain <= 1.2f + 1e-4f);
        audio.stop(v);
    }
    CHECK(lo >= 0.9f - 1e-4f);
    CHECK(hi <= 1.1f + 1e-4f);
    CHECK(hi - lo > 0.05f);

    SoundGroup group{{makeSound(0.2f, 0.1f), makeSound(0.2f, 0.1f), makeSound(0.2f, 0.1f)}};
    const Sound* last = nullptr;
    int seen[3] = {0, 0, 0};
    for (int i = 0; i < 30; ++i) {
        const VoiceId v = audio.play(group);
        REQUIRE(v != kNoVoice);
        const Sound* now = audio.voiceInfo(v).sound;
        CHECK(now != last); // never twice in a row
        for (int k = 0; k < 3; ++k) seen[k] += group.variants[static_cast<size_t>(k)].get() == now ? 1 : 0;
        last = now;
        audio.stop(v);
    }
    CHECK(seen[0] > 0);
    CHECK(seen[1] > 0);
    CHECK(seen[2] > 0);
    // A group shares one cooldown.
    audio.update(1.5f);
    PlayParams gp;
    gp.cooldown = 1.0f;
    CHECK(audio.play(group, gp) != kNoVoice);
    CHECK(audio.play(group, gp) == kNoVoice);
}

TEST_CASE("occlusion behind a physics wall is smoothed") {
    World world;
    PhysicsWorld physics(world);
    Audio audio(offline());
    Camera camera;

    Entity ears = world.create(Transform{{0, 1, 0}}, "Ears");
    world.add<AudioListener>(ears);
    // Wall 1 m thick across the -Z direction, 5 m ahead, 6 m wide.
    Entity wall = world.create(Transform{{0, 1, -5}}, "Wall");
    world.add<RigidBody>(wall, RigidBody::fixed());
    world.add<CollisionShape>(wall, CollisionShape::box({3, 2, 0.5f}));

    Entity src = world.create(Transform{{10, 1, -10}}, "Emitter"); // around the wall's end: clear
    AudioSource as;
    as.sound = "";
    world.add<AudioSource>(src, as);
    // Drive the voice directly (no sound file needed) but owned by the entity.
    PlayParams p;
    p.loop = true;
    p.occlusion = true;
    p.maxDistance = 100.0f;
    const VoiceId v = audio.play3D(makeSound(1.0f, 0.3f), {10, 1, -10}, p);
    world.get<AudioSource>(src).m_voice = v;
    world.get<AudioSource>(src).m_started = true;
    world.get<AudioSource>(src).occlusion = true;
    world.get<AudioSource>(src).loop = true;
    world.get<AudioSource>(src).maxDistance = 100.0f;
    audio.claimVoice(v, &world, static_cast<u32>(entt::to_integral(src)));
    physics.step(kDt);

    auto frame = [&] {
        updateAudio(audio, world, camera, &physics, kDt);
        audio.update(kDt);
    };
    for (int i = 0; i < 10; ++i) frame();
    REQUIRE(audio.playing(v));
    CHECK(audio.voiceInfo(v).occlusion < 0.01f);
    const VoiceInfo clear = audio.voiceInfo(v);

    // Move it straight behind the wall.
    world.get<Transform>(src).position = {0, 1, -10};
    std::vector<float> values;
    for (int i = 0; i < 60; ++i) {
        frame();
        values.push_back(audio.voiceInfo(v).occlusion);
    }
    for (size_t i = 1; i < values.size(); ++i) CHECK(values[i] >= values[i - 1]); // rises steadily
    bool between = false;
    for (float o : values) between = between || (o > 0.1f && o < 0.9f);
    CHECK(between); // no jump: it glides
    CHECK(values.back() > 0.95f);
    const VoiceInfo blocked = audio.voiceInfo(v);
    CHECK(blocked.lowPassHz < 1000.0f);
    CHECK(blocked.lowPassHz < clear.lowPassHz);
    // Quieter than the same distance unblocked would be (1/10 at 10 m vs 1/sqrt(200)).
    CHECK(blocked.gain < 0.3f * (1.0f / 10.0f) + 1e-3f);

    // Remove the wall: it clears again.
    world.destroyImmediate(wall);
    for (int i = 0; i < 60; ++i) frame();
    CHECK(audio.voiceInfo(v).occlusion < 0.05f);

    // Destroying the entity stops its voice.
    world.destroy(src);
    frame();
    CHECK_FALSE(audio.playing(v));
}

TEST_CASE("the reverb tail decays, faster for a shorter decay") {
    auto tail = [](float decay) {
        dsp::Reverb rev;
        rev.init(kRate);
        rev.setParams({decay, 1.0f, 0.3f});
        std::vector<float> in(static_cast<size_t>(kRate) * 2, 0.0f);
        in[0] = 1.0f;
        std::vector<float> out(in.size() * 2, 0.0f);
        rev.process(in.data(), out.data(), static_cast<int>(in.size()));
        auto rms = [&](float from, float to) {
            double e = 0.0;
            const size_t a = static_cast<size_t>(from * kRate), b = static_cast<size_t>(to * kRate);
            for (size_t i = a; i < b; ++i) e += static_cast<double>(out[2 * i]) * out[2 * i];
            return static_cast<float>(std::sqrt(e / static_cast<double>(b - a)));
        };
        return std::vector<float>{rms(0.05f, 0.15f), rms(0.5f, 0.6f), rms(1.0f, 1.1f), rms(1.8f, 1.9f)};
    };
    const std::vector<float> shortTail = tail(1.0f);
    CHECK(shortTail[0] > 1e-4f);
    CHECK(shortTail[1] < shortTail[0]);
    CHECK(shortTail[2] < shortTail[1]);
    CHECK(shortTail[2] < 0.02f * shortTail[0]); // about -60 dB a second later (with damping, more)
    const std::vector<float> longTail = tail(4.0f);
    CHECK(longTail[2] / longTail[0] > shortTail[2] / shortTail[0]);
    CHECK(longTail[3] < longTail[0]);

    // Silence in: silence out.
    dsp::Reverb rev;
    rev.init(kRate);
    rev.setParams({2.0f, 1.0f, 0.5f});
    std::vector<float> zeros(1024, 0.0f), out(2048, 0.0f);
    rev.process(zeros.data(), out.data(), 1024);
    for (float x : out) CHECK(x == 0.0f);
}

TEST_CASE("reverb zones blend by listener position") {
    World world;
    Entity cave = world.create(Transform{{0, 0, -20}}, "Cave");
    ReverbZone zone;
    zone.size = {10, 6, 10};
    zone.blendDistance = 4.0f;
    zone.decay = 3.0f;
    zone.wet = 0.5f;
    zone.damping = 0.7f;
    world.add<ReverbZone>(cave, zone);

    const ReverbParams inside = reverbAt(world, {0, 0, -20});
    CHECK(inside.wet == doctest::Approx(0.5f));
    CHECK(inside.decay == doctest::Approx(3.0f));
    CHECK(inside.damping == doctest::Approx(0.7f));
    CHECK(reverbAt(world, {0, 0, 0}).wet == 0.0f); // 10 m outside
    const float edge = reverbAt(world, {0, 0, -13}).wet; // 2 m outside: half way through the blend
    CHECK(edge > 0.05f);
    CHECK(edge < 0.45f);

    Entity hall = world.create(Transform{{0, 0, -60}}, "Hall");
    world.add<ReverbZone>(hall, ReverbZone{.shape = ReverbZone::Shape::Sphere, .radius = 3.0f, .decay = 6.0f, .wet = 0.2f});
    CHECK(reverbAt(world, {0, 0, -61}).decay == doctest::Approx(6.0f));
    world.get<Transform>(hall).scale = vec3(2.0f); // radius scales with the entity
    CHECK(reverbAt(world, {0, 0, -65}).wet == doctest::Approx(0.2f));

    // The Audio glides to the zone's settings.
    Audio audio(offline());
    Camera camera;
    camera.position = {0, 0, -20};
    for (int i = 0; i < 240; ++i) {
        updateAudio(audio, world, camera, nullptr, kDt);
        audio.update(kDt);
    }
    CHECK(audio.stats().reverb.wet == doctest::Approx(0.5f).epsilon(0.02));
    CHECK(audio.stats().reverb.decay == doctest::Approx(3.0f).epsilon(0.05));
}

TEST_CASE("audio components round-trip through scene JSON") {
    World world;
    Entity e = world.create(Transform{{1, 2, 3}}, "Emitter");
    AudioSource src;
    src.sound = "sounds/fire.wav";
    src.variants = {"sounds/fire2.wav", "sounds/fire3.wav"};
    src.bus = Bus::Ambience;
    src.volume = 0.7f;
    src.pitch = 1.1f;
    src.loop = true;
    src.autoPlay = false;
    src.spatial = false;
    src.minDistance = 2.5f;
    src.maxDistance = 33.0f;
    src.rolloff = Rolloff::Exponential;
    src.spread = 0.4f;
    src.dopplerFactor = 0.5f;
    src.occlusion = true;
    src.reverbSend = 0.6f;
    src.priority = 200;
    src.volumeVariation = 0.1f;
    src.pitchVariation = 0.05f;
    world.add<AudioSource>(e, src);
    world.add<AudioListener>(e, AudioListener{false});
    world.add<ReverbZone>(e, ReverbZone{.shape = ReverbZone::Shape::Sphere, .size = {4, 5, 6}, .radius = 7.0f,
                                        .blendDistance = 1.5f, .decay = 4.5f, .wet = 0.25f, .damping = 0.8f,
                                        .enabled = false});

    REQUIRE(components().find("AudioSource") == components().find<AudioSource>());
    REQUIRE(components().find<AudioListener>());
    REQUIRE(components().find<ReverbZone>());
    CHECK(components().find<AudioSource>()->category == "Audio");

    World copy;
    const SceneResult r = instantiate(copy, entitiesToJson(world, {e}));
    REQUIRE(r.ok());
    REQUIRE(r.entities.size() == 1);
    const Entity c = r.entities[0];
    REQUIRE(copy.has<AudioSource>(c));
    const AudioSource& s = copy.get<AudioSource>(c);
    CHECK(s.sound == src.sound);
    CHECK(s.variants == src.variants);
    CHECK(s.bus == Bus::Ambience);
    CHECK(s.volume == 0.7f);
    CHECK(s.pitch == 1.1f);
    CHECK(s.loop);
    CHECK_FALSE(s.autoPlay);
    CHECK_FALSE(s.spatial);
    CHECK(s.minDistance == 2.5f);
    CHECK(s.maxDistance == 33.0f);
    CHECK(s.rolloff == Rolloff::Exponential);
    CHECK(s.spread == 0.4f);
    CHECK(s.dopplerFactor == 0.5f);
    CHECK(s.occlusion);
    CHECK(s.reverbSend == 0.6f);
    CHECK(s.priority == 200);
    CHECK(s.volumeVariation == 0.1f);
    CHECK(s.pitchVariation == 0.05f);
    CHECK(s.voice() == kNoVoice);
    REQUIRE(copy.has<AudioListener>(c));
    CHECK_FALSE(copy.get<AudioListener>(c).enabled);
    REQUIRE(copy.has<ReverbZone>(c));
    const ReverbZone& z = copy.get<ReverbZone>(c);
    CHECK(z.shape == ReverbZone::Shape::Sphere);
    CHECK(z.size == vec3(4, 5, 6));
    CHECK(z.radius == 7.0f);
    CHECK(z.blendDistance == 1.5f);
    CHECK(z.decay == 4.5f);
    CHECK(z.wet == 0.25f);
    CHECK(z.damping == 0.8f);
    CHECK_FALSE(z.enabled);
}

TEST_CASE("AudioSource components play, follow their entity and stop with it") {
    TempAssets tmp;
    writeWav(tmp.dir / "sounds" / "hum.wav", 0.5f);
    World world;
    Audio audio(offline());
    Camera camera; // listener at (0, 2, 6)

    Entity e = world.create(Transform{{0, 2, 0}}, "Hum");
    AudioSource src;
    src.sound = "sounds/hum.wav";
    src.loop = true;
    world.add<AudioSource>(e, src);
    updateAudio(audio, world, camera, nullptr, kDt);
    audio.update(kDt);
    const VoiceId v = world.get<AudioSource>(e).voice();
    REQUIRE(v != kNoVoice);
    CHECK(audio.voiceInfo(v).distance == doctest::Approx(6.0f));
    world.get<Transform>(e).position = {3, 2, 6};
    updateAudio(audio, world, camera, nullptr, kDt);
    audio.update(kDt);
    CHECK(audio.voiceInfo(v).distance == doctest::Approx(3.0f));
    CHECK(audio.voiceInfo(v).gainRight > audio.voiceInfo(v).gainLeft);

    // Edits apply live.
    world.get<AudioSource>(e).volume = 0.25f;
    world.get<AudioSource>(e).minDistance = 10.0f;
    updateAudio(audio, world, camera, nullptr, kDt);
    audio.update(kDt);
    CHECK(audio.voiceInfo(v).gain == doctest::Approx(0.25f));

    world.get<AudioSource>(e).stop();
    updateAudio(audio, world, camera, nullptr, kDt);
    for (int i = 0; i < 10; ++i) audio.update(kDt);
    CHECK_FALSE(audio.playing(v));
    world.get<AudioSource>(e).play();
    updateAudio(audio, world, camera, nullptr, kDt);
    const VoiceId again = world.get<AudioSource>(e).voice();
    CHECK(again != kNoVoice);
    CHECK(again != v);

    // Removing the component stops the voice.
    world.remove<AudioSource>(e);
    updateAudio(audio, world, camera, nullptr, kDt);
    CHECK_FALSE(audio.playing(again));

    // A missing file plays nothing and doesn't retry every frame.
    Entity bad = world.create("Bad");
    world.add<AudioSource>(bad, AudioSource{.sound = "sounds/missing.wav"});
    updateAudio(audio, world, camera, nullptr, kDt);
    CHECK(world.get<AudioSource>(bad).voice() == kNoVoice);
    CHECK(audio.activeVoices() == 0);
}

TEST_CASE("Luau audio bindings") {
    TempAssets tmp;
    writeWav(tmp.dir / "sounds" / "ping.wav", 0.5f);
    World world;
    PhysicsWorld physics(world);
    Audio audio(offline());
    ScriptEngine scripts(world, physics);
    scripts.setAudio(&audio);

    CHECK(scripts.run(R"(
        local id = audio.play3D("sounds/ping.wav", vec3(4, 0, 0), {volume = 0.5, loop = true, bus = "voice",
                                                                    maxDistance = 30, rolloff = "linear", occlusion = true})
        assert(id ~= nil, "play3D returned nil")
        assert(audio.playing(id))
        audio.setVoicePosition(id, vec3(1, 2, 3))
        audio.setBusVolume("music", 0.25)
        assert(math.abs(audio.busVolume("music") - 0.25) < 1e-6)
        audio.setBusVolume("sfx", 0.0, 2.0)
        audio.setBusMuted("ambience", true)
        assert(audio.play3D("sounds/nope.wav", vec3(0, 0, 0)) == nil)
        local e = world.create("Speaker")
        e:addAudioSource("sounds/ping.wav", {loop = true, maxDistance = 12, bus = "ambience", spread = 0.3,
                                              autoPlay = false, variants = {"sounds/ping.wav"}})
    )", "audio_test"));
    CHECK(audio.activeVoices() == 1);
    CHECK(audio.busVolume(Bus::Music) == doctest::Approx(0.25f));
    CHECK(audio.busMuted(Bus::Ambience));
    audio.update(1.0f);
    CHECK(audio.busVolume(Bus::Sfx) == doctest::Approx(0.5f)); // fading over 2 s
    const VoiceInfo info = audio.voiceInfo(1); // the first voice of this Audio
    CHECK(info.valid);
    CHECK(info.bus == Bus::Voice);
    CHECK(info.position == vec3(1, 2, 3));

    Entity speaker = world.findByName("Speaker");
    REQUIRE(speaker != kNullEntity);
    REQUIRE(world.has<AudioSource>(speaker));
    const AudioSource& src = world.get<AudioSource>(speaker);
    CHECK(src.sound == "sounds/ping.wav");
    CHECK(src.loop);
    CHECK_FALSE(src.autoPlay);
    CHECK(src.maxDistance == 12.0f);
    CHECK(src.bus == Bus::Ambience);
    CHECK(src.spread == doctest::Approx(0.3f));
    REQUIRE(src.variants.size() == 1);

    CHECK(scripts.run("audio.stop(1)", "stop"));
    CHECK(audio.activeVoices() == 0);
    // Bad bus names are script errors, not crashes.
    CHECK_FALSE(scripts.run("audio.setBusVolume('loud', 1)", "bad_bus"));
    CHECK_FALSE(scripts.run("audio.play3D('sounds/ping.wav', vec3(0,0,0), {rolloff = 'cubic'})", "bad_rolloff"));
}

TEST_CASE("the device mixer runs on the dummy driver") {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Audio audio;
    REQUIRE(audio.available());
    audio.setListener(vec3(0.0f), quat(1, 0, 0, 0));
    PlayParams p;
    p.maxDistance = 20.0f;
    const VoiceId v = audio.play3D(makeSound(0.1f, 0.2f, 440.0f), {2, 0, 0}, p);
    CHECK_FALSE(audio.isVirtual(v));
    for (int i = 0; i < 100 && audio.playing(v); ++i) {
        SDL_Delay(10);
        audio.update(0.01f);
    }
    CHECK_FALSE(audio.playing(v)); // mixed to the end by the callback
}

TEST_CASE("bus meters: peak and RMS per bus, after its volume") {
    Audio audio(offline());
    SoundRef dc = makeSound(1.0f, 0.5f);
    PlayParams p;
    p.loop = true;
    REQUIRE(audio.play(dc, p) != kNoVoice); // SFX bus
    audio.update(kDt);
    renderMean(audio, 2048);
    audio.update(kDt);
    const BusMeter sfx = audio.busMeter(Bus::Sfx);
    CHECK(sfx.peak == doctest::Approx(0.5f).epsilon(0.02));
    CHECK(sfx.rms > 0.01f); // smoothed toward 0.5
    CHECK(audio.busMeter(Bus::Music).peak == 0.0f);
    CHECK(audio.busMeter(Bus::Master).peak == doctest::Approx(0.5f).epsilon(0.05));
    for (int i = 0; i < 60; ++i) {
        renderMean(audio, 800);
        audio.update(kDt);
    }
    CHECK(audio.busMeter(Bus::Sfx).rms == doctest::Approx(0.5f).epsilon(0.02));
    // Half the volume: half the level once the old peak has fallen away.
    audio.setBusVolume(Bus::Sfx, 0.5f);
    for (int i = 0; i < 180; ++i) {
        renderMean(audio, 800);
        audio.update(kDt);
    }
    CHECK(audio.busMeter(Bus::Sfx).peak == doctest::Approx(0.25f).epsilon(0.02));
    CHECK(audio.busMeter(Bus::Sfx).rms == doctest::Approx(0.25f).epsilon(0.02));
    // Muted: silent.
    audio.setBusMuted(Bus::Sfx, true);
    for (int i = 0; i < 240; ++i) {
        renderMean(audio, 800);
        audio.update(kDt);
    }
    CHECK(audio.busMeter(Bus::Sfx).peak < 0.01f);
    CHECK(audio.busMeter(Bus::Sfx).rms < 0.01f);
}

TEST_CASE("audio: a voice with a NaN position neither reads outside its sound nor silences the reverb") {
    Mixer mixer(48000, 2);
    const std::vector<float> sound(4800, 0.5f);
    std::vector<float> out(static_cast<size_t>(Mixer::kBlock) * 2);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    MixerVoiceParams bad;
    bad.gainLeft = bad.gainRight = bad.rate = bad.lowPassHz = bad.reverbSend = nan;
    bad.loop = true;
    mixer.start(0, sound.data(), static_cast<i64>(sound.size()), 1, 0.0, bad);
    mixer.render(out.data(), Mixer::kBlock);
    MixerVoiceParams good;
    good.reverbSend = 1.0f;
    good.loop = true;
    mixer.start(1, sound.data(), static_cast<i64>(sound.size()), 1, 0.0, good);
    mixer.setParams(1, bad);
    for (int i = 0; i < 4; ++i) mixer.render(out.data(), Mixer::kBlock);
    mixer.setParams(1, good);
    for (int i = 0; i < 40; ++i) mixer.render(out.data(), Mixer::kBlock);
    for (float v : out) CHECK(std::isfinite(v));
    CHECK(std::abs(out.back()) > 0.1f);
}
