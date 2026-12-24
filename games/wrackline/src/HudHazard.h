#pragma once
// What a map does to you besides its machines, on the display. The clock, the ways out and the place's name belong to every
// raid; the rest is the map's: how it runs in the clock's window, an instrument beside the place's name, and its own words.
// A map without one shows only the time. A new one is a class with this face, and its RaidLand makes it (RaidLand::hazard).
#include "HudInk.h"

namespace wl {

namespace hud { inline const vec4 kPast = color::hex(0x59615f, 1.0f); } // the part of a course that is over

class Raid;
class RaidLand;

class HudHazard {
public:
    virtual ~HudHazard() = default;

    // Once a frame, before it is asked for anything. `feet`: where you stand.
    virtual void read(const Raid&, const RaidLand&, const vec3& /*feet*/, float /*dt*/) {}

    // Its words
    virtual std::string phase() const = 0;                // what it does now: "Low tide", under the time that is left
    virtual bool urgent() const = 0;                      // it is time to get out: its words are white, and the clock turns round in the end
    struct Here {
        std::string words, time;                          // "Floods here in", "15:39"; no time: only the words
        bool soon = false;                                // you can't stay here: the line turns round
    };
    virtual Here here() const = 0;                        // under the place's name
    virtual std::string more() const { return {}; }       // its numbers, while V is held

    // Its course over the raid, in the clock's window. Shares of the raid go from 0 to 1.
    struct Window {
        float from = 0.0f, wide = 0.0f, base = 0.0f, high = 0.0f; // units: where it starts, and the line it stands on
        float now = 0.0f, grown = 1.0f;                   // where you are; how much of it is there while it opens
        float at(float share) const { return from + wide * share; }
    };
    virtual float level(float share) const = 0;           // how high it stands then, 0 to 1: the clock puts its marks on it
    virtual void course(HudInk& ink, const Window& w) const = 0;

    // Its instrument, in the mount at the edge of the screen.
    virtual void instrument(HudInk& ink, vec2 at, vec2 extent) const = 0;

protected:
    // One line over the whole raid with its body under it; what is over is dim.
    void run(HudInk& ink, const Window& w, vec4 line, vec4 body) const;
};

} // namespace wl
