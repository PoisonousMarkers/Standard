#include "Town.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr i64 kRichest = 1'000'000'000;
constexpr double kHair = 1.0e-6; // 0.7 of 10 is a little under 7 in floats
const std::string kNothing;

int find(const std::map<std::string, std::map<std::string, int>>& all, const std::string& trader, const std::string& item) {
    const auto t = all.find(trader);
    if (t == all.end()) return 0;
    const auto i = t->second.find(item);
    return i == t->second.end() ? 0 : i->second;
}
} // namespace

// --- The storage -------------------------------------------------------------------------------

bool HomeHoldings::swap(const Bill& out, int times, const std::string& item, int count, bool really) {
    // Without a limit there is always room, and asking costs nothing.
    if (!really && m_home.room(item, count) >= count) return std::all_of(out.begin(), out.end(), [&](const Amount& a) { return m_home.count(a.item) >= a.count * times; });
    const Store before = m_home.storage;
    bool ok = true;
    for (const Amount& a : out) ok = ok && m_home.take(a.item, a.count * times);
    ok = ok && m_home.room(item, count) >= count && m_home.add(item, count) == count;
    if (!ok || !really) m_home.storage = before;
    return ok;
}

void HomeHoldings::giveBack(const std::string& item, int count) {
    const ItemDef* d = m_home.data().find(item);
    for (; d && count > 0; count -= d->stack) {
        Stack s;
        s.item = item;
        s.count = std::min(count, d->stack);
        m_home.giveBack(std::move(s));
    }
}

bool HomeHoldings::setLevel(const std::string& gun, int level) {
    for (Stack& s : m_home.storage.slots)
        if (s.item == gun && s.count == 1 && s.plain()) return s.level = level, true;
    return false;
}

// --- Beginning, and coming home ----------------------------------------------------------------

void Town::start(u64 seed) {
    m_seed = seed;
    m_raids = m_morale = m_contractsDone = 0;
    m_money = m_data.rules.startMoney;
    m_stock.clear();
    m_sold.clear();
    m_contracts.clear();
    m_done.clear();
    m_levels.clear();
    m_learned.clear();
    m_built.clear();
    m_table = false;
    m_pages = 0;
    m_lost.clear();
    news.clear();
    for (const Workshop& w : m_data.workshops) m_levels[w.id] = w.start;
    restock();
    openContracts();
}

void Town::fit() {
    for (auto* counts : {&m_stock, &m_sold}) {
        std::erase_if(*counts, [&](const auto& t) { return !m_data.trader(t.first); });
        for (auto& [trader, of] : *counts) std::erase_if(of, [&](const auto& i) { return !m_items.find(i.first) || i.second <= 0; });
    }
    for (auto& [trader, of] : m_stock) {
        const Trader& t = *m_data.trader(trader);
        std::erase_if(of, [&](const auto& i) { return std::none_of(t.sells.begin(), t.sells.end(), [&](const Offer& o) { return o.item == i.first; }); });
    }
    std::erase_if(m_levels, [&](const auto& l) { return !m_data.workshop(l.first); });
    for (const Workshop& w : m_data.workshops) {
        int& level = m_levels.try_emplace(w.id, w.start).first->second;
        level = std::clamp(level, w.start, static_cast<int>(w.levels.size()));
    }
    for (auto* ids : {&m_learned, &m_built}) std::erase_if(*ids, [&](const std::string& id) { return !m_data.recipe(id); });
    std::erase_if(m_done, [&](const std::string& id) { return !m_data.contract(id); });
    std::erase_if(m_lost, [&](const auto& l) { return !m_items.find(l.first) || weaponOf(l.first) < 0 || l.second.empty(); });
    // Others for those that are gone, but none before the next raid for those that are done.
    const size_t before = ordinary();
    std::erase_if(m_contracts, [&](const std::string& id) { return !m_data.contract(id) || m_done.count(id); });
    openContracts(before - ordinary());
}

void Town::raidOver() {
    ++m_raids;
    for (auto& [trader, of] : m_sold) {
        for (auto& [item, n] : of) {
            const ItemDef* d = m_items.find(item);
            n -= static_cast<int>(std::ceil(m_data.rules.forgetPerRaid * (d ? d->stack : 1) - kHair));
        }
        std::erase_if(of, [](const auto& i) { return i.second <= 0; });
    }
    restock();
    openContracts();
}

void Town::restock() {
    m_stock.clear();
    for (const Trader& t : m_data.traders)
        for (const Offer& o : t.sells) {
            // A stream for each, so a new entry in the file doesn't change all the others.
            Dice dice(m_seed, "stock " + std::to_string(m_raids) + " " + t.id + " " + o.item);
            const bool there = dice.share() < o.chance;
            const int n = dice.between(o.least, o.most);
            if (there && n > 0 && met(o.needs)) m_stock[t.id][o.item] = n;
        }
}

int Town::act() const {
    int act = 1;
    for (const std::string& id : m_done)
        if (const Contract* c = m_data.contract(id)) act = std::max(act, c->opens);
    return act;
}

void Town::tell(int pages) {
    m_pages = pages;
    openStory();
}

// First among the contracts, so nobody has to look for it.
void Town::openStory() {
    for (const Contract& c : m_data.contracts)
        if (c.story && !m_done.count(c.id) && met(c.needs) && std::find(m_contracts.begin(), m_contracts.end(), c.id) == m_contracts.end()) m_contracts.insert(m_contracts.begin(), c.id);
}

size_t Town::ordinary() const {
    return static_cast<size_t>(std::count_if(m_contracts.begin(), m_contracts.end(), [&](const std::string& id) { const Contract* c = m_data.contract(id); return !c || !c->story; }));
}

void Town::openContracts(size_t atMost) {
    openStory();
    const size_t most = std::min(static_cast<size_t>(m_data.rules.contractsOpen), ordinary() + atMost);
    Dice dice(m_seed, "contracts " + std::to_string(m_raids));
    while (ordinary() < most) {
        std::vector<const Contract*> could;
        for (const Contract& c : m_data.contracts)
            if (!c.story && !m_done.count(c.id) && met(c.needs) && std::find(m_contracts.begin(), m_contracts.end(), c.id) == m_contracts.end()) could.push_back(&c);
        if (could.empty()) return;
        m_contracts.push_back(could[static_cast<size_t>(dice.between(0, static_cast<int>(could.size()) - 1))]->id);
    }
}

Can Town::met(const Needs& n) const {
    for (const auto& [id, want] : n.workshops)
        if (level(id) < want) {
            const Workshop* w = m_data.workshop(id);
            return {"Needs " + (w ? w->name : id) + " level " + std::to_string(want)};
        }
    if (m_morale < n.morale) {
        std::string name = std::to_string(n.morale);
        for (const MoraleStep& s : m_data.morale)
            if (s.at == n.morale) name = "\"" + s.name + "\"";
        return {"Needs town morale " + name};
    }
    if (act() < n.act || m_pages < n.pages) return {"Needs more pages of the register"};
    if (m_raids < n.raids) return {"Comes after " + std::to_string(n.raids) + (n.raids == 1 ? " raid" : " raids")};
    return {};
}

// --- Money and trade ---------------------------------------------------------------------------

void Town::earn(i64 amount) { m_money = std::clamp<i64>(m_money + std::clamp<i64>(amount, -kRichest, kRichest), 0, kRichest); }

std::string Town::coins(i64 amount) const { return std::to_string(amount) + " " + (amount == 1 ? m_data.rules.coin : m_data.rules.coins); }

int Town::stock(const std::string& trader, const std::string& item) const { return find(m_stock, trader, item); }

int Town::askPrice(const std::string& trader, const std::string& item) const {
    const Trader* t = m_data.trader(trader);
    if (!t) return 0;
    for (const Offer& o : t->sells)
        if (o.item == item) return o.price > 0 ? o.price : std::max(static_cast<int>(std::ceil(static_cast<double>(m_data.worthOf(item)) * m_data.rules.ask - kHair)), 1);
    return 0;
}

int Town::payFor(const std::string& item, int soldBefore) const {
    const ItemDef* d = m_items.find(item);
    const MarketRules& r = m_data.rules;
    double share = r.pay;
    if (r.pricesFall && d) share *= std::max(1.0 - static_cast<double>(r.fallPerStack) * soldBefore / d->stack, static_cast<double>(r.payLeast));
    // Rounded down, and what traders ask is rounded up: never a coin from nothing. What was worth a coin at first
    // stays worth one, so ten bolts can be sold like one.
    const auto coins = [&](double part) { return static_cast<int>(std::floor(m_data.worthOf(item) * part + kHair)); };
    return std::max(coins(share), std::min(coins(r.pay), 1));
}

int Town::payPrice(const std::string& trader, const std::string& item) const {
    const Trader* t = m_data.trader(trader);
    const ItemDef* d = m_items.find(item);
    return t && d && m_data.buys(*t, *d) ? payFor(item, find(m_sold, trader, item)) : 0;
}

Deal Town::quoteBuy(const std::string& trader, const std::string& item, int count) const {
    const int price = askPrice(trader, item);
    if (price <= 0) return {0, 0, "Not sold here"};
    if (count <= 0) return {};
    Deal d{count, 0, {}};
    const auto limit = [&](i64 most, const char* why) {
        if (most < d.count) d.count = static_cast<int>(std::max<i64>(most, 0)), d.why = why;
    };
    const int there = stock(trader, item);
    limit(there, there > 0 ? "There are no more of them" : "Sold out until after the next raid");
    limit(m_money / price, "You don't have the money");
    if (d.count > 0) limit(m_holdings.room(item, d.count), "There is no room for it in your storage");
    d.money = static_cast<i64>(d.count) * price;
    return d;
}

Deal Town::quoteSell(const std::string& trader, const std::string& item, int count) const {
    if (payPrice(trader, item) <= 0) return {0, 0, "Not bought here"};
    if (count <= 0) return {};
    const int have = m_holdings.count(item);
    Deal d{std::min(count, have), 0, {}};
    if (have < count) d.why = have > 0 ? "You have no more of them" : "You have none";
    const int before = find(m_sold, trader, item);
    for (int i = 0; i < d.count; ++i) d.money += payFor(item, before + i);
    if (m_money + d.money > kRichest) return {0, 0, "Your purse is full"};
    return d;
}

Deal Town::buy(const std::string& trader, const std::string& item, int count) {
    Deal d = quoteBuy(trader, item, count);
    if (!d) return d;
    const int n = m_holdings.add(item, d.count);
    if (n < d.count) d = {n, static_cast<i64>(n) * askPrice(trader, item), "There is no room for it in your storage"};
    m_money -= d.money;
    m_stock[trader][item] -= n;
    return d;
}

Deal Town::sell(const std::string& trader, const std::string& item, int count) {
    const Deal d = quoteSell(trader, item, count);
    if (!d) return d;
    if (!m_holdings.take(item, d.count)) return {0, 0, "You have no more of them"};
    m_money += d.money;
    m_sold[trader][item] += d.count;
    return d;
}

Exchange Town::quote(const std::string& trader, const Counter& on) const {
    Exchange e;
    if (on.empty()) return {0, 0, "There is nothing on the counter"};
    const auto no = [&](const std::string& why) {
        if (e.why.empty()) e.why = why;
    };
    const auto name = [&](const std::string& item) {
        const ItemDef* d = m_items.find(item);
        return d ? d->name : item;
    };
    for (const auto& [item, n] : on.give) {
        if (n <= 0) continue;
        if (payPrice(trader, item) <= 0) no(name(item) + " is not bought here");
        else if (m_holdings.count(item) < n) no("You have no more " + name(item));
        const int before = find(m_sold, trader, item);
        for (int i = 0; i < n; ++i) e.worth += payFor(item, before + i);
    }
    for (const auto& [item, n] : on.take) {
        if (n <= 0) continue;
        const int price = askPrice(trader, item);
        if (price <= 0 || stock(trader, item) < n) no("There is no more " + name(item));
        e.price += static_cast<i64>(price) * n;
    }
    if (m_money + e.balance() < 0) no("You need " + coins(-(m_money + e.balance())) + " more");
    if (m_money + e.balance() > kRichest) no("Your purse is full");
    // One by one: that all of it fits together shows when it is made.
    if (e.why.empty()) {
        Bill out;
        for (const auto& [item, n] : on.give)
            if (n > 0) out.push_back({item, n});
        for (const auto& [item, n] : on.take)
            if (n > 0 && !m_holdings.swap(out, 1, item, n, false)) no("There is no room for it in your storage");
    }
    return e;
}

Exchange Town::exchange(const std::string& trader, const Counter& on) {
    Exchange e = quote(trader, on);
    if (!e) return e;
    // Yours go first and make room. If the rest has none after that, all of it goes back.
    std::vector<std::pair<std::string, int>> gone, came;
    const auto back = [&](const std::string& why) {
        for (const auto& [item, n] : came) m_holdings.take(item, n);
        for (const auto& [item, n] : gone) m_holdings.giveBack(item, n);
        e.why = why;
        return e;
    };
    for (const auto& [item, n] : on.give) {
        if (n <= 0) continue;
        if (!m_holdings.take(item, n)) return back("You have no more of them");
        gone.emplace_back(item, n);
    }
    for (const auto& [item, n] : on.take) {
        if (n <= 0) continue;
        if (m_holdings.room(item, n) < n) return back("There is no room for it in your storage");
        const int in = m_holdings.add(item, n);
        came.emplace_back(item, in);
        if (in < n) return back("There is no room for it in your storage");
    }
    for (const auto& [item, n] : gone) m_sold[trader][item] += n;
    for (const auto& [item, n] : came) m_stock[trader][item] -= n;
    m_money += e.balance();
    return e;
}

// --- Bills -------------------------------------------------------------------------------------

Can Town::affords(const Bill& bill, i64 money, int times) const {
    for (const Amount& a : bill) {
        const i64 want = static_cast<i64>(a.count) * times, have = m_holdings.count(a.item);
        if (have < want) {
            const ItemDef* d = m_items.find(a.item);
            return {"Needs " + std::to_string(want - have) + " more " + (d ? d->name : a.item)};
        }
    }
    if (m_money < money * times) return {"Needs " + coins(money * times - m_money) + " more"};
    return {};
}

void Town::spend(const Bill& bill, i64 money, int times) {
    for (const Amount& a : bill)
        if (!m_holdings.take(a.item, a.count * times)) throw std::logic_error("the storage did not give what it said it had");
    m_money -= money * times;
}

// --- Contracts and morale ----------------------------------------------------------------------

Can Town::canDeliver(const std::string& contract) const {
    const Contract* c = m_data.contract(contract);
    if (!c || std::find(m_contracts.begin(), m_contracts.end(), contract) == m_contracts.end()) return {"This contract is not open"};
    return affords(c->wants, 0, 1);
}

Can Town::deliver(const std::string& contract) {
    if (const Can can = canDeliver(contract); !can) return can;
    const Contract& c = *m_data.contract(contract);
    spend(c.wants, 0, 1);
    // What it gives goes in even when the storage is full: it is not a thing to turn down.
    for (const Amount& a : c.gives) m_holdings.giveBack(a.item, a.count);
    earn(c.money);
    std::erase(m_contracts, c.id); // another one comes up after the next raid
    if (c.once) m_done.insert(c.id);
    ++m_contractsDone;
    news.push_back({TownNews::Type::Contract, "Done: " + c.name});
    addMorale(c.morale);
    return {};
}

const std::string& Town::moraleName() const {
    const std::string* name = &kNothing;
    for (const MoraleStep& s : m_data.morale)
        if (m_morale >= s.at) name = &s.name;
    return *name;
}

void Town::addMorale(int n) {
    const std::string before = moraleName();
    m_morale = static_cast<int>(std::clamp<i64>(static_cast<i64>(m_morale) + n, 0, kRichest));
    if (moraleName() != before) news.push_back({TownNews::Type::Morale, "Town morale is now \"" + moraleName() + "\""});
}

// --- Workshops ---------------------------------------------------------------------------------

int Town::level(const std::string& workshop) const {
    const auto it = m_levels.find(workshop);
    return it == m_levels.end() ? 0 : it->second;
}

const WorkshopLevel* Town::next(const std::string& workshop) const {
    const Workshop* w = m_data.workshop(workshop);
    const size_t at = static_cast<size_t>(level(workshop));
    return w && at < w->levels.size() ? &w->levels[at] : nullptr;
}

Can Town::canUpgrade(const std::string& workshop) const {
    const WorkshopLevel* l = next(workshop);
    if (!l) return {m_data.workshop(workshop) ? "This is the highest level" : "There is no such workshop"};
    if (const Can can = met(l->needs); !can) return can;
    return affords(l->cost, l->money, 1);
}

Can Town::upgrade(const std::string& workshop) {
    if (const Can can = canUpgrade(workshop); !can) return can;
    const WorkshopLevel& l = *next(workshop);
    spend(l.cost, l.money, 1);
    const int now = ++m_levels[workshop];
    news.push_back({TownNews::Type::Level, m_data.workshop(workshop)->name + " is now level " + std::to_string(now)});
    return {};
}

float Town::number(const std::string& name, float otherwise) const {
    float v = otherwise;
    for (const Workshop& w : m_data.workshops)
        for (int i = 0; i < std::min(level(w.id), static_cast<int>(w.levels.size())); ++i)
            if (const auto it = w.levels[static_cast<size_t>(i)].numbers.find(name); it != w.levels[static_cast<size_t>(i)].numbers.end()) v = it->second;
    return v;
}

// --- The upgrade table -------------------------------------------------------------------------

Can Town::canBuyTable() const {
    const GunLevels& l = m_data.gunLevels;
    if (!l.ready()) return {"There is no upgrade table"};
    if (m_table) return {"You have the upgrade table"};
    return affords(l.table.parts, l.table.money, 1);
}

Can Town::buyTable() {
    if (const Can can = canBuyTable(); !can) return can;
    spend(m_data.gunLevels.table.parts, m_data.gunLevels.table.money, 1);
    m_table = true;
    news.push_back({TownNews::Type::Upgrade, "The upgrade table is yours: a gun can be raised to level II"});
    return {};
}

Can Town::canRaise(const Stack& gun) const {
    const GunLevels& l = m_data.gunLevels;
    const int id = weaponOf(gun.item);
    if (gun.empty() || id < 0 || !l.ready()) return {"This can't be raised"};
    if (gun.free > 0) return {"The free kit's gun can't be raised"};
    if (gun.level >= kMostLevel) return {"This is the highest level"};
    if (!m_table) return {"Needs the upgrade table"};
    if (const int bench = l.step(gun.level + 1).bench; bench > 0)
        if (const Can can = met({{{kGunBench, bench}}, 0, 0}); !can) return can;
    const GunLevels::Cost& c = l.cost(id, gun.level + 1);
    return affords(c.parts, c.money, 1);
}

Can Town::raise(Stack& gun) {
    if (const Can can = canRaise(gun); !can) return can;
    const GunLevels::Cost& c = m_data.gunLevels.cost(weaponOf(gun.item), gun.level + 1);
    const ItemDef* d = m_items.find(gun.item);
    ++gun.level; // before paying: that moves things about in the storage
    news.push_back({TownNews::Type::Upgrade, (d ? d->name : gun.item) + " is now level " + levelName(gun.level)});
    spend(c.parts, c.money, 1);
    return {};
}

void Town::gunLost(const std::string& gun, int level) {
    if (weaponOf(gun) < 0 || level <= 1 || level > kMostLevel) return;
    std::vector<int>& levels = m_lost[gun];
    levels.insert(std::upper_bound(levels.begin(), levels.end(), level, std::greater<>()), level);
}

int Town::lostLevel(const std::string& gun) const {
    const auto it = m_lost.find(gun);
    return it == m_lost.end() ? 1 : it->second.front();
}

// --- Drawings and building ---------------------------------------------------------------------

std::vector<const Recipe*> Town::teaches(const std::string& drawing) const {
    std::vector<const Recipe*> out;
    for (const Recipe& r : m_data.recipes)
        if (!drawing.empty() && r.drawing == drawing && r.with.empty() && !knows(r)) out.push_back(&r);
    return out;
}

const Recipe* Town::study(const std::string& drawing, const std::string& recipe, std::string* why) {
    const auto no = [&](const char* text) {
        if (why) *why = text;
        return nullptr;
    };
    const std::vector<const Recipe*> could = teaches(drawing);
    if (could.empty()) return no("There is nothing more to learn from it");
    const Recipe* r = nullptr;
    if (m_data.rules.chooseFromDrawing) {
        for (const Recipe* c : could)
            if (c->id == recipe) r = c;
        if (!r) return no("This drawing does not teach that");
    } else {
        // Fixed by what you have learned so far, so loading again teaches the same.
        Dice dice(m_seed, "drawing " + std::to_string(m_learned.size()) + " " + drawing);
        r = could[static_cast<size_t>(dice.between(0, static_cast<int>(could.size()) - 1))];
    }
    if (!m_holdings.take(drawing, 1)) return no("You have no such drawing");
    m_learned.insert(r->id);
    const ItemDef* d = m_items.find(r->makes.item);
    news.push_back({TownNews::Type::Learned, "Learned to build: " + (d ? d->name : r->id)});
    return r;
}

Can Town::canBuild(const std::string& recipe, int times) const {
    const Recipe* r = m_data.recipe(recipe);
    if (!r || times < 1 || times > 9999) return {"This can't be built"};
    if (!knows(*r)) {
        const ItemDef* d = m_items.find(r->drawing);
        return {"Not learned yet. It takes a " + (d ? d->name : r->drawing)};
    }
    if (const Can can = met({{{r->workshop, r->level}}, 0, 0}); !can) return can;
    if (const Can can = affords(r->cost, r->money, times); !can) return can;
    if (static_cast<i64>(r->makes.count) * times > 9999 || !m_holdings.swap(r->cost, times, r->makes.item, r->makes.count * times, false)) return {"There is no room for it in your storage"};
    return {};
}

Can Town::build(const std::string& recipe, int times) {
    if (const Can can = canBuild(recipe, times); !can) return can;
    const Recipe& r = *m_data.recipe(recipe);
    if (!m_holdings.swap(r.cost, times, r.makes.item, r.makes.count * times)) return {"There is no room for it in your storage"};
    m_money -= static_cast<i64>(r.money) * times;
    if (m_built.insert(r.id).second && r.something) {
        const ItemDef* d = m_items.find(r.makes.item);
        news.push_back({TownNews::Type::FirstBuilt, "Built your first " + (d ? d->name : r.id)});
    }
    for (int i = 0; i < r.makes.count * times; ++i) {
        const std::string& gun = r.makes.item;
        const int level = lostLevel(gun);
        if (level <= 1 || !m_holdings.setLevel(gun, level)) break;
        std::vector<int>& levels = m_lost.at(gun);
        levels.erase(levels.begin());
        if (levels.empty()) m_lost.erase(gun);
        const ItemDef* d = m_items.find(gun);
        news.push_back({TownNews::Type::Upgrade, (d ? d->name : gun) + " " + levelName(level) + " is rebuilt, at the level it had"});
    }
    return {};
}

// --- Saving ------------------------------------------------------------------------------------

Json Town::save() const {
    Json j = {{"version", 1}, {"seed", m_seed}, {"raids", m_raids}, {"money", m_money}, {"morale", m_morale},
            {"contracts done", m_contractsDone}, {"stock", m_stock}, {"sold", m_sold}, {"contracts", m_contracts},
            {"done", m_done}, {"levels", m_levels}, {"learned", m_learned}, {"built", m_built}, {"upgrade table", m_table}};
    if (!m_lost.empty()) j["lost guns"] = m_lost; // saves from before it have none
    return j;
}

bool Town::load(const Json& j, std::string* error) {
    try {
        if (j.at("version") != Json(1)) throw std::runtime_error("it is from another version");
        Town t(m_data, m_items, m_holdings);
        const auto number = [&](const char* key, i64 most) {
            const Json& v = j.at(key);
            if (!v.is_number_integer() || v.get<i64>() < 0 || v.get<i64>() > most) throw std::runtime_error(std::string(key) + " is out of range");
            return v.get<i64>();
        };
        const auto whole = [](const Json& all, i64 most) {
            for (const auto& [id, n] : all.items())
                if (!n.is_number_integer() || n < 0 || n > most) throw std::runtime_error(id + " is out of range");
        };
        if (!j.at("seed").is_number_unsigned()) throw std::runtime_error("seed is out of range");
        for (const char* key : {"stock", "sold"})
            for (const auto& [trader, of] : j.at(key).items()) whole(of, 1'000'000'000);
        whole(j.at("levels"), 1'000'000);
        t.m_seed = j.at("seed").get<u64>();
        t.m_raids = static_cast<int>(number("raids", 1'000'000));
        t.m_money = number("money", kRichest);
        t.m_morale = static_cast<int>(number("morale", kRichest));
        t.m_contractsDone = static_cast<int>(number("contracts done", 1'000'000'000));
        j.at("stock").get_to(t.m_stock);
        j.at("sold").get_to(t.m_sold);
        j.at("contracts").get_to(t.m_contracts);
        for (size_t i = 0; i < t.m_contracts.size(); ++i)
            if (std::find(t.m_contracts.begin(), t.m_contracts.begin() + static_cast<std::ptrdiff_t>(i), t.m_contracts[i]) != t.m_contracts.begin() + static_cast<std::ptrdiff_t>(i)) throw std::runtime_error("a contract is there twice");
        j.at("done").get_to(t.m_done);
        j.at("levels").get_to(t.m_levels);
        j.at("learned").get_to(t.m_learned);
        j.at("built").get_to(t.m_built);
        t.m_table = j.value("upgrade table", false); // saves from before it have none
        if (const auto lost = j.find("lost guns"); lost != j.end()) {
            if (!lost->is_object()) throw std::runtime_error("lost guns can't be read");
            for (const auto& [gun, levels] : lost->items()) {
                if (!levels.is_array()) throw std::runtime_error("lost guns can't be read");
                for (const Json& l : levels)
                    if (!l.is_number_integer() || l < 2 || l > kMostLevel) throw std::runtime_error("the level of a lost " + gun + " is out of range");
                std::vector<int>& of = t.m_lost[gun] = levels.get<std::vector<int>>();
                std::sort(of.begin(), of.end(), std::greater<>());
            }
        }
        t.fit();
        m_seed = t.m_seed;
        m_raids = t.m_raids;
        m_money = t.m_money;
        m_morale = t.m_morale;
        m_contractsDone = t.m_contractsDone;
        m_stock = std::move(t.m_stock);
        m_sold = std::move(t.m_sold);
        m_contracts = std::move(t.m_contracts);
        m_done = std::move(t.m_done);
        m_levels = std::move(t.m_levels);
        m_learned = std::move(t.m_learned);
        m_built = std::move(t.m_built);
        m_table = t.m_table;
        m_lost = std::move(t.m_lost);
        news.clear();
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("the town's save: ") + e.what();
        return false;
    }
}

HomeFile::Section townSection(Town& town, std::function<u64()> seed) {
    return {"market", [&town] { return town.save(); }, [&town, seed = std::move(seed)](const Json& j, std::string* error) {
                if (!j.is_null()) return town.load(j, error);
                town.start(seed());
                return true;
            }};
}

} // namespace wl
