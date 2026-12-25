#pragma once
// What the hands are heard doing with loot: things picked up, a container coming open, its lid or door,
// each thing that turns up in it, and the small blip of a sealed case that is still shut nearby. The pages of the pack have
// their own sounds (UiSounds.h). It looks at the loot and never changes it. Without the recordings it is silent.
//
//   cues.before(loot);                              // before each step: what lies there now
//   cues.tell(audio, bank, loot, volume, inPack);   // after it: the loot's events, before they are emptied
//   cues.update(audio, bank, loot, eye, volume, playing); // every frame
#include "GunMods.h"
#include "Loot.h"
#include "SoundBank.h"

namespace wl {

class PackCues {
public:
    // Placeholders, in metres: how near a shut case is heard, and how far you go before it is heard again.
    static constexpr float kLightHeard = 12.0f, kLightAgain = 20.0f;

    static void prepare(SoundBank& bank); // reads them, so that nothing stalls later
    void before(const Loot& loot);
    // `inPack`: the pack's page is open. It has a sound of its own for what is moved or dropped there.
    void tell(Audio& audio, SoundBank& bank, const Loot& loot, float volume, bool inPack);
    // `playing`: no menu is over the game. A case that is being opened goes quiet under one.
    void update(Audio& audio, SoundBank& bank, const Loot& loot, const vec3& eye, float volume, bool playing);

    // What was picked up at a place, by its name in items.json. "" when nothing lay there before the step.
    std::string lay(const vec3& at) const;

    std::vector<std::string> played; // for tests: names since the last call that emptied it

private:
    VoiceId play(Audio& audio, SoundBank& bank, const char* name, const vec3& at, float volume);

    struct Thing {
        vec3 at{0.0f};
        std::string item;
    };
    std::vector<Thing> m_lay;
    std::vector<bool> m_lit; // the cases that have been heard
    u64 m_seed = 0;
    VoiceId m_opening = kNoVoice;
};

// A part goes onto a gun: each place on it has its own sound, by its name in sounds.json.
const char* fitSound(GunSlot slot, int weapon);

} // namespace wl
