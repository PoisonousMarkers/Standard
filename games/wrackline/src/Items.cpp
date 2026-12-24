#include "Items.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {

constexpr const char* kKeys[] = {"scrap", "part", "core", "mod", "power", "goods", "plan", "page", "gun", "ammo", "aid", "gadget", "tool", "key", "pack", "wear"};
constexpr const char* kNames[] = {"Scrap", "Part", "Robot core", "Gun mod", "Power", "Goods", "Plan", "Ledger page", "Gun", "Ammunition", "Aid", "Gadget", "Tool", "Key", "Pack", "Clothing"};
static_assert(std::size(kKeys) == static_cast<size_t>(ItemKind::Count) && std::size(kNames) == std::size(kKeys));

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

ItemKind kindOf(const std::string& key) {
    ItemKind k;
    if (!kindFrom(key, k)) wrong("there is no kind \"" + key + "\"");
    return k;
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

void checkMachines(const std::vector<ItemDef>& items, const std::map<std::string, Machine>& machines) {
    const auto find = [&](const std::string& id) { return std::find_if(items.begin(), items.end(), [&](const ItemDef& d) { return d.id == id; }); };
    for (const auto& [id, m] : machines) {
        if (const auto core = find(m.core); core == items.end() || core->kind != ItemKind::Core) wrong(id + " holds \"" + m.core + "\", which is not a core");
        for (const auto& [other, o] : machines)
            if (other < id && o.core == m.core && o.coreOf.empty() && m.coreOf.empty()) wrong(id + " and " + other + " hold the same core");
        for (const Salvage& s : m.parts)
            if (const auto part = find(s.item); part == items.end() || part->kind == ItemKind::Core) wrong(id + " has \"" + s.item + "\" among its parts, which is not an ordinary item");
    }
}

} // namespace

const char* kindName(ItemKind k) { return kNames[static_cast<size_t>(k)]; }
const char* kindKey(ItemKind k) { return kKeys[static_cast<size_t>(k)]; }
bool kindFrom(const std::string& key, ItemKind& out) {
    for (size_t i = 0; i < std::size(kKeys); ++i)
        if (key == kKeys[i]) {
            out = static_cast<ItemKind>(i);
            return true;
        }
    return false;
}

const ItemDef* LootData::find(const std::string& id) const {
    for (const ItemDef& d : items)
        if (d.id == id) return &d;
    return nullptr;
}

const ItemDef* LootData::saved(const std::string& id) const {
    if (const ItemDef* d = find(id)) return d;
    for (const ItemDef& d : items)
        if (std::find(d.was.begin(), d.was.end(), id) != d.was.end()) return &d;
    return nullptr;
}

float LootData::kg(const std::string& id) const {
    const ItemDef* d = find(id);
    return d ? d->kg : 0.0f;
}
std::vector<const Machine*> LootData::holding(const std::string& core) const {
    std::vector<const Machine*> all;
    for (const auto& [id, m] : machines)
        if (m.core == core) all.insert(m.coreOf.empty() ? all.begin() : all.end(), &m);
    return all;
}

const ItemDef* LootData::ammoFor(const std::string& gun) const {
    for (const ItemDef& d : items)
        if (d.kind == ItemKind::Ammo && std::find(d.guns.begin(), d.guns.end(), gun) != d.guns.end()) return &d;
    return nullptr;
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
            d.gun = i.value("gun", std::string());
            if (d.kind == ItemKind::Ammo || d.kind == ItemKind::Mod) { // "gun" for one, "guns" for several
                d.guns = i.value("guns", d.gun.empty() ? std::vector<std::string>() : std::vector<std::string>{d.gun});
                d.gun = d.guns.empty() ? std::string() : d.guns.front();
            }
            d.was = i.value("was", std::vector<std::string>());
            d.part = i.value("part", std::string());
            d.tier = i.value("tier", 0);
            d.family = i.value("family", std::string());
            d.fittedKg = i.value("fitted", 0.0f);
            d.slots = i.value("slots", 0);
            d.most = i.value("most", 0.0f);
            d.points = i.value("points", 0.0f);
            d.gain = i.value("gain", std::string());
            d.cost = i.value("cost", std::string());
            if (d.id.empty()) wrong("an item has no id");
            if ((d.kind == ItemKind::Mod || d.kind == ItemKind::Ammo) && d.gun.empty()) wrong(d.id + " is for no gun");
            if ((d.kind == ItemKind::Mod || d.kind == ItemKind::Wear) && d.part.empty()) wrong(d.id + " does not say where it goes: \"part\"");
            if (d.kind == ItemKind::Mod && (d.tier < 1 || d.tier > 4)) wrong(d.id + " needs a \"tier\" from 1 to 4");
            if (d.kind == ItemKind::Pack && (d.slots < 1 || d.slots > 25 || d.most <= 0.0f)) wrong(d.id + " needs 1 to 25 \"slots\" and a \"most\" in kg");
            if (const bool vest = d.kind == ItemKind::Wear && d.part == "vest"; vest ? !(d.points > 0.0f) : d.points != 0.0f)
                wrong(d.id + (vest ? " needs its \"points\": how much damage it takes" : " is no vest, so it has no \"points\""));
            if (d.kind == ItemKind::Gun && d.stack != 1) wrong(d.id + " is a gun, so its stack is 1");
            if (d.kg <= 0.0f) wrong(d.id + " weighs nothing");
            if (d.stack < 1) wrong(d.id + " needs a stack of at least 1");
            if (d.kind == ItemKind::Core && d.inCases) wrong(d.id + " is a core, which no case has");
            if (d.foundMin < 1 || d.foundMax < d.foundMin || d.foundMax > d.stack) wrong(d.id + ": \"found\" has to lie between 1 and its stack");
            if (std::any_of(read.begin(), read.end(), [&](const ItemDef& o) { return o.id == d.id; })) wrong(d.id + " is there twice");
            read.push_back(std::move(d));
        }
        if (read.empty()) wrong("there are no items");
        std::vector<std::string> fed, old;
        for (const ItemDef& d : read) {
            for (const std::string& gun : d.guns.empty() ? std::vector<std::string>{d.gun} : d.guns)
                if ((!gun.empty() || d.kind == ItemKind::Ammo) && std::none_of(read.begin(), read.end(), [&](const ItemDef& g) { return g.id == gun && g.kind == ItemKind::Gun; }))
                    wrong(d.id + " is for \"" + gun + "\", which is not a gun");
            for (const std::string& gun : d.kind == ItemKind::Ammo ? d.guns : std::vector<std::string>{}) // a gun fires one kind only, or its rounds could not be counted
                if (std::find(fed.begin(), fed.end(), gun) != fed.end()) wrong("the " + gun + " has two kinds of rounds");
                else fed.push_back(gun);
            for (const std::string& id : d.was)
                if (std::find(old.begin(), old.end(), id) != old.end() || std::any_of(read.begin(), read.end(), [&](const ItemDef& o) { return o.id == id; })) wrong(d.id + " was \"" + id + "\", which is something else");
                else old.push_back(id);
        }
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
        number("Item Search Time", r.itemTime, 0.0f);
        number("Case Heard From", r.openNoise, 0.0f);
        r.keepProgress = n.value("Case Keeps Progress", r.keepProgress);
        number("Wreck Heard From", r.searchNoise, 0.0f);
        whole("Fewest Cases", r.casesMin, 0);
        whole("Most Cases", r.casesMax, r.casesMin);
        whole("Fewest In A Case", r.stacksMin, 0);
        whole("Most In A Case", r.stacksMax, r.stacksMin);
        number("Mod In A Case", r.modChance, 0.0f);
        if (n.contains("Mod Tiers")) {
            const Json& shares = n["Mod Tiers"];
            if (!shares.is_array() || shares.size() != r.modTiers.size()) wrong("Mod Tiers needs four shares, for tier 1 to 4");
            float all = 0.0f;
            for (size_t i = 0; i < r.modTiers.size(); ++i) {
                r.modTiers[i] = shares[i].get<float>();
                if (r.modTiers[i] < 0.0f) wrong("Mod Tiers has a share below zero");
                all += r.modTiers[i];
            }
            if (all <= 0.0f) wrong("Mod Tiers are all zero");
        }
        if (n.contains("Labelled Mod Tiers")) {
            const Json& rows = n["Labelled Mod Tiers"];
            if (!rows.is_array() || rows.size() != r.labelledTiers.size()) wrong("Labelled Mod Tiers needs four rows, for places of tier 1 to 4");
            for (size_t i = 0; i < rows.size(); ++i) {
                if (!rows[i].is_array() || rows[i].size() != r.labelledTiers[i].size()) wrong("Labelled Mod Tiers needs three shares in each row, for tier 1 to 3");
                float all = 0.0f;
                for (size_t t = 0; t < rows[i].size(); ++t) {
                    const float share = r.labelledTiers[i][t] = rows[i][t].get<float>();
                    if (share < 0.0f) wrong("Labelled Mod Tiers has a share below zero");
                    all += share;
                }
                if (all <= 0.0f) wrong("Labelled Mod Tiers has a row of nothing");
            }
        }
        number("Core Luck", r.coreLuck, 0.0f);
        number("Reach", r.reach, 0.5f);
        whole("Storage Slots", r.storageSlots, 0);
        whole("Pocket Slots", r.pocketSlots, 0);
        number("Pocket Weight", r.pocketKg, 0.0f);
        const std::string kit = n.value("Kit Weight", std::string("on top"));
        if (kit == "on top") r.kitWeight = LootRules::KitWeight::OnTop;
        else if (kit == "inside") r.kitWeight = LootRules::KitWeight::Inside;
        else if (kit == "none") r.kitWeight = LootRules::KitWeight::None;
        else wrong("Kit Weight is \"on top\", \"inside\" or \"none\"");
        if (j.contains("free kit"))
            for (const Json& k : j["free kit"]) {
                r.freeKit.push_back({k.at("item").get<std::string>(), k.value("count", 1)});
                if (r.freeKit.back().count < 1 || std::none_of(items.begin(), items.end(), [&](const ItemDef& d) { return d.id == r.freeKit.back().item; }))
                    wrong("the free kit has \"" + r.freeKit.back().item + "\", which is not an item");
            }

        std::map<std::string, LootSite> where;
        for (const auto& [key, s] : j.at("sites").items()) {
            LootSite site;
            site.name = s.at("name").get<std::string>();
            for (const auto& [kind, share] : s.at("kinds").items()) {
                const float v = share.get<float>();
                if (v < 0.0f) wrong(key + " has a share below zero");
                site.kinds[kindOf(kind)] = v;
            }
            for (const Json& p : s.at("places")) { // [x, y, z, degrees], and what stands there unless it is a sealed case
                LootPlace place{{{p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>()}, math::radians(p.at(3).get<float>())}};
                if (p.size() > 4) place.piece = p.at(4).get<std::string>();
                if (!container(place.piece)) wrong(key + " has a \"" + place.piece + "\", which is not in containers.json");
                site.places.push_back(std::move(place));
            }
            if (s.contains("cases")) { // fewest and most
                site.casesMin = s["cases"].at(0).get<int>();
                site.casesMax = s["cases"].at(1).get<int>();
                if (site.casesMin < 0 || site.casesMax < site.casesMin) wrong(key + " has an odd number of cases");
            }
            where[key] = std::move(site);
        }
        std::map<std::string, Machine> broken;
        for (const auto& [id, b] : j.at("machines").items()) {
            Machine m;
            m.name = b.at("name").get<std::string>();
            m.coreOf = b.value("core of", m.coreOf);
            if (m.coreOf.empty()) m.core = b.at("core").get<std::string>();
            else if (b.contains("core")) wrong(id + " has a \"core\" and is \"core of\" another");
            m.coreChance = b.value("core chance", m.coreChance);
            m.openTime = b.value("open", m.openTime);
            const Json& size = b.at("size"); // whole, like a case's: across, up and along
            m.half = vec3(size.at(0).get<float>(), size.at(1).get<float>(), size.at(2).get<float>()) * 0.5f;
            if (m.name.empty()) wrong(id + " has no name");
            if (m.coreChance < 0.0f || m.coreChance > 1.0f) wrong(id + ": \"core chance\" lies between 0 and 1");
            if (m.openTime < 0.0f) wrong(id + ": \"open\" is too small");
            if (m.half.x <= 0.0f || m.half.y <= 0.0f || m.half.z <= 0.0f) wrong(id + " has no size");
            for (const Json& p : b.at("parts")) m.parts.push_back({p.at("item").get<std::string>(), p.value("chance", 1.0f)});
            if (m.parts.empty()) wrong(id + " has no parts, so its wreck could be empty");
            for (const Salvage& s : m.parts)
                if (s.chance < 0.0f || s.chance > 1.0f) wrong(id + ": the \"chance\" of " + s.item + " lies between 0 and 1");
            broken[id] = std::move(m);
        }
        for (auto& [id, m] : broken) {
            if (m.coreOf.empty()) continue;
            const auto from = broken.find(m.coreOf);
            if (from == broken.end() || !from->second.coreOf.empty()) wrong(id + " has the core of \"" + m.coreOf + "\", which has none of its own");
            m.core = from->second.core;
        }
        checkMachines(items, broken);
        std::map<std::string, std::vector<std::string>> words;
        if (j.contains("labels"))
            for (const auto& [word, ids] : j["labels"].items())
                for (const Json& i : ids) {
                    const std::string id = i.get<std::string>();
                    if (!id.starts_with("mods") && std::none_of(items.begin(), items.end(), [&](const ItemDef& d) { return d.id == id; })) wrong("the label \"" + word + "\" has \"" + id + "\", which is not an item");
                    words[word].push_back(id);
                }
        labels = std::move(words);
        rules = r;
        sites = std::move(where);
        machines = std::move(broken);
    });
}

bool LootData::load(std::string* error) {
    if (!loadContainers(containers, error)) return false;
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
