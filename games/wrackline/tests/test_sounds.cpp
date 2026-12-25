#include "Hud.h"
#include "Sounds.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <set>

using namespace wl;

namespace {
// Seconds, peak and end level of a clip; NaN shows up as a failed comparison.
void checkClip(const SoundRef& s) {
    REQUIRE(s);
    CHECK(s->channels() == 1);
    CHECK(s->durationSeconds() > 0.05f);
    CHECK(s->durationSeconds() < 2.0f);
    float peak = 0.0f, energy = 0.0f;
    bool finite = true;
    for (const float v : s->samples()) {
        finite = finite && std::isfinite(v);
        peak = std::max(peak, std::abs(v));
        energy += v * v;
    }
    CHECK(finite);
    CHECK(peak <= 1.0f);
    CHECK(peak > 0.3f);
    CHECK(energy > 1.0f);
    CHECK(std::abs(s->samples().back()) < 0.01f); // no click at the end
}
} // namespace

TEST_CASE("Every event has a sound that is finite, not clipped and of a sensible length") {
    Sounds sounds;
    CHECK(sounds.count() == 0);
    sounds.build();
    std::set<const void*> clips; // guns without a shot of their own share one
    for (int f = 0; f <= static_cast<int>(Fx::PlayerDown); ++f) {
        const auto fx = static_cast<Fx>(f);
        for (int weapon = 0; weapon < (fx == Fx::MuzzleFlash || (fx >= Fx::ReloadHands && fx <= Fx::BoltHome) ? static_cast<int>(kWeaponCount) : 1); ++weapon) {
            CAPTURE(f);
            CAPTURE(weapon);
            const SoundGroup& g = sounds.sounds(fx, weapon);
            CHECK_FALSE(g.empty());
            for (const SoundRef& s : g.variants) checkClip(s);
            for (const SoundRef& s : g.variants) clips.insert(s.get());
        }
    }
    for (int k = static_cast<int>(Mark::Hit); k <= static_cast<int>(Mark::Kill); ++k) {
        CAPTURE(k);
        const SoundGroup& g = sounds.markSounds(k);
        CHECK_FALSE(g.empty());
        for (const SoundRef& s : g.variants) checkClip(s);
        for (const SoundRef& s : g.variants) clips.insert(s.get());
    }
    CHECK(sounds.markSounds(static_cast<int>(Mark::None)).empty());
    CHECK(sounds.count() == clips.size());
    CHECK(sounds.sounds(Fx::Footstep).variants.size() >= 4);
}

TEST_CASE("The three guns do not share a sound, and the warning lasts as long as the design says") {
    Sounds sounds;
    sounds.build();
    CHECK(sounds.sounds(Fx::MuzzleFlash, kHalyard).variants[0] != sounds.sounds(Fx::MuzzleFlash, kScupper).variants[0]);
    CHECK(sounds.sounds(Fx::MuzzleFlash, kScupper).variants[0] != sounds.sounds(Fx::MuzzleFlash, kBodkin).variants[0]);
    CHECK(sounds.sounds(Fx::RobotWarning).variants[0]->durationSeconds() == doctest::Approx(0.6f).epsilon(0.05));
}

TEST_CASE("Playing works without a sound device, and distance decides what is worth playing") {
    Sounds sounds;
    Audio audio(AudioConfig{.device = false});
    FxEvent e{Fx::Footstep};
    sounds.play(audio, e, vec3(0.0f)); // nothing built yet
    sounds.mark(audio, static_cast<int>(Mark::Hit));
    CHECK(audio.activeVoices() == 0);
    sounds.build();
    sounds.play(audio, e, vec3(0.0f));
    CHECK(audio.activeVoices() == 1);
    sounds.play(audio, e, vec3(200.0f, 0.0f, 0.0f)); // too far for a footstep
    CHECK(audio.activeVoices() == 1);
    e.type = Fx::MuzzleFlash;
    e.value = kBodkin;
    sounds.play(audio, e, vec3(200.0f, 0.0f, 0.0f)); // not for a gun
    CHECK(audio.activeVoices() == 2);
    sounds.mark(audio, static_cast<int>(Mark::Weak));
    CHECK(audio.activeVoices() == 3);
    sounds.mark(audio, 99);
    CHECK(audio.activeVoices() == 3);
    sounds.setVolume(0.0f);
    sounds.play(audio, e, vec3(0.0f));
    CHECK(audio.activeVoices() == 3);
}

TEST_CASE("A splash goes by its size, a hit on a wall not by the gun, and a step by the ground") {
    Sounds sounds;
    FxEvent e{.type = Fx::Splash, .value = 1, .strength = 0.3f}; // a fog pot falls into the water
    CHECK(sounds.heardAs(e) == 0);
    e.strength = 0.8f;
    CHECK(sounds.heardAs(e) == 1);
    e = {.type = Fx::WallHit, .value = kBodkin};
    CHECK(sounds.heardAs(e) == Sounds::Concrete);
    e = {.type = Fx::Footstep, .value = Sounds::Silt, .strength = 0.6f};
    CHECK(sounds.heardAs(e) == Sounds::Silt);
    CHECK(sounds.heardAs({.type = Fx::MuzzleFlash, .value = kScupper}) == kScupper);

    sounds.setSurface([](const FxEvent& at) { return at.position.x > 0.0f ? Sounds::Metal : Sounds::Concrete; });
    e = {.type = Fx::WallHit, .position = {1, 0, 0}, .value = kBodkin};
    CHECK(sounds.heardAs(e) == Sounds::Metal);
    e = {.type = Fx::Footstep, .position = {1, 0, 0}};
    CHECK(sounds.heardAs(e) == Sounds::Metal);
    e.value = Sounds::Water; // what the game knows itself comes first
    CHECK(sounds.heardAs(e) == Sounds::Water);
}

TEST_CASE("A rail shot is heard going by, but not by whoever it hits or by those far from its line") {
    const FxEvent rail{.type = Fx::Rail, .position = {0, 1, 0}, .normal = {0, 0, -1}, .strength = 100.0f};
    vec3 at(0.0f);
    CHECK(Sounds::railPasses(rail, {3, 1, -50}, &at));
    CHECK(glm::length(at - vec3(0, 1, -50)) < 0.01f);
    CHECK_FALSE(Sounds::railPasses(rail, {Sounds::kPastWithin + 1.0f, 1, -50}));
    CHECK_FALSE(Sounds::railPasses(rail, {0, 1, 2}));     // behind the gun
    CHECK_FALSE(Sounds::railPasses(rail, {0, 1, -100}));  // at its end
    CHECK_FALSE(Sounds::railPasses(rail, {1, 1, -3}));    // beside the gun you hear only the gun
}
