#pragma once
// One sound for everything the simulation reports. Recordings from assets/audio play where there are
// some (use()); the rest is made from noise and sine waves when the game starts (build()), so an event
// that is new, or a file that is missing, is still heard.
#include "Robots.h"
#include "SoundBank.h"

namespace wl {

class Sounds {
public:
    void build();            // makes every sound (no device needed)
    void use(SoundBank& bank); // after build(): puts the recordings over them
    void play(Audio& audio, const FxEvent& e, const vec3& listener);
    void mark(Audio& audio, int mark); // the small click of a hit marker (wl::Mark as int)
    void setVolume(float v) { m_volume = v; }
    size_t count() const; // sounds made, variants included

    // What play() and mark() choose from. `value` is the weapon, the robot's kind or the ground.
    const SoundGroup& sounds(Fx type, int value = 0) const;
    const SoundGroup& markSounds(int mark) const;
    bool recorded(Fx type, int value = 0) const;

private:
    struct Impl;
    std::shared_ptr<Impl> m;
    float m_volume = 0.8f;
};

} // namespace wl
