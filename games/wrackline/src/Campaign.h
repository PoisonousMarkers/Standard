#pragma once
// The game from the first raid to the last, without a screen: High Staithe, what you own there, and the raid you
// are in, all in one file. So a thing is at home or out with you, never both and never neither, whenever the game
// stops: you are out exactly as long as the file has a raid to go on with.
#include "FirstRaids.h"
#include "Forecast.h"
#include "Looks.h"
#include "RaidGame.h"
#include "Story.h"
#include "Town.h"

namespace wl {

// What came of a raid, for the page after it.
struct RaidReport {
    RaidResult result;
    int machines = 0, cases = 0;        // broken, opened
    i64 worth = 0;                      // about what the traders give for what you found
    std::vector<std::string> contracts; // that can be delivered now, with something you found
    bool freeKit = false;               // you had it with you
    std::optional<FirstRaids::Outcome> first; // it was one of the first four
    SkillReport skills;
    int pages = 0;                      // of the register, new on your table
    std::vector<Stack> lostGuns;        // raised ones that are gone for good; the town remembers their levels
};

class Campaign {
public:
    static inline bool teaches = false; // a new game begins with the first four raids; off for now, the self-tests still play them
    // A file of its own: a raid of the test pages, or of an older build, is never gone on with here.
    static constexpr const char* kSlot = "wrackline-game";
    static constexpr const char* kDemoSlot = "wrackline-max-demo-9";
    bool uplands = false; // choice at the ramp for the next raid
    static constexpr int kVersion = 2; // of what is in it

    struct Data {
        LootData items;
        TownData market;
        RaidRules rules;
        LookData looks;
        SkillData skills;
        StoryData story;
        FirstRaidData firsts = {}; // none: a new game begins with the usual raids
        bool load(std::string* error = nullptr); // from the assets
    };
    Campaign(SaveSystem& saves, Data all, std::string slot = kSlot);
    Campaign(const Campaign&) = delete;
    Campaign& operator=(const Campaign&) = delete;

    Data data;
    Home home;
    HomeHoldings holdings;
    Town town;
    Story story;         // what you have read, and how it ended
    Wardrobe wardrobe;   // how you look, and what you have bought for it
    Skills skills;
    RaidProfile profile; // its list of things at home stays empty: those are in `home`
    std::string boat;    // the buoy where one waits, once the Boathouse can do that
    FirstRaids first;    // the four that teach the game, and how far you are in them
    u64 seed = 0;        // of the next new game; 0: another one each time

    // --- The file ---
    enum class File {
        None,   // there is no game yet
        Read,
        Refused // it can't be read, or is from a newer version. It stays as it is, and nothing is saved over it
    };
    File open(std::string* note = nullptr); // note: why not, or that it had to take the file before
    File file() const { return m_state; }
    bool startNew(std::string* error = nullptr); // and saves it. A file that was refused is kept beside it
    bool startEmpty(std::string* error = nullptr) { return m_file.startNew(error); } // without a file yet
    bool save(std::string* error = nullptr, JobSystem* later = nullptr); // later: written meanwhile; the log says if it could not be
    std::string where() const; // "In raid 3, Fair Tide, 14:20 left"

    // --- Out and back ---
    bool out() const { return home.out(); }
    Pack ready() const;                // what you would go out with: the free kit when nothing is packed, or what a first raid gives
    RaidRules rules() const;           // with what the workshops change, and a first raid
    TownHelp help() const;
    u32 raidSeed() const;              // the same raid however often you try it by loading
    void prepare(RaidGame& game) const { first.set(game, data.items); } // the ground of the raid that comes next, or that you are in
    // What the next raid is dealt, or the one you are out in (RaidDeal.h): for the page before it and for goOut(). None on
    // ground that has nothing to deal, and when `deals` is off.
    std::optional<RaidDeal> deal(const RaidLand& land) const;
    bool deals = true;                 // off: every raid is as the ground is written down
    void goOut(RaidGame& game);        // begins it; save() after that
    // Goes on where the file was made. False: it can't, and you are at home with all you set out with.
    bool resume(RaidGame& game, std::string* error = nullptr);
    void keep(const RaidGame& game) { profile.raid = game.checkpoint(); } // before a save in the middle of one
    RaidReport finish(const RaidGame& game); // it has ended; save() at once
    void callOff();                    // it never was

private:
    void settle(); // after reading: home and raid agree

    SaveSystem& m_saves;
    std::string m_slot;
    HomeFile m_file;
    File m_state = File::None;
};

} // namespace wl
