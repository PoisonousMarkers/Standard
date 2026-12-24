#include "Forecast.h"
#include "PackCarried.h"
#include "RaidSea.h"

namespace wl {

Forecast forecast(const RaidLand& land, const RaidRules& rules, Difficulty d) {
    const RealTide tide(rules, d);
    const RaidMap map = land.map();
    // A raid that nobody goes on knows its exits' times.
    const LootData none;
    Pack empty;
    PackCarried nothing(empty, none);
    const Raid raid(rules, d, tide, map, nothing, 0);
    Forecast f;
    f.length = static_cast<double>(raid.times().length);
    f.lowFrom = static_cast<double>(raid.times().slackFrom);
    f.lowTo = static_cast<double>(raid.times().floodFrom);
    f.lowest = tide.height(0.5 * (f.lowFrom + f.lowTo));
    for (size_t i = 0; i < raid.exits(); ++i) {
        const Raid::Window w = raid.window(i);
        f.exits.push_back({raid.place(i).name, raid.place(i).kind, w.from, w.to});
    }
    for (const RaidLand::Low& s : land.sites()) f.sites.push_back({s.name, tide.reaches(s.height, f.lowTo)});
    return f;
}

std::vector<HeavyPatrol> heavyPatrols(const RaidLand& land) {
    // PLACEHOLDER: which machines count as heavy. The two that stand in your way, and the Gantry.
    std::vector<HeavyPatrol> out;
    for (const Post& p : land.field().posts)
        if (p.kind == RobotKind::Bulwark || p.kind == RobotKind::Mantlet || p.kind == RobotKind::Bailiff || p.kind == RobotKind::Locker || p.kind == RobotKind::Gantry) {
            const vec3 at = p.route.empty() ? p.at.position : p.route.front();
            out.push_back({robotName(p.kind), land.siteAt(at), at});
        }
    return out;
}

} // namespace wl
