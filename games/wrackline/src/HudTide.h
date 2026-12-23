#pragma once
// The Long Flats' own hazard on the display: the tide. Its curve in the clock's window, the harbour's tide board in the
// mount, and how long it stays dry where you stand.
#include "HudHazard.h"
#include <vector>

namespace wl {

class HudTide : public HudHazard {
public:
    struct State {
        std::vector<float> curve;               // the water's height at even steps over the raid, 0 lowest to 1 highest
        std::string phase;                      // "Slack water"
        bool last = false;                      // the last water
        float water = 0.0f, ground = 0.0f;      // m, over the chart's zero
        double floods = 0.0;                    // seconds until it is wet here; 0: it is; kNever: it stays dry
        int way = 0;                            // the water falls, stands, rises: -1, 0, 1
    };
    void set(State s, float dt);
    const State& state() const { return m; }

    void read(const Raid& raid, const RaidLand& land, const vec3& feet, float dt) override;
    std::string phase() const override { return m.phase; }
    bool urgent() const override { return m.last; }
    Here here() const override;
    std::string more() const override;
    float level(float share) const override;
    void course(HudInk& ink, const Window& w) const override;
    void instrument(HudInk& ink, vec2 at, vec2 extent) const override;

private:
    State m;
    bool m_set = false;
    float m_water = 0.0f, m_ground = 0.0f;      // as they are shown
};

} // namespace wl
