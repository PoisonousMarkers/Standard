#pragma once
// Swappable gun parts: what each one changes (assets/data/gun_mods.json), which ones are on the
// guns, the numbers that come out, and the rules for fitting them. No screen and no world.
#include "GunLevels.h"
#include <optional>
#include <span>

namespace wl {

inline constexpr int kSpecialTier = 4;

enum class GunSlot { Barrel, Magazine, Sight, Stock, Count };
inline constexpr size_t kSlotCount = static_cast<size_t>(GunSlot::Count);
const char* slotName(GunSlot s); // "barrel", as in the file

// Everything a mod can change: the gun's numbers and two that weapons.json doesn't have.
struct GunNumbers {
    WeaponTuning weapon;
    float aimedView = 40.0f; // degrees, top to bottom
    float weight = 0.0f;     // kg
    friend bool operator==(const GunNumbers&, const GunNumbers&) = default;
};

// The lowest and highest a number of GunNumbers may be; none: there is no such number.
std::optional<vec2> numberRange(const std::string& stat);

struct GunMod {
    enum class Op { Set, Multiply, Add };
    struct Change {
        std::string stat; // named as in weapons.json, or "Aimed View" or "Weight"
        Op op = Op::Add;
        float value = 0.0f;
        bool wholeReload = false; // left out on a gun that loads one round at a time
    };
    std::string id, name;
    int gun = kHalyard;
    GunSlot slot = GunSlot::Barrel;
    int tier = 2;            // 1 to 3 of the same part, or kSpecialTier: the only one of its kind
    std::string family;      // the same for all tiers of one part
    std::vector<Change> changes;
    float muzzle = 0.0f;     // barrels: metres the muzzle moves ahead
    std::optional<vec3> eye; // sights: where the player looks through, in the gun's space (GunLine: grip at 0, barrel along -Z)
    std::string gain, cost;  // what it is good and bad for, in a few words; tier 1 has no cost

    std::string title() const { return tier < kSpecialTier ? name + " " + std::to_string(tier) : name; } // "Long barrel 2"
};

struct GunModCatalog {
    std::array<std::vector<GunSlot>, kWeaponCount> slots;
    std::vector<GunSlot> field;   // slots that can be changed away from the bench
    float fieldTime = 4.0f;       // seconds, standing still
    std::array<float, kWeaponCount> weight{};
    std::array<vec3, kWeaponCount> eye{};
    struct Limit { std::string stat; float min = 0.0f, max = 0.0f; };
    std::vector<Limit> limits;
    std::vector<GunMod> mods;

    const GunMod* find(std::string_view id) const; // null: no such mod
    bool has(int gun, GunSlot slot) const;
    bool inTheField(GunSlot slot) const;
};

// Reads gun_mods.json. With any mistake in it `out` stays as it was and `error` says what is wrong and where.
bool parseGunMods(GunModCatalog& out, const std::string& text, std::string* error = nullptr);

// Every `set`, then every `mul`, then every `add`, then the limits. Numbers no mod touches stay exactly as they are.
GunNumbers applyMods(const GunModCatalog& catalog, const GunNumbers& standard, std::span<const GunMod* const> mods);

// One number as the player reads it, and whether more of it is good.
struct SheetRow {
    std::string name, unit;
    float value = 0.0f;
    int decimals = 0;
    int better = 0; // 1: higher, -1: lower, 0: a matter of taste
};
std::vector<SheetRow> gunSheet(const GunNumbers& n); // always the same rows in the same order for one gun
struct SheetChange {
    SheetRow from;
    float to = 0.0f;
    int verdict = 0; // 1 gain, -1 cost, 0 neither
    std::string text() const; // "Magazine 28 to 40"
};
std::vector<SheetChange> compare(const GunNumbers& from, const GunNumbers& to);

// Which parts are on the guns, and their levels. An empty slot has the standard part.
class GunLoadout {
public:
    explicit GunLoadout(const Tuning& t) : m_t(&t) {}
    // Fitted parts are looked up again by their id; one that is gone comes off.
    void setCatalog(GunModCatalog catalog);
    const GunModCatalog& catalog() const { return m_catalog; }
    void setLevels(GunLevels levels);
    const GunLevels& levels() const { return m_levels; }

    // You have two of this kind (-1: of none): the other one's parts, level and numbers are under kOtherGun.
    void setTwin(int gun);
    void turn();      // those two change numbers
    int kind(int gun) const { return gun == kOtherGun ? m_twin : gun; }
    int turned() const { return m_turned; } // how often they have

    int level(int gun) const { return m_level[static_cast<size_t>(gun)]; }
    void setLevel(int gun, int level); // 1 to kMostLevel

    const GunMod* fitted(int gun, GunSlot slot) const; // null: the standard part
    bool fits(int gun, GunSlot slot, std::string_view id) const; // "" is the standard part
    bool fit(int gun, GunSlot slot, std::string_view id);        // no questions of where and how long; false: doesn't fit
    std::vector<std::string> ids() const;                        // of all fitted parts, to save them

    // The gun as it is. Follows weapons.json while the game runs; at level I without mods it is that very entry.
    const WeaponTuning& weapon(int gun) const;
    GunNumbers numbers(int gun) const;
    GunNumbers with(int gun, GunSlot slot, const GunMod* mod) const; // the same gun with another part in one slot
    GunNumbers standard(int gun) const; // at level I with its own parts
    float muzzleAhead(int gun) const; // metres past the standard muzzle
    vec3 eye(int gun) const;          // in the gun's space

private:
    using Slots = std::array<std::string, kSlotCount>;
    GunNumbers work(int gun, const Slots& slots) const;
    bool bare(int gun) const;

    const Tuning* m_t;
    GunModCatalog m_catalog;
    GunLevels m_levels;
    std::array<int, kGunNumbers> m_level = [] {
        std::array<int, kGunNumbers> all{};
        all.fill(1);
        return all;
    }();
    std::array<Slots, kGunNumbers> m_fitted;
    struct Cache { GunNumbers from, to; bool valid = false; };
    mutable std::array<Cache, kGunNumbers> m_cache;
    int m_twin = -1, m_turned = 0;
};

// A part being changed away from the bench.
class PartChange {
public:
    void start(int gun, GunSlot slot, std::string id) { m_gun = gun, m_slot = slot, m_id = std::move(id), m_time = 0.0f; }
    void stop() { m_gun = -1; }
    void nowInHand(int gun) { m_gun = gun; } // the other of two has come up: it has the kind's own number now
    bool active() const { return m_gun >= 0; }
    bool step(float dt, float seconds) { return active() && (m_time += dt) >= seconds - 1.0e-4f; } // true: finished, the caller fits it
    float time() const { return m_time; }
    int gun() const { return m_gun; }
    GunSlot slot() const { return m_slot; }
    const std::string& id() const { return m_id; }

private:
    int m_gun = -1;
    GunSlot m_slot = GunSlot::Barrel;
    std::string m_id;
    float m_time = 0.0f;
};

} // namespace wl
