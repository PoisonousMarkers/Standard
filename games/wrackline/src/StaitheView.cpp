#include "StaitheView.h"
#include "LookArt.h"
#include "SiteMesh.h"
#include "Town.h"
#include "UiSounds.h"
#include "YardScene.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>

namespace wl {

namespace {
// PLACEHOLDERS, by eye.
constexpr float kGlide = 0.65f;       // s, from behind you to a stall and back
constexpr float kFarGlide = 5.0f;     // m: further apart than this and the view cuts, with a blink
constexpr float kSmallCell = 0.008f;    // m: how coarse the goods on the shelves are
constexpr float kBlink = 0.28f;       // s
constexpr float kPageFov = 50.0f;     // degrees up and down, beside a page
constexpr float kLampPower = 1.25f;    // times the file's
constexpr float kPassBy = 1.3f;       // m: somebody who walks waits for you this far off
constexpr float kStops = 6.0f;        // s: and so long at most to talk to you
constexpr float kStroll = 1.05f;      // m/s; the clip "walk" is made for it
const vec3 kLampWhite{1.0f, 0.93f, 0.83f}, kFire{1.0f, 0.56f, 0.27f};

float smooth(float x) { return x * x * (3.0f - 2.0f * x); }

// Only what the figure needs: the machines stay out of town. It can't do without the first guns, though none is seen.
void figureArt(Renderer& r, Art& art) {
    art.make = [&r](const MeshData& d) { return r.createMesh(d); };
    art.cube = r.createMesh(primitives::cube());
    art.sphere = r.createMesh(primitives::sphere(0.5f, 24, 16));
    art.cylinder = r.createMesh(Art::tube(0.5f, 20));
    art.cone = r.createMesh(Art::tube(0.0f, 20));
    const std::string at = "models/stage-03/";
    const auto worn = [&](const std::string& name) { return lookEdit(art.dress, name); };
    art.player = r.loadModel(at + "wracker.glb", worn("wracker"));
    if (std::ifstream file(assets::path(at + "wracker.json")); file) art.playerPlates = readPlates(std::string(std::istreambuf_iterator<char>(file), {}));
    for (const auto& [model, name] : {std::pair<ModelRef*, const char*>{&art.pack, "pack"}, {&art.smallPack, "small_pack"}, {&art.bigPack, "big_pack"}, {&art.vest50, "vest_50"}, {&art.vest75, "vest_75"}, {&art.quietBoots, "quiet_boots"}})
        *model = r.loadModel(at + name + ".glb", worn(name));
    for (size_t i = 0; i < kLookParts; ++i) art.looks[i] = art.dress.parts[i].empty() ? nullptr : r.loadModel("models/looks/" + art.dress.parts[i] + ".glb", worn(art.dress.parts[i]));
    for (int g = 0; g < kYardGuns; ++g) art.guns[static_cast<size_t>(g)] = r.loadModel(at + weaponItem(g) + ".glb");
    std::vector<std::string> guns;
    for (int g = 0; g < kWeaponCount; ++g) guns.push_back(weaponItem(g));
    art.shapes = FigureShapes::load([&](const std::string& name) -> std::optional<ModelData> {
        for (const std::string& folder : {at, std::string("models/props/"), std::string("models/looks/")})
            if (const std::string file = assets::path(folder + name + ".glb"); std::filesystem::exists(file)) return gltf::parseFile(file, gltf::Images::None);
        return std::nullopt;
    }, guns, art.dress.parts);
}
} // namespace

struct StaitheView::Impl {
    Scene& scene;
    const Town& town;
    const Tuning& tuning;
    StaitheFile file;
    std::unique_ptr<StaitheWalk> walk;
    Art art;
    PlayerModel you;
    Dress dress;                   // what you have chosen to look like; art.dress is what is drawn
    std::vector<Entity> figure;    // all that `you` is made of
    PlayerPose wears;
    Weather weather;
    double clock = 0.0;

    struct Coming {
        ModelRef model;
        size_t of; // file.models
    };
    std::vector<Coming> coming;
    std::vector<bool> asked;           // of file.models
    std::vector<Entity> lamps;         // one for each of the file's, or none yet
    struct Person {
        size_t of;                     // file.folk
        Entity entity = kNullEntity, solid = kNullEntity;
        ModelRef model;
        std::string clip;
        size_t next = 0;               // of its route
        bool back = false;             // on the way back along it
        bool here = false;             // the model has come in
        float yaw = 0.0f, waits = 0.0f;
    };
    std::vector<Person> folk;
    std::vector<bool> about;           // of file.folk
    std::optional<size_t> talks;       // of file.folk: who has a word for you
    float talksLeft = 0.0f;            // s that somebody on their way stands still for it

    // The view.
    std::string page;                  // "": you walk
    const StaitheFile::Place* at = nullptr;
    float free = 1.0f;
    struct View {
        vec3 eye{0.0f};
        quat turn{1.0f, 0.0f, 0.0f, 0.0f};
        float fov = 55.0f; // degrees
    };
    View now, from;
    std::optional<std::pair<size_t, bool>> visited; // of file.folk, from behind
    float glide = 1.0f, blink = 0.0f;  // 0..1; seconds left
    bool fresh = true;

    vec2 move{0.0f};
    bool fast = false;

    Impl(Scene& s, const Town& t, const Tuning& tune, StaitheFile f) : scene(s), town(t), tuning(tune), file(std::move(f)) {}

    // --- What is there ---
    void ask() {
        Renderer& r = scene.app().renderer();
        const StaitheNow n = staitheNow(town);
        asked.resize(file.models.size());
        for (size_t i = 0; i < file.models.size(); ++i) {
            const StaitheFile::Model& m = file.models[i];
            if (asked[i] || !m.since(n)) continue;
            asked[i] = true;
            if (ModelRef model = r.loadModelAsync(m.file, m.prop ? SiteMesh::prop(small(m) ? kSmallCell : 0.0f) : SiteMesh::town())) coming.push_back({std::move(model), i});
        }
        lamps.resize(file.lamps.size(), kNullEntity);
        for (size_t i = 0; i < file.lamps.size(); ++i) {
            const StaitheFile::Lamp& l = file.lamps[i];
            if (lamps[i] != kNullEntity || !l.since(n)) continue;
            PointLightComponent p;
            p.color = l.stove ? kFire : kLampWhite;
            p.intensity = l.power * kLampPower;
            p.radius = l.radius;
            p.volumetric = 0.35f;
            p.sourceRadius = 0.06f;
            if (!l.stove) p.spotAngle = 165.0f, p.spotSoftness = 0.7f, p.direction = {0.0f, -1.0f, 0.0f}; // the shade keeps it from the deck above
            lamps[i] = scene.world().create(Transform{l.at}, "Town lamp");
            scene.world().add<PointLightComponent>(lamps[i], p);
            scene.world().add<NoInterpolation>(lamps[i]);
        }
        about.resize(file.folk.size());
        for (size_t i = 0; i < file.folk.size(); ++i) {
            const StaitheFile::Person& p = file.folk[i];
            const std::string model = "models/town/folk_" + p.who + ".glb";
            if (about[i] || !p.since(n) || !std::filesystem::exists(assets::path(model))) continue;
            about[i] = true;
            Person q{.of = i};
            q.model = r.loadModelAsync(model);
            q.yaw = p.yaw;
            q.clip = p.does;
            q.entity = scene.world().create(Transform{p.at, glm::angleAxis(p.yaw, math::kUp)}, p.who);
            scene.world().add<ModelRenderer>(q.entity, ModelRenderer{q.model});
            scene.world().add<NoInterpolation>(q.entity);
            if (p.route.empty()) { // you walk round them
                q.solid = scene.world().create(Transform{p.at + vec3(0.0f, 0.85f, 0.0f)});
                scene.world().add<RigidBody>(q.solid, RigidBody::fixed(kLayerPlayer)); // not the camera, though
                scene.world().add<CollisionShape>(q.solid, CollisionShape::box({0.22f, 0.85f, 0.22f}));
            }
            folk.push_back(std::move(q));
        }
    }

    void settle() {
        std::erase_if(coming, [&](const Coming& c) {
            if (c.model->loading) return false;
            place(*c.model, file.models[c.of]);
            return true;
        });
    }
    // Goods by the dozen on shelves and counters, made to be looked at from close by in a raid.
    static bool small(const StaitheFile::Model& m) { return m.prop && m.file.find("/item_") != std::string::npos; }
    void place(const Model& model, const StaitheFile::Model& m) {
        const bool proxy = std::any_of(model.parts.begin(), model.parts.end(), [](const ModelPart& p) { return SiteMesh::materialOf(p.name) == "shadow"; });
        for (const ModelPart& part : model.parts) {
            const Entity e = scene.world().create(Transform::fromMatrix(m.at.matrix() * part.transform), part.name);
            MeshRenderer& r = scene.world().add<MeshRenderer>(e, part.mesh, part.material);
            const std::string material = SiteMesh::materialOf(part.name);
            if (!m.prop) {
                r.material.castShadows = SiteMesh::castsInTown(material);
                r.material.wetness = material == "silt" ? 0.5f : 0.0f;
            }
            if (small(m)) r.material.castShadows = false; // each would be drawn into every map
            if (proxy) r.material.shadowMaps = material == "shadow" ? ShadowMaps::Proxy : ShadowMaps::Proxied;
            scene.world().add<NoInterpolation>(e);
        }
    }

    // --- People ---
    void live(float dt) {
        const vec3 feet = walk->motor().feet();
        talksLeft -= dt;
        for (Person& p : folk) {
            const StaitheFile::Person& is = file.folk[p.of];
            if (p.model->loading) continue;
            if (!p.here) { // its clips have come in with the model
                p.here = true;
                Animator a(p.model, p.clip);
                a.setTime(std::fmod(1.7f * static_cast<float>(p.of), std::max(a.duration(), 0.1f))); // or they would all breathe as one
                a.speed = is.route.empty() ? 0.94f + 0.03f * static_cast<float>(p.of % 5) : 1.0f;
                scene.world().add<Animator>(p.entity, std::move(a));
            }
            if (is.route.size() < 2) continue;
            Transform& t = scene.world().get<Transform>(p.entity);
            const vec3 to = (is.route[p.next] - t.position) * vec3(1, 0, 1);
            const float far = glm::length(to);
            const vec3 way = far > 0.01f ? to / far : vec3(0, 0, 1);
            const vec3 gap = (feet - t.position) * vec3(1, 0, 1);
            const bool blocked = glm::length(gap) < kPassBy && glm::dot(gap, way) > 0.0f && !at;
            if (blocked) p.waits = std::max(p.waits, 0.5f);
            const bool talking = talks == p.of && talksLeft > 0.0f;
            if (talking) p.waits = std::max(p.waits, 0.3f);
            p.waits -= dt;
            const bool goes = p.waits <= 0.0f;
            const std::string clip = goes ? is.does : "stand";
            if (clip != p.clip) scene.world().get<Animator>(p.entity).play(p.clip = clip, 0.35f);
            if (talking) {
                p.yaw += math::clamp(std::remainder(std::atan2(gap.x, gap.z) - p.yaw, math::kTau), -2.6f * dt, 2.6f * dt);
                t.rotation = glm::angleAxis(p.yaw, math::kUp);
            }
            if (!goes) continue;
            const float want = std::atan2(way.x, way.z), turn = std::remainder(want - p.yaw, math::kTau);
            p.yaw += math::clamp(turn, -2.6f * dt, 2.6f * dt);
            t.position += vec3(std::sin(p.yaw), 0.0f, std::cos(p.yaw)) * (kStroll * dt * std::max(std::cos(turn), 0.15f));
            t.rotation = glm::angleAxis(p.yaw, math::kUp);
            if (far > 0.25f) continue;
            if (p.next == 0) p.back = false;
            else if (p.next + 1 >= is.route.size()) p.back = true;
            p.next = p.back ? p.next - 1 : p.next + 1;
            p.waits = p.next == 0 || p.next + 1 == is.route.size() ? 0.0f : 3.5f;
        }
    }

    // --- The view ---
    View seen(float alpha) const {
        for (const Person& p : folk)
            if (visited && p.of == visited->first) {
                const Transform& t = scene.world().get<Transform>(p.entity);
                const vec3 to = t.rotation * vec3(0.0f, 0.0f, visited->second ? 1.0f : -1.0f); // they face +z
                return {t.position - to * 2.0f + vec3(0.0f, 1.25f, 0.0f), glm::angleAxis(std::atan2(-to.x, -to.z), math::kUp) * glm::angleAxis(math::radians(-9.0f), math::kRight), 60.0f};
            }
        if (!at) {
            const CameraPose c = walk->camera(alpha);
            return {c.eye, c.rotation(), c.fov};
        }
        View v{at->eye, {}, kPageFov};
        // The place in the middle of what is free: the page covers the rest.
        const vec3 to = at->look - at->eye;
        const float wide = std::tan(math::radians(0.5f * kPageFov)) * scene.app().window().aspect();
        const float off = std::atan((1.0f - math::clamp(free, 0.15f, 1.0f)) * wide);
        const float yaw = std::atan2(-to.x, -to.z) - off;
        const float breath = 0.006f * static_cast<float>(std::sin(clock * 0.7));
        const float pitch = std::atan2(to.y, glm::length(vec2(to.x, to.z))) + breath;
        v.turn = glm::angleAxis(yaw, math::kUp) * glm::angleAxis(pitch, math::kRight);
        return v;
    }
    // PlayerModel has no way back, so what it made is found by looking before and after.
    void putOn() {
        const auto all = [&] {
            std::vector<Entity> list;
            for (auto [e, t] : scene.world().view<Transform>().each()) list.push_back(e);
            std::sort(list.begin(), list.end());
            return list;
        };
        you = PlayerModel();
        for (const Entity e : figure)
            if (scene.world().valid(e)) scene.world().destroy(e);
        figure.clear();
        art.dress = dress;
        figureArt(scene.app().renderer(), art);
        const std::vector<Entity> before = all();
        you.build(scene.world(), art);
        const std::vector<Entity> after = all();
        std::set_difference(after.begin(), after.end(), before.begin(), before.end(), std::back_inserter(figure));
    }

    void go() { // the view has another place to be
        from = now;
        glide = fresh ? 1.0f : 0.0f;
        const View to = seen(1.0f);
        if (glm::length(to.eye - from.eye) > kFarGlide && !fresh) glide = 1.0f, blink = kBlink;
    }
    void look(float alpha, float dt) {
        glide = std::min(glide + dt / kGlide, 1.0f);
        blink = std::max(blink - dt, 0.0f);
        const View to = seen(alpha);
        const float s = smooth(glide);
        now = {math::lerp(from.eye, to.eye, s), glm::slerp(from.turn, to.turn, s), math::lerp(from.fov, to.fov, s)};
        if (glide >= 1.0f) now = to;
        fresh = false;
        scene.camera.position = now.eye;
        scene.camera.rotation = now.turn;
        scene.camera.fovY = math::radians(now.fov);
    }

    void pose(float alpha, float dt) {
        const PlayerMotor& motor = walk->motor();
        PlayerPose p = wears;
        p.feet = motor.feet(alpha);
        p.velocity = tuning.motion.fluid ? motor.velocity(alpha) : motor.velocity();
        p.rising = motor.velocity().y;
        p.yaw = walk->yaw(), p.pitch = walk->pitch();
        p.state = motor.state();
        p.sprinting = motor.sprinting();
        p.gunLowered = true;
        p.has.fill(false);
        p.stride = motor.stridePhase(alpha);
        p.dip = walk->dip(alpha);
        p.side = walk->side(alpha);
        p.gun = gunLine(p.feet, 0.0f, p.yaw, p.pitch, p.side, 0);
        p.motion = tuning.motion;
        p.world = &scene.physics();
        p.cameraDistance = glm::length(now.eye - (p.feet + vec3(0.0f, 1.45f, 0.0f)));
        p.fadeDistance = tuning.camera.fadeDistance;
        you.setVisible(!visited && (!at || glide < 0.45f));
        you.pose(p, dt);
    }
};

StaitheView::StaitheView() = default;
StaitheView::~StaitheView() = default;

bool StaitheView::build(Scene& scene, const Town& town, const Tuning& tuning, const GraphicsSettings& graphics, const Dress& dress, bool home) {
    std::string error;
    std::optional<StaitheFile> file = readStaithe(assets::readText("town/staithe.json").value_or(std::string()), &error);
    if (!file) {
        SD_WARN("town/staithe.json: {}. The town has its pages only.", error);
        return false;
    }
    m = std::make_unique<Impl>(scene, town, tuning, std::move(*file));
    Renderer& r = scene.app().renderer();
    yardLook(scene);
    applyGraphics(graphics, r);
    scene.environment.probePosition = vec3(0.0f, 2.4f, 3.0f);
    m->walk = std::make_unique<StaitheWalk>(scene.world(), scene.physics(), m->file, staitheNow(town), tuning);
    if (home) m->walk->put(m->file.back, m->file.backYaw);
    m->dress = dress;
    m->putOn();
    m->weather.build(scene, m->art);
    m->weather.setDetail(graphics.effects, graphics.weather);
    m->weather.setRooms({{m->file.hall, 0.35f, 0.12f}});
    m->ask();
    if (SoundBank* bank = uiBank()) bank->prepare({"step_metal"});
    return true;
}

void StaitheView::keep(const std::function<bool(const std::string& page)>& open) {
    if (m) std::erase_if(m->file.places, [&](const StaitheFile::Place& p) { return !open(p.page); });
}

float StaitheView::dark() const { return m ? smooth(m->blink / kBlink) : 0.0f; }

void StaitheView::show(const std::string& page, const std::string& detail, float free, bool stay) {
    if (!m) return;
    m->free = free;
    const StaitheFile::Place* p = m->file.place(page, detail);
    // From the side of a board that you stand on, if it has two.
    for (const StaitheFile::Place& q : m->file.places)
        if (p && q.page == p->page && q.detail == p->detail && glm::length(q.at - m->walk->motor().feet()) < glm::length(p->at - m->walk->motor().feet())) p = &q;
    const bool turned = !m->page.empty() && m->page != page + "/" + detail;
    m->page = page + "/" + detail;
    if (!p || p == m->at) return;
    m->at = p;
    m->go();
    if (turned || !stay) m->walk->face(*p); // closing it, you stand there
}

void StaitheView::walk() {
    if (!m || !m->at) return;
    m->at = nullptr;
    m->page.clear();
    if (m->dress != m->art.dress) m->putOn();
    m->go();
}

bool StaitheView::walking() const { return m && !m->at; }
const StaitheFile::Place* StaitheView::near() const { return walking() ? m->file.reach(m->walk->motor().feet(), m->walk->yaw()) : nullptr; }
bool StaitheView::settled() const { return walking() && m->glide >= 1.0f && m->blink <= 0.0f && !m->visited; }

std::vector<Neighbour> StaitheView::neighbours() const {
    std::vector<Neighbour> list;
    if (!settled()) return list;
    const StaitheNow now = staitheNow(m->town);
    for (const Impl::Person& p : m->folk)
        if (p.here) list.push_back(neighbour(m->file, p.of, m->scene.world().get<Transform>(p.entity).position, now, m->walk->motor().feet(), m->now.eye, m->walk->yaw()));
    return list;
}

void StaitheView::hears(std::optional<size_t> person) {
    if (!m || m->talks == person) return;
    m->talks = person;
    m->talksLeft = kStops;
}

vec3 StaitheView::overHead(size_t person) const {
    const std::string& does = m->file.folk[person].does;
    const float high = does == "sit" || does == "sit_work" ? 1.45f : 1.85f;
    for (const Impl::Person& p : m->folk)
        if (p.of == person) return m->scene.world().get<Transform>(p.entity).position + vec3(0.0f, high, 0.0f);
    return m->file.folk[person].at + vec3(0.0f, high, 0.0f);
}

StaitheWalk& StaitheView::body() { return *m->walk; }
const StaitheFile& StaitheView::file() const { return m->file; }

void StaitheView::wear(PlayerPose::Pack pack, float vest, bool quietBoots, const Dress& dress) {
    if (!m) return;
    m->wears.pack = pack;
    m->wears.vest = m->wears.vestMost = vest;
    m->wears.quietBoots = quietBoots;
    m->dress = dress;
    if (walking() && m->dress != m->art.dress) m->putOn();
}

void StaitheView::grown() {
    if (!m) return;
    m->walk->change(staitheNow(m->town));
    m->ask();
}

void StaitheView::input(vec2 move, bool fast, vec2 look) {
    if (!m) return;
    m->move = walking() ? move : vec2(0.0f);
    m->fast = fast;
    if (walking()) m->walk->look(look);
}

void StaitheView::fixedUpdate(float dt) {
    if (!m) return;
    const MotorEvents ev = m->walk->step(walking() ? m->move : vec2(0.0f), m->fast, dt);
    if (!ev.footstep) return;
    if (SoundBank* bank = uiBank()) {
        const SoundSpec* s = bank->find("step_metal");
        const SoundGroup& takes = bank->group("step_metal");
        PlayParams p;
        p.volume = (s ? s->volume : 1.0f) * 0.35f * m->tuning.controls.volume;
        m->scene.app().audio().play(takes, p);
    }
}

void StaitheView::visit(size_t person, bool behind) { m->visited = {person, behind}; }

void StaitheView::approach(size_t person, float back) {
    if (!m || person >= m->file.folk.size()) return;
    const StaitheFile::Spot s = m->file.before(person, staitheNow(m->town));
    m->walk->put(s.feet - back * yawForward(s.yaw), s.yaw);
}

void StaitheView::finish(Renderer& renderer) {
    if (!m) return;
    renderer.asyncLoader().finishAll();
    m->settle();
}

void StaitheView::render(Renderer& renderer, float alpha, float dt) {
    m->settle();
    m->clock += static_cast<double>(dt);
    m->live(dt);
    m->look(alpha, dt);
    m->pose(alpha, dt);
    // A fire is never quite still.
    for (size_t i = 0; i < m->lamps.size(); ++i)
        if (m->lamps[i] != kNullEntity && m->file.lamps[i].stove) {
            const float t = static_cast<float>(m->clock);
            m->scene.world().get<PointLightComponent>(m->lamps[i]).intensity = m->file.lamps[i].power * (1.0f + 0.10f * std::sin(t * 7.3f) + 0.07f * std::sin(t * 12.1f + 1.0f));
        }
    // Out over the bow it is the weather that the next raid will have.
    m->weather.update(m->scene, SkyClock{.seconds = m->clock, .seed = static_cast<u32>(m->town.raids() + 1)}, dt);
    m->scene.Scene::render(renderer, alpha);
    drawRobotModels(m->scene.world(), renderer, alpha);
    m->weather.draw(renderer);
}

} // namespace wl
