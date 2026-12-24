#include "Roster.h"
#include "Machine.h"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace wl {

namespace {
enum class Class { Small, Heavy, Flier, Other };
Class classOf(RobotKind k) {
    switch (k) {
    case RobotKind::Drover:
    case RobotKind::Locker:
    case RobotKind::Lurcher:
    case RobotKind::Urchin:
    case RobotKind::Conger: return Class::Small;
    case RobotKind::Bulwark:
    case RobotKind::Mantlet:
    case RobotKind::Bailiff: return Class::Heavy;
    case RobotKind::Lark: return Class::Flier;
    default: return Automaton::airborne(k) ? Class::Flier : Class::Other;
    }
}

class Guested : public RaidLand {
public:
    Guested(LandRef land, std::vector<RobotKind> guests) : m_on(std::move(land)), m_guests(std::move(guests)) {}
    const char* key() const override { return m_on->key(); }
    const char* about() const override { return m_on->about(); }
    Spot start() const override { return m_on->start(); }
    RaidMap map() const override { return m_on->map(); }
    Field field() const override {
        Field f = m_on->field();
        enlist(f.posts, m_guests);
        return f;
    }
    std::vector<Loot::Site> lootSites() const override { return m_on->lootSites(); }
    std::vector<RaidThing> things() const override { return m_on->things(); }
    float height(float x, float z) const override { return m_on->height(x, z); }
    std::string siteAt(const vec3& p) const override { return m_on->siteAt(p); }
    std::vector<Low> sites() const override { return m_on->sites(); }
    std::optional<vec3> middle(const std::string& site) const override { return m_on->middle(site); }
    Sea sea() const override { return m_on->sea(); }
    std::string chart() const override { return m_on->chart(); }
    bool ownObstacles() const override { return m_on->ownObstacles(); }

private:
    LandRef m_on;
    std::vector<RobotKind> m_guests;
};
} // namespace

std::vector<RobotKind> guestsIn(const std::string& names) {
    std::vector<RobotKind> out;
    std::istringstream in(names);
    for (std::string one; std::getline(in, one, ',');) {
        std::erase_if(one, [](unsigned char c) { return std::isspace(c); });
        std::transform(one.begin(), one.end(), one.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        bool known = false;
        for (int k = 0; k <= static_cast<int>(RobotKind::Conger) && !known; ++k)
            if (const auto kind = static_cast<RobotKind>(k); Automaton::is(kind) && one == Automaton::fileOf(kind)) {
                known = true;
                if (std::find(out.begin(), out.end(), kind) != out.end()) continue;
                if (out.size() < kMostGuests) out.push_back(kind);
                else SD_WARN("{} stays away: {} kinds at a time are enough", one, kMostGuests);
            }
        if (!known && !one.empty()) SD_WARN("There is no {} to put into a raid", one);
    }
    return out;
}

bool suits(RobotKind guest, RobotKind post) { return classOf(post) != Class::Other && classOf(guest) == classOf(post); }

void enlist(std::vector<Post>& posts, const std::vector<RobotKind>& guests) {
    std::array<size_t, 3> turn{};
    for (Post& p : posts) {
        const Class is = classOf(p.kind);
        if (is == Class::Other) continue;
        std::vector<RobotKind> fit;
        std::copy_if(guests.begin(), guests.end(), std::back_inserter(fit), [&](RobotKind k) { return classOf(k) == is; });
        if (!fit.empty()) p.kind = fit[turn[static_cast<size_t>(is)]++ % fit.size()];
    }
}

LandRef withGuests(LandRef land, std::vector<RobotKind> guests) {
    if (guests.empty()) return land;
    return std::make_shared<Guested>(std::move(land), std::move(guests));
}

} // namespace wl
