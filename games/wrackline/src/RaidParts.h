#pragma once
// What a raid needs from the parts of the game that other people build: the tide, the things you
// carry, and whatever else has to be put back when a raid is resumed. The raid only knows these
// interfaces. The stand-ins below fill them until the real tide and the real pack are there.
#include "RaidRules.h"
#include <memory>
#include <optional>
#include <random>

namespace wl {

inline constexpr double kNever = 1.0e9; // seconds

// Water height over a raid. A function of the raid's clock and nothing else, so stopping the
// clock stops the sea, and a saved clock brings the same water back.
class RaidTide {
public:
    virtual ~RaidTide() = default;
    virtual float height(double seconds) const = 0; // metres
    // When the water next comes up to `level`, looking from `from` on; kNever if it doesn't.
    virtual double reaches(float level, double from) const = 0;
};

// What comes home when a raid ends.
enum class Keeps {
    All,         // you got out
    PouchAndOwn, // the dry pouch and what you set out with, but nothing found on the way
    Pouch        // only the dry pouch
};

// Everything you have on you. What is in it is the pack's own business: the raid passes things
// round as a JSON list with one entry for each, joins two such lists, and never looks into one.
class Carried {
public:
    virtual ~Carried() = default;
    virtual void clear() = 0;
    virtual bool useUp(const std::string& id) = 0;    // one of them; false if there is none
    virtual int count(const std::string& id) const = 0;
    // A lost pack that was found again. Returns what did not fit (an empty list if all did).
    virtual Json add(const Json& things) = 0;
    // The end of a raid: takes what comes home out and returns it. The free kit is handed back,
    // so it is in neither this nor in rest().
    virtual Json takeHome(Keeps keeps) = 0;
    virtual Json rest() = 0;                          // takes out all that is left: lost
    virtual std::vector<std::string> describe(const Json& things) const = 0; // a line each, for the summary
    virtual bool readable(const Json& things) const = 0; // asked when a file is loaded, not when it is too late

    virtual Json save() const = 0;
    virtual bool load(const Json& j) = 0;             // false, and unchanged, if it can't be read
};

// Anything else that has to be as it was when a raid is resumed: the player, the machines, what
// has been taken. `load` gets what `save` gave and says if it could use it.
struct RaidPart {
    std::string name;
    std::function<Json()> save;
    std::function<bool(const Json&)> load;
    bool later = false; // came after the first saves: one that has none can still be read
};

// --- Small helpers for save() and load(). Exact: a float comes back bit for bit. ---
Json toSave(const vec3& v);
bool fromSave(const Json& j, vec3& out);
template <typename T> bool fromSave(const Json& j, const char* key, T& out) {
    const auto it = j.find(key);
    if (it == j.end()) return false;
    if constexpr (std::is_same_v<T, vec3>) return fromSave(*it, out);
    else if constexpr (std::is_same_v<T, bool>) {
        if (!it->is_boolean()) return false;
        out = it->template get<bool>();
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (!it->is_string()) return false;
        out = it->template get<std::string>();
    } else {
        if (!it->is_number()) return false;
        out = it->template get<T>();
    }
    return true;
}
std::string saveRandom(const std::mt19937& rng);
bool loadRandom(const std::string& text, std::mt19937& rng);

// --- Stand-ins --------------------------------------------------------------------------------

// The curve on board 02.
class StandInTide : public RaidTide {
public:
    StandInTide(const RaidTimes& t, const TideShape& shape) : m_t(t), m_shape(shape) {}
    float height(double seconds) const override;
    double reaches(float level, double from) const override;

private:
    RaidTimes m_t;
    TideShape m_shape;
};

// A list of names and numbers. No weight, no slots and no limit: that is the real pack's work.
class StandInPack : public Carried {
public:
    enum class From { Own, Free, Found };
    struct Item {
        std::string id;
        int count = 1;
        From from = From::Found;
        bool pouch = false;
        friend bool operator==(const Item&, const Item&) = default;
    };
    void put(Item item); // joins one of the same kind
    const std::vector<Item>& items() const { return m_items; }

    void clear() override { m_items.clear(); }
    bool useUp(const std::string& id) override;
    int count(const std::string& id) const override;
    Json add(const Json& things) override;
    Json takeHome(Keeps keeps) override;
    Json rest() override;
    std::vector<std::string> describe(const Json& things) const override;
    bool readable(const Json& things) const override;
    Json save() const override { return write(m_items); }
    bool load(const Json& j) override;

    static Json write(const std::vector<Item>& items);
    static bool read(const Json& j, std::vector<Item>& out);

private:
    std::vector<Item> m_items;
};

} // namespace wl
