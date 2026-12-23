#pragma once
// What goes on sounding, as opposed to the one-shots in Sounds: machines driving and flying, louvres,
// shells on their way down, your own breath and heart, the flats around you, the radio and the music.
// It only looks at the simulation and never changes it. Without the recordings it is silent.
#include "Radio.h"
#include "Sim.h"
#include <random>
#include <unordered_map>

namespace wl {

class Soundscape {
public:
    enum class Place { Menu, Playing, Paused };

    // `folder` holds sounds.json and the recordings. Reads what the test yard needs, so nothing stalls later.
    bool load(const std::string& folder, std::string* error = nullptr);
    SoundBank& bank() { return m_bank; }
    Radio& radio() { return m_radio; }
    void setVolume(float v);
    // A placeholder choice, see report: the walk-out theme has no walk out yet, so the menu plays it.
    void setMenuMusic(bool on) { m_menuMusic = on; }

    // Once a frame, also in the menus. dt is real time.
    void update(Audio& audio, const Sim& sim, Place place, float dt);
    void arrive(Audio& audio);    // an area was (re)started: old machines fall silent
    void stop(Audio& audio);      // leaving the scene

    size_t machines() const { return m_machines.size(); } // with a loop running, for tests

private:
    struct Machine {
        VoiceId loop = kNoVoice, beam = kNoVoice; // beam: the Gantry's
        vec3 last{0.0f};
        float speed = 0.0f; // smoothed
        bool open = false, seen = false, hostile = false;
    };
    struct Own { VoiceId loop = kNoVoice; float level = 0.0f; };

    void machinesSound(Audio& audio, const Sim& sim, float dt);
    void beamSounds(Audio& audio, const Robot& r, Machine& m);
    void shellsFall(Audio& audio, const Sim& sim);
    void body(Audio& audio, const Sim& sim, float dt);
    void own(Audio& audio, Own& o, const char* name, float target, float rate, float dt);
    void flats(Audio& audio, const Sim& sim, float dt);
    void chatter(const Sim& sim);
    void quiet(Audio& audio); // every loop but music and ambience
    VoiceId once(Audio& audio, const std::string& name, const vec3& at);
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }

    SoundBank m_bank;
    Radio m_radio;
    float m_volume = 0.8f;
    bool m_menuMusic = true, m_started = false;
    Place m_place = Place::Playing;
    float m_bed = -1.0f, m_theme = -1.0f; // volumes last asked for, so a fade is not started over every frame
    std::unordered_map<int, Machine> m_machines; // by robot id
    std::vector<vec3> m_falling;                 // where the shells in the air will land
    Own m_breath, m_heart;
    float m_nextGust = 6.0f, m_nextDetail = 9.0f;
    std::mt19937 m_rng{7}; // only for when a gust comes, never for the game
};

} // namespace wl
