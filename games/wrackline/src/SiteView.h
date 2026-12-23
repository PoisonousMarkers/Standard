#pragma once
// The sites on the screen: their models (one entity for each part, so that what is out of sight costs nothing) and
// the lamps near you. What you walk on is FlatsLand's.
#include "FlatsLand.h"
#include "render/Model.h"

namespace wl {

class SiteView {
public:
    // Models come in off the main thread, over some frames.
    SiteView(World& world, Renderer& renderer, const FlatsLand& land);
    ~SiteView();
    SiteView(const SiteView&) = delete;
    SiteView& operator=(const SiteView&) = delete;

    void update(const vec3& eye);
    void finish(Renderer& renderer); // everything there now, for a picture
    bool ready() const { return m_loading.empty(); }

    static constexpr float kNear = 60.0f; // m, how far the parts named n... are drawn
    static constexpr int kLamps = 14;     // of the 32 lights that the engine takes; the rest is for shots and machines

private:
    struct Loading {
        ModelRef model;
        Transform at;
    };
    struct Part {
        Entity entity;
        vec3 lo, hi;
        float seen; // m, how far
    };
    struct Light {
        Entity entity;
        int lamp = -1; // of m_lamps
    };
    void place(const Loading& l);
    void light(const vec3& eye);

    World& m_world;
    std::vector<Loading> m_loading;
    std::vector<Part> m_parts;
    struct Lamp : SiteFile::Lamp {
        bool roofed = false;
    };
    std::vector<Lamp> m_lamps;
    std::vector<Light> m_lights;
};

} // namespace wl
