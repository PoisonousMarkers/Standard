#pragma once
// The real Long Flats as the ground of a raid: 900 x 900 m of terrain with the seven sites on it, out of assets/sites
// (SiteFile.h, ENVIRONMENTS.md). Here is what a raid stands on, without a screen; SiteView.h draws the sites.
//
// The sites' own ground is boxes, with holes for the trenches: the terrain goes down under them, from 2 m inside
// their bounds. Until flats.height is there the ground is the tide test's (TideGround::height).
#include "RaidLand.h"
#include "SiteFile.h"
#include "terrain/TerrainData.h"

namespace wl {

class FlatsLand : public RaidLand, public std::enable_shared_from_this<FlatsLand> {
public:
    // From the assets; what is missing is left out, with a warning. `keep`: a folder where the machines' ways are kept
    // from one start to the next, because baking them takes seconds; "": baked every time.
    static std::shared_ptr<const FlatsLand> load(const std::string& keep = "");
    // `heights`, `layers` and `hard`: flats.height, flats.layers.png and flats.hard.png as they are, or empty.
    FlatsLand(std::vector<SiteFile> sites, const std::vector<u8>& heights, const std::vector<u8>& layers, const std::vector<u8>& hard = {});

    const char* key() const override { return kFlatsLand; }
    const char* about() const override { return "the Long Flats"; }
    Spot start() const override { return m_start; }
    RaidMap map() const override;
    Field field() const override;
    std::vector<Loot::Site> lootSites() const override;
    std::vector<RaidThing> things() const override;
    float height(float x, float z) const override;
    bool hard(float x, float z) const; // concrete, steel or road, not silt, sand or weed
    std::string siteAt(const vec3& p) const override;
    std::vector<Low> sites() const override;
    Sea sea() const override { return {vec2(0.0f), vec2(kSize)}; }
    bool ownObstacles() const override { return true; }

    static constexpr float kSize = 900.0f, kDatum = -16.0f, kRange = 32.0f; // m; kDatum: the terrain's zero
    static constexpr int kSamples = 1025, kHardSamples = 3600;
    const std::vector<SiteFile>& files() const { return m_sites; }
    const SiteFile* site(const std::string& key) const;
    // "cable-halls:yard"; null, and `why` lists what there is, when there is no such picture.
    const SiteFile::Shot* shot(const std::string& name, std::string* why = nullptr) const;
    const TerrainData& ground() const { return *m_data; }

private:
    void build(World& world, const Art& art) const;
    bool navigate(World& world, PhysicsWorld& physics, const std::vector<std::pair<Navigation*, NavMeshSettings>>& ways) const;
    void lower();
    u64 fingerprint(const NavMeshSettings& s) const; // of all that the ways depend on
    bool free(const vec3& p) const; // no box within a step of it

    std::vector<SiteFile> m_sites;
    std::shared_ptr<TerrainData> m_data; // lowered under the sites
    std::vector<bool> m_hard; // kHardSamples a side; empty: only the roads are
    Spot m_start;
    std::string m_keep;
};

} // namespace wl
