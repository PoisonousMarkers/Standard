#include "SkillWork.h"
#include "RaidGame.h"
#include "SaveFields.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kClimbsApart = 8.0f, kSwimsApart = 15.0f; // m, PLACEHOLDERS: nearer than this it is the same wall, or the same water
constexpr float kHearing = 30.0f; // m: what anybody hears of a machine well enough to know it is there

template <typename T> bool has(const std::vector<T>& all, const T& one) { return std::find(all.begin(), all.end(), one) != all.end(); }

// The second set borrows the sounds of the first (driveFor in Soundscape.cpp), so it is heard from as far. PLACEHOLDER until it has its own.
RobotKind soundsLike(RobotKind k) {
    switch (k) {
    case RobotKind::Skua:
    case RobotKind::Rookery:
    case RobotKind::Heron:
    case RobotKind::Gannet: return RobotKind::Lark;
    case RobotKind::Lurcher: return RobotKind::Picker;
    case RobotKind::Conger: return RobotKind::Drover;
    case RobotKind::Urchin: return RobotKind::Locker;
    case RobotKind::Mantlet: return RobotKind::Bulwark;
    case RobotKind::Bailiff: return RobotKind::Gantry;
    default: return k;
    }
}
} // namespace

float soundCarries(const SkillRules& r, RobotKind k) {
    switch (soundsLike(k)) {
    case RobotKind::Lark: return r.carries[0];
    case RobotKind::Picker: return r.carries[1];
    case RobotKind::Drover: return r.carries[2];
    case RobotKind::Locker: return r.carries[3];
    case RobotKind::Bulwark: return r.carries[4];
    case RobotKind::Gantry: return r.carries[5];
    default: return 0.0f; // targets
    }
}
bool heavyMachine(RobotKind kind) {
    const RobotKind k = soundsLike(kind);
    return k == RobotKind::Drover || k == RobotKind::Locker || k == RobotKind::Bulwark || k == RobotKind::Gantry;
}

void SkillWork::start(const SkillRules& rules) {
    *this = {};
    m_rules = rules;
}

bool SkillWork::firstAt(std::vector<vec3>& places, const vec3& at, float apart) {
    for (const vec3& p : places)
        if (glm::distance(p, at) < apart) return false;
    places.push_back(at);
    return true;
}

void SkillWork::step(const RaidGame& game, float dt) {
    const Sim& sim = game.sim();
    if (!sim.alive()) return;
    const PlayerMotor& motor = sim.motor();
    const GunRack& guns = sim.guns();
    const vec3 feet = motor.feet();

    // --- The machines ---
    bool near = false, hunted = false;
    for (const auto& r : sim.robots()) {
        const float carries = soundCarries(m_rules, r->kind());
        if (carries <= 0.0f) continue;
        // What you did to it. One that was never seen running was a wreck before you came.
        const auto it = m_known.find(r->id());
        if (it != m_known.end() || !r->dead()) {
            int& known = m_known[r->id()];
            if (r->firstHitAt >= 0.0f) known |= kHit;
            const auto& parts = r->body().parts;
            if ((known & kHit) && !(known & kBroke) && std::any_of(parts.begin(), parts.end(), [](const auto& p) { return p.broken && p.kind == PartKind::Part; })) known |= kBroke, ++count(Deed::Part);
            if (r->dead() && (known & kHit) && !(known & kDown)) known |= kDown, ++count(Deed::Down);
        }
        if (r->dead()) continue;
        const float away = glm::distance(r->position(), feet);
        const Mood mood = r->mood();
        near = near || away < m_rules.near;
        hunted = hunted || mood == Mood::Hostile;
        int& known = m_known[r->id()];
        if (mood != Mood::Working) known |= kNoticed; // a glance that comes to nothing is not enough
        const float hears = std::min(kHearing, carries);
        if (away < hears && !(known & (kHeard | kNoticed))) known |= kHeard, ++count(Deed::Heard);
        if (away > hears + 10.0f && (known & kHeard) && !(known & (kNoticed | kPast))) known |= kPast, ++count(Deed::Past);
        if (mood == Mood::Hostile) known |= kHunted;
        // It has given up looking, and you are still there.
        if (mood == Mood::Working && (known & kHunted) && !(known & kShaken)) known |= kShaken, ++count(Deed::Shaken);
    }

    // --- On the move ---
    if (const std::string site = game.ground().siteAt(feet); !site.empty() && !has(m_sites, site)) {
        if (m_began) ++count(Deed::Site); // not the one you set out from
        m_sites.push_back(site);
    }
    const bool climbs = motor.state() == MoveState::Climb && motor.gunLowered();
    if (climbs && !m_climbing && near && firstAt(m_climbs, feet, kClimbsApart)) ++count(Deed::Climb);
    m_climbing = climbs;
    if (motor.state() != MoveState::Swim) m_swum = 0.0f;
    else if (m_moved) {
        const float before = m_swum;
        m_swum += glm::length(vec2(feet.x - m_feet.x, feet.z - m_feet.z));
        if (before < m_rules.swim && m_swum >= m_rules.swim && firstAt(m_swims, feet, kSwimsApart)) ++count(Deed::Swim);
    }
    m_feet = feet;
    m_moved = m_began = true;

    // --- Gadgets, containers and wrecks ---
    for (const GadgetThing& t : sim.gadgets().things())
        if (t.id > m_gadget) {
            m_gadget = t.id;
            if (near) ++count(Deed::Gadget);
        }
    const Loot& loot = game.loot();
    for (size_t i = 0; i < loot.cases().size(); ++i) {
        const Loot::Case& c = loot.cases()[i];
        const int id = static_cast<int>(i);
        if (c.sealed || c.bag) continue;
        if (!has(m_opened, id)) {
            m_opened.push_back(id);
            if (c.supply && near && !hunted) ++count(Deed::Quiet);
        }
        if (!loot.searching(c) && !has(m_searched, id)) m_searched.push_back(id), ++count(Deed::Search);
    }
    // --- Guns and wounds ---
    if (m_reloading && !guns.reloading() && guns.current() == m_gun && guns.ammo() > m_ammo && hunted) ++count(Deed::Reload);
    if (!m_reloading || guns.current() != m_gun) m_ammo = guns.ammo(), m_gun = guns.current();
    m_reloading = guns.reloading();
    if (m_bandaging && !sim.bandaging() && near && (m_bandage > 0.99f - dt || sim.health() >= sim.tuning().health.health)) ++count(Deed::Bandage);
    m_bandaging = sim.bandaging();
    m_bandage = m_bandaging ? sim.bandageProgress() : 0.0f;
}

// --- In a save --------------------------------------------------------------------------------

Json SkillWork::save() const {
    Json j = {{"done", Json::object()}, {"sites", m_sites}, {"climbs", Json::array()}, {"swims", Json::array()}, {"searched", m_searched}, {"opened", m_opened}, {"known", Json::array()}};
    for (size_t d = 0; d < kDeeds; ++d)
        if (m_done[d] > 0) j["done"][deedKey(static_cast<Deed>(d))] = m_done[d];
    for (const vec3& p : m_climbs) j["climbs"].push_back(writePlace(p));
    for (const vec3& p : m_swims) j["swims"].push_back(writePlace(p));
    for (const auto& [id, known] : m_known) j["known"].push_back(Json::array({id, known}));
    return j;
}

bool SkillWork::load(const Json& j) {
    SkillWork n;
    n.m_rules = m_rules;
    if (!j.is_object()) return false;
    for (const char* list : {"sites", "climbs", "swims", "searched", "opened", "known"})
        if (!j.contains(list) || !j[list].is_array()) return false;
    if (!j.contains("done") || !j["done"].is_object()) return false;
    FieldReader done{j["done"], true};
    for (size_t d = 0; d < kDeeds; ++d)
        if (const char* key = deedKey(static_cast<Deed>(d)); j["done"].contains(key)) done(key, n.m_done[d], 0, 100000);
    if (!done.ok) return false;
    for (const Json& s : j["sites"]) {
        if (!s.is_string()) return false;
        n.m_sites.push_back(s.get<std::string>());
    }
    const auto places = [](const Json& from, std::vector<vec3>& to) {
        return std::all_of(from.begin(), from.end(), [&](const Json& p) { return readPlace(p, to.emplace_back()); });
    };
    const auto numbers = [](const Json& from, std::vector<int>& to) {
        return std::all_of(from.begin(), from.end(), [&](const Json& p) { return p.is_number_integer() && (to.push_back(p.get<int>()), true); });
    };
    if (!places(j["climbs"], n.m_climbs) || !places(j["swims"], n.m_swims) || !numbers(j["searched"], n.m_searched) || !numbers(j["opened"], n.m_opened)) return false;
    for (const Json& k : j["known"]) {
        std::vector<int> two;
        if (!k.is_array() || k.size() != 2 || !numbers(k, two)) return false;
        n.m_known[two[0]] = two[1];
    }
    n.m_began = true;
    *this = std::move(n);
    return true;
}

} // namespace wl
