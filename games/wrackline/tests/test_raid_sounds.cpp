// What a raid sounds like, on the real raid without a screen: the air of its sites, the horns, the ways out, the
// radio's reach, the loudspeakers, and going on with a saved raid.
#include "FlatsLand.h"
#include "LootFiles.h"
#include "Machine.h"
#include "OwnTemp.h"
#include "RaidDeal.h"
#include "RaidSounds.h"
#include "Recordings.h"
#include "Sounds.h"
#include "assets/Assets.h"
#include <random>
#include <SDL3/SDL_timer.h>
#include <filesystem>
#include <set>

using namespace wl;

namespace {

namespace fs = std::filesystem;
constexpr float kDt = 1.0f / 60.0f;
using Place = Soundscape::Place;

const LootData& items() {
    static const LootData d = shippedLoot();
    return d;
}

// The shipped names with short stand-ins for the recordings: loops of half a second, everything else one second.
struct Folder {
    fs::path dir = ownTemp() / ("wl_raid_sounds_" + std::to_string(std::random_device{}()));
    Folder() {
        fs::create_directories(dir);
        wav("loop.wav", 0.5f);
        wav("shot.wav", 1.0f);
        wav("click.wav", 0.1f);
        Json j = Json::parse(dataText("../audio/sounds.json"));
        for (auto& [name, s] : j["sounds"].items())
            s["files"] = Json::array({s.contains("loop") ? "loop.wav" : name == "radio_open" || name == "radio_close" || name == "radio_lost" ? "click.wav" : "shot.wav"});
        std::ofstream(dir / "sounds.json", std::ios::binary) << j.dump();
    }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
    void wav(const char* file, float seconds) const {
        const u32 rate = 8000, n = static_cast<u32>(seconds * static_cast<float>(rate)), bytes = n * 2;
        std::string out;
        auto put = [&](u32 v, int size) {
            for (int i = 0; i < size; ++i) out += static_cast<char>((v >> (8 * i)) & 0xffu);
        };
        out += "RIFF", put(36 + bytes, 4);
        out += "WAVEfmt ", put(16, 4), put(1, 2), put(1, 2), put(rate, 4), put(rate * 2, 4), put(2, 2), put(16, 2);
        out += "data", put(bytes, 4);
        for (u32 i = 0; i < n; ++i) put(static_cast<u32>(static_cast<i32>(8000.0f * std::sin(static_cast<float>(i) * 0.3f))) & 0xffffu, 2);
        std::ofstream(dir / file, std::ios::binary) << out;
    }
};

// No machine sees anybody, unless a test wants it.
Tuning blinded() {
    Tuning t;
    RobotTuning& r = t.robots;
    r.droverSightRange = r.droverSenses = r.droverBlind = r.larkSees = r.pickerSees = r.bulwarkSees = t.locker.sees = 0.01f;
    return t;
}

struct Play {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
    Art art;
    Tuning tuning = blinded();
    RaidRules rules;
    LandRef land;
    RaidGame game{world, physics, nav, tuning, rules, items(), art, land};
    RaidProfile profile;
    Audio audio{AudioConfig{.device = false}};
    Soundscape scape;
    RaidSounds sounds;
    std::vector<std::string> radio; // every line, in order
    RaidUse use;
    float worstCut = 0.0f; // the biggest change of any air in one frame

    explicit Play(const std::string& folder, LandRef l = greyLand()) : land(std::move(l)) {
        scape.load(folder);
        profile.home = RaidGame::firstHome(items());
    }
    void begin(RaidGame::Kit kit = RaidGame::Kit::Own, const RaidDeal* deal = nullptr) {
        game.begin(profile, kit, 1, deal);
        arrive();
    }
    void arrive() {
        scape.arrive(audio);
        sounds.arrive(audio, scape, game, *land);
    }
    // One picture, with what happened in it.
    void frame(Place place = Place::Playing) {
        if (place == Place::Playing) {
            game.step({}, use, kDt);
            use.pressed = false;
            physics.step(kDt);
            game.sim().fx.clear();
            game.sim().marks.clear();
            game.loot().events.clear();
        }
        for (const RaidEvent& e : game.events) sounds.tell(e);
        game.events.clear();
        const vec3 eye = game.sim().motor().feet() + vec3(0.0f, 1.7f, 0.0f);
        audio.setListener(eye, quat(1, 0, 0, 0));
        std::map<std::string, float> was;
        for (const char* n : kAirs) was[n] = scape.air(n);
        sounds.update(audio, scape, game, place, eye, kDt);
        scape.update(audio, game.sim(), place, kDt);
        for (const char* n : kAirs) worstCut = std::max(worstCut, std::abs(scape.air(n) - was[n]));
        static std::vector<float> out(2 * 800);
        audio.update(kDt);
        audio.render(out.data(), 800);
        const std::string& line = scape.radio().line();
        if (!line.empty() && line != m_line) radio.push_back(line);
        m_line = line;
    }
    void run(float seconds, Place place = Place::Playing) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) frame(place);
    }
    void press() { use.pressed = true, frame(); }
    void clock(double seconds) { game.skipAhead(static_cast<float>(seconds - game.raid()->seconds())); }
    void stand(const vec3& at) { game.sim().motor().teleport(at); }
    int played(const std::string& name) const { return static_cast<int>(std::count(sounds.played.begin(), sounds.played.end(), name)); }
    int said(const std::string& line) const { return static_cast<int>(std::count(radio.begin(), radio.end(), line)); }
    bool saidAny(const std::string& start) const {
        return std::any_of(radio.begin(), radio.end(), [&](const std::string& l) { return l.starts_with(start); });
    }
    size_t exit(const std::string& name) const {
        for (size_t i = 0; i < game.raid()->exits(); ++i)
            if (game.raid()->place(i).name == name) return i;
        FAIL("no such exit");
        return 0;
    }
    static constexpr const char* kAirs[] = {"amb_flats_slack", "amb_flats_ebb", "amb_flood_near", "amb_flood_roar", "amb_pumphouse", "amb_cable_halls", "amb_keelyard", "amb_outfall", "amb_lightship", "amb_underwater"};

private:
    std::string m_line;
};

const std::string& stand() {
    static const Folder f;
    static const std::string path = f.dir.string();
    return path;
}
const RaidPlaces& grey() {
    static const RaidPlaces p = RaidPlaces::of(*greyLand());
    return p;
}
vec3 on(float x, float z) { return {x, RaidGround::height(x, z) + 0.02f, z}; }
float level(const std::vector<Soundscape::Air>& air, const std::string& name) {
    for (const auto& a : air)
        if (name == a.name) return a.level;
    return 0.0f;
}

} // namespace

TEST_CASE("raid sounds: every site has its air, and it changes slowly from one to the next") {
    const auto at = [](float z, Phase p, bool indoors = false, float water = -9.0f) { return RaidSounds::airAt(grey(), on(0, z), on(0, z) + vec3(0, 1.7f, 0), water, p, indoors); };
    CHECK(level(at(-20, Phase::Ebb), "amb_flats_ebb") == doctest::Approx(1.0f));
    CHECK(at(-20, Phase::Slack).size() == 1);
    CHECK(level(at(-83, Phase::Slack), "amb_lightship") > 0.5f);
    CHECK(level(at(-150, Phase::Slack, true), "amb_pumphouse") == doctest::Approx(1.0f));
    CHECK(level(at(-150, Phase::Slack, true), "amb_flats_slack") < level(at(-150, Phase::Slack), "amb_flats_slack"));
    CHECK(level(at(-256, Phase::Slack, true), "amb_cable_halls") == doctest::Approx(1.0f));
    CHECK(level(at(-330, Phase::Slack), "amb_keelyard") > 0.5f);
    CHECK(level(at(-400, Phase::Slack), "amb_outfall") > 0.5f);
    // The Barrage roars louder the nearer it is, and the sea is heard when it is at your feet.
    CHECK(level(at(-400, Phase::Flood), "amb_flood_roar") > 0.0f);
    CHECK(level(at(-200, Phase::Flood), "amb_flood_roar") > level(at(-20, Phase::Flood), "amb_flood_roar"));
    CHECK(level(at(-20, Phase::Flood, false, 4.8f), "amb_flood_near") == doctest::Approx(1.0f));
    CHECK(level(at(-20, Phase::Flood, false, -3.0f), "amb_flood_near") == doctest::Approx(0.0f));
    // Under water there is little else.
    const auto under = RaidSounds::airAt(grey(), on(0, -150), on(0, -150) + vec3(0, 1.0f, 0), 3.0f, Phase::Flood, false);
    CHECK(level(under, "amb_underwater") == doctest::Approx(1.0f));
    CHECK(level(under, "amb_pumphouse") < 0.1f);
    for (float z = 0.0f; z > -410.0f; z -= 0.5f)
        for (const char* n : Play::kAirs) CHECK(std::abs(level(at(z, Phase::Flood), n) - level(at(z - 0.5f, Phase::Flood), n)) < 0.06f);
}

TEST_CASE("raid sounds: every name it asks for is in the game's catalogue, and the speakers hang in the open") {
    Play p(stand());
    SoundBank shipped;
    REQUIRE(shipped.load(std::string(WL_DATA_DIR) + "/../audio"));
    std::set<std::string> lines;
    for (const RaidPlaces::Speaker& s : grey().speakers) {
        CAPTURE(s.line);
        CHECK(shipped.find(s.line));
        CHECK(lines.insert(s.line).second);
        const RayHit under = p.physics.raycast(Ray{s.at, vec3(0, -1, 0)}, 5.0f, kLayerWorld);
        REQUIRE(under);
        CHECK(under.distance > 2.0f); // not in a wall, and nothing right below it
    }
    CHECK(lines.size() == 10);
    const std::vector<std::string> names = RaidSounds::names();
    for (const std::string& n : names) CHECK_MESSAGE(shipped.find(n), n);
    CHECK(std::set<std::string>(names.begin(), names.end()).size() == names.size());
}

// With the real recordings, as loud as they come out.
TEST_CASE("raid sounds: the air of every site stays far under a machine's warning" * needsRecordings()) {
    Play p(stand());
    SoundBank& bank = p.scape.bank();
    REQUIRE(bank.load(std::string(WL_DATA_DIR) + "/../audio"));
    const auto loudness = [](Audio& audio, float seconds) {
        std::vector<float> out(2 * 800);
        double sum = 0.0;
        size_t n = 0;
        for (float t = 0.0f; t < seconds; t += kDt) {
            audio.update(kDt);
            audio.render(out.data(), 800);
            for (const float s : out) sum += static_cast<double>(s) * static_cast<double>(s);
            n += out.size();
        }
        return static_cast<float>(std::sqrt(sum / static_cast<double>(n)));
    };
    Sounds sounds;
    sounds.build();
    sounds.use(bank);
    float warning = 1.0f;
    for (const RobotKind k : {RobotKind::Drover, RobotKind::Bulwark}) {
        Audio audio{AudioConfig{.device = false}};
        FxEvent e{Fx::RobotWarning, vec3(0, 0, -12)};
        e.value = static_cast<int>(k);
        sounds.play(audio, e, vec3(0.0f));
        warning = std::min(warning, loudness(audio, 0.5f));
    }
    p.scape.setMusic("");
    for (const RaidSite& s : RaidGround::sites())
        for (const Phase phase : {Phase::Ebb, Phase::Slack, Phase::LastWater}) {
            Audio audio{AudioConfig{.device = false}};
            const vec3 feet = on(0, s.middle());
            p.scape.setAir(RaidSounds::airAt(grey(), feet, feet + vec3(0, 1.7f, 0), phase == Phase::LastWater ? feet.y - 0.5f : -9.0f, phase, true), 0.05f);
            for (int i = 0; i < 10; ++i) p.scape.update(audio, p.game.sim(), Place::Menu, kDt);
            const float air = loudness(audio, 3.0f);
            INFO(std::string(s.name) << ", " << std::string(phaseName(phase)) << ": " << 20.0f * std::log10(air) << " dB; a warning: " << 20.0f * std::log10(warning) << " dB");
            CHECK(air > 0.0005f);
            CHECK(air < 0.35f * warning); // 9 dB
            p.scape.stop(audio);
        }
}

TEST_CASE("raid sounds: a walk out, with the theme until you are off the Causeway, and a hello") {
    Play p(stand());
    p.run(0.5f, Place::Menu);
    CHECK(p.scape.music() == "music_walk_out");
    CHECK(p.scape.air("amb_flats_ebb") > 0.0f);
    p.begin();
    p.run(3.0f);
    CHECK(p.audio.musicPlaying());
    CHECK(p.radio.size() == 1);
    CHECK(p.saidAny("radio_out_"));
    p.stand(on(-4, -70));
    p.run(5.0f);
    CHECK(p.scape.music().empty());
    CHECK_FALSE(p.audio.musicPlaying());
    CHECK(p.scape.air("amb_lightship") > 0.7f);
    CHECK(p.said("radio_out_1") + p.said("radio_out_2") + p.said("radio_out_3") == 1);
    p.stand(on(0, -20));
    p.run(5.0f);
    CHECK_FALSE(p.audio.musicPlaying()); // not again
    CHECK(p.scape.air("amb_lightship") == 0.0f);
    CHECK(p.worstCut < 0.02f);
}

TEST_CASE("raid sounds: three horns at the design's times, each with its word if the radio reaches you") {
    Play p(stand());
    p.begin();
    p.run(0.2f);
    p.stand(on(28, -20));
    for (const auto& [at, horn] : {std::pair<double, const char*>{780.0, "1300"}, {1200.0, "2000"}, {1440.0, "2400"}}) {
        CAPTURE(horn);
        p.clock(at - 1.0);
        p.run(0.4f);
        CHECK(p.played(std::string("horn_") + horn) == 0);
        p.run(1.0f);
        CHECK(p.played(std::string("horn_") + horn) == 1);
        p.run(4.0f);
        CHECK(p.said(std::string("radio_horn_") + horn) == 1);
    }
    Play far(stand());
    far.begin();
    far.stand(on(28, -260));
    far.clock(779.5);
    far.run(4.0f);
    CHECK(far.played("horn_1300") == 1);
    CHECK_FALSE(far.saidAny("radio_horn"));
    // On another difficulty the clock is stretched, and the horn is still the first.
    Play calm(stand());
    calm.profile.difficulty = Difficulty::Calm;
    calm.begin();
    calm.clock(static_cast<double>(calm.game.raid()->times().floodFrom) - 0.2);
    calm.run(0.5f);
    CHECK(calm.played("horn_1300") == 1);
}

TEST_CASE("raid sounds: the radio says goodbye at Pumphouse Nine, is gone past it, and greets you once you are back") {
    Play p(stand());
    p.begin();
    p.run(3.0f);
    for (int i = 0; i < 3; ++i) {
        p.stand(on(-36, -140));
        p.run(3.0f);
        CHECK(p.scape.radio().inReach());
        p.stand(on(-36, -200));
        p.run(1.0f);
        CHECK_FALSE(p.scape.radio().inReach());
        p.stand(on(-36, -165));
        p.run(3.0f);
        CHECK(p.scape.radio().inReach());
        p.stand(on(-36, -100));
        p.run(1.0f);
    }
    for (const char* line : {"radio_edge_1", "radio_edge_2", "radio_back_1", "radio_back_2"}) CHECK(p.said(line) == 1);
    CHECK(p.radio[1] == "radio_edge_1");
    CHECK(p.radio[2] == "radio_back_1");
}

TEST_CASE("raid sounds: the skip's winch runs until it is there, stops behind a page, and goes with you") {
    Play p(stand());
    p.begin();
    p.clock(300.0);
    const size_t skip = p.exit("Skip, lightship");
    const ExitPlace& place = p.game.raid()->place(skip);
    p.stand(place.at + vec3(-1.0f, 0.05f, 0));
    p.run(0.3f);
    p.press();
    REQUIRE(p.game.raid()->exit(skip).state == Raid::ExitState::Coming);
    CHECK(p.played("skip_call") == 1);
    p.run(1.0f);
    const VoiceId winch = p.scape.loop(place.name);
    REQUIRE(p.audio.playing(winch));
    CHECK(glm::distance(p.audio.voiceInfo(winch).position, place.board) < 6.0f);
    p.run(0.5f, Place::Paused);
    CHECK_FALSE(p.audio.playing(winch));
    CHECK(p.scape.air("amb_lightship") > 0.0f); // the air stays, fainter
    p.run(0.2f);
    CHECK(p.audio.playing(p.scape.loop(place.name)));
    p.clock(341.5);
    p.run(0.5f);
    CHECK(p.played("skip_arrive") == 1);
    CHECK(p.scape.loop(place.name) == kNoVoice);
    p.stand(place.board + vec3(0, 0.15f, 0));
    p.frame();
    REQUIRE(p.game.raid()->ended());
    p.run(1.0f, Place::Over);
    CHECK(p.audio.playing(p.scape.loop(place.name)));
    p.run(8.0f, Place::Over);
    CHECK(p.scape.loop(place.name) == kNoVoice);
    CHECK(p.said("radio_home_empty") == 1);
    CHECK_FALSE(p.audio.musicPlaying()); // no band for nothing
}

TEST_CASE("raid sounds: the boat is heard coming, and its man speaks from it") {
    Play p(stand());
    p.begin();
    const size_t boat = p.exit("Boat, Pumphouse Nine");
    const ExitPlace& place = p.game.raid()->place(boat);
    p.clock(p.game.raid()->window(boat).from + 30.0);
    const auto swim = [&](const vec3& at) { p.stand(p.game.raid()->afloat(at) + vec3(0, -1.0f, 0)); };
    swim(place.at);
    p.run(0.5f);
    p.press();
    REQUIRE(p.game.raid()->exit(boat).state == Raid::ExitState::Coming);
    CHECK(p.played("buoy_bell") == 1);
    p.run(1.0f);
    const float far = p.audio.voiceInfo(p.scape.loop(place.name)).distance;
    p.game.skipAhead(30.0f);
    p.run(0.2f);
    const float near = p.audio.voiceInfo(p.scape.loop(place.name)).distance;
    CHECK(far > 70.0f);
    CHECK(near < 0.5f * far);
    CHECK(p.played("boat_come") == 0);
    p.game.skipAhead(15.0f);
    swim(place.at + vec3(-20, 0, 0));
    p.run(3.0f);
    CHECK(p.played("boat_arrive") == 1);
    CHECK(p.played("boat_come") == 1);
    p.game.skipAhead(9.0f);
    swim(place.at + vec3(-20, 0, 0));
    p.run(1.0f);
    CHECK(p.played("boat_wait") == 1);
    p.game.skipAhead(10.0f);
    p.run(0.5f);
    CHECK(p.game.raid()->exit(boat).state == Raid::ExitState::Idle);
    CHECK(p.audio.playing(p.scape.loop(place.name))); // on its way out again
    // The last one before the sea closes.
    p.clock(static_cast<double>(p.game.raid()->times().boatTo - p.game.raid()->times().boatWait) - 20.0);
    swim(place.at);
    p.run(0.4f);
    p.press();
    REQUIRE(p.game.raid()->exit(boat).state == Raid::ExitState::Coming);
    p.game.skipAhead(44.8f);
    p.run(3.0f);
    CHECK(p.played("boat_last") == 1);
    CHECK(p.played("boat_heavy") == 0);
    p.game.loot().pack.bag.add(items(), "wheel_motor", 20);
    p.run(1.5f);
    REQUIRE(p.game.loot().carried() > 0.7f * p.game.loot().pack.carries);
    CHECK(p.played("boat_heavy") == 1);
    swim(place.board);
    p.run(0.3f);
    REQUIRE(p.game.raid()->ended());
    CHECK(p.played("boat_away") == 1);
}

TEST_CASE("raid sounds: a saved raid goes on without its past") {
    Play p(stand());
    p.begin();
    p.clock(1150.0);
    const size_t skip = p.exit("Skip, lightship");
    p.stand(p.game.raid()->place(skip).at + vec3(-1.0f, 0.05f, 0));
    p.run(0.3f);
    p.press();
    p.run(1.0f);
    REQUIRE(p.game.raid()->exit(skip).state == Raid::ExitState::Coming);
    RaidProfile saved = p.profile;
    saved.raid = p.game.checkpoint();

    Play q(stand());
    q.run(0.2f, Place::Menu);
    std::string error;
    REQUIRE_MESSAGE(q.game.resume(saved, &error), error);
    q.arrive();
    q.run(3.0f);
    CHECK(q.radio.empty()); // no hello, no horns, no low water
    CHECK(q.played("skip_call") == 0);
    CHECK(q.played("horn_1300") == 0);
    CHECK(q.audio.playing(q.scape.loop("Skip, lightship"))); // what still runs is heard
    CHECK(q.scape.music().empty());
    q.clock(1200.1);
    q.run(3.0f);
    CHECK(q.played("horn_2000") == 1);
}

TEST_CASE("raid sounds: loudspeakers say their piece once, and only when it fits") {
    Play p(stand());
    p.begin();
    p.run(6.0f);
    const auto visit = [&](const char* line) {
        for (const RaidPlaces::Speaker& s : grey().speakers)
            if (std::string(line) == s.line) p.stand(on(s.at.x, s.at.z));
        p.run(4.0f);
    };
    visit("log_notice");
    CHECK(p.played("log_notice") == 1);
    p.run(50.0f);
    CHECK(p.played("log_notice") == 1);
    visit("log_tide"); // not on the ebb
    CHECK(p.played("log_tide") == 0);
    p.clock(300.0);
    visit("log_patrol");
    CHECK(p.played("log_patrol") == 1);
    p.clock(900.0);
    p.run(46.0f);
    visit("log_tide");
    CHECK(p.played("log_tide") == 1);
}

TEST_CASE("raid sounds: the sea at your feet is heard once as it comes") {
    Play p(stand());
    p.begin();
    p.run(0.2f);
    p.clock(800.0);
    const vec3 at = on(28, -140);
    p.stand(at);
    p.run(1.0f);
    CHECK(p.played("water_rise") == 0);
    const double wet = p.game.raid()->seconds() + p.game.raid()->untilFlooded(at.y - 0.6f);
    p.clock(wet - 1.0);
    p.run(30.0f);
    CHECK(p.played("water_rise") == 1);
}

TEST_CASE("raid sounds: how it ended is what High Staithe says, and the band plays for a good return only") {
    const auto finds = [](Play& p, int n) {
        const char* const what[] = {"copper_cable", "bolts", "medicine", "wheel_motor", "battery"};
        for (int i = 0; i < n; ++i) CHECK_MESSAGE(p.game.loot().pack.bag.add(items(), what[i], 1) == 1, what[i]); // gives how many went in
    };
    const auto home = [](Play& p) {
        p.stand(p.game.raid()->place(p.exit("Causeway gate")).at + vec3(0, 0.05f, 0));
        p.run(0.2f);
        REQUIRE(p.game.raid()->ended());
        CHECK(p.played("gate_walk") == 1);
        p.run(6.0f, Place::Over);
    };
    SUBCASE("a good one") {
        Play p(stand());
        p.begin(RaidGame::Kit::Free);
        finds(p, 5);
        home(p);
        CHECK(p.said("radio_home_good") == 1);
        CHECK(p.sounds.played.back() == "gate_walk");
        p.run(1.0f, Place::Over);
        p.run(6.0f, Place::Over);
        CHECK(p.scape.music().empty()); // once through
    }
    SUBCASE("a plain one") {
        Play p(stand());
        p.begin(RaidGame::Kit::Free);
        finds(p, 1);
        home(p);
        CHECK(p.said("radio_home_plain") == 1);
        CHECK_FALSE(p.audio.musicPlaying());
    }
    SUBCASE("down") {
        Play p(stand());
        p.begin();
        p.run(3.0f);
        p.stand(on(28, -300)); // out of the radio's reach, but at home it is not
        p.run(1.0f);
        p.game.hurt(1000.0f, on(28, -290));
        p.frame();
        REQUIRE(p.game.raid()->ended());
        p.run(2.0f);
        CHECK_FALSE(p.saidAny("radio_home"));
        p.run(4.0f, Place::Over);
        CHECK(p.said("radio_home_lost") == 1);
    }
    SUBCASE("the sea") {
        Play p(stand());
        p.begin();
        p.clock(1499.5);
        p.run(1.0f);
        REQUIRE(p.game.raid()->ended());
        CHECK(p.played("sea_down") == 1);
        CHECK(p.scape.air("amb_underwater") > 0.9f);
    }
}

TEST_CASE("raid sounds: small talk comes when it is quiet, and no line twice in a raid") {
    Play p(stand());
    p.begin();
    p.stand(on(-34, -8));
    p.run(700.0f);
    CHECK(p.saidAny("radio_chat_"));
    CHECK(p.said("radio_ebb_ponds") == 1);
    CHECK(p.said("radio_slack") == 1);
    for (const std::string& line : p.radio) CHECK_MESSAGE(p.said(line) == 1, line);
    CHECK_FALSE(p.saidAny("radio_gantry"));
}

TEST_CASE("raid sounds: a roof is noticed") {
    Play p(stand());
    p.begin();
    p.stand(on(4, -140));
    p.run(1.0f);
    CHECK_FALSE(p.scape.indoors());
    p.stand(on(4, -148));
    p.run(1.0f);
    CHECK(p.scape.indoors());
    p.run(2.0f);
    CHECK(p.scape.air("amb_pumphouse") > 0.9f);
}

TEST_CASE("raid sounds: without the recordings a raid runs in silence") {
    Play p("/no/such/folder");
    p.run(0.2f, Place::Menu);
    p.begin();
    p.clock(779.0);
    p.run(3.0f);
    p.stand(p.game.raid()->place(p.exit("Causeway gate")).at + vec3(0, 0.05f, 0));
    p.run(0.2f);
    p.run(1.0f, Place::Over);
    CHECK(p.audio.activeVoices() == 0);
}

// --- The real Flats -----------------------------------------------------------------------------

namespace {

std::shared_ptr<const FlatsLand> flats() {
    static const auto land = [] {
        assets::setRoot(std::string(WL_DATA_DIR) + "/../");
        return FlatsLand::load();
    }();
    return land;
}
const RaidPlaces& real() {
    static const RaidPlaces p = RaidPlaces::of(*flats());
    return p;
}
vec3 middleOf(const Zone& z, float y) { return {0.5f * (z.min.x + z.max.x), y, 0.5f * (z.min.y + z.max.y)}; }
vec3 land(float x, float z) { return {x, flats()->height(x, z) + 0.05f, z}; }
bool within(const Zone& z, const vec3& p) { return p.x >= z.min.x && p.x <= z.max.x && p.z >= z.min.y && p.z <= z.max.y; }
Space spaceIn(const char* site, const char* room) {
    for (const SiteFile::Room& r : flats()->site(site)->rooms)
        if (r.name == room) return real().spaceAt(0.5f * (r.lo + r.hi), false);
    FAIL("no such room");
    return Space::Open;
}

} // namespace

TEST_CASE("raid sounds, the Flats: the Barrage is at the low end, away from where you start") {
    const RaidPlaces& p = real();
    CHECK(p.toBarrage == 1.0f);
    CHECK(p.shore == -450.0f);
    CHECK(p.horn.z > 430.0f);
    CHECK(p.horn.x == doctest::Approx(-20.0f));
    CHECK(flats()->start().position.z < -380.0f);
    CHECK(flats()->height(0.0f, -440.0f) > flats()->height(0.0f, 420.0f) + 10.0f);
    // The horn and the roar are where the turbine mouths are, not at the wall of the bank.
    CHECK(p.share(-450.0f) == 0.0f);
    CHECK(p.share(p.horn.z) == 1.0f);
    for (size_t i = 1; i < RaidPlaces::Count; ++i) {
        CHECK(p.sites[i].there);
        CHECK(p.farEnd(i) > p.farEnd(i - 1));
    }
    CHECK(p.sites[RaidPlaces::Outfall].height == doctest::Approx(-8.0f));
    // And on the grey strip it is the other way round.
    CHECK(grey().toBarrage == -1.0f);
    CHECK(grey().shore == RaidGround::kShore);
    CHECK(grey().horn == vec3(0.0f, 25.0f, RaidGround::kBarrage));
    CHECK(grey().rooms.empty());
}

TEST_CASE("raid sounds, the Flats: each of the seven sites plays its own air, and nobody else's") {
    const std::pair<size_t, const char*> own[] = {{RaidPlaces::Causeway, ""}, {RaidPlaces::Lightship, "amb_lightship"}, {RaidPlaces::Pumphouse, "amb_pumphouse"}, {RaidPlaces::Ponds, ""},
                                                  {RaidPlaces::Halls, "amb_cable_halls"}, {RaidPlaces::Keelyard, "amb_keelyard"}, {RaidPlaces::Outfall, "amb_outfall"}};
    for (const auto& [site, bed] : own) {
        CAPTURE(site);
        const RaidPlaces::Site& s = real().sites[site];
        const vec3 feet = middleOf(s.bounds, s.height);
        const auto air = RaidSounds::airAt(real(), feet, feet + vec3(0, 1.7f, 0), -9.0f, Phase::Slack, false);
        for (const char* n : {"amb_lightship", "amb_pumphouse", "amb_cable_halls", "amb_keelyard", "amb_outfall"}) CHECK((level(air, n) > 0.0f) == (std::string(n) == bed));
        CHECK(level(air, "amb_flats_slack") > 0.0f);
    }
    // Beside a site, as far down the flats, there is only the open ground.
    const RaidPlaces::Site& pump = real().sites[RaidPlaces::Pumphouse];
    const vec3 beside = middleOf(pump.bounds, 0.0f) + vec3(150.0f, 0, 0);
    CHECK(RaidSounds::airAt(real(), beside, beside + vec3(0, 1.7f, 0), -9.0f, Phase::Slack, false).size() == 1);
    CHECK(RaidSounds::roarAt(real(), vec3(300, 0, 400), false) > RaidSounds::roarAt(real(), vec3(300, 0, -400), false));
}

TEST_CASE("raid sounds, the Flats: every loudspeaker hangs inside its site, free, and near enough to the ground to be heard") {
    Play p(stand(), flats());
    std::set<std::string> lines;
    for (const RaidPlaces::Speaker& s : real().speakers) {
        CAPTURE(s.line);
        CHECK(lines.insert(s.line).second);
        CHECK(within(real().sites[s.site].bounds, s.at));
        const RayHit under = p.physics.raycast(Ray{s.at, vec3(0, -1, 0)}, 20.0f, kLayerWorld);
        REQUIRE(under);
        CHECK(under.distance > 1.5f);
        CHECK(under.distance < 9.0f);
    }
    CHECK(lines.size() == grey().speakers.size());
    for (const RaidPlaces::Speaker& s : grey().speakers) CHECK_MESSAGE(lines.contains(s.line), s.line);
}

TEST_CASE("raid sounds, the Flats: rooms are told apart by their size and what they are made of") {
    CHECK(spaceIn("pumphouse", "Pump hall") == Space::Hall);
    CHECK(spaceIn("pumphouse", "Valve room") == Space::Small); // it is inside the hall
    CHECK(spaceIn("cable-halls", "Hall A") == Space::Hall);
    CHECK(spaceIn("cable-halls", "Long duct") == Space::Tunnel);
    CHECK(spaceIn("cable-halls", "Switch room") == Space::Small);
    CHECK(spaceIn("outfall", "Tunnel 3") == Space::Tunnel);
    CHECK(spaceIn("marigold", "Hold") == Space::Hull);
    CHECK(spaceIn("marigold", "Engine room") == Space::Hull);
    CHECK(spaceIn("keelyard", "Barge hold") == Space::Hull);
    CHECK(spaceIn("causeway", "Toll room") == Space::Small);
    CHECK(real().spaceAt(land(0.0f, -300.0f), false) == Space::Open);
    CHECK(real().spaceAt(land(0.0f, -300.0f), true) == Space::Roof);
    CHECK(RaidSounds::echoOf(Space::Open).wet == 0.0f);
    CHECK(RaidSounds::tailOf(spaceIn("outfall", "Tunnel 3")) == Sounds::Tail::Tunnel);
    CHECK(RaidSounds::tailOf(spaceIn("marigold", "Hold")) == Sounds::Tail::Hull);
    CHECK(RaidSounds::tailOf(Space::Roof) == Sounds::Tail::Open);
    CHECK(RaidSounds::echoOf(Space::Small).decay < RaidSounds::echoOf(Space::Hull).decay);
    CHECK(RaidSounds::echoOf(Space::Hull).decay < RaidSounds::echoOf(Space::Hall).decay);
}

TEST_CASE("raid sounds, the Flats: the walk out, the radio's reach, the horn and the flood") {
    Play p(stand(), flats());
    p.begin();
    p.run(5.0f);
    CHECK(p.saidAny("radio_out_"));
    CHECK(p.scape.radio().inReach());
    CHECK(p.scape.music() == "music_walk_out"); // it does not end at once
    CHECK_FALSE(p.sounds.indoors());

    SUBCASE("the theme ends past the Causeway, and the radio past Pumphouse Nine") {
        const RaidPlaces::Site& cause = real().sites[RaidPlaces::Causeway];
        p.stand(land(0.0f, cause.bounds.max.y - 2.0f));
        p.run(0.5f);
        p.stand(land(0.0f, cause.bounds.max.y + 3.0f));
        p.run(0.5f);
        CHECK(p.scape.music().empty());
        const RaidPlaces::Site& pump = real().sites[RaidPlaces::Pumphouse];
        p.run(6.0f);
        p.stand(land(pump.bounds.min.x - 5.0f, pump.bounds.min.y + 20.0f));
        p.run(3.0f);
        CHECK(p.scape.radio().inReach());
        CHECK(p.said("radio_edge_1") == 1);
        p.stand(land(pump.bounds.min.x - 5.0f, pump.bounds.max.y + 35.0f));
        p.run(1.0f);
        CHECK_FALSE(p.scape.radio().inReach());
        p.stand(land(pump.bounds.min.x - 5.0f, pump.bounds.max.y - 10.0f));
        p.run(3.0f);
        CHECK(p.scape.radio().inReach());
        CHECK(p.said("radio_back_1") == 1);
    }
    SUBCASE("far from Pumphouse Nine nobody says that this is it") {
        p.stand(land(300.0f, -170.0f));
        p.run(3.0f);
        CHECK(p.said("radio_edge_1") == 0);
        CHECK(p.said("radio_edge_2") == 1);
    }
    SUBCASE("in a hall, a tunnel and a hold") {
        for (const auto& [site, room, space] : {std::tuple{"pumphouse", "Pump hall", Space::Hall}, {"outfall", "Tunnel 1", Space::Tunnel}, {"marigold", "Hold", Space::Hull}}) {
            CAPTURE(room);
            for (const SiteFile::Room& r : flats()->site(site)->rooms)
                if (r.name == room) p.stand({0.5f * (r.lo.x + r.hi.x), r.lo.y + 0.1f, 0.5f * (r.lo.z + r.hi.z)});
            p.frame();
            CHECK(p.sounds.space() == space);
            CHECK(p.sounds.indoors());
            CHECK(p.sounds.echo().wet > 0.1f);
        }
    }
    SUBCASE("the horn and the flood come from the Barrage") {
        p.stand(land(0.0f, -300.0f));
        p.clock(779.5);
        p.run(2.0f);
        CHECK(p.played("horn_1300") == 1);
        CHECK(p.scape.air("amb_flood_roar") > 0.0f);
        const VoiceId roar = p.scape.loop("the flood");
        REQUIRE(p.audio.playing(roar));
        CHECK(p.audio.voiceInfo(roar).position.z > p.game.sim().motor().feet().z + 2.0f);
        p.run(0.4f, Place::Paused); // it fades for a quarter of a second
        CHECK_FALSE(p.audio.playing(roar));
    }
}

// --- Weather and small sounds --------------------------------------------------------------------

namespace {

using Sky = RaidSounds::Sky;
constexpr const char* kWeatherBeds[] = {"amb_wind_light", "amb_wind_strong", "amb_wind_inside", "amb_rain_flats", "amb_rain_roof", "amb_squall", "amb_surf_far"};
const Soundscape::Point* pointIn(const std::vector<Soundscape::Point>& all, const std::string& name) {
    const auto it = std::find_if(all.begin(), all.end(), [&](const auto& p) { return name == p.name; });
    return it == all.end() ? nullptr : &*it;
}
vec3 inRoom(const char* site, const char* room) {
    for (const SiteFile::Room& r : flats()->site(site)->rooms)
        if (r.name == room) return {0.5f * (r.lo.x + r.hi.x), r.lo.y + 0.1f, 0.5f * (r.lo.z + r.hi.z)};
    FAIL("no such room");
    return vec3(0.0f);
}

} // namespace

TEST_CASE("raid sounds, weather: the wind you hear is the wind of the sky") {
    SkyClock c{.seconds = 300.0, .length = 1500.0};
    const float mist = RaidSounds::skyOf(skyLook(c, WeatherKind::SeaMist)).wind, plain = RaidSounds::skyOf(skyLook(c, WeatherKind::Overcast)).wind;
    c.squall = 1.0f;
    const Sky worst = RaidSounds::skyOf(skyLook(c, WeatherKind::Overcast));
    CHECK(mist < 0.1f);
    CHECK(plain > mist);
    CHECK(plain < 0.5f);
    CHECK(worst.wind > 0.9f);
    CHECK(worst.rain > 0.9f);
    const auto at = [](float wind, const char* n) { return level(RaidSounds::weatherAt(real(), land(0, -300), {wind, 0.0f}, Space::Open), n); };
    CHECK(at(0.0f, "amb_wind_strong") == 0.0f);
    CHECK(at(0.0f, "amb_wind_light") > 0.4f); // never a dead silence
    CHECK(at(1.0f, "amb_wind_strong") == doctest::Approx(1.0f));
    CHECK(at(1.0f, "amb_wind_light") < 0.5f);
    for (float w = 0.05f; w <= 1.0f; w += 0.05f) CHECK(at(w, "amb_wind_strong") >= at(w - 0.05f, "amb_wind_strong"));
}

TEST_CASE("raid sounds, weather: rain on the open ground, on a roof, and as a downpour") {
    const auto at = [](float rain, Space s) { return RaidSounds::weatherAt(real(), land(0, -300), {0.4f, rain}, s); };
    for (const char* n : {"amb_rain_flats", "amb_rain_roof", "amb_squall"}) CHECK(level(at(0.0f, Space::Open), n) + level(at(0.0f, Space::Hall), n) == 0.0f);
    CHECK(level(at(0.3f, Space::Open), "amb_rain_flats") > 0.4f);
    CHECK(level(at(0.3f, Space::Open), "amb_squall") == 0.0f);
    CHECK(level(at(1.0f, Space::Open), "amb_squall") == doctest::Approx(1.0f));
    CHECK(level(at(1.0f, Space::Open), "amb_rain_flats") == 0.0f);
    CHECK(level(at(1.0f, Space::Open), "amb_rain_roof") == 0.0f);
    CHECK(level(at(1.0f, Space::Hall), "amb_rain_roof") == doctest::Approx(1.0f));
    CHECK(level(at(1.0f, Space::Hall), "amb_squall") < 0.2f);
    CHECK(level(at(1.0f, Space::Tunnel), "amb_rain_roof") < level(at(1.0f, Space::Hall), "amb_rain_roof"));
}

TEST_CASE("raid sounds, weather: indoors the wind is round the walls, and the surf grows toward the sea") {
    const Sky windy{0.8f, 0.0f};
    const auto out = RaidSounds::weatherAt(real(), land(0, 0), windy, Space::Open), in = RaidSounds::weatherAt(real(), land(0, 0), windy, Space::Hall);
    CHECK(level(out, "amb_wind_inside") == 0.0f);
    CHECK(level(in, "amb_wind_inside") > 0.6f);
    CHECK(level(in, "amb_wind_strong") < 0.2f * level(out, "amb_wind_strong"));
    float last = 0.0f;
    for (float z = -440.0f; z < 430.0f; z += 30.0f) {
        const float surf = level(RaidSounds::weatherAt(real(), vec3(0, 0, z), {}, Space::Open), "amb_surf_far");
        CHECK(surf > last);
        last = surf;
    }
    CHECK(last > 0.85f);
    CHECK(level(RaidSounds::weatherAt(grey(), on(0, -400), {}, Space::Open), "amb_surf_far") > level(RaidSounds::weatherAt(grey(), on(0, 0), {}, Space::Open), "amb_surf_far"));
}

TEST_CASE("raid sounds, weather: single sounds fit the place and the wind") {
    const vec3 out = land(0, -300);
    const auto open = [&](Sky s, bool hunted = false) { return RaidSounds::pointsAt(real(), out, s, Space::Open, hunted); };
    CHECK(pointIn(open({0.1f, 0}), "flats_mud_pop"));
    CHECK_FALSE(pointIn(open({0.5f, 0}), "flats_mud_pop"));
    CHECK_FALSE(pointIn(open({0.1f, 0.6f}), "flats_mud_pop"));
    CHECK(pointIn(open({0.1f, 0}), "flats_bird"));
    CHECK_FALSE(pointIn(open({0.9f, 0}), "flats_bird"));
    CHECK_FALSE(pointIn(open({0.1f, 0}, true), "flats_bird"));
    CHECK(pointIn(open({1.0f, 0}), "amb_wind_gust")->most < pointIn(open({0.0f, 0}), "amb_wind_gust")->least);
    CHECK_FALSE(pointIn(open({}), "room_drip"));
    CHECK_FALSE(pointIn(open({}), "wreck_rattle"));
    const vec3 hold = inRoom("marigold", "Hold");
    const auto ship = RaidSounds::pointsAt(real(), hold + vec3(0, 0, 15), {0.6f, 0}, Space::Open, false);
    REQUIRE(pointIn(ship, "wreck_rattle"));
    CHECK(glm::distance(*pointIn(ship, "wreck_rattle")->toward, hold) < 25.0f);
    CHECK(pointIn(RaidSounds::pointsAt(grey(), on(0, -83), {0.6f, 0}, Space::Open, false), "wreck_rattle"));
    // Indoors: drips and a settling building, and what is still switched on in the company's halls.
    const auto hall = RaidSounds::pointsAt(real(), inRoom("pumphouse", "Pump hall"), {0.6f, 0}, Space::Hall, false);
    for (const char* n : {"room_drip", "room_groan", "room_wakes"}) CHECK_MESSAGE(pointIn(hall, n), n);
    for (const char* n : {"amb_wind_gust", "flats_bird", "flats_mud_pop", "flats_power"}) CHECK_FALSE_MESSAGE(pointIn(hall, n), n);
    CHECK_FALSE(pointIn(RaidSounds::pointsAt(real(), hold, {}, Space::Hull, false), "room_wakes"));
}

TEST_CASE("raid sounds, weather: in a raid they come at random times, from new places, and stay in their room") {
    Play p(stand(), flats());
    p.begin();
    p.sounds.setSky({0.1f, 0.0f});
    p.stand(land(0.0f, -300.0f));
    p.run(90.0f);
    std::map<std::string, std::vector<vec3>> heard;
    for (const auto& [name, at] : p.scape.pointed) heard[name].push_back(at);
    CHECK(heard["flats_mud_pop"].size() >= 5);
    CHECK(heard["amb_wind_gust"].size() >= 2);
    CHECK(heard["flats_bird"].size() >= 1);
    CHECK(heard["room_drip"].empty());
    CHECK(glm::distance(heard["flats_mud_pop"][0], heard["flats_mud_pop"][1]) > 0.5f);
    CHECK(p.scape.air("amb_wind_light") > 0.4f);
    p.scape.pointed.clear();
    p.sounds.setSky({1.0f, 1.0f});
    p.stand(inRoom("pumphouse", "Pump hall"));
    p.run(40.0f);
    size_t drips = 0;
    for (const auto& [name, at] : p.scape.pointed) {
        CAPTURE(name);
        CHECK(name.starts_with("room_"));
        CHECK(real().roomAt(at) != nullptr);
        drips += name == "room_drip";
    }
    CHECK(drips >= 5);
    CHECK(p.scape.air("amb_rain_roof") > 0.9f);
    CHECK(p.scape.air("amb_wind_inside") > 0.9f);
    CHECK(p.scape.air("amb_squall") < 0.2f);
}

// The shipped recordings: beds of unrelated length whose joins can't be heard, and that leave a footstep on top.
TEST_CASE("raid sounds, weather: the beds join without a click and leave room for a footstep" * needsRecordings()) {
    SoundBank bank;
    REQUIRE(bank.load(std::string(WL_DATA_DIR) + "/../audio"));
    for (const char* n : kWeatherBeds) {
        CAPTURE(n);
        const SoundSpec* s = bank.find(n);
        REQUIRE(s);
        CHECK(s->loop);
        CHECK(bank.first(n)->durationSeconds() > 20.0f);
    }
    const float light = bank.first("amb_wind_light")->durationSeconds(), strong = bank.first("amb_wind_strong")->durationSeconds();
    for (int a = 1; a <= 5; ++a)
        for (int b = 1; b <= 5; ++b) CHECK(std::abs(static_cast<float>(a) * light - static_cast<float>(b) * strong) > 0.4f);

    Play p(stand(), flats());
    REQUIRE(p.scape.bank().load(std::string(WL_DATA_DIR) + "/../audio"));
    Sounds steps;
    steps.build();
    steps.use(p.scape.bank());
    steps.setVolume(p.scape.volume());
    // The loudest tenth of a second of each: RMS, between 200 Hz and 4 kHz, where a step is told from the wind.
    const auto part = [](const std::vector<float>& x) {
        float low = 0.0f, high = 0.0f, best = 0.0f, sum = 0.0f;
        size_t n = 0;
        for (size_t i = 0; i + 1 < x.size(); i += 2) {
            const float v = 0.5f * (x[i] + x[i + 1]);
            low += 0.0259f * (v - low);
            high += 0.408f * (v - low - high);
            sum += high * high;
            if (++n == 4800) best = std::max(best, sum / 4800.0f), sum = 0.0f, n = 0;
        }
        return std::sqrt(best);
    };
    const auto render = [](Audio& audio, float seconds) {
        std::vector<float> all, out(2 * 800);
        for (float t = 0.0f; t < seconds; t += kDt) audio.update(kDt), audio.render(out.data(), 800), all.insert(all.end(), out.begin(), out.end());
        return all;
    };
    float step = 0.0f;
    for (int i = 0; i < 8; ++i) {
        Audio audio{AudioConfig{.device = false}};
        FxEvent e{Fx::Footstep, vec3(0, -1.7f, 0)};
        e.value = Sounds::Silt, e.strength = 0.6f; // a walk
        steps.play(audio, e, vec3(0.0f));
        step += part(render(audio, 0.6f)) / 8.0f;
    }
    p.scape.setMusic("");
    const std::tuple<const char*, vec3, Sky, Space, float> mixes[] = {{"light wind", land(0, -300), {0.15f, 0}, Space::Open, 2.0f},
                                                                    {"rain", land(0, -300), {0.45f, 0.45f}, Space::Open, 0.0f},
                                                                    {"squall", land(0, -300), {1, 1}, Space::Open, -4.0f}, // it may hide you
                                                                    {"hall", inRoom("cable-halls", "Hall A"), {0.2f, 0}, Space::Hall, 2.0f},
                                                                    {"pump house", inRoom("pumphouse", "Pump hall"), {0.2f, 0}, Space::Hall, 2.0f}};
    std::map<std::string, float> beds;
    for (const auto& [name, feet, sky, space, over] : mixes) {
        Audio audio{AudioConfig{.device = false}};
        const bool in = space != Space::Open;
        std::vector<Soundscape::Air> air = RaidSounds::airAt(real(), feet, feet + vec3(0, 1.7f, 0), -9.0f, Phase::Slack, in);
        for (Soundscape::Air& a : air)
            if (std::string(a.name).starts_with("amb_flats_")) a.level *= 1.0f - 0.7f * std::max(sky.wind, sky.rain);
        for (const Soundscape::Air& a : RaidSounds::weatherAt(real(), feet, sky, space)) air.push_back(a);
        p.scape.setAir(air, 0.05f);
        for (int i = 0; i < 10; ++i) p.scape.update(audio, p.game.sim(), Place::Menu, kDt);
        const float bed = part(render(audio, 60.0f));
        const float room = 20.0f * std::log10(step / bed);
        MESSAGE(std::string(name) << ": a walking step is " << room << " dB over the loudest moment of the beds (" << 20.0f * std::log10(bed) << " dB)");
        CHECK(room > over);
        beds[name] = bed;
        p.scape.stop(audio);
    }
    CHECK(beds["squall"] > 1.3f * beds["light wind"]); // a storm is louder than a calm
    CHECK(beds["rain"] < beds["squall"]);
}

TEST_CASE("raid sounds, the Flats: a boat comes in over deeper water, from the side of the Barrage") {
    int boats = 0;
    for (const ExitPlace& e : flats()->map().exits) {
        if (e.kind != ExitKind::Boat) continue;
        CAPTURE(e.name);
        ++boats;
        const vec3 from = RaidSounds::boatFrom(real(), e.board);
        CHECK(from.z > e.board.z + 50.0f);
        CHECK(from.z <= real().horn.z);
        CHECK(flats()->height(from.x, from.z) < e.board.y + 0.5f);
    }
    CHECK(boats == 3);
}

// Moved posts and ways out, new machines, and whatever happens in it.
TEST_CASE("raid sounds, the Flats: a dealt raid is heard too") {
    std::string error;
    const std::optional<DealPool> pool = DealPool::load(*flats(), &error);
    REQUIRE_MESSAGE(pool, error);
    const RaidDeal deal = dealRaid(*flats(), *pool, {.seed = 5, .game = 11, .number = 9});
    Play p(stand(), flats());
    p.begin(RaidGame::Kit::Own, &deal);
    p.run(3.0f);
    CHECK(p.scape.radio().inReach());
    CHECK(p.scape.music() == "music_walk_out");
    CHECK(p.sounds.places().speakers.size() == real().speakers.size());
    REQUIRE_FALSE(deal.happenings.empty());
    p.stand(land(0.0f, -300.0f));
    p.clock(deal.happenings.front().told - 0.5);
    p.run(1.5f);
    CHECK(p.played("radio_open") == 1);
}
