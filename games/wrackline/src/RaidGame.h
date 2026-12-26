#pragma once
// A raid with the real parts, without a screen: the simulation on the raid's ground (Sim on a Field), the raid's
// clock and ways out (Raid), the tide (RealTide), and what lies about and what you carry (Loot, with its pack).
// It carries things from one to the other: rounds, bandages, stims and gadgets out of the pack, hits to the vest, parts out of broken
// machines, noise to the machines. (RaidSim is the same raid with stand-ins, for the tests of the raid's rules.)
#include "Loot.h"
#include "PackCarried.h"
#include "RaidDeal.h"
#include "RaidLand.h"
#include "RaidSave.h"
#include "RaidSea.h"
#include "Sim.h"
#include "SkillWork.h"
#include <optional>

namespace wl {

struct RaidUse {
    bool pressed = false; // the use key
    bool able = true;     // no: the pack is open
    int looking = -1;     // beside this case, which is being searched
};

// What the workshops of High Staithe change in a raid, besides its rules (Campaign::raidRules). The two about
// machines wait for them: nobody asks yet. And your skills, which come from there too.
struct TownHelp {
    std::string boat;          // the exit where a boat waits for you (Boathouse 3); empty: none
    bool heavyPatrols = false; // you know where heavy machines go (Radio room 2)
    bool hearGantry = false;   // you hear where the Gantry is (Radio room 3)
    float lineLength = 0.0f, winchTime = 0.0f; // of your line gun (Winch room); 0: as gadgets.json has it
    int lines = 0;
    SkillEffects skills;       // what your own three skills give
    SkillRules practice;       // and what counts towards the next step
};

// A raid that is not quite the usual one (FirstRaids.h). As it is here it changes nothing.
struct RaidPlan {
    std::vector<std::string> exits;         // the ways out there are; empty: all
    std::optional<Spot> start;
    std::optional<std::vector<Post>> posts; // the machines, in place of the ground's own
    std::optional<std::vector<std::string>> cases; // only these of its sites have cases, and nothing else lies about
    struct Case {
        std::string site;
        Loot::Site::Place at;
        std::vector<Stack> holds;
    };
    std::vector<Case> more; // sealed ones besides
    std::vector<RaidThing> things;
};

class RaidGame {
public:
    // Builds the ground into the world. `tuning` is the one in use: a raid puts its difficulty on it. All of them
    // must outlive it.
    RaidGame(World& world, PhysicsWorld& physics, Navigation& nav, Tuning& tuning, const RaidRules& rules, const LootData& data, const Art& art, LandRef land = greyLand());

    enum class Kit { Free, Own }; // Own: the gear you have at home, as much of it as you can wear and carry
    // `deal`: what is different this time (RaidDeal.h). Null: the ground as it is written down, and nothing happens on it.
    void begin(RaidProfile& p, Kit kit, u32 seed, const RaidDeal* deal = nullptr);
    void begin(RaidProfile& p, Pack pack, u32 seed, const RaidDeal* deal = nullptr); // with what Home::setOut gave
    std::function<void(RobotKind)> expects; // called for each machine of a raid before it is built, so that its model can be there
    TownHelp help; // set it before begin() or resume(); without a town there is none
    // Before begin() or resume(), and the same for both. Before anything is drawn too: map() has only its ways out.
    void plan(RaidPlan p);
    // Goes on where the profile's checkpoint was made. False: it could not be, and there is no raid.
    bool resume(const RaidProfile& p, std::string* error = nullptr);
    Json checkpoint() const;
    void undo(RaidProfile& p); // that raid can't be resumed: as if you had never set out

    void step(PlayerInput in, const RaidUse& use, float dt);
    // For trying things out: the raid's clock runs on by this much at once while you stand still.
    void skipAhead(float seconds);
    void hurt(float damage, const vec3& from);
    VestRepair repairVest(bool apply); // preview, or check again and spend one shell plate on the vest you wear

    bool running() const { return m_raid && !m_raid->ended(); }
    const Raid* raid() const { return m_raid.get(); }
    Raid* raid() { return m_raid.get(); }
    Sim& sim() { return m_sim; }
    const Sim& sim() const { return m_sim; }
    Loot& loot() { return m_loot; }
    const Loot& loot() const { return m_loot; }
    const RaidLand& ground() const { return *m_land; } // as it is in this raid
    const RaidLand& written() const { return *m_written; } // and as it is in every raid
    const RaidMap& map() const { return m_map; }
    Spot start() const { return m_plan.start.value_or(m_land->start()); } // of this raid
    const RaidDeal* deal() const { return m_deal ? &*m_deal : nullptr; } // null: a raid without one
    const Happenings& happenings() const { return m_happenings; }
    const PackCarried& carried() const { return m_carried; } // describes things
    float water() const { return m_sim.water(); }
    // Where the Gantry is now, for whoever may hear it (the town's radio room 3). Nothing once it is broken or gone to the deep.
    std::optional<vec3> gantryAt() const;
    // What the use key does here, when it is the raid's: an exit or your lost pack. It goes before everything else.
    std::string prompt() const;
    const std::optional<WorkMotion>& motion() const { return m_control; }
    const std::optional<WorkMotion>& mechanism() const { return m_control ? m_control : m_settle; }
    // For the report: how many machines you broke, and how many supply containers you opened.
    int machinesBroken() const;
    int casesOpened() const;
    const SkillWork& work() const { return m_work; } // what you did for your skills
    // Is one of these parts in the pack? For the page that changes parts.
    bool hasPart(const std::string& id) const { return m_loot.pack.bag.count(id) + m_loot.pack.pouch.count(id) + m_loot.pack.kit.count(id) > 0; }

    // What a new game has at home, to try things with.
    static Json firstHome(const LootData& data);
    // The same with these guns and rounds for them before everything else, so they are what you take: "gaff,donkey:3" (level III).
    static Json withGuns(const LootData& data, const Json& home, const std::string& guns);
    // The gear you would set out with, and what stays.
    static Pack ownKit(const LootData& data, const Json& home, Json* stays = nullptr);
    static Pack freeKit(const LootData& data) { return freeKit(data, data.rules.freeKit); }
    static Pack freeKit(const LootData& data, const std::vector<LootRules::KitItem>& things);
    // Whether you went out on the raid you are in with it.
    static bool withFreeKit(const LootData& data, const RaidProfile& p);

    std::vector<RaidEvent> events; // the caller empties them

private:
    // The ground as it is at the start, on this difficulty and with this deal, with no raid yet. `more`: who came later.
    void prepare(Difficulty d, std::optional<RaidDeal> deal, const std::vector<Post>& more = {});
    void lay(const std::vector<Post>& more = {});
    void follow(bool jump = false); // the tide
    void supply();                  // pack to simulation
    void useUp();                   // and what was used, out of the pack
    bool takePart(int gun, GunSlot slot, const std::string& id, std::string* why);
    Stack* gunInKit(int gun);
    Stack* vestOn(float* points = nullptr); // null: you wear none
    void takeEvents();
    std::vector<RaidPart> parts() const;

    Tuning& m_tuning;
    Tuning m_base; // before the difficulty
    const RaidRules& m_rules;
    const LootData& m_data;
    LandRef m_written, m_land; // as it is written down, and as it is in this raid
    RaidPlan m_plan;
    RaidMap m_map;
    std::optional<RaidDeal> m_deal;
    Happenings m_happenings;
    Sim m_sim;
    Loot m_loot;
    PackCarried m_carried;
    std::unique_ptr<RealTide> m_tide;
    std::unique_ptr<Raid> m_raid;
    std::optional<WorkMotion> m_control, m_settle;
    float m_startHealth = 0, m_approach = 0;
    SkillWork m_work;
    Sim::Supplies m_given;
};

} // namespace wl
