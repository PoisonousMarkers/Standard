#pragma once
// The rooms of High Staithe: each page has the sound of the place it stands for, and one fades into the next.
// There is no music here. It only looks at the pages and never changes them. Without the recordings it is silent.
#include "Town.h"
#include "UiSounds.h"

namespace wl {

class TownSounds {
public:
    // After useUiSounds, whose catalogue it shares. Reads the town's own sounds, so that no page stalls.
    void load();
    // The loop for a page of HomeScreen. `goingOut`: "Go out" is chosen. No page: you are out, or just back.
    static const char* roomFor(const std::string& page, bool goingOut = false);
    // Once a frame.
    void update(Audio& audio, const std::string& page, bool goingOut, float volume, float dt);
    void stop(Audio& audio); // leaving the scene

    const std::string& room() const { return m_room; } // the one that is heard

private:
    std::string m_page, m_room, m_want;
    bool m_started = false;
    float m_waited = 0.0f, m_level = -1.0f;
    VoiceId m_voice = kNoVoice;
};

void townCue(const TownNews& news); // what was done has a sound: a new level, a contract, a drawing

} // namespace wl
