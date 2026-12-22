#include "gameplay/Loadout.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace sd {

namespace {

bool contains(const std::vector<std::string>& list, std::string_view s) { return std::find(list.begin(), list.end(), s) != list.end(); }

// A list of words; missing is an empty one. False if it is something else.
bool readWords(const Json& in, const char* key, std::vector<std::string>& out) {
    const auto it = in.find(key);
    if (it == in.end()) return true;
    if (!it->is_array()) return false;
    for (const Json& word : *it) {
        if (!word.is_string()) return false;
        out.push_back(word.get<std::string>());
    }
    return true;
}

bool readWord(const Json& in, const char* key, std::string& out) {
    const auto it = in.find(key);
    if (it == in.end()) return true;
    if (!it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

// "" or what is wrong with it.
std::string readPart(const Json& in, LoadoutPart& out) {
    if (!in.is_object()) return "is not an object";
    if (!readWord(in, "id", out.id) || !readWord(in, "gun", out.gun) || !readWord(in, "slot", out.slot) || !readWord(in, "name", out.name) ||
        !readWord(in, "model", out.model))
        return "id, gun, slot, name and model must be text";
    if (out.id.empty() || out.slot.empty()) return "needs an id and a slot";
    if (out.name.empty()) out.name = out.id;
    if (!readWords(in, "slots", out.slots) || !readWords(in, "gives", out.gives) || !readWords(in, "needs", out.needs) ||
        !readWords(in, "excludes", out.excludes))
        return "slots, gives, needs and excludes must be lists of text";
    if (contains(out.slots, out.slot)) return "brings the slot it sits in";
    const auto changes = in.find("changes");
    if (changes == in.end()) return {};
    if (!changes->is_array()) return "'changes' must be a list";
    for (const Json& c : *changes) {
        StatChange change;
        std::string op;
        if (!c.is_object() || !readWord(c, "stat", change.stat) || change.stat.empty()) return "has a change without a stat";
        if (!readWord(c, "op", op)) return "'" + change.stat + "': the op must be set, mul or add";
        if (op == "set") change.op = StatChange::Op::Set;
        else if (op == "mul") change.op = StatChange::Op::Multiply;
        else if (op == "add") change.op = StatChange::Op::Add;
        else return "'" + change.stat + "': the op must be set, mul or add";
        const auto value = c.find("value");
        if (value == c.end() || !value->is_number() || !std::isfinite(value->get<float>())) return "'" + change.stat + "' needs a number";
        change.value = value->get<float>();
        for (const StatChange& other : out.changes)
            if (other.stat == change.stat && other.op == StatChange::Op::Set && change.op == StatChange::Op::Set)
                return "sets '" + change.stat + "' twice";
        out.changes.push_back(std::move(change));
    }
    return {};
}

std::string label(const LoadoutPart& part) { return part.name.empty() ? part.id : part.name; }

bool provides(const LoadoutPart& part, const std::string& word) { return part.id == word || contains(part.gives, word); }

// Why `part` can't stay in `slot` of this loadout, looking at what it needs; "" if it can.
std::string missing(const LoadoutCatalogue& catalogue, const Loadout& loadout, const LoadoutPart& part, const std::string& slot) {
    if (part.slot != slot) return label(part) + " goes in the slot " + part.slot + ".";
    if (!part.gun.empty() && part.gun != loadout.gun) return label(part) + " is not made for this gun.";
    if (!contains(slotsOf(catalogue, loadout), slot)) return "There is no slot " + slot + " for " + label(part) + ".";
    for (const std::string& word : part.needs) {
        const bool there = std::any_of(loadout.parts.begin(), loadout.parts.end(), [&](const auto& entry) {
            const LoadoutPart* other = entry.first == slot ? nullptr : catalogue.find(entry.second);
            return other && provides(*other, word);
        });
        if (there) continue;
        const LoadoutPart* wanted = catalogue.find(word);
        return label(part) + " needs " + (wanted ? label(*wanted) : word) + ".";
    }
    return {};
}

// Why two fitted parts don't go together; "" if they do.
std::string clash(const LoadoutPart& a, const LoadoutPart& b) {
    const auto refuses = [](const LoadoutPart& x, const LoadoutPart& y) {
        return std::any_of(x.excludes.begin(), x.excludes.end(), [&](const std::string& word) { return provides(y, word); });
    };
    if (refuses(a, b) || refuses(b, a)) return label(a) + " doesn't go with " + label(b) + ".";
    for (const StatChange& x : a.changes)
        for (const StatChange& y : b.changes)
            if (x.stat == y.stat && x.op == StatChange::Op::Set && y.op == StatChange::Op::Set)
                return label(a) + " and " + label(b) + " both set " + x.stat + ".";
    return {};
}

// Takes off what has lost its slot or its need, until nothing more comes off.
void settle(const LoadoutCatalogue& catalogue, Loadout& loadout, std::vector<std::string>& removed) {
    for (bool again = true; again;) {
        again = false;
        for (auto it = loadout.parts.begin(); it != loadout.parts.end(); ++it) {
            const LoadoutPart* part = catalogue.find(it->second);
            if (part && missing(catalogue, loadout, *part, it->first).empty()) continue;
            removed.push_back(it->second);
            loadout.parts.erase(it);
            again = true;
            break;
        }
    }
}

// The loadout with the part on, or why not.
FitResult tryFit(const LoadoutCatalogue& catalogue, Loadout& loadout, std::string_view id) {
    FitResult result;
    const LoadoutPart* part = catalogue.find(id);
    if (!part) {
        result.why = "There is no part '" + std::string(id) + "'.";
        return result;
    }
    if (const auto old = loadout.parts.find(part->slot); old != loadout.parts.end()) {
        if (old->second == id) return result;
        result.removed.push_back(old->second);
    }
    loadout.parts[part->slot] = part->id;
    result.why = missing(catalogue, loadout, *part, part->slot);
    if (!result.why.empty()) return result;
    settle(catalogue, loadout, result.removed);
    // It can lose its own footing: it needed, or sat on, something that came off with the old part.
    if (const auto now = loadout.parts.find(part->slot); now == loadout.parts.end() || now->second != id) {
        result.why = label(*part) + " needs a part that comes off with the old one.";
        return result;
    }
    for (const auto& [slot, other] : loadout.parts) {
        if (slot == part->slot) continue;
        result.why = clash(*part, *catalogue.find(other));
        if (!result.why.empty()) return result;
    }
    return result;
}

} // namespace

// --- The file --------------------------------------------------------------------------

std::vector<std::string> LoadoutCatalogue::load(const Json& in) {
    slots.clear();
    limits.clear();
    parts.clear();
    std::vector<std::string> problems;
    if (!in.is_object()) return {"the list of parts must be a JSON object"};

    if (const auto it = in.find("slots"); it != in.end() && it->is_object()) {
        for (const auto& [gun, unused] : it->items())
            if (!readWords(*it, gun.c_str(), slots[gun])) problems.push_back("slots of '" + gun + "' must be a list of names");
    } else {
        problems.push_back("'slots' must say which slots each gun has");
    }
    if (const auto it = in.find("limits"); it != in.end()) {
        if (!it->is_object()) problems.push_back("'limits' must be an object");
        else
            for (const auto& [stat, range] : it->items()) {
                vec2 r{0.0f};
                if (fromJson(range, r) && r.x <= r.y) limits[stat] = r;
                else problems.push_back("limits of '" + stat + "' must be [least, most]");
            }
    }
    const auto mods = in.find("mods");
    if (mods == in.end() || !mods->is_array()) {
        problems.push_back("'mods' must be a list of parts");
        return problems;
    }
    for (size_t i = 0; i < mods->size(); ++i) {
        LoadoutPart part;
        std::string problem = readPart((*mods)[i], part);
        if (problem.empty() && find(part.id)) problem = "there are two with this id";
        if (problem.empty() && !part.gun.empty() && slots.find(part.gun) == slots.end()) problem = "there is no gun '" + part.gun + "'";
        if (problem.empty()) parts.push_back(std::move(part));
        else problems.push_back("part " + (part.id.empty() ? std::to_string(i + 1) : "'" + part.id + "'") + ": " + problem);
    }
    // Slots and words can come from a part further down, so these are checked at the end.
    const auto anyPart = [&](const auto& test) { return std::any_of(parts.begin(), parts.end(), test); };
    std::erase_if(parts, [&](const LoadoutPart& part) {
        const bool own = std::any_of(slots.begin(), slots.end(), [&](const auto& gun) {
            return (part.gun.empty() || part.gun == gun.first) && contains(gun.second, part.slot);
        });
        if (own || anyPart([&](const LoadoutPart& p) { return contains(p.slots, part.slot); })) return false;
        problems.push_back("part '" + part.id + "': nothing has a slot '" + part.slot + "'");
        return true;
    });
    for (const LoadoutPart& part : parts)
        for (const std::string& word : part.needs)
            if (!anyPart([&](const LoadoutPart& p) { return provides(p, word); }))
                problems.push_back("part '" + part.id + "': no part gives '" + word + "'");
    return problems;
}

std::vector<std::string> LoadoutCatalogue::loadFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        load(Json::object());
        return {"can't read " + file.string()};
    }
    return load(Json::parse(in, nullptr, false, true));
}

const LoadoutPart* LoadoutCatalogue::find(std::string_view id) const {
    const auto it = std::find_if(parts.begin(), parts.end(), [&](const LoadoutPart& p) { return p.id == id; });
    return it == parts.end() ? nullptr : &*it;
}

std::vector<const LoadoutPart*> LoadoutCatalogue::partsFor(std::string_view gun, std::string_view slot) const {
    std::vector<const LoadoutPart*> out;
    for (const LoadoutPart& p : parts)
        if (p.slot == slot && (p.gun.empty() || p.gun == gun)) out.push_back(&p);
    return out;
}

std::vector<std::string> LoadoutCatalogue::unknownStats(const ComponentInfo& info) const {
    std::vector<std::string> out;
    const auto check = [&](const std::string& stat) {
        const Field* f = info.findField(stat);
        if ((!f || (f->type != FieldType::Int && f->type != FieldType::Float)) && !contains(out, stat)) out.push_back(stat);
    };
    for (const LoadoutPart& p : parts)
        for (const StatChange& c : p.changes) check(c.stat);
    for (const auto& [stat, unused] : limits) check(stat);
    return out;
}

// --- Fitting ---------------------------------------------------------------------------

std::vector<std::string> slotsOf(const LoadoutCatalogue& catalogue, const Loadout& loadout) {
    std::vector<std::string> out;
    if (const auto it = catalogue.slots.find(loadout.gun); it != catalogue.slots.end()) out = it->second;
    // Parts on parts: until nothing new turns up. A part only counts once its own slot is there.
    for (size_t i = 0; i < out.size(); ++i) {
        const auto fitted = loadout.parts.find(out[i]);
        const LoadoutPart* part = fitted == loadout.parts.end() ? nullptr : catalogue.find(fitted->second);
        if (!part) continue;
        for (const std::string& slot : part->slots)
            if (!contains(out, slot)) out.push_back(slot);
    }
    return out;
}

std::string whyNot(const LoadoutCatalogue& catalogue, const Loadout& loadout, std::string_view id) {
    Loadout trial = loadout;
    return tryFit(catalogue, trial, id).why;
}

FitResult fitPart(const LoadoutCatalogue& catalogue, Loadout& loadout, std::string_view id) {
    Loadout trial = loadout;
    FitResult result = tryFit(catalogue, trial, id);
    if (result) loadout = std::move(trial);
    else result.removed.clear();
    return result;
}

std::vector<std::string> removePart(const LoadoutCatalogue& catalogue, Loadout& loadout, std::string_view slot) {
    std::vector<std::string> removed;
    const auto it = loadout.parts.find(std::string(slot));
    if (it == loadout.parts.end()) return removed;
    removed.push_back(it->second);
    loadout.parts.erase(it);
    settle(catalogue, loadout, removed);
    return removed;
}

std::vector<std::string> repairLoadout(const LoadoutCatalogue& catalogue, Loadout& loadout) {
    std::vector<std::string> removed;
    settle(catalogue, loadout, removed);
    for (auto a = loadout.parts.begin(); a != loadout.parts.end(); ++a)
        for (auto b = std::next(a); b != loadout.parts.end();) {
            if (clash(*catalogue.find(a->second), *catalogue.find(b->second)).empty()) {
                ++b;
                continue;
            }
            removed.push_back(b->second); // the first of the two, by slot name, stays
            b = loadout.parts.erase(b);
        }
    settle(catalogue, loadout, removed);
    return removed;
}

// --- What it does ----------------------------------------------------------------------

float loadoutStat(const LoadoutCatalogue& catalogue, const Loadout& loadout, std::string_view stat, float standard) {
    float value = standard;
    bool changed = false;
    // Loadout::parts is sorted by slot, so rounding comes out the same whatever was fitted first.
    for (const StatChange::Op op : {StatChange::Op::Set, StatChange::Op::Multiply, StatChange::Op::Add})
        for (const auto& [slot, id] : loadout.parts) {
            const LoadoutPart* part = catalogue.find(id);
            if (!part) continue;
            for (const StatChange& c : part->changes) {
                if (c.op != op || c.stat != stat) continue;
                changed = true;
                if (op == StatChange::Op::Set) value = c.value;
                else if (op == StatChange::Op::Multiply) value *= c.value;
                else value += c.value;
            }
        }
    if (!changed) return standard;
    if (const auto it = catalogue.limits.find(stat); it != catalogue.limits.end()) value = std::clamp(value, it->second.x, it->second.y);
    return value;
}

void applyLoadout(const LoadoutCatalogue& catalogue, const Loadout& loadout, const ComponentInfo& info, void* object) {
    for (const Field& field : info.fields) {
        if (field.type != FieldType::Int && field.type != FieldType::Float) continue;
        const float before = field.type == FieldType::Int ? static_cast<float>(field.as<int>(object)) : field.as<float>(object);
        float after = loadoutStat(catalogue, loadout, field.name, before);
        if (after == before) continue;
        if (field.hasRange()) after = std::clamp(after, field.min, field.max);
        if (field.type == FieldType::Int) field.as<int>(object) = static_cast<int>(std::lround(after));
        else field.as<float>(object) = after;
    }
}

std::vector<std::string> showLoadout(const LoadoutCatalogue& catalogue, const Loadout& loadout, ModelParts& gun,
                                     const std::function<ModelRef(const std::string&)>& loadModel) {
    std::vector<std::string> nowhere;
    // slotsOf lists a part's own slots after the slot it sits in, so what carries comes first.
    for (const std::string& slot : slotsOf(catalogue, loadout)) {
        const auto it = loadout.parts.find(slot);
        const LoadoutPart* part = it == loadout.parts.end() ? nullptr : catalogue.find(it->second);
        const ModelRef model = part && !part->model.empty() ? loadModel(part->model) : nullptr;
        if (!model) {
            gun.empty(slot);
            continue;
        }
        const ModelParts* there = gun.fitted(slot);
        if (there && there->model == model) continue; // keeps its glow and what is on it
        if (!gun.fit(slot, model)) nowhere.push_back(slot);
    }
    return nowhere;
}

Json toJson(const Loadout& loadout) {
    Json parts = Json::object();
    for (const auto& [slot, id] : loadout.parts) parts[slot] = id;
    return Json{{"gun", loadout.gun}, {"parts", std::move(parts)}};
}

Loadout loadoutFromJson(const Json& in) {
    Loadout out;
    if (!in.is_object()) return out;
    readWord(in, "gun", out.gun);
    if (const auto parts = in.find("parts"); parts != in.end() && parts->is_object())
        for (const auto& [slot, id] : parts->items())
            if (id.is_string()) out.parts[slot] = id.get<std::string>();
    return out;
}

} // namespace sd
