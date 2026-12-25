#include "TideGround.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

using Json = nlohmann::ordered_json;

namespace {

struct Place {
    vec2 at;             // the layout's x and z
    vec2 half;           // of its level ground
    float shift = 0.0f;  // of that ground, along x
};
constexpr std::array<Place, kTideSites.size()> kPlaces{{{{450, 75}, {60, 30}},
                                                        {{690, 215}, {45, 40}},
                                                        {{215, 290}, {45, 40}},
                                                        {{520, 385}, {70, 50}},
                                                        {{280, 520}, {64, 52}},
                                                        {{660, 590}, {92, 54}, 18},
                                                        {{430, 775}, {80, 45}}}};

using Line = std::vector<vec2>;
const std::vector<Line> kCreeks{{{330, 262}, {395, 330}, {430, 420}, {408, 520}, {470, 610}, {520, 690}, {470, 745}},
                                {{130, 385}, {165, 480}, {185, 590}, {290, 640}, {390, 690}, {470, 745}},
                                {{800, 320}, {835, 450}, {800, 560}, {790, 670}, {640, 700}, {520, 690}}};
const std::vector<Line> kAcross{{{220, 430}, {270, 426}, {350, 436}, {430, 420}, {470, 455}, {560, 472}, {680, 472}, {835, 450}}};
const std::vector<Line> kRoads{{{450, 75}, {400, 150}, {290, 235}, {235, 262}},
                               {{235, 312}, {270, 400}, {345, 468}, {352, 560}, {400, 690}, {430, 735}},
                               {{450, 75}, {520, 200}, {545, 330}},
                               {{560, 430}, {600, 500}, {600, 530}},
                               {{480, 92}, {620, 165}, {668, 190}}};
// Distance from the Barrage and height of the sand there.
constexpr std::array<vec2, 13> kFall{{{0, 9}, {30, 7.6f}, {75, 5}, {150, 3}, {215, 1.9f}, {310, 0}, {385, -1.8f}, {464, -3.4f}, {520, -4.3f}, {590, -5.6f}, {656, -6.8f}, {775, -7.8f}, {880, -8.4f}}};

constexpr float kLowest = -9.0f;   // nothing you walk on goes lower
constexpr float kBarrageTop = 16.0f, kBarrageThick = 8.0f;
constexpr float kDatum = -10.0f;   // world height of the terrain's zero
constexpr int kSamples = 513;

const vec3 kConcrete{0.62f, 0.63f, 0.64f}, kBlock{0.50f, 0.52f, 0.54f};

float smooth(float x) {
    x = math::saturate(x);
    return x * x * (3.0f - 2.0f * x);
}
float distanceTo(const Line& line, const vec2& p) {
    float best = 1.0e9f;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const vec2 along = line[i + 1] - line[i];
        const float t = math::saturate(glm::dot(p - line[i], along) / glm::dot(along, along));
        best = std::min(best, glm::length(p - line[i] - along * t));
    }
    return best;
}
float distanceTo(const std::vector<Line>& lines, const vec2& p) {
    float best = 1.0e9f;
    for (const Line& l : lines) best = std::min(best, distanceTo(l, p));
    return best;
}
float creekAt(const vec2& p, const Creeks& creeks) { // metres to the middle of the nearest one
    return std::min(distanceTo(kCreeks, p), creeks.across ? distanceTo(kAcross, p) : 1.0e9f);
}
float fall(float z) {
    for (size_t i = 1; i < kFall.size(); ++i)
        if (z <= kFall[i].x) return math::lerp(kFall[i - 1].y, kFall[i].y, math::saturate((z - kFall[i - 1].x) / (kFall[i].x - kFall[i - 1].x)));
    return kFall.back().y;
}
float outside(const Place& s, const vec2& p) { // metres from its level ground
    return std::max({std::abs(p.x - s.at.x - s.shift) - s.half.x, std::abs(p.y - s.at.y) - s.half.y, 0.0f});
}

Json toJson(const vec3& v) { return Json::array({v.x, v.y, v.z}); }
bool read(const Json& j, vec3& v) {
    if (!j.is_array() || j.size() != 3 || !std::all_of(j.begin(), j.end(), [](const Json& n) { return n.is_number(); })) return false;
    v = {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
    return true;
}

} // namespace

// --- Ground ---------------------------------------------------------------------------------

float TideGround::height(float x, float z, const Creeks& creeks) {
    const vec2 p(x + 450.0f, z + 450.0f);
    float h = fall(p.y + 14.0f * std::sin(p.x / 95.0f) + 9.0f * std::sin(p.x / 41.0f + 1.0f));
    h += 0.22f * std::sin(p.x / 23.0f + p.y / 61.0f) * std::sin(p.y / 19.0f - p.x / 77.0f);
    h += 0.6f * math::saturate(1.6f - distanceTo(kRoads, p) / 5.0f); // low banks
    // 5.6 m wide at the bottom. Deeper ones have longer sides, so that every depth can be walked through.
    const float side = std::max(8.0f, 3.2f * creeks.depth);
    h = std::max(h - creeks.depth * smooth(1.0f - (creekAt(p, creeks) - 2.8f) / side), kLowest);
    for (size_t i = 0; i < kPlaces.size(); ++i) h = math::lerp(h, kTideSites[i].ground, smooth(1.0f - outside(kPlaces[i], p) / 28.0f));
    return h;
}

vec3 TideGround::post(size_t site) { return mapPoint(kPlaces[site].at.x, kPlaces[site].at.y, kTideSites[site].ground); }

vec3 TideGround::home() {
    const vec3 p = mapPoint(450.0f, 14.0f);
    return {p.x, height(p.x, p.z, kCreeksToday), p.z};
}

float TideGround::ground(float x, float z) const { return m_data->height(x + 0.5f * kSize, z + 0.5f * kSize) + kDatum; }

NavMeshSettings TideGround::navigation() {
    NavMeshSettings s = Yard::navigation(); // the same bodies
    s.cellSize = 0.5f;
    s.tileSize = 64;
    s.bandHeight = 1.0f;
    return s;
}

Entity TideGround::box(World& world, const Art& art, const vec3& at, const vec3& size, float yaw, const vec3& colour) {
    const Entity e = world.create(Transform{at + vec3(0.0f, 0.5f * size.y, 0.0f), glm::angleAxis(yaw, math::kUp)});
    world.add<RigidBody>(e, RigidBody::fixed(kLayerWorld));
    world.add<CollisionShape>(e, CollisionShape::box(size * 0.5f));
    if (art.make) {
        Material m;
        m.color = vec4(colour, 1.0f);
        m.roughness = 0.9f;
        m.albedo = art.grid;
        world.add<MeshRenderer>(e, art.make(Art::gridBox(size)), m);
    }
    return e;
}

// A post with a stripe for every metre of height, from its foot to over high water: white ones
// start at even heights. The water is read off it like off a real one.
void TideGround::gauge(World& world, const Art& art, const vec3& foot) {
    const float top = TideChart::kHigh + 2.0f;
    const Entity pole = world.create(Transform{{foot.x, 0.5f * (foot.y + top), foot.z}}, "Gauge");
    world.add<RigidBody>(pole, RigidBody::fixed(kLayerWorld));
    world.add<CollisionShape>(pole, CollisionShape::box({0.3f, 0.5f * (top - foot.y), 0.3f}));
    if (!art.make) return;
    for (float y = std::floor(foot.y); y < top; y += 1.0f) {
        Material m;
        m.color = static_cast<int>(y) % 2 == 0 ? vec4(0.92f, 0.92f, 0.9f, 1.0f) : vec4(0.80f, 0.16f, 0.12f, 1.0f);
        if (y == 0.0f) m.color = vec4(1.0f, 0.75f, 0.1f, 1.0f); // zero
        m.roughness = 0.7f;
        world.add<MeshRenderer>(world.create(Transform{{foot.x, y + 0.5f, foot.z}, quat(1, 0, 0, 0), {0.6f, 1.0f, 0.6f}}), art.cube, m);
    }
}

void TideGround::build(World& world, const Art& art, const Creeks& creeks) {
    m_creeks = creeks;
    const Entity e = world.create(Transform{{-0.5f * kSize, kDatum, -0.5f * kSize}}, "Flats");
    {
        Terrain t;
        t.size = vec2(kSize);
        t.heightScale = 20.0f;
        t.resolution = kSamples;
        t.castShadows = false;
        t.antiTiling = t.macroVariation = 0.0f;
        const auto layer = [](const char* name, float grey) {
            TerrainLayer l;
            l.name = name;
            l.albedo.clear();
            l.color = vec3(grey);
            l.roughness = 0.95f;
            return l;
        };
        // Light and dark by turns, a metre of height each: the bands the water takes the ground in.
        t.layers = {layer("Even metres", 0.60f), layer("Odd metres", 0.50f), layer("Roads", 0.74f), layer("Creeks", 0.36f)};
        TerrainData& data = t.ensureData();
        const TerrainRect all = data.fullRect();
        std::vector<float> heights(all.count());
        std::vector<u8> paint(all.count() * TerrainData::kMaxLayers, 0);
        const float cell = kSize / static_cast<float>(kSamples - 1);
        size_t i = 0;
        for (int iz = 0; iz < kSamples; ++iz)
            for (int ix = 0; ix < kSamples; ++ix, ++i) {
                const vec2 p(static_cast<float>(ix) * cell, static_cast<float>(iz) * cell);
                const float h = height(p.x - 450.0f, p.y - 450.0f, creeks);
                heights[i] = h - kDatum;
                const bool level = std::any_of(kPlaces.begin(), kPlaces.end(), [&](const Place& s) { return outside(s, p) < 1.0f; });
                const bool road = distanceTo(kRoads, p) < 3.0f, creek = !level && creekAt(p, creeks) < 5.0f;
                paint[i * TerrainData::kMaxLayers + (road ? 2u : creek ? 3u : static_cast<u32>(static_cast<int>(std::floor(h + 0.02f))) & 1u)] = 255;
            }
        data.setHeights(all, heights);
        data.setSplat(all, paint);
        m_data = t.data;
        world.add<Terrain>(e, std::move(t));
    }

    box(world, art, mapPoint(450.0f, 0.5f * kBarrageThick, 6.0f), {kSize, kBarrageTop - 6.0f, kBarrageThick}, 0.0f, kConcrete);
    for (size_t s = 0; s < kPlaces.size(); ++s) {
        const Place& site = kPlaces[s];
        const vec3 post = TideGround::post(s);
        gauge(world, art, post);
        // Something to walk round, clear of the patrol.
        for (int k = 0; k < 4; ++k) {
            const float sx = k & 1 ? 1.0f : -1.0f, sz = k & 2 ? 1.0f : -1.0f;
            box(world, art, post + vec3(site.shift + sx * site.half.x * 0.72f, 0.0f, sz * site.half.y * 0.72f), k == 0 ? vec3(12, 4, 7) : k == 3 ? vec3(8, 2.5f, 5) : vec3(3, 1.1f, 0.8f), 0.0f, kBlock);
        }
    }
    // Along the roads, low and high by turns.
    int n = 0;
    for (const Line& road : kRoads) {
        float next = 20.0f;
        for (size_t i = 0; i + 1 < road.size(); ++i) {
            const vec2 way = road[i + 1] - road[i];
            const float length = glm::length(way);
            const vec2 d = way / length, side(-d.y, d.x);
            for (; next < length; next += 40.0f, ++n) {
                const vec2 at = road[i] + d * next + side * (n % 2 ? 6.0f : -6.0f);
                if (std::any_of(kPlaces.begin(), kPlaces.end(), [&](const Place& s) { return outside(s, at) < 2.0f; })) continue;
                const vec3 p = mapPoint(at.x, at.y);
                box(world, art, {p.x, ground(p.x, p.z) - 0.3f, p.z}, {3.0f, n % 4 < 2 ? 1.4f : 2.5f, 0.8f}, std::atan2(d.x, d.y), kBlock);
            }
            next -= length;
        }
    }
}

// --- Stand-ins ------------------------------------------------------------------------------

std::array<StandInKind, 3> standInKinds(const RobotTuning& t) {
    return {{{"Drover", kDroverHull, {1.5f, 0.9f, 2.2f}, {0.85f, 0.52f, 0.15f}, t.droverPatrol, t.droverFight},
             {"Picker", kPickerHull, {0.8f, 0.4f, 1.0f}, {0.90f, 0.80f, 0.25f}, t.pickerCrawl, t.pickerRun},
             {"Bulwark", kBulwarkHull, {2.6f, 1.6f, 3.8f}, {0.70f, 0.28f, 0.20f}, t.bulwarkPatrol, t.bulwarkFight}}};
}

StandIn::StandIn(World& world, const Art& art, const StandInKind& kind, size_t site, int number, RetreatNumbers numbers) : m_kind(kind), m_site(site) {
    numbers.hull = kind.hull;
    m_rule = TideRetreat(numbers);
    const float turn = math::kTau * static_cast<float>(number) / 3.0f;
    for (size_t i = 0; i < m_round.size(); ++i) {
        const float a = turn + 0.25f * math::kTau * static_cast<float>(i);
        m_round[i] = TideGround::post(site) + vec3(std::cos(a), 0.0f, std::sin(a)) * (10.0f + 3.0f * static_cast<float>(number));
    }
    m_entity = world.create(Transform{m_round[0]}, kind.name);
    NavAgent agent;
    agent.radius = 0.5f * std::max(kind.size.x, kind.size.z);
    agent.height = kind.hull + kind.size.y;
    agent.maxSpeed = kind.patrol;
    agent.acceleration = 4.0f;
    agent.stoppingDistance = 0.8f;
    world.add<NavAgent>(m_entity, agent);
    if (!art.make) return;
    const auto part = [&](const vec3& at, const vec3& size, const vec3& colour) {
        const Entity e = world.create(Transform{at, quat(1, 0, 0, 0), size});
        Material m;
        m.color = vec4(colour, 1.0f);
        m.roughness = 0.7f;
        world.add<MeshRenderer>(e, art.cube, m);
        world.setParent(e, m_entity, false);
    };
    part({0.0f, kind.hull + 0.5f * kind.size.y, 0.0f}, kind.size, kind.colour);
    part({0.0f, kind.hull + kind.size.y + 0.1f, -0.3f * kind.size.z}, {0.4f * kind.size.x, 0.2f, 0.3f * kind.size.z}, kind.colour * 0.5f); // its front
    for (int k = 0; k < 4; ++k) // legs, so that the hull's height shows
        part({(k & 1 ? 0.42f : -0.42f) * kind.size.x, 0.5f * kind.hull, (k & 2 ? 0.42f : -0.42f) * kind.size.z}, {0.15f, kind.hull, 0.15f}, vec3(0.15f));
}

void StandIn::go(Navigation& nav, const vec3& to, float speed, World& world) {
    if (m_going && *m_going == to) return;
    world.get<NavAgent>(m_entity).maxSpeed = speed;
    if (nav.setDestination(m_entity, to)) m_going = to;
}

void StandIn::step(World& world, Navigation& nav, const TideClock& tide, std::span<const vec3> taken, float dt) {
    const vec3 feet = position(world);
    switch (m_rule.step(feet, tide, nav, taken, dt)) {
    case TideRetreat::State::Working:
        // Its place may still be wet after it has come down from high ground on a jump of the clock.
        if (tide.water() > m_round[m_next].y) break;
        if (m_going && !nav.arrived(m_entity)) break;
        if (m_going && glm::length(vec2(feet.x - m_going->x, feet.z - m_going->z)) < 3.0f) {
            m_next = (m_next + 1) % m_round.size();
            m_rest = 4.0f;
        }
        m_going.reset();
        m_rest -= dt;
        if (m_rest <= 0.0f) go(nav, m_round[m_next], m_kind.patrol, world);
        break;
    case TideRetreat::State::Leaving:
        go(nav, m_rule.goal(), m_kind.hurry, world);
        break;
    case TideRetreat::State::Waiting:
    case TideRetreat::State::Stranded:
        if (m_going) nav.stop(m_entity);
        m_going.reset();
        m_rest = 0.0f;
        break;
    }
}

void StandIn::place(World& world, Navigation& nav, const TideClock& tide, std::span<const vec3> taken) {
    if (m_going) nav.stop(m_entity);
    m_going.reset();
    m_next = 0;
    m_rest = 0.0f;
    m_rule = TideRetreat(m_rule.numbers());
    vec3 at = m_round[0];
    if (m_rule.step(at, tide, nav, taken, 0.0f) == TideRetreat::State::Leaving) at = m_rule.goal();
    world.setTransformImmediate(m_entity, Transform{at});
}

Json StandIn::save(const World& world) const {
    const Transform& t = world.get<Transform>(m_entity);
    return {{"at", toJson(t.position)}, {"turn", 2.0f * std::atan2(t.rotation.y, t.rotation.w)}, {"next", m_next}, {"rest", m_rest}, {"rule", m_rule.save()}};
}

bool StandIn::load(const Json& data, Transform& at) {
    vec3 place;
    if (!data.is_object() || !data.contains("at") || !read(data["at"], place) || !data.contains("rule")) return false;
    for (const char* key : {"turn", "next", "rest"})
        if (!data.contains(key) || !data[key].is_number()) return false;
    TideRetreat rule = m_rule;
    if (!rule.load(data["rule"])) return false;
    m_rule = rule;
    m_next = data["next"].get<size_t>() % m_round.size();
    m_rest = data["rest"].get<float>();
    m_going.reset(); // asked for again in the next step
    at = Transform{place, glm::angleAxis(data["turn"].get<float>(), math::kUp)};
    return true;
}

// --- The whole of it ------------------------------------------------------------------------

bool TideDrill::build(World& world, PhysicsWorld& physics, Navigation& nav, const Art& art, const RobotTuning& robots, const Options& options) {
    m_world = &world;
    m_nav = &nav;
    m_clock = TideClock(options.raid);
    m_ground.build(world, art, options.creeks);
    m_water.build(world, vec2(0.0f), TideGround::kSize, m_clock.water());
    physics.sync();
    if (!nav.build(TideGround::navigation())) return false;
    m_machines.clear();
    if (options.machines)
        for (size_t site = 0; site < kTideSites.size(); ++site) {
            int number = 0;
            for (const StandInKind& kind : standInKinds(robots)) m_machines.emplace_back(world, art, kind, site, number++, options.retreat);
        }
    m_highestHull = 0.0f;
    for (const StandIn& m : m_machines) m_highestHull = std::max(m_highestHull, m.kind().hull);
    set(0.0);
    return true;
}

std::vector<vec3> TideDrill::taken(size_t except) const {
    std::vector<vec3> out;
    for (size_t i = 0; i < m_machines.size(); ++i)
        if (i != except) out.push_back(m_machines[i].rule().goal());
    return out;
}

void TideDrill::flood() { m_nav->setFloodLevel(floodLevelFor(m_clock.water(), m_highestHull)); }

void TideDrill::step(float dt) {
    m_clock.step(dt);
    m_water.follow(*m_world, m_clock.water());
    flood();
    for (size_t i = 0; i < m_machines.size(); ++i) m_machines[i].step(*m_world, *m_nav, m_clock, taken(i), dt);
}

void TideDrill::set(double time) {
    m_clock.set(time);
    m_water.follow(*m_world, m_clock.water(), true);
    m_nav->setFloodLevel(TideChart::kLow - 1.0f); // they left before their ground went under
    std::vector<vec3> places;
    for (StandIn& m : m_machines) {
        m.place(*m_world, *m_nav, m_clock, places);
        places.push_back(m.position(*m_world));
    }
    flood();
}

void TideDrill::setRaid(RaidLength length) {
    m_clock = TideClock(length);
    set(0.0);
}

Json TideDrill::save() const {
    Json out{{"tide", m_clock.save()}, {"creeks", {m_ground.creeks().depth, m_ground.creeks().across}}, {"machines", Json::array()}};
    for (const StandIn& m : m_machines) out["machines"].push_back(m.save(*m_world));
    return out;
}

bool TideDrill::load(const Json& data) {
    if (!data.is_object() || !data.contains("tide") || !data.contains("machines") || !data["machines"].is_array() || data["machines"].size() != m_machines.size()) return false;
    if (!data.contains("creeks") || data["creeks"] != save()["creeks"]) return false;
    TideClock clock = m_clock;
    if (!clock.load(data["tide"])) return false;
    std::vector<StandIn> machines = m_machines;
    std::vector<Transform> places(machines.size());
    for (size_t i = 0; i < machines.size(); ++i)
        if (!machines[i].load(data["machines"][i], places[i])) return false;
    for (size_t i = 0; i < machines.size(); ++i) {
        m_nav->stop(machines[i].entity()); // it is told again where to go in the next step
        m_world->setTransformImmediate(machines[i].entity(), places[i]);
    }
    m_machines = std::move(machines);
    m_clock = clock;
    m_water.follow(*m_world, m_clock.water(), true);
    flood();
    return true;
}

} // namespace wl
