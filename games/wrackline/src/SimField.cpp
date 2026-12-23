// The parts of Sim that a raid needs and the yard does not: the tide, what you carry, and stopping and going on.
#include "RaidParts.h"
#include "RaidSea.h"
#include "Sim.h"
#include <cmath>

namespace wl {

// --- The tide ---------------------------------------------------------------------------------

void Sim::setTide(const TideClock& tide, bool jump) {
    m_tide = tide;
    m_water = tide.water();
    floodGround(m_water, m_nav, m_wideNav);
    if (m_context.smallNav) m_smallNav.setFloodLevel(floodLevelFor(m_water, kPickerHull));
    if (!jump) return;
    m_context.taken.clear();
    for (const auto& r : m_robots) r->startWithTide(m_context);
}

// --- What you carry ---------------------------------------------------------------------------

void Sim::supply(const Supplies& s) {
    if (m_guns->carry(s.guns)) m_change.stop();
    m_bandages = s.bandages;
    m_stims = s.stims;
    wearVest(s.vest, s.vestMost);
    for (int g = 0; g < kGadgetCount; ++g) m_gadgets.setCount(static_cast<Gadget>(g), s.gadgets[static_cast<size_t>(g)]);
}

Sim::Supplies Sim::supplies() const {
    Supplies s;
    if (const GunRack::Carried* c = m_guns->carried()) s.guns = *c;
    s.bandages = m_bandages;
    s.stims = m_stims;
    s.vest = m_vest;
    s.vestMost = m_vestMost;
    for (int g = 0; g < kGadgetCount; ++g) s.gadgets[static_cast<size_t>(g)] = m_gadgets.count(static_cast<Gadget>(g));
    return s;
}

// --- Stopping and going on --------------------------------------------------------------------

Json Sim::save() const {
    Json robots = Json::array(), ammo = Json::array();
    for (const auto& r : m_robots) robots.push_back(r->save());
    for (int g = 0; g < kWeaponCount; ++g) ammo.push_back(m_guns->ammo(g));
    // Two of a kind: the rounds in each, by its place, and which was in the hands. `ammo` has only that one's.
    Json pair;
    if (m_guns->twin() >= 0) {
        std::array<int, 2> in{};
        for (int k = 0; k < 2; ++k) in[static_cast<size_t>(k)] = m_guns->ammo(m_guns->onKey(k));
        pair = {{"rounds", in}, {"held", m_guns->keyOf(m_guns->swapping() && m_guns->toOther() ? kOtherGun : m_guns->twin())}};
    }
    // In the air, on a climb or in a roll: back to where you last stood. The body can only be put somewhere, not
    // into the middle of a move.
    return {{"feet", toSave(m_stood)},
            {"yaw", m_yaw},
            {"pitch", m_pitch},
            {"health", m_health},
            {"stamina", m_motor->stamina()},
            {"crouched", m_crouchAgain || (m_motor->state() == MoveState::Ground && m_motor->crouched())},
            {"leftShoulder", m_camera.leftShoulder()},
            {"gun", m_guns->swapping() ? m_guns->next() : m_guns->current()},
            {"ammo", std::move(ammo)},
            {"pair", std::move(pair)},
            {"gadget", static_cast<int>(m_gadgets.chosen())},
            {"broken", m_distractions.broken()},
            {"robots", std::move(robots)},
            {"hearing", m_hearing.save()},
            {"time", m_time},
            {"clock", m_context.time},
            {"attacks", m_context.attacks},
            {"random", saveRandom(m_rng)}};
}

bool Sim::load(const Json& j) {
    vec3 feet;
    float yaw = 0.0f, pitch = 0.0f, health = 0.0f, stamina = 0.0f, time = 0.0f, clock = 0.0f;
    bool crouched = false, left = false;
    int gun = 0, gadget = 0;
    std::string random;
    if (!j.is_object() || !fromSave(j, "feet", feet) || !fromSave(j, "yaw", yaw) || !fromSave(j, "pitch", pitch) || !fromSave(j, "health", health) || !fromSave(j, "stamina", stamina) ||
        !fromSave(j, "crouched", crouched) || !fromSave(j, "leftShoulder", left) || !fromSave(j, "gun", gun) || !fromSave(j, "gadget", gadget) || !fromSave(j, "time", time) ||
        !fromSave(j, "clock", clock) || !fromSave(j, "random", random))
        return false;
    for (const float f : {feet.x, feet.y, feet.z, yaw, pitch, health, stamina, time, clock})
        if (!std::isfinite(f)) return false;
    if (!(health > 0.0f) || gun < 0 || gun >= kWeaponCount || gadget < 0 || gadget >= kGadgetCount) return false;
    const auto list = [&](const char* key, size_t size) { return j.contains(key) && j[key].is_array() && (size == ~size_t(0) || j[key].size() == size); };
    if (!list("ammo", ~size_t(0)) || j["ammo"].size() < kYardGuns || j["ammo"].size() > kWeaponCount || !list("broken", m_distractions.broken().size()) || !list("robots", m_robots.size()) || !list("attacks", ~size_t(0)) || !j.contains("hearing")) return false;
    std::vector<bool> broken;
    for (const Json& b : j["broken"]) {
        if (!b.is_boolean()) return false;
        broken.push_back(b.get<bool>());
    }
    std::vector<float> attacks;
    for (const Json& a : j["attacks"]) {
        if (!a.is_number()) return false;
        attacks.push_back(a.get<float>());
    }
    for (const Json& a : j["ammo"])
        if (!a.is_number_integer() || a.get<int>() < 0) return false;
    std::optional<std::array<int, 2>> pair; // saves from before two of a kind were two have none
    int held = 0;
    if (const auto p = j.find("pair"); p != j.end() && !p->is_null()) {
        const auto rounds = p->is_object() ? p->find("rounds") : p->end();
        if (rounds == p->end() || !rounds->is_array() || rounds->size() != 2 || !fromSave(*p, "held", held) || held < 0 || held > 1) return false;
        for (size_t k = 0; k < 2; ++k) {
            if (!(*rounds)[k].is_number_integer() || (*rounds)[k].get<int>() < 0) return false;
            (pair ? *pair : pair.emplace())[k] = (*rounds)[k].get<int>();
        }
    }

    m_motor->teleport(feet);
    m_motor->setStamina(stamina);
    m_stood = feet;
    m_yaw = yaw;
    m_pitch = pitch;
    m_health = std::min(health, m_t.health.health);
    m_crouchAgain = crouched;
    m_guns->take(gun);
    if (pair && m_guns->twin() == gun) m_guns->take(m_guns->onKey(held));
    for (int g = 0; g <= kOtherGun; ++g) m_guns->setAmmo(g, 0); // so none of them counts on rounds another one has yet
    for (size_t g = 0; g < j["ammo"].size(); ++g) m_guns->setAmmo(static_cast<int>(g), j["ammo"][g].get<int>()); // fewer guns: a save from before there were more
    if (pair && m_guns->twin() >= 0)
        for (int k = 0; k < 2; ++k) m_guns->setAmmo(m_guns->onKey(k), 0), m_guns->setAmmo(m_guns->onKey(k), (*pair)[static_cast<size_t>(k)]);
    m_gadgets.choose(static_cast<Gadget>(gadget));
    if (left != m_camera.leftShoulder()) m_camera.swapShoulder();
    m_camera.snap();
    m_camera.step(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_t, 1.0f / 60.0f);
    m_past.clear();
    refreshContext();
    m_time = time;
    m_context.time = clock;
    for (size_t i = 0; i < m_robots.size(); ++i)
        if (!m_robots[i]->load(m_context, j["robots"][i])) return false;
    m_distractions.breakAgain(broken);
    if (!m_hearing.load(j["hearing"])) return false;
    m_context.attacks = std::move(attacks); // last: what was put back above did not start anything new
    return loadRandom(random, m_rng);
}

} // namespace wl
