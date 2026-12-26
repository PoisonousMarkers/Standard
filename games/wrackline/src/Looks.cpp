#include "Looks.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {
constexpr std::array<const char*, kLookSlots> kIds{"helmet", "arms", "legs", "plates", "cloth", "marks"};
constexpr std::array<const char*, kLookSlots> kNames{"Helmet", "Arms", "Legs", "Plates", "Cloth", "Marks and lights"};
constexpr int kMostPrice = 1'000'000;

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }

LookSlot slotOf(const std::string& id, bool colour) {
    for (size_t i = colour ? kLookParts : 0; i < (colour ? kLookSlots : kLookParts); ++i)
        if (id == kIds[i]) return static_cast<LookSlot>(i);
    wrong("\"" + id + "\" is not a slot for " + (colour ? "a colour" : "a part"));
}

vec3 colourOf(const std::string& text, const std::string& where) {
    if (text.size() != 7 || text[0] != '#' || text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) wrong(where + ": a colour is written like \"#A9A79E\"");
    const unsigned long n = std::stoul(text.substr(1), nullptr, 16);
    return vec3(static_cast<float>(n >> 16 & 255), static_cast<float>(n >> 8 & 255), static_cast<float>(n & 255)) / 255.0f;
}
float linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

LookChoice choiceOf(const Json& j, bool colour) {
    LookChoice c;
    c.slot = slotOf(j.at("slot").get<std::string>(), colour);
    c.id = j.at("id").get<std::string>();
    const std::string where = std::string(lookSlotId(c.slot)) + " \"" + c.id + "\"";
    for (const auto& [k, v] : j.items())
        if (k != "slot" && k != "id" && k != "name" && k != "price" && (colour ? k != "colour" && k != "shown" : k != "about" && k != "model")) wrong(where + " has an unknown entry \"" + k + "\"");
    c.name = j.at("name").get<std::string>();
    if (j.contains("price")) {
        if (!j["price"].is_number_integer() || j["price"].get<i64>() < 0 || j["price"].get<i64>() > kMostPrice) wrong(where + ": a price is a whole number");
        c.price = j["price"].get<int>();
    }
    if (!colour) {
        c.about = j.value("about", "");
        c.model = j.value("model", "");
        return c;
    }
    if (j.contains("colour")) {
        c.shown = colourOf(j["colour"].get<std::string>(), where);
        c.colour = vec3(linear(c.shown.r), linear(c.shown.g), linear(c.shown.b));
    } else c.shown = colourOf(j.at("shown").get<std::string>(), where);
    return c;
}

void wear(Dress& d, const LookChoice& c) {
    const auto s = static_cast<size_t>(c.slot);
    if (s < kLookParts) d.parts[s] = c.model, d.trim[s] = c.collection;
    else d.colours[s - kLookParts] = c.colour;
}
} // namespace

const char* lookSlotId(LookSlot s) { return kIds[static_cast<size_t>(s)]; }
const char* lookSlotName(LookSlot s) { return kNames[static_cast<size_t>(s)]; }

bool LookData::load(std::string* error) {
    const auto text = assets::readText("data/looks.json");
    if (text) return parse(*text, error);
    if (error) *error = "data/looks.json is missing";
    return false;
}

bool LookData::parse(const std::string& text, std::string* error) {
    try {
        const Json j = Json::parse(text, nullptr, true, true);
        LookData next;
        for (const Json& p : j.at("parts")) next.all.push_back(choiceOf(p, false));
        for (const Json& p : j.at("colours")) next.all.push_back(choiceOf(p, true));
        // A collection is six free choices. Saves still record each slot independently.
        for (const Json& set : j.value("collections", Json::array())) {
            const std::string id = set.at("id").get<std::string>();
            const Trim trim = id == "caisson" ? Trim::Caisson : id == "tern" ? Trim::Tern : id == "sounder" ? Trim::Sounder :
                              id == "shale" ? Trim::Shale : id == "bobbin" ? Trim::Bobbin : Trim::None;
            if (trim == Trim::None) wrong("unknown collection " + id);
            for (size_t s = 0; s < kLookSlots; ++s) {
                Json item{{"slot", kIds[s]}, {"name", set.at("name")}, {"id", id}};
                if (s < kLookParts) {
                    const std::string model = set.at(kIds[s]).get<std::string>();
                    const auto bases = next.of(static_cast<LookSlot>(s));
                    if (model.empty() || std::none_of(bases.begin(), bases.end(), [&](const LookChoice* c) { return c->model == model; }))
                        wrong("unknown foundation " + model);
                    item["model"] = model;
                    item["about"] = set.at("about");
                } else item["colour"] = set.at(kIds[s]);
                LookChoice c = choiceOf(item, s >= kLookParts);
                c.collection = trim;
                next.all.push_back(std::move(c));
            }
        }
        for (size_t s = 0; s < kLookSlots; ++s) {
            const auto of = next.of(static_cast<LookSlot>(s));
            if (of.empty() || of.front()->price > 0 || !of.front()->model.empty() || of.front()->colour) wrong(std::string(kIds[s]) + " has to begin with the suit's own, for free");
            std::set<std::string> ids;
            for (const LookChoice* c : of)
                if (c->id.empty() || !ids.insert(c->id).second) wrong(std::string(kIds[s]) + " has \"" + c->id + "\" twice");
        }
        all = std::move(next.all);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("looks.json: ") + e.what();
        return false;
    }
}

std::vector<const LookChoice*> LookData::of(LookSlot slot) const {
    std::vector<const LookChoice*> out;
    for (const LookChoice& c : all)
        if (c.slot == slot) out.push_back(&c);
    return out;
}

const LookChoice* LookData::find(LookSlot slot, std::string_view id) const {
    for (const LookChoice& c : all)
        if (c.slot == slot && c.id == id) return &c;
    return nullptr;
}

Dress dressFrom(const LookData& data, const std::string& text, std::string* error) {
    Dress d;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(',', at), text.size()), eq = text.find('=', at);
        const std::string slot = eq < end ? text.substr(at, eq - at) : "";
        const LookChoice* found = nullptr;
        if (slot == "set") {
            found = data.find(LookSlot::Helmet, text.substr(eq + 1, end - eq - 1));
            if (found && found->collection != Trim::None) {
                for (const LookChoice& c : data.all)
                    if (c.collection == found->collection) wear(d, c);
            } else found = nullptr;
        }
        for (size_t s = 0; s < kLookSlots && eq < end; ++s)
            if (slot == kIds[s]) found = data.find(static_cast<LookSlot>(s), text.substr(eq + 1, end - eq - 1));
        if (found && slot != "set") wear(d, *found);
        else if (!found && error) *error = "there is no look \"" + text.substr(at, end - at) + "\"";
        at = end + 1;
    }
    return d;
}

Dress dressFrom(const std::string& text) {
    LookData all;
    std::string error;
    if (text.empty()) return {};
    Dress d;
    if (all.load(&error)) d = dressFrom(all, text, &error);
    if (!error.empty()) SD_WARN("--looks: {}", error);
    return d;
}

// --- The wardrobe -----------------------------------------------------------------------------

const LookChoice& Wardrobe::worn(LookSlot slot) const {
    static const LookChoice kNone; // before any data is there
    if (const LookChoice* c = m_data.find(slot, m_worn[static_cast<size_t>(slot)])) return *c;
    const auto of = m_data.of(slot);
    return of.empty() ? kNone : *of.front();
}

Can Wardrobe::canPut(const LookChoice& c, const Town& town) const {
    if (owns(c) || town.money() >= c.price) return {};
    return {"Needs " + town.coins(c.price - town.money()) + " more"};
}

Can Wardrobe::put(const LookChoice& c, Town& town) {
    if (const Can can = canPut(c, town); !can) return can;
    if (!owns(c)) {
        town.earn(-c.price);
        m_owned.insert(key(c));
    }
    m_worn[static_cast<size_t>(c.slot)] = c.id;
    return {};
}

Dress Wardrobe::dress() const {
    Dress d;
    for (size_t s = 0; s < kLookSlots; ++s) wear(d, worn(static_cast<LookSlot>(s)));
    return d;
}

Dress Wardrobe::dress(const LookChoice& tried) const {
    Dress d = dress();
    wear(d, tried);
    return d;
}

Dress Wardrobe::previewSet(Trim set) const {
    Dress d = dress();
    for (const LookChoice& c : m_data.all)
        if (set != Trim::None && c.collection == set) wear(d, c);
    return d;
}

void Wardrobe::putSet(Trim set) {
    for (const LookChoice& c : m_data.all)
        if (set != Trim::None && c.collection == set) m_worn[static_cast<size_t>(c.slot)] = c.id;
}

void Wardrobe::startNew() {
    m_worn.fill({});
    m_owned.clear();
}

Json Wardrobe::save() const {
    Json on = Json::object();
    for (size_t s = 0; s < kLookSlots; ++s) on[kIds[s]] = worn(static_cast<LookSlot>(s)).id;
    return {{"worn", std::move(on)}, {"owned", m_owned}};
}

bool Wardrobe::load(const Json& j, std::string* error) {
    const auto bad = [&] {
        if (error) *error = "the looks are damaged";
        return false;
    };
    if (!j.is_object() || !j.contains("worn") || !j["worn"].is_object() || !j.contains("owned") || !j["owned"].is_array()) return bad();
    std::set<std::string> owned;
    std::array<std::string, kLookSlots> worn;
    for (const Json& k : j["owned"])
        if (!k.is_string()) return bad();
    for (const auto& [slot, id] : j["worn"].items())
        if (!id.is_string()) return bad();
    for (const LookChoice& c : m_data.all)
        for (const Json& k : j["owned"])
            if (k.get<std::string>() == key(c)) owned.insert(key(c));
    m_owned = std::move(owned);
    for (size_t s = 0; s < kLookSlots; ++s)
        if (j["worn"].contains(kIds[s]))
            if (const LookChoice* c = m_data.find(static_cast<LookSlot>(s), j["worn"][kIds[s]].get<std::string>()); c && owns(*c)) worn[s] = c->id;
    m_worn = std::move(worn);
    return true;
}

HomeFile::Section Wardrobe::section() {
    return {"looks", [this] { return save(); },
            [this](const Json& j, std::string* error) {
                if (!j.is_null()) return load(j, error);
                startNew();
                return true;
            },
            [this]() -> std::function<void()> { return [this, worn = m_worn, owned = m_owned] { m_worn = worn, m_owned = owned; }; }};
}

} // namespace wl
