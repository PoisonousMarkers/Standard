#pragma once
// Guns (or anything else) with interchangeable parts that change how they behave: named slots,
// a list of the parts that exist, and what each changes. The numbers live in a JSON file of the
// game; the engine knows which part fits where and how changes add up.
//
//   LoadoutCatalogue catalogue;
//   for (const std::string& p : catalogue.loadFile(assets.resolve("data/gun-mods.json"))) SD_WARN("{}", p);
//   Loadout mine{"halyard"};
//   FitResult r = fitPart(catalogue, mine, "halyard_barrel_long");  // r.why says why not
//   WeaponTuning now = standardHalyard;                             // always from the standard numbers
//   applyLoadout(catalogue, mine, *components().find("Weapon"), &now); // by field name: "Damage", "Magazine"
//   showLoadout(catalogue, mine, world().get<ModelParts>(gun), [&](const std::string& path) { return renderer().loadModel(path); });
//
// The file:
//   { "slots":  {"halyard": ["barrel", "magazine", "sight"]},
//     "limits": {"Time To Aim": [0.1, 0.45]},
//     "mods": [{"id": "halyard_barrel_long", "gun": "halyard", "slot": "barrel", "name": "Long barrel",
//               "changes": [{"stat": "Aimed Spread", "op": "mul", "value": 0.6}],   // set, mul, add
//               "model": "models/barrel_long.glb",       // the rest is optional
//               "slots": ["muzzle"],                     // slots there are while it is fitted
//               "gives": ["threaded"],                   // words other parts can ask for or refuse
//               "needs": ["threaded"], "excludes": ["bipod"]}] }   // words, or ids of parts
#include "scene/ModelParts.h"
#include "scene/Reflection.h"
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace sd {

struct StatChange {
    enum class Op { Set, Multiply, Add };
    std::string stat; // the name of a field
    Op op = Op::Add;
    float value = 0.0f;
};

struct LoadoutPart {
    std::string id, gun, slot, name; // gun "": fits any gun with that slot
    std::vector<StatChange> changes;
    std::string model;
    std::vector<std::string> slots, gives, needs, excludes;
};

// What the player has fitted. Plain names, so it can go into a save game as it is.
struct Loadout {
    std::string gun;
    std::map<std::string, std::string> parts; // slot -> part id; a slot left out has the standard part
};
Json toJson(const Loadout& loadout);
Loadout loadoutFromJson(const Json& in);

class LoadoutCatalogue {
public:
    std::map<std::string, std::vector<std::string>, std::less<>> slots; // gun -> its own slots
    std::map<std::string, vec2, std::less<>> limits;                    // stat -> least, most
    std::vector<LoadoutPart> parts;

    // Replaces everything. Returns what was wrong; a part with a mistake in it is left out.
    std::vector<std::string> load(const Json& in);
    std::vector<std::string> loadFile(const std::filesystem::path& file);

    const LoadoutPart* find(std::string_view id) const;
    // The parts made for a slot of a gun, in the order of the file, for a menu.
    std::vector<const LoadoutPart*> partsFor(std::string_view gun, std::string_view slot) const;
    // Names of changed or limited stats that `info` has no int or float field for: misspelt ones.
    std::vector<std::string> unknownStats(const ComponentInfo& info) const;
};

// The slots of a gun as it is now, with those its fitted parts bring.
std::vector<std::string> slotsOf(const LoadoutCatalogue& catalogue, const Loadout& loadout);

// "" if the part can go on now, or the reason in a sentence. A part it would replace counts as gone.
std::string whyNot(const LoadoutCatalogue& catalogue, const Loadout& loadout, std::string_view id);

struct FitResult {
    std::string why;                  // not empty: nothing was changed
    std::vector<std::string> removed; // ids that came off: replaced, or left without their slot or need
    explicit operator bool() const { return why.empty(); }
};
FitResult fitPart(const LoadoutCatalogue& catalogue, Loadout& loadout, std::string_view id);
// Back to the standard part. Returns the ids that came off.
std::vector<std::string> removePart(const LoadoutCatalogue& catalogue, Loadout& loadout, std::string_view slot);
// Takes off whatever doesn't fit (any more): for a loadout from a save game or the network.
std::vector<std::string> repairLoadout(const LoadoutCatalogue& catalogue, Loadout& loadout);

// A stat with everything fitted: every "set", then every "mul", then every "add", then the limits.
// The order parts were fitted in never matters.
float loadoutStat(const LoadoutCatalogue& catalogue, const Loadout& loadout, std::string_view stat, float standard);
// The same for every int and float field of a described struct (ints rounded, a field's own range
// kept too). Fields that nothing changes stay exactly as they are. Start from the standard numbers
// every time: applied twice, changes count twice.
void applyLoadout(const LoadoutCatalogue& catalogue, const Loadout& loadout, const ComponentInfo& info, void* object);

// Puts the models of the fitted parts in their slots and empties the others. Parts without a model
// leave the gun's own piece showing. Returns the slots its model has no "slot_<name>" for.
std::vector<std::string> showLoadout(const LoadoutCatalogue& catalogue, const Loadout& loadout, ModelParts& gun,
                                     const std::function<ModelRef(const std::string&)>& loadModel);

} // namespace sd
