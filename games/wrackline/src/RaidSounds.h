#pragma once
// The sound of a raid: the air of each site and what the tide does to it, the horns of the Barrage, the ways out
// and who comes along them, High Staithe on the radio, the machines' own announcements, and the music before and
// after. It is told the raid's events and looks at the game once a frame; it never changes anything, and is silent
// without the recordings.
//
//   sounds.arrive(audio, soundscape, game, land); // a raid has begun, or goes on; the ground as it is written down
//   sounds.tell(event);                     // each of the raid's events
//   sounds.update(audio, soundscape, game, place, eye, dt); // before Soundscape::update, on every page
//   sounds.setSky(RaidSounds::skyOf(look)); // the weather to be heard, before update()
//   sounds.space(), sounds.echo();          // the room you are in, and how it rings
//
// Where things are it reads from the ground in play (RaidPlaces), so it is right on the grey strip and on the real Flats.
// What loops belongs to the Soundscape: this only says what there should be.
#include "RaidGame.h"
#include "Soundscape.h"
#include "Sounds.h"
#include "Weather.h"
#include <array>
#include <deque>

namespace wl {

// What rings differently. Roof: something over your head, but no room.
enum class Space { Open, Roof, Small, Tunnel, Hall, Hull };
const char* spaceName(Space s);

// The places of a ground that its sound needs, in the world's metres.
struct RaidPlaces {
    enum { Causeway, Lightship, Pumphouse, Ponds, Halls, Keelyard, Outfall, Count };
    struct Site {
        bool there = false; // its file can be missing
        Zone bounds;
        float height = 0.0f;
    };
    struct Room {
        std::string name;
        vec3 lo{0.0f}, hi{0.0f};
        Space space = Space::Small;
    };
    struct Speaker { // a loudspeaker of the company's, with one announcement
        const char* line;
        size_t site;
        vec3 at{0.0f};
        enum class When { Always, Slack, Flood } when = When::Always;
    };
    std::array<Site, Count> sites;
    std::vector<Room> rooms; // none on the grey strip
    std::vector<Speaker> speakers;
    std::vector<vec3> wrecks; // steel hulls, with plates that hang loose
    float toBarrage = -1.0f; // which way along z the ground falls to it: -1 on the grey strip, 1 on the Flats
    float shore = 0.0f;      // z of the end you come from
    vec3 horn{0.0f};         // on the Barrage

    static RaidPlaces of(const RaidLand& land);
    float down(float z) const { return toBarrage * z; } // grows toward the Barrage
    float nearEnd(size_t site) const;                   // of a site, as down() counts
    float farEnd(size_t site) const;
    float share(float z) const;                         // 0 at the shore, 1 at the Barrage
    const Room* roomAt(const vec3& p) const;            // the smallest around p
    Space spaceAt(const vec3& p, bool roofed) const;
    float outside(size_t site, const vec3& p) const;    // metres to its bounds, 0 within
};

class RaidSounds {
public:
    using Place = Soundscape::Place;

    static std::vector<std::string> names(); // of every sound it plays
    static void prepare(SoundBank& bank) { bank.prepare(names()); } // reads them, so that nothing stalls later
    void arrive(Audio& audio, Soundscape& scape, const RaidGame& game, const RaidLand& land);
    void tell(const RaidEvent& e) { m_told.push_back(e); }
    void update(Audio& audio, Soundscape& scape, const RaidGame& game, Place place, const vec3& eye, float dt);

    // What the weather does for the ear.
    struct Sky {
        float wind = 0.0f; // 0 a breath of air .. 1 a squall
        float rain = 0.0f; // 0 .. 1 a downpour
    };
    static Sky skyOf(const SkyLook& look);
    void setSky(const Sky& sky) { m_sky = sky; }

    // The room you stand in. For the echo of a shot, for one.
    Space space() const { return m_space; }
    bool indoors() const { return m_space != Space::Open; }
    ReverbParams echo() const { return echoOf(m_space); }
    const RaidPlaces& places() const { return m_places; }
    bool radio = true; // no: nothing of High Staithe is heard on the way (the first raid)

    // --- Its rules, without a sound ---
    // Of the place where these feet stand. The levels change smoothly from one site to the next.
    static std::vector<Soundscape::Air> airAt(const RaidPlaces& places, const vec3& feet, const vec3& eye, float water, Phase phase, bool indoors);
    // Wind, rain and the far surf: out in it, or through the walls and on the roof.
    static std::vector<Soundscape::Air> weatherAt(const RaidPlaces& places, const vec3& feet, const Sky& sky, Space space);
    // Single sounds: gusts, birds and mud on the flats, loose plates at a wreck, drips and machinery in the halls.
    // `hunted`: a machine is after you, and the birds are gone.
    static std::vector<Soundscape::Point> pointsAt(const RaidPlaces& places, const vec3& feet, const Sky& sky, Space space, bool hunted);
    static float roarAt(const RaidPlaces& places, const vec3& feet, bool indoors); // the flood at the Barrage, 0 to 1
    static vec3 boatFrom(const RaidPlaces& places, const vec3& board);             // where it is first heard
    static ReverbParams echoOf(Space space);
    static Sounds::Tail tailOf(Space space); // what a shot gets back there
    static bool goodReturn(const Things& home); // the band plays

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
    void loops(Soundscape& scape, const RaidGame& game, float dt);
    void rides(std::vector<Soundscape::Loop>& loops, Soundscape& scape, const RaidGame& game, float dt);
    void waterRises(Audio& audio, Soundscape& scape, const RaidGame& game, float dt);
    void reach(Radio& radio, const vec3& feet);
    std::string edgeLine(const Radio& radio, const vec3& feet) const;
    void radioLines(Audio& audio, Soundscape& scape, const RaidGame& game, float dt);
    void speakersSay(Audio& audio, Soundscape& scape, const RaidGame& game, float dt);
    bool machineSeen(const RaidGame& game) const;
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }

    RaidPlaces m_places; // of the ground of this raid
    Space m_space = Space::Open;
    Sky m_sky;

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
