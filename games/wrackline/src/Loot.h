#pragma once
// Loot in the world and in the hands: things lying on the ground, sealed supply cases, the wrecks of
// broken machines, and the pack. No devices and no screen, so tests can run it alone. It knows
// nothing of the raid or the robots: whoever runs it says where cases can stand, which machine broke,
// and passes on the noise it makes and the weight it adds.
#include "Pack.h"
#include "Robots.h" // Noise

namespace wl {

struct LootInput {
    vec3 feet{0.0f}, eye{0.0f}, forward{0, 0, -1}; // of the player; eye and forward of the camera
    bool use = false;     // pressed in this step
    bool able = true;     // alive, with your hands free
    int looking = -1;     // the case whose page is open: it is searched as long as that lasts
    bool afloat = false;  // one hand to swim: things can be picked up, cases need both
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
        // On a real layout: furniture to search, in the world's coordinates, instead of the places in loot.json.
        // Some of the supply cases are there, the higher tiers more often, and all of the rest.
        struct Place {
            Spot spot;
            std::string piece; // "loot_case", "loot_cabinet", "loot_crate", "loot_drawer"
            std::string label; // what is in it mostly: names from "labels" in loot.json, with commas
            int tier = 1;
        };
        std::vector<Place> places = {};
    };
    static vec3 pieceSize(const std::string& piece); // m, x y z; a supply case for one it doesn't know
    // A new raid: takes away what lies about and puts out the cases. The same seed and sites give the
    // same cases in the same places with the same things in them. The pack stays as it is.
    void start(u64 seed, const std::vector<Site>& sites);

    void step(const LootInput& in, float dt);
    // For a large map, once a frame: what is too far to be seen is not drawn. `zoom`: 1 without a sight.
    void show(const vec3& eye, float zoom);

    using Where = wl::Where; // Storage is at home, never here
    using Slot = wl::Slot;

    // --- The world ---
    struct Case {
        std::string site, name;
        Spot spot;
        bool sealed = true;   // shut; on a supply case the white light is on
        bool bag = false;     // left behind by someone, not a company case
        std::string machine;  // the wreck of one, as in loot.json; empty for the rest
        bool body = false;    // of a wreck: drawn here, because nothing else shows it
        std::string piece = "loot_case"; // or another box to open: a cabinet, a crate, a drawer
        Store holds;
        float progress = 0.0f; // s of opening, then of looking for the next thing
        int searched = 0;      // that many of its slots have been looked through
        // drawing
        Entity root = kNullEntity, lid = kNullEntity, lamp = kNullEntity; // lamp: of a wreck, its core
        Entity glow = kNullEntity;
        std::array<Entity, 2> doors{kNullEntity, kNullEntity}; // of a cabinet: left, right
        float lift = 0.0f; // 0 shut .. 1 up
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

    struct Target {
        enum class Type { None, Item, Case } type = Type::None;
        int index = -1;
    };
    const Target& target() const { return m_target; } // what the use key would work on
    // Once open a case is searched: its things turn up one after another, and only those can be taken.
    bool searching(const Case& c) const { return !c.sealed && c.searched < static_cast<int>(c.holds.slots.size()); }
    bool hidden(const Slot& s, int openCase) const; // there is something, and nobody has seen it yet
    float searchProgress(const Case& c) const;      // 0..1 of the next thing
    bool holdsCore(const Case& c) const;             // a wreck with one glows until it is taken out
    int opening() const { return m_opening; }         // which case is being opened, or -1
    float openProgress() const;                       // 0..1

    // Puts a stack on the ground, thrown gently along `forward`.
    void place(const Stack& s, const vec3& at, const vec3& velocity = vec3(0.0f));
    // An open bag with things in it, for the pack you lost. Gives its index among the cases.
    int leaveBag(const std::string& name, const Spot& where, const std::vector<Stack>& things);
    // Its wreck can be searched from now on, once for each id. Gives how many stacks are in it.
    int machineBroke(const BrokenMachine& m);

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
    // What came to you out of the world, from the ground or out of a case; below 0: what you put into a case. Not
    // what you move about in your pack. The caller empties it too.
    std::vector<Stack> came;

private:
    void clearWorld();
    void fill(Case& c, const LootSite& site, Dice dice) const;
    void furnish(const Site& s, const LootSite& site); // a site with places of its own
    void fillPlace(Case& c, const Site::Place& p, const LootSite& site, Dice dice) const;
    void put(Case& c, const std::vector<const ItemDef*>& pool, Dice& dice) const;
    void putMod(Case& c, const std::array<float, 4>& shares, Dice& dice) const;
    std::vector<const ItemDef*> labelled(const std::string& label) const;
    void build(Case& c);  // body, look and light
    void buildWreck(Case& c);
    void showCore(Case& c);
    Entity addBox(const Case& c, const vec3& at, const vec3& size, const quat& turn, u32 colour);
    Entity addModel(const Case& c, const std::string& name, const Transform& where);
    const Machine* machineOf(const Case& c) const; // null: not a wreck
    vec3 halfOf(const Case& c) const;
    float timeFor(const Case& c) const; // s to open it
    bool fromModel(Case& c, const struct Prop& model);
    void shine(Case& c);  // the light that falls out of its lamp
    void dress(Case& c);  // lamp and lid as they should be now
    void spawn(Item& i, const Transform& where, const vec3& velocity);
    void pickUp(int index);
    void changedHands(const std::string& item, int count, Where from, Where to); // for `came`
    void stopOpening();
    void search(float dt);
    void skipEmpty(Case& c) const; // nobody looks for nothing
    Target find(const LootInput& in) const;
    bool clear(const vec3& from, const vec3& to, Entity except) const;

    World& m_world;
    PhysicsWorld& m_physics;
    const Art& m_art;
    const LootData& m_data;
    Navigation* m_nav;
    std::vector<Case> m_cases;
    std::vector<Item> m_ground;
    std::vector<std::string> m_broken; // machines that have left a wreck
    LootInput m_in; // of the last step
    Target m_target;
    int m_opening = -1;
    u64 m_seed = 0;
};

} // namespace wl
