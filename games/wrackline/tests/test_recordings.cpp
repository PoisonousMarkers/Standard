// The recordings the game ships with: all there, readable, clean, and as long as the fight needs them.
#include "Sounds.h"
#include "Recordings.h"
#include "Soundscape.h"
#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <vector>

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

TEST_CASE("recordings: every file in the catalogue is there, clean and used once" * needsRecordings()) {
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
            CHECK(peak < 0.97f); // room for the encoder
            if (!spec->loop) CHECK(std::abs(s->samples().back()) < 0.01f); // no click at the end
        }
    }
    CHECK(listed.size() > 300);
    // Nothing lies in the folder that nobody plays.
    for (const auto& e : std::filesystem::directory_iterator(kFolder))
        if (e.path().extension() == ".ogg") CHECK_MESSAGE(listed.count(e.path().filename().string()) == 1, e.path().filename().string());
}

TEST_CASE("recordings: the machines' weapons, the blasts and the big engines have a version for far away" * needsRecordings()) {
    SoundBank& bank = shipped();
    auto bright = [](const SoundGroup& g) { // how fast it moves for how loud it is: higher sounds move faster
        double moves = 0.0, loud = 0.0;
        for (const SoundRef& s : g.variants) {
            const auto& x = s->samples();
            const size_t step = s->channels();
            for (size_t i = step; i < x.size(); i += step) moves += (x[i] - x[i - step]) * (x[i] - x[i - step]), loud += x[i] * x[i];
        }
        return moves / loud;
    };
    for (const char* name : {"drover_shot", "lark_shot", "bulwark_lob", "bulwark_rail", "shell_burst", "locker_rocket", "locker_blast", "limpet_blast", "bulwark_drive", "locker_drive"}) {
        CAPTURE(name);
        const SoundSpec* s = bank.find(name);
        REQUIRE(s);
        CHECK(s->from < s->to);
        REQUIRE_FALSE(bank.group(s->far).empty());
        if (!s->loop) REQUIRE(bank.group(s->middle).variants.size() == s->files.size());
        if (!s->loop) CHECK(bright(bank.group(s->middle)) < bright(bank.group(name))); // the air takes the top off
        CHECK(bright(bank.group(s->far)) < bright(bank.group(name)) * (s->loop ? 4.0 : 1.0));
    }
}

TEST_CASE("recordings: the takes of one sound are as loud as each other" * needsRecordings()) {
    SoundBank& bank = shipped();
    for (const std::string& name : bank.names()) {
        const SoundGroup& g = bank.group(name);
        if (g.variants.size() < 2 || bank.find(name)->loop) continue;
        CAPTURE(name);
        float least = 1e9f, most = -1e9f;
        for (const SoundRef& s : g.variants) { // the loudest tenth of a second, as an ear weighs it (ITU-R BS.1770, at 48 kHz)
            const auto& x = s->samples();
            const size_t channels = s->channels(), frames = x.size() / channels, n = static_cast<size_t>(s->sampleRate() / 10);
            std::vector<double> power(std::max(frames, n), 0.0);
            for (size_t c = 0; c < channels; ++c) {
                double x1 = 0, x2 = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0;
                for (size_t i = 0; i < frames; ++i) {
                    const double in = x[i * channels + c];
                    const double y = 1.53512485958697 * in - 2.69169618940638 * x1 + 1.19839281085285 * x2 + 1.69065929318241 * y1 - 0.73248077421585 * y2;
                    const double z = y - 2.0 * y1 + y2 + 1.99004745483398 * z1 - 0.99007225036621 * z2;
                    x2 = x1, x1 = in, y2 = y1, y1 = y, z2 = z1, z1 = z;
                    power[i] += z * z;
                }
            }
            double sum = 0.0, top = 0.0;
            for (size_t i = 0; i < power.size(); ++i) {
                sum += power[i];
                if (i >= n) sum -= power[i - n];
                top = std::max(top, sum);
            }
            const float heard = static_cast<float>(10.0 * std::log10(top / static_cast<double>(n)));
            least = std::min(least, heard), most = std::max(most, heard);
        }
        CHECK(most - least < 2.5f);
    }
}

TEST_CASE("recordings: every event of the test has one, and each machine and gun its own" * needsRecordings()) {
    Sounds sounds;
    sounds.use(shipped());
    for (int f = 0; f <= static_cast<int>(Fx::PlayerDown); ++f) {
        CAPTURE(f);
        if (f == static_cast<int>(Fx::RobotStep) || f == static_cast<int>(Fx::PileDriver) || f == static_cast<int>(Fx::Unfolds)) continue; // the second set's: only made ones so far (Sounds.cpp)
        for (int value = 0; value <= static_cast<int>(RobotKind::Locker); ++value)
            if (f != static_cast<int>(Fx::MuzzleFlash) || value < static_cast<int>(kWeaponCount)) CHECK(sounds.recorded(static_cast<Fx>(f), value));
    }
    for (int k = static_cast<int>(Mark::Hit); k <= static_cast<int>(Mark::Kill); ++k) CHECK_FALSE(sounds.markSounds(k).empty());
    auto first = [&](Fx fx, RobotKind k) { return sounds.sounds(fx, static_cast<int>(k)).variants[0]; };
    for (const Fx fx : {Fx::RobotNotice, Fx::RobotHostile}) {
        const std::set<SoundRef> own{first(fx, RobotKind::Drover), first(fx, RobotKind::Lark), first(fx, RobotKind::Picker), first(fx, RobotKind::Bulwark), first(fx, RobotKind::Locker)};
        CHECK(own.size() == 5);
    }
    CHECK(sounds.sounds(Fx::Footstep).variants.size() >= 6);
    // A ram is not a small machine's bump, and the bell lands with a ring that the other two do not have.
    CHECK(first(Fx::Melee, RobotKind::Drover) != first(Fx::Melee, RobotKind::Picker));
    const std::set<SoundRef> ends{first(Fx::RobotDown, RobotKind::Drover), first(Fx::RobotDown, RobotKind::Lark), first(Fx::RobotDown, RobotKind::Picker), first(Fx::RobotDown, RobotKind::Bulwark),
                                  first(Fx::RobotDown, RobotKind::Locker)};
    CHECK(ends.size() == 5);
    CHECK(sounds.sounds(Fx::GadgetLand, 0).variants[0] != sounds.sounds(Fx::GadgetLand, 1).variants[0]);
    std::set<SoundRef> grounds;
    for (const int g : {Sounds::Concrete, Sounds::Water, Sounds::Silt, Sounds::Metal}) grounds.insert(sounds.sounds(Fx::Footstep, g).variants[0]);
    CHECK(grounds.size() == 4);
    CHECK(sounds.sounds(Fx::WallHit, Sounds::Silt).variants[0] != sounds.sounds(Fx::WallHit).variants[0]);
    CHECK(sounds.sounds(Fx::WallHit, Sounds::Metal).variants[0] != sounds.sounds(Fx::WallHit).variants[0]);
}

TEST_CASE("recordings: a warning lasts as long as the attack takes to come" * needsRecordings()) {
    SoundBank& bank = shipped();
    const RobotTuning t;
    auto lasts = [&](const char* name) { return bank.first(name)->durationSeconds(); };
    CHECK(lasts("drover_ram_warn") == doctest::Approx(t.ramWarning).epsilon(0.03));
    CHECK(lasts("bulwark_ram_warn") == doctest::Approx(t.bulwarkRamWarning).epsilon(0.03));
    CHECK(lasts("bulwark_charge") == doctest::Approx(t.railCharge).epsilon(0.03));
    CHECK(lasts("shell_fall") == doctest::Approx(1.2f).epsilon(0.03)); // Shell::flight
    CHECK(lasts("drover_spin") >= t.burstWarning);
    CHECK(lasts("lark_warn") >= t.larkWarning);
    CHECK(lasts("locker_warn") == doctest::Approx(LockerTuning{}.warning).epsilon(0.03));
}

TEST_CASE("recordings: what comes many times over is short, and what you hold a key for lasts" * needsRecordings()) {
    SoundBank& bank = shipped();
    // The seconds until a sound has dropped by 20 dB from its loudest hundredth.
    auto rings = [&](const SoundRef& s) {
        const size_t n = static_cast<size_t>(s->sampleRate()) / 100;
        std::vector<float> level;
        for (size_t i = 0; i + n <= s->samples().size(); i += n) {
            float sum = 0.0f;
            for (size_t k = i; k < i + n; ++k) sum += s->samples()[k] * s->samples()[k];
            level.push_back(std::sqrt(sum / static_cast<float>(n)));
        }
        const float top = *std::max_element(level.begin(), level.end());
        size_t last = 0;
        for (size_t i = 0; i < level.size(); ++i)
            if (level[i] > 0.1f * top) last = i + 1;
        return 0.01f * static_cast<float>(last);
    };
    for (const SoundRef& s : bank.group("limpet_tick").variants) CHECK(s->durationSeconds() <= 0.10f); // the last ones are a tenth of a second apart
    for (const SoundRef& s : bank.group("bell_stroke").variants) CHECK(s->durationSeconds() > 0.5f);   // one rings into the next
    for (const SoundRef& s : bank.group("locker_rocket").variants) CHECK(rings(s) <= 0.75f);           // nine in a second
    for (const SoundRef& s : bank.group("case_open").variants) CHECK(s->durationSeconds() == doctest::Approx(1.0f).epsilon(0.02)); // loot.json: openTime
    // Each beat of a reload is heard at the moment it is seen, so its loudest part comes at once.
    for (const char* name : {"halyard_mag_seat", "scupper_mag_seat", "bodkin_mag_seat", "halyard_bolt_home", "scupper_bolt_home", "bodkin_bolt_home"})
        for (const SoundRef& s : bank.group(name).variants) {
            CAPTURE(name);
            const auto& v = s->samples();
            const auto top = std::max_element(v.begin(), v.end(), [](float a, float b) { return std::abs(a) < std::abs(b); });
            CHECK(static_cast<float>(top - v.begin()) / static_cast<float>(s->sampleRate()) < 0.06f);
            CHECK(s->durationSeconds() < 0.5f);
        }
}

TEST_CASE("recordings: the beats of the new reload are recorded, each gun its own" * needsRecordings()) {
    SoundBank& bank = shipped();
    for (const char* event : {"ReloadHands", "MagazineFree", "MagazineIn", "BoltBack", "BoltHome"})
        for (const int gun : {kHalyard, kScupper, kBodkin}) {
            CAPTURE(event);
            CAPTURE(gun);
            CHECK(bank.find(bank.forEvent(event, gun)));
        }
    Sounds sounds;
    sounds.build();
    sounds.use(bank);
    for (const Fx beat : {Fx::ReloadHands, Fx::MagazineFree, Fx::MagazineIn, Fx::BoltBack, Fx::BoltHome})
        for (const int gun : {kHalyard, kScupper, kBodkin}) CHECK(sounds.recorded(beat, gun));
    CHECK(bank.forEvent("MagazineIn", kScupper) == "scupper_mag_seat");
    CHECK(bank.forEvent("BoltHome", kBodkin) == "bodkin_bolt_home");
    CHECK(bank.forEvent("BoltBack", kHalyard) == "halyard_bolt_back");
}

TEST_CASE("recordings: everything the soundscape and the radio ask for by name exists" * needsRecordings()) {
    SoundBank& bank = shipped();
    for (const char* n : {"drover_drive", "lark_fly", "picker_run", "bulwark_drive", "heart_low", "amb_flats_slack"}) {
        CAPTURE(n);
        REQUIRE(bank.find(n));
        CHECK(bank.find(n)->loop);
    }
    for (const char* n : {"drover_louvre_open", "drover_louvre_shut", "bulwark_vent", "shell_fall", "amb_wind_gust", "flats_creak", "flats_bird", "tail_open", "radio_open",
                          "radio_close", "radio_lost", "music_walk_out", "music_band", "rail_past", "case_open", "case_lid", "case_light", "item_metal", "item_soft", "item_drop",
                          "pickup", "ui_deny", "gun_mod_fit", "mod_barrel", "mod_stock", "sea_down", "locker_drive", "locker_reload", "drover_talk", "lark_talk", "picker_talk", "bulwark_talk", "locker_talk", "wreck_open", "item_found", "core_found"})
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

TEST_CASE("recordings: each of the twelve guns has its own shot, which hits at once and only once" * needsRecordings()) {
    SoundBank& bank = shipped();
    std::set<std::string> own;
    for (const char* name : {"halyard_shot", "scupper_shot", "bodkin_shot", "gaff_shot", "sprat_shot", "fid_shot", "longshore_shot", "windlass_shot", "donkey_shot", "keelson_shot", "bollard_shot",
                             "kedge_shot"}) {
        CAPTURE(name);
        CHECK(bank.forEvent("MuzzleFlash", static_cast<int>(own.size())) == name);
        own.insert(name);
        const SoundGroup& g = bank.group(name);
        CHECK(g.variants.size() >= 6); // a burst never plays one take twice in a row
        for (const SoundRef& s : g.variants) {
            const auto& v = s->samples();
            const size_t ms = static_cast<size_t>(s->sampleRate()) / 1000;
            auto loudest = [&](size_t from, size_t to) {
                float top = 0.0f;
                for (size_t i = from; i < std::min(to, v.size()); ++i) top = std::max(top, std::abs(v[i]));
                return top;
            };
            const float top = loudest(0, v.size());
            CHECK(loudest(0, 5 * ms) > 0.4f * top);          // you press, it is there
            CHECK(loudest(250 * ms, v.size()) < 0.45f * top); // no second bang inside one shot
        }
    }
}

TEST_CASE("recordings: a shot rings on over the flats, and only briefly in a room" * needsRecordings()) {
    Sounds sounds;
    sounds.build();
    sounds.use(shipped());
    for (const bool indoors : {false, true}) {
        CAPTURE(indoors);
        Audio audio(AudioConfig{.device = false});
        sounds.setIndoors(indoors);
        sounds.play(audio, FxEvent{.type = Fx::MuzzleFlash, .value = kHalyard}, vec3(0.0f));
        CHECK(audio.activeVoices() == 2);
        std::vector<float> out(2 * 44100 * 2);
        audio.render(out.data(), static_cast<int>(out.size() / 2));
        audio.update(0.0f);
        CHECK(audio.activeVoices() == (indoors ? 0 : 1));
    }
}
