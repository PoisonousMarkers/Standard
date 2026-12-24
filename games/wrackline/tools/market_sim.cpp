// Plays many raids in a row for many raiders and says whether High Staithe's prices keep the design's promise:
// something new every two raids. Prints a report; changes nothing. The numbers it tries are the ones in
// assets/data/market.json and workshop.json.
//   wrackline_market_sim [--seeds N] [--raids N] [--raider slow|usual|good] [--threads N] [--data DIR]
// The same options give the same report, whatever the number of threads.
#include "Home.h"
#include "Loot.h"
#include "PretendRaid.h"
#include "Town.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <thread>

namespace wl {
namespace {

constexpr int kNever = 1 << 20;     // a raid that didn't come
constexpr int kStory = 65;          // raids in the 20 hours of the story
constexpr size_t kPlanned = 3;      // goals a raider saves up for at the same time
constexpr double kPatient = 0.7;    // share of the usual price below which one waits for it to come back

using Counts = std::map<std::string, int>;

struct Kind {
    std::string name;
    Raider raider;
};

// GUESSES, like Raider itself: only the usual one's two raids in three are from the design.
std::vector<Kind> raiders() {
    Raider slow, usual, good;
    slow.comesHome = 0.5, slow.cases = 3, slow.rounds = 30;
    good.comesHome = 0.85, good.cases = 7, good.rounds = 60;
    for (auto& [machine, average] : slow.machines) average *= 0.6f;
    for (auto& [machine, average] : good.machines) average *= 1.6f;
    return {{"slow", slow}, {"usual", usual}, {"good", good}};
}

// Something new that can be worked for: a workshop level or a first build. Drawings are luck.
struct Goal {
    bool level = false;
    std::string id, name; // name: "gun_bench 2" or the recipe
    const Bill* cost = nullptr;
    int money = 0;
    bool open = false;    // nothing but goods and money is missing
    double effort = 0.0;  // what is missing, in money
};

struct Life {
    std::vector<int> fresh;            // new things, for each raid
    std::vector<i64> money;            // after shopping
    std::map<std::string, int> reached; // raid of each level and first build
    std::map<std::string, int> contracts;
    std::map<std::string, i64> sold;   // money, by kind of item
    Counts lacks;                      // what the nearest goal lacked after a raid without anything new
    i64 fromContracts = 0, onParts = 0, onUpkeep = 0, onGoals = 0, onLevels = 0;
    Counts converted;                  // parts made out of others
    int table = kNever, raised = 0, best = 1; // raid of the upgrade table, levels paid for, the highest a gun had
    int home = 0, ownGun = 0, learned = 0;
    int bought = kNever, finished = kNever; // all levels and builds; and all drawings too
};

// One raider from the first raid to the last. Money and goods change only through Town and Home.
class Player {
public:
    Player(const LootData& items, const TownData& data, const Raider& raider, u64 seed)
        : m_items(items), m_data(data), m_raider(raider), m_seed(seed), m_home(items), m_holdings(m_home), m_town(data, items, m_holdings) {
        m_town.start(seed);
    }

    Life play(int raids) {
        for (int n = 1; n <= raids; ++n) {
            getReady();
            Pack out = m_home.setOut();
            out.useUp("bandage"); // the pretend raid fires rounds but never gets hurt
            const std::map<std::string, double> value = values();
            const PretendHaul haul = pretendRaid(m_items, std::move(out), Dice(m_seed, "raid " + std::to_string(n)).next(), m_raider, [&](const std::string& item) {
                const auto it = value.find(item);
                return it == value.end() ? 0.0 : it->second;
            }, &m_coreless);
            if (!m_home.comeBack(m_home.raid(), haul.things)) throw std::logic_error("the raid was over before it ended");
            m_life.home += haul.home ? 1 : 0;
            m_town.raidOver();
            shop();
            int fresh = 0;
            for (const TownNews& t : m_town.news) fresh += t.something() ? 1 : 0;
            m_town.news.clear();
            m_life.fresh.push_back(fresh);
            m_life.money.push_back(m_town.money());
            const std::vector<Goal> left = goals();
            if (fresh == 0 && !left.empty()) lacking(left.front());
            if (left.empty() && m_life.bought == kNever) m_life.bought = n;
            if (left.empty() && m_life.finished == kNever && toLearn() == 0) m_life.finished = n;
        }
        return std::move(m_life);
    }

private:
    int have(const std::string& item) const {
        if (weaponOf(item) < 0) return m_home.count(item);
        int n = 0; // raised ones too, which the town leaves alone
        for (const Stack& s : m_home.storage.slots) n += s.item == item ? s.count : 0;
        return n;
    }
    int toLearn() const {
        return static_cast<int>(std::count_if(m_data.recipes.begin(), m_data.recipes.end(), [&](const Recipe& r) { return r.with.empty() && !m_town.knows(r); }));
    }

    // --- What to work for ---
    // All that is left, the nearest first.
    std::vector<Goal> goals() const {
        std::vector<Goal> out;
        for (const Workshop& w : m_data.workshops)
            for (size_t i = static_cast<size_t>(m_town.level(w.id)); i < w.levels.size(); ++i) {
                const WorkshopLevel& l = w.levels[i];
                out.push_back({true, w.id, w.id + " " + std::to_string(i + 1), &l.cost, l.money, static_cast<int>(i) == m_town.level(w.id) && m_town.met(l.needs), 0.0});
            }
        for (const Recipe& r : m_data.recipes)
            if (r.something && !m_life.reached.count(r.id)) out.push_back({false, r.id, r.id, &r.cost, r.money, m_town.knows(r) && m_town.level(r.workshop) >= r.level, 0.0});
        for (Goal& g : out) {
            g.effort = static_cast<double>(std::max<i64>(g.money - m_town.money(), 0));
            for (const Amount& a : *g.cost) {
                // What nobody sells takes luck as well.
                const bool sold = std::any_of(m_data.traders.begin(), m_data.traders.end(), [&](const Trader& t) { return m_town.askPrice(t.id, a.item) > 0; });
                g.effort += std::max(a.count - have(a.item), 0) * m_data.worthOf(a.item) * (sold ? 1.0 : 2.0);
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const Goal& a, const Goal& b) { return a.open != b.open ? a.open : a.effort < b.effort; });
        return out;
    }
    static Counts needs(const std::vector<Goal>& goals, size_t first) {
        Counts n;
        for (size_t i = 0; i < std::min(first, goals.size()); ++i)
            for (const Amount& a : *goals[i].cost) n[a.item] += a.count;
        return n;
    }
    // --- Parts out of other parts: gun barrels from valves, say ---
    const Recipe* conversion(const std::string& item) const { // null: there is none, or not at the levels there are
        const auto r = std::find_if(m_data.recipes.begin(), m_data.recipes.end(), [&](const Recipe& x) {
            const ItemKind k = m_items.find(x.makes.item)->kind;
            return x.makes.item == item && (k == ItemKind::Scrap || k == ItemKind::Part || k == ItemKind::Power || k == ItemKind::Plan) && m_town.knows(x) && m_town.level(x.workshop) >= x.level;
        });
        return r == m_data.recipes.end() ? nullptr : &*r;
    }
    // The same, with what the missing ones of it can be made from.
    Counts withParts(Counts n) const {
        Counts more;
        for (const auto& [item, want] : n)
            if (const int lack = want - have(item); lack > 0)
                if (const Recipe* r = conversion(item))
                    for (const Amount& a : r->cost) more[a.item] += a.count * lack;
        for (const auto& [item, k] : more) n[item] += k;
        return n;
    }
    // One of a part that a near goal lacks, or a drawing when there is still something to learn, out of what no near goal
    // needs itself. The money of the nearest goal stays.
    bool convert() {
        const std::vector<Goal> all = goals();
        Counts wanted = needs(all, kPlanned);
        const Counts kit = kitNeeds(), near = wanted;
        if (toLearn() > 0) wanted["weapon_drawing"] += 1;
        for (const auto& [item, n] : wanted) {
            if (have(item) >= n) continue;
            const Recipe* r = conversion(item);
            if (!r || m_town.money() < r->money + (all.empty() ? 0 : all.front().money)) continue;
            const bool spare = std::all_of(r->cost.begin(), r->cost.end(), [&](const Amount& a) {
                const auto of = [&](const Counts& c) { const auto it = c.find(a.item); return it == c.end() ? 0 : it->second; };
                return have(a.item) - of(near) - of(kit) >= a.count;
            });
            if (!spare || !m_town.build(r->id)) continue;
            m_life.onParts += r->money;
            ++m_life.converted[item];
            return true;
        }
        return false;
    }
    // For a raid's rounds and bandages, and for what was lost and is not replaced yet.
    Counts kitNeeds() const {
        Counts n = {{"bolts", 16}, {"wiring", 3}, {"copper_cable", 4}, {"medicine", 1}};
        for (const Recipe* r : replacements())
            for (const Amount& a : r->cost) n[a.item] += a.count;
        return n;
    }
    bool lost(const Recipe& r) const { return r.something && m_life.reached.count(r.id) > 0 && have(r.makes.item) == 0; }
    std::vector<const Recipe*> guns() const { // to be built, the best first
        std::vector<const Recipe*> out;
        for (const Recipe& r : m_data.recipes)
            if (r.something && m_items.find(r.makes.item)->kind == ItemKind::Gun) out.push_back(&r);
        std::stable_sort(out.begin(), out.end(), [&](const Recipe* a, const Recipe* b) { return m_data.worthOf(a->makes.item) > m_data.worthOf(b->makes.item); });
        return out;
    }
    // The pack decides how much comes home. Then something better than the free pistol: any gun will do.
    std::vector<const Recipe*> replacements() const {
        std::vector<const Recipe*> out;
        if (const Recipe* pack = m_data.recipe("pack"); pack && lost(*pack)) out.push_back(pack);
        const std::vector<const Recipe*> all = guns();
        if (!all.empty() && std::all_of(all.begin(), all.end(), [&](const Recipe* r) { return have(r->makes.item) == 0; }) && lost(*all.back())) out.push_back(all.back());
        return out;
    }

    // What goes into the pack first. Parts that near goals still lack go before all but drawings and
    // light mods.
    std::map<std::string, double> values() const {
        std::map<std::string, double> v;
        for (const auto& [item, worth] : m_data.worth) v[item] = worth;
        const std::vector<Goal> all = goals();
        for (const auto& [item, n] : needs(all, all.size()))
            if (have(item) < n) v[item] *= 2.0;
        for (const std::string& id : m_town.contracts())
            for (const Amount& a : m_data.contract(id)->wants)
                if (have(a.item) < a.count) v[a.item] *= 1.5;
        const auto first = [&](const Counts& wanted, double perKg) {
            for (const auto& [item, n] : wanted)
                if (have(item) < n) v[item] += perKg * static_cast<double>(m_items.find(item)->kg);
        };
        first(kitNeeds(), 100.0);
        first(withParts(needs(all, kPlanned)), 200.0);
        return v;
    }
    void lacking(const Goal& g) {
        for (const Amount& a : *g.cost)
            if (have(a.item) < a.count) ++m_life.lacks[a.item];
        if (m_town.money() < g.money) ++m_life.lacks["money"];
    }

    // --- In town ---
    void shop() {
        m_home.putAway();
        for (bool more = true; more;) {
            more = study();
            more = deliver() || more;
            more = convert() || more;
            sellSpare();
            more = reach() || more;
        }
        m_nearest = goals();
        rebuild();
        while (raise()) {}
    }

    bool study() {
        bool any = false;
        for (const char* drawing : {"weapon_drawing", "workshop_drawing"})
            while (have(drawing) > 0) {
                const std::vector<const Recipe*> could = m_town.teaches(drawing);
                if (could.empty()) break;
                const auto ready = std::find_if(could.begin(), could.end(), [&](const Recipe* r) { return m_town.level(r->workshop) >= r->level; });
                if (!m_town.study(drawing, (ready == could.end() ? could.front() : *ready)->id)) break;
                ++m_life.learned;
                any = true;
            }
        return any;
    }

    // Goods the nearest goals need go to the town only when the pay buys them back.
    bool deliver() {
        bool any = false;
        const Counts keep = needs(goals(), kPlanned);
        for (const std::string& id : std::vector<std::string>(m_town.contracts())) {
            const Contract& c = *m_data.contract(id);
            double cost = 0.0;
            bool there = true;
            std::vector<std::pair<std::string, Amount>> missing;
            for (const Amount& a : c.wants) {
                const auto k = keep.find(a.item);
                const int spare = std::max(have(a.item) - (k == keep.end() ? 0 : k->second), 0);
                cost += std::max(a.count - spare, 0) * m_data.worthOf(a.item);
                if (const int n = a.count - have(a.item); n > 0) {
                    const Trader* t = seller(a.item, n);
                    if (!t) there = false;
                    else missing.push_back({t->id, {a.item, n}});
                }
            }
            if (!there || cost > 0.7 * c.money) continue;
            i64 price = 0;
            for (const auto& [trader, a] : missing) price += static_cast<i64>(m_town.askPrice(trader, a.item)) * a.count;
            if (price > m_town.money()) continue;
            for (const auto& [trader, a] : missing) buy(trader, a.item, a.count, m_life.onParts);
            if (!m_town.deliver(id)) continue;
            m_life.fromContracts += c.money;
            ++m_life.contracts[id];
            any = true;
        }
        return any;
    }

    // What stays at home when the rest is sold: `planned` goals' parts, goods for contracts, and the kit.
    Counts keeps(size_t planned) const {
        Counts keep = withParts(needs(goals(), planned));
        for (const Contract& c : m_data.contracts)
            if (m_town.met(c.needs) && !(c.once && m_life.contracts.count(c.id)))
                for (const Amount& a : c.wants)
                    if (const ItemDef* d = m_items.find(a.item); d && d->kind == ItemKind::Goods) keep[a.item] = std::max(keep[a.item], a.count);
        for (const std::string& id : m_town.contracts())
            for (const Amount& a : m_data.contract(id)->wants) keep[a.item] = std::max(keep[a.item], a.count);
        for (const auto& [item, n] : kitNeeds()) keep[item] += n;
        keep["bandage"] = 5;
        for (const ItemDef& d : m_items.items)
            if (d.kind == ItemKind::Gun || d.kind == ItemKind::Pack || d.kind == ItemKind::Wear || d.kind == ItemKind::Tool) keep[d.id] += 1;
        return keep;
    }
    void sell(const Counts& keep, double least, i64 enough) {
        for (const auto& [item, worth] : m_data.worth) {
            const auto k = keep.find(item);
            const int stay = k == keep.end() ? 0 : k->second;
            while (have(item) > stay && m_home.count(item) > 0 && m_town.money() < enough) {
                const Trader* best = nullptr;
                for (const Trader& t : m_data.traders)
                    if (m_town.payPrice(t.id, item) > (best ? m_town.payPrice(best->id, item) : 0)) best = &t;
                if (!best || m_town.payPrice(best->id, item) < least * m_data.rules.pay * worth - 1.0) break;
                m_life.sold[kindKey(m_items.find(item)->kind)] += m_town.sell(best->id, item, 1).money;
            }
        }
    }
    void sellSpare() {
        const std::vector<Goal> all = goals();
        sell(keeps(all.size()), kPatient, kNever);
        // When only money is missing, what later goals need goes too.
        if (!all.empty() && all.front().open && std::all_of(all.front().cost->begin(), all.front().cost->end(), [&](const Amount& a) { return have(a.item) >= a.count; }))
            sell(keeps(kPlanned), 0.0, all.front().money);
    }

    const Trader* seller(const std::string& item, int n) const { // who has that many now
        const auto t = std::find_if(m_data.traders.begin(), m_data.traders.end(), [&](const Trader& x) { return m_town.stock(x.id, item) >= n; });
        return t == m_data.traders.end() ? nullptr : &*t;
    }
    Deal buy(const std::string& trader, const std::string& item, int n, i64& purse) {
        const Deal d = m_town.buy(trader, item, n);
        purse += d.money;
        return d;
    }
    // The nearest goal that can be had now. Buys the parts that traders have, and keeps the money for the goal itself
    // and for a nearer one that lacks nothing else.
    bool reach() {
        i64 saved = 0;
        for (const Goal& g : goals()) {
            if (!g.open) break;
            bool parts = true;
            for (const Amount& a : *g.cost) {
                for (const Trader& t : m_data.traders) {
                    const int price = m_town.askPrice(t.id, a.item);
                    const int n = std::min(a.count - have(a.item), m_town.stock(t.id, a.item));
                    if (price <= 0 || n <= 0) continue;
                    if (const i64 can = (m_town.money() - saved - g.money) / price; can > 0) buy(t.id, a.item, static_cast<int>(std::min<i64>(n, can)), m_life.onParts);
                }
                parts = parts && have(a.item) >= a.count;
            }
            if (m_town.money() - g.money >= saved && (g.level ? m_town.upgrade(g.id) : m_town.build(g.id))) {
                m_life.onGoals += g.money;
                m_life.reached.emplace(g.name, m_town.raids());
                return true;
            }
            if (parts) saved += g.money;
        }
        return false;
    }

    // The upgrade table, then one level more for the best gun: a little at a time, beside the goals.
    bool raise() {
        const GunLevels& levels = m_data.gunLevels;
        if (!levels.ready()) return false;
        if (!m_town.hasTable()) {
            if (!paid(levels.table.parts, levels.table.money, 1.0 / 3.0) || !m_town.buyTable()) return false;
            m_life.onLevels += levels.table.money;
            m_life.table = m_town.raids();
            return true;
        }
        int best = -1;
        for (int i = 0; i < static_cast<int>(m_home.storage.slots.size()); ++i)
            if (const Stack& s = m_home.storage.slots[static_cast<size_t>(i)]; weaponOf(s.item) >= 0) {
                const Stack* b = best < 0 ? nullptr : &m_home.storage.slots[static_cast<size_t>(best)];
                if (!b || std::pair(m_data.worthOf(s.item), s.level) > std::pair(m_data.worthOf(b->item), b->level)) best = i;
            }
        if (best < 0) return false;
        const Stack gun = m_home.storage.slots[static_cast<size_t>(best)];
        if (gun.level >= kMostLevel || m_town.level(kGunBench) < levels.step(gun.level + 1).bench) return false;
        const GunLevels::Cost& c = levels.cost(weaponOf(gun.item), gun.level + 1);
        if (!paid(c.parts, c.money, 1.0 / 3.0) || !m_town.raise(m_home.storage.slots[static_cast<size_t>(best)])) return false;
        m_life.onLevels += c.money;
        ++m_life.raised;
        m_life.best = std::max(m_life.best, gun.level + 1);
        return true;
    }

    // --- Getting ready ---
    // Makes what a raid used up or lost.
    bool replace(const Recipe& r, double share = 0.0) {
        if (!paid(r.cost, r.money, share) || !m_town.build(r.id)) return false;
        m_life.onUpkeep += r.money;
        return true;
    }
    // Everything for it is there, with parts bought where they are missing. The nearest goal keeps its parts, and its
    // money too unless this costs at most `share` of the purse.
    bool paid(const Bill& cost, i64 money, double share) {
        const Counts keep = needs(m_nearest, 1);
        std::vector<std::pair<std::string, Amount>> missing;
        i64 price = money;
        for (const Amount& a : cost) {
            const auto k = keep.find(a.item);
            const int n = a.count - std::max(have(a.item) - (k == keep.end() ? 0 : k->second), 0);
            if (n <= 0) continue;
            const Trader* t = seller(a.item, n);
            if (!t) return false;
            price += static_cast<i64>(m_town.askPrice(t->id, a.item)) * n;
            missing.push_back({t->id, {a.item, n}});
        }
        const i64 saved = m_nearest.empty() ? 0 : m_nearest.front().money;
        if (price > m_town.money() || (m_town.money() - price < saved && static_cast<double>(price) > share * static_cast<double>(m_town.money()))) return false;
        for (const auto& [trader, a] : missing) buy(trader, a.item, a.count, m_life.onUpkeep);
        return true;
    }
    void rebuild() {
        if (const Recipe* pack = m_data.recipe("pack"); pack && lost(*pack)) replace(*pack, 1.0);
        const std::vector<const Recipe*> all = guns();
        if (std::none_of(all.begin(), all.end(), [&](const Recipe* r) { return have(r->makes.item) > 0; }))
            for (const Recipe* r : all)
                if (lost(*r) && replace(*r, 1.0 / 3.0)) break;
        for (const Recipe& r : m_data.recipes)
            if (lost(r) && m_items.find(r.makes.item)->kind != ItemKind::Gun) replace(r);
    }
    void stockUp(const std::string& item, int want) {
        for (const Recipe& r : m_data.recipes)
            while (r.makes.item == item && have(item) < want && replace(r)) {}
        for (const Trader& t : m_data.traders) {
            const int price = m_town.askPrice(t.id, item);
            const int n = std::min(want - have(item), m_town.stock(t.id, item));
            if (n <= 0 || price <= 0) continue;
            const i64 saved = m_nearest.empty() ? 0 : m_nearest.front().money;
            if (const i64 can = std::max(m_town.money() - saved, m_town.money() / 4) / price; can > 0) buy(t.id, item, static_cast<int>(std::min<i64>(n, can)), m_life.onUpkeep);
        }
    }
    void pack(const std::string& item, int n) {
        for (int i = 0; n > 0 && i < static_cast<int>(m_home.storage.slots.size()); ++i)
            if (m_home.storage.slots[static_cast<size_t>(i)].item == item) n -= m_home.send({Where::Storage, i}, n);
    }
    void getReady() {
        m_home.putAway();
        m_nearest = goals();
        const ItemDef *gun = nullptr, *rounds = nullptr;
        for (const ItemDef& d : m_items.items) {
            if (d.kind != ItemKind::Gun || have(d.id) == 0 || (gun && m_data.worthOf(gun->id) >= m_data.worthOf(d.id))) continue;
            const ItemDef* r = m_items.ammoFor(d.id);
            if (!r) continue;
            stockUp(r->id, r->stack);
            if (have(r->id) * 2 >= r->stack) gun = &d, rounds = r;
        }
        stockUp("bandage", 2);
        // Without a pack of one's own the free one is the only one there is.
        if (!gun || (have("pack") == 0 && have("big_pack") == 0)) m_home.freeKit();
        for (const char* wear : {"big_pack", "pack", "vest_75", "vest_50", "quiet_boots", "line_gun"})
            if (have(wear) > 0 && !(std::string(wear) == "vest_50" && have("vest_75") > 0) && !(std::string(wear) == "pack" && have("big_pack") > 0)) pack(wear, 1);
        if (gun) {
            ++m_life.ownGun;
            pack(gun->id, 1);
            pack(rounds->id, rounds->stack);
        } else {
            stockUp("bodkin_round", 24);
            pack("bodkin_round", 36);
        }
        pack("bandage", 2);
    }

    const LootData& m_items;
    const TownData& m_data;
    const Raider& m_raider;
    u64 m_seed;
    Home m_home;
    HomeHoldings m_holdings;
    Town m_town;
    std::vector<Goal> m_nearest;
    std::map<std::string, int> m_coreless; // bad luck with cores, as the game counts it
    Life m_life;
};

// --- The report --------------------------------------------------------------------------------

template <typename T> T at(std::vector<T> v, double share) {
    if (v.empty()) return T{};
    std::sort(v.begin(), v.end());
    return v[std::min(static_cast<size_t>(share * static_cast<double>(v.size())), v.size() - 1)];
}
std::string raidText(int raid, int raids) { return raid == kNever ? ">" + std::to_string(raids) : std::to_string(raid); }
int longestWithout(const std::vector<int>& fresh, int last) {
    int longest = 0, run = 0;
    for (int i = 0; i < std::min(last, static_cast<int>(fresh.size())); ++i) {
        run = fresh[static_cast<size_t>(i)] > 0 ? 0 : run + 1;
        longest = std::max(longest, run);
    }
    return longest;
}
template <typename M> auto ranked(const M& m) {
    std::vector<std::pair<std::string, typename M::mapped_type>> v(m.begin(), m.end());
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return v;
}
void wrapped(const std::string& head, const std::vector<std::string>& parts) {
    std::string line = "  " + head;
    for (const std::string& p : parts) {
        if (line.size() + p.size() > 116) {
            std::printf("%s\n", line.c_str());
            line = "      ";
        }
        line += "  " + p;
    }
    std::printf("%s\n", line.c_str());
}
std::string number(const char* format, double v) {
    char text[32];
    std::snprintf(text, sizeof text, format, v);
    return text;
}

void report(const Kind& kind, const std::vector<Life>& lives, const TownData& data, int raids) {
    const double n = static_cast<double>(lives.size());
    const int story = std::min(kStory, raids);
    const auto sum = [&](auto&& of) {
        double s = 0.0;
        for (const Life& l : lives) s += static_cast<double>(of(l));
        return s;
    };
    const auto spread = [&](auto&& of) {
        std::vector<int> v;
        for (const Life& l : lives) v.push_back(static_cast<int>(of(l)));
        return v;
    };
    const auto within = [&](int from, int to) {
        return sum([&](const Life& l) {
            int s = 0;
            for (int i = from; i <= to; ++i) s += l.fresh[static_cast<size_t>(i - 1)];
            return s;
        }) / n;
    };
    const auto windows = [&](int from, int to) { // each raid with the one before it
        int with = 0, all = 0;
        for (const Life& l : lives)
            for (int i = std::max(from, 2); i <= to; ++i) ++all, with += l.fresh[static_cast<size_t>(i - 1)] + l.fresh[static_cast<size_t>(i - 2)] > 0 ? 1 : 0;
        return all > 0 ? 100.0 * with / all : 0.0;
    };

    std::printf("\n%s RAIDER: comes home %.0f%%, opens %d cases, fires %d rounds\n", kind.name.c_str(), 100.0 * kind.raider.comesHome, kind.raider.cases, kind.raider.rounds);
    std::vector<std::string> per, share;
    for (const auto& [from, to] : {std::pair{1, 10}, {11, 20}, {21, 40}, {41, kStory}})
        if (to <= raids) {
            const std::string name = std::to_string(from) + "-" + std::to_string(to) + ": ";
            per.push_back(name + number("%.2f", 2.0 * within(from, to) / (to - from + 1)));
            share.push_back(name + number("%.0f%%", windows(from, to)));
        }
    per.push_back("1-" + std::to_string(story) + ": " + number("%.2f", 2.0 * within(1, story) / story));
    share.push_back("1-" + std::to_string(story) + ": " + number("%.0f%%", windows(1, story)));
    wrapped("new things per two raids      ", per);
    wrapped("two raids with something new  ", share);
    std::vector<std::string> dry;
    for (const int last : {50, story})
        if (last <= story) {
            const auto longest = [&](const Life& l) { return longestWithout(l.fresh, last); };
            dry.push_back("1-" + std::to_string(last) + ": " + std::to_string(at(spread(longest), 0.5)) + " (average " + number("%.1f", sum(longest) / n) + ", worst tenth " + std::to_string(at(spread(longest), 0.9)) + ")");
        }
    wrapped("longest run without (median)  ", dry);
    std::vector<std::string> purse;
    for (const int r : {5, 10, 20, 40, kStory})
        if (r <= raids) purse.push_back("raid " + std::to_string(r) + ": " + std::to_string(at(spread([&](const Life& l) { return l.money[static_cast<size_t>(r - 1)]; }), 0.5)));
    wrapped("money (median)                ", purse);

    const auto reached = [&](const std::string& what) {
        return raidText(at(spread([&](const Life& l) { const auto it = l.reached.find(what); return it == l.reached.end() ? kNever : it->second; }), 0.5), raids);
    };
    std::vector<std::string> levels, builds;
    for (const Workshop& w : data.workshops) {
        std::string s = w.id + ":";
        for (int i = w.start; i < static_cast<int>(w.levels.size()); ++i) s += (i > w.start ? " / " : " ") + reached(w.id + " " + std::to_string(i + 1));
        levels.push_back(s + (w.start > 0 ? " (from level 2)" : ""));
    }
    for (const Recipe& r : data.recipes)
        if (r.something) builds.push_back(r.id + ": " + reached(r.id));
    wrapped("raid of each level (median)   ", levels);
    wrapped("raid of each first (median)   ", builds);
    std::printf("  all levels and builds done    median raid %s, first tenth %s   with all drawings too: median raid %s, first tenth %s\n",
                raidText(at(spread([](const Life& l) { return l.bought; }), 0.5), raids).c_str(), raidText(at(spread([](const Life& l) { return l.bought; }), 0.1), raids).c_str(),
                raidText(at(spread([](const Life& l) { return l.finished; }), 0.5), raids).c_str(), raidText(at(spread([](const Life& l) { return l.finished; }), 0.1), raids).c_str());

    Counts lacks, contracts, converted;
    std::map<std::string, i64> sold;
    for (const Life& l : lives) {
        for (const auto& [item, c] : l.lacks) lacks[item] += c;
        for (const auto& [id, c] : l.contracts) contracts[id] += c;
        for (const auto& [item, c] : l.converted) converted[item] += c;
        for (const auto& [k, c] : l.sold) sold[k] += c;
    }
    double dryRaids = 0.0;
    for (const Life& l : lives)
        for (size_t i = 0; i < l.fresh.size(); ++i) dryRaids += l.fresh[i] == 0 && static_cast<int>(i) + 1 < l.bought ? 1.0 : 0.0;
    std::vector<std::string> text;
    for (const auto& [item, c] : ranked(lacks))
        if (text.size() < 10) text.push_back(item + " " + number("%.0f%%", 100.0 * c / std::max(dryRaids, 1.0)));
    wrapped("the nearest goal lacked       ", text);
    text.clear();
    for (const Contract& c : data.contracts) text.push_back(c.id + " " + number("%.1f", contracts[c.id] / n));
    wrapped("contracts done, each raider   ", text);
    text.clear();
    for (const auto& [item, c] : ranked(converted)) text.push_back(item + " " + number("%.1f", c / n));
    if (!text.empty()) wrapped("made of other parts, each     ", text);
    const double fromSales = sum([](const Life& l) { i64 s = 0; for (const auto& [k, c] : l.sold) s += c; return s; }), fromContracts = sum([](const Life& l) { return l.fromContracts; });
    const double income = std::max(fromSales + fromContracts, 1.0);
    text.clear();
    for (const auto& [k, c] : ranked(sold)) text.push_back(k + " " + number("%.0f%%", 100.0 * static_cast<double>(c) / income));
    std::printf("  income per raid               %.0f: %.0f%% from selling, %.0f%% from contracts\n", income / n / raids, 100.0 * fromSales / income, 100.0 * fromContracts / income);
    wrapped("  of it from                  ", text);
    std::printf("  spent per raid                %.0f on levels and firsts, %.0f on parts for them and for contracts, %.0f on rounds, bandages and replacements\n",
                sum([](const Life& l) { return l.onGoals; }) / n / raids, sum([](const Life& l) { return l.onParts; }) / n / raids, sum([](const Life& l) { return l.onUpkeep; }) / n / raids);
    std::printf("  came home %.0f%%, took an own gun %.0f%%, drawings learned %.1f\n", 100.0 * sum([](const Life& l) { return l.home; }) / n / raids,
                100.0 * sum([](const Life& l) { return l.ownGun; }) / n / raids, sum([](const Life& l) { return l.learned; }) / n);
    if (data.gunLevels.ready())
        std::printf("  upgrade table (median)        raid %s; %.1f levels paid for, %.0f money per raid; highest of a gun (median) %s\n", raidText(at(spread([](const Life& l) { return l.table; }), 0.5), raids).c_str(),
                    sum([](const Life& l) { return l.raised; }) / n, sum([](const Life& l) { return l.onLevels; }) / n / raids, levelName(at(spread([](const Life& l) { return l.best; }), 0.5)));
}

std::string text(const std::string& path) {
    std::ifstream in(path);
    if (!in.good()) throw std::runtime_error("can't read " + path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

int run(int argc, char** argv) {
    int seeds = 200, raids = 80, threads = static_cast<int>(std::max(std::thread::hardware_concurrency(), 1u));
    std::string only, dir = WL_DATA_DIR;
    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (i + 1 >= argc) throw std::runtime_error(key + " needs a value after it");
        const std::string value = argv[++i];
        if (key == "--raider") only = value;
        else if (key == "--data") dir = value;
        else {
            int* n = key == "--seeds" ? &seeds : key == "--raids" ? &raids : key == "--threads" ? &threads : nullptr;
            if (!n) throw std::runtime_error("unknown option " + key);
            *n = std::atoi(value.c_str());
            if (*n < 1 || *n > 100000) throw std::runtime_error(key + " has to lie between 1 and 100000");
        }
    }

    LootData items;
    TownData data;
    std::string error;
    if (!items.parseItems(text(dir + "/items.json"), &error) || !items.parseLoot(text(dir + "/loot.json"), &error) ||
        !data.parse(text(dir + "/market.json"), text(dir + "/workshop.json"), items, &error))
        throw std::runtime_error(error);
    // Older data has none: then nobody raises a gun.
    if (std::ifstream(dir + "/gun_levels.json").good() && !data.parseLevels(text(dir + "/gun_levels.json"), items, &error)) throw std::runtime_error(error);

    std::vector<Kind> kinds = raiders();
    if (!only.empty()) std::erase_if(kinds, [&](const Kind& k) { return k.name != only; });
    if (kinds.empty()) throw std::runtime_error("no raider is called " + only + ": slow, usual or good");

    int levels = 0, drawings = 0, builds = 0;
    for (const Workshop& w : data.workshops) levels += static_cast<int>(w.levels.size()) - w.start;
    for (const Recipe& r : data.recipes) drawings += r.drawing.empty() || !r.with.empty() ? 0 : 1, builds += r.something ? 1 : 0;
    const int all = levels + drawings + builds;
    std::printf("MARKET SIMULATION: %d raiders of each kind, %d raids each\n", seeds, raids);
    std::printf("There are %d new things: %d workshop levels, %d drawings to learn, %d first builds. Over the story's %d raids that is %.2f\n", all, levels, drawings, builds, kStory, 2.0 * all / kStory);
    std::printf("for every two raids; the design asks for 1. Ledger pages are something new as well, but they are not placed in the\n"
                "world yet, so they are not counted. Raids are pretend raids: how much a raider gets done is a guess.\n"
                "The raider goes for the nearest new thing first, replaces a lost pack and gun, and sells all gun mods.\n"
                "With what is left it buys the upgrade table and raises its best gun.\n");

    // The physics starts with the first body in any world and stops with the last. One that stays keeps that from
    // happening in every raid, which is slow, and in several threads at once, which crashes.
    World world;
    PhysicsWorld physics{world};
    const Entity body = world.create();
    world.add<RigidBody>(body, RigidBody::fixed(kLayerWorld));
    world.add<CollisionShape>(body, CollisionShape::box(vec3(1.0f)));
    physics.sync();
    std::vector<std::vector<Life>> lives(kinds.size(), std::vector<Life>(static_cast<size_t>(seeds)));
    std::atomic<size_t> next{0};
    std::atomic<bool> failed{false};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (size_t job; (job = next++) < kinds.size() * static_cast<size_t>(seeds) && !failed;) {
                const size_t kind = job % kinds.size(), seed = job / kinds.size();
                try {
                    lives[kind][seed] = Player(items, data, kinds[kind].raider, seed + 1).play(raids);
                } catch (const std::exception& e) {
                    if (!failed.exchange(true)) std::fprintf(stderr, "%s raider, seed %zu: %s\n", kinds[kind].name.c_str(), seed + 1, e.what());
                }
            }
        });
    for (std::thread& t : pool) t.join();
    if (failed) return 1;
    for (size_t i = 0; i < kinds.size(); ++i) report(kinds[i], lives[i], data, raids);
    return 0;
}

} // namespace wl

int main(int argc, char** argv) {
    try {
        return wl::run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "wrackline_market_sim: %s\n", e.what());
        return 2;
    }
}
