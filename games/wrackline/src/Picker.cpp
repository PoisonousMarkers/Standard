// The Picker: a low cart that weaves up to you, fires a burst straight ahead at knee height and
// drives off with its battery toward you.
// Nodes and part names are those of models/stage-03/picker.glb (art/.../model-conventions-style-c.md).
#include "Robots.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kAmber = color::hex(0xff8a14), kLamp = color::hex(0xeaf1ff), kRed = color::hex(0xff2413);
const vec3 kShell = color::hex(0xd9d5c8), kDark = color::hex(0x2c2f31);

// Metres above the ground, front is -Z.
const vec3 kHull{0.0f, 0.241f, 0.0f}, kBattery{0.0f, 0.271f, 0.337f}, kHead{0.0f, 0.389f, -0.031f}, kStack{0.13f, 0.42f, -0.031f}, kMuzzle{0.198f, 0.451f, -0.551f};
constexpr float kRadius = 0.125f;
constexpr float kTurns = 360.0f;  // degrees a second
constexpr float kSearches = 4.0f; // m/s, PLACEHOLDER
constexpr float kGains = 20.0f;   // m/s²
constexpr int kShots = 6;         // in a burst: three slots in each stack
constexpr float kShotEvery = 0.08f, kFollows = 40.0f; // s; degrees a second it still turns after you: more than you walk with your gun up, less than you jog. PLACEHOLDERS
constexpr float kSlots = -0.0135f, kSlotGap = 0.075f, kKicks = 0.030f; // m, up from its muzzle to the middle slot, from slot to slot, and how far a stack jumps back
constexpr float kHeadRises = 0.03f, kHeadTurns = 320.0f; // m; degrees a second

ChassisSpec spec() {
    ChassisSpec s;
    s.hull = kHull;
    s.wheelRadius = kRadius;
    s.travelUp = 0.06f;
    s.travelDown = 0.04f;
    s.foldTo = 0.13f;
    s.steering = 30.0f;
    struct End { const char* name; float x, z; };
    for (const End& e : {End{"FL", -1, -1}, End{"FR", 1, -1}, End{"RL", -1, 1}, End{"RR", 1, 1}})
        s.wheels.push_back({e.name, {0.18f * e.x, 0.223f, 0.194f * e.z}, {0.215f * e.x, 0.205f, 0.262f * e.z}, {0.25f * e.x, 0.125f, 0.289f * e.z}});
    return s;
}

float wrap(float a) { return std::remainder(a, math::kTau); }
float yawTo(const vec3& d) { return std::atan2(-d.x, -d.z); }
float flatDistance(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
vec3 flatWay(const vec3& from, const vec3& to) { return glm::normalize(vec3(to.x - from.x, 0.0f, to.z - from.z) + vec3(0, 0, 1.0e-4f)); }
quat turnX(float a) { return glm::angleAxis(a, math::kRight); }
quat turnY(float a) { return glm::angleAxis(a, math::kUp); }
} // namespace

void Robot::buildPicker(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    m_body.core = m_body.maxCore = t.pickerCore;
    const int core = m_body.add("body", PartKind::Core);
    const int battery = m_body.add("weak_battery", PartKind::Weak);
    if (c.art->picker) c.world->add<RobotModel>(m_root).set(c.art->picker);
    m_chassis = std::make_unique<Chassis>();
    const ChassisSpec s = spec();
    m_chassis->build(*c.world, m_root, s);
    m_torso = m_chassis->hull();
    const auto box = [&](int part, const vec3& at, const vec3& size, const vec3& colour) { piece(c, m_torso, part, Shape::Box, at - kHull, size, colour); };
    box(core, {0, 0.215f, -0.045f}, {0.42f, 0.18f, 0.64f}, kShell);
    box(core, {0, 0.300f, 0.25f}, {0.40f, 0.09f, 0.14f}, kShell);
    lamp(c, m_torso, battery, Shape::Box, kBattery - kHull, {0.274f, 0.166f, 0.10f}, kAmber, 6.0f);
    // Its head carries the emitters and the eye.
    m_gun = node(c, m_torso, kHead - kHull, "gun");
    piece(c, m_gun, core, Shape::Box, vec3(0, 0.455f, -0.02f) - kHead, {0.155f, 0.145f, 0.65f}, kDark);
    piece(c, m_gun, core, Shape::Box, vec3(0, 0.355f, -0.03f) - kHead, {0.21f, 0.10f, 0.24f}, kDark);
    m_eye = lamp(c, m_gun, -1, Shape::Box, vec3(0, 0.474f, -0.326f) - kHead, {0.06f, 0.06f, 0.012f}, kLamp, 3.0f);
    for (size_t i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        m_emitters[i] = m_body.add(i == 0 ? "part_emitter_L" : "part_emitter_R", PartKind::Part, t.pickerEmitter);
        const vec3 out{side, 1.0f, 1.0f};
        const Entity stack = node(c, m_gun, kStack * out - kHead, i == 0 ? "emitter_L" : "emitter_R");
        piece(c, stack, m_emitters[i], Shape::Box, (vec3(0.200f, 0.442f, -0.12f) - kStack) * out, {0.20f, 0.225f, 0.89f}, kDark);
        m_glows[i] = lamp(c, stack, -1, Shape::Box, (kMuzzle - kStack) * out, {0.08f, 0.16f, 0.012f}, kLamp, 1.0f);
        m_muzzles[i] = node(c, stack, (kMuzzle - kStack) * out, i == 0 ? "muzzle_L" : "muzzle_R");
    }
    for (size_t i = 0; i < s.wheels.size(); ++i) {
        const Chassis::Leg& leg = m_chassis->legs()[i];
        m_wheelParts.push_back(m_body.add(std::string("part_wheel_") + s.wheels[i].name, PartKind::Part, t.pickerWheel));
        piece(c, leg.shin, -1, Shape::Box, 0.5f * (s.wheels[i].hub - s.wheels[i].knee), {0.03f, 0.09f, 0.04f}, kDark);
        piece(c, leg.hub, m_wheelParts.back(), Shape::Wheel, vec3(std::copysign(0.014f, s.wheels[i].hub.x), 0, 0), {0.114f, 2.0f * kRadius, 2.0f * kRadius}, kDark);
        m_arms.push_back(node(c, m_torso, s.wheels[i].hip - kHull, "Arm"));
    }
    if (auto* model = c.world->tryGet<RobotModel>(m_root)) {
        model->bind("root", m_root);
        model->bind("hull", m_torso);
        model->bind("gun", m_gun);
        for (size_t i = 0; i < 2; ++i) {
            const std::string end = i == 0 ? "_L" : "_R";
            model->bind("emitter" + end, c.world->parent(m_muzzles[i]));
            model->bind("muzzle" + end, m_muzzles[i]);
        }
        for (size_t i = 0; i < s.wheels.size(); ++i) {
            model->bind(std::string("arm_") + s.wheels[i].name, m_arms[i]);
            model->bind(std::string("wheel_") + s.wheels[i].name, m_chassis->legs()[i].wheel);
        }
    }
}

// --- What it does with itself ---------------------------------------------------------------

void Robot::pickerDoes(Rush what) {
    m_rush = what;
    m_rushTime = 0.0f;
    m_turnTime = 0.0f;
    m_warn = 0.0f;
    m_blocked = false;
    m_shotsLeft = 0;
}

int Robot::emittersLeft() const { return (lost(m_emitters[0]) ? 0 : 1) + (lost(m_emitters[1]) ? 0 : 1); }

// One straight shot out of the next slot: left and right in turn, from the top of each stack down.
void Robot::pickerFires(RobotContext& c) {
    const RobotTuning& t = c.tuning->robots;
    const int shot = kShots - m_shotsLeft--;
    const size_t i = static_cast<size_t>(shot % 2);
    if (lost(m_emitters[i])) return;
    const float slot = kSlotGap * static_cast<float>(1 - shot / 2);
    const vec3 from = vec3(c.world->worldMatrix(m_muzzles[i]) * vec4(0.0f, kSlots + slot, 0.0f, 1.0f));
    const float level = c.onSlope({from.x, m_position.y, from.z}, m_position).y + t.pulseHeight + slot;
    // The way its barrels point, and along the ground: `way` rises as that does.
    vec3 way = yawForward(m_yaw);
    const vec3 to = m_position + way * t.pickerStops;
    if (const float rise = c.onSlope(to, m_position).y - to.y; rise != 0.0f) way = glm::normalize(way + vec3(0.0f, rise / t.pickerStops, 0.0f));
    c.pulse(from, way, t.pulseDamage, level);
    emit(c, Fx::RobotPulse, from, way);
    m_recoil = 1.0f;
    m_chassis->kick(0.12f, 0.0f, 0.0f);
}

void Robot::pickerFights(RobotContext& c, float dt, bool sees) {
    const RobotTuning& t = c.tuning->robots;
    const float distance = flatDistance(m_position, m_lastSeen), pace = m_crippled ? t.pickerCrawl : t.pickerRun;
    const float turns = math::radians(kTurns), off = wrap(yawTo(m_lastSeen - m_position) - m_yaw);
    const bool ram = emittersLeft() == 0;
    const float follows = ram ? 0.0f : math::radians(kFollows); // a ram goes where it looked
    // A crawling one fires as soon as its pulses reach you.
    const float stops = m_crippled ? std::max(t.pickerStops, t.pulseReach - 1.0f) : t.pickerStops;
    if (m_rush == Rush::Weave && takesCover(c, dt, sees)) return;
    m_rushTime += dt;
    m_turnTime -= dt;
    switch (m_rush) {
    case Rush::Weave: {
        const bool there = distance < stops + (m_crippled ? 0.1f : 0.75f); // it takes that much to stop
        if (sees && (there || ((m_blocked || m_chassis->atWater()) && distance < t.pulseReach))) {
            halt();
            if (std::abs(m_chassis->speed()) < 0.5f) m_chassis->turn(math::clamp(off * 9.0f, -turns, turns));
            if (std::abs(m_chassis->speed()) < 0.3f && std::abs(off) < 0.10f && c.mayAttack(m_position)) {
                pickerDoes(Rush::Warn);
                m_warn = std::max(t.pickerWarning, 0.01f);
                emit(c, Fx::PulseCharge, eye());
            }
            break;
        }
        if (m_turnTime > 0.0f && m_chassis->going()) break;
        // To one side of you, then to the other, but never past you.
        m_turnTime = c.random(1.0f, 2.0f);
        const vec3 to = flatWay(m_position, m_lastSeen);
        const float left = distance - (sees ? stops : 0.5f);
        vec3 next = m_lastSeen - to * (sees ? stops : 0.0f);
        if (left > 3.0f && !m_crippled) {
            m_side = -m_side;
            const vec3 aside = m_position + turnY(m_side * c.random(0.40f, 0.70f)) * to * std::min(pace * m_turnTime + 1.0f, left);
            if (const vec3 beside = within(c, aside, 1.0f, m_position); !c.nav->raycast(m_position, beside)) next = beside;
            else m_turnTime = 0.6f;
        }
        const auto on = c.nav->nearestPoint(within(c, next, 1.0f));
        m_blocked = !on || flatDistance(*on, m_position) < 0.6f; // no closer than this: you are up on something
        if (!m_blocked) m_chassis->go(*c.nav, m_position, *on, pace, false);
        break;
    }
    case Rush::Warn:
        halt();
        m_chassis->turn(math::clamp(off * 14.0f, m_warn > 0.2f ? -0.35f * turns : -follows, m_warn > 0.2f ? 0.35f * turns : follows)); // then it is all but committed
        m_warn -= dt;
        if (m_warn > 0.0f) break;
        if (ram) {
            pickerDoes(Rush::Ram);
            const vec3 ahead = within(c, m_position + yawForward(m_yaw) * (distance + 2.0f), 0.8f, m_position);
            const NavRayHit wall = c.nav->raycast(m_position, ahead);
            m_chassis->go(*c.nav, m_position, wall ? wall.point : ahead, pace, false);
        } else {
            pickerDoes(Rush::Fire);
            m_shotsLeft = kShots;
            m_shotTimer = kShotEvery;
            ++m_bursts;
            pickerFires(c);
        }
        break;
    case Rush::Fire:
        halt();
        m_chassis->turn(math::clamp(off * 14.0f, -follows, follows));
        m_shotTimer -= dt;
        while (m_shotsLeft > 0 && m_shotTimer <= 1.0e-4f) {
            pickerFires(c);
            m_shotTimer += kShotEvery;
        }
        if (m_shotsLeft == 0 && m_shotTimer <= 0.0f) pickerDoes(Rush::Away); // the last one out of the barrel first
        break;
    case Rush::Ram: {
        const vec3 d = glm::inverse(m_chassis->leans() ? upright() : turnY(m_yaw)) * (c.player.feet - m_position);
        const bool hits = c.player.alive && std::abs(d.x) < 0.55f && d.z < 0.2f && d.z > -0.95f && std::abs(d.y) < 0.3f;
        if (hits) {
            emit(c, Fx::Melee, m_position + vec3(0, 0.3f, 0) + yawForward(m_yaw) * 0.6f);
            c.hurtPlayer(t.pickerRam, m_position);
        }
        if (hits || !m_chassis->going() || m_rushTime > 2.5f) pickerDoes(Rush::Away);
        break;
    }
    case Rush::Away:
        // Round, and off. Its battery faces you all the way.
        if (m_rushTime >= t.pickerAway || m_crippled) {
            if (m_crippled && m_rushTime < t.pickerAway) {
                halt();
                break;
            }
            pickerDoes(Rush::Weave);
            break;
        }
        if (m_turnTime <= 0.0f || !m_chassis->going()) {
            m_turnTime = 0.7f;
            const vec3 away = flatWay(c.player.feet, m_position);
            vec3 best = m_position;
            float most = -1.0e9f;
            for (int i = 0; i < 9; ++i) {
                const float turn = 0.28f * static_cast<float>((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f);
                const vec3 way = within(c, m_position + turnY(turn) * away * 11.0f, 1.0f, m_position);
                const NavRayHit wall = c.nav->raycast(m_position, way);
                const vec3 to = wall ? wall.point : way;
                if (!dry(to)) continue;
                const float score = flatDistance(to, m_position) - 3.0f * std::abs(turn);
                if (score > most) {
                    most = score;
                    best = to;
                }
            }
            m_chassis->go(*c.nav, m_position, best, pace, false);
        }
        break;
    }
}

void Robot::stepPicker(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    m_clock += dt;
    m_moodTime += dt;
    const bool sees = exposure(c, 360.0f, t.pickerSees) > 0.0f;
    if (sees) {
        saw(c);
        m_notice = std::min(m_notice + dt / std::max(t.pickerNotice * (c.player.crouched ? 2.0f : 1.0f) * (wary() ? 0.65f : 1.0f), 0.01f), 1.0f);
        if (m_notice >= 1.0f && m_mood != Mood::Hostile) {
            setMood(c, Mood::Hostile);
            pickerDoes(Rush::Weave);
        }
    } else {
        m_unseen += dt;
        if (m_mood != Mood::Hostile) m_notice = std::max(m_notice - 0.5f * dt, 0.0f);
        const bool busy = m_rush == Rush::Warn || m_rush == Rush::Fire || m_rush == Rush::Ram;
        if (m_mood == Mood::Hostile && !busy && (m_unseen > t.loseSightTime || !c.player.alive)) setMood(c, c.player.alive ? Mood::Searching : Mood::Working);
    }
    if (m_mood != Mood::Hostile)
        for (const Noise& n : c.noises)
            if (glm::length(n.position - m_position) < n.radius && (n.gunfire || m_mood != Mood::Searching)) {
                m_lastSeen = n.position;
                m_wits.way = vec3(0.0f);
                setMood(c, m_mood == Mood::Searching ? Mood::Searching : Mood::Curious);
            }

    const float pace = m_crippled ? t.pickerCrawl : 2.0f;
    const auto tide = stepTide(c, dt);
    if (tide == TideRetreat::State::Leaving) { // whatever its mood; of that, only its patience runs on
        m_chassis->go(*c.nav, m_position, m_tide.goal(), m_crippled ? t.pickerCrawl : t.pickerRun, false);
        if (m_mood != Mood::Hostile && m_mood != Mood::Working && m_moodTime > t.curiousTime) setMood(c, Mood::Working);
    } else switch (m_mood) {
    case Mood::Hostile: pickerFights(c, dt, sees); break;
    case Mood::Working:
        if (tide == TideRetreat::State::Waiting) { // for the ebb
            if (flatDistance(m_position, m_tide.goal()) > 2.0f) m_chassis->go(*c.nav, m_position, m_tide.goal(), pace, false);
            break;
        }
        if (m_marches > 0.0f && tide != TideRetreat::State::Stranded) {
            m_chassis->go(*c.nav, m_position, m_marchTo, m_marches, false);
            break;
        }
        if (m_route.empty() || tide == TideRetreat::State::Stranded) break;
        if (m_wait > 0.0f) {
            m_wait -= dt;
        } else if (flatDistance(m_position, m_route[m_leg]) < 1.0f || m_moodTime > 25.0f || m_chassis->atWater()) {
            m_moodTime = 0.0f;
            m_leg = static_cast<size_t>(c.random(0.0f, static_cast<float>(m_route.size()) - 0.01f));
            if (c.tide && !dry(m_route[m_leg])) nextStop(c);
            m_wait = 1.2f;
            halt();
        } else {
            m_chassis->go(*c.nav, m_position, m_route[m_leg], pace, false);
        }
        break;
    case Mood::Searching: // in and out between the things you could sit behind
        if (m_moodTime > t.searchTime || !looksForYou(c, dt, m_crippled ? pace : kSearches, 3)) givesUp(c);
        break;
    default: // has heard something: goes to look
        if (c.chase > 0.0f && m_wits.ducks > 0.0f) { // behind something from shots it can't get at
            m_wits.ducks -= dt;
            if (m_wits.ducks <= 0.0f) m_wits.stop = 0.0f;
            break;
        }
        m_wits.ducks = std::min(m_wits.ducks + dt, 0.0f);
        if (const vec3 edge = within(c, m_lastSeen, 1.0f); flatDistance(m_position, edge) < 2.0f && flatDistance(edge, m_lastSeen) > 6.0f) {
            m_wits.stop += dt; // as near as it comes: it has a look, and doesn't stay to be shot at
            if (c.chase > 0.0f && m_wits.stop > 2.0f && goesBehind(c)) break;
        }
        m_chassis->go(*c.nav, m_position, within(c, m_lastSeen, 1.0f), 2.0f * pace, false);
        if (m_moodTime > t.curiousTime || (flatDistance(m_position, m_lastSeen) < 1.5f && !m_attends)) givesUp(c);
        break;
    }
    if (stranded()) halt(); // in the water: it only turns
    if (m_mood == Mood::Hostile) status(c, kRed, m_warn > 0.0f || m_rush == Rush::Fire ? 14.0f : 6.0f);
    else status(c, kLamp, m_mood == Mood::Working ? 2.6f + 1.8f * std::sin(m_clock * 1.6f) : 4.0f + 3.0f * std::sin(m_clock * 6.0f));
    pickerPose(c, dt);
}

// Its head follows you all round, whatever way it drives. The emitters stand close over the hull: it rises first,
// then it turns. To fire and to ram it looks ahead again and comes down.
void Robot::pickerLooks(World& w, float dt) {
    if (!m_dead) {
        const bool looks = (m_mood == Mood::Hostile || m_mood == Mood::Curious || m_mood == Mood::Searching) && m_rush != Rush::Warn && m_rush != Rush::Fire && m_rush != Rush::Ram && emittersLeft() > 0;
        const bool searches = m_mood == Mood::Searching && m_wits.began;
        const float want = !looks ? 0.0f : searches && m_wits.stop > 0.0f ? 2.2f * std::sin(m_clock * 2.6f) : wrap(yawTo((searches ? m_wits.goal : m_lastSeen) - m_position) - m_yaw);
        const bool up = looks || std::abs(m_headYaw) > 0.02f;
        m_headUp = math::saturate(m_headUp + (up ? dt : -dt) / 0.12f);
        const float most = math::radians(kHeadTurns) * dt, turn = wrap(want - m_headYaw) * (1.0f - std::exp(-14.0f * dt));
        if (m_headUp >= 1.0f) m_headYaw = wrap(m_headYaw + math::clamp(turn, -most, most));
        else if (!up) m_headYaw = math::damp(m_headYaw, 0.0f, 25.0f, dt);
    }
    Transform& head = w.get<Transform>(m_gun);
    head.position = kHead - kHull + vec3(0, kHeadRises * m_headUp * m_headUp * (3.0f - 2.0f * m_headUp), 0);
    head.rotation = turnY(m_headYaw);
}

void Robot::pickerPose(RobotContext& c, float dt) {
    const RobotTuning& t = c.tuning->robots;
    World& w = *c.world;
    wheelsLetGo(c);
    if (m_crippled) m_chassis->slow(t.pickerCrawl);
    m_chassis->settle = m_warn > 0.0f ? 0.03f : 0.0f;
    m_chassis->step(w, *c.physics, *c.nav, m_position, m_yaw, math::radians(kTurns), kGains, dt);
    Transform& root = w.get<Transform>(m_root);
    root.position = m_position;
    root.rotation = turnY(m_yaw);
    hullShapePose(w);
    // Each leg swings about its hip so that it points at its hub.
    const ChassisSpec s = spec();
    for (size_t i = 0; i < m_arms.size(); ++i) {
        const vec3 rest = s.wheels[i].hub - s.wheels[i].hip;
        const vec3 hub = vec3(glm::inverse(w.worldMatrix(m_torso)) * w.worldMatrix(m_chassis->legs()[i].hub)[3]) + kHull - s.wheels[i].hip;
        w.get<Transform>(m_arms[i]).rotation = turnX(wrap(std::atan2(-hub.y, hub.z) - std::atan2(-rest.y, rest.z)));
    }
    pickerLooks(w, dt);
    m_recoil = math::damp(m_recoil, 0.0f, m_shotsLeft > 0 ? 26.0f : 9.0f, dt); // of the side that fired last
    // The emitters brighten as they charge.
    const float charge = m_warn > 0.0f ? 1.0f - math::saturate(m_warn / std::max(t.pickerWarning, 0.01f)) : 0.0f;
    auto* model = w.tryGet<RobotModel>(m_root);
    size_t last = static_cast<size_t>((m_shotsLeft + 1) % 2);
    if (lost(m_emitters[last])) last = 1 - last;
    const float ready = m_rush == Rush::Fire && m_shotsLeft > 0 ? 1.0f : charge * charge; // it stays lit until the burst is over
    for (size_t i = 0; i < 2; ++i) {
        const float recoil = i == last ? m_recoil : 0.0f;
        w.get<Transform>(w.parent(m_muzzles[i])).position = kStack * vec3(i == 0 ? -1.0f : 1.0f, 1.0f, 1.0f) - kHead + vec3(0.0f, 0.0f, kKicks * recoil);
        if (model) model->glow(i == 0 ? "part_emitter_L" : "part_emitter_R", kRed, m_dead ? 0.0f : 1.6f + 14.0f * ready + 18.0f * recoil);
        if (!w.valid(m_glows[i])) continue;
        if (auto* mr = w.tryGet<MeshRenderer>(m_glows[i])) {
            mr->material.emissive = ready > 0.0f || recoil > 0.05f ? kRed : kLamp;
            mr->material.emissiveIntensity = m_dead || lost(m_emitters[i]) ? 0.0f : 1.0f + 16.0f * ready + 20.0f * recoil;
            mr->visible = !lost(m_emitters[i]);
        }
    }
}

// --- The end --------------------------------------------------------------------------------

void Robot::pickerShutsDown(RobotContext& c, float dt) {
    constexpr float kFall = 0.22f;
    const float t = m_deadTime, before = t - dt;
    const auto passes = [&](float when) { return before < when && t >= when; };
    m_warn = 0.0f;
    float last = 0.0f;
    for (size_t i = 0; i < m_givesWay.size(); ++i) {
        const float u = math::saturate((t - m_givesWay[i]) / kFall);
        buckles(i, u * u * (i % 3 == 0 ? 1.0f : 0.8f)); // it never lies quite level
        last = std::max(last, m_givesWay[i] + kFall);
    }
    if (m_burst && passes(0.10f)) {
        // The battery goes up and throws its back off the ground.
        const vec3 back = -yawForward(m_yaw);
        emit(c, Fx::PartBreak, vec3(c.world->worldMatrix(m_torso) * vec4(kBattery - kHull, 1.0f)), back);
        throwPart(c, m_body.find("weak_battery"), back * 3.0f + vec3(0, 3.5f, 0), 0.0f);
        m_chassis->kick(-2.5f, c.random(-1.0f, 1.0f), 1.0f);
    }
    pickerPose(c, dt);
    if (m_landed == 0.0f && t >= last) {
        m_landed = t;
        emit(c, Fx::RobotFall, m_position);
        m_chassis->kick(c.random(-0.8f, 0.8f), c.random(-1.0f, 1.0f), 0.3f);
        int wheels = 0;
        for (int part = 1; part < static_cast<int>(m_body.parts.size()); ++part) {
            const PartKind kind = m_body.parts[static_cast<size_t>(part)].kind;
            if (kind != PartKind::Part || lost(part)) continue;
            const bool wheel = std::find(m_wheelParts.begin(), m_wheelParts.end(), part) != m_wheelParts.end();
            if (wheel && (wheels >= 2 || c.random(0, 1) > 0.6f)) continue;
            wheels += wheel;
            losesPart(c, part, vec3(c.random(-0.8f, 0.8f), c.random(0.8f, 1.8f), c.random(-0.8f, 0.8f)), c.random(0.0f, 0.15f));
        }
    }
    const float left = 1.0f - math::saturate(t / 0.5f);
    status(c, kRed, std::fmod(t, 0.13f) < 0.07f ? 8.0f * left : 0.0f);
    for (const Piece& p : m_pieces)
        if (p.lamp && p.part >= 0)
            if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = 5.0f * (1.0f - math::saturate(t / 1.2f));
    if (auto* model = c.world->tryGet<RobotModel>(m_root)) model->glow("weak_battery", kAmber, 5.0f * (1.0f - math::saturate(t / 1.2f)));
    if (m_landed > 0.0f && t >= m_landed + 0.8f) m_finished = true;
}

} // namespace wl
