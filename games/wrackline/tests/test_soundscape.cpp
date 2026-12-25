// The recorded sounds: the catalogue, the loops that follow the machines, and the radio.
#include "OwnTemp.h"
#include "Sounds.h"
#include "Soundscape.h"
#include <random>
#include <SDL3/SDL_timer.h>
#include <doctest/doctest.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

namespace wl {

namespace {

namespace fs = std::filesystem;
constexpr float kDt = 1.0f / 60.0f;

// A folder with a catalogue and small sounds, so these tests need no recordings.
struct Folder {
    fs::path dir;
    explicit Folder(const char* name) : dir(ownTemp() / ("wl_audio_" + std::string(name) + "_" + std::to_string(std::random_device{}()))) { fs::create_directories(dir); }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
    std::string path() const { return dir.string(); }
    void text(const char* file, const std::string& s) const { std::ofstream(dir / file, std::ios::binary) << s; }
    void wav(const std::string& file, float seconds) const {
        const u32 rate = 8000, n = static_cast<u32>(seconds * static_cast<float>(rate)), bytes = n * 2;
        std::string out;
        auto put = [&](u32 v, int size) {
            for (int i = 0; i < size; ++i) out += static_cast<char>((v >> (8 * i)) & 0xffu);
        };
        out += "RIFF";
        put(36 + bytes, 4);
        out += "WAVEfmt ";
        put(16, 4);
        put(1, 2);
        put(1, 2);
        put(rate, 4);
        put(rate * 2, 4);
        put(2, 2);
        put(16, 2);
        out += "data";
        put(bytes, 4);
        for (u32 i = 0; i < n; ++i) put(static_cast<u32>(static_cast<i32>(8000.0f * std::sin(static_cast<float>(i) * 0.3f))) & 0xffffu, 2);
        text(file.c_str(), out);
    }
};

// Every sound the soundscape asks for, half a second each, and lines of one second.
void fill(const Folder& f) {
    std::string sounds;
    auto add = [&](const std::string& name, float seconds, bool loop) {
        f.wav(name + ".wav", seconds);
        if (!sounds.empty()) sounds += ",\n";
        sounds += "\"" + name + "\": {\"files\": [\"" + name + ".wav\"], \"farthest\": 80, \"loop\": " + (loop ? "true" : "false") + "}";
    };
    for (const char* n : {"drover_drive", "lark_fly", "picker_run", "bulwark_drive", "locker_drive", "heart_low", "amb_flats_slack", "music_walk_out"}) add(n, 0.5f, true);
    for (const char* n : {"drover_louvre_open", "drover_louvre_shut", "bulwark_vent", "shell_fall", "amb_wind_gust", "flats_creak", "flats_bird", "tail_open", "shot", "drover_talk", "lark_talk", "picker_talk", "bulwark_talk", "locker_talk"}) add(n, 0.5f, false);
    for (const char* n : {"radio_open", "radio_close", "radio_lost"}) add(n, 0.2f, false);
    for (const char* n : {"radio_out_1", "radio_out_2", "radio_out_3", "radio_drover", "radio_lark", "radio_bulwark", "radio_hurt", "radio_horn_1300"}) add(n, 1.0f, false);
    f.text("sounds.json", "{\"sounds\": {" + sounds + "}, \"events\": {\"MuzzleFlash:0\": \"shot\", \"Jump\": \"shot\"}, \"marks\": {\"Kill\": \"shot\"}}");
}

// One picture's worth of sound: without a device the clock of a voice only runs when it is mixed.
void mix(Audio& audio) {
    static std::vector<float> out(2 * 800);
    audio.update(kDt);
    audio.render(out.data(), 800);
}

struct Game {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning;
    Sim sim{world, physics, nav, tuning, art, 7};
    Audio audio{AudioConfig{.device = false}};
    Soundscape scape;
    PlayerInput in;

    void run(float seconds, Soundscape::Place place = Soundscape::Place::Playing) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            if (place == Soundscape::Place::Playing) {
                sim.look(vec2(0.0f), false, kDt);
                sim.step(in, kDt);
                nav.step(kDt);
                physics.step(kDt);
                world.flushDestroyed();
                sim.fx.clear();
                sim.marks.clear();
            }
            audio.setListener(sim.motor().feet(), quat(1, 0, 0, 0));
            scape.update(audio, sim, place, kDt);
            mix(audio);
        }
    }
};

// One radio on its own.
struct Talk {
    Folder folder{"radio"};
    Audio audio{AudioConfig{.device = false}};
    SoundBank bank;
    Radio radio;
    std::vector<std::string> said;
    Talk() {
        fill(folder);
        REQUIRE(bank.load(folder.path()));
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            radio.update(audio, bank, kDt);
            mix(audio);
            if (!radio.line().empty() && (said.empty() || said.back() != radio.line())) said.push_back(radio.line());
        }
    }
};

} // namespace

TEST_CASE("sound bank: a catalogue is read, and a bad one leaves silence instead of a crash") {
    SoundBank bank;
    std::string error;
    CHECK_FALSE(bank.load("/no/such/folder", &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(bank.parse("{ not json", &error));
    CHECK_FALSE(bank.parse("[]", &error));
    CHECK(bank.group("anything").empty());
    CHECK(bank.first("anything") == nullptr);
    CHECK(bank.forEvent("Jump", 0).empty());

    REQUIRE(bank.parse(R"({"sounds": {"a": {"files": ["a_1.ogg", "a_2.ogg"], "volume": 0.5, "nearest": 4, "farthest": 90, "loop": true},
                                      "odd": {"files": "no list", "volume": "loud", "nearest": -3, "farthest": 0}},
                           "events": {"Footstep:1": "wet", "Footstep": "dry"}, "marks": {"Kill": "a"}})", &error));
    REQUIRE(bank.find("a"));
    CHECK(bank.find("a")->files.size() == 2);
    CHECK(bank.find("a")->volume == doctest::Approx(0.5f));
    CHECK(bank.find("a")->farthest == doctest::Approx(90.0f));
    CHECK(bank.find("a")->loop);
    REQUIRE(bank.find("odd"));
    CHECK(bank.find("odd")->files.empty());
    CHECK(bank.find("odd")->farthest > bank.find("odd")->nearest);
    CHECK(bank.forEvent("Footstep", 1) == "wet");
    CHECK(bank.forEvent("Footstep", 2) == "dry"); // any other value
    CHECK(bank.forMark("Kill") == "a");
    CHECK(bank.group("a").empty()); // the files are not there
}

TEST_CASE("sounds: a recording takes the place of the made-up sound, for its own gun only") {
    Folder f("over");
    fill(f);
    SoundBank bank;
    REQUIRE(bank.load(f.path()));
    Sounds sounds;
    sounds.build();
    const SoundRef made = sounds.sounds(Fx::MuzzleFlash, kScupper).variants[0];
    CHECK_FALSE(sounds.recorded(Fx::MuzzleFlash, kHalyard));
    sounds.use(bank);
    CHECK(sounds.recorded(Fx::MuzzleFlash, kHalyard));
    CHECK_FALSE(sounds.recorded(Fx::MuzzleFlash, kScupper));
    CHECK(sounds.sounds(Fx::MuzzleFlash, kHalyard).variants[0] == bank.first("shot"));
    CHECK(sounds.sounds(Fx::MuzzleFlash, kScupper).variants[0] == made);
    CHECK(sounds.sounds(Fx::Jump, 5).variants[0] == bank.first("shot"));
    CHECK(sounds.markSounds(static_cast<int>(Mark::Kill)).variants[0] == bank.first("shot"));

    // A shot brings its echo, but a burst does not pile them up.
    Audio audio(AudioConfig{.device = false});
    FxEvent e{Fx::MuzzleFlash};
    sounds.play(audio, e, vec3(0.0f));
    CHECK(audio.activeVoices() == 2);
    for (int i = 0; i < 4; ++i) sounds.play(audio, e, vec3(0.0f));
    CHECK(audio.activeVoices() == 6);
}

TEST_CASE("sounds: a sound has other recordings for further off, and they fade over without a dip or a jump") {
    SoundSpec s;
    CHECK(s.versions(500.0f).near == 1.0f); // nothing else to hear
    s.from = 20.0f, s.to = 80.0f;
    for (const bool middle : {false, true})
        for (const bool far : {false, true}) {
            s.middle = middle ? "m" : "", s.far = far ? "f" : "";
            Versions last = s.versions(0.0f);
            CHECK(last.near == 1.0f);
            for (float d = 0.0f; d < 120.0f; d += 0.5f) {
                const Versions v = s.versions(d);
                CHECK(v.near * v.near + v.middle * v.middle + v.far * v.far == doctest::Approx(1.0f));
                CHECK(std::abs(v.near - last.near) + std::abs(v.middle - last.middle) + std::abs(v.far - last.far) < 0.08f);
                last = v;
            }
            CHECK(last.near == doctest::Approx(middle || far ? 0.0f : 1.0f));
            CHECK(last.far == doctest::Approx(far ? 1.0f : 0.0f));
        }
    CHECK(s.versions(50.0f).middle == doctest::Approx(1.0f)); // halfway

    Folder f("versions");
    for (const char* n : {"a.wav", "b.wav", "c.wav"}) f.wav(n, 0.5f);
    f.text("sounds.json", R"({"sounds": {
        "near": {"files": ["a.wav"], "middle": "mid", "far": "far", "reach": [20, 80]}, "mid": {"files": ["b.wav"]}, "far": {"files": ["c.wav"]},
        "broken": {"files": ["a.wav"], "far": "nowhere", "reach": [20, 80]}},
        "events": {"RobotMuzzle:0": "near", "Shell": "broken"}})");
    SoundBank bank;
    REQUIRE(bank.load(f.path()));
    Sounds sounds;
    sounds.use(bank);
    auto only = [&](float metres, const char* name) {
        const auto h = sounds.heard(Fx::RobotMuzzle, 0, metres);
        return h.size() == 1 && h[0].group->variants[0] == bank.first(name);
    };
    CHECK(only(5.0f, "near"));
    CHECK(only(50.0f, "mid"));
    CHECK(only(120.0f, "far"));
    CHECK(sounds.heard(Fx::RobotMuzzle, 0, 35.0f).size() == 2);
    auto carried = [&](float metres) { // what is left of it, before the last fade to silence
        float power = 0.0f;
        for (const auto& h : sounds.heard(Fx::RobotMuzzle, 0, metres)) power += std::pow(h.volume * std::min(6.0f * h.carries / metres, 1.0f), 2.0f);
        return power;
    };
    for (float d = 10.0f; d < 190.0f; d += 1.0f) CHECK(carried(d + 1.0f) < carried(d) * 1.03f); // further is never louder
    const auto broken = sounds.heard(Fx::Shell, 0, 120.0f); // its far recording is missing: the near one stays
    REQUIRE(broken.size() == 1);
    CHECK(broken[0].volume == 1.0f);

    Audio audio(AudioConfig{.device = false});
    FxEvent e{Fx::RobotMuzzle};
    e.position = vec3(35.0f, 0.0f, 0.0f);
    sounds.play(audio, e, vec3(0.0f));
    CHECK(audio.activeVoices() == 2);
}

TEST_CASE("soundscape: machines are heard while they live, pause with the game and go with the area") {
    Folder f("scape");
    fill(f);
    Game g;
    std::string error;
    REQUIRE_MESSAGE(g.scape.load(f.path(), &error), error);
    g.sim.start(Area::Pen);
    g.scape.arrive(g.audio);
    g.run(0.5f);
    const size_t living = g.scape.machines(); // in every area; the far ones cost nothing
    CHECK(living == static_cast<size_t>(std::count_if(g.sim.robots().begin(), g.sim.robots().end(), [](const auto& r) {
              return !r->dead() && r->kind() != RobotKind::Board && r->kind() != RobotKind::RackPlate && r->kind() != RobotKind::Dummy;
          })));
    CHECK(living > 0);
    CHECK(g.scape.air("amb_flats_slack") > 0.0f);
    CHECK_FALSE(g.audio.musicPlaying()); // never in the field
    g.run(0.5f, Soundscape::Place::Paused);
    CHECK(g.scape.machines() == 0);
    CHECK(g.scape.air("amb_flats_slack") > 0.0f);
    CHECK_FALSE(g.audio.musicPlaying());
    g.run(0.2f);
    CHECK(g.scape.machines() == living);
    g.run(0.5f, Soundscape::Place::Menu);
    CHECK(g.scape.machines() == 0);
    CHECK(g.audio.musicPlaying());
    CHECK_FALSE(g.scape.radio().talking());
    g.run(2.0f);
    CHECK_FALSE(g.audio.musicPlaying());

    g.sim.start(Area::Course);
    g.scape.arrive(g.audio);
    CHECK(g.scape.machines() == 0);
    g.scape.stop(g.audio);
    for (int i = 0; i < 60; ++i) mix(g.audio);
    CHECK(g.audio.activeVoices() == 0);
}

TEST_CASE("soundscape: one air fades into the other, a loop stays with its place, and one track follows another") {
    Folder f("air");
    fill(f);
    Game g;
    REQUIRE(g.scape.load(f.path()));
    g.sim.start(Area::Course);
    g.run(2.5f);
    CHECK(g.scape.air("amb_flats_slack") == doctest::Approx(1.0f));
    CHECK_FALSE(g.audio.ambiencePlaying()); // the engine's one channel is free for others
    g.scape.setAir({{"heart_low", 1.0f}, {"no_such_air", 1.0f}});
    g.run(1.0f);
    CHECK(g.scape.air("amb_flats_slack") == doctest::Approx(0.5f).epsilon(0.03));
    CHECK(g.scape.air("heart_low") == doctest::Approx(0.5f).epsilon(0.03));
    g.run(1.2f);
    CHECK(g.scape.air("amb_flats_slack") == 0.0f);
    CHECK(g.scape.air("no_such_air") == 0.0f);

    const vec3 at = g.sim.motor().feet() + vec3(5, 0, 0);
    g.scape.setLoops({{"winch", "drover_drive", at}});
    g.run(0.2f);
    const VoiceId v = g.scape.loop("winch");
    CHECK(g.audio.playing(v));
    g.scape.setLoops({{"winch", "drover_drive", at + vec3(3, 0, 0)}});
    g.run(0.1f);
    CHECK(g.scape.loop("winch") == v);
    CHECK(g.audio.voiceInfo(v).position.x == doctest::Approx(at.x + 3.0f));
    g.run(0.5f, Soundscape::Place::Paused);
    CHECK_FALSE(g.audio.playing(v));
    g.run(0.1f);
    CHECK(g.audio.playing(g.scape.loop("winch")));
    g.scape.setLoops({});
    g.run(0.5f);
    CHECK(g.scape.loop("winch") == kNoVoice);

    g.scape.setMusic("music_walk_out");
    g.run(0.1f);
    CHECK(g.audio.musicPlaying());
    g.scape.setMusic("");
    g.run(2.0f);
    CHECK_FALSE(g.audio.musicPlaying());
}

TEST_CASE("soundscape: every shell is heard falling once") {
    Folder f("shells");
    fill(f);
    Game g;
    REQUIRE(g.scape.load(f.path()));
    g.sim.start(Area::Course);
    g.run(0.1f);
    const int before = g.audio.activeVoices();
    const vec3 near = g.sim.motor().feet() + vec3(6, 0, 0);
    g.sim.context().lob(near + vec3(20, 0, 0), near, 1.2f, 0.0f, 3.0f);
    g.sim.context().lob(near + vec3(20, 0, 0), near + vec3(0, 0, 4), 1.2f, 0.0f, 3.0f);
    g.run(0.2f);
    CHECK(g.sim.shells().size() == 2);
    CHECK(g.audio.activeVoices() == before + 2);
}

TEST_CASE("soundscape: a calm machine talks to itself, one at a time, and says nothing once it has seen you") {
    Folder f("talk");
    fill(f);
    Game g;
    REQUIRE(g.scape.load(f.path()));
    g.sim.start(Area::Pen);
    std::set<const sd::Sound*> talk;
    for (const char* n : {"drover_talk", "lark_talk", "picker_talk", "bulwark_talk", "locker_talk"}) talk.insert(g.scape.bank().first(n).get());
    std::set<VoiceId> heard;
    auto listen = [&](float seconds) {
        heard.clear();
        size_t most = 0;
        for (float t = 0.0f; t < seconds; t += 0.1f) {
            g.run(0.1f);
            size_t now = 0;
            for (VoiceId v = 1; v < 4000; ++v)
                if (talk.contains(g.audio.voiceInfo(v).sound)) ++now, heard.insert(v);
            most = std::max(most, now);
        }
        return most;
    };
    auto calm = [&] { return std::count_if(g.sim.robots().begin(), g.sim.robots().end(), [](const auto& r) { return !r->dead() && r->mood() == Mood::Working; }); };
    REQUIRE(calm() > 0);
    CHECK(listen(40.0f) == 1); // never two together
    CHECK(heard.size() >= 3);
    CHECK(heard.size() <= 16);
}

TEST_CASE("soundscape: the heart is heard only when you are badly hurt, and nothing beats when you are down") {
    Folder f("heart");
    fill(f);
    Game g;
    REQUIRE(g.scape.load(f.path()));
    g.sim.start(Area::Course);
    // Which sounds are playing: voices are numbered from 1.
    auto beating = [&] {
        const sd::Sound* heart = g.scape.bank().first("heart_low").get();
        for (VoiceId v = 1; v < 200; ++v)
            if (g.audio.voiceInfo(v).sound == heart) return true;
        return false;
    };
    g.run(0.5f);
    CHECK_FALSE(beating());
    g.sim.setHealth(0.2f * g.tuning.health.health);
    g.run(0.5f);
    CHECK(beating());
    g.sim.setHealth(g.tuning.health.health);
    g.run(1.5f);
    CHECK_FALSE(beating());
    g.sim.setHealth(0.0f);
    g.run(0.5f);
    CHECK_FALSE(beating());
}

TEST_CASE("soundscape: without the recordings the game runs in silence") {
    Game g;
    CHECK_FALSE(g.scape.load("/no/such/folder"));
    g.sim.start(Area::Pen);
    g.scape.arrive(g.audio);
    g.run(1.0f);
    g.run(0.1f, Soundscape::Place::Menu);
    CHECK(g.audio.activeVoices() == 0);
}

TEST_CASE("radio: one line at a time, in order, and hints only once") {
    Talk t;
    CHECK(t.radio.say("radio_out_1"));
    CHECK(t.radio.sayOnce("radio_drover"));
    CHECK_FALSE(t.radio.sayOnce("radio_drover"));
    CHECK(t.radio.say("no_such_line")); // passed over when its turn comes
    CHECK_FALSE(t.radio.say("radio_lark")); // enough is waiting
    t.run(8.0f);
    CHECK(t.said == std::vector<std::string>{"radio_out_1", "radio_drover"});
    CHECK_FALSE(t.radio.talking());
    t.radio.reset();
    CHECK(t.radio.sayOnce("radio_drover"));
}

TEST_CASE("radio: a horn cuts chatter short") {
    Talk t;
    t.radio.say("radio_out_1");
    t.radio.say("radio_out_2");
    t.run(0.5f);
    CHECK(t.radio.line() == "radio_out_1");
    CHECK(t.radio.say("radio_horn_1300", true));
    t.run(0.6f); // the closing and the opening click
    CHECK(t.radio.line() == "radio_horn_1300");
    t.run(5.0f);
    CHECK(t.said == std::vector<std::string>{"radio_out_1", "radio_horn_1300"});
}

TEST_CASE("radio: a line waits for the shooting to stop, but a horn does not and nothing waits for ever") {
    Talk t;
    const auto under = [&](float seconds) {
        for (float s = 0.0f; s < seconds; s += 0.1f) t.radio.shots(), t.run(0.1f);
    };
    t.radio.say("radio_out_1");
    under(3.0f);
    CHECK_FALSE(t.radio.talking());
    t.run(Radio::kAfterShots + 0.5f);
    CHECK(t.radio.line() == "radio_out_1");
    t.run(5.0f);
    t.radio.say("radio_out_2");
    under(Radio::kWaitsLongest + 1.0f);
    CHECK(t.radio.talking());
    t.radio.say("radio_horn_1300", true);
    under(1.0f);
    CHECK(t.radio.line() == "radio_horn_1300");
}

TEST_CASE("radio: past Pumphouse Nine the voice breaks up and nothing new is said") {
    Talk t;
    t.radio.say("radio_out_1");
    t.radio.say("radio_out_2");
    t.run(0.5f);
    t.radio.setInReach(false);
    t.run(0.1f);
    CHECK(t.radio.line().empty());
    CHECK(t.radio.waiting() == 0);
    CHECK_FALSE(t.radio.say("radio_horn_1300", true));
    t.run(2.0f);
    CHECK_FALSE(t.radio.talking());
    t.radio.setInReach(true);
    CHECK(t.radio.say("radio_out_3"));
    t.run(0.5f);
    CHECK(t.radio.line() == "radio_out_3");
}

} // namespace wl
