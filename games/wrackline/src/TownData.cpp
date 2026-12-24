#include "TownData.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

constexpr int kMost = 1'000'000; // of money or of anything else in the files

template <typename T> const T* byId(const std::vector<T>& all, const std::string& id) {
    for (const T& t : all)
        if (t.id == id) return &t;
    return nullptr;
}

struct Reader {
    const LootData& items;
    TownData& out;
    std::string at; // the entry being read, for mistakes the Json library finds, which name no place

    // A key nobody reads is most likely a spelling mistake, and would otherwise do nothing without a word.
    static void only(const Json& j, const std::string& where, std::initializer_list<const char*> keys) {
        for (const auto& [key, v] : j.items())
            if (std::none_of(keys.begin(), keys.end(), [&, &k = key](const char* known) { return k == known; })) wrong(where + " has an unknown entry \"" + key + "\"");
    }
    static int whole(const Json& j, const std::string& where, int least = 0) {
        if (!j.is_number_integer()) wrong(where + " has to be a whole number");
        const i64 v = j.get<i64>();
        if (v < least || v > kMost) wrong(where + " has to lie between " + std::to_string(least) + " and " + std::to_string(kMost));
        return static_cast<int>(v);
    }
    static int whole(const Json& j, const char* key, const std::string& where, int otherwise, int least = 0) {
        return j.contains(key) ? whole(j[key], where + ", \"" + key + "\"", least) : otherwise;
    }
    static double share(const Json& j, const char* key, const std::string& where, double otherwise, double most = 1.0) {
        if (!j.contains(key)) return otherwise;
        if (!j[key].is_number()) wrong(where + ", \"" + key + "\" has to be a number");
        const double v = j[key].get<double>();
        if (!(v >= 0.0 && v <= most)) wrong(where + ", \"" + key + "\" is out of range");
        return v;
    }
    std::string item(const std::string& id, const std::string& where) const {
        if (!items.find(id)) wrong(where + " names \"" + id + "\", which is not an item");
        return id;
    }
    Bill bill(const Json& j, const char* key, const std::string& where) const {
        Bill b;
        if (j.contains(key))
            for (const auto& [id, n] : j[key].items()) b.push_back({item(id, where), whole(n, where + ", " + id, 1)});
        return b;
    }
    static Needs needs(const Json& j, const std::string& where) {
        Needs n;
        if (!j.contains("needs")) return n;
        only(j["needs"], where + ", \"needs\"", {"workshops", "morale", "raids", "act", "pages"});
        n.morale = whole(j["needs"], "morale", where, 0);
        n.raids = whole(j["needs"], "raids", where, 0);
        n.act = whole(j["needs"], "act", where, 0);
        n.pages = whole(j["needs"], "pages", where, 0);
        if (j["needs"].contains("workshops"))
            for (const auto& [id, level] : j["needs"]["workshops"].items()) n.workshops[id] = whole(level, where + ", needs " + id, 1);
        return n;
    }
    template <typename T> static std::string id(const Json& j, const std::vector<T>& before, const char* what) {
        const std::string id = j.at("id").get<std::string>();
        if (id.empty()) wrong(std::string(what) + " has no id");
        if (byId(before, id)) wrong(id + " is there twice");
        return id;
    }

    void market(const Json& j) {
        only(j, "the file", {"rules", "worth", "traders", "contracts", "morale"});
        MarketRules& r = out.rules;
        at = "rules";
        const Json& n = j.at("rules");
        only(n, "rules", {"One Coin", "Coins", "Start Money", "Traders Pay", "Traders Ask", "Prices Fall", "Fall Per Stack", "Lowest Pay", "Stacks Forgotten Each Raid", "Open Contracts", "Choose From A Drawing"});
        r.coin = n.value("One Coin", r.coin);
        r.coins = n.value("Coins", r.coins);
        r.startMoney = whole(n, "Start Money", "rules", r.startMoney);
        r.pay = share(n, "Traders Pay", "rules", r.pay);
        r.ask = share(n, "Traders Ask", "rules", r.ask, 10.0);
        if (r.pay > r.ask) wrong("traders pay more than they ask, so buying and selling makes money from nothing");
        r.pricesFall = n.value("Prices Fall", r.pricesFall);
        r.fallPerStack = share(n, "Fall Per Stack", "rules", r.fallPerStack);
        r.payLeast = share(n, "Lowest Pay", "rules", r.payLeast);
        r.forgetPerRaid = share(n, "Stacks Forgotten Each Raid", "rules", r.forgetPerRaid, 1000.0);
        r.contractsOpen = whole(n, "Open Contracts", "rules", r.contractsOpen);
        r.chooseFromDrawing = n.value("Choose From A Drawing", r.chooseFromDrawing);

        at = "worth";
        for (const auto& [id, v] : j.at("worth").items()) out.worth[item(id, "worth")] = whole(v, "the worth of " + id, 1);

        at = "traders";
        for (const Json& t : j.at("traders")) {
            Trader d;
            at = d.id = id(t, out.traders, "a trader");
            only(t, d.id, {"id", "name", "about", "buys", "sells"});
            d.name = t.at("name").get<std::string>();
            d.about = t.value("about", std::string());
            for (const Json& b : t.at("buys")) {
                const std::string what = b.get<std::string>();
                if (ItemKind kind; kindFrom(what, kind)) d.kinds.push_back(kind);
                else d.items.push_back(item(what, d.id));
            }
            for (const Json& s : t.at("sells")) {
                Offer o;
                o.item = item(s.at("item").get<std::string>(), d.id);
                const std::string where = d.id + ", " + o.item;
                at = where;
                if (items.find(o.item)->kind == ItemKind::Core) wrong(where + " is a core, which no trader sells: it only comes from a wreck");
                only(s, where, {"item", "stock", "chance", "price", "needs"});
                o.least = whole(s.at("stock").at(0), where, 0);
                o.most = whole(s.at("stock").at(1), where, std::max(o.least, 1));
                o.chance = static_cast<float>(share(s, "chance", where, 1.0));
                o.price = whole(s, "price", where, 0, 1);
                o.needs = needs(s, where);
                if (o.price == 0 && out.worthOf(o.item) == 0) wrong(where + " has neither a worth nor a price");
                if (std::any_of(d.sells.begin(), d.sells.end(), [&](const Offer& b) { return b.item == o.item; })) wrong(where + " is there twice");
                d.sells.push_back(std::move(o));
            }
            out.traders.push_back(std::move(d));
            at = "traders";
        }
        // A price of its own must not be below what another trader pays either.
        for (const Trader& t : out.traders)
            for (const Offer& o : t.sells)
                if (o.price > 0 && static_cast<double>(o.price) < static_cast<double>(r.pay) * out.worthOf(o.item)) wrong(t.id + " sells " + o.item + " for less than traders pay for it");

        at = "contracts";
        for (const Json& c : j.at("contracts")) {
            Contract d;
            at = d.id = id(c, out.contracts, "a contract");
            only(c, d.id, {"id", "name", "about", "from", "wants", "money", "morale", "gives", "once", "story", "opens", "needs"});
            d.name = c.at("name").get<std::string>();
            d.about = c.value("about", std::string());
            d.wants = bill(c, "wants", d.id);
            if (d.wants.empty()) wrong(d.id + " asks for nothing");
            d.money = whole(c, "money", d.id, 0);
            d.morale = whole(c, "morale", d.id, 0);
            d.gives = bill(c, "gives", d.id);
            d.once = c.value("once", false);
            d.from = c.value("from", std::string());
            d.story = c.value("story", false);
            d.opens = whole(c, "opens", d.id, 0);
            if (d.opens > 0 && !d.story) wrong(d.id + " opens an act, so it has to be one of the story");
            if (d.story) d.once = true;
            d.needs = needs(c, d.id);
            out.contracts.push_back(std::move(d));
            at = "contracts";
        }
        at = "morale";
        for (const Json& m : j.at("morale")) {
            only(m, "morale", {"at", "name"});
            const MoraleStep s{whole(m.at("at"), "morale"), m.at("name").get<std::string>()};
            if (out.morale.empty() ? s.at != 0 : s.at <= out.morale.back().at) wrong("the steps of morale have to start at 0 and rise");
            out.morale.push_back(s);
        }
        if (out.morale.empty()) wrong("morale has no steps");
    }

    void workshop(const Json& j) {
        only(j, "the file", {"workshops", "recipes"});
        at = "workshops";
        for (const Json& w : j.at("workshops")) {
            Workshop d;
            at = d.id = id(w, out.workshops, "a workshop");
            only(w, d.id, {"id", "name", "about", "start", "levels"});
            d.name = w.at("name").get<std::string>();
            d.about = w.value("about", std::string());
            for (const Json& l : w.at("levels")) {
                const std::string where = d.id + " level " + std::to_string(d.levels.size() + 1);
                at = where;
                only(l, where, {"gives", "cost", "money", "needs", "numbers"});
                WorkshopLevel v;
                v.gives = l.at("gives").get<std::string>();
                v.cost = bill(l, "cost", where);
                v.money = whole(l, "money", where, 0);
                v.needs = needs(l, where);
                if (l.contains("numbers"))
                    for (const auto& [name, x] : l["numbers"].items()) v.numbers[name] = x.get<float>();
                d.levels.push_back(std::move(v));
            }
            d.start = whole(w, "start", d.id, 0);
            if (d.levels.empty() || d.start > static_cast<int>(d.levels.size())) wrong(d.id + " has no such level to start at");
            out.workshops.push_back(std::move(d));
            at = "workshops";
        }
        at = "recipes";
        for (const Json& r : j.at("recipes")) {
            Recipe d;
            d.makes = {item(r.at("makes").get<std::string>(), "a recipe"), whole(r, "count", "a recipe", 1, 1)};
            at = d.id = r.value("id", d.makes.item);
            only(r, d.id, {"id", "makes", "count", "cost", "money", "workshop", "level", "drawing", "known with", "something new"});
            if (byId(out.recipes, d.id)) wrong(d.id + " is there twice");
            d.cost = bill(r, "cost", d.id);
            d.money = whole(r, "money", d.id, 0);
            if (d.cost.empty() && d.money == 0) wrong(d.id + " costs nothing");
            d.workshop = r.at("workshop").get<std::string>();
            d.level = whole(r, "level", d.id, 1, 1);
            if (r.contains("drawing")) d.drawing = item(r["drawing"].get<std::string>(), d.id);
            if (r.contains("known with")) {
                d.with = r["known with"].get<std::string>();
                const Recipe* other = byId(out.recipes, d.with);
                if (!other || other->drawing.empty() || !other->with.empty()) wrong(d.id + " is known with \"" + d.with + "\", which has to be a recipe before it with a drawing");
                if (!d.drawing.empty()) wrong(d.id + " has a drawing of its own and is known with another");
                d.drawing = other->drawing;
            }
            d.something = r.value("something new", false);
            check(d.workshop, d.level, d.id);
            out.recipes.push_back(std::move(d));
            at = "recipes";
        }
    }

    void check(const std::string& workshop, int level, const std::string& where) const {
        const Workshop* w = byId(out.workshops, workshop);
        if (!w) wrong(where + " names \"" + workshop + "\", which is not a workshop");
        if (level > static_cast<int>(w->levels.size())) wrong(where + " needs " + workshop + " level " + std::to_string(level) + ", which does not exist");
    }
    void check(const Needs& n, const std::string& where) const {
        for (const auto& [id, level] : n.workshops) check(id, level, where);
    }
    // Once both files are read.
    void checkNeeds() const {
        for (const Trader& t : out.traders)
            for (const Offer& o : t.sells) check(o.needs, t.id + ", " + o.item);
        for (const Contract& c : out.contracts) check(c.needs, c.id);
        for (const Workshop& w : out.workshops)
            for (const WorkshopLevel& l : w.levels) check(l.needs, w.id);
    }
};

} // namespace

int TownData::worthOf(const std::string& item) const {
    const auto it = worth.find(item);
    return it == worth.end() ? 0 : it->second;
}
const Trader* TownData::trader(const std::string& id) const { return byId(traders, id); }
const Contract* TownData::contract(const std::string& id) const { return byId(contracts, id); }
const Workshop* TownData::workshop(const std::string& id) const { return byId(workshops, id); }
const Recipe* TownData::recipe(const std::string& id) const { return byId(recipes, id); }

bool TownData::buys(const Trader& t, const ItemDef& item) const {
    if (worthOf(item.id) == 0) return false;
    return std::find(t.kinds.begin(), t.kinds.end(), item.kind) != t.kinds.end() || std::find(t.items.begin(), t.items.end(), item.id) != t.items.end();
}

bool TownData::parse(const std::string& market, const std::string& workshop, const LootData& items, std::string* error) {
    TownData read;
    const char* file = "market.json";
    Reader r{items, read, "the file"};
    try {
        r.market(Json::parse(market, nullptr, true, true)); // comments allowed
        file = "workshop.json";
        r.workshop(Json::parse(workshop, nullptr, true, true));
        file = "market.json or workshop.json";
        r.checkNeeds();
    } catch (const Json::exception& e) {
        if (error) *error = std::string("data/") + file + ", " + r.at + ": " + e.what();
        return false;
    } catch (const std::exception& e) {
        if (error) *error = std::string("data/") + file + ": " + e.what();
        return false;
    }
    read.gunLevels = std::move(gunLevels); // from a file of its own
    *this = std::move(read);
    return true;
}

bool TownData::parseLevels(const std::string& text, const LootData& items, std::string* error) {
    GunLevels read;
    if (!parseGunLevels(read, text, error)) return false;
    const auto no = [&](const std::string& what) {
        if (error) *error = "data/gun_levels.json: " + what;
        return false;
    };
    std::vector<const GunLevels::Cost*> costs{&read.table};
    for (const auto& tier : read.costs)
        for (const GunLevels::Cost& c : tier) costs.push_back(&c);
    for (const GunLevels::Cost* c : costs)
        for (const Amount& a : c->parts)
            if (const ItemDef* d = items.find(a.item); !d) return no("it names \"" + a.item + "\", which is not an item");
            else if (d->kind == ItemKind::Gun) return no("it asks for a gun: \"" + a.item + "\""); // it could be the one to be raised
    const Workshop* bench = this->workshop(kGunBench);
    for (const GunLevels::Step& s : read.steps)
        if (s.bench > 0 && (!bench || s.bench > static_cast<int>(bench->levels.size()))) return no("it needs a level of the Gun bench that does not exist");
    gunLevels = std::move(read);
    return true;
}

bool TownData::load(const LootData& items, std::string* error) {
    const auto m = assets::readText("data/market.json"), w = assets::readText("data/workshop.json");
    if (!m || !w) {
        if (error) *error = "data/market.json or data/workshop.json is missing";
        return false;
    }
    const auto l = assets::readText("data/gun_levels.json");
    if (!l) {
        if (error) *error = "data/gun_levels.json is missing";
        return false;
    }
    return parse(*m, *w, items, error) && parseLevels(*l, items, error);
}

} // namespace wl
