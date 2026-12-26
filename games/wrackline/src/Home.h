#pragma once
// What you own in High Staithe: the storage, and the kit and pack you get ready for the next raid.
// No screen. Traders and workshops reach the storage through count, room, add, take and giveBack.
#include "Pack.h"
#include <functional>
#include <optional>

namespace sd {
class JobSystem;
class SaveSystem;
}

namespace wl {

class Home {
public:
    explicit Home(const LootData& data);

    Store storage;
    Pack pack;          // what you will take along
    int moreRoom = 0;   // storage slots from upgrades, on top of "Storage Slots"
    // After changing the numbers above, or the data. Never throws anything out.
    void fit();
    const LootData& data() const { return m_data; }

    // --- By item, for traders and workshops. Only what lies in the storage, and no gun with parts on it ---
    int count(const std::string& item) const;
    int room(const std::string& item, int n) const;      // how many of n would go in
    int add(const std::string& item, int n);             // up to the limit; gives how many went in
    bool take(const std::string& item, int n);           // all n or none
    Stack takeSlot(int slot, int n);                     // a certain gun, say, with all that is on it
    void giveBack(Stack s);                              // always goes in, over the limit if it has to

    // --- By slot, for the screen ---
    Store* store(Where w); // null for a case
    Stack at(const Slot& s) const;
    // Anywhere in the storage is the same place: what goes there joins its kind. The free kit's things never go in,
    // they are handed back. A part put on a gun is fitted, at once and for free.
    int move(const Slot& from, const Slot& to, int count);
    int moveAny(const Slot& from, Where to, int count);
    // Where a stack goes with one press: from the storage to its place in the kit or else the pack; from you to the storage.
    int send(const Slot& from, int count);
    // The same for a place on a gun, with a part from wherever you have one: the storage first. "": the standard part,
    // and the one that is on goes into the storage. False: `why` says it.
    bool fitOn(const Slot& gun, const std::string& place, const std::string& part, std::string* why = nullptr);
    void strip(const Slot& gun);   // parts and rounds off, into the storage
    void tidyStorage(Order order) { tidy(m_data, storage, order); }
    void putAway();                // everything you have ready goes back
    void freeKit();                // and the free kit in its place
    void packUp(const std::string& item, int count); // out of the storage, to what you take already
    void packAmmo(); // one stack per type used by the equipped guns, from storage
    bool hasFreeKit() const;
    // The things you took on the last raid, as far as there are any. Gives how many kinds are missing or short.
    int sameAgain();
    bool canSameAgain() const { return !m_last.empty(); }

    // --- Out and back ---
    // You go out with `pack`. Everything of yours in it is marked as yours. From here on it counts as out, and the
    // file says so: whatever happens to the game, it is either on the raid or back here, never both and never neither.
    Pack setOut();
    // The same with things that are not yours: what you have ready stays here.
    bool setOutLent();
    bool out() const { return m_isOut; }
    int raid() const { return m_raid; } // number of the one you are out on, or else of the last
    // What came home. The kit stays ready, the rest goes into the storage. False if that raid is over already.
    bool comeBack(int raid, const Things& things);
    // That raid never began, or its file is gone: you have what you set out with.
    bool callOff();

    Json save() const;
    // Null starts from nothing. On a mistake it says why and changes nothing.
    bool load(const Json& j, std::string* error = nullptr);

    std::string notice; // one line for the screen

private:
    friend class HomeFile;
    void become(const Home& other); // what is owned and out, not the data
    int limit() const { return m_data.rules.storageSlots > 0 ? m_data.rules.storageSlots + moreRoom : 0; } // 0: none
    int store(Stack& s);          // up to the limit
    int toStorage(const Slot& from, int count);

    const LootData& m_data;
    Things m_last; // what you set out with last
    Things m_out;  // and while you are out
    int m_raid = 0;
    bool m_isOut = false;
};

// One file for everything you own at home, apart from a raid in progress. Each part of the game adds its
// section; all of them load or none does. A section nobody asks for is kept as it is.
class HomeFile {
public:
    struct Section {
        std::string name;
        std::function<Json()> save;
        std::function<bool(const Json&, std::string*)> load; // null: a new game. False: it can't be read, and nothing has changed
        // Gives what puts everything back as it is now, for when a later section can't be read. Without it that is
        // done with `save` and `load`, which leaves out items the data no longer has.
        std::function<std::function<void()>()> hold = {};
    };
    // Which versions of the file can be read, and which one is written.
    struct Versions {
        int write = 0, oldest = 0, newest = 0;
    };
    explicit HomeFile(SaveSystem& saves, std::string slot = "home") : m_saves(saves), m_slot(std::move(slot)) {} // the SaveSystem's
    HomeFile(SaveSystem& saves, std::string slot, Versions versions) : m_saves(saves), m_slot(std::move(slot)), m_versions(versions) {}
    void add(Section s) { m_sections.push_back(std::move(s)); }
    void add(Home& home); // section "home"

    bool exists() const;
    bool save(std::string* error = nullptr, JobSystem* later = nullptr); // later: written meanwhile (SaveSystem::writeLater)
    // False: it could not be read and everything is as before. When the file is damaged it takes the one saved
    // before it, and says so in `error` but returns true. A whole file that is only not for this version of the
    // game stays where it is.
    bool load(std::string* error = nullptr);
    bool startNew(std::string* error = nullptr); // empties every section; the file stays until you save
    std::string summary = "High Staithe"; // of the file, for a list of saves

private:
    bool give(const Json& all, std::string* error);
    SaveSystem& m_saves;
    std::string m_slot;
    std::optional<Versions> m_versions;
    std::vector<Section> m_sections;
    Json m_unknown = Json::object();
    bool m_locked = false; // after a failed load: saving would write over what might still be rescued
};

} // namespace wl
