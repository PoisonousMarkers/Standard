#include "GunLevels.h"
#include "GunMods.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {

constexpr const char* kNames[] = {"I", "II", "III", "IV"};
static_assert(std::size(kNames) == kMostLevel);

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }
std::string quoted(const std::string& s) { return "\"" + s + "\""; }

// A key nobody reads is most likely a spelling mistake, and would otherwise do nothing without a word.
void only(const Json& j, const std::string& where, std::initializer_list<const char*> keys) {
    if (!j.is_object()) wrong(where + " has to be { ... }");
    for (const auto& [key, v] : j.items())
        if (std::none_of(keys.begin(), keys.end(), [&, &k = key](const char* known) { return k == known; })) wrong(where + " has " + quoted(key) + ", which means nothing here");
}
const Json& need(const Json& j, const std::string& where, const char* key) {
    if (!j.is_object() || !j.contains(key)) wrong(where + " has no " + quoted(key));
    return j[key];
}
int whole(const Json& j, const std::string& where, int least, int most) {
    if (!j.is_number_integer() || j < least || j > most) wrong(where + " has to be a whole number from " + std::to_string(least) + " to " + std::to_string(most));
    return j.get<int>();
}
int gunNamed(const std::string& name, const std::string& where) {
    for (int g = 0; g < kWeaponCount; ++g)
        if (name == weaponName(g)) return g;
    wrong(where + " names a gun " + quoted(name) + ", which there is not");
}

GunLevels::Cost cost(const Json& j, const std::string& where) {
    only(j, where, {"parts", "chits"});
    GunLevels::Cost c;
    c.money = whole(need(j, where, "chits"), where + ", \"chits\"", 0, 1'000'000);
    const Json& parts = need(j, where, "parts");
    if (!parts.is_object()) wrong(where + ", \"parts\" has to be { \"bolts\": 4, ... }");
    for (const auto& [item, n] : parts.items()) c.parts.push_back({item, whole(n, where + ", " + item, 1, 1'000'000)});
    if (c.parts.empty() && c.money == 0) wrong(where + " costs nothing");
    return c;
}

std::vector<GunLevels::Change> changes(const Json& j, const std::string& where, bool set) {
    if (!j.is_object() || j.empty()) wrong(where + " has to be { \"Reload\": 0.9, ... }");
    std::vector<GunLevels::Change> out;
    for (const auto& [stat, v] : j.items()) {
        const std::string here = where + ", " + quoted(stat);
        const auto range = numberRange(stat);
        if (!range) wrong(here + " is not a number of a gun; use the names in weapons.json");
        if (!v.is_number() || !std::isfinite(v.get<float>())) wrong(here + " has to be a number");
        const float n = v.get<float>();
        if (set && (n < range->x || n > range->y)) wrong(here + " is outside what weapons.json takes");
        if (!set && n <= 0.0f) wrong(here + " has to be above 0");
        out.push_back({stat, set, n});
    }
    return out;
}

GunLevels read(const Json& j) {
    GunLevels out;
    only(j, "the file", {"note", "tiers", "levels", "table", "cost"});
    const Json& tiers = need(j, "the file", "tiers");
    for (const auto& [name, t] : tiers.items()) out.tier[static_cast<size_t>(gunNamed(name, "\"tiers\""))] = whole(t, "the tier of " + name, 1, 4);
    for (int g = 0; g < kWeaponCount; ++g) need(tiers, "\"tiers\"", weaponName(g));
    const Json& levels = need(j, "the file", "levels");
    only(levels, "\"levels\"", {"II", "III", "IV"});
    for (size_t s = 0; s < out.steps.size(); ++s) {
        const std::string where = std::string("level ") + kNames[s + 1];
        const Json& l = need(levels, "\"levels\"", kNames[s + 1]);
        only(l, where, {"gun bench", "mul", "set, by gun"});
        GunLevels::Step& step = out.steps[s];
        if (l.contains("gun bench")) step.bench = whole(l["gun bench"], where + ", \"gun bench\"", 1, 100);
        if (l.contains("mul")) step.all = changes(l["mul"], where, false);
        if (l.contains("set, by gun")) {
            for (const auto& [name, c] : l["set, by gun"].items()) step.gun[static_cast<size_t>(gunNamed(name, where))] = changes(c, where + ", " + name, true);
        }
        for (int g = 0; g < kWeaponCount; ++g)
            if (step.all.empty() && step.gun[static_cast<size_t>(g)].empty()) wrong(where + " brings the " + weaponName(g) + " nothing");
    }
    out.table = cost(need(j, "the file", "table"), "\"table\"");
    const Json& costs = need(j, "the file", "cost");
    only(costs, "\"cost\"", {"1", "2", "3", "4"});
    for (size_t t = 0; t < out.costs.size(); ++t) {
        const std::string tier = std::to_string(t + 1), where = "the cost for tier " + tier;
        const Json& of = need(costs, "\"cost\"", tier.c_str());
        only(of, where, {"II", "III", "IV"});
        for (size_t s = 0; s < out.costs[t].size(); ++s) out.costs[t][s] = cost(need(of, where, kNames[s + 1]), where + ", level " + kNames[s + 1]);
    }
    return out;
}

} // namespace

const char* levelName(int level) { return level >= 1 && level <= kMostLevel ? kNames[level - 1] : ""; }

bool parseGunLevels(GunLevels& out, const std::string& text, std::string* error) {
    try {
        out = read(Json::parse(text, nullptr, true, true)); // comments allowed
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("data/gun_levels.json was not applied: ") + e.what();
        return false;
    }
}

} // namespace wl
