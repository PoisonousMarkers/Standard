#pragma once
// Loot in the world and in the hands: things lying on the ground, containers to open and search, the wrecks of
// broken machines, and the pack. No devices and no screen, so tests can run it alone. It knows
// nothing of the raid or the robots: whoever runs it says where containers can stand, which machine broke,
// and passes on the noise it makes and the weight it adds.
//
// Two things are kept apart. What a container looks like and how it opens is its kind, "crew_locker", out of
// containers.json. What it gives is up to its place: at a supply place there is only something in some raids, more
// often the higher its tier, with more in it and sometimes a gun mod; the rest is there every time.
#include "ContainerView.h"
#include "Pack.h"
#include "Robots.h" // Noise

namespace wl {

struct LootInput {
    vec3 feet{0.0f}, eye{0.0f}, forward{0, 0, -1}; // of the player; eye and forward of the camera
    bool use = false;     // pressed in this step
    bool able = true;     // alive, with your hands free
    int looking = -1;     // the case whose page is open: it is searched as long as that lasts
    bool afloat = false;  // one hand to swim: things can be picked up, containers need both
};

struct LootEvent {
    enum class Type { PickedUp, Dropped, CaseStarted, CaseStopped, CaseOpened, CaseLooked, ItemFound, NoRoom };
    Type type;
    vec3 at{0.0f};
    int index = -1; // of the case, for the case events
    std::string item; // ItemFound: what turned up
};

// A machine that has come apart. `id` has to be its own for the whole raid, also after loading.
struct BrokenMachine {
    std::string kind; // as in loot.json: "drover"
    std::string id;
    vec3 at{0.0f};
    float yaw = 0.0f;
    bool gone = false; // nothing of the robot stays to be seen, so the wreck needs a body of its own
};

class Loot {
public:
    // Either may be null: nothing is drawn without `art.cube`, and no way is blocked without `nav`.
    Loot(World& world, PhysicsWorld& physics, const Art& art, const LootData& data, Navigation* nav = nullptr);
    ~Loot() { clearWorld(); }
    Loot(const Loot&) = delete;
    Loot& operator=(const Loot&) = delete;

    struct Site {
        std::string id; // as in loot.json
        vec3 origin{0.0f}; // where that site's own ground is in this world
        // On a real layout: what there is to search, in the world's coordinates, instead of the places in loot.json.
        struct Place {
            Spot spot;
            std::string piece; // its kind: "crew_locker"
            std::string label; // what is in it mostly: names from "labels" in loot.json, with commas
            int tier = 1;
            bool supply = false; // only some of these are there in a raid
        };
        std::vector<Place> places = {};
        int more = 0; // so many supply places more, or less, have something in this raid
    };
    // A new raid: takes away what lies about and puts out the containers. The same seed and sites give the
    // same ones in the same places with the same things in them. The pack stays as it is.
    void start(u64 seed, const std::vector<Site>& sites);

    void step(const LootInput& in, float dt);
    // For a large map, once a frame: what is too far to be seen is not drawn. `zoom`: 1 without a sight.
    void show(const vec3& eye, float zoom);

    using Where = wl::Where; // Storage is at home, never here
    using Slot = wl::Slot;

    // --- The world ---
    struct Case { // a container, a bag or a wreck
        std::string site, name;
        Spot spot;
        bool sealed = true;   // nobody has opened it yet
        bool bag = false;     // left behind by someone
        std::string machine;  // the wreck of one, as in loot.json; empty for the rest
        bool body = false;    // of a wreck: drawn here, because nothing else shows it
        std::string piece;    // of a container: its kind in containers.json
        bool supply = false;  // it stands at a supply place, and counts in the report
        Store holds;
        float progress = 0.0f; // s of opening, then of looking for the next thing
        int searched = 0;      // that many of its slots have been looked through
        // drawing
        Entity root = kNullEntity;
        Entity core = kNullEntity, glow = kNullEntity; // of a wreck, and the light of it
        ContainerView view; // of a container
        float lift = 0.0f;  // how far it is open: 0 shut .. 1
        bool shown = true; // near enough, see show()
        u32 obstacle = 0;
    };
    struct Item {
        Stack stack;
        Entity entity = kNullEntity;
        vec3 from{0.0f}; // where it was let go
        bool shown = true;
    };
    const std::vector<Case>& cases() const { return m_cases; }
    const std::vector<Item>& ground() const { return m_ground; }
    vec3 position(const Item& i) const;
    const Container* kindOf(const Case& c) const; // null: a bag or a wreck
    vec3 middle(int index) const; // of a case, in the world

    struct Target {
        enum class Type { None, Item, Case } type = Type::None;
        int index = -1;
    };
    const Target& target() const { return m_target; } // what the use key would work on
    // Once open a case is searched: its things turn up one after another, and only those can be taken.
    struct Hands { float open = 1.0f, item = 1.0f; };
    Hands hands; // times what opening and searching take: practice
    float timeFor(const Case& c) const; // s to open it
    bool searching(const Case& c) const { return !c.sealed && c.searched < static_cast<int>(c.holds.slots.size()); }
    bool hidden(const Slot& s, int openCase) const; // there is something, and nobody has seen it yet
    float searchProgress(const Case& c) const;      // 0..1 of the next thing
    bool holdsCore(const Case& c) const;             // a wreck with one glows until it is taken out
    int opening() const { return m_opening; }         // which case is being opened, or -1
    float openProgress() const;                       // 0..1

    // Puts a stack on the ground, thrown gently along `forward`.
    void place(const Stack& s, const vec3& at, const vec3& velocity = vec3(0.0f));
    // One more container in the middle of a raid, filled like a supply place of the open flats: two of three stacks are what
    // its label says, the higher its tier the more. `stream` names its luck: the same one gives the same things.
    int add(const std::string& site, const Site::Place& place, const std::string& stream);
    // An open bag with things in it, for the pack you lost. Gives its index among the cases.
    int leaveBag(const std::string& name, const Spot& where, const std::vector<Stack>& things);
    // Its wreck can be searched from now on, once for each id. Gives how many stacks are in it.
    int machineBroke(const BrokenMachine& m);

    // --- Bad luck with cores ---
    // Wrecks in a row that had none, by machine, as it was when this raid began: each makes the chance of one a little better. It
    // doesn't change during a raid, so the order machines break in changes nothing, and the same seed and count give the same raid.
    // Set it before the first one breaks. It is not in save(): whoever keeps it from raid to raid still has it.
    std::map<std::string, int> coreless;
    std::map<std::string, int> corelessAfter() const; // as it is for the next raid; a machine that had one is not in it
    float coreChance(const std::string& machine) const; // in this raid

    // --- The hands ---
    Pack pack;
    Store* store(Where w, int openCase); // null when that case can't be reached into
    Stack at(const Slot& s, int openCase);
    int move(const Slot& from, const Slot& to, int count, int openCase);
    int drop(const Slot& from, int count, int openCase); // in front of you
    int moveAny(const Slot& from, Where to, int count, int openCase);
    bool nearCase(int index) const; // close enough to keep it open

    float carried() const { return pack.weight(m_data); } // kg, pouch included
    const LootData& data() const { return m_data; }
    u64 seed() const { return m_seed; }

    // --- Saving: the pack, everything on the ground, every case, and which machines have paid out ---
    Json save() const;
    // On a mistake it says why and changes nothing.
    bool load(const Json& j, std::string* error = nullptr);

    // Since the last call; the caller empties them.
    std::vector<LootEvent> events;
    std::vector<Noise> noises;
    std::string notice; // one line for the screen

private:
    void clearWorld();
    void fill(Case& c, const LootSite& site, Dice dice) const;
    void furnish(const Site& s, const LootSite& site); // a site with places of its own
    void fillPlace(Case& c, const Site::Place& p, const LootSite& site, Dice dice) const;
    void put(Case& c, const std::vector<const ItemDef*>& pool, Dice& dice, int tier = 0) const; // tier: of the place, for words that stand for gun parts
    const ItemDef& ofTier(const ItemDef& part, int place, Dice& dice) const;
    void putMod(Case& c, const std::array<float, 4>& shares, Dice& dice) const;
    std::vector<const ItemDef*> labelled(const std::string& label) const;
    void build(Case& c);  // body and look
    void buildWreck(Case& c);
    void showCore(Case& c);
    Entity addBox(const Case& c, const vec3& at, const vec3& size, const quat& turn, u32 colour);
    Entity addModel(const Case& c, const std::string& name, const Transform& where);
    const Machine* machineOf(const Case& c) const; // null: not a wreck
    vec3 halfOf(const Case& c) const;
    float itemTime() const { return m_data.rules.itemTime * hands.item; } // s to the next thing
    void dress(Case& c);  // parts, tag and lamp as they should be now
    void spawn(Item& i, const Transform& where, const vec3& velocity);
    void pickUp(int index);
    void stopOpening();
    void search(float dt);
    void skipEmpty(Case& c) const; // nobody looks for nothing
    Target find(const LootInput& in) const;
    std::pair<vec3, Entity> aimAt(const Case& c, const LootInput& in) const; // and its own body, if that is not in the way
    bool clear(const vec3& from, const vec3& to, Entity except) const;

    World& m_world;
    PhysicsWorld& m_physics;
    const Art& m_art;
    const LootData& m_data;
    Navigation* m_nav;
    std::vector<Case> m_cases;
    std::vector<Item> m_ground;
    std::vector<std::string> m_broken; // machines that have left a wreck
    std::map<std::string, int> m_without; // of each kind, how many of them had no core; -1: one had
    LootInput m_in; // of the last step
    Target m_target;
    int m_opening = -1;
    u64 m_seed = 0;
};

} // namespace wl
