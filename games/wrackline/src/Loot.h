#pragma once
// Loot in the world and in the hands: things lying on the ground, sealed supply cases, what broken
// machines leave behind, and the pack. No devices and no screen, so tests can run it alone. It knows
// nothing of the raid or the robots: whoever runs it says where cases can stand, which machine broke,
// and passes on the noise it makes and the weight it adds.
#include "Pack.h"
#include "Robots.h" // Noise

namespace wl {

struct LootInput {
    vec3 feet{0.0f}, eye{0.0f}, forward{0, 0, -1}; // of the player; eye and forward of the camera
    bool use = false;     // pressed in this step
    bool useHeld = false;
    bool able = true;     // alive, with your hands free
    bool afloat = false;  // one hand to swim: things can be picked up, cases need both
};

struct LootEvent {
    enum class Type { PickedUp, Dropped, CaseStarted, CaseStopped, CaseOpened, CaseLooked, NoRoom };
    Type type;
    vec3 at{0.0f};
    int index = -1; // of the case, for the case events
};

// A machine that has come apart. `id` has to be its own for the whole raid, also after loading.
struct BrokenMachine {
    std::string kind; // as in loot.json: "drover"
    std::string id;
    vec3 at{0.0f};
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

    // --- The world ---
    struct Case {
        std::string site, name;
        Spot spot;
        bool sealed = true;   // white light on
        bool bag = false;     // left behind by someone, not a company case
        std::string piece = "loot_case"; // the others are not sealed: you only look into them
        Store holds;
        float progress = 0.0f; // seconds of opening
        // drawing
        Entity root = kNullEntity, lid = kNullEntity, lamp = kNullEntity, glow = kNullEntity;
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
    int opening() const { return m_opening; }         // which case is being opened, or -1
    float openProgress() const;                       // 0..1

    // Puts a stack on the ground, thrown gently along `forward`.
    void place(const Stack& s, const vec3& at, const vec3& velocity = vec3(0.0f));
    // An open bag with things in it, for the pack you lost. Gives its index among the cases.
    int leaveBag(const std::string& name, const Spot& where, const std::vector<Stack>& things);
    // Parts of a machine fall out around it, once for each id. Gives how many stacks.
    int machineBroke(const BrokenMachine& m);

    // --- The hands ---
    Pack pack;
    using Where = wl::Where; // Storage is at home, never here
    using Slot = wl::Slot;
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
    void put(Case& c, const std::vector<const ItemDef*>& pool, Dice& dice) const;
    void putMod(Case& c, const std::array<float, 4>& shares, Dice& dice) const;
    std::vector<const ItemDef*> labelled(const std::string& label) const;
    void build(Case& c);  // body, look and light
    bool fromModel(Case& c, const struct Prop& model);
    void shine(Case& c);  // the light that falls out of its lamp
    void dress(Case& c);  // lamp and lid as they should be now
    void spawn(Item& i, const Transform& where, const vec3& velocity);
    void pickUp(int index);
    void stopOpening();
    Target find(const LootInput& in) const;
    bool clear(const vec3& from, const vec3& to, Entity except) const;

    World& m_world;
    PhysicsWorld& m_physics;
    const Art& m_art;
    const LootData& m_data;
    Navigation* m_nav;
    std::vector<Case> m_cases;
    std::vector<Item> m_ground;
    std::vector<std::string> m_broken; // machines that have been emptied
    LootInput m_in; // of the last step
    Target m_target;
    int m_opening = -1;
    u64 m_seed = 0;
};

} // namespace wl
