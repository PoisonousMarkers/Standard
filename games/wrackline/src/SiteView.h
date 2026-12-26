#pragma once
// The sites on the screen: their models (one entity for each part, so that what is out of sight costs nothing) and
// the lamps near you. What you walk on is FlatsLand's.
#include "FlatsGrowth.h"
#include "FlatsLand.h"
#include "render/Model.h"
#include <unordered_map>

namespace wl {

// A whole prop, or one part of a site. All its versions share one box and one choice of detail.
struct SiteDetail {
    enum class Reach { Normal, NearOnly, NoFarModel, Backdrop };
    struct Part {
        Entity entity;
        float from; // m at a 60 degree vertical field of view
    };
    std::vector<Part> parts;
    AABB bounds{};
    bool allowNear = true, allowFar = true; // an authored backdrop may omit a material on one side of kFar
    float seen = 0.0f;
    float shown = -1.0f; // the chosen version's "from", negative when hidden

    void add(Part part, const AABB& box, Reach reach = Reach::Normal);
    bool select(const vec3& eye, float zoom, bool loading = false); // true if the visible parts need updating
};

class SiteView {
public:
    // Models come in off the main thread, over some frames.
    SiteView(World& world, Renderer& renderer, const FlatsLand& land);
    ~SiteView();
    SiteView(const SiteView&) = delete;
    SiteView& operator=(const SiteView&) = delete;

    // Material names come from the model and are shared by all distances.
    static void soak(Material& m, const std::string& name);
    void update(const vec3& eye, float fovY, float dt, bool still = false); // radians: a sight brings everything nearer
    void finish(Renderer& renderer); // everything there now, for a picture
    bool ready() const { return m_loading.empty(); }
    float share() const { return m_all == 0 ? 1.0f : 1.0f - static_cast<float>(m_loading.size()) / static_cast<float>(m_all); } // of it that is there

    static constexpr float kNear = 60.0f; // m, how far the parts named n... are drawn
    static constexpr float kSome = 35.0f, kLittle = 100.0f, kSiteLittle = 70.0f; // m, PLACEHOLDER: from here on a prop has some of its corners, then few; so does a site
    static constexpr float kFar = 150.0f; // m: beyond, a prop's model <name>_far.glb takes its place, if there is one
    static constexpr float kFarther = 200.0f, kFartherCell = 0.25f; // m: beyond, a pixel is 20 cm wide, and a site and what lies behind the map have corners no closer than this
    static constexpr int kLamps = 14;     // of the 32 lights that the engine takes; the rest is for shots and machines

private:
    struct Loading {
        ModelRef model;
        Transform at;
        bool site = false;                 // its own model, not a prop
        float from = 0.0f;                 // m, where this version takes over
        vec3 tint{1.0f};                   // of a site's lamps
        int set = 0;                       // the versions of one thing share a number
        SiteDetail::Reach reach = SiteDetail::Reach::Normal;
    };
    struct Light {
        Entity entity;
        int lamp = -1; // of m_lamps
    };
    void place(const Loading& l);
    void settle(); // what has come in since
    void light(const vec3& eye);
    void hang(const SiteFile& site); // its lamps, each with a state of its own
    void lid(const SiteFile& site, Renderer& renderer);

    World& m_world;
    MeshRef m_tube; // of a lamp under a ceiling
    std::vector<Loading> m_loading;
    size_t m_all = 0;
    std::vector<SiteDetail> m_details;
    std::unordered_map<std::string, size_t> m_versions; // index by set and, for large sites, part name
    struct Lamp : SiteFile::Lamp {
        bool roofed = false;
        Entity tube = kNullEntity;  // drawn round the one in the model, which glows the same for all lamps
        float share = 1.0f;       // of its light: tubes are not all as old
        bool stutters = false;
        float glow(double seconds) const;
    };
    std::vector<Lamp> m_lamps;
    std::vector<Entity> m_lids;
    FlatsGrowth m_growth; // plants and small stones between the sites
    std::vector<Light> m_lights;
    double m_clock = 0.0; // s, for the tubes that stutter
};

} // namespace wl
