#include "PretendRaid.h"
#include "Loot.h"
#include <algorithm>

namespace wl {

PretendHaul pretendRaid(const LootData& data, Pack pack, u64 seed, const Raider& raider, const std::function<double(const std::string&)>& worth) {
    Dice dice(seed, "pretend raid");
    PretendHaul haul;

    // Sites without a layout have no places for cases yet. Where they stand makes no difference here.
    LootData all = data;
    std::vector<std::string> ids;
    for (auto& [id, site] : all.sites) {
        if (id == "yard" || id.starts_with("raid_")) continue; // a test area, and the small copies on the grey raid ground
        if (site.places.empty())
            for (int i = 0; i < 10; ++i) site.places.push_back({{vec3(4.0f * static_cast<float>(i), 0.0f, 0.0f), 0.0f}});
        ids.push_back(id);
    }
    std::vector<Loot::Site> sites;
    for (int n = std::min(raider.sites, static_cast<int>(ids.size())); n > 0; --n) {
        const size_t i = static_cast<size_t>(dice.between(0, static_cast<int>(ids.size()) - 1));
        haul.sites.push_back(ids[i]);
        sites.push_back({ids[i], vec3(1000.0f * static_cast<float>(sites.size()), 0.0f, 0.0f)});
        ids.erase(ids.begin() + static_cast<std::ptrdiff_t>(i));
    }

    World world;
    PhysicsWorld physics{world};
    const Art art;
    Loot loot(world, physics, art, all);
    loot.start(seed, sites);

    std::vector<Stack> there;
    std::vector<int> order(loot.cases().size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    for (size_t i = order.size(); i > 1; --i) std::swap(order[i - 1], order[static_cast<size_t>(dice.between(0, static_cast<int>(i) - 1))]);
    haul.cases = std::min(raider.cases, static_cast<int>(order.size()));
    for (int i = 0; i < haul.cases; ++i)
        for (const Stack& s : loot.cases()[static_cast<size_t>(order[static_cast<size_t>(i)])].holds.slots)
            if (!s.empty()) there.push_back(s);
    for (const auto& [kind, average] : raider.machines) {
        // Anything from none to a little over twice the average, which is right over many raids.
        const int n = static_cast<int>(2.0f * average * dice.share() + dice.share());
        for (int i = 0; i < n; ++i) loot.machineBroke({kind, kind + std::to_string(i), vec3(500.0f, 0.0f, 0.0f)});
        haul.machines += n;
    }
    for (const Loot::Case& c : loot.cases())
        if (!c.machine.empty())
            for (const Stack& s : c.holds.slots)
                if (!s.empty()) there.push_back(s);

    for (int fired = 0; fired < raider.rounds; ++fired) {
        const auto used = [&](const Store& s) {
            return std::find_if(s.slots.begin(), s.slots.end(), [&](const Stack& t) {
                const ItemDef* d = t.empty() ? nullptr : data.find(t.item);
                return d && d->kind == ItemKind::Ammo;
            });
        };
        bool any = false;
        for (Store* s : {&pack.bag, &pack.pouch})
            if (const auto at = used(*s); at != s->slots.end()) {
                any = pack.useUp(std::string(at->item));
                break;
            }
        if (!any) break;
    }

    const auto perKg = [&](const Stack& s) {
        const ItemDef* d = data.find(s.item);
        return d ? worth(s.item) / std::max(static_cast<double>(d->kg), 0.05) : 0.0;
    };
    std::stable_sort(there.begin(), there.end(), [&](const Stack& a, const Stack& b) { return perKg(a) > perKg(b); });
    for (Stack& s : there) {
        if (worth(s.item) <= 0.0) continue;
        pack.pouch.add(data, s); // it comes home either way, and the best goes first
        pack.bag.add(data, s);
    }
    haul.home = dice.share() < static_cast<float>(raider.comesHome);
    haul.things = pack.takeHome(haul.home ? Keep::All : Keep::Pouch);
    for (const Thing& t : haul.things)
        if (t.stack.found() > 0) {
            Stack s = t.stack;
            s.count = s.found();
            s.own = s.free = 0;
            haul.found.push_back(std::move(s));
        }
    return haul;
}

Deeds pretendDeeds(const PretendHaul& haul) {
    const int sites = static_cast<int>(haul.sites.size());
    Deeds d{};
    const auto set = [&](Deed of, int n) { d[static_cast<size_t>(of)] = n; };
    set(Deed::Site, sites);
    set(Deed::Climb, sites);
    set(Deed::Search, haul.cases + haul.machines);
    set(Deed::Reload, haul.machines);
    set(Deed::Heard, 1 + haul.machines);
    set(Deed::Past, sites);
    set(Deed::Down, haul.machines);
    set(Deed::Part, haul.machines / 2);
    set(Deed::Gadget, haul.machines / 2);
    set(Deed::Bandage, haul.machines / 2);
    set(Deed::Quiet, haul.cases / 2);
    return d;
}

} // namespace wl
