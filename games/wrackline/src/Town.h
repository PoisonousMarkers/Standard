#pragma once
// High Staithe between raids: money, traders, contracts, morale, workshops, drawings and building.
// No screen and no devices, so tests and the raid simulation run it alone.
#include "Home.h"
#include "TownData.h"
#include <set>

namespace wl {

// What you own at home, as far as the town needs to know. Leaves out what you wear, what is packed for
// the next raid, raised guns and guns with mods on them, so none of those can be sold or used up by mistake.
class Holdings {
public:
    virtual ~Holdings() = default;
    virtual int count(const std::string& item) const = 0;
    // Storage display only. Fitted and upgraded guns cannot pay a bill, but still belong on the shelf.
    virtual int stored(const std::string& item) const { return count(item); }
    virtual int room(const std::string& item, int count) const = 0; // how many of them would go in
    virtual bool take(const std::string& item, int count) = 0;      // all of them or none
    virtual int add(const std::string& item, int count) = 0;        // gives how many went in
    // All of `out`, `times` over, for `count` of the item. False, and nothing changes, when it is not there or has
    // no room; what goes out makes room first. `really` false only asks.
    virtual bool swap(const Bill& out, int times, const std::string& item, int count, bool really = true) = 0;
    virtual void giveBack(const std::string& item, int count) = 0;  // always works, even when it is full
    virtual bool setLevel(const std::string& gun, int level) = 0;   // of one that is as it was built; false: there is none
};

// The storage of Home.
class HomeHoldings : public Holdings {
public:
    explicit HomeHoldings(Home& home) : m_home(home) {}
    int count(const std::string& item) const override { return m_home.count(item); }
    int stored(const std::string& item) const override { return m_home.storage.count(item); }
    int room(const std::string& item, int count) const override { return m_home.room(item, count); }
    bool take(const std::string& item, int count) override { return m_home.take(item, count); }
    int add(const std::string& item, int count) override { return m_home.add(item, count); }
    bool swap(const Bill& out, int times, const std::string& item, int count, bool really) override;
    void giveBack(const std::string& item, int count) override;
    bool setLevel(const std::string& gun, int level) override;

private:
    Home& m_home;
};

// What a trade comes to, before or after it is made.
struct Deal {
    int count = 0;  // how many of the ones asked for can change hands
    i64 money = 0;  // for all of them
    std::string why; // the reason for not all of them; empty when it is all of them
    explicit operator bool() const { return count > 0; }
};
// What lies on the counter: any number of things from either side, by item.
struct Counter {
    std::map<std::string, int> take, give; // what you get from the trader, and what they get from you
    bool empty() const { return take.empty() && give.empty(); }
};
// Both ways at once. What you give pays for what you take, so an empty purse is enough for a fair exchange.
struct Exchange {
    i64 worth = 0, price = 0; // what the trader gives for yours, and wants for theirs
    std::string why;          // the one reason it can't be done; empty: it can
    i64 balance() const { return worth - price; } // chits you get; less than 0: you pay
    explicit operator bool() const { return why.empty(); }
};
// Whether something can be done. `why` is one line for the screen, empty when it can.
struct Can {
    std::string why;
    explicit operator bool() const { return why.empty(); }
};

// Something that happened, for the screen and for counting.
struct TownNews {
    enum class Type { Level, Learned, FirstBuilt, Contract, Morale, Upgrade };
    Type type;
    std::string text;
    // The design wants something new every two raids: a gun, a plan or a workshop level.
    bool something() const { return type == Type::Level || type == Type::Learned || type == Type::FirstBuilt; }
};

class Town {
public:
    // All three have to outlive it. `data` may change while the game runs; call fit() after that.
    Town(const TownData& data, const LootData& items, Holdings& holdings) : m_data(data), m_items(items), m_holdings(holdings) {}

    void start(u64 seed); // a new game
    // Drops what the data no longer knows, opens a contract for each one that is gone, and adds new workshops.
    void fit();

    // Home from a raid, whichever way it ended: traders restock and pay their usual prices again after a
    // while, and new contracts come up. The same seed gives the same stock, so loading again changes nothing.
    void raidOver();

    // --- Money and trade ---
    i64 money() const { return m_money; }
    void earn(i64 amount);
    std::string coins(i64 amount) const; // "12 chits"

    int stock(const std::string& trader, const std::string& item) const;
    int askPrice(const std::string& trader, const std::string& item) const; // of one; 0: not sold here
    int payPrice(const std::string& trader, const std::string& item) const; // for the next one; 0: not bought here
    Deal quoteBuy(const std::string& trader, const std::string& item, int count) const;
    Deal quoteSell(const std::string& trader, const std::string& item, int count) const;
    // As many as the quote says.
    Deal buy(const std::string& trader, const std::string& item, int count);
    Deal sell(const std::string& trader, const std::string& item, int count);

    // All that is on the counter, or nothing of it.
    Exchange quote(const std::string& trader, const Counter& on) const;
    Exchange exchange(const std::string& trader, const Counter& on);

    // --- Contracts and morale ---
    const std::vector<std::string>& contracts() const { return m_contracts; } // the ids of those that are up
    Can canDeliver(const std::string& contract) const;
    Can deliver(const std::string& contract);
    int morale() const { return m_morale; }
    const std::string& moraleName() const;
    int contractsDone() const { return m_contractsDone; }
    bool hasDone(const std::string& contract) const { return m_done.count(contract) > 0; } // only of those that come once

    // --- The story (Story.h) ---
    int act() const;          // from 1; the contracts of the story open the next ones
    void tell(int pages);     // so many pages of the register are found. Contracts of the story may come up

    // --- Workshops ---
    int level(const std::string& workshop) const;
    const WorkshopLevel* next(const std::string& workshop) const; // null at the highest
    Can canUpgrade(const std::string& workshop) const;
    Can upgrade(const std::string& workshop);
    // What the levels you have change elsewhere, such as "Boat Wait". The highest level that names it counts.
    float number(const std::string& name, float otherwise) const;

    // --- The upgrade table (gun_levels.json) ---
    bool hasTable() const { return m_table; }
    Can canBuyTable() const;
    Can buyTable();
    // The gun can lie anywhere at home. Its level belongs to that one gun, and its parts stay on it.
    Can canRaise(const Stack& gun) const;
    // Pays from the storage, so afterwards `gun` may be at another place: look it up again.
    Can raise(Stack& gun);
    // A raised gun is lost for good. The next one you build of its kind has its level again, once for each that was lost.
    void gunLost(const std::string& gun, int level);
    int lostLevel(const std::string& gun) const; // what the next one built comes back at; 1: none was lost

    // --- Drawings and building ---
    bool knows(const Recipe& r) const { return r.drawing.empty() || m_learned.count(r.with.empty() ? r.id : r.with) > 0; }
    std::vector<const Recipe*> teaches(const std::string& drawing) const; // what is still to be learned from it
    // Uses one up. `recipe` is only asked for when the rules let you choose. Gives what was learned.
    const Recipe* study(const std::string& drawing, const std::string& recipe, std::string* why = nullptr);
    Can canBuild(const std::string& recipe, int times = 1) const;
    Can build(const std::string& recipe, int times = 1);

    Can met(const Needs& n) const;
    int raids() const { return m_raids; }
    const TownData& data() const { return m_data; }
    const LootData& items() const { return m_items; }
    const Holdings& holdings() const { return m_holdings; }

    std::vector<TownNews> news; // since the last call; the caller empties it

    Json save() const;
    // On a mistake it says why and changes nothing. What the data no longer knows is left out.
    bool load(const Json& j, std::string* error = nullptr);

private:
    using Counts = std::map<std::string, std::map<std::string, int>>; // by trader and item
    int payFor(const std::string& item, int soldBefore) const;
    Can affords(const Bill& bill, i64 money, int times) const;
    void spend(const Bill& bill, i64 money, int times);
    void restock();
    void openContracts(size_t atMost = 1000);
    void openStory();
    size_t ordinary() const; // contracts that are up, without those of the story
    void addMorale(int n);

    const TownData& m_data;
    const LootData& m_items;
    Holdings& m_holdings;

    u64 m_seed = 0;
    int m_raids = 0;
    i64 m_money = 0;
    int m_morale = 0, m_contractsDone = 0;
    Counts m_stock, m_sold; // m_sold: how many a trader has had from you and not got rid of yet
    std::vector<std::string> m_contracts;
    std::set<std::string> m_done; // contracts that come only once
    std::map<std::string, int> m_levels;
    std::set<std::string> m_learned, m_built;
    bool m_table = false; // the upgrade table
    int m_pages = 0;      // told, not saved: Story knows
    std::map<std::string, std::vector<int>> m_lost; // the levels of guns lost for good, the highest first
};

// The town's part of the file for everything at home. `seed` is asked for when a new game begins.
HomeFile::Section townSection(Town& town, std::function<u64()> seed);

} // namespace wl
