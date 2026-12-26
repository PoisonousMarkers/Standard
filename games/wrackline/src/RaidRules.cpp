#include "RaidRules.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace wl {

namespace {

template <typename T, typename Fn> const ComponentInfo& describe(const char* name, Fn fn) {
    static const ComponentInfo info = [&] {
        ComponentInfo i;
        i.name = name;
        ComponentBuilder<T> b(i);
        fn(b);
        return i;
    }();
    return info;
}

FieldOptions range(float min, float max, float speed, const char* tip = "") {
    return {.min = min, .max = max, .speed = speed, .tooltip = tip};
}

const ComponentInfo& timesInfo() {
    using T = RaidTimes;
    return describe<T>("Raid", [](ComponentBuilder<T>& b) {
        b.field("Length", &T::length, range(60, 7200, 10, "Seconds. What the other times are measured on: how long a raid lasts is under Difficulty"))
            .field("Slack Water From", &T::slackFrom, range(1, 7200, 5, "Seconds"))
            .field("Flood From", &T::floodFrom, range(1, 7200, 5, "Seconds"))
            .field("Last Water From", &T::lastWaterFrom, range(1, 7200, 5, "Seconds"))
            .field("Last Horn", &T::lastHorn, range(1, 7200, 5, "Seconds"))
            .field("Skips From", &T::skipFrom, range(0, 7200, 5, "Seconds"))
            .field("Skips To", &T::skipTo, range(0, 7200, 5, "Seconds"))
            .field("Skip Wait", &T::skipWait, range(0, 300, 1, "Seconds"))
            .field("Skip Noise", &T::skipNoise, range(0, 1000, 5, "m"))
            .field("Skip Stays", &T::skipStays, range(1, 300, 1, "Seconds. Placeholder"))
            .field("Winch Heard Every", &T::winchEvery, range(0.5f, 60, 0.5f, "Seconds. Placeholder"))
            .field("Boat Depth", &T::boatDepth, range(0, 10, 0.1f, "m of water at the buoy"))
            .field("Boats To", &T::boatTo, range(0, 7200, 5, "Seconds: the last one leaves"))
            .field("Boat Wait", &T::boatWait, range(0, 300, 1, "Seconds"))
            .field("Boat Noise", &T::boatNoise, range(0, 1000, 5, "m"))
            .field("Boat Stays", &T::boatStays, range(1, 300, 1, "Seconds. Placeholder"))
            .field("Reach", &T::reach, range(0.5f, 10, 0.1f, "m. Placeholder"))
            .field("Boarding Distance", &T::boards, range(0.5f, 10, 0.1f, "m. Placeholder"))
            .field("Wrack Line", &T::wrackLine, range(-20, 40, 0.1f, "m: height your lost pack lies at. Placeholder"))
            .field("Sea Leaves The Pack", &T::seaLeavesPack)
            .field("Autosave Every", &T::autosaveEvery, range(5, 3600, 5, "Seconds. Placeholder"));
    });
}

const ComponentInfo& tideInfo() {
    using T = TideShape;
    return describe<T>("Tide", [](ComponentBuilder<T>& b) {
        b.field("Start", &T::start, range(-20, 40, 0.1f, "m"))
            .field("Low", &T::low, range(-40, 20, 0.1f, "m"))
            .field("High", &T::high, range(-20, 40, 0.1f, "m"));
    });
}

const ComponentInfo& difficultyInfo() {
    using D = DifficultyRules;
    return describe<D>("Difficulty", [](ComponentBuilder<D>& b) {
        b.field("Name", &D::name)
            .field("Raid Minutes", &D::minutes, range(1, 120, 0.5f))
            .field("Damage Taken", &D::damageTaken, range(0, 5, 0.05f, "Share"))
            .field("Notice Time", &D::noticeTime, range(0.05f, 5, 0.05f, "Share"))
            .field("When Down", &D::whenDown, enumNames({"Keep all but loot", "One raid to fetch it", "Lose it for good"}));
    });
}

constexpr const char* kSettingKeys[] = {"Calm", "Fair", "Spring"};

void read(const ComponentInfo& info, void* data, const Json& j) {
    if (!j.is_object()) return;
    fieldsFromJson(info, data, j, {});
    for (const Field& f : info.fields)
        if (f.hasRange() && f.type == FieldType::Float) f.as<float>(data) = math::clamp(f.as<float>(data), f.min, f.max);
}

} // namespace

RaidRules::RaidRules() {
    difficulties[0] = {"Calm Water", 32.0f, 0.6f, 1.5f, WhenDown::KeepAllButLoot};
    difficulties[1] = {"Fair Tide", 25.0f, 1.0f, 1.0f, WhenDown::OneRaidToFetch};
    difficulties[2] = {"Spring Tide", 20.0f, 1.3f, 0.75f, WhenDown::LoseForGood};
    freeKit = {{"gaff", 1}, {"bodkin", 1}, {"halyard_round", 120}, {"bodkin_round", 60}, {"bandage", 2}, {"small_pack", 1}};
}

RaidTimes RaidRules::timesFor(Difficulty d) const {
    RaidTimes t = times;
    const float k = rules(d).minutes * 60.0f / std::max(times.length, 1.0f);
    for (float* at : {&t.length, &t.slackFrom, &t.floodFrom, &t.lastWaterFrom, &t.lastHorn, &t.skipFrom, &t.skipTo, &t.boatTo}) *at *= k;
    return t;
}

bool parseRaidRules(RaidRules& r, const std::string& text, std::string* error) {
    const Json j = Json::parse(text, nullptr, false, true); // comments allowed
    const auto refuse = [&](const char* why) {
        if (error) *error = std::string("data/raid.json ") + why + ", so it was not applied";
        return false;
    };
    if (j.is_discarded() || !j.is_object()) return refuse("is not valid JSON");
    RaidRules next = r;
    read(timesInfo(), &next.times, j.value("Raid", Json()));
    read(tideInfo(), &next.tide, j.value("Tide", Json()));
    const Json settings = j.value("Difficulty", Json::object());
    for (size_t i = 0; i < kDifficulties; ++i)
        if (settings.is_object()) read(difficultyInfo(), &next.difficulties[i], settings.value(kSettingKeys[i], Json()));
    const RaidTimes& t = next.times;
    if (!(t.slackFrom < t.floodFrom && t.floodFrom < t.lastWaterFrom && t.lastWaterFrom < t.length)) return refuse("has the phases out of order");
    if (!(t.skipFrom < t.skipTo) || std::max({t.skipTo, t.boatTo, t.lastHorn}) > t.length) return refuse("has a time after the end of the raid, or skips that end before they begin");
    if (const auto kit = j.find("Free Kit"); kit != j.end()) {
        if (!kit->is_array()) return refuse("has no list under \"Free Kit\"");
        next.freeKit.clear();
        for (const Json& k : *kit) {
            if (!k.is_object() || !k.contains("item") || !k["item"].is_string() || (k.contains("count") && !k["count"].is_number_integer()))
                return refuse("has something in \"Free Kit\" that is not {\"item\": name, \"count\": number}");
            next.freeKit.push_back({k["item"].get<std::string>(), std::max(k.value("count", 1), 1)});
        }
    }
    r = std::move(next);
    return true;
}

std::string writeRaidRules(const RaidRules& r) {
    Json j = Json::object();
    const auto put = [&](const ComponentInfo& info, const void* data) {
        Json out = Json::object();
        fieldsToJson(info, data, out, {});
        return out;
    };
    j["Raid"] = put(timesInfo(), &r.times);
    j["Tide"] = put(tideInfo(), &r.tide);
    for (size_t i = 0; i < kDifficulties; ++i) j["Difficulty"][kSettingKeys[i]] = put(difficultyInfo(), &r.difficulties[i]);
    j["Free Kit"] = Json::array();
    for (const KitItem& k : r.freeKit) j["Free Kit"].push_back({{"item", k.id}, {"count", k.count}});
    return j.dump(2) + "\n";
}

bool loadRaidRules(RaidRules& r) {
    const auto text = assets::readText("data/raid.json");
    if (!text) return true;
    std::string error;
    if (parseRaidRules(r, *text, &error)) return true;
    SD_WARN("{}", error);
    return false;
}

Tuning tuningFor(const Tuning& t, const DifficultyRules& d) {
    Tuning out = t;
    RobotTuning& r = out.robots;
    // Everything a robot can do to you. A new attack has to be added here.
    for (float* damage : {&r.burstDamage, &r.ramDamage, &r.bulwarkRamDamage, &r.railDamage, &r.shellDamage, &r.larkDamage, &r.pickerRam, &r.pulseDamage,
                          &out.locker.damage, &out.locker.ramDamage, &out.gantry.beamDamage, &out.gantry.missileDamage, &out.skua.damage, &out.skua.missileDamage, &out.rookery.droneDamage, &out.lurcher.damage, &out.mantlet.damage,
                          &out.bailiff.cannonDamage, &out.bailiff.pileDamage, &out.heron.damage, &out.gannet.bombDamage, &out.urchin.damage, &out.urchin.ram, &out.conger.bite, &out.conger.damage, &out.move.fallDamage})
        *damage *= d.damageTaken;
    for (float* time : {&r.noticeNear, &r.noticeFar, &r.larkNotice, &r.pickerNotice}) *time *= d.noticeTime;
    return out;
}

std::string clockText(double seconds) {
    const int s = static_cast<int>(std::floor(std::max(seconds, 0.0) + 1.0e-3));
    char b[24];
    std::snprintf(b, sizeof(b), "%d:%02d", s / 60, s % 60);
    return b;
}

} // namespace wl
