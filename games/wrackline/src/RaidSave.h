#pragma once
// What is kept between raids and what is kept in the middle of one, in one file, so the two can
// never disagree: how many raids there have been, the difficulty, what is at home, the pack that
// waits on the wrack line, and the raid you quit, if you are in one.
#include "Raid.h"
#include <map>

namespace wl {

struct RaidProfile {
    int raids = 0;                              // begun so far
    Difficulty difficulty = Difficulty::Fair;   // for the next one
    Json home = Json::array();                  // a stand-in for High Staithe: a list of what you own
    std::optional<LostPack> pack;               // lies on the wrack line in the next raid
    Json raid;                                  // the checkpoint of the raid you are in; null at home
    std::map<std::string, int> coreless;        // bad luck with cores before that raid (Loot::coreless). Nobody tells the player
    Json chart;                                 // what you drew on the maps, by the key of the ground (ChartNotes)
    std::string ground = "grey";                // that raid's, or the last one's, where the pack lies: RaidLand::key()
    Json setOut;                                // what you left home with, and the pack that lay there:
    std::optional<LostPack> packThen;           // given back if that checkpoint can ever not be read

    bool inRaid() const { return !raid.is_null(); }
    // A raid begins with these things on you: takes the lost pack out, because this is the raid it
    // lies there for.
    std::optional<LostPack> begin(const Carried& carried);
    // It ended: what comes home is added, and a pack still lying there from before is gone.
    void finish(const RaidResult& r);
    // The raid can't be resumed: as if you had never set out.
    void undo(Carried& carried);
    // The same without the things, for a game where somebody else knows what you set out with (Campaign.h).
    void callOff();

    Json toJson() const;
    static bool fromJson(const Json& j, RaidProfile& out);
};

// A checkpoint: the raid, what you carry and every part that has to be as it was.
Json saveCheckpoint(const Raid& raid, const Carried& carried, const std::vector<RaidPart>& parts);
// Puts them back. On failure `error` says what did not fit, and the raid should not be played on:
// some parts may be back and others not.
bool loadCheckpoint(const Json& j, Raid& raid, Carried& carried, const std::vector<RaidPart>& parts, std::string* error = nullptr);

// The file, written through the engine's save slots: a crash or a full disk never leaves half a
// file, and the one before is kept beside it.
class RaidStore {
public:
    static constexpr const char* kSlot = "wrackline-raid";
    static constexpr int kVersion = 2; // of what is in it
    explicit RaidStore(SaveSystem& saves) : m_saves(saves) {}
    bool write(const RaidProfile& p, std::string* error = nullptr, JobSystem* later = nullptr); // later: written meanwhile; the log says if it could not be
    // No file yet: true, and `p` as it was. A file that can't be read: false, `p` as it was, and
    // the next write puts the bad one beside the new one.
    bool read(RaidProfile& p, std::string* error = nullptr) const;

private:
    SaveSystem& m_saves;
};

} // namespace wl
