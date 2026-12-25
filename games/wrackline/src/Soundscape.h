#pragma once
// What goes on sounding, as opposed to the one-shots in Sounds: machines driving and flying, louvres,
// shells on their way down, your own heart, the flats around you, the radio and the music.
// It only looks at the simulation and never changes it. Without the recordings it is silent.
//
// Everything that loops has its one owner here: the air of a place, the machines, loops at places and the music.
// Whoever knows more about the place (RaidSounds.h) says what it wants with setAir(), setLoops() and setMusic(),
// and this fades to it, quiets it behind a pause page and stops it when the scene ends.
#include "Radio.h"
#include "Sim.h"
#include <map>
#include <optional>
#include <random>
#include <unordered_map>

namespace wl {

class Soundscape {
public:
    enum class Place { Menu, Playing, Paused, Over }; // Over: the last page of a raid, where the radio goes on

    struct Air {
        const char* name;
        float level; // 0 to 1; 1 is the catalogue's volume
    };
    struct Loop {
        std::string key; // which one it is, from frame to frame
        const char* name;
        vec3 at{0.0f};
        float level = 1.0f;
    };

    // Single sounds of a place, each at its own random times and from somewhere new.
    struct Point {
        const char* name;
        float least, most;               // seconds from one to the next
        float nearest, farthest;         // metres from you
        float level = 1.0f;
        float height = 4.0f;             // over your feet
        std::optional<vec3> toward = {}; // on the way to there, or at it when it is nearer
        std::optional<AABB> room = {};   // it stays inside
    };

    // `folder` holds sounds.json and the recordings. Reads what the test yard needs, so nothing stalls later.
    bool load(const std::string& folder, std::string* error = nullptr, JobSystem* jobs = nullptr); // jobs: the files are read by workers, while the game goes on
    SoundBank& bank() { return m_bank; }
    Radio& radio() { return m_radio; }
    void setVolume(float v);
    float volume() const { return m_volume; }
    // The walk-out theme on the main menu.
    void setMenuMusic(bool on) { m_menuMusic = on; }

    // What the air here is made of. It comes and goes over `seconds`, and what is no longer named goes. Until the
    // first call it is the flats at slack water.
    void setAir(std::vector<Air> air, float seconds = 2.0f) { m_air = std::move(air), m_airTime = seconds; }
    // What sounds now and then, and how often: that can change all the time, and the wait goes on. An empty list is
    // silence. Until the first call: gusts, a far hull and a bird, as long as you are out of doors.
    void setPoints(std::vector<Point> points) { m_points = std::move(points); }
    void setLoops(std::vector<Loop> loops) { m_loops = std::move(loops); } // in the world, while the game runs
    // The track there should be, "" for none; a new one waits until the old one has gone. Until the first call: the
    // theme on the menu and nothing else.
    void setMusic(std::string track, float fadeOut = 1.5f) { m_track = std::move(track), m_musicOut = fadeOut; }
    void setGreets(bool on) { m_greets = on; } // High Staithe says hello by itself when an area begins

    // Under a roof, asked a few times a second. For the echo of a shot, for one.
    bool indoors() const { return m_indoors; }

    // Once a frame, also in the menus. dt is real time, there too: the air fades on a page as well.
    void update(Audio& audio, const Sim& sim, Place place, float dt);
    void arrive(Audio& audio);    // an area was (re)started: old machines fall silent
    void stop(Audio& audio);      // leaving the scene

    // For tests
    size_t machines() const { return m_machines.size(); } // with a loop running
    float air(const std::string& name) const;             // its level now
    VoiceId loop(const std::string& key) const;
    const std::string& music() const { return m_playing; }
    std::vector<std::pair<std::string, vec3>> pointed; // every point since the last call that emptied it, silent ones too

private:
    struct Machine {
        VoiceId loop = kNoVoice, far = kNoVoice; // up close, and what carries over the flats
        VoiceId beam = kNoVoice; // of the Gantry
        vec3 last{0.0f};
        float speed = 0.0f;  // smoothed
        float talkIn = 0.0f; // until it talks to itself again
        bool open = false, seen = false, hostile = false, reloading = false;
    };
    struct Own { VoiceId loop = kNoVoice; float level = 0.0f; };

    void airSound(Audio& audio, Place place, float dt);
    void loopsSound(Audio& audio, float dt);
    void musicSound(Audio& audio, Place place);
    void roof(const Sim& sim, float dt);

    void machinesSound(Audio& audio, const Sim& sim, float dt);
    void beamSounds(Audio& audio, const Robot& r, Machine& m);
    void shellsFall(Audio& audio, const Sim& sim);
    void body(Audio& audio, const Sim& sim, float dt);
    void line(Audio& audio, const Sim& sim, float dt); // of the line gun
    void own(Audio& audio, Own& o, const char* name, float target, float rate, float dt);
    void points(Audio& audio, const vec3& feet, float dt);
    vec3 placeOf(const Point& p, const vec3& feet);
    void chatter(const Sim& sim);
    void quiet(Audio& audio); // the machines and your body
    void quietLoops(Audio& audio);
    VoiceId once(Audio& audio, const std::string& name, const vec3& at, float level = 1.0f);
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }

    SoundBank m_bank;
    Radio m_radio;
    float m_volume = 0.8f;
    bool m_menuMusic = true, m_greets = true, m_started = false;
    Place m_place = Place::Playing;
    std::vector<Air> m_air{{"amb_flats_slack", 1.0f}};
    float m_airTime = 2.0f, m_airShare = 1.0f; // seconds for a whole fade; what a page leaves of it
    std::map<std::string, Own> m_beds;         // the air that sounds now
    std::vector<Loop> m_loops;
    std::map<std::string, Own> m_loopsNow;     // by key
    std::optional<std::string> m_track;
    std::string m_playing;                     // the track last asked for
    float m_musicOut = 1.5f, m_theme = -1.0f;  // its volume last asked for, so a fade is not started over every frame
    bool m_indoors = false, m_roofWas = false;
    float m_roofIn = 0.0f;
    std::unordered_map<int, Machine> m_machines; // by robot id
    std::vector<vec3> m_falling;                 // where the shells in the air will land
    Own m_heart, m_trolley;
    float m_talkIn = 0.0f; // until the next machine may talk
    VoiceId m_winch = kNoVoice;
    bool m_winches = false;
    int m_grabs = 0; // hand over hand: how often a hand has taken hold
    struct Wait { float left = 1.0f, share = 0.5f; }; // of the wait, 1 to 0; how long it is, between least and most
    std::optional<std::vector<Point>> m_points;
    std::map<std::string, Wait> m_waits;              // by name
    std::mt19937 m_rng{7}; // only for what sounds when and where, never for the game
};

} // namespace wl
