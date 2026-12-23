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

    void update(const vec3& eye, float fovY); // radians: a sight brings everything nearer
    void finish(Renderer& renderer); // everything there now, for a picture
    bool ready() const { return m_loading.empty(); }
    float share() const { return m_all == 0 ? 1.0f : 1.0f - static_cast<float>(m_loading.size()) / static_cast<float>(m_all); } // of it that is there

    static constexpr float kNear = 60.0f; // m, how far the parts named n... are drawn
    static constexpr float kSome = 35.0f, kLittle = 100.0f, kSiteLittle = 70.0f; // m, PLACEHOLDER: from here on a prop has some of its corners, then few; so does a site
    static constexpr float kFar = 150.0f; // m: beyond, a prop's model <name>_far.glb takes its place, if there is one
    static constexpr int kLamps = 14;     // of the 32 lights that the engine takes; the rest is for shots and machines

private:
    struct Loading {
        ModelRef model;
        Transform at;
        bool site = false;                 // its own model, not a prop
        float from = 0.0f, to = 1.0e9f;    // m, seen between these
    };
    struct Part {
        Entity entity;
        vec3 lo, hi;
        float from, seen; // m, from where and how far
    };
    struct Light {
        Entity entity;
        int lamp = -1; // of m_lamps
    };
    void place(const Loading& l);
    void settle(); // what has come in since
    void light(const vec3& eye);

    World& m_world;
    std::vector<Loading> m_loading;
    size_t m_all = 0;
    std::vector<Part> m_parts;
    struct Lamp : SiteFile::Lamp {
        bool roofed = false;
    };
    std::vector<Lamp> m_lamps;
    std::vector<Light> m_lights;
};

} // namespace wl
