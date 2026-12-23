// The recordings the game ships with: all there, readable, clean, and as long as the fight needs them.
#include "Sounds.h"
#include "Soundscape.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>

using namespace wl;

namespace {
const std::string kFolder = std::string(WL_DATA_DIR) + "/../audio";

SoundBank& shipped() {
    static SoundBank bank;
    static const bool ok = bank.load(kFolder);
    REQUIRE(ok);
    return bank;
}
} // namespace

TEST_CASE("recordings: every file in the catalogue is there, clean and used once") {
    SoundBank& bank = shipped();
    std::set<std::string> listed;
    for (const std::string& name : bank.names()) {
        CAPTURE(name);
        const SoundSpec* spec = bank.find(name);
        REQUIRE(spec);
        const SoundGroup& g = bank.group(name);
        CHECK(g.variants.size() == spec->files.size());
        CHECK_FALSE(g.empty());
        for (const std::string& f : spec->files) CHECK(listed.insert(f).second);
        for (const SoundRef& s : g.variants) {
            CHECK(s->sampleRate() == 48000);
            CHECK(s->durationSeconds() > 0.05f);
            float peak = 0.0f;
            for (const float v : s->samples()) peak = std::max(peak, std::abs(v));
            CHECK(peak > 0.02f);
            CHECK(peak <= 1.0f);
            if (!spec->loop) CHECK(std::abs(s->samples().back()) < 0.01f); // no click at the end
        }
    }
    CHECK(listed.size() > 300);
    // Nothing lies in the folder that nobody plays.
    for (const auto& e : std::filesystem::directory_iterator(kFolder))
        if (e.path().extension() == ".ogg") CHECK_MESSAGE(listed.count(e.path().filename().string()) == 1, e.path().filename().string());
}

TEST_CASE("recordings: every event of the test has one, and each machine and gun its own") {
    Sounds sounds;
    sounds.use(shipped());
    for (int f = 0; f <= static_cast<int>(Fx::PlayerDown); ++f) {
        CAPTURE(f);
        for (int value = 0; value <= static_cast<int>(RobotKind::Bulwark); ++value)
            if (f != static_cast<int>(Fx::MuzzleFlash) || value < static_cast<int>(kWeaponCount)) CHECK(sounds.recorded(static_cast<Fx>(f), value));
    }
    for (int k = static_cast<int>(Mark::Hit); k <= static_cast<int>(Mark::Kill); ++k) CHECK_FALSE(sounds.markSounds(k).empty());
    auto first = [&](Fx fx, RobotKind k) { return sounds.sounds(fx, static_cast<int>(k)).variants[0]; };
    for (const Fx fx : {Fx::RobotNotice, Fx::RobotHostile}) {
        const std::set<SoundRef> own{first(fx, RobotKind::Drover), first(fx, RobotKind::Lark), first(fx, RobotKind::Picker), first(fx, RobotKind::Bulwark)};
        CHECK(own.size() == 4);
    }
    CHECK(sounds.sounds(Fx::Footstep).variants.size() >= 6);
}

TEST_CASE("recordings: a warning lasts as long as the attack takes to come") {
    SoundBank& bank = shipped();
    const RobotTuning t;
    auto lasts = [&](const char* name) { return bank.first(name)->durationSeconds(); };
    CHECK(lasts("drover_ram_warn") == doctest::Approx(t.ramWarning).epsilon(0.03));
    CHECK(lasts("bulwark_ram_warn") == doctest::Approx(t.bulwarkRamWarning).epsilon(0.03));
    CHECK(lasts("bulwark_charge") == doctest::Approx(t.railCharge).epsilon(0.03));
    CHECK(lasts("shell_fall") == doctest::Approx(1.2f).epsilon(0.03)); // Shell::flight
    CHECK(lasts("drover_spin") >= t.burstWarning);
    CHECK(lasts("lark_warn") >= t.larkWarning);
}

TEST_CASE("recordings: everything the soundscape and the radio ask for by name exists") {
    SoundBank& bank = shipped();
    for (const char* n : {"drover_drive", "lark_fly", "picker_run", "bulwark_drive", "breath_tired", "heart_low", "amb_flats_slack"}) {
        CAPTURE(n);
        REQUIRE(bank.find(n));
        CHECK(bank.find(n)->loop);
    }
    for (const char* n : {"drover_louvre_open", "drover_louvre_shut", "bulwark_vent", "shell_fall", "amb_wind_gust", "flats_creak", "flats_bird", "tail_open", "radio_open",
                          "radio_close", "radio_lost", "music_walk_out", "music_band"})
        CHECK_MESSAGE(bank.find(n), n);
    int lines = 0;
    for (const std::string& name : bank.names())
        if (!bank.find(name)->text.empty()) ++lines;
    CHECK(lines == 42);
    for (const char* n : {"radio_out_1", "radio_out_2", "radio_out_3", "radio_drover", "radio_lark", "radio_bulwark", "radio_hurt"}) {
        REQUIRE_MESSAGE(bank.find(n), n);
        CHECK_FALSE(bank.find(n)->text.empty());
    }
}
