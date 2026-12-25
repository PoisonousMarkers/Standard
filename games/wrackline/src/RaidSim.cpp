#include "RaidSim.h"
#include <algorithm>

namespace wl {

RaidSim::RaidSim(World& world, PhysicsWorld& physics, const Tuning& tuning, const RaidRules& rules, const Art& art)
    : m_world(world), m_physics(physics), m_base(tuning), m_tuning(tuning), m_rules(rules) {
    m_ground.build(world, art);
    physics.sync();
    m_map = m_ground.map();
    m_loot = m_ground.loot();
    m_player = world.create("Player");
    m_motor = std::make_unique<PlayerMotor>(physics, m_ground.start().position, m_player, m_tuning.move);
    reset();
}

void RaidSim::reset() {
    const Spot s = m_ground.start();
    m_motor->teleport(s.position);
    m_stood = s.position;
    m_yaw = s.yaw;
    m_pitch = 0.0f;
    m_health = m_tuning.health.health;
    m_crouchAgain = false;
    m_camera.snap();
    m_camera.step(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_tuning, 1.0f / 60.0f);
    m_machines.clear();
    int id = 1;
    for (std::vector<vec3>& round : m_ground.rounds()) m_machines.emplace_back(id++, std::move(round));
    m_taken.assign(m_loot.size(), false);
    m_noises.clear();
    m_nextNoises.clear();
    events.clear();
    hits.clear();
}

void RaidSim::prepare(Difficulty d) {
    m_raid.reset(); // it refers to the tide
    m_tuning = tuningFor(m_base, m_rules.rules(d));
    m_tide = std::make_unique<StandInTide>(m_rules.timesFor(d), m_rules.tide);
    reset();
}

void RaidSim::begin(RaidProfile& p, Kit kit, u32 seed) {
    prepare(p.difficulty);
    m_rng.seed(seed);
    m_pack.clear();
    if (kit == Kit::Own) {
        std::vector<StandInPack::Item> own;
        StandInPack::read(p.home, own);
        for (StandInPack::Item& i : own) {
            i.from = StandInPack::From::Own;
            m_pack.put(std::move(i));
        }
        p.home = Json::array(); // it goes with you
    } else {
        for (const KitItem& k : m_rules.freeKit) m_pack.put({k.id, k.count, StandInPack::From::Free, false});
    }
    std::optional<LostPack> lost = p.begin(m_pack);
    m_raid = std::make_unique<Raid>(m_rules, p.difficulty, *m_tide, m_map, m_pack, p.raids, std::move(lost));
}

// --- Stopping and going on --------------------------------------------------------------------

Json RaidSim::savePlayer() const {
    // In the air, on a climb or in a roll: back to where you last stood. The body can only be put
    // somewhere, not into the middle of a move.
    return {{"feet", toSave(m_stood)}, {"yaw", m_yaw}, {"pitch", m_pitch}, {"health", m_health}, {"crouched", m_crouchAgain || (m_motor->state() == MoveState::Ground && m_motor->crouched())}, {"leftShoulder", m_camera.leftShoulder()}};
}

bool RaidSim::loadPlayer(const Json& j) {
    vec3 feet;
    float yaw = 0.0f, pitch = 0.0f, health = 0.0f;
    bool crouched = false, left = false;
    if (!j.is_object() || !fromSave(j, "feet", feet) || !fromSave(j, "yaw", yaw) || !fromSave(j, "pitch", pitch) || !fromSave(j, "health", health) || !fromSave(j, "crouched", crouched) ||
        !fromSave(j, "leftShoulder", left) || !(health > 0.0f))
        return false;
    m_motor->teleport(feet);
    m_stood = feet;
    m_yaw = yaw;
    m_pitch = pitch;
    m_health = health;
    m_crouchAgain = crouched;
    if (left != m_camera.leftShoulder()) m_camera.swapShoulder();
    m_camera.snap();
    m_camera.step(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_tuning, 1.0f / 60.0f);
    return true;
}

std::vector<RaidPart> RaidSim::parts() const {
    auto* self = const_cast<RaidSim*>(this); // `load` is only called by resume()
    return {{"player", [this] { return savePlayer(); }, [self](const Json& j) { return self->loadPlayer(j); }},
            {"machines",
             [this] {
                 Json all = Json::array();
                 for (const StandInMachine& m : m_machines) all.push_back(m.save());
                 return all;
             },
             [self](const Json& j) {
                 if (!j.is_array() || j.size() != self->m_machines.size()) return false;
                 for (size_t i = 0; i < j.size(); ++i)
                     if (!self->m_machines[i].load(j[i])) return false;
                 return true;
             }},
            {"ground",
             [this] {
                 Json noises = Json::array();
                 for (const Noise& n : m_nextNoises) noises.push_back({{"at", toSave(n.position)}, {"radius", n.radius}, {"gunfire", n.gunfire}});
                 return Json{{"taken", m_taken}, {"random", saveRandom(m_rng)}, {"noises", std::move(noises)}};
             },
             [self](const Json& j) {
                 std::string random;
                 if (!j.is_object() || !fromSave(j, "random", random) || !j.contains("taken") || !j["taken"].is_array() || j["taken"].size() != self->m_loot.size() ||
                     !j.contains("noises") || !j["noises"].is_array())
                     return false;
                 for (size_t i = 0; i < self->m_loot.size(); ++i) {
                     if (!j["taken"][i].is_boolean()) return false;
                     self->m_taken[i] = j["taken"][i].get<bool>();
                 }
                 for (const Json& n : j["noises"]) {
                     Noise noise;
                     if (!n.is_object() || !fromSave(n, "at", noise.position) || !fromSave(n, "radius", noise.radius) || !fromSave(n, "gunfire", noise.gunfire)) return false;
                     self->m_nextNoises.push_back(noise);
                 }
                 return loadRandom(random, self->m_rng);
             }}};
}

Json RaidSim::checkpoint() const { return saveCheckpoint(*m_raid, m_pack, parts()); }

bool RaidSim::resume(const RaidProfile& p, std::string* error) {
    m_raid.reset();
    int d = -1;
    const Json& j = p.raid;
    if (!j.is_object() || !j.contains("raid") || !j["raid"].is_object() || !fromSave(j["raid"], "difficulty", d) || d < 0 || d >= static_cast<int>(Difficulty::Count)) {
        if (error) *error = "The saved raid can't be resumed: it is damaged";
        return false;
    }
    prepare(static_cast<Difficulty>(d));
    m_raid = std::make_unique<Raid>(m_rules, static_cast<Difficulty>(d), *m_tide, m_map, m_pack, p.raids);
    if (loadCheckpoint(j, *m_raid, m_pack, parts(), error)) return true;
    m_raid.reset();
    m_pack.clear();
    reset();
    return false;
}

// --- Playing ----------------------------------------------------------------------------------

void RaidSim::look(vec2 degrees) {
    m_yaw -= math::radians(degrees.x);
    if (m_yaw > math::kPi) m_yaw -= math::kTau;
    if (m_yaw < -math::kPi) m_yaw += math::kTau;
    m_pitch = math::clamp(m_pitch + math::radians(degrees.y), math::radians(m_tuning.camera.pitchMin), math::radians(m_tuning.camera.pitchMax));
}

int RaidSim::lootAt(const vec3& feet) const {
    for (size_t i = 0; i < m_loot.size(); ++i)
        if (!m_taken[i] && glm::length(m_loot[i].at - feet) < m_rules.times.reach) return static_cast<int>(i);
    return -1;
}

std::string RaidSim::prompt() const {
    if (!running() || !alive()) return {};
    const std::string raid = m_raid->prompt({m_motor->feet(), true, false});
    if (!raid.empty()) return raid;
    const int i = lootAt(m_motor->feet());
    if (i < 0) return {};
    const RaidLoot& l = m_loot[static_cast<size_t>(i)];
    return "Take: " + m_pack.describe(StandInPack::write({{l.id, l.count}})).front();
}

void RaidSim::hurt(float damage, const vec3& from) {
    if (!running() || !alive() || damage <= 0.0f) return;
    m_health = std::max(m_health - damage, 0.0f);
    hits.push_back(from);
}

void RaidSim::step(PlayerInput in, bool use, float dt) {
    if (!running() || m_raid->paused()) return;
    in.yaw = m_yaw;
    in.pitch = m_pitch;
    if (std::exchange(m_crouchAgain, false)) in.crouchPressed = true;

    const vec3 before = m_motor->feet();
    const Footing footing{water(), false};
    const MotorEvents ev = m_motor->step(in, footing, 0.0f, false, dt);
    m_camera.step(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_tuning, dt);
    if (ev.landed) m_camera.landed(ev.landSpeed, m_tuning.camera);
    const vec3 feet = m_motor->feet();
    if (m_motor->state() == MoveState::Ground || m_motor->state() == MoveState::Swim) m_stood = feet;
    if (ev.noise > 0.0f) m_nextNoises.push_back({feet, ev.noise, false});
    hurt(ev.fallDamage, before);

    if (use && alive() && m_raid->prompt({feet, true, false}).empty()) {
        if (const int i = lootAt(feet); i >= 0) {
            const RaidLoot& l = m_loot[static_cast<size_t>(i)];
            m_taken[static_cast<size_t>(i)] = true;
            m_pack.put({l.id, l.count, StandInPack::From::Found, l.pouch});
            events.push_back({RaidFx::PackTaken, l.at, 0.0f, m_pack.describe(StandInPack::write({{l.id, l.count}})).front() + (l.pouch ? ", in the dry pouch" : "")});
            use = false;
        }
    }

    m_noises = std::move(m_nextNoises);
    m_nextNoises.clear();
    PlayerView me{feet, m_motor->velocity(), m_motor->crouched() ? m_tuning.move.crouchHeight : m_tuning.move.standHeight, alive(), m_motor->crouched()};
    StandInMachine::View v;
    v.player = &me;
    v.noises = &m_noises;
    v.tuning = &m_tuning;
    v.physics = &m_physics;
    v.ground = [](const vec3& p) { return RaidGround::height(p.z); };
    v.water = water();
    v.rng = &m_rng;
    v.hurt = [this](float damage, const vec3& from) { hurt(damage, from); };
    for (StandInMachine& m : m_machines) m.step(v, dt);

    m_raid->step({feet, alive(), use}, dt);
    for (RaidEvent& e : m_raid->events) {
        if (e.noise > 0.0f) m_nextNoises.push_back({e.at, e.noise, false}); // the machines hear it in the next step
        events.push_back(std::move(e));
    }
    m_raid->events.clear();
}

void RaidSim::skipAhead(float seconds) {
    for (float t = 0.0f; t < seconds && running(); t += 0.25f) {
        m_raid->step({m_motor->feet(), alive(), false}, 0.25f);
        for (RaidEvent& e : m_raid->events) events.push_back(std::move(e));
        m_raid->events.clear();
    }
}

} // namespace wl
