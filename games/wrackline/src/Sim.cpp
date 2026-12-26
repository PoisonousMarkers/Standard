#include "Sim.h"
#include "Machine.h"
#include "Steps.h"
#include "core/Profile.h"
#include "Props.h"
#include "GunParts.h"
#include <algorithm>

namespace wl {

namespace {
constexpr float kReach = 300.0f; // how far the dot looks
// PLACEHOLDER: a last resort against a small machine, with time to draw the foot back.
struct KickTuning {
    float duration = 0.60f, contact = 0.40f; // seconds, fraction of the motion
    float reach = 1.12f, height = 0.61f, width = 0.18f, rise = 0.28f;
    float damage = 24.0f, heard = 9.0f;
};
constexpr KickTuning kKick;
constexpr u32 kShootable = kLayerWorld | kLayerRobotPart;

// Shortest distance between two segments, and where on the first one.
float segmentDistance(const vec3& p, const vec3& q, const vec3& a, const vec3& b, float& s) {
    const vec3 d1 = q - p, d2 = b - a, r = p - a;
    const float l1 = glm::dot(d1, d1), l2 = glm::dot(d2, d2), f = glm::dot(d2, r), c = glm::dot(d1, r), m = glm::dot(d1, d2);
    const float denominator = l1 * l2 - m * m;
    s = denominator > 1.0e-8f ? math::saturate((m * f - c * l2) / denominator) : 0.0f;
    float t = l2 > 1.0e-8f ? (m * s + f) / l2 : 0.0f;
    if (t < 0.0f || t > 1.0f) {
        t = math::saturate(t);
        s = l1 > 1.0e-8f ? math::saturate((m * t - c) / l1) : 0.0f;
    }
    return glm::length((p + d1 * s) - (a + d2 * t));
}

Mark markOf(const HitResult& h) {
    return h.killed                       ? Mark::Kill
           : h.plateBroke                 ? Mark::PlateBreak
           : h.partBroke                  ? Mark::PartBreak
           : h.kind == PartKind::Weak     ? Mark::Weak
           : h.kind == PartKind::Plate    ? Mark::Plate
                                          : Mark::Hit;
}
} // namespace

Sim::Sim(World& world, PhysicsWorld& physics, Navigation& nav, const Tuning& tuning, const Art& art, u32 seed) : Sim(world, physics, nav, tuning, art, nullptr, seed) {}
Sim::Sim(World& world, PhysicsWorld& physics, Navigation& nav, const Tuning& tuning, const Art& art, const wl::Field& field, u32 seed) : Sim(world, physics, nav, tuning, art, &field, seed) {}

Sim::Sim(World& world, PhysicsWorld& physics, Navigation& nav, const Tuning& tuning, const Art& art, const wl::Field* field, u32 seed)
    : m_world(world), m_physics(physics), m_nav(nav), m_t(tuning), m_loadout(tuning), m_wideNav(world, physics), m_smallNav(world, physics), m_hearing(tuning.hearing), m_gadgets(world, physics, tuning.gadgets), m_line(world, physics, tuning.lineGun), m_rng(seed) {
    m_line.setHas(!field);
    if (field) {
        m_field = *field;
        m_field->build(world, art);
    } else {
        m_yard.build(world, art);
    }
    physics.sync();
    if (m_field && m_field->navigate) {
        if (!m_field->navigate(world, physics, nav, m_wideNav, m_smallNav)) SD_ERROR("WRACKLINE: the ground has no navmesh, so the robots will stand still");
    } else {
        if (!nav.build(m_field ? m_field->nav : Yard::navigation())) SD_ERROR("WRACKLINE: the ground has no navmesh, so the robots will stand still");
        if (!m_wideNav.build(m_field ? m_field->wideNav : m_yard.wideNavigation())) SD_ERROR("WRACKLINE: no navmesh for the Bulwark, so it will stand still");
        if (m_field && m_field->smallNav && !m_smallNav.build(*m_field->smallNav)) SD_ERROR("WRACKLINE: no navmesh for the Picker, so it takes the Drover's");
    }
    m_playerEntity = world.create("Player");
    m_guns = std::make_unique<GunRack>(tuning, &m_loadout);
    m_motor = std::make_unique<PlayerMotor>(physics, (m_field ? m_field->start : m_yard.start(Area::Course)).position, m_playerEntity, tuning.move);

    m_context.world = &world;
    m_context.physics = &physics;
    m_context.nav = &nav;
    m_context.wideNav = &m_wideNav;
    if (m_smallNav.hasNavMesh()) m_context.smallNav = &m_smallNav;
    m_context.art = &art;
    m_context.tuning = &tuning;
    m_context.fx = &fx;
    m_context.rng = &m_rng;
    m_context.rockets = &m_rockets;
    m_context.shoot = [this](const vec3& from, const vec3& direction, float damage) {
        Bullet b;
        b.position = b.previous = b.origin = from;
        b.velocity = direction * m_t.robots.robotBulletSpeed;
        b.gravity = 0.0f; // straight, so a dodge is judged on the line you can see
        b.robot = true;
        b.damage = damage;
        m_bullets.push_back(b);
    };
    m_context.pulse = [this](const vec3& from, const vec3& direction, float damage, float height) {
        Bullet b;
        b.position = b.previous = b.origin = from;
        b.velocity = direction * m_t.robots.pulseSpeed;
        b.gravity = 0.0f;
        b.robot = b.pulse = true;
        b.damage = damage;
        b.level = height;
        b.drop = from.y - height;
        m_bullets.push_back(b);
    };
    m_context.rail = [this](const vec3& from, const vec3& way, float damage, float reach) { fireRail(from, way, damage, reach); };
    const auto shell = [this](const vec3& from, const vec3& to, float flight, float damage, float radius, float high) {
        const RayHit top = m_physics.raycast(Ray{to + vec3(0, 25, 0), vec3(0, -1, 0)}, 30.0f, kLayerWorld);
        m_shells.push_back({from, top ? top.point : to, 0.0f, std::max(flight, 0.1f), damage, radius, high});
    };
    m_context.lob = [shell](const vec3& from, const vec3& to, float flight, float damage, float radius) { shell(from, to, flight, damage, radius, 8.0f); };
    m_context.drop = [shell](const vec3& from, const vec3& to, float flight, float damage, float radius) { shell(from, to, flight, damage, radius, 9.81f * flight * flight / 8.0f); };
    m_context.smoked = [this](const vec3& from, const vec3& to) { return m_smoke.blocks(from, to, m_t.gadgets.seesThrough); };
    m_context.hurtPlayer = [this](float damage, const vec3& from) { hurt(damage, from); };
    if (m_field) {
        m_context.ground = m_field->ground;
        m_context.tide = m_field->dry ? nullptr : &m_tide;
        m_tide.set(0.0);
        if (!m_field->dry) m_water = m_tide.water();
        tryGadgets();
        return;
    }
    buildPickups(art);
    for (int a = 0; a < static_cast<int>(Area::Count); ++a) spawnArea(static_cast<Area>(a));
    start(Area::Course);
}

void Sim::emit(Fx type, const vec3& at, const vec3& normal, int value, float strength) { fx.push_back({type, at, normal, value, strength}); }

// --- Areas ----------------------------------------------------------------------------

Robot& Sim::spawn(Area area, RobotKind kind, const vec3& at, float yaw, const Zone& home, std::vector<vec3> route) {
    const int id = m_nextId++;
    m_homes[id] = area;
    m_robots.push_back(std::make_unique<Robot>(m_context, id, kind, at, yaw, home, std::move(route)));
    return *m_robots.back();
}

void Sim::clearRobots(const std::function<bool(const Robot&)>& which) {
    std::erase_if(m_robots, [&](const std::unique_ptr<Robot>& r) {
        if (!which(*r)) return false;
        r->remove(m_context);
        m_homes.erase(r->id());
        return true;
    });
}

void Sim::spawnPosts() {
    clearRobots([](const Robot&) { return true; });
    m_world.flushDestroyed(); // else the new ones bump into them
    m_physics.sync();
    m_context.taken.clear();
    m_context.attacks.clear();
    m_context.lastBehind = -1.0e9f;
    m_nextId = 1; // the same numbers every time: a saved raid knows them by these
    for (const Post& p : m_field->posts) spawn(Area::Raid, p.kind, p.at.position, p.at.yaw, p.home, p.route);
}

void Sim::setGuests(std::vector<RobotKind> kinds) {
    m_guests = std::move(kinds);
    spawnArea(Area::Arena);
    spawnArea(Area::Heavy);
}

void Sim::plan(const Spot& start, std::vector<Post> posts) {
    if (!m_field) return;
    m_field->start = start;
    m_field->posts = std::move(posts);
}

int Sim::arrive(const Post& p) {
    if (!m_field) return -1;
    m_field->posts.push_back(p);
    return spawn(Area::Raid, p.kind, p.at.position, p.at.yaw, p.home, p.route).id();
}

Robot* Sim::robot(int id) { return find(id); }

void Sim::spawnArea(Area area) {
    refreshContext();
    if (m_field) {
        spawnPosts();
        return;
    }
    clearRobots([&](const Robot& r) { return m_homes[r.id()] == area; });
    const float west = 0.5f * math::kPi;
    switch (area) {
    case Area::Range:
        for (const vec3& p : m_yard.targetSpots) spawn(area, RobotKind::Board, p, west, m_yard.range);
        for (const vec3& p : m_yard.plateSpots) spawn(area, RobotKind::RackPlate, p, west, m_yard.range);
        spawn(area, RobotKind::Dummy, {-20.0f, 0.0f, -36.8f}, west, m_yard.range);
        m_board = {};
        break;
    case Area::Pen: spawn(area, RobotKind::Drover, m_yard.penRoute[3], west, m_yard.pen, m_yard.penRoute); break;
    case Area::Heavy: {
        size_t n = 0;
        for (const RobotKind k : m_guests)
            if (Automaton::heavy(k)) spawn(area, k, m_yard.heavyRoute[(2 * n++) % m_yard.heavyRoute.size()], west, m_yard.heavy, m_yard.heavyRoute);
        if (n == 0) spawn(area, RobotKind::Bulwark, m_yard.heavyRoute[0], west, m_yard.heavy, m_yard.heavyRoute);
        break;
    }
    case Area::Locker: spawn(area, RobotKind::Locker, m_yard.lockerRoute[0], -west, m_yard.locker, m_yard.lockerRoute); break;
    case Area::Arena: {
        m_arenaTimer = 0.0f;
        if (!m_guests.empty()) {
            for (size_t i = 0; i < m_guests.size(); ++i) {
                if (Automaton::heavy(m_guests[i])) continue;
                const vec3 at = m_yard.arenaRoute[(2 * i) % m_yard.arenaRoute.size()];
                spawn(area, m_guests[i], Automaton::airborne(m_guests[i]) ? at + vec3(0, 7.5f, 0) : at, west, m_yard.arena, m_yard.arenaRoute);
            }
            break;
        }
        const auto& s = m_yard.pickerSpots;
        spawn(area, RobotKind::Drover, {48, 0, -14}, west, m_yard.arena, m_yard.arenaRoute);
        spawn(area, RobotKind::Lark, {42, 7.5f, -10}, west, m_yard.arena);
        spawn(area, RobotKind::Picker, s[0], west, m_yard.arena, s);
        spawn(area, RobotKind::Picker, s[3], west, m_yard.arena, s);
        m_arenaTimer = 0.0f;
        break;
    }
    default: break;
    }
}

void Sim::start(Area area) {
    m_area = m_field ? Area::Raid : area;
    const Spot s = m_field ? m_field->start : m_yard.start(area);
    m_motor->teleport(s.position);
    m_stood = s.position;
    m_crouchAgain = false;
    m_guns = std::make_unique<GunRack>(m_t, &m_loadout);
    m_change.stop();
    m_sinceChange = 10.0f;
    m_returned = {};
    m_aimBefore = 0.0f;
    m_recoil.clear();
    m_yaw = s.yaw;
    m_pitch = 0.0f;
    m_health = m_t.health.health;
    m_meleeBefore = m_melee = 1.0f;
    m_bandages = m_t.health.bandagesAtStart;
    m_bandageTime = m_stimTime = -1.0f;
    m_sinceTending = 10.0f;
    m_stims = 0; // these and the vest come with supply()
    wearVest(0.0f, 0.0f);
    for (Pickup& p : m_pickups) p.away = 0.0f;
    m_downTime = 0.0f;
    m_bullets.clear();
    m_shells.clear();
    m_hearing.clear();
    m_hearing.muffle(1.0f);
    m_context.clear = 1.0f;
    m_gadgets.reset();
    m_line.reset();
    m_lineUp = m_lineUpBefore = 0.0f;
    m_smoke.clear();
    m_distractions.reset();
    m_rockets.clear();
    m_past.clear();
    m_camera.snap();
    m_camera.step(m_physics, *m_motor, 0.0f, m_yaw, m_pitch, m_t, 1.0f / 60.0f);
    m_wasInWater = false;
    spawnArea(area);
}

void Sim::rules(float dt) {
    if (m_field) return; // nothing comes back, you neither
    // Down: a moment to see what happened, then the area starts over.
    if (!alive()) {
        m_downTime += dt;
        if (m_downTime > 2.5f) {
            restart();
            return;
        }
    }
    stepPickups(dt);

    // Single targets come back on their own, the arena when all of it is gone.
    std::vector<std::pair<RobotKind, vec3>> again;
    bool penEmpty = false, heavyEmpty = false, lockerEmpty = false, arenaLeft = false;
    for (const auto& r : m_robots) {
        const Area home = m_homes[r->id()];
        if (home == Area::Arena) {
            arenaLeft = arenaLeft || !r->finished();
        } else if (r->finished() && r->finishedFor() > (home == Area::Heavy || home == Area::Locker ? 10.0f : home == Area::Pen ? 5.0f : 2.0f)) {
            if (home == Area::Pen) penEmpty = true;
            else if (home == Area::Heavy) heavyEmpty = true;
            else if (home == Area::Locker) lockerEmpty = true;
            else again.emplace_back(r->kind(), r->position());
        }
    }
    if (penEmpty) spawnArea(Area::Pen);
    if (heavyEmpty) spawnArea(Area::Heavy);
    if (lockerEmpty) spawnArea(Area::Locker);
    for (const auto& [kind, at] : again) {
        clearRobots([&, k = kind, p = at](const Robot& r) { return r.finished() && r.kind() == k && glm::length(r.position() - p) < 0.1f; });
        spawn(Area::Range, kind, at, 0.5f * math::kPi, m_yard.range);
    }
    if (!arenaLeft) {
        if (m_arenaTimer == 0.0f) ++m_clears;
        m_arenaTimer += dt;
        if (m_arenaTimer > 4.0f) spawnArea(Area::Arena);
    }
}

// --- Bandages -------------------------------------------------------------------------------

void Sim::buildPickups(const Art& art) {
    const vec3 cloth = color::hex(0xe9e4d4), ochre = color::hex(0xe0b43a);
    for (const vec3& at : m_yard.bandageSpots) {
        Pickup p{at, 0.0f, {}};
        // A pale tin with an ochre band, lit a little so it can be found.
        const auto box = [&](const vec3& centre, const vec3& size, const vec3& colour, float glow) {
            const Entity e = m_world.create(Transform{at + centre, glm::angleAxis(0.5f, math::kUp), size});
            Material m;
            m.color = vec4(colour, 1.0f);
            m.roughness = 0.6f;
            m.emissive = colour;
            m.emissiveIntensity = glow;
            m_world.add<MeshRenderer>(e, art.cube, m);
            p.pieces.push_back(e);
        };
        if (const Prop* tin = art.props ? art.props->find("pickup_bandage") : nullptr) {
            for (const PropPart& part : tin->parts) {
                const Entity e = m_world.create(Transform::fromMatrix(Transform{at, glm::angleAxis(0.5f, math::kUp)}.matrix() * part.rest));
                m_world.add<MeshRenderer>(e, part.mesh, part.material);
                p.pieces.push_back(e);
            }
        } else if (art.cube) {
            box({0, 0.13f, 0}, {0.42f, 0.26f, 0.28f}, cloth, 0.12f);
            box({0, 0.13f, 0}, {0.12f, 0.27f, 0.29f}, ochre, 0.9f);
            box({0, 0.28f, 0}, {0.16f, 0.03f, 0.05f}, color::hex(0x2b2f33), 0.0f);
        }
        m_pickups.push_back(std::move(p));
    }
}

void Sim::stepPickups(float dt) {
    const vec3 feet = m_motor->feet();
    for (Pickup& p : m_pickups) {
        p.away = std::max(p.away - dt, 0.0f);
        const vec3 d = p.at - feet;
        if (alive() && p.away <= 0.0f && glm::length(vec2(d.x, d.z)) < 0.9f && std::abs(d.y) < 1.0f) {
            if (m_bandages < m_t.health.bandagesMost) {
                ++m_bandages;
                p.away = m_t.health.bandageReturns;
                emit(Fx::PickUp, p.at);
                notice = "Bandage picked up: press H to use one";
            } else {
                notice = "You can't carry more bandages";
            }
        }
        for (const Entity e : p.pieces) m_world.get<MeshRenderer>(e).visible = p.away <= 0.0f;
    }
}

void Sim::stepBandage(PlayerInput& in, float dt) {
    m_sinceTending += dt;
    const HealthTuning& h = m_t.health;
    const MoveState body = m_motor->state();
    const bool onFeet = body == MoveState::Ground || body == MoveState::Air;
    if (bandaging()) {
        // Anything that needs the hands or the whole body ends it; what it has healed stays.
        const bool other = in.healPressed || in.stimPressed || in.firePressed || in.reloadPressed || in.jumpPressed || in.rollPressed || in.selectWeapon >= 0 || in.cycleWeapon != 0;
        if (other || !onFeet || !alive()) m_bandageTime = -1.0f;
    } else if (in.healPressed && alive()) {
        if (m_bandages <= 0) notice = "No bandages left";
        else if (m_health >= h.health) notice = "You are not hurt";
        else if (onFeet) {
            --m_bandages;
            m_bandageTime = 0.0f;
            emit(Fx::BandageStart, m_motor->feet() + vec3(0, 1, 0));
        }
    }
    if (!bandaging()) return;
    m_sinceTending = 0.0f;
    const float time = std::max(h.bandageTime, 0.1f);
    m_health = std::min(m_health + h.bandageHeals * std::min(dt, time - m_bandageTime) / time, h.health);
    m_bandageTime += dt;
    if (m_bandageTime >= time - 1.0e-4f || m_health >= h.health) {
        m_bandageTime = -1.0f;
        emit(Fx::BandageDone, m_motor->feet() + vec3(0, 1, 0));
    }
    in.aim = in.fireHeld = in.sprint = false;
    in.walkOnly = in.walkOnly || !h.bandageAtJog;
}

void Sim::stepStim(PlayerInput& in, float dt) {
    const MoveState body = m_motor->state();
    const bool onFeet = body == MoveState::Ground || body == MoveState::Air;
    if (stimming()) {
        const bool other = in.stimPressed || in.healPressed || in.firePressed || in.reloadPressed || in.jumpPressed || in.rollPressed || in.selectWeapon >= 0 || in.cycleWeapon != 0;
        if (other || !onFeet || !alive()) m_stimTime = -1.0f; // it is used up all the same
    } else if (in.stimPressed && alive()) {
        if (m_stims <= 0) notice = "No stims left";
        else if (m_motor->stamina() >= m_t.move.staminaMax) notice = "You are not out of breath";
        else if (onFeet) {
            --m_stims;
            m_stimTime = 0.0f;
            emit(Fx::BandageStart, m_motor->feet() + vec3(0, 1, 0), {0, 1, 0}, 1);
        }
    }
    if (!stimming()) return;
    m_sinceTending = 0.0f;
    m_stimTime += dt;
    if (m_stimTime >= std::max(m_t.health.stimTime, 0.1f) - 1.0e-4f) {
        m_stimTime = -1.0f;
        m_motor->setStamina(m_t.move.staminaMax);
        emit(Fx::BandageDone, m_motor->feet() + vec3(0, 1, 0), {0, 1, 0}, 1);
    }
    in.aim = in.fireHeld = in.sprint = false;
    in.walkOnly = true;
}

// --- Looking and aiming -----------------------------------------------------------------

void Sim::look(vec2 degrees, bool triggerHeld, float dt) {
    const vec2 recoil = m_recoil.update(m_t.shooting, degrees.y, triggerHeld, dt);
    m_yaw -= math::radians(degrees.x + recoil.x);
    if (m_yaw > math::kPi) m_yaw -= math::kTau;
    if (m_yaw < -math::kPi) m_yaw += math::kTau;
    m_pitch = math::clamp(m_pitch + math::radians(degrees.y + recoil.y), math::radians(m_t.camera.pitchMin), math::radians(m_t.camera.pitchMax));
}

CameraPose Sim::camera(float alpha) const {
    const CameraTuning tuning = cameraTuning(alpha);
    CameraPose p = m_camera.pose(m_physics, *m_motor, std::max(aimBlend(alpha), lineBlend(alpha)), m_yaw, m_pitch, tuning, alpha);
    // Lift the lens above the waves only as far as a flooded room's ceiling allows.
    constexpr float kOverWater = 0.3f; // m, PLACEHOLDER: over the waves too
    if (m_motor->waterDepth() > 0.0f) {
        // Follow the swimmer up after a submerged doorway. Snapping straight to
        // the free surface can leave the body several metres below the camera.
        const vec3 feet = m_motor->feet(alpha);
        const float surface = waterAt(feet) + kOverWater;
        const float target = m_motor->state() == MoveState::Swim ? std::min(surface, feet.y + 1.7f) : surface;
        const float lift = target - p.eye.y;
        if (lift > 0.0f) {
            const RayHit roof = m_physics.sphereCast(p.eye, std::max(tuning.sweepRadius, 0.02f), math::kUp, lift, kLayerWorld);
            p.eye.y += roof ? std::max(0.0f, roof.distance - 0.01f) : lift;
        }
    }
    return p;
}

GunLine Sim::gun(float alpha) const {
    GunLine g = gunLine(m_motor->feet(alpha), m_motor->crouchBlend(alpha), m_yaw, m_pitch, m_camera.side(alpha), m_guns->current());
    g.muzzle += g.direction * m_loadout.muzzleAhead(m_guns->current());
    return g;
}

Stance Sim::stance() const {
    Stance s;
    s.speed = m_motor->horizontalSpeed();
    s.jogSpeed = m_t.move.jogSpeed;
    s.airborne = m_motor->airborne();
    s.crouched = m_motor->crouched();
    // The rack can still have a shot or reload queued after the trigger is up.
    s.gunLowered = m_melee < 1.0f || m_motor->gunLowered() || m_motor->state() == MoveState::Roll || tending() || m_gadgets.busy() || m_line.busy() || m_change.active() || m_guns->bare() || !alive();
    s.sinceSprint = std::min({m_motor->sinceSprint(), m_sinceTending, m_sinceChange});
    return s;
}

Sim::Aim Sim::aim(float alpha) const {
    Aim a;
    const CameraPose c = camera(alpha);
    const GunLine g = gun(alpha);
    const vec3 forward = c.forward();
    // Nothing between the camera and the player's shoulder can be aimed at.
    const float skip = std::max(glm::dot(g.grip - c.eye, forward), 0.0f);
    const vec3 from = c.eye + forward * skip;
    const RayHit hit = m_physics.raycast(Ray{from, forward}, kReach, kShootable);
    a.distance = hit ? hit.distance : kReach;
    a.point = from + forward * a.distance;
    a.nothing = !hit;
    const HitShape* shape = hit ? m_world.tryGet<HitShape>(hit.entity) : nullptr;
    a.onRobot = shape != nullptr;
    if (shape) a.robot = shape->robot, a.part = shape->part;
    // Is something in front of the gun that is not what the dot is on?
    if (const RayHit inside = m_physics.raycast(Ray{g.grip, g.direction}, glm::length(g.muzzle - g.grip), kLayerWorld)) {
        a.blocked = glm::length(inside.point - a.point) > 0.35f;
        a.blockedAt = inside.point;
        return a;
    }
    const vec3 to = a.point - g.muzzle;
    const float length = glm::length(to);
    if (length > 0.5f && glm::dot(to, forward) > 0.0f) {
        const RayHit block = m_physics.raycast(Ray{g.muzzle, to / length}, length, kShootable);
        if (block && length - block.distance > 0.35f) {
            a.blocked = true;
            a.blockedAt = block.point;
        }
    }
    if (a.nothing || a.blocked) return a;
    // Far away a bullet lands lower than the dot, by as much as counts here from some 30 m on.
    const WeaponTuning& w = m_guns->weapon();
    const float flight = length / std::max(w.bulletSpeed, 1.0f), drop = 0.5f * 9.81f * w.bulletDrop * flight * flight;
    if (drop > 0.02f) {
        const vec3 low = a.point - vec3(0.0f, drop, 0.0f) - from;
        const RayHit lands = m_physics.raycast(Ray{from, glm::normalize(low)}, glm::length(low) + 1.0f, kShootable);
        shape = lands ? m_world.tryGet<HitShape>(lands.entity) : nullptr;
    }
    if (!shape) return a;
    for (const auto& r : m_robots) { // the rules are Body::hit's: what is broken is bare, and a dead one has none
        if (r->id() != shape->robot || r->dead() || shape->part < 0 || shape->part >= static_cast<int>(r->body().parts.size())) continue;
        const BodyPart& part = r->body().parts[static_cast<size_t>(shape->part)];
        a.weak = part.kind == PartKind::Weak && !part.broken;
    }
    return a;
}

// --- Shooting ---------------------------------------------------------------------------

void Sim::fire(const GunEvents& e) {
    const WeaponTuning& w = m_guns->weapon(e.weapon);
    const CameraPose c = camera(1.0f);
    const GunLine g = gun(1.0f);
    const vec3 forward = c.forward();
    const float skip = std::max(glm::dot(g.grip - c.eye, forward), 0.0f);
    const vec3 from = c.eye + forward * skip;
    // With the barrel in a wall the bullet starts at the shoulder, so it hits that wall.
    const bool inWall = static_cast<bool>(m_physics.raycast(Ray{g.grip, g.direction}, glm::length(g.muzzle - g.grip), kLayerWorld));
    for (int i = 0; i < std::max(w.pellets, 1); ++i) {
        const vec3 d = spreadDirection(forward, e.spread, m_context.random(0, 1), m_context.random(0, 1));
        const RayHit hit = m_physics.raycast(Ray{from, d}, kReach, kShootable);
        const vec3 point = from + d * (hit ? hit.distance : kReach);
        Bullet b;
        b.origin = inWall || glm::dot(point - g.muzzle, forward) < 0.2f ? g.grip : g.muzzle;
        b.position = b.previous = b.origin;
        b.velocity = glm::normalize(point - b.origin + forward * 1.0e-4f) * w.bulletSpeed;
        b.gravity = 9.81f * w.bulletDrop;
        b.weapon = e.weapon;
        b.gun = w;
        m_bullets.push_back(b);
    }
    m_recoil.shot(w, e.burstShot, m_context.random(0, 1));
    m_hearing.make(Sound::Gunfire, m_motor->feet(), w.noise);
    if (m_area == Area::Range) ++m_board.shots;
    emit(Fx::MuzzleFlash, g.muzzle, g.direction, e.weapon);
}

void Sim::hitRobot(const Bullet& b, const RayHit& hit, const HitShape& shape, const vec3& direction) {
    Robot* r = find(shape.robot);
    if (!r) return;
    const WeaponTuning& w = b.gun;
    const float metres = b.travelled + hit.distance;
    if (r->firstHitAt < 0.0f) {
        r->firstHitAt = m_time;
        m_board.damage = 0.0f;
    }
    const std::string part = r->body().parts[static_cast<size_t>(shape.part)].name;
    const bool wasDead = r->dead();
    const HitResult h = r->hit(m_context, hit.entity, shape.part, damageAt(w, metres), w.plateDamage, hit.point, direction);
    if (wasDead) return;
    m_board.damage += h.damage + h.partDamage;
    r->partShot = r->partShot || h.partBroke;
    m_board.distance = metres;
    m_board.part = part;
    if (h.killed) m_board.timeToKill = m_time - r->firstHitAt;
    marks.push_back(markOf(h));
}

void Sim::stepBullets(float dt) {
    // One trigger pull counts once on the board however many pellets land.
    int landed[kWeaponCount] = {};
    for (Bullet& b : m_bullets) {
        b.previous = b.position;
        b.velocity.y -= b.gravity * dt;
        vec3 move = b.velocity * dt;
        if (b.pulse) { // to its height within the first metre, then level, and on past the metres it is fired from
            if (b.travelled >= 3.0f * m_t.robots.pulseReach) b.life = 1.0e9f;
            const float across = glm::length(vec2(move.x, move.z));
            const float rises = b.velocity.y * dt; // it follows the ground
            b.level += rises;
            move.y = rises - std::min(std::max(b.drop, 0.0f) * across, std::max(b.position.y + rises - b.level, 0.0f));
        }
        const float length = glm::length(move);
        b.life += dt;
        if (length < 1.0e-5f) continue;
        const vec3 d = move / length;
        const RayHit hit = m_physics.raycast(Ray{b.position, d}, length, b.robot ? kLayerWorld : kShootable);
        if (b.robot && alive()) {
            // The player as an upright capsule, a little slimmer than what bumps into walls.
            const float radius = 0.26f, height = m_motor->crouchBlend() > 0.5f ? m_t.move.crouchHeight : m_t.move.standHeight;
            const vec3 feet = m_motor->feet();
            float s = 0.0f;
            const float reach = hit ? hit.distance : length;
            bool touches = segmentDistance(b.position, b.position + d * reach, feet + vec3(0, radius, 0), feet + vec3(0, height - radius, 0), s) < radius;
            if (b.pulse) { // feet above it are safe
                const vec2 along = vec2(d.x, d.z) * reach, to(feet.x - b.position.x, feet.z - b.position.z);
                s = math::saturate(glm::dot(to, along) / std::max(glm::dot(along, along), 1.0e-8f));
                touches = glm::length(to - along * s) < radius + 0.5f * m_t.robots.pulseWidth && b.position.y > feet.y && b.position.y < feet.y + height;
            }
            if (touches) {
                hurt(b.damage, b.origin);
                b.life = 1.0e9f;
                b.position += d * (reach * s);
                continue;
            }
        }
        if (hit) {
            const HitShape* found = b.robot ? nullptr : m_world.tryGet<HitShape>(hit.entity);
            if (found) {
                const HitShape shape = *found; // the hit can knock the piece off
                ++landed[b.weapon];
                hitRobot(b, hit, shape, d);
            } else {
                emit(Fx::WallHit, hit.point, hit.normal, b.weapon);
                if (m_gadgetsOn && !b.robot)
                    if (const auto thing = m_distractions.shot(hit.entity, d)) broke(*thing);
            }
            b.position = hit.point;
            b.life = 1.0e9f;
            continue;
        }
        // Into the tank: the first centimetres of water stop it.
        const vec3 next = b.position + move;
        if (const float water = waterAt(next); b.position.y >= water && next.y < water) {
            const float k = (b.position.y - water) / std::max(b.position.y - next.y, 1.0e-4f);
            b.position += move * k;
            emit(Fx::Splash, b.position, {0, 1, 0}, 0, 0.25f);
            b.life = 1.0e9f;
            continue;
        }
        b.position = next;
        b.travelled += length;
    }
    for (int w = 0; w < kWeaponCount; ++w)
        if (landed[w] > 0 && m_area == Area::Range) m_board.hits = std::min(m_board.hits + std::max(landed[w] / std::max(m_guns->weapon(w).pellets, 1), 1), m_board.shots);
}

void Sim::stepSounds(const MotorEvents& ev, int ground, float overWater, float dt) {
    const bool walking = m_motor->state() == MoveState::Ground && m_motor->horizontalSpeed() > 0.4f;
    m_steady = walking ? m_steady + dt : 0.0f;
    const vec3 feet = m_motor->feet();
    if (ev.footstep) {
        const float strength = math::saturate(ev.noise / std::max(m_t.move.noiseSprint, 1.0f));
        if (std::abs(strength - m_lastStep) > 0.2f) m_steady = 0.0f; // another gait
        m_lastStep = strength;
        emit(Fx::Footstep, feet, {0, 1, 0}, ground, strength);
        fx.back().steady = m_steady;
    }
    if (ev.footLift && ground != Sounds::Water) emit(Fx::FootLift, feet, {0, 1, 0}, ground, steps::suction(overWater));
}

void Sim::hurt(float damage, const vec3& from, bool pastVest) {
    if (!alive() || damage <= 0.0f) return;
    m_line.jolt(damage);
    const float taken = pastVest ? 0.0f : std::min(m_vest, damage); // by the vest
    m_vest -= taken;
    if (taken > 0.0f && m_vest <= 0.0f) notice = "Your vest is used up";
    m_health = std::max(m_health - (damage - taken), 0.0f);
    emit(Fx::PlayerHit, from, {0, 1, 0}, taken <= 0.0f ? kVestNone : taken >= damage ? kVestAll : kVestSome, damage);
    if (!alive()) {
        m_downTime = 0.0f;
        emit(Fx::PlayerDown, m_motor->feet());
    }
}

Robot* Sim::find(int id) {
    for (const auto& r : m_robots)
        if (r->id() == id) return r.get();
    return nullptr;
}

// --- Gadgets ------------------------------------------------------------------------------

void Sim::tryGadgets() {
    m_gadgetsOn = true;
    m_hearing.setRules(true);
    const float north = 0.0f, east = -0.5f * math::kPi, south = math::kPi, west = 0.5f * math::kPi;
    if (m_field) m_distractions.build(m_world, m_physics, *m_context.art, m_field->distractions);
    else m_distractions.build(m_world, m_physics, *m_context.art,
                         {{BreakKind::Crate, {-40.0f, 0, 1.2f}, north}, {BreakKind::Crate, {-31.0f, 0, -27.2f}, south}, {BreakKind::Cable, {-22.6f, 0, -5.5f}, east},
                          {BreakKind::Crate, {35.0f, 0, 9.2f}, north}, {BreakKind::Crate, {21.0f, 0, -29.2f}, south}, {BreakKind::Cable, {57.4f, 0, -17.0f}, east},
                          {BreakKind::Cable, {18.6f, 0, -20.0f}, west}});
    m_physics.sync();
    restart();
}

Hands Sim::hands() const {
    Hands h;
    const CameraPose c = camera(1.0f);
    const MoveState body = m_motor->state();
    h.grip = gun(1.0f).grip;
    h.forward = c.forward();
    h.eye = c.eye + h.forward * std::max(glm::dot(h.grip - c.eye, h.forward), 0.0f);
    h.chest = m_motor->feet() + vec3(0.0f, 0.65f * (m_motor->crouched() ? m_t.move.crouchHeight : m_t.move.standHeight), 0.0f);
    h.velocity = m_motor->velocity();
    h.free = alive() && m_melee >= 1.0f && !tending() && !m_motor->gunLowered() && body != MoveState::Climb && body != MoveState::Roll;
    return h;
}

void Sim::stepGadgets(float dt) {
    m_smoke.step(dt);
    const GadgetInput in = std::exchange(gadgetInput, GadgetInput{.held = gadgetInput.held});
    if (!m_gadgetsOn) return;
    Hands h = hands();
    h.free = h.free && !m_line.busy();
    for (const GadgetEvent& e : m_gadgets.step(in, h, [this](const vec3& p) { return waterAt(p); }, dt)) {
        const GadgetThing& t = e.thing;
        const int kind = static_cast<int>(t.kind);
        switch (e.what) {
        case GadgetEvent::Thrown: emit(Fx::GadgetThrow, t.position, t.normal, kind); break;
        case GadgetEvent::Bounced:
        case GadgetEvent::Landed: emit(t.position.y <= waterAt(t.position) + 0.05f ? Fx::Splash : Fx::GadgetLand, t.position, t.normal, kind, 0.3f); break;
        case GadgetEvent::BellStarts: m_hearing.start(Sound::DecoyBell, t.position, m_t.gadgets.bellTime); break;
        case GadgetEvent::BellStroke: emit(Fx::BellStroke, t.position); break;
        case GadgetEvent::BellEnds: break;
        case GadgetEvent::Fog:
            m_smoke.add(t.position, m_t.gadgets.fogWidth, m_t.gadgets.fogGrow, m_t.gadgets.fogTime);
            emit(Fx::FogBurst, t.position);
            break;
        case GadgetEvent::Placed: emit(Fx::LimpetPlace, t.position, t.normal); break;
        case GadgetEvent::Tick: emit(Fx::LimpetTick, t.position, t.normal); break;
        case GadgetEvent::Blast: blast(t); break;
        case GadgetEvent::None: notice = std::string(gadgetName(t.kind)) + ": none left"; break;
        case GadgetEvent::OutOfReach: notice = "Nothing in reach to stick it to"; break;
        }
    }
    if (in.usePressed) { // what you look at goes first: a line's end is in reach whichever way you turn
        const bool faces = h.free && !m_line.busy() && m_distractions.inReach(m_motor->feet(), yawForward(m_yaw));
        if (faces || !useLine())
            if (const auto thing = h.free ? m_distractions.use(m_motor->feet(), yawForward(m_yaw)) : std::nullopt) broke(*thing);
    }
}

void Sim::blast(const GadgetThing& t) {
    emit(Fx::LimpetBlast, t.position, t.normal);
    m_hearing.make(Sound::Blast, t.position, m_hearing.distance(Sound::Blast), t.robot);
    if (m_world.valid(t.on))
        if (const auto thing = m_distractions.shot(t.on, -t.normal)) broke(*thing);
    if (Robot* r = find(t.robot); r && !r->dead()) struck(*r, t.on, t.part, m_t.gadgets.limpetDamage, t.position, -t.normal);
}

void Sim::struck(Robot& r, Entity shape, int part, float damage, const vec3& at, const vec3& way) {
    if (r.firstHitAt < 0.0f) {
        r.firstHitAt = m_time;
        m_board.damage = 0.0f;
    }
    m_board.part = r.body().parts[static_cast<size_t>(part)].name;
    const HitResult h = r.hit(m_context, shape, part, damage, 1.0f, at, way);
    m_board.damage += h.damage + h.partDamage;
    r.partShot = r.partShot || h.partBroke;
    if (h.killed) m_board.timeToKill = m_time - r.firstHitAt;
    marks.push_back(markOf(h));
}

void Sim::broke(const Distractions::Broken& what) {
    emit(what.kind == BreakKind::Cable ? Fx::CableCut : Fx::CrateTip, what.at);
    m_hearing.broke(what.at);
}

// --- The step ----------------------------------------------------------------------------

namespace {
// Where a line comes out of a box that is marked as thin; `distance` is from where it went in.
std::optional<RayHit> outOfThin(World& world, const RayHit& in, const vec3& way) {
    if (in.entity == kNullEntity || !world.has<ThinCover>(in.entity)) return {};
    const Transform& t = world.get<Transform>(in.entity);
    const vec3 half = world.get<CollisionShape>(in.entity).halfExtents;
    const vec3 from = glm::inverse(t.rotation) * (in.point - t.position), dir = glm::inverse(t.rotation) * way;
    RayHit out = in;
    out.distance = 1.0e9f;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(dir[i]) < 1.0e-5f) continue;
        const float d = (std::copysign(half[i], dir[i]) - from[i]) / dir[i];
        if (d >= out.distance) continue;
        out.distance = std::max(d, 0.0f);
        vec3 n(0.0f);
        n[i] = std::copysign(1.0f, dir[i]);
        out.normal = t.rotation * n;
    }
    out.point = in.point + way * out.distance;
    return out;
}
} // namespace

vec3 Sim::railEnd(const vec3& from, const vec3& way, float reach, std::vector<RayHit>* through) const {
    constexpr float kThin = 0.25f; // m it goes through
    float gone = 0.0f;
    for (int i = 0; i < 8 && gone < reach; ++i) {
        const RayHit hit = m_physics.raycast(Ray{from + way * gone, way}, reach - gone, kLayerWorld);
        if (!hit) return from + way * reach;
        if (const std::optional<RayHit> out = outOfThin(m_world, hit, way)) {
            if (through) through->push_back(hit), through->push_back(*out);
            gone += hit.distance + out->distance + 0.01f;
            continue;
        }
        // Looking back from behind it: if that is open air, the far side is in sight.
        const RayHit back = m_physics.raycast(Ray{hit.point + way * (kThin + 0.01f), -way}, kThin + 0.01f, kLayerWorld);
        if (!back || back.distance < 0.01f) return hit.point;
        if (through) {
            through->push_back(hit);
            through->push_back(back);
        }
        gone += hit.distance + kThin + 0.01f - back.distance + 0.01f;
    }
    return from + way * std::min(gone, reach);
}

void Sim::fireRail(const vec3& from, const vec3& way, float damage, float reach) {
    std::vector<RayHit> through;
    const vec3 end = railEnd(from, way, reach, &through);
    for (const RayHit& h : through) emit(Fx::WallHit, h.point, h.normal);
    const float length = glm::length(end - from);
    if (length < reach - 0.1f) emit(Fx::WallHit, end, -way);
    emit(Fx::Rail, from, way, 0, length);
    if (!alive()) return;
    const float radius = 0.28f, height = m_motor->crouchBlend() > 0.5f ? m_t.move.crouchHeight : m_t.move.standHeight;
    const vec3 feet = m_motor->feet();
    float s = 0.0f;
    if (segmentDistance(from, end, feet + vec3(0, radius, 0), feet + vec3(0, height - radius, 0), s) < radius) hurt(damage, from);
}

void Sim::stepShells(float dt) {
    for (Shell& s : m_shells) {
        s.time += dt;
        if (s.time < s.flight) continue;
        emit(Fx::Shell, s.to, math::kUp, 0, s.radius);
        // From the nearest point of you.
        const vec3 feet = m_motor->feet();
        const vec3 closest = feet + vec3(0, math::clamp(s.to.y - feet.y, 0.0f, m_t.move.standHeight), 0);
        if (alive() && glm::length(closest - s.to) < s.radius) hurt(s.damage, s.to);
    }
    std::erase_if(m_shells, [](const Shell& s) { return s.time >= s.flight; });
}

void Sim::refreshContext() {
    PlayerView now;
    now.feet = m_motor ? m_motor->feet() : vec3(0.0f);
    now.velocity = m_motor ? m_motor->velocity() : vec3(0.0f);
    now.crouched = m_motor && m_motor->crouched();
    now.height = now.crouched ? m_t.move.crouchHeight : m_t.move.standHeight;
    now.alive = alive();
    now.yaw = m_yaw;
    now.looks = m_field.has_value(); // not in the yard, where the first tests were made
    m_past.push_back(now);
    if (m_past.size() > 90) m_past.erase(m_past.begin());
    m_context.player = now;
    const size_t ago = static_cast<size_t>(std::lround(math::clamp(m_t.robots.aimLag, 0.0f, 1.4f) * 60.0f));
    m_context.playerThen = m_past[m_past.size() - 1 - std::min(ago, m_past.size() - 1)];
}

void Sim::kick() {
    // Sample the sole centre first. Every ray starts at the leg so a wall blocks the swing.
    const vec3 from = m_motor->feet() + vec3(0, kKick.height, 0);
    const vec3 ahead = yawForward(m_yaw), right = yawRight(m_yaw);
    for (float side : {0.0f, kKick.width, -kKick.width}) {
        for (float up : {0.0f, -kKick.rise, kKick.rise}) {
            const vec3 way = glm::normalize(kKick.reach * ahead + side * right + vec3(0, up, 0));
            const RayHit hit = m_physics.raycast(Ray{from, way}, kKick.reach, kShootable);
            const HitShape* shape = hit ? m_world.tryGet<HitShape>(hit.entity) : nullptr;
            if (!shape) continue;
            Robot* r = find(shape->robot);
            if (!r || r->dead()) continue;
            struck(*r, hit.entity, shape->part, kKick.damage, hit.point, way);
            m_hearing.make(Sound::Body, hit.point, kKick.heard);
            return; // exactly one piece of one machine
        }
    }
}

void Sim::step(PlayerInput in, float dt) {
    SD_PROFILE_SCOPE("Sim");
    m_time += dt;
    // A finished bullet stays for one step, so its last stretch is drawn.
    std::erase_if(m_bullets, [](const Bullet& b) { return b.life > 4.0f; });

    if (!alive()) in = PlayerInput{};
    in.yaw = m_yaw;
    in.pitch = m_pitch;

    if (std::exchange(m_crouchAgain, false)) in.crouchPressed = true;

    const bool standing = alive() && m_motor->state() == MoveState::Ground;
    if (!standing) m_melee = 1.0f;
    if (in.melee && standing && m_melee >= 1.0f && !tending() && !m_change.active() && !stepUp.active() &&
        !m_line.busy() && !m_gadgets.busy() && !m_guns->reloading() && !m_guns->swapping()) m_melee = 0.0f;
    m_meleeBefore = m_melee;
    if (m_melee < 1.0f) {
        m_melee = std::min(m_melee + dt / kKick.duration, 1.0f);
        in.move = vec2(0.0f);
        in.sprint = in.jumpHeld = in.jumpPressed = in.rollPressed = in.crouchPressed = false;
        in.healPressed = in.stimPressed = in.firePressed = in.fireHeld = in.reloadPressed = in.aim = false;
        in.selectWeapon = -1;
        in.cycleWeapon = 0;
    }
    stepBandage(in, dt);
    stepStim(in, dt);
    if (m_gadgets.busy()) { // a gadget in the hand: the gun is down
        const bool away = m_gadgets.aiming() && (in.reloadPressed || in.selectWeapon >= 0 || in.cycleWeapon != 0);
        gadgetInput.cancel |= away;
        in.fireHeld = in.firePressed = in.reloadPressed = in.aim = false; // a change of gun goes on
    }
    stepLineHands(in, dt);
    stepPartChange(in, dt);

    if (kGunKinds[static_cast<size_t>(m_guns->next())].walkOnly && m_guns->has(m_guns->next())) in.walkOnly = true;

    // --- Body ---
    m_aimBefore = m_guns->aimBlend();
    const GunEvents g = m_guns->step(in, stance(), dt);
    stepAimedView(dt);
    const Footing footing = m_field ? Footing{m_water, false} : m_yard.footing(m_motor->feet());
    stepUp.step(in, *m_motor, m_physics, dt);
    const MotorEvents ev = m_motor->step(in, footing, m_guns->aimBlend(), g.fired || in.fireHeld, dt);
    m_camera.step(m_physics, *m_motor, std::max(m_guns->aimBlend(), m_lineUp), m_yaw, m_pitch, m_t, dt);
    const vec3 feet = m_motor->feet();
    if (m_motor->state() == MoveState::Ground || m_motor->state() == MoveState::Swim) m_stood = feet;
    const float surface = m_field ? m_water : Yard::kWater;
    const bool wet = m_motor->waterDepth() > 0.05f;
    if (ev.landed) {
        m_camera.landed(ev.landSpeed, m_t.camera);
        emit(wet ? Fx::Splash : Fx::Land, feet, {0, 1, 0}, 0, math::saturate(ev.landSpeed / 10.0f));
    } else if (wet && !m_wasInWater) {
        emit(Fx::Splash, {feet.x, surface, feet.z}, {0, 1, 0}, 0, 0.3f);
    }
    m_wasInWater = wet;
    stepSounds(ev, wet ? Sounds::Water : footing.silt ? Sounds::Silt : Sounds::Concrete, feet.y - surface, dt);
    if (ev.jumped) emit(Fx::Jump, feet);
    if (ev.slideStarted) emit(Fx::Slide, feet);
    if (ev.climbStarted) emit(Fx::Climb, feet);
    if (ev.rolled) emit(Fx::Roll, feet);
    if (ev.stroke) emit(Fx::Stroke, {feet.x, surface, feet.z});
    if (ev.noise > 0.0f) m_hearing.make(Sound::Body, feet, ev.noise);
    if (ev.fallDamage > 0.0f) hurt(ev.fallDamage, feet, true);
    if (!m_field && (!m_yard.range.contains(feet) || m_area != Area::Range)) m_area = m_yard.areaAt(feet);

    // --- Gun: aimed and fired from where the body is now ---
    const vec3 hands = gun(1.0f).grip;
    if (m_meleeBefore < kKick.contact && m_melee >= kKick.contact && alive() && m_motor->state() == MoveState::Ground) kick();
    if (g.fired) fire(g);
    if (g.dryClick) emit(Fx::DryClick, hands, {0, 1, 0}, g.weapon);
    const bool fresh = m_t.reload.fresh;
    if (g.reloadStarted) emit(fresh ? Fx::ReloadHands : Fx::ReloadStart, hands, {0, 1, 0}, g.weapon);
    if (g.magazineFree) emit(Fx::MagazineFree, hands, {0, 1, 0}, g.weapon);
    if (g.magazineOut && !fresh) emit(Fx::MagazineOut, hands, {0, 1, 0}, g.weapon);
    if (g.shellIn) emit(Fx::ShellIn, hands, {0, 1, 0}, g.weapon);
    if (g.magazineIn) emit(Fx::MagazineIn, hands, {0, 1, 0}, g.weapon);
    if (g.boltBack) emit(Fx::BoltBack, hands, {0, 1, 0}, g.weapon);
    if (g.boltHome) emit(Fx::BoltHome, hands, {0, 1, 0}, g.weapon);
    if (g.reloadDone) emit(fresh ? Fx::ReloadHands : Fx::ReloadDone, hands, {0, 1, 0}, g.weapon);
    if (g.swapStarted) emit(Fx::Swap, hands, {0, 1, 0}, m_guns->next());
    stepBullets(dt);
    stepShells(dt);
    stepGadgets(dt);
    stepLine(dt);

    // --- Robots: only the area you are in is awake, unless something there is after you ---
    refreshContext();
    m_context.time += dt;
    ++m_steps;
    // With the gadgets a machine that has come after you hears you wherever you are: a bell has to work on it.
    const auto listens = [this](const Robot& r) { return m_homes[r.id()] == m_area || (m_gadgetsOn && r.mood() != Mood::Working); };
    m_context.crew.clear();
    for (const auto& r : m_robots)
        if (m_field) m_context.crew.push_back(r->mate());
    m_context.chase = m_field ? m_t.robots.chase : 0.0f; // the areas of the yard lie side by side
    m_hearing.practice(m_area == Area::Range);
    m_hearing.step(m_context, m_robots, listens, dt);
    m_noiseShown = std::max(m_hearing.loudest(), m_noiseShown - std::max(m_noiseShown * 2.5f, 8.0f) * dt);
    for (const auto& r : m_robots) {
        SD_PROFILE_SCOPE("Robots");
        const bool here = m_homes[r->id()] == m_area;
        m_context.noises = listens(*r) ? m_hearing.heardBy(*r) : std::vector<Noise>{};
        if (!here && !r->dead() && r->mood() == Mood::Working) continue;
        // Nobody sees or hears it, but it goes on with its work, and leaves in time for the tide.
        constexpr u32 kEvery = 4;
        const bool drowsy = m_field && m_field->drowsy > 0.0f && !r->dead() && r->mood() == Mood::Working && r->kind() != RobotKind::Gantry && m_context.noises.empty() && glm::length(r->position() - feet) > m_field->drowsy; // a Gantry is seen walking from everywhere
        if (!drowsy) r->step(m_context, dt);
        else if ((m_steps + static_cast<u32>(r->id())) % kEvery == 0) r->step(m_context, static_cast<float>(kEvery) * dt);
    }
    {
        SD_PROFILE_SCOPE("Rockets");
        m_rockets.step(m_context, dt);
    }
    rules(dt);
}

} // namespace wl
