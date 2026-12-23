#include "RobotSigns.h"
#include "Sim.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kWhite = color::hex(0xeaf1ff), kRed = color::hex(0xff2413);
const vec3 kPaleSpark{9.0f, 9.6f, 11.0f}, kHotSpark{12.0f, 6.6f, 2.2f}; // linear

// What the machines differ in here. gauge and tyre as in RobotTraces.
struct Build {
    float size, gauge, tyre;
};
Build buildOf(RobotKind k) {
    switch (k) {
    case RobotKind::Bulwark: return {1.6f, 2.224f, 0.276f};
    case RobotKind::Locker: return {0.85f, 0.984f, 0.170f};
    case RobotKind::Picker: return {0.6f, 0.509f, 0.089f};
    case RobotKind::Lark: return {0.6f, 1.0f, 0.1f};
    default: return {1.0f, 1.20f, 0.138f};
    }
}
bool isMachine(const Robot& r) { return r.kind() != RobotKind::Board && r.kind() != RobotKind::RackPlate; }

float hash(int n) { // 0..1, always the same for a robot
    u32 h = static_cast<u32>(n) * 374761393u + 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}
float wrap(float a) { return std::remainder(a, math::kTau); }

// A small bright middle that covers what is behind it, and a wide glow that only adds light. Premultiplied.
TextureRef haloTexture(Renderer& r) {
    constexpr int n = 128;
    Image img;
    img.width = img.height = n;
    img.pixels.resize(static_cast<size_t>(n) * n * 4);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const vec2 p = 2.0f * (vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f) / static_cast<float>(n) - 1.0f;
            const float d = glm::length(p), rim = 1.0f - glm::smoothstep(0.7f, 1.0f, d);
            const float middle = 1.0f - glm::smoothstep(0.10f, 0.24f, d);
            const float glow = 0.30f * std::exp(-5.0f * d) + 0.10f * std::exp(-2.2f * d);
            const float streak = 0.22f * std::exp(-34.0f * std::abs(p.y)) * std::exp(-3.0f * std::abs(p.x)); // lies level, like a lens has it
            const float light = math::saturate((0.85f * middle + glow + streak) * rim), cover = math::saturate((middle + 0.8f * glow) * rim);
            const size_t i = static_cast<size_t>(y * n + x) * 4;
            img.pixels[i] = img.pixels[i + 1] = img.pixels[i + 2] = static_cast<u8>(255.0f * light + 0.5f);
            img.pixels[i + 3] = static_cast<u8>(255.0f * cover + 0.5f);
        }
    return r.createTexture(img, false);
}
} // namespace

LampSign lampSign(Mood mood, float inMood, float inAttack, float clock) {
    LampSign s;
    s.colour = mood == Mood::Hostile || inAttack >= 0.0f ? kRed : kWhite;
    const auto wave = [&](float seconds) { return 0.5f + 0.5f * std::sin(math::kTau * clock / seconds); };
    if (inAttack >= 0.0f) { // up in a twelfth of a second, and it stays up
        s.power = 1.0f + 1.4f * math::saturate(inAttack / 0.08f) + 0.6f * std::exp(-7.0f * std::max(inAttack - 0.08f, 0.0f)) * math::saturate(inAttack / 0.08f);
        return s;
    }
    switch (mood) {
    case Mood::Working: { // a breath every four seconds
        const float w = wave(4.0f);
        s.power = 0.18f + 0.62f * w * w;
        break;
    }
    case Mood::Curious: // twice a second and more
        s.power = 0.30f + 0.80f * glm::smoothstep(0.25f, 0.75f, wave(0.42f));
        s.beam = true;
        break;
    case Mood::Searching: // from side to side and back in two seconds
        s.power = 1.0f;
        s.turn = 0.75f * std::sin(math::kTau * clock / 2.0f);
        s.beam = true;
        break;
    case Mood::Hostile: s.power = 1.0f + 2.0f * std::exp(-5.0f * std::max(inMood, 0.0f)); break;
    }
    return s;
}

float RobotSigns::smokesFor(int robot) { return math::lerp(kSmokesAtLeast, kSmokesAtMost, hash(robot)); }

void RobotSigns::build(Renderer& r) {
    m_motes.build(r);
    m_traces.build(r);
    m_halo = haloTexture(r);
    m_soot = r.loadTexture("fx/fx_scorch.png");
    m_sootMesh = r.createMesh(sootMesh());
    for (size_t i = 0; i < m_tornMesh.size(); ++i) m_tornMesh[i] = r.createMesh(tornMesh(static_cast<u32>(i) + 1));
    m_built = true;
}

RobotSigns::Record& RobotSigns::recordOf(const Robot& robot) {
    const auto it = std::find_if(m_records.begin(), m_records.end(), [&](const Record& r) { return r.id == robot.id(); });
    if (it != m_records.end()) return *it;
    Record r;
    r.id = robot.id();
    r.mood = robot.mood(); // it was like this before anybody looked
    r.clock = 4.0f * hash(robot.id());
    r.yaw = robot.yaw();
    m_records.push_back(std::move(r));
    return m_records.back();
}

void RobotSigns::sparks(const vec3& at, const vec3& way, int count, const vec3& colour) {
    for (int i = 0; i < count; ++i) {
        Mote m;
        m.at = at;
        m.speed = way * m_motes.random(1.0f, 3.6f) + vec3(m_motes.random(-1.6f, 1.6f), m_motes.random(-0.2f, 2.2f), m_motes.random(-1.6f, 1.6f));
        m.life = m_motes.random(0.18f, 0.60f);
        m.size = m_motes.random(0.010f, 0.022f);
        m.grown = 0.5f * m.size;
        m.colour = colour;
        m.later = 0.35f * colour;
        m_motes.add(MoteKind::Spark, m);
    }
}

void RobotSigns::lamp(const Robot& robot, Record& r, World& world, const vec3& eye, float alpha, float dt) {
    r.inMood += dt;
    r.clock += dt;
    if (robot.mood() != r.mood) r.mood = robot.mood(), r.inMood = 0.0f;
    r.inAttack = robot.threatens() ? std::max(r.inAttack, 0.0f) + (r.inAttack >= 0.0f ? dt : 0.0f) : -1.0f;
    const Entity at = robot.lamp();
    if (!world.valid(at) || world.pendingDestroy(at)) return;
    auto* model = world.tryGet<RobotModel>(robot.root());
    if (model && model->model) {
        const std::vector<int> parts = model->partsOf("eye_lamp");
        if (!parts.empty() && model->looks[static_cast<size_t>(parts.front())].hidden) return; // shot off
    }
    Lamp l;
    l.sign = lampSign(r.mood, r.inMood, r.inAttack, r.clock);
    if (model && model->model) model->glow("eye_lamp", l.sign.colour, 6.0f * l.sign.power);
    const mat4 on = world.interpolatedWorldMatrix(at, alpha);
    l.at = vec3(on[3]);
    l.way = -glm::normalize(vec3(on[2]));
    l.away = glm::length(l.at - eye);
    l.size = buildOf(robot.kind()).size;
    l.id = r.id;
    if (l.away < kHaloReach) m_lamps.push_back(l);
}

// What bullets, and then the end, have done to its skin.
void RobotSigns::skin(const Robot& robot, Record& r, World& world, float dt) {
    auto* model = world.tryGet<RobotModel>(robot.root());
    if (!model || !model->model || model->model->loading) return;
    if (const int hidden = hiddenParts(*model); hidden != r.hidden) {
        const std::vector<Torn> before = r.torn;
        findTorn(world, *model, r.torn);
        std::vector<float> since;
        for (const Torn& t : r.torn) {
            const auto was = std::find_if(before.begin(), before.end(), [&](const Torn& b) { return b.part == t.part; });
            since.push_back(was != before.end() ? r.tornFor[static_cast<size_t>(was - before.begin())] : r.hidden < 0 ? 60.0f : 0.0f); // 60: long before
        }
        r.tornFor = std::move(since);
        r.hidden = hidden;
    }
    for (float& t : r.tornFor) t += dt;

    const float burnt = r.dead ? burntBy(r.deadFor) : 0.0f, heat = r.dead ? heatAt(r.deadFor) : 0.0f;
    const Body& body = robot.body();
    const float core = 0.45f * math::saturate(1.0f - body.core / std::max(body.maxCore, 1.0f));
    model->seed = 1.0f + 9.0f * hash(r.id);
    for (size_t i = 0; i < model->looks.size(); ++i) {
        const std::string& name = model->model->parts[i].name;
        float worn = name.starts_with("body_") ? core : 0.0f;
        for (const BodyPart& p : body.parts)
            if (p.maxHealth > 0.0f && !p.broken && name.starts_with(p.name)) worn = 0.6f * math::saturate(1.0f - p.health / p.maxHealth);
        RobotModel::Look& look = model->looks[i];
        look.scorch = std::max(worn, burnt);
        look.heat = heat;
        // Not one flat grey: every part has its own share of the soot.
        look.tone = math::lerp(0.85f, 0.28f + 0.46f * hash(r.id * 131 + static_cast<int>(i) * 7), burnt);
    }
}

void RobotSigns::wreck(const Robot& robot, Record& r, World& world, const SignsGround& ground, float alpha, float dt) {
    const float size = buildOf(robot.kind()).size;
    const Entity hull = robot.chassis() ? robot.chassis()->hull() : kNullEntity;
    const vec3 low = robot.position();
    const vec3 middle = hull != kNullEntity && world.valid(hull) ? vec3(world.interpolatedWorldMatrix(hull, alpha)[3]) : low + vec3(0, 0.12f, 0);
    const bool drowned = ground.water && ground.water(low) > low.y + 0.1f;
    if (robot.finished() || r.deadFor > 1.2f) {
        if (!drowned && r.deadFor < 60.0f) m_traces.scorch(r.id, low, 1.55f * std::sqrt(size), math::kTau * hash(r.id + 77), ground.height);
    }
    if (drowned || dt <= 0.0f) return;

    // Embers off its middle, while there is fire in it.
    const float fire = math::saturate(1.0f - r.deadFor / 18.0f);
    r.ember += dt * 7.0f * fire * size;
    for (; r.ember >= 1.0f; r.ember -= 1.0f) {
        Mote m;
        m.at = middle + vec3(m_motes.random(-0.3f, 0.3f), m_motes.random(0.0f, 0.2f), m_motes.random(-0.3f, 0.3f)) * size;
        m.speed = {m_motes.random(-0.25f, 0.45f), m_motes.random(0.5f, 1.3f), m_motes.random(-0.25f, 0.35f)};
        m.life = m_motes.random(0.8f, 2.2f);
        m.size = m_motes.random(0.015f, 0.035f);
        m.grown = 0.4f * m.size;
        m.colour = {10.0f, 3.2f, 0.5f};
        m.later = {3.0f, 0.4f, 0.05f};
        m_motes.add(MoteKind::Ember, m);
    }
    // Something in it still has current.
    r.nextSpark -= dt;
    if (r.nextSpark <= 0.0f && r.deadFor < 22.0f) {
        r.nextSpark = m_motes.random(0.5f, 1.6f) + 0.10f * r.deadFor;
        vec3 at = middle + vec3(0, 0.15f * size, 0), way = math::kUp;
        if (!r.torn.empty()) {
            const Torn& t = r.torn[static_cast<size_t>(m_motes.random() * 0.999f * static_cast<float>(r.torn.size()))];
            if (world.valid(t.node)) {
                const mat4 on = t.on(world, alpha);
                at = vec3(on[3]);
                way = glm::normalize(vec3(on[1]));
            }
        }
        sparks(at, way, 5 + static_cast<int>(7.0f * m_motes.random()), kHotSpark);
    }
}

// Tracks behind its wheels, and what they throw up: more when it turns, brakes, pulls away or rams.
void RobotSigns::wheels(const Robot& robot, Record& r, World& world, const SignsGround& ground, float away, float dt) {
    const Chassis* c = robot.chassis();
    if (!c || r.dead || away > 75.0f) {
        m_traces.lifts(r.id);
        return;
    }
    if (dt <= 0.0f) return;
    const Build b = buildOf(robot.kind());
    // The axle at the back, or the next one where a wheel is gone.
    const mat4 back = glm::inverse(world.worldMatrix(robot.root()));
    const Chassis::Leg* side[2]{};
    float at[2]{-1.0e9f, -1.0e9f};
    for (const Chassis::Leg& leg : c->legs()) {
        if (leg.lost || !world.valid(leg.hub)) continue;
        const float z = (back * world.worldMatrix(leg.hub)[3]).z;
        const size_t s = leg.right ? 1 : 0;
        if (z > at[s]) at[s] = z, side[s] = &leg;
    }
    if (!side[0] || !side[1]) return m_traces.lifts(r.id);
    const auto touches = [&](const Chassis::Leg& leg) {
        const vec3 hub(world.worldMatrix(leg.hub)[3]);
        return vec3(hub.x, leg.ground, hub.z);
    };
    const quat stands = glm::angleAxis(robot.yaw(), math::kUp) * c->lean();
    const Axle axle{touches(*side[0]), touches(*side[1]), stands * math::kUp, b.gauge, b.tyre};
    const vec3 low = 0.5f * (axle.left + axle.right);
    const float water = ground.water ? ground.water(low) : -1.0e9f;
    if (water > low.y + 0.01f) m_traces.lifts(r.id);
    else m_traces.rolls(r.id, axle);

    const float speed = c->speed(), turning = std::abs(wrap(robot.yaw() - r.yaw)) / dt, pull = std::abs(speed - r.speed) / dt;
    r.yaw = robot.yaw();
    r.speed = speed;
    const float moves = std::abs(speed);
    float effort = 0.16f * moves + 0.35f * turning + (moves > 0.2f ? 0.10f * std::min(pull, 8.0f) : 0.0f);
    if (robot.rams()) effort += 1.2f;
    if (moves < 0.15f && turning < 0.15f) effort = 0.0f;
    r.effort = math::damp(r.effort, std::min(effort, 2.5f), 8.0f, dt);
    r.dust += dt * 22.0f * std::sqrt(b.size) * r.effort;
    for (; r.dust >= 1.0f; r.dust -= 1.0f) {
        const auto pick = std::min(static_cast<size_t>(m_motes.random() * static_cast<float>(c->legs().size())), c->legs().size() - 1);
        const Chassis::Leg& leg = c->legs()[pick];
        if (leg.lost || !world.valid(leg.hub)) continue;
        const vec3 to = touches(leg), behind = stands * vec3(0, 0, speed >= 0.0f ? 1.0f : -1.0f), across = stands * math::kRight;
        const float deep = ground.water ? ground.water(to) - to.y : -1.0f, strong = std::min(r.effort, 1.5f);
        Mote m;
        m.at = to + vec3(0, 0.04f, 0) + behind * (0.5f * c->radius()) + across * m_motes.random(-0.5f, 0.5f) * b.tyre;
        if (deep > 0.0f || to.y < ground.wet) {
            if (deep > 0.5f) continue;
            for (int i = 0; i < 2; ++i) {
                Mote d = m;
                d.at.y = std::max(to.y, to.y + deep) + 0.03f;
                d.speed = behind * m_motes.random(0.3f, 0.6f + 0.5f * moves) + across * m_motes.random(-0.7f, 0.7f) + vec3(0, m_motes.random(0.8f, 1.6f + 0.9f * strong), 0);
                d.life = m_motes.random(0.25f, 0.55f);
                d.size = m_motes.random(0.025f, 0.06f);
                d.grown = 0.8f * d.size;
                d.colour = d.later = deep > 0.0f ? vec3(0.75f, 0.80f, 0.82f) : vec3(0.075f, 0.066f, 0.052f); // water, or wet silt
                d.alpha = 0.9f;
                m_motes.add(MoteKind::Spray, d);
            }
            m.colour = m.later = deep > 0.0f ? vec3(0.75f, 0.80f, 0.82f) : vec3(0.22f, 0.21f, 0.19f);
            m.alpha = 0.10f + 0.12f * strong;
        } else {
            m.colour = m.later = vec3(1.05f, 0.92f, 0.74f); // paler than the ground, or nobody sees it
            m.alpha = 0.26f + 0.34f * strong;
        }
        m.speed = behind * m_motes.random(0.1f, 0.4f + 0.35f * moves) + across * m_motes.random(-0.35f, 0.35f) + vec3(0, m_motes.random(0.25f, 0.6f + 0.3f * strong), 0);
        m.life = m_motes.random(0.7f, 1.3f + 0.7f * strong);
        m.size = m_motes.random(0.40f, 0.65f) * std::sqrt(b.size);
        m.at.y += 0.25f * m.size; // a puff that lies half in the ground is not seen
        m.grown = m.size * m_motes.random(2.4f, 3.6f);
        m.turn = m_motes.random(0.0f, math::kTau);
        m.spin = m_motes.random(-0.6f, 0.6f);
        m.frame = std::floor(m_motes.random(2.0f, 9.99f));
        m_motes.add(MoteKind::Dust, m);
    }
}

void RobotSigns::update(const Sim& sim, World& world, const Camera& camera, float alpha, float dt) {
    std::vector<const Robot*> robots;
    for (const auto& r : sim.robots()) robots.push_back(r.get());
    SignsGround ground;
    ground.water = [&sim](const vec3& p) { return sim.waterAt(p); };
    if (const Field* field = sim.field()) {
        ground.height = field->ground;
        ground.wet = 7.0f; // the top of the tide: RaidTimes::wrackLine
    }
    update(robots, world, camera, ground, alpha, dt);
}

void RobotSigns::update(std::span<const Robot* const> robots, World& world, const Camera& camera, const SignsGround& ground, float alpha, float dt) {
    const vec3 eye = camera.position;
    m_lamps.clear();
    m_motes.update(dt);
    m_traces.update(dt);
    for (Record& r : m_records) r.seen = false;
    std::vector<std::pair<float, const Robot*>> smoking;
    for (const Robot* robot : robots) {
        if (!isMachine(*robot)) continue;
        Record& r = recordOf(*robot);
        r.seen = true;
        r.dead = robot->dead();
        r.deadFor = robot->deadFor();
        if (robot->root() != kNullEntity) r.root = robot->root();
        const float away = glm::length(robot->position() - eye);
        if (!r.dead) lamp(*robot, r, world, eye, alpha, dt);
        skin(*robot, r, world, dt);
        wheels(*robot, r, world, ground, away, dt);
        if (r.dead) {
            wreck(*robot, r, world, ground, alpha, dt);
            if (r.deadFor > 0.4f && r.deadFor < smokesFor(r.id) && away < 180.0f && !(ground.water && ground.water(robot->position()) > robot->position().y + 0.1f)) smoking.push_back({r.deadFor, robot});
        } else if (away < 60.0f) { // current where something was shot off: at once, then now and again
            r.nextSpark -= dt;
            if (r.nextSpark <= 0.0f && !r.torn.empty() && dt > 0.0f) {
                size_t last = 0;
                for (size_t i = 1; i < r.torn.size(); ++i)
                    if (r.tornFor[i] < r.tornFor[last]) last = i;
                const float since = r.tornFor[last];
                r.nextSpark = since < 6.0f ? m_motes.random(0.12f, 0.7f) : m_motes.random(2.5f, 7.0f);
                if (world.valid(r.torn[last].node)) {
                    const mat4 on = r.torn[last].on(world, alpha);
                    sparks(vec3(on[3]), glm::normalize(vec3(on[1])), 3 + static_cast<int>(6.0f * m_motes.random()), kPaleSpark);
                }
            } else if (r.torn.empty()) {
                r.nextSpark = 0.0f; // so that the first ones come with the tear
            }
        }
    }
    std::erase_if(m_records, [&](const Record& r) {
        if (!r.seen) m_traces.lifts(r.id);
        return !r.seen;
    });

    // The column: thick at first, and thinner and paler until it stops. The latest wrecks have it.
    std::sort(smoking.begin(), smoking.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (smoking.size() > kMostSmoking) smoking.resize(kMostSmoking);
    for (const auto& [since, robot] : smoking) {
        Record& r = recordOf(*robot);
        const float left = 1.0f - since / smokesFor(r.id), size = buildOf(robot->kind()).size;
        r.smoke += dt * math::lerp(2.6f, 6.5f, left);
        const Entity hull = robot->chassis() ? robot->chassis()->hull() : kNullEntity;
        const vec3 from = hull != kNullEntity && world.valid(hull) ? vec3(world.interpolatedWorldMatrix(hull, alpha)[3]) : robot->position();
        for (; r.smoke >= 1.0f; r.smoke -= 1.0f) {
            Mote m;
            m.at = from + vec3(m_motes.random(-0.14f, 0.14f), 0.20f, m_motes.random(-0.14f, 0.14f)) * size;
            m.speed = {m_motes.random(-0.10f, 0.16f), m_motes.random(0.8f, 1.25f), m_motes.random(-0.10f, 0.12f)};
            m.life = m_motes.random(3.6f, 5.2f);
            m.size = m_motes.random(0.55f, 0.80f) * std::sqrt(size);
            m.grown = m.size * m_motes.random(4.0f, 5.6f);
            m.turn = m_motes.random(0.0f, math::kTau);
            m.spin = m_motes.random(-0.35f, 0.35f);
            m.frame = std::floor(m_motes.random(2.0f, 9.99f));
            m.colour = vec3(0.030f, 0.029f, 0.028f) * math::lerp(3.0f, 1.0f, left);
            m.later = vec3(0.24f);
            m.alpha = 0.35f + 0.55f * left;
            m_motes.add(MoteKind::Smoke, m);
        }
    }

    // What came off burns with the machine it came from, or is only singed.
    for (auto [e, piece] : world.registry().view<ModelPiece>().each()) {
        const auto of = std::find_if(m_records.begin(), m_records.end(), [&p = piece](const Record& r) { return r.root == p.from; });
        if (of == m_records.end()) continue;
        piece.seed = 1.0f + 9.0f * hash(of->id);
        const float burnt = of->dead ? burntBy(of->deadFor) : 0.0f;
        piece.scorch = std::max({piece.scorch, 0.35f, burnt});
        piece.heat = of->dead ? heatAt(of->deadFor) : 0.0f;
        piece.tone = math::lerp(0.8f, 0.45f + 0.3f * hash(of->id + static_cast<int>(piece.parts.size()) * 17), burnt);
    }

    std::sort(m_lamps.begin(), m_lamps.end(), [](const Lamp& a, const Lamp& b) { return a.away < b.away; });
    m_lights = 0;
    while (m_lights < std::min(m_lamps.size(), kMostLights) && m_lamps[m_lights].away < kLightReach) ++m_lights;
}

void RobotSigns::draw(Renderer& r, const World& world, float alpha) const {
    if (!m_built) return;
    const Camera& cam = r.camera();
    const vec3 eye = cam.position, ahead = cam.forward();

    // --- Lamps ---
    std::vector<ParticleInstance> halos;
    AABB bounds{vec3(1.0e9f), vec3(-1.0e9f)};
    for (size_t i = 0; i < m_lamps.size(); ++i) {
        const Lamp& l = m_lamps[i];
        const vec3 toEye = (eye - l.at) / std::max(l.away, 0.01f);
        const vec3 way = glm::angleAxis(l.sign.turn, math::kUp) * l.way;
        if (i < m_lights) {
            PointLight light;
            const float near = math::saturate((kLightReach - l.away) / 10.0f);
            light.color = l.sign.colour;
            light.castShadows = false;
            light.volumetric = 0.25f;
            light.sourceRadius = 0.05f;
            light.id = 0x40000000u + static_cast<u32>(l.id);
            if (l.sign.beam) { // down onto the ground a few metres off
                light.position = l.at + l.way * 0.12f;
                light.direction = glm::normalize(way - vec3(0, 0.12f + 0.16f * l.size, 0));
                light.spotAngle = 38.0f;
                light.spotSoftness = 0.7f;
                light.radius = 13.0f * l.size + 4.0f;
                light.intensity = 38.0f * l.sign.power * l.size * near;
            } else {
                light.position = l.at + l.way * (0.34f + 0.25f * l.size) + vec3(0, 0.24f, 0); // high enough not to shine under it
                light.radius = 3.0f + 2.0f * l.size + 1.2f * l.sign.power;
                light.intensity = (l.sign.colour.g < 0.5f ? 4.2f : 2.6f) * std::min(l.sign.power, 2.0f) * l.size * near;
            }
            r.addPointLight(light);
        }
        const float facing = glm::dot(l.way, toEye);
        float bright = l.sign.power * math::lerp(0.30f, 1.0f, glm::smoothstep(-0.25f, 0.35f, facing));
        if (l.sign.turn != 0.0f) { // like a lighthouse: it flares as it goes over you
            const float met = std::max(glm::dot(way, toEye), 0.0f);
            bright *= 0.40f + 1.5f * std::pow(met, 14.0f);
        }
        // Never smaller than this on the screen, as a share of its height.
        const float some = std::sqrt(std::min(bright, 2.6f)), least = (l.sign.colour.g < 0.5f ? 0.050f : 0.040f) * some;
        const float size = std::max(0.62f * std::sqrt(l.size) * some, least * 2.0f * l.away * std::tan(0.5f * cam.fovY));
        const float a = math::saturate(1.6f * bright) * math::saturate((kHaloReach - l.away) / 40.0f);
        const vec3 at = l.at + l.way * 0.04f + toEye * std::min(0.14f * l.size + 0.004f * l.away, 0.5f * l.away);
        if (glm::dot(at - eye, ahead) < 0.05f) continue;
        halos.push_back({vec4(at, size), vec4(color::toLinear(l.sign.colour) * (2.6f + 2.2f * std::min(bright, 2.5f)), a), vec4(0.0f), vec4(0.0f)});
        bounds.min = glm::min(bounds.min, at - vec3(size));
        bounds.max = glm::max(bounds.max, at + vec3(size));
    }
    if (!halos.empty()) {
        ParticleDrawParams look;
        look.blend = ParticleBlend::Premultiplied;
        look.texture = m_halo;
        look.softness = 0.06f;
        look.bounds = bounds;
        r.drawParticles(halos, look);
    }

    // --- Torn places ---
    Material metal;
    metal.roughness = 0.75f;
    metal.metallic = 0.6f;
    metal.emissive = color::hex(0xff5a14);
    Material soot;
    soot.albedo = m_soot;
    soot.roughness = 0.97f;
    soot.castShadows = false;
    for (const Record& rec : m_records)
        for (size_t i = 0; i < rec.torn.size(); ++i) {
            const Torn& t = rec.torn[i];
            const MeshRef& mesh = m_tornMesh[static_cast<size_t>(t.part) % m_tornMesh.size()];
            if (!mesh || !world.valid(t.node)) continue;
            const mat4 on = t.on(world, alpha);
            const float away = glm::length(vec3(on[3]) - eye);
            if (away > 80.0f) continue;
            metal.color = vec4(vec3(rec.dead ? 0.10f : 0.13f), 1.0f);
            metal.emissiveIntensity = rec.dead ? 0.55f * heatAt(rec.deadFor) * heatAt(rec.deadFor) : 0.0f;
            r.drawMesh(*mesh, on * glm::scale(mat4(1.0f), vec3(t.size.x, std::min({t.size.x, t.size.y, 0.45f}), t.size.y)), metal);
            if (away > 40.0f || rec.dead) continue; // a wreck is black all over
            soot.color = vec4(0.75f, 0.72f, 0.70f, 0.96f * math::saturate((40.0f - away) / 8.0f));
            r.drawMesh(*m_sootMesh, on * glm::translate(mat4(1.0f), vec3(0, 0.006f, 0)) * glm::scale(mat4(1.0f), vec3(1.35f * t.size.x, 1.0f, 1.35f * t.size.y)), soot);
        }
    m_traces.draw(r);
    m_motes.draw(r);
}

void RobotSigns::clear() {
    m_records.clear();
    m_lamps.clear();
    m_lights = 0;
    m_motes.clear();
    m_traces.clear();
}

} // namespace wl
