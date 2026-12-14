// SECOND SHIFT: the scenes. See SecondShift.h for the flow and Director.h for how the house
// is rewritten between nights.
#include "SecondShift.h"
#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <thread>

using namespace sd;

namespace shift {

namespace {

Options g_options;
int g_exitCode = 0;

vec3 rgb(unsigned hex) { return color::hex(hex); }
vec4 rgba(unsigned hex, float a = 1.0f) { return color::hex(hex, a); }
constexpr float kReach = 2.2f;
constexpr vec3 kProbeLift{0.0f, 0.5f, 0.0f};

// ----- the session: where the player is up to, saved between runs ------------------------

struct Session {
    int night = 1;
    Plan plan = basePlan();
    std::vector<Telemetry> history;
    std::vector<Revision> revisions;
    bool finished = false;
};
Session g_session;

std::filesystem::path saveDir() {
    if (!g_options.saveDir.empty()) return g_options.saveDir;
    char* pref = SDL_GetPrefPath("Standard", "SecondShift");
    std::filesystem::path p = pref ? pref : "second_shift_save";
    SDL_free(pref);
    return p;
}
std::filesystem::path savePath() { return saveDir() / "progress.json"; }

void writeJson(const std::filesystem::path& path, const Json& j) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << j.dump(2);
}

void saveSession() {
    Json j;
    j["night"] = g_session.night;
    j["finished"] = g_session.finished;
    Json plan;
    toJson(g_session.plan, plan);
    j["plan"] = plan;
    Json hist = Json::array();
    for (const Telemetry& t : g_session.history) {
        Json tj;
        toJson(t, tj);
        hist.push_back(tj);
    }
    j["telemetry"] = hist;
    Json revs = Json::array();
    for (const Revision& r : g_session.revisions) {
        Json rj;
        toJson(r, rj);
        revs.push_back(rj);
    }
    j["revisions"] = revs;
    writeJson(savePath(), j);
}

void loadSession() {
    g_session = Session{};
    if (g_options.fresh) return;
    std::ifstream f(savePath(), std::ios::binary);
    if (!f) return;
    Json j = Json::parse(f, nullptr, false);
    if (j.is_discarded()) return;
    Session s;
    s.night = std::clamp(j.value("night", 1), 1, kNights);
    s.finished = j.value("finished", false);
    if (!j.contains("plan") || !fromJson(j["plan"], s.plan) || !checkInvariants(s.plan).empty()) return;
    for (const Json& t : j.value("telemetry", Json::array())) {
        Telemetry tel;
        if (fromJson(t, tel)) s.history.push_back(tel);
    }
    for (const Json& r : j.value("revisions", Json::array())) {
        Revision rev;
        rev.fromVisit = r.value("from_visit", 1);
        rev.toVisit = r.value("to_visit", 2);
        rev.planner = r.value("planner", std::string());
        rev.intent = r.value("intent", std::string());
        for (const Json& e : r.value("applied", Json::array())) {
            Edit ed;
            if (fromJson(e, ed)) rev.applied.push_back(ed);
        }
        s.revisions.push_back(rev);
    }
    g_session = std::move(s);
}

// The look of the house under the HDR renderer: dark, cold shadows, warm flames (as RELIEF).
void setupLook(Environment& env, Camera& cam) {
    cam.fovY = math::radians(70.0f);
    cam.nearPlane = 0.05f;
    cam.farPlane = 120.0f;
    env.fog = true;
    env.fogLightScattering = 0.25f;
    env.fogNoise = 0.3f;
    auto& post = env.post;
    post.exposureTarget = 0.1f;
    post.maxExposure = 1.5f;
    post.shadowTint = vec3(-0.01f, 0.0f, 0.025f);
    post.highlightTint = vec3(0.03f, 0.012f, -0.015f);
    post.filmGrain = 0.045f;
    post.vignette = 0.45f;
    post.chromaticAberration = 0.15f;
    post.bloomIntensity = 0.07f;
}

std::unique_ptr<Scene> makeHouseScene();
std::unique_ptr<Scene> makeInterludeScene();
std::unique_ptr<Scene> makeEndScene();

// ----- the designer's map (M, and in every self-test screenshot) -----------------------------

void drawMap(Overlay2D& ov, vec2 origin, float cell, const Plan& plan, bool lampFed, vec3 player, float yaw, const std::string& title) {
    const Plan shown = lampFed ? plan.afterLamp() : plan;
    std::set<std::string> reach = reachable(shown);
    auto toPx = [&](vec3 p) { return origin + vec2((p.x + 9.0f) / kCell * cell, (p.z + 15.0f) / kCell * cell); };
    float h = cell * 3.6f;
    ov.rect(origin - vec2(8.0f, 26.0f), {cell * 3.0f + 16.0f, h + 34.0f}, {0.0f, 0.0f, 0.0f, 0.72f});
    ov.text(origin - vec2(0.0f, 20.0f), title, {0.9f, 0.85f, 0.7f, 1.0f}, 1.5f);
    for (const RoomDef& r : rooms()) {
        vec3 c = roomCenter(r);
        vec2 a = toPx(c - vec3(3, 0, 3));
        vec2 size{cell, r.outdoor ? cell * 0.6f : cell};
        Mood m = plan.mood(r.id);
        vec4 fill = reach.count(r.id) ? vec4(m.color * 0.28f * std::min(m.intensity, 1.4f), 1.0f) : vec4(0.05f, 0.05f, 0.06f, 1.0f);
        ov.rect(a + vec2(1.0f), size - vec2(2.0f), fill);
        ov.text(a + vec2(4.0f, 3.0f), r.name, reach.count(r.id) ? vec4(0.85f, 0.82f, 0.75f, 0.9f) : vec4(0.4f, 0.4f, 0.42f, 0.9f), 1.0f);
    }
    // Walls: every edge; a gap where the door is open. After-the-Lamp changes are coloured.
    for (const EdgeDef& e : edges()) {
        vec3 along = e.alongX ? vec3(1, 0, 0) : vec3(0, 0, 1);
        vec2 p0 = toPx(e.mid - along * 3.0f), p1 = toPx(e.mid + along * 3.0f);
        vec2 g0 = toPx(e.mid - along * 0.6f), g1 = toPx(e.mid + along * 0.6f);
        bool open = shown.doorOpen(e.id);
        bool sealsLater = !lampFed && std::find(plan.late.seal.begin(), plan.late.seal.end(), e.id) != plan.late.seal.end();
        bool opensLater = !lampFed && std::find(plan.late.open.begin(), plan.late.open.end(), e.id) != plan.late.open.end();
        vec4 wall{0.75f, 0.72f, 0.65f, 1.0f};
        ov.line(p0, g0, wall, 3.0f);
        ov.line(g1, p1, wall, 3.0f);
        if (!open) ov.line(g0, g1, opensLater ? vec4(0.3f, 0.9f, 0.4f, 1.0f) : wall, 3.0f);
        else if (sealsLater) ov.line(g0, g1, {0.95f, 0.25f, 0.2f, 1.0f}, 3.0f);
    }
    // Outer walls.
    vec4 wall{0.75f, 0.72f, 0.65f, 1.0f};
    ov.rectOutline(toPx({-9, 0, -15}), {cell * 3.0f, cell * 3.0f}, wall, 2.0f);
    for (const Prop& p : shown.props) {
        vec2 q = toPx(spotPos(p.room, p.spot));
        bool can = p.id == "oil_can";
        vec4 c = can ? vec4(1.0f, 0.85f, 0.2f, 1.0f) : vec4(0.6f, 0.55f, 0.48f, 0.9f);
        float s = can ? 7.0f : 5.0f;
        ov.rect(q - vec2(s * 0.5f), vec2(s), c);
    }
    for (const Note& n : shown.notes) {
        vec2 q = toPx(spotPos(n.room, n.spot)) + vec2(5.0f, -8.0f);
        ov.text(q, "N", {0.95f, 0.92f, 0.8f, 1.0f}, 1.2f);
    }
    {
        vec2 q = toPx(roomCenter(*findRoom("lamp")));
        ov.rect(q - vec2(5.0f), vec2(10.0f), lampFed ? vec4(1.0f, 0.8f, 0.3f, 1.0f) : vec4(0.5f, 0.35f, 0.1f, 1.0f));
    }
    if (shown.keeper.present) {
        vec2 q = toPx(spotPos(shown.keeper.room, shown.keeper.spot));
        ov.text(q - vec2(4.0f, 6.0f), "K", {0.95f, 0.5f, 0.4f, 1.0f}, 1.6f);
    }
    if (player.z < 9.0f) {
        vec2 q = toPx(player);
        ov.rect(q - vec2(3.0f), vec2(6.0f), {0.4f, 0.8f, 1.0f, 1.0f});
        ov.line(q, q + vec2(-std::sin(yaw), -std::cos(yaw)) * 12.0f, {0.4f, 0.8f, 1.0f, 1.0f}, 1.5f);
    }
}

// ----- the house -----------------------------------------------------------------------------

class HouseScene : public Scene, public GameplayHost {
public:
    void onEnter() override {
        auto& r = app().renderer();
        m_cube = r.meshes().get("cube");
        m_sphere = r.meshes().get("sphere");
        m_night = g_session.night;
        m_plan = g_session.plan;
        m_plan.visit = m_night;
        m_tel = Telemetry{};
        m_tel.visit = m_night;
        m_rng.seed(static_cast<unsigned>(1907 + m_night));
        setupLook(environment, camera);

        BuildOptions opt;
        opt.loadModel = [this](const std::string& name) { return model(name); };
        opt.cube = m_cube;
        opt.sphere = m_sphere;
        m_house = buildHouse(world(), m_plan, opt);
        tuneModels();
        m_data = makeGameData(m_plan);
        m_play.begin(world(), tweens, m_data);

        m_player.walkSpeed = 2.4f;
        m_player.runMultiplier = 1.0f;
        m_player.pitchLimit = math::radians(80.0f);
        m_player.lookSensitivity = 0.0024f;
        m_player.captureMouse = false;
        m_player.setPosition(m_house.start);
        m_player.setYawPitch(m_house.startYaw, -0.03f);

        environment.ambient = rgb(0x1C1F26);
        environment.fogColor = rgb(0x3A3F4A);
        environment.clearColor = environment.fogColor;
        environment.fogStart = 2.0f;
        environment.fogEnd = 16.0f;
        m_env = {environment.ambient, environment.fogColor, environment.fogStart, environment.fogEnd, 1.0f};

        app().audio().playMusic(sound("mus_dusk"), 0.55f, 3.0f);
        app().audio().playAmbience(sound("amb_wind"), 0.35f, 3.0f);
        m_fade = 1.0f;
        tweens.to(m_fade, 0.0f, 2.0f);
        m_cardTimer = 5.0f;

        SD_INFO("SECOND SHIFT: night {}: {} entities, {} kit pieces", m_night, world().size(), m_house.pieces);
        if (g_options.selftest) buildSelftest();
        else {
            app().window().setRelativeMouse(true);
            m_skipLook = 2;
        }
    }

    void onExit() override {
        m_play.end();
        app().window().setRelativeMouse(false);
        if (m_walkKey) app().input().onKey(SDL_SCANCODE_W, false);
    }

    void fixedUpdate(float dt) override {
        if (m_paused) return;
        for (int i = 0; i < g_options.speed; ++i) {
            if (g_options.selftest) driveWalker();
            m_player.setMovementLocked(!canMove());
            vec3 before = m_player.feet();
            m_player.fixedUpdate(world(), app().input(), dt);
            m_moved = glm::length(m_player.feet() - before) > 1e-4f;
            m_stepDistance += glm::length(m_player.feet() - before);
            if (m_stepDistance > 0.55f) {
                m_stepDistance = 0.0f;
                std::uniform_int_distribution<int> pick(1, 4);
                std::uniform_real_distribution<float> pitch(0.9f, 1.1f);
                sfx("step_wood_" + std::to_string(pick(m_rng)), 0.3f, pitch(m_rng));
            }
        }
    }

    void update(float dtRaw) override {
        float dt = std::min(dtRaw, 0.1f);
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_ESCAPE)) setPaused(!m_paused);
        if (m_paused) {
            if (in.pressed(SDL_SCANCODE_Q)) app().quit();
            if (in.pressed(MouseButton::Left)) setPaused(false);
            return;
        }
        if (in.pressed(SDL_SCANCODE_M)) m_showMap = !m_showMap;
        if (m_skipLook > 0) --m_skipLook;
        else if (canLook()) m_player.look(in.mouseDelta());
        updateHover();
        if (in.pressed(SDL_SCANCODE_E) || in.pressed(MouseButton::Left)) {
            if (dialogueActive()) advanceDialogue();
            else if (!m_panel.empty()) m_panel.clear();
            else if (canInteract() && m_hover != kNullEntity) interact(m_hover);
        }
        m_frameBreak = false;
        for (int i = 0; i < g_options.speed && !m_frameBreak; ++i) simulate(dt);
    }

    void render(Renderer& renderer, float alpha) override {
        m_player.applyToCamera(camera, alpha);
        renderer.beginFrame(camera, environment);
        world().render(renderer, alpha);
        renderOverlay(renderer);
    }

    void renderOverlay(Renderer& r) override { drawUi(r); }

    // ----- GameplayHost -----
    void look(const std::string& text) override {
        m_lookText = text;
        m_lookTimer = 3.5f;
    }
    void say(const NpcDef& npc, const DialogueNode& node, std::function<void()> done) override {
        m_lines = node.lines;
        m_lineIndex = 0;
        m_shown = 0.0f;
        m_speaker = npc.name;
        m_speakerColor = npc.color;
        m_cps = npc.charsPerSecond;
        m_blip = npc.blip;
        m_sayDone = std::move(done);
    }
    void sound(const std::string& id, float volume, float pitch) override { sfx(id, volume, pitch); }
    void nothingHappens() override { sfx("tap", 0.5f); }
    void areaChanged(const Area* area, const EnvTarget& t) override {
        if (area) m_env = t;
    }
    bool hook(const std::string& name, const Action& a) override {
        if (name == "took") {
            for (int i = 0; i < static_cast<int>(m_state.slots().size()); ++i)
                if (m_state.slots()[static_cast<size_t>(i)] == a.text) m_state.select(i);
            if (m_tel.timeToCan < 0.0f) m_tel.timeToCan = m_tel.seconds;
            look("The can is heavier than it should be.");
            return true;
        }
        if (name == "lampFed") return lampFed(), true;
        if (name == "endVisit") return endVisit(), true;
        if (name == "turnBack") {
            m_player.setPosition({0.0f, 0.0f, kTurnBackZ - 4.0f});
            m_player.setYawPitch(0.0f, -0.03f);
            return true;
        }
        if (name == "read") {
            for (const Note& n : m_plan.notes)
                if (n.id == a.text) m_panel = n.lines;
            m_tel.notesRead.push_back(a.text);
            return true;
        }
        if (name == "talked") return ++m_tel.keeperTalks, true;
        return false;
    }

private:
    MeshRef m_cube, m_sphere;
    std::map<std::string, ModelRef> m_models;
    std::map<std::string, SoundRef> m_sounds;
    std::mt19937 m_rng;
    int m_night = 1;
    Plan m_plan;
    BuiltHouse m_house;
    GameData m_data;
    GameplaySystem m_play{*this};
    GameState& m_state = m_play.state();
    FirstPersonController m_player;
    Telemetry m_tel;
    EnvTarget m_env;
    Entity m_hover = kNullEntity;
    float m_time = 0.0f, m_fade = 0.0f, m_cardTimer = 0.0f, m_lookTimer = 0.0f, m_stepDistance = 0.0f;
    std::string m_lookText;
    std::vector<std::string> m_lines, m_panel;
    size_t m_lineIndex = 0;
    float m_shown = 0.0f, m_cps = 40.0f, m_lineTime = 0.0f;
    std::string m_speaker, m_blip;
    vec3 m_speakerColor{1.0f};
    std::function<void()> m_sayDone;
    bool m_paused = false, m_showMap = false, m_moved = false, m_lampFed = false, m_ending = false, m_frameBreak = false;
    int m_skipLook = 0;

    ModelRef model(const std::string& name) {
        auto it = m_models.find(name);
        if (it != m_models.end()) return it->second;
        ModelRef m = app().renderer().loadModel("models/" + name + ".glb");
        if (!m) SD_WARN("SECOND SHIFT: model '{}' missing", name);
        m_models[name] = m;
        return m;
    }
    SoundRef sound(const std::string& id) {
        auto it = m_sounds.find(id);
        if (it != m_sounds.end()) return it->second;
        SoundRef s = app().audio().load("sounds/" + id + ".wav");
        m_sounds[id] = s;
        return s;
    }
    void sfx(const std::string& id, float volume = 1.0f, float pitch = 1.0f) {
        if (SoundRef s = sound(id)) app().audio().play(s, volume, pitch);
    }
    // Walls and floors are thousands of triangles a piece: they cast no shadows (casters do).
    void tuneModels() {
        static const char* const kNoShadow[] = {"wall_plank", "wall_plaster", "floor_boards", "ceiling_boards", "post_lamp", "door_frame"};
        for (const char* n : kNoShadow)
            if (ModelRef m = model(n))
                for (ModelPart& part : m->parts) part.material.castShadows = false;
    }

    bool dialogueActive() const { return m_lineIndex < m_lines.size(); }
    bool uiOpen() const { return dialogueActive() || !m_panel.empty(); }
    bool canMove() const { return !uiOpen() && !m_paused && !m_ending; }
    bool canLook() const { return !uiOpen() && !m_ending; }
    bool canInteract() const { return !uiOpen() && !m_ending; }

    void setPaused(bool p) {
        m_paused = p;
        app().window().setRelativeMouse(!p && !g_options.selftest);
        if (!p) m_skipLook = 2;
    }

    void advanceDialogue() {
        if (m_shown < static_cast<float>(m_lines[m_lineIndex].size())) {
            m_shown = 1e6f;
            return;
        }
        ++m_lineIndex;
        m_shown = 0.0f;
        m_lineTime = 0.0f;
        if (!dialogueActive()) {
            m_lines.clear();
            m_lineIndex = 0;
            if (m_sayDone) {
                auto fn = std::move(m_sayDone);
                m_sayDone = nullptr;
                fn();
            }
        }
    }

    void interact(Entity e) {
        if (const Name* n = world().tryGet<Name>(e)) m_tel.touched(n->value);
        m_play.interact(e);
    }

    void updateHover() {
        m_hover = kNullEntity;
        if (m_ending) return;
        RayHit hit = m_player.probe(world(), InteractionProbe{kReach, kLayerInteractable, kLayerWall});
        if (hit) m_hover = m_play.clickable(hit.entity);
    }
    std::string hoverName() {
        const Name* n = m_hover != kNullEntity ? world().tryGet<Name>(m_hover) : nullptr;
        return n ? n->value : std::string();
    }

    void simulate(float dt) {
        m_time += dt;
        m_lookTimer = std::max(0.0f, m_lookTimer - dt);
        m_cardTimer = std::max(0.0f, m_cardTimer - dt);
        tweens.update(dt);
        if (g_options.selftest) runSelftest(dt);
        if (dialogueActive()) {
            m_lineTime += dt;
            int before = static_cast<int>(m_shown);
            const std::string& line = m_lines[m_lineIndex];
            m_shown = std::min(static_cast<float>(line.size()), m_shown + dt * m_cps);
            for (int c = before + 1; c <= static_cast<int>(m_shown); ++c)
                if (c % 3 == 0 && line[static_cast<size_t>(c - 1)] != ' ') sfx(m_blip, 0.2f);
        }
        m_play.update(dt, m_player.feet() + kProbeLift);
        // The room's mood, eased in.
        float k = 1.0f - std::exp(-3.0f * dt);
        environment.ambient = glm::mix(environment.ambient, m_env.ambient, k);
        environment.fogColor = glm::mix(environment.fogColor, m_env.fogColor, k);
        environment.clearColor = environment.fogColor;
        environment.fogStart = math::lerp(environment.fogStart, m_env.fogStart, k);
        environment.fogEnd = math::lerp(environment.fogEnd, m_env.fogEnd, k);
        if (!m_ending) {
            vec3 kp = spotPos(m_plan.keeper.room, m_plan.keeper.spot);
            bool near = m_plan.keeper.present && glm::length(kp - m_player.feet()) < 3.0f;
            m_tel.tick(dt, roomAt(m_player.feet()), hoverName(), m_moved, near, uiOpen());
        }
    }

    // The Lamp takes the oil: it comes up, and behind you the house changes.
    void lampFed() {
        m_lampFed = true;
        if (m_tel.timeToLamp < 0.0f) m_tel.timeToLamp = m_tel.seconds;
        if (auto* f = world().tryGet<LightFlicker>(m_house.lampLight)) {
            tweens.to(f->base, 3.0f, 2.5f);
            tweens.to(f->flicker, 0.08f, 2.5f);
        }
        if (auto* mr = world().tryGet<MeshRenderer>(m_house.lampSphere)) {
            mr->material.emissive = rgb(0xFFD070) * 1.2f;
            mr->material.emissiveIntensity = 6.0f;
        }
        app().audio().playMusic(sound("mus_lit"), 0.5f, 3.0f);
        look("It drinks. You can hear it drink.");
        if (m_plan.late.empty()) return;
        // Out of sight, the plan's after-the-Lamp changes.
        tweens.after(1.2f, [this] {
            for (const std::string& e : m_plan.late.seal) setDoor(world(), m_house, e, false);
            for (const std::string& e : m_plan.late.open) setDoor(world(), m_house, e, true);
            if (m_plan.late.moveKeeper) placeKeeper(world(), m_house, m_plan.afterLamp().keeper);
            sfx("bolt", 0.5f, 0.8f);
            sfx("door_slam", 0.25f, 0.7f);
            if (g_options.selftest) m_nav.build(world());
        });
    }

    void endVisit() {
        if (m_ending) return;
        m_ending = true;
        tweens.to(m_fade, 1.0f, 1.5f);
        app().audio().fadeMusicTo(0.0f, 1.5f);
        tweens.after(1.6f, [this] {
            g_session.history.push_back(m_tel);
            Json t;
            toJson(m_tel, t);
            writeJson(saveDir() / ("telemetry_night" + std::to_string(m_night) + ".json"), t);
            SD_INFO("SECOND SHIFT: night {} done\n{}", m_night, m_tel.summary());
            if (m_night >= kNights) {
                g_session.finished = true;
                saveSession();
                app().setScene(makeEndScene());
            } else {
                saveSession();
                app().setScene(makeInterludeScene());
            }
        });
    }

    // ----- UI --------------------------------------------------------------------------------

    void drawUi(Renderer& r) {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);
        float ui = std::max(1.0f, h / 720.0f);
        bool open = uiOpen();
        if (!open && !m_paused && !m_ending) {
            vec2 c{w * 0.5f, h * 0.5f};
            if (m_hover != kNullEntity) {
                ov.rectOutline(c - vec2(5.0f * ui), vec2(10.0f * ui), {1, 1, 1, 0.6f}, 1.5f * ui);
                std::string prompt = m_play.prompt(m_hover);
                if (!prompt.empty())
                    ov.textCentered(c + vec2(0, 22.0f * ui), prompt, TextStyle{{1, 1, 1, 0.55f}, 1.6f * ui, TextAlign::Center});
            } else {
                ov.rect(c - vec2(1.5f * ui), vec2(3.0f * ui), {1, 1, 1, 0.35f});
            }
        }
        // What you carry.
        if (const ItemDef* d = m_data.findItem(m_state.selectedItem()); d && !open)
            ov.textCentered({w * 0.5f, h - 40.0f * ui}, d->name, TextStyle{{0.9f, 0.88f, 0.8f, 0.7f}, 1.8f * ui, TextAlign::Center});
        if (m_lookTimer > 0.0f && !open) {
            float a = math::saturate(m_lookTimer / 0.8f);
            TextStyle style{{0.85f, 0.83f, 0.78f, 0.9f * a}, 2.2f * ui, TextAlign::Center};
            style.shadowColor = {0, 0, 0, 0.7f * a};
            ov.textBlock({w * 0.5f, h * 0.68f}, m_lookText, w * 0.6f, style);
        }
        if (dialogueActive()) {
            float bw = std::min(w * 0.7f, 900.0f * ui), bh = 130.0f * ui;
            vec2 p{w * 0.5f - bw * 0.5f, h - bh - 30.0f * ui};
            ov.rect(p, {bw, bh}, {0.02f, 0.02f, 0.03f, 0.82f});
            ov.rectOutline(p, {bw, bh}, vec4(m_speakerColor, 0.35f), 1.0f);
            ov.text(p + vec2(18.0f * ui, 14.0f * ui), m_speaker, vec4(m_speakerColor, 1.0f), 2.2f * ui);
            TextStyle style{{0.92f, 0.9f, 0.86f, 1.0f}, 2.4f * ui};
            ov.textBlock({p.x + 18.0f * ui, p.y + 44.0f * ui}, m_lines[m_lineIndex], bw - 36.0f * ui, style, static_cast<size_t>(m_shown));
        }
        if (!m_panel.empty()) {
            float pw = std::min(w * 0.5f, 560.0f * ui), scale = 2.2f * ui, lh = 26.0f * ui;
            float ph = static_cast<float>(m_panel.size()) * lh + 60.0f * ui;
            vec2 p{w * 0.5f - pw * 0.5f, h * 0.5f - ph * 0.5f};
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.45f});
            ov.rect(p, {pw, ph}, rgba(0xD8D0B8, 0.97f));
            ov.rectOutline(p + vec2(6.0f * ui), {pw - 12.0f * ui, ph - 12.0f * ui}, rgba(0x8A7A5A, 0.6f), 1.0f);
            float y = p.y + 30.0f * ui;
            for (const std::string& l : m_panel) {
                vec2 ts = ov.measureText(l, scale);
                ov.text({w * 0.5f - ts.x * 0.5f, y}, l, rgba(0x2A2018), scale);
                y += lh;
            }
        }
        if (m_cardTimer > 0.0f) {
            float a = m_cardTimer > 3.5f ? (5.0f - m_cardTimer) / 1.5f : math::saturate(m_cardTimer / 1.5f);
            ov.textCentered({w * 0.5f, h * 0.3f}, "NIGHT " + std::to_string(m_night), TextStyle{{0.85f, 0.8f, 0.7f, 0.9f * a}, 5.0f * ui, TextAlign::Center});
            ov.textCentered({w * 0.5f, h * 0.3f + 50.0f * ui}, "Fill the Lamp. Then go home.",
                            TextStyle{{0.75f, 0.72f, 0.65f, 0.8f * a}, 2.0f * ui, TextAlign::Center});
        }
        if (m_showMap || g_options.selftest)
            drawMap(ov, {w - 3.0f * 70.0f * ui - 20.0f * ui, 40.0f * ui}, 70.0f * ui, m_plan, m_lampFed, m_player.feet(), m_player.yaw(),
                    "NIGHT " + std::to_string(m_night) + (m_lampFed ? " (Lamp fed)" : ""));
        if (m_fade > 0.0f) ov.fullscreenFade({0, 0, 0, m_fade});
        if (m_paused) {
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.6f});
            ov.textCentered({w * 0.5f, h * 0.35f}, "PAUSED", TextStyle{{1, 1, 1, 0.85f}, 5.0f * ui, TextAlign::Center});
            ov.textCentered({w * 0.5f, h * 0.5f}, "Click or Esc to resume    Q to quit\nWASD walk   Mouse look   E / click use   M the house's plan",
                            TextStyle{{1, 1, 1, 0.75f}, 2.0f * ui, TextAlign::Center});
        }
    }

    // ----- the self test: personas that play each night with the real controller ------------------

    struct Step {
        float wait;
        std::string name;
        std::function<void()> fn;
        std::function<bool()> until;
        float timeout;
    };
    std::vector<Step> m_test;
    size_t m_testIndex = 0;
    float m_stepTime = 0.0f;
    bool m_stepStarted = false, m_testFailed = false, m_walkKey = false;
    std::vector<vec3> m_walkPath;
    NavGrid m_nav;

    void fail(const std::string& what) {
        SD_ERROR("selftest FAILED: night {}: {}", m_night, what);
        m_testFailed = true;
        g_exitCode = 1;
        app().renderer().requestCapture("second_shift_n" + std::to_string(m_night) + "_FAILED.png");
        app().quit();
    }
    void T(float wait, std::string name, std::function<void()> fn, std::function<bool()> until = nullptr, float timeout = 60.0f) {
        m_test.push_back({wait, std::move(name), std::move(fn), std::move(until), timeout});
    }
    void tWait(float s) { T(s, "wait", nullptr); }
    vec3 posOf(const std::string& id) {
        Entity e = m_play.findEntity(id);
        return e == kNullEntity ? vec3(0.0f) : vec3(world().worldMatrix(e)[3]);
    }
    void tGo(std::function<vec3()> target, float reach, const std::string& name) {
        T(0.1f, "walk to " + name,
          [this, target, reach, name] {
              if (!m_nav.route(m_player.feet(), target(), reach, m_walkPath)) fail("no route to " + name);
          },
          [this] { return m_walkPath.empty() && glm::length(m_player.velocity()) < 0.2f; }, 90.0f);
    }
    void tGoRoom(const std::string& room, vec3 offset = vec3(0.0f)) {
        tGo([room, offset] { return roomCenter(*findRoom(room)) + offset; }, 0.6f, room);
    }
    void tLookAt(std::function<vec3()> p) {
        T(0.1f, "look", [this, p] { m_player.lookAt(p()); });
    }
    void tUse(const std::string& id, float reach) {
        tGo([this, id] { return posOf(id); }, reach, id);
        T(0.3f, "use " + id, [this, id] {
            Entity e = m_play.findEntity(id);
            if (e == kNullEntity) return fail("no " + id);
            m_player.lookAt(posOf(id));
            updateHover();
            // The cursor finds the clickable root; the name can also belong to its model child.
            if (m_hover == kNullEntity || (m_hover != e && m_hover != m_play.clickable(e) && hoverName() != id))
                return fail("cannot reach " + id + " (cursor on '" + hoverName() + "')");
            interact(m_hover);
            SD_INFO("selftest: used {}", id);
        });
        tSkip();
    }
    void tSkip() {
        T(0.6f, "read", [this] {
            while (dialogueActive()) {
                m_shown = 1e6f;
                advanceDialogue();
            }
            m_panel.clear();
        });
    }
    void tShot(const std::string& name) {
        T(0.2f, "shot " + name, [this, name] {
            app().renderer().requestCapture("second_shift_n" + std::to_string(m_night) + "_" + name + ".png");
            m_frameBreak = true;
        });
        tWait(0.05f);
    }
    // Stand still and look at something for a while: the telemetry sees a stare.
    void tStare(const std::string& id, float seconds) {
        tGo([this, id] { return posOf(id); }, 1.6f, id);
        tLookAt([this, id] { return posOf(id); });
        T(seconds, "stare at " + id, [this, id] { m_player.lookAt(posOf(id)); });
    }

    void buildSelftest() {
        m_nav.build(world());
        const Plan& p = m_plan;
        tWait(5.5f); // the night card
        tShot("porch");
        tGoRoom("hall", {0.0f, 0.0f, 1.6f});
        tLookAt([] { return roomCenter(*findRoom("hall")) + vec3(0, 1.4f, -3.0f); });
        tShot("hall");
        if (m_night == 1) {
            // The first night's player: stares at the clock, lingers in the kitchen, never speaks to the keeper.
            tStare("hall_clock", 8.0f);
            tGoRoom("kitchen", {0.8f, 0.0f, 1.4f});
            tLookAt([] { return roomCenter(*findRoom("kitchen")) + vec3(-2.0f, 1.0f, -1.0f); });
            T(25.0f, "linger in the kitchen", nullptr);
            tShot("kitchen");
        } else {
            for (const Note& n : p.notes) {
                tUse(n.id, 1.0f);
                tShot("note"); // (the reading panel closes in tUse; the shot is of where it lay)
                break;
            }
            if (p.keeper.present) {
                tUse(kKeeperId, 1.6f);
                tLookAt([this] { return spotPos(m_plan.keeper.room, m_plan.keeper.spot) + vec3(0, 1.5f, 0); });
                tShot("keeper");
            }
        }
        const Prop* can = p.findProp("oil_can");
        tGo([this] { return posOf("oil_can"); }, 1.4f, "the oil can");
        tLookAt([this] { return posOf("oil_can"); });
        tShot("oil_can_" + (can ? can->room : std::string("?")));
        tUse("oil_can", 0.9f);
        if (m_night >= 2) T(12.0f, "linger where the oil was", nullptr);
        tGoRoom("lamp", {0.0f, 0.0f, 2.2f});
        tLookAt([] { return roomCenter(*findRoom("lamp")) + vec3(0, 1.6f, 0); });
        tShot("lamp_unfed");
        tUse(kLampId, 1.5f);
        T(3.0f, "the Lamp comes up", nullptr);
        tShot("lamp_fed");
        // Turn round: what happened behind you.
        T(0.1f, "look back", [this] {
            std::string edge = !m_plan.late.seal.empty() ? m_plan.late.seal.front() : "lamp-passage";
            m_player.lookAt(findEdge(edge)->mid + vec3(0, 1.2f, 0));
        });
        tShot("behind");
        tGo([] { return vec3(0.0f, 0.0f, kExitZ + 3.0f); }, 0.6f, "the causeway");
        T(0.1f, "end", nullptr, [this] { return m_ending; }, 20.0f);
    }

    void driveWalker() {
        Input& in = app().input();
        bool walk = false;
        while (!m_walkPath.empty()) {
            vec3 d = m_walkPath.front() - m_player.feet();
            d.y = 0.0f;
            if (glm::length(d) < (m_walkPath.size() == 1 ? 0.15f : 0.3f)) {
                m_walkPath.erase(m_walkPath.begin());
                continue;
            }
            m_player.setYawPitch(std::atan2(-d.x, -d.z), -0.05f);
            walk = true;
            break;
        }
        if (walk != m_walkKey || walk != in.held(SDL_SCANCODE_W)) {
            in.onKey(SDL_SCANCODE_W, walk);
            m_walkKey = walk;
        }
    }

    void runSelftest(float dt) {
        if (m_testFailed || m_testIndex >= m_test.size()) return;
        Step& s = m_test[m_testIndex];
        m_stepTime += dt;
        if (!m_stepStarted) {
            if (m_stepTime < s.wait) return;
            m_stepStarted = true;
            m_stepTime = 0.0f;
            if (s.fn) s.fn();
            if (m_testFailed) return;
        }
        if (s.until && !s.until()) {
            if (m_stepTime > s.timeout) fail("timed out: " + s.name);
            return;
        }
        ++m_testIndex;
        m_stepStarted = false;
        m_stepTime = 0.0f;
    }
};

// ----- between nights: the director at work ------------------------------------------------------

class InterludeScene : public Scene {
public:
    ~InterludeScene() override {
        if (m_thread.joinable()) m_thread.join();
    }

    void onEnter() override {
        environment.clearColor = vec3(0.0f);
        environment.fog = false;
        app().window().setRelativeMouse(false);
        app().audio().playAmbience(app().audio().load("sounds/amb_wind.wav"), 0.25f, 2.0f);
        m_showLog = g_options.selftest;
        Plan plan = g_session.plan;
        std::vector<Telemetry> history = g_session.history;
        std::vector<Revision> previous = g_session.revisions;
        DirectorOptions opt;
        opt.useClaude = !g_options.offline;
        opt.workDir = (saveDir() / "director").string();
        opt.progress = [this](const std::string& s) {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_status.push_back(s);
        };
        m_thread = std::thread([this, plan, history, previous, opt] {
            Revision r = revise(plan, history, previous, opt);
            std::lock_guard<std::mutex> lock(m_mutex);
            m_result = std::move(r);
            m_done = true;
        });
    }

    void update(float dt) override {
        m_t += std::min(dt, 0.1f);
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_TAB)) m_showLog = !m_showLog;
        bool done;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            done = m_done;
        }
        if (done && !m_applied) {
            m_thread.join();
            m_applied = true;
            m_doneAt = m_t;
            const Revision& r = m_result;
            SD_INFO("SECOND SHIFT director:\n{}", describe(r));
            Json j;
            toJson(r, j);
            writeJson(saveDir() / ("revision_night" + std::to_string(r.toVisit) + ".json"), j);
            if (!r.botOk) {
                SD_ERROR("SECOND SHIFT: the bots could not finish night {}; keeping the old house", r.toVisit);
                if (g_options.selftest) {
                    SD_ERROR("selftest FAILED: the bots could not finish the revised house");
                    g_exitCode = 1;
                }
            }
            g_session.revisions.push_back(r);
            g_session.plan = r.botOk ? r.plan : g_session.plan;
            g_session.plan.visit = r.toVisit;
            g_session.night = r.toVisit;
            saveSession();
        }
        if (m_applied && g_options.selftest) {
            if (!m_shot && m_t > m_doneAt + 0.5f) {
                app().renderer().requestCapture("second_shift_interlude_" + std::to_string(g_session.night) + ".png");
                m_shot = true;
            } else if (m_shot && m_t > m_doneAt + 1.0f) {
                app().setScene(makeHouseScene());
            }
            return;
        }
        if (m_applied && (in.pressed(SDL_SCANCODE_E) || in.pressed(MouseButton::Left) || in.pressed(SDL_SCANCODE_RETURN)))
            app().setScene(makeHouseScene());
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);
        float ui = std::max(1.0f, h / 720.0f);
        std::lock_guard<std::mutex> lock(m_mutex);
        int next = g_session.night + (m_applied ? 0 : 1);
        ov.textCentered({w * 0.5f, h * 0.16f}, "NIGHT " + std::to_string(next), TextStyle{{0.85f, 0.8f, 0.7f, 0.95f}, 5.0f * ui, TextAlign::Center});
        std::string sub = m_applied ? "The house has been revised." : "The house is rearranging itself" + std::string(static_cast<size_t>(m_t * 2.0f) % 4, '.');
        ov.textCentered({w * 0.5f, h * 0.16f + 48.0f * ui}, sub, TextStyle{{0.7f, 0.68f, 0.6f, 0.9f}, 2.2f * ui, TextAlign::Center});
        if (!m_showLog) {
            if (m_applied)
                ov.textCentered({w * 0.5f, h * 0.85f}, "E to go back      Tab: the director's notes",
                                TextStyle{{1, 1, 1, 0.4f}, 1.8f * ui, TextAlign::Center});
            return;
        }
        // The designer's view: what the director did and why, what it was refused, what the bots found.
        float cell = 52.0f * ui, mapX = w - 3.0f * cell - 40.0f * ui;
        float x = w * 0.05f, y = h * 0.25f, width = mapX - x - 30.0f * ui;
        TextStyle body{{0.8f, 0.78f, 0.72f, 0.95f}, 1.3f * ui};
        if (!m_applied) {
            for (const std::string& s : m_status) {
                ov.text({x, y}, "- " + s, body.color, body.scale);
                y += 18.0f * ui;
            }
            return;
        }
        const Revision& rev = m_result;
        auto line = [&](const std::string& s, vec4 c, float indent = 0.0f) {
            TextStyle st = body;
            st.color = c;
            vec2 sz = ov.textBlock({x + indent, y}, s, width - indent, st);
            y += sz.y + 3.0f * ui;
        };
        line("Director: " + rev.planner + (rev.plannerNote.empty() ? "" : "  (" + rev.plannerNote + ")"), {0.95f, 0.85f, 0.6f, 1.0f});
        line("Intent: " + rev.intent, {0.85f, 0.82f, 0.75f, 1.0f});
        y += 6.0f * ui;
        for (const Edit& e : rev.applied) {
            line("+ " + describe(e), {0.6f, 0.9f, 0.6f, 1.0f});
            line(e.why, {0.7f, 0.68f, 0.62f, 0.9f}, 18.0f * ui);
        }
        for (const auto& [e, why] : rev.refused) {
            line("x " + describe(e), {0.95f, 0.5f, 0.45f, 1.0f});
            line("refused: " + why, {0.75f, 0.55f, 0.5f, 0.9f}, 18.0f * ui);
        }
        char buf[96];
        std::snprintf(buf, sizeof buf, "Bots: %s (%d run%s, %.1f s)", rev.botOk ? "finished the shift" : "could NOT finish", rev.botRuns,
                      rev.botRuns == 1 ? "" : "s", rev.seconds);
        line(buf, rev.botOk ? vec4(0.6f, 0.85f, 1.0f, 1.0f) : vec4(1.0f, 0.4f, 0.4f, 1.0f));
        drawMap(ov, {mapX, h * 0.27f}, cell, rev.plan, false, vec3(0, 0, 99), 0.0f,
                "NIGHT " + std::to_string(rev.toVisit));
    }

private:
    std::thread m_thread;
    std::mutex m_mutex;
    std::vector<std::string> m_status;
    Revision m_result;
    bool m_done = false, m_applied = false, m_showLog = false, m_shot = false;
    float m_t = 0.0f, m_doneAt = 0.0f;
};

// ----- title and end ------------------------------------------------------------------------------

class CardScene : public Scene {
public:
    CardScene(bool ending) : m_ending(ending) {}
    void onEnter() override {
        environment.clearColor = vec3(0.0f);
        environment.fog = false;
        app().window().setRelativeMouse(false);
        if (!m_ending) {
            loadSession();
            if (g_session.finished) g_session = Session{};
            app().audio().playMusic(app().audio().load("sounds/mus_dusk.wav"), 0.6f, 3.0f);
        } else {
            app().audio().playMusic(app().audio().load("sounds/mus_dawn.wav"), 0.6f, 3.0f);
        }
    }
    void update(float dt) override {
        m_t += std::min(dt, 0.1f);
        Input& in = app().input();
        if (g_options.selftest) {
            if (m_ending) {
                if (!m_shot && m_t > 2.0f) app().renderer().requestCapture("second_shift_end.png"), m_shot = true;
                else if (m_shot && m_t > 2.5f) finishSelftest();
            } else {
                g_session = Session{};
                app().setScene(makeHouseScene());
            }
            return;
        }
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
        if (!m_ending && in.pressed(SDL_SCANCODE_N)) {
            g_session = Session{};
            saveSession();
            app().setScene(makeHouseScene());
            return;
        }
        if (m_t > 1.0f && (in.pressed(SDL_SCANCODE_E) || in.pressed(MouseButton::Left) || in.pressed(SDL_SCANCODE_RETURN))) {
            if (m_ending) app().setScene(makeTitleScene());
            else app().setScene(makeHouseScene());
        }
    }
    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);
        float ui = std::max(1.0f, h / 720.0f);
        float a = math::saturate(m_t / 1.5f);
        if (m_ending) {
            ov.textCentered({w * 0.5f, h * 0.4f}, "You fed the Lamp three nights running.", TextStyle{{0.85f, 0.83f, 0.78f, a}, 2.6f * ui, TextAlign::Center});
            ov.textCentered({w * 0.5f, h * 0.48f}, "The house knows the way you walk now.", TextStyle{{0.85f, 0.83f, 0.78f, a}, 2.6f * ui, TextAlign::Center});
            ov.textCentered({w * 0.5f, h * 0.6f}, "SECOND SHIFT", TextStyle{{0.85f, 0.8f, 0.7f, a}, 6.0f * ui, TextAlign::Center});
            return;
        }
        ov.textCentered({w * 0.5f, h * 0.36f}, "SECOND SHIFT", TextStyle{{0.85f, 0.8f, 0.7f, a}, 7.0f * ui, TextAlign::Center});
        ov.textCentered({w * 0.5f, h * 0.48f}, "Night " + std::to_string(g_session.night) + " of " + std::to_string(kNights),
                        TextStyle{{0.75f, 0.72f, 0.65f, a}, 2.4f * ui, TextAlign::Center});
        std::string who = g_options.offline ? "The house is rewritten by rules (offline)."
                          : std::getenv("ANTHROPIC_API_KEY") ? "The house is rewritten by Claude."
                                                              : "No ANTHROPIC_API_KEY: the house is rewritten by rules.";
        ov.textCentered({w * 0.5f, h * 0.56f}, who, TextStyle{{0.6f, 0.58f, 0.52f, a}, 1.8f * ui, TextAlign::Center});
        ov.textCentered({w * 0.5f, h * 0.8f}, "E to begin     N new game     Esc quit", TextStyle{{1, 1, 1, 0.4f * a}, 1.8f * ui, TextAlign::Center});
    }

private:
    bool m_ending;
    float m_t = 0.0f;
    bool m_shot = false;

    void finishSelftest() {
        Json j = Json::array();
        for (const Revision& r : g_session.revisions) {
            Json rj;
            toJson(r, rj);
            j.push_back(rj);
        }
        writeJson(std::filesystem::current_path() / "second_shift_selftest.json", j);
        bool ok = g_exitCode == 0 && static_cast<int>(g_session.history.size()) == kNights;
        if (ok) SD_INFO("selftest PASSED: {} nights, {} revisions", g_session.history.size(), g_session.revisions.size());
        else {
            SD_ERROR("selftest FAILED: {} of {} nights finished", g_session.history.size(), kNights);
            g_exitCode = 1;
        }
        app().quit();
    }
};

std::unique_ptr<Scene> makeHouseScene() { return std::make_unique<HouseScene>(); }
std::unique_ptr<Scene> makeInterludeScene() { return std::make_unique<InterludeScene>(); }
std::unique_ptr<Scene> makeEndScene() { return std::make_unique<CardScene>(true); }

} // namespace

Options& options() { return g_options; }
int exitCode() { return g_exitCode; }

int runReviseTool() {
    loadSession();
    if (g_session.history.empty()) {
        std::fprintf(stderr, "No night has been played yet (save: %s).\n", savePath().string().c_str());
        return 1;
    }
    DirectorOptions opt;
    opt.useClaude = !g_options.offline;
    opt.workDir = (saveDir() / "director").string();
    opt.progress = [](const std::string& s) { std::fprintf(stderr, "director: %s\n", s.c_str()); };
    Plan plan = g_session.plan;
    plan.visit = static_cast<int>(g_session.history.size());
    Revision r = revise(plan, g_session.history, g_session.revisions, opt);
    std::printf("%s", describe(r).c_str());
    Json j;
    toJson(r, j);
    writeJson(saveDir() / "revision_preview.json", j);
    return r.botOk ? 0 : 1;
}

std::unique_ptr<Scene> makeTitleScene() {
    if (g_options.selftest && g_options.saveDir.empty()) g_options.saveDir = (std::filesystem::current_path() / "second_shift_selftest").string();
    return std::make_unique<CardScene>(false);
}

} // namespace shift
