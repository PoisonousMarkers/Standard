#include "RaidSave.h"
#include "RaidLand.h"
#include "SaveVersion.h"
#include <algorithm>

namespace wl {

std::optional<vec3> RaidProfile::packAt(const RaidLand& destination, const RaidRules& rules) const {
    if (!pack) return {};
    if (ground == destination.key()) return pack->at;
    const auto map = destination.map();
    const vec3 start = destination.start().position;
    return map.wrack ? map.wrack(start, rules.times.wrackLine) : start;
}

std::optional<LostPack> RaidProfile::begin(const Carried& carried) {
    ++raids;
    setOut = carried.save();
    packThen = pack;
    return std::exchange(pack, std::nullopt);
}

void RaidProfile::finish(const RaidResult& r) {
    home.insert(home.end(), r.home.begin(), r.home.end());
    pack = r.pack;
    raid = setOut = Json();
    packThen.reset();
}

void RaidProfile::undo(Carried& carried) {
    if (carried.load(setOut)) { // the free kit is handed back
        const Json own = carried.takeHome(Keeps::All);
        home.insert(home.end(), own.begin(), own.end());
    }
    carried.clear();
    callOff();
}

void RaidProfile::callOff() {
    pack = std::exchange(packThen, std::nullopt);
    raid = setOut = Json();
    raids = std::max(raids - 1, 0);
}

Json RaidProfile::toJson() const {
    Json j = {{"raids", raids}, {"difficulty", static_cast<int>(difficulty)}, {"home", home}, {"pack", pack ? toSave(*pack) : Json()}, {"raid", raid},
            {"setOut", setOut}, {"packThen", packThen ? toSave(*packThen) : Json()}};
    if (ground != "grey") j["ground"] = ground; // saves from before there was another have none
    if (chart.is_object() && !chart.empty()) j["chart"] = chart; // the same
    return j;
}

namespace {
// The regular inventory readers already drop retired items. A profile can be saved again before
// its checkpoint or lost packs are opened, so clean their stored copies too. Slots are explicit.
bool removeLineGuns(Json& stacks) {
    if (!stacks.is_array()) return false;
    auto& entries = stacks.get_ref<Json::array_t&>();
    return std::erase_if(entries, [](const Json& s) { return s.contains("item") && s["item"] == "line_gun"; }) != 0;
}

void cleanPack(Json& pack) {
    for (const char* key : {"kit", "pack", "pouch"})
        if (pack.contains(key)) removeLineGuns(pack[key]);
}

void cleanCheckpoint(Json& checkpoint) {
    if (checkpoint.contains("carried")) cleanPack(checkpoint["carried"]);
    if (checkpoint.contains("raid") && checkpoint["raid"].contains("pack")) {
        Json& lost = checkpoint["raid"]["pack"];
        if (lost.contains("things") && removeLineGuns(lost["things"]) && lost["things"].empty()) lost = nullptr;
    }
    if (!checkpoint.contains("parts")) return;
    Json& parts = checkpoint["parts"];
    if (parts.contains("game") && parts["game"].is_object()) parts["game"].erase("line");
    if (!parts.contains("loot")) return;
    Json& loot = parts["loot"];
    cleanPack(loot);
    if (loot.contains("ground")) removeLineGuns(loot["ground"]);
    if (loot.contains("cases") && loot["cases"].is_array())
        for (Json& c : loot["cases"])
            if (c.contains("holds")) removeLineGuns(c["holds"]);
}
} // namespace

bool RaidProfile::fromJson(const Json& j, RaidProfile& out) {
    RaidProfile p;
    int difficulty = 0;
    if (!j.is_object() || !fromSave(j, "raids", p.raids) || !fromSave(j, "difficulty", difficulty) || !j.contains("home") || !j.contains("pack") || !j.contains("raid") ||
        !j.contains("setOut") || !j.contains("packThen"))
        return false;
    if (!j["home"].is_array()) return false;
    if (difficulty < 0 || difficulty >= static_cast<int>(Difficulty::Count)) return false;
    p.difficulty = static_cast<Difficulty>(difficulty);
    p.home = j["home"];
    p.raid = j["raid"];
    p.setOut = j["setOut"];
    if (j.contains("ground")) {
        if (!j["ground"].is_string()) return false;
        p.ground = j["ground"].get<std::string>();
    }
    if (j.contains("chart")) p.chart = j["chart"];
    if (!j["packThen"].is_null() && !fromSave(j["packThen"], p.packThen.emplace())) return false;
    if (!j["pack"].is_null() && !fromSave(j["pack"], p.pack.emplace())) return false;
    removeLineGuns(p.home);
    for (auto* pack : {&p.pack, &p.packThen})
        if (*pack && removeLineGuns((*pack)->things) && (*pack)->things.empty()) pack->reset();
    cleanPack(p.setOut);
    cleanCheckpoint(p.raid);
    out = std::move(p);
    return true;
}

Json saveCheckpoint(const Raid& raid, const Carried& carried, const std::vector<RaidPart>& parts) {
    Json j = {{"raid", raid.save()}, {"carried", carried.save()}, {"parts", Json::object()}};
    for (const RaidPart& p : parts) j["parts"][p.name] = p.save();
    return j;
}

bool loadCheckpoint(const Json& j, Raid& raid, Carried& carried, const std::vector<RaidPart>& parts, std::string* error) {
    const auto refuse = [&](const std::string& what) {
        if (error) *error = "The saved raid can't be resumed: " + what;
        return false;
    };
    if (!j.is_object() || !j.contains("raid") || !j.contains("carried") || !j.contains("parts") || !j["parts"].is_object()) return refuse("it is damaged");
    // Look before touching anything: a part that is missing is known without loading the others.
    for (const RaidPart& p : parts)
        if (!p.later && !j["parts"].contains(p.name)) return refuse("\"" + p.name + "\" is missing");
    if (!raid.load(j["raid"])) return refuse("its clock and exits don't fit this map");
    if (!carried.load(j["carried"])) return refuse("the pack can't be read");
    if (raid.lostPack() && !carried.readable(raid.lostPack()->things)) return refuse("your lost pack can't be read");
    for (const RaidPart& p : parts)
        if (j["parts"].contains(p.name) && !p.load(j["parts"][p.name])) return refuse("\"" + p.name + "\" can't be read");
    return true;
}

bool RaidStore::write(const RaidProfile& p, std::string* error, JobSystem* later) {
    const SaveVersion ours(m_saves, kVersion, 2);
    SaveData d;
    d.meta.gameVersion = kVersion;
    d.meta.dataOnly = true;
    d.meta.summary = p.inRaid() ? "In raid " + std::to_string(p.raids) : "At home after raid " + std::to_string(p.raids);
    d.game = p.toJson();
    if (later) {
        m_saves.writeLater(kSlot, std::move(d), *later);
        return true;
    }
    const SaveResult r = m_saves.write(kSlot, std::move(d));
    if (!r && error) *error = "Not saved: " + r.error;
    return r.ok();
}

bool RaidStore::read(RaidProfile& p, std::string* error) const {
    if (!m_saves.exists(kSlot)) return true;
    const SaveVersion ours(m_saves, kVersion, 2);
    SaveData d;
    const SaveResult r = m_saves.read(kSlot, d);
    if (r && RaidProfile::fromJson(d.game, p)) return true;
    if (error) *error = "The save can't be read: " + (r ? std::string("it is damaged") : r.error);
    return false;
}

} // namespace wl
