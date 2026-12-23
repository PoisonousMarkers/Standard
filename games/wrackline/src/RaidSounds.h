#pragma once
// The sound of a raid: the air of each site and what the tide does to it, the horns of the Barrage, the ways out
// and who comes along them, High Staithe on the radio, the machines' own announcements, and the music before and
// after. It is told the raid's events and looks at the game once a frame; it never changes anything, and is silent
// without the recordings.
//
//   sounds.arrive(audio, soundscape, game); // a raid has begun, or goes on
//   sounds.tell(event);                     // each of the raid's events
//   sounds.update(audio, soundscape, game, place, eye, dt); // before Soundscape::update, on every page
//
// What loops belongs to the Soundscape: this only says what there should be.
#include "RaidGame.h"
#include "Soundscape.h"
#include <deque>

namespace wl {

class RaidSounds {
public:
    using Place = Soundscape::Place;

    static std::vector<std::string> names(); // of every sound it plays
    static void prepare(SoundBank& bank) { bank.prepare(names()); } // reads them, so that nothing stalls later
    void arrive(Audio& audio, Soundscape& scape, const RaidGame& game);
    void tell(const RaidEvent& e) { m_told.push_back(e); }
    void update(Audio& audio, Soundscape& scape, const RaidGame& game, Place place, const vec3& eye, float dt);

    bool radio = true; // no: nothing of High Staithe is heard on the way (the first raid)

    // --- Its rules, without a sound ---
    // Of the place where these feet stand. The levels change smoothly from one site to the next.
    static std::vector<Soundscape::Air> airAt(const vec3& feet, const vec3& eye, float water, Phase phase, bool indoors);
    static bool goodReturn(const Things& home); // the band plays
    struct Speaker { // a loudspeaker of the company's, with one announcement
        const char* line;
        size_t site;
        vec2 at; // x, z
        enum class When { Always, Slack, Flood } when = When::Always;
        vec3 position() const;
    };
    static const std::vector<Speaker>& speakers();

    // For tests: every line and one-shot since the last call that emptied it.
    std::vector<std::string> played;

private:
    enum class How { Thing, Horn, Speaker, Boatman, Page };
    struct Later {
        std::string name;
        vec3 at{0.0f};
        float in = 0.0f; // seconds
        How how = How::Thing;
    };
    struct Ride { // one for each exit
        float leaving = 0.0f; // seconds it is still heard
        bool waited = false, heavy = false;
    };

    VoiceId play(Audio& audio, Soundscape& scape, const std::string& name, const vec3& at, How how);
    void later(const std::string& name, const vec3& at, float in, How how = How::Thing) { m_later.push_back({name, at, in, how}); }
    static float lasts(Soundscape& scape, const std::string& name);
    void events(Audio& audio, Soundscape& scape, const RaidGame& game);
    void ended(Audio& audio, Soundscape& scape, const RaidGame& game);
    void air(Soundscape& scape, const RaidGame& game, Place place, const vec3& eye);
    void music(Soundscape& scape, const RaidGame& game, Place place, float dt);
    void rides(Soundscape& scape, const RaidGame& game, float dt);
    void waterRises(Audio& audio, Soundscape& scape, const RaidGame& game, float dt);
    void reach(Radio& radio, float z);
    void radioLines(Audio& audio, Soundscape& scape, const RaidGame& game, float dt);
    void speakersSay(Audio& audio, Soundscape& scape, const RaidGame& game, float dt);
    bool machineSeen(const RaidGame& game) const;
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }

    std::vector<RaidEvent> m_told;
    std::vector<Later> m_later;
    std::vector<Ride> m_rides;
    int m_number = -1; // of the raid it was last told of
    std::mt19937 m_rng{11}; // which line, and when; never for the game

    bool m_walkingOut = false;
    float m_walked = 0.0f, m_lookIn = 0.0f;
    bool m_waterArmed = false;
    float m_waterWait = 0.0f;

    std::string m_hornLine; // said once the horn is over
    float m_hornIn = 0.0f;
    bool m_edgeDone = false;
    std::vector<std::string> m_chat;
    float m_chatIn = 0.0f;

    std::vector<bool> m_logSaid;
    VoiceId m_log = kNoVoice;
    std::string m_logName;
    float m_logIn = 0.0f;

    VoiceId m_boatman = kNoVoice;
    std::deque<Later> m_boatLines;

    std::string m_home; // the radio's line on the last page
    float m_homeIn = 0.0f, m_bandLeft = 0.0f;
    bool m_band = false;
};

} // namespace wl
