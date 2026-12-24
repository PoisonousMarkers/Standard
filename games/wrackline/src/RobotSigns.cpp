#include "RobotSigns.h"
#include "Machine.h"
#include "Sim.h"
#include <algorithm>

namespace wl {

namespace {
const vec3 kWhite = color::hex(0xeaf1ff), kRed = color::hex(0xff2413), kHot = color::hex(0xffb09a);
const vec3 kPaleSpark{9.0f, 9.6f, 11.0f}, kHotSpark{12.0f, 6.6f, 2.2f}; // linear

float sizeOf(RobotKind k) { // the Drover is 1
    switch (k) {
    case RobotKind::Bulwark: return 1.6f;
    case RobotKind::Locker: return 0.85f;
    case RobotKind::Picker: return 0.6f;
    case RobotKind::Lark: return 0.6f;
    case RobotKind::Skua:
    case RobotKind::Rookery: return 0.9f;
    case RobotKind::Lurcher:
    case RobotKind::Heron:
    case RobotKind::Conger: return 0.75f;
    case RobotKind::Urchin: return 0.65f;
    case RobotKind::Mantlet: return 1.5f;
    case RobotKind::Bailiff:
    case RobotKind::Gannet: return 1.3f;
    default: return 1.0f;
    }
}
bool isMachine(const Robot& r) { return r.kind() != RobotKind::Board && r.kind() != RobotKind::RackPlate; }

float hash(int n) { // 0..1, always the same for a robot
    u32 h = static_cast<u32>(n) * 374761393u + 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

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
    if (robot.stunned() > 0.0f && std::fmod(robot.stunned(), 0.31f) > 0.09f) l.sign.power *= 0.08f; // it flickers
    if (model && model->model) model->glow("eye_lamp", l.sign.colour, 6.0f * l.sign.power);
    const mat4 on = world.interpolatedWorldMatrix(at, alpha);
    l.at = vec3(on[3]);
    l.way = -glm::normalize(vec3(on[2]));
    l.away = glm::length(l.at - eye);
    l.size = sizeOf(robot.kind());
    l.shines = Automaton::is(robot.kind()) ? 0.5f : 1.0f; // their paint is pale: with more they would be red all over
    l.id = r.id;
    l.low = robot.kind() == RobotKind::Picker;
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
    for (Torn& t : r.torn) t.made = model->scarred(t.part);

    const float burnt = r.dead ? burntBy(r.deadFor) : 0.0f;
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
        // Not one flat grey: every part has its own share of the soot.
        look.tone = math::lerp(0.85f, 0.36f + 0.40f * hash(r.id * 131 + static_cast<int>(i) * 7), burnt);
    }
}

void RobotSigns::wreck(const Robot& robot, Record& r, World& world, const SignsGround& ground, float alpha, float dt) {
    const float size = sizeOf(robot.kind());
    const Entity hull = robot.chassis() ? robot.chassis()->hull() : kNullEntity;
    const vec3 low = robot.position();
    const vec3 middle = hull != kNullEntity && world.valid(hull) ? vec3(world.interpolatedWorldMatrix(hull, alpha)[3]) : low + vec3(0, 0.12f, 0);
    const bool drowned = ground.water && ground.water(low) > low.y + 0.1f;
    if (drowned || dt <= 0.0f) return;

    // Embers off its middle, while there is fire in it.
    const float fire = math::saturate(1.0f - r.deadFor / 18.0f);
    // Small fires out of its middle and beside it. Each flares up and shrinks at its own time, and they go out one by one.
    for (int i = 0; i < 3; ++i) {
        const float own = hash(r.id * 17 + i * 5), lasts = math::lerp(8.0f, 17.0f, own), left = 1.0f - r.deadFor / lasts;
        if (left <= 0.0f) continue;
        const float turn = math::kTau * (own + 0.33f * static_cast<float>(i)), flares = 0.80f + 0.20f * std::sin(r.deadFor * (1.7f + 2.0f * own) + 9.0f * own);
        const vec3 foot = middle + vec3(std::sin(turn), 0.0f, std::cos(turn)) * (i == 0 ? 0.05f : 0.42f) * size + vec3(0, (i == 0 ? 0.12f : -0.05f) * size, 0);
        m_motes.flame(foot, (i == 0 ? 1.35f : 0.85f) * size * flares * (0.45f + 0.55f * std::sqrt(left)), math::saturate(r.deadFor / 0.5f) * math::saturate(4.0f * left), own);
    }
    r.ember += dt * 7.0f * fire * size;
    for (; r.ember >= 1.0f; r.ember -= 1.0f) {
        Mote m;
        m.at = middle + vec3(m_motes.random(-0.3f, 0.3f), m_motes.random(0.0f, 0.2f), m_motes.random(-0.3f, 0.3f)) * size;
        m.speed = {m_motes.random(-0.25f, 0.45f), m_motes.random(0.5f, 1.3f), m_motes.random(-0.25f, 0.35f)};
        m.life = m_motes.random(0.8f, 2.2f);
        m.size = m_motes.random(0.015f, 0.035f);
        m.grown = 0.4f * m.size;
        m.colour = {8.0f, 3.0f, 0.9f}; // dull orange: amber is for a weak point
        m.later = {2.4f, 0.35f, 0.08f};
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

void RobotSigns::update(const Sim& sim, World& world, const Camera& camera, float alpha, float dt) {
    std::vector<const Robot*> robots;
    for (const auto& r : sim.robots()) robots.push_back(r.get());
    SignsGround ground;
    ground.water = [&sim](const vec3& p) { return sim.waterAt(p); };
    update(robots, world, camera, ground, alpha, dt);
}

void RobotSigns::update(std::span<const Robot* const> robots, World& world, const Camera& camera, const SignsGround& ground, float alpha, float dt) {
    const vec3 eye = camera.position;
    m_lamps.clear();
    m_charges.clear();
    m_motes.update(dt);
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
        if (!r.dead && robot->gunCharge() > 0.0f && away < kHaloReach) {
            const mat4 mouth = robot->mouth(world, alpha);
            m_charges.push_back({vec3(mouth[3]), -glm::normalize(vec3(mouth[2])), robot->gunCharge(), glm::length(vec3(mouth[3]) - eye)});
        }
        skin(*robot, r, world, dt);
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
    std::erase_if(m_records, [](const Record& r) { return !r.seen; });

    // The column: thick at first, and thinner and paler until it stops. The latest wrecks have it.
    std::sort(smoking.begin(), smoking.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (smoking.size() > kMostSmoking) smoking.resize(kMostSmoking);
    for (const auto& [since, robot] : smoking) {
        Record& r = recordOf(*robot);
        const float left = 1.0f - since / smokesFor(r.id), size = sizeOf(robot->kind());
        r.smoke += dt * math::lerp(2.6f, 6.5f, left);
        const Entity hull = robot->chassis() ? robot->chassis()->hull() : kNullEntity;
        const vec3 from = hull != kNullEntity && world.valid(hull) ? vec3(world.interpolatedWorldMatrix(hull, alpha)[3]) : robot->position();
        for (; r.smoke >= 1.0f; r.smoke -= 1.0f) {
            Mote m;
            m.at = from + vec3(m_motes.random(-0.14f, 0.14f), 0.20f, m_motes.random(-0.14f, 0.14f)) * size;
            m.speed = {m_motes.random(-0.10f, 0.16f), m_motes.random(0.8f, 1.25f), m_motes.random(-0.10f, 0.12f)};
            m.life = m_motes.random(3.6f, 5.2f);
            m.size = m_motes.random(0.45f, 0.65f) * std::sqrt(size);
            m.grown = m.size * m_motes.random(4.0f, 5.6f);
            m.turn = m_motes.random(0.0f, math::kTau);
            m.spin = m_motes.random(-0.35f, 0.35f);
            m.frame = m_motes.random(0.0f, 14.0f);
            m.colour = vec3(0.040f, 0.038f, 0.036f) * math::lerp(3.0f, 1.0f, left);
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
            light.volumetric = 0.08f;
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
                light.intensity = 2.2f * l.shines * std::min(l.sign.power, 2.0f) * l.size * near;
                if (l.low) {
                    light.direction = glm::normalize(l.way - vec3(0, 0.7f, 0));
                    light.spotAngle = 125.0f;
                    light.spotSoftness = 0.6f;
                }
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
        const float some = std::sqrt(std::min(bright, 2.6f)), least = 0.036f * some;
        const float size = std::max(0.40f * std::sqrt(l.size) * some, least * 2.0f * l.away * std::tan(0.5f * cam.fovY));
        const float a = math::saturate(1.6f * bright) * math::saturate((kHaloReach - l.away) / 40.0f);
        const vec3 at = l.at + l.way * 0.01f + toEye * std::min(0.14f * l.size + 0.004f * l.away, 0.5f * l.away);
        if (glm::dot(at - eye, ahead) < 0.05f) continue;
        halos.push_back({vec4(at, size), vec4(color::toLinear(l.sign.colour) * (2.6f + 2.2f * std::min(bright, 2.5f)), a), vec4(0.0f), vec4(0.0f)});
        bounds.min = glm::min(bounds.min, at - vec3(size));
        bounds.max = glm::max(bounds.max, at + vec3(size));
    }
    // --- Guns that charge up ---
    for (const Charge& g : m_charges) {
        const float p = g.power, beat = 0.86f + 0.14f * std::sin(math::kTau * 3.0f * p * (1.0f + 1.5f * p)); // quicker and quicker
        const vec3 toEye = (eye - g.at) / std::max(g.away, 0.01f), colour = glm::mix(color::toLinear(kRed), color::toLinear(kHot), p * p * p);
        if (g.away < kLightReach) {
            PointLight light;
            light.position = g.at + g.way * 0.12f;
            light.color = kRed;
            light.castShadows = false;
            light.radius = 1.6f + 2.0f * p;
            light.intensity = 5.0f * p * p * beat * math::saturate((kLightReach - g.away) / 10.0f);
            r.addPointLight(light);
        }
        const float least = 0.030f * p, size = std::max(math::lerp(0.08f, 0.42f, p * p) * beat, 2.0f * least * g.away * std::tan(0.5f * cam.fovY));
        const float facing = math::lerp(0.45f, 1.0f, glm::smoothstep(-0.3f, 0.5f, glm::dot(g.way, toEye)));
        const vec3 at = g.at + g.way * 0.03f + toEye * std::min(0.05f + 0.004f * g.away, 0.5f * g.away);
        if (glm::dot(at - eye, ahead) < 0.05f) continue;
        halos.push_back({vec4(at, size), vec4(colour * (3.0f + 5.0f * p * p), math::saturate(3.0f * p) * facing * math::saturate((kHaloReach - g.away) / 40.0f)), vec4(0.0f), vec4(0.0f)});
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
    metal.emissive = color::hex(0xff8a3a);
    Material soot;
    soot.albedo = m_soot;
    soot.roughness = 0.97f;
    soot.castShadows = false;
    for (const Record& rec : m_records)
        for (size_t i = 0; i < rec.torn.size(); ++i) {
            const Torn& t = rec.torn[i];
            const MeshRef& mesh = m_tornMesh[static_cast<size_t>(t.part) % m_tornMesh.size()];
            if (t.made || !mesh || !world.valid(t.node)) continue;
            const mat4 on = t.on(world, alpha);
            const float away = glm::length(vec3(on[3]) - eye);
            if (away > 80.0f) continue;
            metal.color = vec4(vec3(rec.dead ? 0.10f : 0.13f), 1.0f);
            metal.emissiveIntensity = rec.dead ? 0.9f * glm::smoothstep(0.70f, 1.0f, heatAt(rec.deadFor)) : 0.0f;
            r.drawMesh(*mesh, on * glm::scale(mat4(1.0f), vec3(t.size.x, std::min({t.size.x, t.size.y, 0.45f}), t.size.y)), metal);
            if (away > 40.0f || rec.dead) continue; // a wreck is black all over
            soot.color = vec4(0.75f, 0.72f, 0.70f, 0.96f * math::saturate((40.0f - away) / 8.0f));
            r.drawMesh(*m_sootMesh, on * glm::translate(mat4(1.0f), vec3(0, 0.006f, 0)) * glm::scale(mat4(1.0f), vec3(1.35f * t.size.x, 1.0f, 1.35f * t.size.y)), soot);
        }
    m_motes.draw(r);
}

void RobotSigns::clear() {
    m_records.clear();
    m_lamps.clear();
    m_charges.clear();
    m_lights = 0;
    m_motes.clear();
}

} // namespace wl
