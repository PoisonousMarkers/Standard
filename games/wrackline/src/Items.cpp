#include "Items.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {

constexpr const char* kKeys[] = {"scrap", "part", "mod", "power", "goods", "plan", "page"};
constexpr const char* kNames[] = {"Scrap", "Part", "Gun mod", "Power", "Goods", "Plan", "Ledger page"};
static_assert(std::size(kKeys) == static_cast<size_t>(ItemKind::Count) && std::size(kNames) == std::size(kKeys));

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

ItemKind kindOf(const std::string& key) {
    for (size_t i = 0; i < std::size(kKeys); ++i)
        if (key == kKeys[i]) return static_cast<ItemKind>(i);
    wrong("there is no kind \"" + key + "\"");
}

// Runs `read` on the parsed text; anything it throws becomes the error.
template <typename Fn> bool guarded(const char* file, const std::string& text, std::string* error, Fn&& read) {
    try {
        read(Json::parse(text, nullptr, true, true)); // comments allowed
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("data/") + file + ": " + e.what();
        return false;
    }
}

void checkMachines(const std::vector<ItemDef>& items, const std::map<std::string, std::vector<Salvage>>& machines) {
    for (const auto& [machine, parts] : machines)
        for (const Salvage& s : parts)
            if (std::none_of(items.begin(), items.end(), [&](const ItemDef& d) { return d.id == s.item; })) wrong(machine + " drops \"" + s.item + "\", which is not an item");
}

} // namespace

const char* kindName(ItemKind k) { return kNames[static_cast<size_t>(k)]; }

const ItemDef* LootData::find(const std::string& id) const {
    for (const ItemDef& d : items)
        if (d.id == id) return &d;
    return nullptr;
}

float LootData::kg(const std::string& id) const {
    const ItemDef* d = find(id);
    return d ? d->kg : 0.0f;
}

bool LootData::parseItems(const std::string& text, std::string* error) {
    return guarded("items.json", text, error, [&](const Json& j) {
        std::vector<ItemDef> read;
        for (const Json& i : j.at("items")) {
            ItemDef d;
            d.id = i.at("id").get<std::string>();
            d.name = i.at("name").get<std::string>();
            d.kind = kindOf(i.at("kind").get<std::string>());
            d.kg = i.at("kg").get<float>();
            d.stack = i.at("stack").get<int>();
            if (i.contains("found")) {
                d.foundMin = i["found"].at(0).get<int>();
                d.foundMax = i["found"].at(1).get<int>();
            }
            d.inCases = i.value("cases", false);
            d.bulky = i.value("bulky", false);
            if (d.id.empty()) wrong("an item has no id");
            if (d.kg <= 0.0f) wrong(d.id + " weighs nothing");
            if (d.stack < 1) wrong(d.id + " needs a stack of at least 1");
            if (d.foundMin < 1 || d.foundMax < d.foundMin || d.foundMax > d.stack) wrong(d.id + ": \"found\" has to lie between 1 and its stack");
            if (std::any_of(read.begin(), read.end(), [&](const ItemDef& o) { return o.id == d.id; })) wrong(d.id + " is there twice");
            read.push_back(std::move(d));
        }
        if (read.empty()) wrong("there are no items");
        checkMachines(read, machines);
        items = std::move(read);
    });
}

bool LootData::parseLoot(const std::string& text, std::string* error) {
    return guarded("loot.json", text, error, [&](const Json& j) {
        LootRules r;
        const Json& n = j.at("rules");
        const auto whole = [&](const char* key, int& v, int least) {
            v = n.value(key, v);
            if (v < least) wrong(std::string(key) + " is too small");
        };
        const auto number = [&](const char* key, float& v, float least) {
            v = n.value(key, v);
            if (v < least) wrong(std::string(key) + " is too small");
        };
        whole("Pack Slots", r.packSlots, 1);
        whole("Pouch Slots", r.pouchSlots, 0);
        number("Pack Weight", r.packKg, 0.0f);
        number("Pouch Slot Weight", r.pouchSlotKg, 0.0f);
        r.weightIsLimit = n.value("Weight Is A Limit", r.weightIsLimit);
        number("Case Open Time", r.openTime, 0.0f);
        number("Case Heard From", r.openNoise, 0.0f);
        r.keepProgress = n.value("Case Keeps Progress", r.keepProgress);
        whole("Fewest Cases", r.casesMin, 0);
        whole("Most Cases", r.casesMax, r.casesMin);
        whole("Fewest In A Case", r.stacksMin, 0);
        whole("Most In A Case", r.stacksMax, r.stacksMin);
        number("Mod In A Case", r.modChance, 0.0f);
        number("Reach", r.reach, 0.5f);

        std::map<std::string, LootSite> where;
        for (const auto& [key, s] : j.at("sites").items()) {
            LootSite site;
            site.name = s.at("name").get<std::string>();
            for (const auto& [kind, share] : s.at("kinds").items()) {
                const float v = share.get<float>();
                if (v < 0.0f) wrong(key + " has a share below zero");
                site.kinds[kindOf(kind)] = v;
            }
            for (const Json& p : s.at("places"))
                site.places.push_back({{p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>()}, math::radians(p.at(3).get<float>())});
            where[key] = std::move(site);
        }
        std::map<std::string, std::vector<Salvage>> broken;
        for (const auto& [machine, parts] : j.at("machines").items())
            for (const Json& p : parts) broken[machine].push_back({p.at("item").get<std::string>(), p.value("chance", 1.0f)});
        checkMachines(items, broken);
        rules = r;
        sites = std::move(where);
        machines = std::move(broken);
    });
}

bool LootData::load(std::string* error) {
    const auto itemText = assets::readText("data/items.json"), lootText = assets::readText("data/loot.json");
    if (!itemText || !lootText) {
        if (error) *error = "data/items.json or data/loot.json is missing";
        return false;
    }
    return parseItems(*itemText, error) && parseLoot(*lootText, error);
}

// --- Chance -----------------------------------------------------------------------------------

Dice::Dice(u64 seed, const std::string& what) {
    u64 h = 14695981039346656037ull; // FNV-1a
    for (const char c : what) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    m_state = seed;
    m_state = next() ^ h;
}

u64 Dice::next() { // splitmix64
    m_state += 0x9E3779B97F4A7C15ull;
    u64 z = m_state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

float Dice::share() { return static_cast<float>(next() >> 40) * (1.0f / 16777216.0f); }

int Dice::between(int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + static_cast<int>(next() % static_cast<u64>(static_cast<i64>(hi) - lo + 1));
}

} // namespace wl
