#pragma once
// The recorded sounds: assets/audio/sounds.json names every one of them, with its files and
// how it is heard. Files are read the first time a sound is wanted, or ahead with prepare(), on the workers it is given.
#include <Standard.h>
#include <map>
#include <string>
#include <vector>

namespace wl {

using namespace sd;

// How much of each version of a sound is heard: up close, further off, and from far away.
struct Versions {
    float near = 1.0f, middle = 0.0f, far = 0.0f;
};

struct SoundSpec {
    std::string name;
    std::vector<std::string> files; // in assets/audio/, one per take
    bool loop = false;
    float volume = 1.0f;
    float nearest = 3.0f, farthest = 40.0f; // metres at full volume, and to silence
    std::string text;                       // what is said, for a voice line
    // How it sounds from further off: other recordings, "" when there is none. Only the near one is heard up to
    // `from` metres and only the far one past `to`. Between them they fade over, the middle one halfway.
    std::string middle, far;
    float from = 0.0f, to = 0.0f;
    Versions versions(float metres) const; // as loud together everywhere
};

class SoundBank {
public:
    // `folder` holds sounds.json and the files. False when there is no catalogue or it has a mistake:
    // the bank is then empty, and everything that asks it for a sound gets silence.
    bool load(const std::string& folder, std::string* error = nullptr);
    bool parse(const std::string& text, std::string* error = nullptr);

    const SoundSpec* find(const std::string& name) const;
    const SoundGroup& group(const std::string& name); // empty when unknown or unreadable
    SoundRef first(const std::string& name);          // for sounds with one take: loops, lines, music
    void useWorkers(JobSystem* jobs) { m_jobs = jobs; } // from now on; they must outlive what is prepared
    void prepare(const std::vector<std::string>& names);
    // Whatever an event or a mark can ask for, near and far: what a raid may want at any moment.
    std::vector<std::string> wanted() const;
    std::vector<std::string> names() const;

    // Which recording an event of the simulation gets: "MuzzleFlash:0" for the first gun, "Jump" for any
    // value. "" when there is none.
    std::string forEvent(const std::string& event, int value) const;
    bool own(const std::string& event, int value) const { return m_events.count(event + ":" + std::to_string(value)) > 0; } // one for just this value
    std::string forMark(const std::string& mark) const;

private:
    struct Entry {
        SoundSpec spec;
        SoundGroup group;
        bool read = false;
        std::shared_ptr<std::vector<SoundRef>> ahead; // what `reading` makes
        AheadJob reading;
    };
    static std::vector<SoundRef> read(const std::string& folder, const std::vector<std::string>& files);
    JobSystem* m_jobs = nullptr;
    std::string m_folder;
    std::map<std::string, Entry> m_entries;
    std::map<std::string, std::string> m_events, m_marks;
};

} // namespace wl
