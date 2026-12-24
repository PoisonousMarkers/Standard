#pragma once
// One sound for everything the simulation reports. Recordings from assets/audio play where there are
// some (use()); the rest is made from noise and sine waves when the game starts (build()), so an event
// that is new, or a file that is missing, is still heard.
#include "Robots.h"
#include "SoundBank.h"
#include <functional>

namespace wl {

class Sounds {
public:
    void build(JobSystem* jobs = nullptr); // makes every sound (no device needed); on a worker, if there are any
    void finish() { m_making.finish(); }   // after build() on a worker, before anything else but use()
    void use(SoundBank& bank); // after build(): puts the recordings over them
    void play(Audio& audio, const FxEvent& e, const vec3& listener);
    void mark(Audio& audio, int mark); // the small click of a hit marker (wl::Mark as int)
    void setVolume(float v) { m_volume = v; }
    void setIndoors(bool indoors) { m_indoors = indoors; } // a shot rings in the room, not over the flats

    // What the ground and the walls are made of. The simulation only knows water and silt under the feet, so
    // everything else sounds as concrete until whoever knows more says so here, for a step or a hit.
    enum Surface { Concrete = 0, Water = 1, Silt = 2, Metal = 3 };
    void setSurface(std::function<Surface(const FxEvent&)> at) { m_surface = std::move(at); }
    int heardAs(const FxEvent& e) const; // the value whose sound is played: mostly the event's own

    // A rail shot that goes by and does not end at you: where its line is nearest, when that is close.
    static constexpr float kPastWithin = 6.0f, kPastFrom = 8.0f; // m from the line, m from its two ends. Placeholders.
    static bool railPasses(const FxEvent& rail, const vec3& listener, vec3* at = nullptr);
    // The recordings an event is played from at a distance, with how loud each is: one, or two that fade over.
    struct Heard {
        const SoundGroup* group = nullptr;
        float volume = 1.0f;
        float air = 1.0f; // how much the air still dulls it: a recording from far off has that in it
        float carries = 1.0f; // times as far as up close: a report over open mud is not lost in the wind
    };
    std::vector<Heard> heard(Fx type, int value, float metres) const;
    size_t count() const; // sounds made, variants included

    // What play() and mark() choose from. `value` is the weapon, the gadget, the robot's kind or the ground.
    const SoundGroup& sounds(Fx type, int value = 0) const;
    const SoundGroup& markSounds(int mark) const;
    bool recorded(Fx type, int value = 0) const;

private:
    struct Impl;
    static void make(Impl& all);
    std::shared_ptr<Impl> m;
    AheadJob m_making;
    float m_volume = 0.8f;
    bool m_indoors = false;
    std::function<Surface(const FxEvent&)> m_surface;
};

} // namespace wl
