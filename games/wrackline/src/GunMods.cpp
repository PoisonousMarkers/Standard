#include "GunMods.h"
#include <algorithm>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {

constexpr const char* kSlotNames[] = {"barrel", "magazine", "sight", "stock"};
constexpr const char* kAimedView = "Aimed View";
constexpr const char* kWeight = "Weight";
constexpr float kViewMin = 15.0f, kViewMax = 70.0f; // degrees, as the Aiming Field Of View slider

// The same description weapons.json is read with, so the names can't drift apart.
const ComponentInfo& weaponInfo() {
    static const ComponentInfo* info = [] {
        Tuning t;
        for (const TuningSection& s : tuningSections(t))
            if (s.name == weaponName(kHalyard)) return s.info;
        throw std::logic_error("weapons.json has no HALYARD");
    }();
    return *info;
}

const Field* weaponField(const std::string& stat) {
    for (const Field& f : weaponInfo().fields)
        if (f.name == stat && (f.type == FieldType::Float || f.type == FieldType::Int)) return &f;
    return nullptr;
}

std::optional<vec2> rangeOf(const std::string& stat) {
    if (stat == kAimedView) return vec2(kViewMin, kViewMax);
    if (stat == kWeight) return vec2(0.0f, 100.0f);
    const Field* f = weaponField(stat);
    if (!f) return std::nullopt;
    return f->hasRange() ? vec2(f->min, f->max) : vec2(-INFINITY, INFINITY);
}

bool isStat(const std::string& s) { return s == kAimedView || s == kWeight || weaponField(s); }
bool isReload(const std::string& s) { return s == "Reload" || s == "Reload From Empty"; }

float read(GunNumbers& n, const std::string& stat) {
    if (stat == kAimedView) return n.aimedView;
    if (stat == kWeight) return n.weight;
    const Field* f = weaponField(stat);
    if (!f) return 0.0f;
    return f->type == FieldType::Int ? static_cast<float>(f->as<int>(&n.weapon)) : f->as<float>(&n.weapon);
}

void write(GunNumbers& n, const std::string& stat, float v) {
    if (stat == kAimedView) { n.aimedView = math::clamp(v, kViewMin, kViewMax); return; }
    if (stat == kWeight) { n.weight = std::max(v, 0.0f); return; }
    const Field* f = weaponField(stat);
    if (!f) return;
    if (f->hasRange()) v = math::clamp(v, f->min, f->max); // the slider's range, as for weapons.json
    if (f->type == FieldType::Int) f->as<int>(&n.weapon) = static_cast<int>(std::lround(v));
    else f->as<float>(&n.weapon) = v;
}

float limited(const GunModCatalog& catalog, bool shellByShell, const std::string& stat, float v) {
    for (const auto& l : catalog.limits) // those for reloads are for whole ones, not for a single round
        if (l.stat == stat && !(isReload(stat) && shellByShell)) v = math::clamp(v, l.min, l.max);
    return v;
}

// --- Reading the file: every helper throws what is wrong, in words ---

struct Mistake : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::string inQuotes(const std::string& s) { return "\"" + s + "\""; }

void onlyKeys(const Json& j, const std::string& where, std::initializer_list<const char*> known) {
    for (const auto& [key, value] : j.items())
        if (std::none_of(known.begin(), known.end(), [&](const char* k) { return key == k; })) throw Mistake(where + " has " + inQuotes(key) + ", which means nothing here");
}

const Json& need(const Json& j, const std::string& where, const char* key) {
    if (!j.contains(key)) throw Mistake(where + " has no " + inQuotes(key));
    return j[key];
}

std::string words(const Json& j, const std::string& where) {
    if (!j.is_string() || j.get<std::string>().empty()) throw Mistake(where + " must be a word in quotes");
    return j.get<std::string>();
}

float number(const Json& j, const std::string& where) {
    if (!j.is_number() || !std::isfinite(j.get<float>())) throw Mistake(where + " must be a number");
    return j.get<float>();
}

const Json& list(const Json& j, const std::string& where, size_t length = 0) {
    if (!j.is_array() || (length && j.size() != length)) throw Mistake(where + (length ? " must be a list of " + std::to_string(length) + " numbers" : " must be a list"));
    return j;
}

vec3 metres(const Json& j, const std::string& where, float min, float max) {
    list(j, where, 3);
    const vec3 v{number(j[0], where), number(j[1], where), number(j[2], where)};
    for (int i = 0; i < 3; ++i)
        if (v[i] < min || v[i] > max) throw Mistake(where + (min < 0.0f ? " is more than 1 m away" : " must be from 0 to 1 m each way"));
    return v;
}

int gunNamed(const std::string& name, const std::string& where) {
    for (int g = 0; g < kWeaponCount; ++g)
        if (name == weaponName(g)) return g;
    throw Mistake(where + " names a gun " + inQuotes(name) + ", which there is not");
}

GunSlot slotNamed(const std::string& name, const std::string& where) {
    for (size_t s = 0; s < kSlotCount; ++s)
        if (name == kSlotNames[s]) return static_cast<GunSlot>(s);
    throw Mistake(where + " names a slot " + inQuotes(name) + "; the slots are barrel, magazine, sight and stock");
}

// One entry for each gun.
template <typename Fn> void eachGun(const Json& j, const std::string& where, Fn fn) {
    if (!j.is_object()) throw Mistake(where + " must have an entry for each gun");
    for (const auto& [key, value] : j.items()) gunNamed(key, where);
    for (int g = 0; g < kWeaponCount; ++g) fn(g, need(j, where, weaponName(g)), where + " of " + weaponName(g));
}

GunMod::Change readChange(const Json& j, const std::string& where, const GunModCatalog& c) {
    if (!j.is_object()) throw Mistake(where + ": each change must be { \"stat\": ..., \"add\": ... }");
    GunMod::Change out;
    out.stat = words(need(j, where + ": a change", "stat"), where + ": \"stat\"");
    const std::string here = where + ": " + inQuotes(out.stat);
    if (!isStat(out.stat)) throw Mistake(here + " is not a number a mod can change; use the names in weapons.json, Aimed View or Weight");
    onlyKeys(j, here, {"stat", "set", "mul", "add", "only"});
    int ops = 0;
    for (const auto& [key, op] : {std::pair{"set", GunMod::Op::Set}, std::pair{"mul", GunMod::Op::Multiply}, std::pair{"add", GunMod::Op::Add}}) {
        if (!j.contains(key)) continue;
        ++ops;
        out.op = op;
        out.value = number(j[key], here + " " + key);
    }
    if (ops != 1) throw Mistake(here + " needs exactly one of set, mul and add");
    if (out.op == GunMod::Op::Multiply && out.value <= 0.0f) throw Mistake(here + " mul must be above 0");
    if (j.contains("only")) {
        if (j["only"] != "whole reload" || !isReload(out.stat)) throw Mistake(here + " \"only\" can be \"whole reload\", on Reload and Reload From Empty");
        out.wholeReload = true;
    }
    if (out.op == GunMod::Op::Set) {
        float lo = rangeOf(out.stat)->x, hi = rangeOf(out.stat)->y;
        for (const auto& l : c.limits)
            if (l.stat == out.stat) lo = std::max(lo, l.min), hi = std::min(hi, l.max);
        if (out.value < lo || out.value > hi) {
            char range[64];
            std::snprintf(range, sizeof(range), "%g to %g", static_cast<double>(lo), static_cast<double>(hi));
            throw Mistake(here + " is set outside its limits, " + range);
        }
    }
    return out;
}

GunMod readMod(const Json& j, size_t index, const GunModCatalog& c) {
    std::string where = "mod " + std::to_string(index + 1);
    if (!j.is_object()) throw Mistake(where + " must be { \"id\": ... }");
    GunMod m;
    m.id = words(need(j, where, "id"), where + " \"id\"");
    where = "mod " + inQuotes(m.id);
    if (c.find(m.id)) throw Mistake(where + " is there twice");
    onlyKeys(j, where, {"id", "gun", "guns", "slot", "name", "tier", "family", "gain", "cost", "muzzle", "eye", "changes"});
    m.name = words(need(j, where, "name"), where + " \"name\"");
    m.gain = words(need(j, where, "gain"), where + " \"gain\"");
    const float tier = number(need(j, where, "tier"), where + " \"tier\"");
    m.tier = static_cast<int>(tier);
    if (static_cast<float>(m.tier) != tier || m.tier < 1 || m.tier > kSpecialTier) throw Mistake(where + " \"tier\" is 1, 2, 3 or 4");
    m.family = m.tier == kSpecialTier ? m.id : words(need(j, where, "family"), where + " \"family\"");
    if (m.tier == kSpecialTier && j.contains("family")) throw Mistake(where + " is tier 4, the only one of its kind, so it has no \"family\"");
    if (m.tier == 1 && j.contains("cost")) throw Mistake(where + " is tier 1, which has no \"cost\"");
    if (m.tier > 1) m.cost = words(need(j, where, "cost"), where + " \"cost\"");
    if (j.contains("gun") == j.contains("guns")) throw Mistake(where + " needs either \"gun\", for one, or \"guns\", a list");
    if (j.contains("gun")) m.guns.push_back(gunNamed(words(j["gun"], where + " \"gun\""), where));
    else for (const Json& one : list(j["guns"], where + " \"guns\"")) {
        const int gun = gunNamed(words(one, where + " \"guns\""), where);
        if (m.isFor(gun)) throw Mistake(where + " has the " + weaponName(gun) + " twice in \"guns\"");
        m.guns.push_back(gun);
    }
    if (m.guns.empty()) throw Mistake(where + " is for no gun");
    m.gun = m.guns.front();
    m.slot = slotNamed(words(need(j, where, "slot"), where + " \"slot\""), where);
    for (const int gun : m.guns)
        if (!c.has(gun, m.slot)) throw Mistake(where + " is a " + slotName(m.slot) + ", but the " + weaponName(gun) + " has no slot for one");
    if ((m.slot == GunSlot::Barrel) != j.contains("muzzle")) throw Mistake(where + (m.slot == GunSlot::Barrel ? " is a barrel, so it needs \"muzzle\": metres the muzzle moves ahead" : " has \"muzzle\", which only barrels have"));
    if ((m.slot == GunSlot::Sight) != j.contains("eye")) throw Mistake(where + (m.slot == GunSlot::Sight ? " is a sight, so it needs \"eye\": where you look through" : " has \"eye\", which only sights have"));
    if (j.contains("muzzle")) {
        const Json& all = j["muzzle"]; // one number, or one for each of its guns
        if (all.is_object())
            for (const auto& [name, value] : all.items())
                if (!m.isFor(gunNamed(name, where + " \"muzzle\""))) throw Mistake(where + " \"muzzle\" has the " + name + ", which is not one of its guns");
        for (const int gun : m.guns) {
            float& ahead = m.muzzle[static_cast<size_t>(gun)];
            ahead = number(all.is_object() ? need(all, where + " \"muzzle\"", weaponName(gun)) : all, where + " \"muzzle\"");
            if (std::abs(ahead) > 0.4f) throw Mistake(where + " \"muzzle\" is more than 0.4 m");
        }
    }
    if (j.contains("eye")) m.eye = metres(j["eye"], where + " \"eye\"", -1.0f, 1.0f);
    const Json& changes = list(need(j, where, "changes"), where + " \"changes\"");
    if (changes.empty()) throw Mistake(where + " changes nothing");
    for (const Json& one : changes) {
        m.changes.push_back(readChange(one, where, c));
        for (size_t i = 0; i + 1 < m.changes.size(); ++i)
            if (m.changes[i].stat == m.changes.back().stat) throw Mistake(where + " changes " + inQuotes(m.changes[i].stat) + " twice");
    }
    return m;
}

GunModCatalog readCatalog(const Json& j) {
    GunModCatalog c;
    const std::string file = "the file";
    onlyKeys(j, file, {"note", "slots", "seconds", "weight", "eye", "limits", "mods"});
    eachGun(need(j, file, "slots"), "\"slots\"", [&](int g, const Json& v, const std::string& where) {
        for (const Json& s : list(v, where)) {
            const GunSlot slot = slotNamed(words(s, where), where);
            if (c.has(g, slot)) throw Mistake(where + " has " + slotName(slot) + " twice");
            c.slots[static_cast<size_t>(g)].push_back(slot);
        }
    });
    const Json& seconds = need(j, file, "seconds");
    if (!seconds.is_object()) throw Mistake("\"seconds\" must be { \"barrel\": 6, ... }");
    for (const auto& [name, value] : seconds.items()) slotNamed(name, "\"seconds\"");
    for (size_t s = 0; s < kSlotCount; ++s) {
        c.seconds[s] = number(need(seconds, "\"seconds\"", kSlotNames[s]), std::string("\"seconds\" of ") + kSlotNames[s]);
        if (c.seconds[s] < 0.0f) throw Mistake("\"seconds\" can't be below 0");
    }
    eachGun(need(j, file, "weight"), "\"weight\"", [&](int g, const Json& v, const std::string& where) {
        c.weight[static_cast<size_t>(g)] = number(v, where);
        if (c.weight[static_cast<size_t>(g)] <= 0.0f) throw Mistake(where + " must be above 0");
    });
    eachGun(need(j, file, "eye"), "\"eye\"", [&](int g, const Json& v, const std::string& where) { c.eye[static_cast<size_t>(g)] = metres(v, where, -1.0f, 1.0f); });
    const Json& limits = need(j, file, "limits");
    if (!limits.is_object()) throw Mistake("\"limits\" must be { \"Swap Time\": [0.2, 0.8], ... }");
    for (const auto& [stat, v] : limits.items()) {
        const std::string where = "the limit of " + inQuotes(stat);
        if (!isStat(stat)) throw Mistake(where + ": there is no such number; use the names in weapons.json, Aimed View or Weight");
        list(v, where, 2);
        c.limits.push_back({stat, number(v[0], where), number(v[1], where)});
        if (c.limits.back().min >= c.limits.back().max) throw Mistake(where + " must go from low to high");
    }
    const Json& mods = list(need(j, file, "mods"), "\"mods\"");
    for (size_t i = 0; i < mods.size(); ++i) c.mods.push_back(readMod(mods[i], i, c));
    for (const GunMod& a : c.mods)
        for (const GunMod& b : c.mods) {
            if (&a >= &b || a.family != b.family) continue;
            if (a.guns != b.guns || a.slot != b.slot) throw Mistake("mods " + inQuotes(a.id) + " and " + inQuotes(b.id) + " are one family, so they go in the same place");
            if (a.tier == b.tier) throw Mistake("mods " + inQuotes(a.id) + " and " + inQuotes(b.id) + " are the same tier of one family");
        }
    // Two that can be on the gun together must not both `set` a number: there would be no telling which wins.
    for (const GunMod& a : c.mods)
        for (const GunMod& b : c.mods) {
            if (&a >= &b || a.slot == b.slot || std::none_of(a.guns.begin(), a.guns.end(), [&](int gun) { return b.isFor(gun); })) continue;
            for (const auto& x : a.changes)
                for (const auto& y : b.changes)
                    if (x.op == GunMod::Op::Set && y.op == GunMod::Op::Set && x.stat == y.stat)
                        throw Mistake("mods " + inQuotes(a.id) + " and " + inQuotes(b.id) + " can be fitted together and both set " + inQuotes(x.stat));
        }
    return c;
}

} // namespace

std::optional<vec2> numberRange(const std::string& stat) { return rangeOf(stat); }

const char* slotName(GunSlot s) { return s < GunSlot::Count ? kSlotNames[static_cast<size_t>(s)] : ""; }

const GunMod* GunModCatalog::find(std::string_view id) const {
    const auto it = std::find_if(mods.begin(), mods.end(), [&](const GunMod& m) { return m.id == id; });
    return it == mods.end() ? nullptr : &*it;
}

bool GunModCatalog::has(int gun, GunSlot slot) const {
    if (gun < 0 || gun >= kWeaponCount) return false;
    const auto& s = slots[static_cast<size_t>(gun)];
    return std::find(s.begin(), s.end(), slot) != s.end();
}

bool parseGunMods(GunModCatalog& out, const std::string& text, std::string* error) {
    // The parser would quietly keep the last of two equal keys, so they are looked for on the way.
    std::vector<std::vector<std::string>> open;
    std::string twice;
    const auto keys = [&](int, Json::parse_event_t event, Json& value) {
        if (event == Json::parse_event_t::object_start) open.emplace_back();
        if (event == Json::parse_event_t::object_end && !open.empty()) open.pop_back();
        if (event == Json::parse_event_t::key && !open.empty()) {
            const std::string key = value.get<std::string>();
            if (std::find(open.back().begin(), open.back().end(), key) != open.back().end() && twice.empty()) twice = key;
            open.back().push_back(key);
        }
        return true;
    };
    const Json j = Json::parse(text, keys, false, true); // comments allowed
    try {
        if (!j.is_discarded() && !twice.empty()) throw Mistake(inQuotes(twice) + " is written twice in the same place");
        if (j.is_discarded() || !j.is_object()) throw Mistake("it is not valid JSON");
        out = readCatalog(j);
        return true;
    } catch (const Mistake& e) {
        if (error) *error = std::string("data/gun_mods.json was not applied: ") + e.what();
        return false;
    }
}

GunNumbers applyMods(const GunModCatalog& catalog, const GunNumbers& standard, std::span<const GunMod* const> mods) {
    GunNumbers out = standard;
    std::vector<std::string> touched;
    const auto used = [&](const GunMod::Change& c) { return !(c.wholeReload && standard.weapon.shellByShell); };
    for (const GunMod* m : mods)
        for (const auto& c : m->changes)
            if (used(c) && std::find(touched.begin(), touched.end(), c.stat) == touched.end()) touched.push_back(c.stat);
    for (const std::string& stat : touched) {
        float v = read(out, stat);
        for (const GunMod::Op op : {GunMod::Op::Set, GunMod::Op::Multiply, GunMod::Op::Add})
            for (const GunMod* m : mods)
                for (const auto& c : m->changes) {
                    if (c.stat != stat || c.op != op || !used(c)) continue;
                    if (op == GunMod::Op::Set) v = c.value;
                    else if (op == GunMod::Op::Multiply) v *= c.value;
                    else v += c.value;
                }
        write(out, stat, limited(catalog, standard.weapon.shellByShell, stat, v));
    }
    return out;
}

// --- As the player reads it ------------------------------------------------------------------

std::vector<SheetRow> gunSheet(const GunNumbers& n) {
    const WeaponTuning& w = n.weapon;
    const bool rounds = w.shellByShell;
    std::vector<SheetRow> s;
    const auto row = [&](const char* name, float value, const char* unit, int decimals, int better) { s.push_back({name, unit, value, decimals, better}); };
    row("Damage a shot", w.damage * static_cast<float>(w.pellets), "", 0, 1);
    row("Pellets", static_cast<float>(w.pellets), "", 0, 0);
    row("Shots a minute", 3600.0f / static_cast<float>(std::max(w.stepsBetweenShots, 1)), "", 0, 1);
    row("Magazine", static_cast<float>(w.magazine), "", 0, 1);
    row(rounds ? "Loading a round" : "Reload", w.reload, "s", 2, -1);
    row("Reload from empty", rounds ? w.reload * static_cast<float>(w.magazine) : w.reloadEmpty, "s", 2, -1);
    row("Full damage within", w.falloffStart, "m", 0, 1);
    row("Least damage beyond", w.falloffEnd, "m", 0, 1);
    row("Damage far away", w.falloffDamage * 100.0f, "%", 0, 1);
    row("Damage to plates", w.plateDamage * 100.0f, "%", 0, 1);
    row("Bullet speed", w.bulletSpeed, "m/s", 0, 1);
    row("Aimed spread", w.aimSpread, "°", 2, -1);
    row("Hip spread", w.hipSpread, "°", 1, -1);
    row("Spread a shot adds", w.spreadPerShot, "°", 2, -1);
    row("Most aimed spread", w.aimSpreadMax, "°", 1, -1);
    row("Recoil up", w.recoilUp, "°", 2, -1);
    row("Recoil sideways", w.recoilSide, "°", 2, -1);
    row("Time to aim", w.aimTime, "s", 2, -1);
    row("Swap time", w.swapTime, "s", 2, -1);
    row("Aimed view", n.aimedView, "°", 0, 0);
    row("Heard from", w.noise, "m", 0, -1);
    row("Weight", n.weight, "kg", 1, -1);
    return s;
}

std::string SheetChange::text() const {
    char b[96];
    std::snprintf(b, sizeof(b), "%s %.*f to %.*f%s%s", from.name.c_str(), from.decimals, static_cast<double>(from.value), from.decimals, static_cast<double>(to),
                  from.unit.empty() || from.unit == "°" || from.unit == "%" ? "" : " ", from.unit.c_str());
    return b;
}

std::vector<SheetChange> compare(const GunNumbers& from, const GunNumbers& to) {
    const std::vector<SheetRow> a = gunSheet(from), b = gunSheet(to);
    std::vector<SheetChange> out;
    for (size_t i = 0; i < a.size(); ++i) {
        const float d = b[i].value - a[i].value;
        if (std::abs(d) <= 1.0e-4f * std::max(std::abs(a[i].value), 1.0f)) continue;
        out.push_back({a[i], b[i].value, a[i].better * (d > 0.0f ? 1 : -1)});
    }
    return out;
}

// --- On the guns -------------------------------------------------------------------------------

void GunLoadout::setCatalog(GunModCatalog catalog) {
    m_catalog = std::move(catalog);
    for (int g = 0; g < kWeaponCount; ++g) {
        for (size_t s = 0; s < kSlotCount; ++s) {
            std::string& id = m_fitted[static_cast<size_t>(g)][s];
            if (!fits(g, static_cast<GunSlot>(s), id)) id.clear();
        }
        m_cache[static_cast<size_t>(g)].valid = false;
    }
}

const GunMod* GunLoadout::fitted(int gun, GunSlot slot) const {
    if (gun < 0 || gun >= kWeaponCount || slot >= GunSlot::Count) return nullptr;
    const std::string& id = m_fitted[static_cast<size_t>(gun)][static_cast<size_t>(slot)];
    return id.empty() ? nullptr : m_catalog.find(id);
}

bool GunLoadout::fits(int gun, GunSlot slot, std::string_view id) const {
    if (!m_catalog.has(gun, slot)) return false;
    if (id.empty()) return true;
    const GunMod* m = m_catalog.find(id);
    return m && m->isFor(gun) && m->slot == slot;
}

bool GunLoadout::fit(int gun, GunSlot slot, std::string_view id) {
    if (!fits(gun, slot, id)) return false;
    m_fitted[static_cast<size_t>(gun)][static_cast<size_t>(slot)] = id;
    m_cache[static_cast<size_t>(gun)].valid = false;
    return true;
}

std::vector<std::string> GunLoadout::ids() const {
    std::vector<std::string> out;
    for (const Slots& gun : m_fitted)
        for (const std::string& id : gun)
            if (!id.empty()) out.push_back(id);
    return out;
}

void GunLoadout::setLevels(GunLevels levels) {
    m_levels = std::move(levels);
    for (Cache& c : m_cache) c.valid = false;
}

void GunLoadout::setLevel(int gun, int level) {
    int& now = m_level[static_cast<size_t>(gun)];
    if (now == level) return;
    now = math::clamp(level, 1, kMostLevel);
    m_cache[static_cast<size_t>(gun)].valid = false;
}

bool GunLoadout::bare(int gun) const {
    if (level(gun) > 1) return false;
    const Slots& s = m_fitted[static_cast<size_t>(gun)];
    return std::all_of(s.begin(), s.end(), [](const std::string& id) { return id.empty(); });
}

GunNumbers GunLoadout::standard(int gun) const {
    const size_t g = static_cast<size_t>(gun);
    return {m_t->weapons[g], m_t->camera.aimFov, m_catalog.weight[g]};
}

GunNumbers GunLoadout::work(int gun, const Slots& slots) const {
    std::vector<const GunMod*> mods; // in the order of the slots, so the order of fitting can't matter
    for (const std::string& id : slots)
        if (const GunMod* m = id.empty() ? nullptr : m_catalog.find(id)) mods.push_back(m);
    // Its own numbers, then every level up to its own, then the parts, then the limits.
    GunNumbers n = standard(gun);
    std::vector<std::string> raised;
    for (int l = 2; l <= level(gun); ++l)
        for (const auto* changes : {&m_levels.step(l).all, &m_levels.step(l).gun[static_cast<size_t>(gun)]})
            for (const GunLevels::Change& c : *changes) {
                const float practice = c.stat == "Time To Aim" ? m_t->shooting.aimPractice : 1.0f; // the gun's own number has it already
                write(n, c.stat, c.set ? c.value * practice : read(n, c.stat) * c.value);
                raised.push_back(c.stat);
            }
    n = applyMods(m_catalog, n, mods);
    for (const std::string& stat : raised) write(n, stat, limited(m_catalog, n.weapon.shellByShell, stat, read(n, stat)));
    return n;
}

GunNumbers GunLoadout::numbers(int gun) const {
    if (bare(gun)) return standard(gun);
    Cache& c = m_cache[static_cast<size_t>(gun)];
    const GunNumbers now = standard(gun); // the sliders and weapons.json can change it at any time
    if (!c.valid || !(c.from == now)) c = {now, work(gun, m_fitted[static_cast<size_t>(gun)]), true};
    return c.to;
}

const WeaponTuning& GunLoadout::weapon(int gun) const {
    if (bare(gun)) return m_t->weapons[static_cast<size_t>(gun)];
    (void)numbers(gun);
    return m_cache[static_cast<size_t>(gun)].to.weapon;
}

GunNumbers GunLoadout::with(int gun, GunSlot slot, const GunMod* mod) const {
    Slots s = m_fitted[static_cast<size_t>(gun)];
    s[static_cast<size_t>(slot)] = mod ? mod->id : std::string();
    return work(gun, s);
}

float GunLoadout::muzzleAhead(int gun) const {
    const GunMod* barrel = fitted(gun, GunSlot::Barrel);
    return barrel ? barrel->muzzle[static_cast<size_t>(gun)] : 0.0f;
}

vec3 GunLoadout::eye(int gun) const {
    const GunMod* sight = fitted(gun, GunSlot::Sight);
    return sight && sight->eye ? *sight->eye : m_catalog.eye[static_cast<size_t>(gun)];
}

} // namespace wl
