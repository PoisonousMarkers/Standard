#include "RaidLand.h"
#include "HudTide.h"

namespace wl {

namespace {
class GreyLand : public RaidLand {
public:
    const char* key() const override { return kGreyLand; }
    const char* about() const override { return "a grey test ground"; }
    Spot start() const override { return m_ground.start(); }
    RaidMap map() const override { return m_ground.map(); }
    Field field() const override { return m_ground.field(); }
    std::vector<Loot::Site> lootSites() const override { return m_ground.lootSites(); }
    std::vector<RaidThing> things() const override { return m_ground.things(); }
    float height(float x, float z) const override { return RaidGround::height(x, z); }
    std::string siteAt(const vec3& p) const override { return RaidGround::siteAt(p.z); }
    std::vector<Low> sites() const override {
        std::vector<Low> out;
        for (const RaidSite& s : RaidGround::sites()) out.push_back({s.name, s.height, {{-RaidGround::kHalfWidth, s.to}, {RaidGround::kHalfWidth, s.from}}});
        return out;
    }
    std::optional<vec3> middle(const std::string& site) const override {
        for (const RaidSite& s : RaidGround::sites())
            if (site == s.name) return vec3(0.0f, s.height, s.middle());
        return std::nullopt;
    }
    Sea sea() const override { return {RaidGround::kSeaMiddle, RaidGround::kSeaSize}; }
    std::shared_ptr<HudHazard> hazard() const override { return std::make_shared<HudTide>(); }

private:
    RaidGround m_ground;
};
} // namespace

LandRef greyLand() { return std::make_shared<GreyLand>(); }

} // namespace wl
