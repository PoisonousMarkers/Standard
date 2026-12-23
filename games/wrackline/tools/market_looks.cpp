// The smaller questions wrackline_market_sim answers beside its report: see its header.
#include "RaidGame.h"
#include "assets/Assets.h"
#include "market_book.h"
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace wl {
namespace {

std::string clock(double seconds) { return seconds >= kNever ? "never" : clockText(seconds); }
float flat(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

} // namespace

// --- The map ------------------------------------------------------------------------------------

void printMap(const LootData& items, const TownData& data, const RaidRules& rules, const MovementTuning& move, std::shared_ptr<const FlatsLand> land) {
    const WalkedMap map(items, rules, move, std::move(land), [&](const std::string& item) { return data.worthOf(item) * data.rules.pay; }, 2000);
    std::printf("THE MAP: chits at what traders pay, on average over 2000 raids. A place is counted by how often something stands there\n\n");
    std::printf("%-20s%5s%6s%6s%6s%6s%6s%6s   %6s%6s%6s%6s%6s   %7s\n", "", "from", "dry", "floods", "sealed cases by tier", "", "", "furn", "a case is worth", "", "", "furn", "lying", "THE SITE");
    std::printf("%-20s%5s%6s%6s%6s%6s%6s%6s   %6s%6s%6s%6s%6s   %7s\n", "", "start", "from", "at", "1", "2", "3", "", "1", "2", "3", "", "", "");
    double all = 0.0;
    for (size_t s = 0; s < map.sites.size(); ++s) {
        const WalkedMap::Site& site = map.sites[s];
        std::array<double, 4> n{}, worth{}; // furniture, then tiers 1 to 3
        double lying = 0.0;
        for (const WalkedMap::Place& p : map.places) {
            if (p.site != static_cast<int>(s)) continue;
            if (p.piece.empty()) {
                lying += p.worth;
                continue;
            }
            const size_t k = p.piece == "loot_case" ? static_cast<size_t>(std::clamp(p.tier, 1, 3)) : 0;
            n[k] += p.there, worth[k] += p.there * p.worth;
        }
        for (size_t k = 0; k < 4; ++k) worth[k] /= std::max(n[k], 1.0e-9);
        std::printf("%-20s%4.0fm%6s%6s%6.1f%6.1f%6.1f%6.1f   %6.1f%6.1f%6.1f%6.1f%6.1f   %7.0f\n", site.land ? "between the sites" : site.name.c_str(), site.land ? 0.0 : site.wayIn, site.land ? "-" : clock(site.dryFrom).c_str(),
                    site.land ? "-" : clock(site.floods).c_str(), n[1], n[2], n[3], n[0], worth[1], worth[2], worth[3], worth[0], lying, site.worth);
        all += site.worth;
    }
    std::printf("%-20s%106.0f\n\n", "everything", all);

    std::printf("MACHINES: how many, and what their wrecks hold together\n");
    for (size_t s = 0; s < map.sites.size(); ++s) {
        std::map<std::string, int> n;
        double worth = 0.0;
        for (const WalkedMap::Robot& r : map.robots)
            if (r.site == static_cast<int>(s)) ++n[r.kind], worth += r.worth;
        std::string text;
        for (const auto& [kind, c] : n) text += (text.empty() ? "" : ", ") + std::to_string(c) + " " + kind;
        std::printf("  %-20s%5.0f  %s\n", map.sites[s].land ? "between the sites" : map.sites[s].name.c_str(), worth, text.c_str());
    }
    std::printf("  a wreck, on average:");
    std::map<std::string, double> one;
    for (const WalkedMap::Robot& r : map.robots) one[r.kind] = r.worth;
    for (const auto& [kind, w] : one) std::printf("  %s %.0f", kind.c_str(), w);
    std::printf("\n\nWAYS OUT: when they open and close, and how far each site is from them in a straight line, m\n%-34s", "");
    for (const WalkedMap::Site& s : map.sites)
        if (!s.land) std::printf("%10.9s", s.name.c_str());
    std::printf("%10s\n", "start");
    for (size_t i = 0; i < map.map.exits.size(); ++i) {
        const Forecast::Exit& e = map.times.exits[i];
        std::printf("  %-15s%7s -%6s    ", e.name.c_str(), clock(e.from).c_str(), clock(e.to).c_str());
        for (const WalkedMap::Site& s : map.sites)
            if (!s.land) std::printf("%10.0f", static_cast<double>(flat(s.at, map.map.exits[i].at)));
        std::printf("%10.0f\n", static_cast<double>(flat(map.start.position, map.map.exits[i].at)));
    }
    std::printf("  %-32s", "a pack lost there, to the start");
    for (const WalkedMap::Site& s : map.sites)
        if (!s.land) std::printf("%10.0f", static_cast<double>(flat(map.map.wrack(s.at, rules.times.wrackLine), map.start.position)));
    std::printf("\n\nNEAREST TO THE START: what somebody finds who opens the first they come to\n");
    std::vector<const WalkedMap::Place*> near;
    for (const WalkedMap::Place& p : map.places) near.push_back(&p);
    std::sort(near.begin(), near.end(), [&](const auto* a, const auto* b) { return flat(a->at, map.start.position) < flat(b->at, map.start.position); });
    for (size_t i = 0; i < std::min<size_t>(near.size(), 24); ++i) {
        const WalkedMap::Place& p = *near[i];
        std::printf("  %4.0f m  %-13s tier %d  %-24s in %3.0f%% of raids, worth %5.1f\n", static_cast<double>(flat(p.at, map.start.position)), p.piece.empty() ? "lying about" : p.piece.c_str() + 5, p.tier, p.label.c_str(), 100.0 * p.there, p.worth);
    }
}

// --- The ways -----------------------------------------------------------------------------------

void printWays(const std::shared_ptr<const FlatsLand>& land) {
    const Field f = land->field();
    World world;
    PhysicsWorld physics(world);
    Navigation nav(world, physics), wide(world, physics), small(world, physics);
    f.build(world, Art{});
    physics.sync();
    if (!f.navigate(world, physics, nav, wide, small)) throw std::runtime_error("there are no ways");
    const auto length = [&](const vec3& a, const vec3& b) {
        const auto from = small.nearestPoint(a, vec3(1.5f, 1.0f, 1.5f)), to = small.nearestPoint(b, vec3(1.5f, 1.0f, 1.5f));
        if (!from || !to) return -1.0f;
        const std::vector<vec3> path = small.findPath(*from, *to);
        float l = 0.0f;
        for (size_t i = 0; i + 1 < path.size(); ++i) l += glm::length(path[i + 1] - path[i]);
        return path.empty() ? -1.0f : l;
    };
    std::printf("WAYS: how much longer they are than a straight line, on the baked ways of the smallest machine\n");
    for (const SiteFile& s : land->files()) {
        std::vector<vec3> at;
        for (const SiteFile::Piece& p : s.loot) // in front of it: its top is a floor of its own
            at.push_back(p.at.position + glm::angleAxis(p.at.yaw, math::kUp) * vec3(0.0f, 0.0f, -0.5f * Loot::pieceSize(p.piece).z - 0.8f));
        for (const SiteFile::Thing& t : s.things) at.push_back(t.at);
        double straight = 0.0, way = 0.0;
        int n = 0, none = 0, reached = 0;
        for (const vec3& p : at) reached += length(land->start().position, p) > 0.0f ? 1 : 0;
        // From each to its three nearest: that is how somebody goes round.
        for (size_t i = 0; i < at.size(); ++i) {
            std::vector<std::pair<float, size_t>> next;
            for (size_t k = 0; k < at.size(); ++k)
                if (k != i) next.push_back({flat(at[i], at[k]), k});
            std::sort(next.begin(), next.end());
            for (size_t k = 0; k < std::min<size_t>(next.size(), 3); ++k) {
                const float l = length(at[i], at[next[k].second]);
                if (l < 0.0f) ++none;
                else ++n, straight += static_cast<double>(next[k].first), way += static_cast<double>(std::max(l, next[k].first));
            }
        }
        std::printf("  %-20s %.2f over %d ways, %.0f m each; %d can't be walked by a machine (a climb, or on a roof). %d of %zu places reached from the start\n", s.name.c_str(), way / std::max(straight, 1.0), n, straight / std::max(n, 1), none, reached, at.size());
    }
    double straight = 0.0, way = 0.0;
    std::vector<vec3> ends = {land->start().position};
    for (const ExitPlace& e : land->map().exits) ends.push_back(e.at);
    for (const SiteFile& s : land->files())
        for (const SiteFile::Machine& m : s.machines)
            if (!s.land() && !m.route.empty()) {
                ends.push_back(m.route[0]);
                break;
            }
    for (size_t i = 0; i < ends.size(); ++i)
        for (size_t k = i + 1; k < ends.size(); ++k)
            if (const float l = length(ends[i], ends[k]); l > 0.0f && flat(ends[i], ends[k]) > 80.0f) straight += static_cast<double>(flat(ends[i], ends[k])), way += static_cast<double>(l);
    std::printf("  %-20s %.2f from the start, sites and ways out to each other\n", "between the sites", way / std::max(straight, 1.0));
}

// --- Loops --------------------------------------------------------------------------------------

void printLoops(const LootData& items, const TownData& data) {
    struct Cheap {
        double cost = 1.0e9;
        std::string how;
    };
    std::map<std::string, Cheap> buy; // the cheapest way to have one, with nothing but money
    for (const Trader& t : data.traders)
        for (const Offer& o : t.sells) {
            const double price = o.price > 0 ? o.price : std::max(std::ceil(data.worthOf(o.item) * data.rules.ask - 1.0e-6), 1.0);
            if (Cheap& c = buy[o.item]; price < c.cost) c = {price, "from the " + t.name + (o.chance < 1.0f ? " (there in " + number("%.0f%%", 100.0 * static_cast<double>(o.chance)) + " of raids)" : "")};
        }
    const auto costOf = [&](const Bill& bill) {
        double sum = 0.0;
        for (const Amount& a : bill) sum += buy.count(a.item) ? buy[a.item].cost * a.count : 1.0e9;
        return sum;
    };
    for (bool more = true; more;) {
        more = false;
        for (const Recipe& r : data.recipes)
            if (const double c = (costOf(r.cost) + r.money) / r.makes.count; c < 1.0e8 && c + 1.0e-6 < buy[r.makes.item].cost) buy[r.makes.item] = {c, "built, " + r.workshop + " " + std::to_string(r.level)}, more = true;
    }
    const auto pays = [&](const std::string& item) { // the first one sold
        double best = 0.0;
        for (const Trader& t : data.traders)
            if (const ItemDef* d = items.find(item); d && data.buys(t, *d)) best = std::max(best, std::floor(data.worthOf(item) * data.rules.pay + 1.0e-6));
        return best;
    };
    const auto text = [](const Bill& bill) {
        std::string s;
        for (const Amount& a : bill) s += (s.empty() ? "" : ", ") + std::to_string(a.count) + " " + a.item;
        return s;
    };
    std::printf("LOOPS\n1. Bought or built with money alone, then sold to a trader:\n");
    int n = 0;
    for (const auto& [item, c] : buy)
        if (pays(item) > c.cost + 1.0e-6) std::printf("   %s: costs %.1f (%s), sells for %.0f\n", item.c_str(), c.cost, c.how.c_str(), pays(item)), ++n;
    if (n == 0) std::printf("   none\n");
    std::printf("2. Contracts filled with money alone, for a profit:\n");
    n = 0;
    for (const Contract& c : data.contracts)
        if (const double cost = costOf(c.wants); cost < c.money) {
            ++n;
            std::printf("   %-14s pays %3d for %s, which costs %.0f: +%.0f and %d morale%s\n", c.id.c_str(), c.money, text(c.wants).c_str(), cost, c.money - cost, c.morale, c.once ? ", once" : ", again and again");
        }
    if (n == 0) std::printf("   none\n");
    std::printf("3. Contracts against selling the same things to the traders (pay, sale, how many times as much):\n");
    for (const Contract& c : data.contracts) {
        double sale = 0.0;
        for (const Amount& a : c.wants) sale += pays(a.item) * a.count;
        std::printf("   %-14s %4d%6.0f   x%.1f\n", c.id.c_str(), c.money, sale, c.money / std::max(sale, 1.0));
    }
    std::printf("4. Found things that are worth more built into something (sale of the parts and the money it takes, sale of the product):\n");
    n = 0;
    for (const Recipe& r : data.recipes) {
        double parts = r.money;
        for (const Amount& a : r.cost) parts += pays(a.item) * a.count;
        if (const double made = pays(r.makes.item) * r.makes.count; made > parts + 1.0e-6) std::printf("   %-28s %4.0f -> %4.0f  (+%.0f)%s\n", r.id.c_str(), parts, made, made - parts, r.drawing.empty() ? "" : "  needs a drawing"), ++n;
    }
    if (n == 0) std::printf("   none\n");
    std::printf("5. Dearer to build than to buy, both at what traders ask (parts and money, price):\n");
    n = 0;
    for (const Recipe& r : data.recipes) {
        double parts = r.money;
        for (const Amount& a : r.cost) parts += data.worthOf(a.item) * a.count * data.rules.ask;
        for (const Trader& t : data.traders)
            for (const Offer& o : t.sells)
                if (const double price = (o.price > 0 ? o.price : data.worthOf(o.item) * data.rules.ask) * r.makes.count; o.item == r.makes.item && price < parts) std::printf("   %-28s %4.0f, %4.0f\n", r.id.c_str(), parts, price), ++n;
    }
    if (n == 0) std::printf("   none\n");
    std::printf("6. What a gun or gear costs to build against its worth in market.json:\n");
    for (const Recipe& r : data.recipes) {
        if (!r.something) continue;
        double parts = r.money;
        for (const Amount& a : r.cost) parts += data.worthOf(a.item) * a.count;
        std::printf("   %-14s %5.0f of %4d  (%.0f%%), sells for %.0f\n", r.id.c_str(), parts, data.worthOf(r.makes.item), 100.0 * parts / std::max(data.worthOf(r.makes.item), 1), pays(r.makes.item));
    }
}

// --- Single raids -------------------------------------------------------------------------------

namespace {
Pack packed(const LootData& items, const std::string& kit) {
    if (kit == "free") return RaidGame::freeKit(items);
    Json home;
    if (kit == "first") home = RaidGame::firstHome(items);
    else {
        Things t;
        const auto give = [&](const std::string& id, int n) { t.push_back({{Where::Storage, 0}, {.item = id, .count = n}}); };
        std::stringstream list(kit);
        for (std::string one; std::getline(list, one, ',');) {
            if (!items.find(one)) throw std::runtime_error("there is no item " + one);
            give(one, 1);
            if (const ItemDef* r = items.ammoFor(one)) give(r->id, r->stack);
        }
        give("bandage", 3);
        home = toJson(t);
    }
    return RaidGame::ownKit(items, home);
}
WalkedInput inputFor(const TownData& data, Pack pack, const Walker& who, u64 seed) {
    WalkedInput in;
    in.kitWorth = kitOf(data, pack.all());
    in.pack = std::move(pack);
    in.seed = seed;
    in.who = who;
    in.worth = [&](const std::string& item) { return static_cast<double>(data.worthOf(item)); };
    return in;
}
} // namespace

void printFirst(const LootData& items, const TownData& data, const WalkedMap& map, const FightTable& fights, const std::vector<Walker>& who, int raids) {
    std::printf("THE FIRST RAID, %d times each. Nobody knows the map yet. \"pay\": what traders give, half of what they ask\n", raids);
    WalkedRaid walk(map, fights);
    for (const char* kit : {"free", "first"}) {
        const Pack pack = packed(items, kit);
        std::printf("\nWith %s: %.0f chits at what traders ask, %.0f at what they pay (which is what the page after a raid counts)\n",
                    kit == std::string("free") ? "the free kit" : "the first kit of the test raid (RaidGame::firstHome)", kitOf(data, pack.all()), kitOf(data, pack.all()) * data.rules.pay);
        std::printf("  %-8s%7s%7s%7s%8s%8s%9s%10s%10s%9s%9s   %s\n", "raider", "home", "down", "sea", "minutes", "cases", "machines", "turned up", "came home", "used up", "net", "of those home: worst tenth, median, best tenth (pay)");
        for (const Walker& w : who) {
            Book sum;
            std::vector<double> home;
            for (int n = 0; n < raids; ++n) {
                Walker one = w;
                one.greed = std::array{0.2f, 0.5f, 0.8f}[static_cast<size_t>(n % 3)];
                const Book b = entry(items, data, walk.play(inputFor(data, pack, one, Dice(static_cast<u64>(n), "first raid").next())), pack.all());
                if (b.home > 0.0) home.push_back(b.home1);
                sum.add(b);
            }
            std::sort(home.begin(), home.end());
            const auto at = [&](double share) { return home.empty() ? 0.0 : home[std::min(static_cast<size_t>(share * static_cast<double>(home.size())), home.size() - 1)]; };
            const double r = sum.raids;
            std::printf("  %-8s%6.0f%%%6.0f%%%6.1f%%%8.1f%8.1f%9.1f%10.0f%10.0f%9.0f%9.0f   %.0f, %.0f, %.0f\n", w.name.c_str(), 100.0 * sum.home / r, 100.0 * sum.down / r, 100.0 * sum.sea / r, sum.minutes / r, sum.cases / r + sum.furniture / r,
                        sum.machines / r, sum.seen / r, sum.home1 / r, sum.used / r, sum.net() / r, at(0.1), at(0.5), at(0.9));
        }
    }
    // Somebody who only tries the nearest things and turns back.
    std::printf("\nOpening only the first places one comes to, all of it brought home (pay): ");
    std::vector<std::pair<float, const WalkedMap::Place*>> near;
    for (const WalkedMap::Place& p : map.places)
        if (!p.piece.empty() && p.there > 0.3) near.push_back({flat(p.at, map.start.position), &p});
    std::sort(near.begin(), near.end());
    double sum = 0.0;
    for (size_t i = 0; i < std::min<size_t>(near.size(), 8); ++i) {
        sum += near[i].second->there * near[i].second->worth * data.rules.pay;
        std::printf("%s%zu: %.0f", i ? ", " : "", i + 1, sum);
    }
    std::printf("\n");
}

void printRaid(const LootData& items, const TownData& data, const WalkedMap& map, const FightTable& fights, Walker who, const std::string& kit, u64 seed) {
    const Pack pack = packed(items, kit);
    WalkedInput in = inputFor(data, pack, who, seed);
    in.who.raids = kit == "free" || kit == "first" ? 0 : 12;
    in.log = true;
    const WalkedHaul h = WalkedRaid(map, fights).play(std::move(in));
    std::printf("ONE RAID: a %s raider (greed %.2f), seed %llu, kit %s\n", who.name.c_str(), static_cast<double>(who.greed), static_cast<unsigned long long>(seed), kit.c_str());
    for (const std::string& line : h.log) std::printf("  %s\n", line.c_str());
    const Book b = entry(items, data, h, pack.all());
    std::printf("%s after %s. %d supply cases, %d other boxes, %d machines, %d rounds and %d bandages used\n", h.home ? ("Home by " + h.exit).c_str() : h.how == RaidEnd::Sea ? "The sea took it" : "Down", clockText(h.seconds).c_str(), h.cases, h.furniture,
                h.machines, h.rounds, h.bandages);
    std::printf("Turned up %.0f, came home %.0f (at what traders pay). Kit %.0f, used up %.0f, lost %.0f (at what they ask). Pack: %.0f%% of its slots, %.0f%% of its kg\nCame home:", b.seen, b.home1, b.kit, b.used, b.lostKit, 100.0 * static_cast<double>(h.slots),
                100.0 * static_cast<double>(h.kg));
    std::map<std::string, int> found;
    for (const WalkedFind& f : h.finds)
        if (f.home > 0) found[f.what.item] += f.home;
    for (const auto& [item, n] : found) std::printf("  %d %s", n, item.c_str());
    std::printf("\n");
}

} // namespace wl
