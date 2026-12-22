#pragma once
// Sounds for the test, made from noise and sine waves when the game starts, so there are no
// audio files to wait for. Real recordings replace them later.
#include "Robots.h"

namespace wl {

class Sounds {
public:
    void build();            // makes every sound (no device needed)
    void play(Audio& audio, const FxEvent& e, const vec3& listener);
    void mark(Audio& audio, int mark); // the small click of a hit marker (wl::Mark as int)
    void setVolume(float v) { m_volume = v; }
    size_t count() const; // sounds made, variants included

    // What play() and mark() choose from. `value` matters for MuzzleFlash only (the weapon).
    const SoundGroup& sounds(Fx type, int value = 0) const;
    const SoundGroup& markSounds(int mark) const;

private:
    struct Impl;
    std::shared_ptr<Impl> m;
    float m_volume = 0.8f;
};

} // namespace wl
