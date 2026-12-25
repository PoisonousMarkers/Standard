#include "Skills.h"
#include "Reload.h"
#include "ItemUi.h"
#include "SaveFields.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace wl {

namespace {

constexpr const char* kKeys[] = {"mobility", "tech", "combat"};
static_assert(std::size(kKeys) == kSkills);
constexpr const char* kDeedKeys[] = {"site", "climb", "swim", "shaken", "past", "search", "quiet", "heard", "gadget", "down", "part", "reload", "bandage"};
static_assert(std::size(kDeedKeys) == kDeeds);
constexpr const char* kMachines[] = {"lark", "picker", "drover", "locker", "bulwark", "gantry"};

[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }
std::string quoted(const std::string& s) { return "\"" + s + "\""; }

// A key nobody reads is most likely a spelling mistake, and would otherwise do nothing without a word.
void only(const Json& j, const std::string& where, std::initializer_list<const char*> keys) {
    if (!j.is_object()) wrong(where + " has to be { ... }");
    for (const auto& [key, v] : j.items())
        if (std::none_of(keys.begin(), keys.end(), [&, &k = key](const char* known) { return k == known; })) wrong(where + " has " + quoted(key) + ", which means nothing here");
}
const Json& need(const Json& j, const std::string& where, const std::string& key) {
    if (!j.is_object() || !j.contains(key)) wrong(where + " has no " + quoted(key));
    return j[key];
}
float amount(const Json& j, const std::string& where, float least, float most) {
    if (!j.is_number() || !std::isfinite(j.get<float>()) || j.get<float>() < least || j.get<float>() > most)
        wrong(where + " has to be a number from " + number("%g", least) + " to " + number("%g", most));
    return j.get<float>();
}
int whole(const Json& j, const std::string& where, int least, int most) {
    if (!j.is_number_integer() || j < least || j > most) wrong(where + " has to be a whole number from " + std::to_string(least) + " to " + std::to_string(most));
    return j.get<int>();
}
std::string words(const Json& j, const std::string& where) {
    if (!j.is_string() || j.get<std::string>().empty()) wrong(where + " has to be some words");
    return j.get<std::string>();
}

size_t gainNamed(const std::string& key, Skill skill, const std::string& where) {
    const auto& all = skillGains();
    for (size_t i = 0; i < all.size(); ++i)
        if (key == all[i].key) {
            if (all[i].skill != skill) wrong(where + " gives " + quoted(key) + ", which belongs to another skill");
            return i;
        }
    wrong(where + " gives " + quoted(key) + ", which there is not");
}

SkillData read(const Json& j) {
    SkillData out;
    only(j, "the file", {"points for a step", "earning", "sound carries", "skills"});
    const Json& needs = need(j, "the file", "points for a step");
    if (!needs.is_array() || needs.size() != out.needs.size()) wrong("\"points for a step\" has to be a list of 8 numbers");
    for (size_t i = 0; i < out.needs.size(); ++i) out.needs[i] = amount(needs[i], "the points for step " + std::to_string(i + 1), 1.0f, 1.0e5f);

    const std::string earning = "\"earning\"";
    const Json& e = need(j, "the file", "earning");
    only(e, earning, {"most steps in a raid", "when you get out", "machine near", "swim", "deeds"});
    SkillRules& r = out.rules;
    r.stepsInRaid = whole(need(e, earning, "most steps in a raid"), "\"most steps in a raid\"", 1, kSkillSteps);
    r.gotOut = amount(need(e, earning, "when you get out"), "\"when you get out\"", 1.0f, 10.0f);
    r.near = amount(need(e, earning, "machine near"), "\"machine near\"", 1.0f, 500.0f);
    r.swim = amount(need(e, earning, "swim"), "\"swim\"", 1.0f, 500.0f);
    const Json& deeds = need(e, earning, "deeds");
    if (!deeds.is_object()) wrong("\"deeds\" has to be { ... }");
    for (const auto& [key, v] : deeds.items())
        if (std::none_of(std::begin(kDeedKeys), std::end(kDeedKeys), [&, &k = key](const char* known) { return k == known; })) wrong("\"deeds\" has " + quoted(key) + ", which nobody counts");
    for (size_t d = 0; d < kDeeds; ++d) {
        const std::string where = "the deed " + quoted(kDeedKeys[d]);
        const Json& one = need(deeds, "\"deeds\"", kDeedKeys[d]);
        only(one, where, {"points", "most"});
        r.deeds[d] = {amount(need(one, where, "points"), where + ", \"points\"", 0.0f, 1.0e4f), whole(need(one, where, "most"), where + ", \"most\"", 0, 1000)};
    }
    const Json& carries = need(j, "the file", "sound carries");
    only(carries, "\"sound carries\"", {kMachines[0], kMachines[1], kMachines[2], kMachines[3], kMachines[4], kMachines[5]});
    for (size_t m = 0; m < r.carries.size(); ++m) r.carries[m] = amount(need(carries, "\"sound carries\"", kMachines[m]), std::string("the sound of a ") + kMachines[m], 0.0f, 1000.0f);

    const Json& skills = need(j, "the file", "skills");
    only(skills, "\"skills\"", {kKeys[0], kKeys[1], kKeys[2]});
    for (size_t s = 0; s < kSkills; ++s) {
        const std::string in = quoted(kKeys[s]);
        const Json& one = need(skills, "\"skills\"", kKeys[s]);
        only(one, in, {"name", "about", "steps"});
        SkillData::Line& line = out.lines[s];
        line.name = words(need(one, in, "name"), in + ", \"name\"");
        line.about = words(need(one, in, "about"), in + ", \"about\"");
        const Json& steps = need(one, in, "steps");
        if (!steps.is_array() || steps.size() != static_cast<size_t>(kSkillSteps)) wrong(in + " has to have 8 steps");
        SkillEffects so; // what the steps before gave
        for (size_t i = 0; i < steps.size(); ++i) {
            const std::string where = "step " + std::to_string(i + 1) + " of " + in;
            only(steps[i], where, {"name", "does", "gives", "new"});
            SkillData::Step step;
            step.name = words(need(steps[i], where, "name"), where + ", \"name\"");
            step.does = words(need(steps[i], where, "does"), where + ", \"does\"");
            if (steps[i].contains("new")) step.fresh = words(steps[i]["new"], where + ", \"new\"");
            const Json& gives = need(steps[i], where, "gives");
            if (!gives.is_object() || gives.empty()) wrong(where + " gives nothing");
            for (const auto& [key, v] : gives.items()) {
                const size_t g = gainNamed(key, static_cast<Skill>(s), where);
                const SkillGain& gain = skillGains()[g];
                const std::string here = where + ", " + quoted(key);
                const bool metres = gain.kind == SkillGain::Kind::Metres, on = gain.kind == SkillGain::Kind::Switch, less = gain.kind == SkillGain::Kind::Less;
                const float value = on ? static_cast<float>(whole(v, here, 1, 1)) : amount(v, here, 0.0f, metres ? 1000.0f : less ? 1.0f : 5.0f);
                // No step takes away what an earlier one gave.
                float& now = so.*gain.value;
                if (less ? value >= now : value <= now) wrong(here + " is no better than before it");
                now = value;
                step.gives.emplace_back(g, value);
            }
            line.steps.push_back(std::move(step));
        }
    }
    return out;
}

std::string metres(float m) { return number("%.0f m", m); }

} // namespace

const char* skillKey(Skill s) { return s < Skill::Count ? kKeys[static_cast<size_t>(s)] : ""; }
const char* deedKey(Deed d) { return d < Deed::Count ? kDeedKeys[static_cast<size_t>(d)] : ""; }
Skill skillOf(Deed d) { return d <= Deed::Past ? Skill::Mobility : d <= Deed::Gadget ? Skill::Tech : Skill::Combat; }

const std::vector<SkillGain>& skillGains() {
    using E = SkillEffects;
    using K = SkillGain::Kind;
    static const std::vector<SkillGain> all = {
        {"sprint cost", Skill::Mobility, &E::sprintCost, K::Less},
        {"jog heard", Skill::Mobility, &E::jogHeard, K::Less},
        {"climb time", Skill::Mobility, &E::climbTime, K::Less},
        {"climb cost", Skill::Mobility, &E::climbCost, K::Less},
        {"climb heard", Skill::Mobility, &E::climbHeard, K::Less},
        {"swim speed", Skill::Mobility, &E::swimSpeed, K::More},
        {"wading heard", Skill::Mobility, &E::wadeHeard, K::Less},
        {"swim heard", Skill::Mobility, &E::swimHeard, K::Less},
        {"container heard", Skill::Tech, &E::openHeard, K::Less},
        {"open time", Skill::Tech, &E::openTime, K::Less},
        {"search time", Skill::Tech, &E::searchTime, K::Less},
        {"hears machines", Skill::Tech, &E::hearsMachines, K::Metres},
        {"hears cases", Skill::Tech, &E::hearsCases, K::Metres},
        {"hears cores", Skill::Tech, &E::hearsCores, K::Metres},
        {"tells weight", Skill::Tech, &E::tellsWeight, K::Switch},
        {"tells name", Skill::Tech, &E::tellsName, K::Switch},
        {"tells way", Skill::Tech, &E::tellsWay, K::Switch},
        {"bell time", Skill::Tech, &E::bellTime, K::More},
        {"fog time", Skill::Tech, &E::fogTime, K::More},
        {"reload time", Skill::Combat, &E::reloadTime, K::Less},
        {"gun up time", Skill::Combat, &E::gunUpTime, K::Less},
        {"aim time", Skill::Combat, &E::aimTime, K::Less},
        {"swap time", Skill::Combat, &E::swapTime, K::Less},
        {"spread on the move", Skill::Combat, &E::moveSpread, K::Less},
        {"settle time", Skill::Combat, &E::settleTime, K::Less},
        {"magazine counts", Skill::Combat, &E::magazineCounts, K::Switch},
        {"bandage time", Skill::Combat, &E::bandageTime, K::Less},
        {"bandage at a jog", Skill::Combat, &E::bandageAtJog, K::Switch},
    };
    return all;
}

void SkillEffects::on(Tuning& t) const {
    MovementTuning& m = t.move;
    m.sprintCost *= sprintCost;
    m.noiseJog *= jogHeard;
    m.mantleLowTime *= climbTime, m.mantleHighTime *= climbTime;
    m.mantleHighCost *= climbCost;
    m.freeClimb = m.freeClimb || climbCost <= 0.0f;
    m.noiseMantleLow *= climbHeard, m.noiseMantleHigh *= climbHeard;
    m.swimSpeed *= swimSpeed;
    m.noiseWade *= wadeHeard;
    m.noiseSwim *= swimHeard;
    t.gadgets.bellTime *= bellTime;
    t.gadgets.fogTime *= fogTime;
    t.shooting.sprintToFire *= gunUpTime;
    t.shooting.moveSpreadHip *= moveSpread, t.shooting.moveSpreadAim *= moveSpread;
    t.shooting.spreadSettle /= std::max(settleTime, 0.05f);
    t.shooting.recoilReturnTime *= settleTime;
    for (WeaponTuning& w : t.weapons) w.aimTime *= aimTime, w.swapTime *= swapTime;
    t.shooting.aimPractice *= aimTime;
    t.reload.practice *= reloadTime;
    t.reload.keepsTime = t.reload.keepsTime || magazineCounts > 0.0f;
    t.reload.seatedCounts = t.reload.seatedCounts || magazineCounts > 0.0f;
    t.health.bandageTime *= bandageTime;
    t.health.bandageAtJog = t.health.bandageAtJog || bandageAtJog > 0.0f;
}

bool parseSkills(SkillData& out, const std::string& text, std::string* error) {
    try {
        out = read(Json::parse(text, nullptr, true, true)); // comments allowed
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("data/skills.json was not applied: ") + e.what();
        return false;
    }
}

bool SkillData::load(std::string* error) {
    const auto text = assets::readText("data/skills.json");
    if (text) return parseSkills(*this, *text, error);
    if (error) *error = "data/skills.json is missing";
    return false;
}

std::string deedText(const SkillRules& r, Deed d) {
    switch (d) {
    case Deed::Site: return "Reach another site";
    case Deed::Climb: return "Climb a high wall near a machine";
    case Deed::Swim: return "Swim " + metres(r.swim) + " in one go";
    case Deed::Shaken: return "Shake off a machine that hunts you";
    case Deed::Search: return "Search a container or a wreck";
    case Deed::Reload: return "Finish a reload while a machine hunts you";
    case Deed::Bandage: return "Finish a bandage near a machine";
    case Deed::Heard: return "Hear a machine before it hears you";
    case Deed::Past: return "Get past a machine unnoticed";
    case Deed::Gadget: return "Use a gadget near a machine";
    case Deed::Down: return "Bring down a machine";
    case Deed::Part: return "Break a part off a machine";
    case Deed::Quiet: return "Open a supply container near a machine that doesn't notice";
    default: return "";
    }
}

// --- How far you are --------------------------------------------------------------------------

float Skills::needed(Skill s) const { return step(s) >= kSkillSteps || !m_data.ready() ? 0.0f : m_data.needs[static_cast<size_t>(step(s))]; }
float Skills::share(Skill s) const {
    const float n = needed(s);
    return n > 0.0f ? math::saturate(points(s) / n) : step(s) >= kSkillSteps ? 1.0f : 0.0f;
}

SkillEffects Skills::effects() const { return effects(Skill::Count, 0); }
SkillEffects Skills::effects(Skill other, int at) const {
    SkillEffects e;
    if (!m_data.ready()) return e;
    for (size_t s = 0; s < kSkills; ++s) {
        const Skill skill = static_cast<Skill>(s);
        for (int n = 1; n <= std::min(skill == other ? at : step(skill), kSkillSteps); ++n)
            for (const auto& [gain, value] : m_data.step(skill, n).gives) e.*skillGains()[gain].value = value;
    }
    return e;
}

const SkillReport& Skills::earn(const Deeds& deeds, bool out) {
    m_last = {};
    if (!m_data.ready()) return m_last;
    m_last.any = true;
    m_last.out = out;
    for (size_t d = 0; d < kDeeds; ++d) {
        const SkillRules::Worth& w = m_data.rules.deeds[d];
        m_last.done[d] = std::clamp(deeds[d], 0, w.most);
        m_last.lines[static_cast<size_t>(skillOf(static_cast<Deed>(d)))].points += static_cast<float>(m_last.done[d]) * w.points * (out ? m_data.rules.gotOut : 1.0f);
    }
    for (size_t s = 0; s < kSkills; ++s) {
        SkillReport::Line& line = m_last.lines[s];
        At& a = m_at[s];
        line.before = a.step;
        a.points += line.points;
        while (a.step < kSkillSteps && a.points >= m_data.needs[static_cast<size_t>(a.step)]) {
            if (a.step - line.before >= m_data.rules.stepsInRaid) { // the points stay, and the next raid brings the step
                line.held = true;
                break;
            }
            a.points -= m_data.needs[static_cast<size_t>(a.step++)];
        }
        if (a.step >= kSkillSteps) a.points = 0.0f;
        line.after = a.step;
    }
    return m_last;
}

void Skills::set(Skill s, int step, float points) {
    At& a = m_at[static_cast<size_t>(s)];
    a.step = std::clamp(step, 0, kSkillSteps);
    a.points = a.step < kSkillSteps ? std::max(points, 0.0f) : 0.0f;
}

Json Skills::save() const {
    Json j = Json::object();
    for (size_t s = 0; s < kSkills; ++s) j[kKeys[s]] = {{"step", m_at[s].step}, {"points", m_at[s].points}};
    if (!m_last.any) return j;
    Json last = {{"out", m_last.out}, {"done", Json::object()}};
    for (size_t d = 0; d < kDeeds; ++d)
        if (m_last.done[d] > 0) last["done"][kDeedKeys[d]] = m_last.done[d];
    for (size_t s = 0; s < kSkills; ++s) {
        const SkillReport::Line& l = m_last.lines[s];
        last[kKeys[s]] = {{"points", l.points}, {"before", l.before}, {"after", l.after}, {"held", l.held}};
    }
    j["last"] = std::move(last);
    return j;
}

bool Skills::load(const Json& j, std::string* error) {
    Skills n(m_data);
    const auto damaged = [&] {
        if (error) *error = "the skills are damaged";
        return false;
    };
    if (j.is_null()) return *this = n, true;
    if (!j.is_object()) return damaged();
    if (j.contains("legs") && !j.contains(kKeys[0])) { // from before 24 December 2026: nothing earned is lost
        Json now = j;
        const auto rename = [](Json& in) {
            for (const auto& [was, is] : {std::pair{"legs", "mobility"}, {"ears", "tech"}, {"hands", "combat"}})
                if (in.is_object() && in.contains(was)) in[is] = in[was], in.erase(was);
        };
        rename(now);
        now.erase("last"); // it was earned by other deeds
        return load(now, error);
    }
    for (size_t s = 0; s < kSkills; ++s) {
        if (!j.contains(kKeys[s])) return damaged();
        FieldReader r{j[kKeys[s]], true};
        r("step", n.m_at[s].step, 0, kSkillSteps);
        r("points", n.m_at[s].points);
        if (!r.ok || n.m_at[s].points < 0.0f) return damaged();
    }
    if (j.contains("last")) {
        const Json& last = j["last"];
        if (!last.is_object() || !last.contains("done") || !last["done"].is_object()) return damaged();
        n.m_last.any = true;
        FieldReader r{last, true};
        r("out", n.m_last.out);
        FieldReader done{last["done"], true};
        for (size_t d = 0; d < kDeeds; ++d)
            if (last["done"].contains(kDeedKeys[d])) done(kDeedKeys[d], n.m_last.done[d], 0, 1000);
        bool ok = r.ok && done.ok;
        for (size_t s = 0; s < kSkills && ok; ++s) {
            if (!last.contains(kKeys[s])) return damaged();
            FieldReader l{last[kKeys[s]], true};
            SkillReport::Line& line = n.m_last.lines[s];
            l("points", line.points);
            l("before", line.before, 0, kSkillSteps);
            l("after", line.after, 0, kSkillSteps);
            l("held", line.held);
            ok = l.ok;
        }
        if (!ok) return damaged();
    }
    *this = n;
    return true;
}

HomeFile::Section skillSection(Skills& skills) {
    return {"skills", [&skills] { return skills.save(); }, [&skills](const Json& j, std::string* error) { return skills.load(j, error); }};
}

// --- In words ---------------------------------------------------------------------------------

GainText gainText(size_t gain, const SkillEffects& before, const SkillEffects& after, const Tuning& t, const LootRules& loot) {
    const SkillGain& g = skillGains()[gain];
    // `size` is the number it comes to, `unit` puts that in words.
    const auto text = [&](const char* name, auto&& size, auto&& unit) {
        const float a = size(before), b = size(after);
        return GainText{name, unit(a), unit(b), a, b};
    };
    const auto times = [&g](float full) { return [&g, full](const SkillEffects& e) { return full * (e.*g.value); }; };
    const auto tenths = [](float v) { return number("%.1f s", v); };
    const auto hundredths = [](float v) { return number("%.2f s", v); };
    const auto pace = [](float v) { return number("%.1f m/s", v); };
    const auto within = [](float v) { return v > 0.0f ? metres(v) : std::string("no mark"); };
    const auto heard = [](float v) { return v > 0.0f ? metres(v) : std::string("nowhere"); };
    const auto yes = [](float v) { return std::string(v > 0.0f ? "yes" : "no"); };
    const MovementTuning& m = t.move;
    const std::string key = g.key;
    if (key == "sprint cost") return text("One sprint lasts", [&](const SkillEffects& e) { return m.staminaMax / std::max(m.sprintCost * e.sprintCost, 0.01f); }, tenths);
    if (key == "jog heard") return text("Your jog is heard from", times(m.noiseJog), metres);
    if (key == "climb time") return text("Up a high wall", times(m.mantleHighTime), hundredths);
    if (key == "climb cost") return text("A high climb costs", times(m.mantleHighCost), [](float v) { return v > 0.0f ? number("%.0f stamina", v) : std::string("nothing"); });
    if (key == "climb heard") return text("A high climb is heard from", times(m.noiseMantleHigh), heard);
    if (key == "wading heard") return text("Wading is heard from", times(m.noiseWade), heard);
    if (key == "swim heard") return text("Swimming is heard from", times(m.noiseSwim), heard);
    if (key == "swim speed") return text("Swimming", times(m.swimSpeed), pace);
    if (key == "bell time") return text("A decoy bell rings for", times(t.gadgets.bellTime), tenths);
    if (key == "fog time") return text("A fog pot smokes for", times(t.gadgets.fogTime), tenths);
    const WeaponTuning& halyard = t.weapons[kHalyard];
    const float reload = halyard.reload;
    if (key == "aim time") return text("Aiming a Halyard", times(halyard.aimTime), hundredths);
    if (key == "swap time") return text("Changing to a Halyard", times(halyard.swapTime), hundredths);
    if (key == "spread on the move") return text("Walking widens your aim by", times(t.shooting.moveSpreadAim * m.aimSpeed / std::max(m.jogSpeed, 0.1f)), [](float v) { return number("%.2f°", v); });
    if (key == "settle time") return text("Steady again after a burst", times((halyard.aimSpreadMax - halyard.aimSpread) / std::max(t.shooting.spreadSettle, 0.1f)), hundredths);
    if (key == "reload time") return text("Reloading a Halyard", times(reload), hundredths);
    if (key == "magazine counts")
        return text("A Halyard is loaded after", [&](const SkillEffects& e) { return reload * e.reloadTime * (e.magazineCounts > 0.0f ? reloadBeats(kHalyard, false).in : 1.0f); }, hundredths);
    if (key == "container heard") return text("A container is heard from", times(loot.openNoise), heard);
    if (key == "open time") return text("Opening a container", times(loot.openTime), hundredths);
    if (key == "search time") return text("Finding each item", times(loot.itemTime), hundredths);
    if (key == "gun up time") return text("Ready to fire after a sprint", times(t.shooting.sprintToFire), hundredths);
    if (key == "bandage time") return text("Putting on a bandage", times(t.health.bandageTime), hundredths);
    if (key == "bandage at a jog") return text("While you bandage", [&](const SkillEffects& e) { return e.bandageAtJog > 0.0f ? m.jogSpeed : m.aimSpeed; }, pace);
    if (key == "hears machines") return text("Machines marked within", times(1.0f), within);
    if (key == "hears cases") return text("Containers marked within", times(1.0f), within);
    if (key == "hears cores") return text("Cores marked within", times(1.0f), within);
    if (key == "tells weight") return text("Shows light or heavy", times(1.0f), yes);
    if (key == "tells name") return text("Shows name and distance", times(1.0f), yes);
    return text("Shows coming or going", times(1.0f), yes);
}

} // namespace wl
