// Lantern Drift: the first demo game for the Standard engine.
//
// You are a lantern spirit drifting through a dark cave. Your light slowly
// fades. Collect sparks to refuel it, avoid the moths that are drawn to your
// glow and drain it, and reach the exit gate before the light goes out.
//
// Engine features used: fixed-step gameplay with interpolated rendering,
// keyboard input, instanced meshes, point lights, fog, transparency, audio, the ECS
// world with custom components, sphere/AABB contacts with wall sliding, scene
// switching, the 2D overlay for HUD and menus, and asset loading.
#include <Standard.h>
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace sd;

namespace {

// ---------------------------------------------------------------------------
// Tuning
// ---------------------------------------------------------------------------

constexpr float kCell = 2.0f;        // world units per level cell
constexpr float kWallHeight = 1.5f;

constexpr float kPlayerRadius = 0.45f;
constexpr float kPlayerSpeed = 5.5f;
constexpr float kPlayerAccel = 7.0f;  // how quickly the drift reaches full speed
constexpr float kPlayerHeight = 0.9f;

constexpr float kLightMax = 100.0f;
constexpr float kLightStart = 80.0f;
constexpr float kLightDrain = 2.4f;   // per second
constexpr float kSparkFuel = 11.0f;
constexpr float kMothDrain = 16.0f;
constexpr float kHurtCooldown = 1.1f;

constexpr float kSparkRadius = 0.3f;
constexpr float kMothRadius = 0.38f;
constexpr float kMothWanderSpeed = 1.4f;
constexpr float kMothChaseSpeed = 2.7f;
constexpr float kExitRadius = 1.3f;
constexpr int kSparksToOpenGate = 16; // the gate stays sealed until this many sparks are gathered

constexpr float kEndDelay = 1.6f;     // seconds of fade before the result screen
constexpr int kMaxSparkLights = 10;   // nearest sparks that cast light (engine limit is 16 total)

const vec3 kLanternColor = color::hex(0xffb867);
const vec3 kSparkColor = color::hex(0xfff2b8);
const vec3 kGateColor = color::hex(0x5fe3ff);

// ---------------------------------------------------------------------------
// Level
// ---------------------------------------------------------------------------

struct Level {
    int width = 0;
    int height = 0;
    std::vector<std::string> rows;
    vec3 playerStart{0.0f};
    vec3 exit{0.0f};
    std::vector<vec3> sparks;
    std::vector<vec3> moths;

    static vec3 cellCenter(int x, int z) { return {(x + 0.5f) * kCell, 0.0f, (z + 0.5f) * kCell}; }

    bool solid(int x, int z) const {
        if (x < 0 || z < 0 || x >= width || z >= height) return true;
        return rows[z][x] == '#';
    }
    AABB cellBox(int x, int z) const {
        return {{x * kCell, 0.0f, z * kCell}, {(x + 1) * kCell, kWallHeight, (z + 1) * kCell}};
    }
    vec3 size() const { return {width * kCell, 0.0f, height * kCell}; }
};

// Text grid, one character per cell. Lines starting with "# " are comments.
std::optional<Level> parseLevel(const std::string& text) {
    Level level;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.rfind("# ", 0) == 0) continue;
        level.rows.push_back(line);
    }
    if (level.rows.empty()) return std::nullopt;
    level.height = static_cast<int>(level.rows.size());
    for (const auto& r : level.rows) level.width = std::max(level.width, static_cast<int>(r.size()));
    for (auto& r : level.rows) r.resize(level.width, '#');

    bool hasPlayer = false, hasExit = false;
    for (int z = 0; z < level.height; ++z) {
        for (int x = 0; x < level.width; ++x) {
            char c = level.rows[z][x];
            vec3 p = Level::cellCenter(x, z);
            switch (c) {
            case 'P': level.playerStart = p; hasPlayer = true; break;
            case 'E': level.exit = p; hasExit = true; break;
            case '*': level.sparks.push_back(p); break;
            case 'M': level.moths.push_back(p); break;
            default: break;
            }
        }
    }
    if (!hasPlayer || !hasExit) return std::nullopt;
    return level;
}

// Push a sphere (moving on the ground plane) out of nearby wall cells and
// remove the part of its velocity that points into them. Returns true if it
// touched a wall.
bool collideWithWalls(const Level& level, vec3& position, vec3& velocity, float radius) {
    bool hit = false;
    for (int iteration = 0; iteration < 3; ++iteration) {
        bool any = false;
        int cx = static_cast<int>(std::floor(position.x / kCell));
        int cz = static_cast<int>(std::floor(position.z / kCell));
        Sphere s{{position.x, kWallHeight * 0.5f, position.z}, radius};
        for (int z = cz - 1; z <= cz + 1; ++z) {
            for (int x = cx - 1; x <= cx + 1; ++x) {
                if (!level.solid(x, z)) continue;
                auto c = geom::contact(s, level.cellBox(x, z));
                if (!c) continue;
                vec3 n{c->normal.x, 0.0f, c->normal.z};
                float len = glm::length(n);
                if (len < 1e-5f) continue;
                n /= len;
                position += n * c->depth;
                s.center = {position.x, kWallHeight * 0.5f, position.z};
                velocity = geom::slide(velocity, n);
                any = hit = true;
            }
        }
        if (!any) break;
    }
    return hit;
}

float distanceXZ(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }

// ---------------------------------------------------------------------------
// Components (game-specific)
// ---------------------------------------------------------------------------

struct Spark {
    vec3 base;
    float phase;
};

struct Moth {
    vec3 velocity{0.0f};
    vec3 wanderDir{1.0f, 0.0f, 0.0f};
    float wanderTimer = 0.0f;
    float stunned = 0.0f;
    float phase = 0.0f;
    Entity leftWing = kNullEntity;
    Entity rightWing = kNullEntity;
};

struct Particle {
    vec3 velocity;
    float life;
    float maxLife;
    float size;
};

struct RunResult {
    bool won = false;
    int sparks = 0;
    int totalSparks = 0;
    float seconds = 0.0f;
    float lightLeft = 0.0f;
};

struct Options {
    bool startInPlay = false; // --play skips the title screen
    bool autopilot = false;   // --autopilot plays by itself (attract mode and smoke test)
};
Options g_options;

// Sounds are loaded once from assets/sounds and shared by every scene.
struct Sfx {
    SoundRef spark, hit, win, lose, start, music;
    bool loaded = false;
};
Sfx g_sfx;

void loadSounds(Audio& audio) {
    if (g_sfx.loaded) return;
    g_sfx.spark = audio.load("sounds/spark.wav");
    g_sfx.hit = audio.load("sounds/hit.wav");
    g_sfx.win = audio.load("sounds/win.wav");
    g_sfx.lose = audio.load("sounds/lose.wav");
    g_sfx.start = audio.load("sounds/start.wav");
    g_sfx.music = audio.load("sounds/cave_loop.wav");
    g_sfx.loaded = true;
}

void ensureMusic(Audio& audio, float volume, float fade) {
    if (!audio.musicPlaying() && g_sfx.music) audio.playMusic(g_sfx.music, volume, fade);
    else audio.fadeMusicTo(volume, fade);
}

std::unique_ptr<Scene> makeTitle();
std::unique_ptr<Scene> makePlay();
std::unique_ptr<Scene> makeResult(const RunResult& result);

// ---------------------------------------------------------------------------
// Small UI helpers
// ---------------------------------------------------------------------------

void textCentered(Overlay2D& ov, float centerX, float y, const char* str, vec4 color, float scale) {
    vec2 size = ov.measureText(str, scale);
    ov.text({centerX - size.x * 0.5f, y}, str, color, scale);
}

std::string formatTime(float seconds) {
    int s = static_cast<int>(seconds);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d:%02d", s / 60, s % 60);
    return buf;
}

// ---------------------------------------------------------------------------
// Menu backdrop: a small lantern drifting among pillars, used by the title
// and result screens.
// ---------------------------------------------------------------------------

class BackdropScene : public Scene {
protected:
    void buildBackdrop(bool lit) {
        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 32, 16));
        m_floor = r.createMesh(primitives::plane(40.0f, 40.0f, 1));

        environment.clearColor = color::hex(0x040509);
        environment.ambient = color::hex(0x07080d);
        environment.fog = true;
        environment.fogColor = color::hex(0x040509);
        environment.fogStart = 8.0f;
        environment.fogEnd = 24.0f;

        World& w = world();
        Entity floor = w.create("Floor");
        w.add<MeshRenderer>(floor, m_floor, Material{color::hex(0x2a2a33, 1.0f)});

        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        for (int i = 0; i < 26; ++i) {
            float a = i * 2.39996f; // golden angle
            float rad = 3.5f + 0.55f * i;
            float h = 1.0f + 2.5f * u(rng);
            Transform t;
            t.position = {std::cos(a) * rad, h * 0.5f, std::sin(a) * rad};
            t.scale = {1.2f + u(rng), h, 1.2f + u(rng)};
            t.rotation = glm::angleAxis(u(rng) * math::kTau, math::kUp);
            Entity e = w.create(t);
            w.add<MeshRenderer>(e, m_cube, Material{vec4(glm::mix(color::hex(0x3b3a44), color::hex(0x51463c), u(rng)), 1.0f)});
        }

        m_lantern = w.create(Transform{{0, kPlayerHeight, 0}, quat(1, 0, 0, 0), vec3(0.6f)}, "Lantern");
        float glow = lit ? 1.0f : 0.15f;
        w.add<MeshRenderer>(m_lantern, m_sphere, Material{vec4(1.0f, 0.86f, 0.55f, 1.0f), kLanternColor * glow, false});
        w.add<PointLightComponent>(m_lantern, PointLightComponent{kLanternColor, lit ? 2.6f : 0.6f, lit ? 10.0f : 4.0f, {0, 0.6f, 0}});
        m_lit = lit;
    }

    void fixedUpdate(float dt) override {
        m_time += dt;
        auto& t = world().get<Transform>(m_lantern);
        float a = m_time * 0.35f;
        t.position = {std::cos(a) * 2.5f, kPlayerHeight + 0.15f * std::sin(m_time * 2.2f), std::sin(a * 1.3f) * 2.0f};
        if (!m_lit) {
            auto& light = world().get<PointLightComponent>(m_lantern);
            light.intensity = 0.5f + 0.25f * std::abs(std::sin(m_time * 7.0f) * std::sin(m_time * 3.1f));
        }
    }

    void update(float dt) override {
        m_camAngle += dt * 0.08f;
        camera.position = {std::cos(m_camAngle) * 11.0f, 6.0f, std::sin(m_camAngle) * 11.0f};
        camera.lookAt({0.0f, 0.8f, 0.0f});
    }

    MeshRef m_cube, m_sphere, m_floor;
    Entity m_lantern = kNullEntity;
    float m_time = 0.0f;
    float m_camAngle = 0.6f;
    bool m_lit = true;
};

class TitleScene : public BackdropScene {
public:
    void onEnter() override {
        buildBackdrop(true);
        app().setDebugOverlayVisible(false);
        loadSounds(app().audio());
        ensureMusic(app().audio(), 0.55f, 2.0f);
    }

    void update(float dt) override {
        BackdropScene::update(dt);
        m_clock += dt;
        Input& in = app().input();
        if (in.pressed(SDL_SCANCODE_RETURN) || in.pressed(SDL_SCANCODE_SPACE) || in.pressed(SDL_SCANCODE_KP_ENTER))
        {
            app().audio().play(g_sfx.start, 0.7f);
            app().setScene(makePlay());
        }
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float cx = size.x * 0.5f;
        float y = size.y * 0.2f;
        textCentered(ov, cx, y, "LANTERN DRIFT", vec4(kLanternColor, 1.0f), 7.0f);
        textCentered(ov, cx, y + 70.0f, "a small game for the Standard engine", {0.75f, 0.75f, 0.8f, 0.9f}, 2.0f);

        float blink = 0.55f + 0.45f * std::sin(m_clock * 3.0f);
        textCentered(ov, cx, size.y * 0.62f, "Press Enter to begin", {1.0f, 1.0f, 1.0f, blink}, 3.0f);

        const char* lines[] = {
            "Your light is fading. Gather sparks to keep it burning.",
            "Moths are drawn to your glow, and every touch dims it.",
            "Gather enough sparks to open the gate, then escape.",
            "",
            "WASD or arrows: drift     P: pause     Esc: back / quit     F3: stats",
        };
        float ly = size.y * 0.72f;
        for (const char* l : lines) {
            textCentered(ov, cx, ly, l, {0.8f, 0.8f, 0.85f, 0.85f}, 2.0f);
            ly += 22.0f;
        }
    }

private:
    float m_clock = 0.0f;
};

class ResultScene : public BackdropScene {
public:
    explicit ResultScene(RunResult result) : m_result(result) {}

    void onEnter() override { buildBackdrop(m_result.won); }

    void update(float dt) override {
        BackdropScene::update(dt);
        m_clock += dt;
        Input& in = app().input();
        if (g_options.autopilot && m_clock > 3.0f) app().setScene(makePlay());
        if (m_clock > 0.4f && (in.pressed(SDL_SCANCODE_RETURN) || in.pressed(SDL_SCANCODE_SPACE) || in.pressed(SDL_SCANCODE_KP_ENTER))) {
            app().audio().play(g_sfx.start, 0.7f);
            app().setScene(makePlay());
        }
        if (in.pressed(SDL_SCANCODE_ESCAPE)) app().setScene(makeTitle());
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float cx = size.x * 0.5f;
        float y = size.y * 0.22f;
        if (m_result.won) {
            textCentered(ov, cx, y, "YOU REACHED THE GATE", vec4(kGateColor, 1.0f), 5.0f);
        } else {
            textCentered(ov, cx, y, "THE LANTERN WENT OUT", {0.85f, 0.45f, 0.4f, 1.0f}, 5.0f);
        }

        char buf[128];
        std::snprintf(buf, sizeof(buf), "Sparks gathered  %d / %d", m_result.sparks, m_result.totalSparks);
        textCentered(ov, cx, y + 80.0f, buf, {1, 1, 1, 0.9f}, 3.0f);
        std::snprintf(buf, sizeof(buf), "Time  %s", formatTime(m_result.seconds).c_str());
        textCentered(ov, cx, y + 115.0f, buf, {1, 1, 1, 0.9f}, 3.0f);
        if (m_result.won) {
            int score = m_result.sparks * 100 + static_cast<int>(m_result.lightLeft) * 10 +
                        std::max(0, 300 - static_cast<int>(m_result.seconds)) * 5;
            std::snprintf(buf, sizeof(buf), "Score  %d", score);
            textCentered(ov, cx, y + 150.0f, buf, vec4(kLanternColor, 1.0f), 3.0f);
        }

        float blink = 0.55f + 0.45f * std::sin(m_clock * 3.0f);
        textCentered(ov, cx, size.y * 0.72f, "Enter: play again     Esc: title", {1, 1, 1, blink}, 2.5f);
    }

private:
    RunResult m_result;
    float m_clock = 0.0f;
};

// ---------------------------------------------------------------------------
// The game
// ---------------------------------------------------------------------------

class PlayScene : public Scene {
public:
    void onEnter() override {
        auto text = assets::readText("levels/cave.txt");
        std::optional<Level> level = text ? parseLevel(*text) : std::nullopt;
        if (!level) {
            SD_ERROR("Lantern Drift: could not load assets/levels/cave.txt");
            app().quit();
            return;
        }
        m_level = std::move(*level);
        m_rng.seed(std::random_device{}());
        loadSounds(app().audio());
        ensureMusic(app().audio(), 0.55f, 1.0f);

        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 24, 12));
        m_lowSphere = r.createMesh(primitives::sphere(0.5f, 10, 6));
        vec3 lvl = m_level.size();
        m_floor = r.createMesh(primitives::plane(lvl.x, lvl.z, 8));

        environment.clearColor = color::hex(0x020204);
        environment.ambient = color::hex(0x0a0b10);
        environment.fog = true;
        environment.fogColor = color::hex(0x020204);
        environment.fogStart = 15.0f;
        environment.fogEnd = 32.0f;

        buildLevel();
        spawnActors();

        camera.position = m_level.playerStart + vec3(0.0f, 13.0f, 8.5f);
        camera.lookAt(m_level.playerStart);
        camera.fovY = math::radians(55.0f);
    }

    void fixedUpdate(float dt) override {
        if (m_paused || !world().valid(m_player)) return;
        m_time += dt;

        if (m_ending) {
            m_endTimer += dt;
            auto& lantern = world().get<PointLightComponent>(m_player);
            if (!m_result.won) lantern.intensity = std::max(0.0f, lantern.intensity - dt * 2.0f);
            updateParticles(dt);
            if (m_endTimer >= kEndDelay) app().setScene(makeResult(m_result));
            return;
        }

        m_playTime += dt;
        m_hurtTimer = std::max(0.0f, m_hurtTimer - dt);

        updatePlayer(dt);
        updateSparks(dt);
        updateMoths(dt);
        updateGate(dt);
        updateParticles(dt);
        updateLantern(dt);

        if (m_light <= 0.0f) finish(false);
        else if (m_gateOpen && distanceXZ(world().get<Transform>(m_player).position, m_level.exit) < kExitRadius) finish(true);
    }

    void update(float dt) override {
        Input& in = app().input();
        m_clock += dt;
        if (in.pressed(SDL_SCANCODE_ESCAPE)) {
            app().window().setRelativeMouse(false);
            app().setScene(makeTitle());
            return;
        }
        if (in.pressed(SDL_SCANCODE_P) && !m_ending) {
            m_paused = !m_paused;
            app().audio().fadeMusicTo(m_paused ? 0.2f : 0.55f, 0.3f);
        }
        if (in.pressed(SDL_SCANCODE_F1)) {
            m_freeCam = !m_freeCam;
            if (m_freeCam) m_freeController.syncFrom(camera);
            else app().window().setRelativeMouse(false);
        }
        if (!world().valid(m_player)) return;

        if (m_freeCam) {
            m_freeController.update(camera, in, app().window(), dt);
            return;
        }

        // Follow camera: above and behind, leading slightly in the drift direction.
        const auto& t = world().get<Transform>(m_player);
        vec3 lead = vec3(m_velocity.x, 0.0f, m_velocity.z) * 0.25f;
        vec3 focus = t.position + lead;
        vec3 target = focus + vec3(0.0f, 13.0f, 8.5f);
        camera.position = math::damp(camera.position, target, 4.0f, dt);
        if (m_hurtTimer > kHurtCooldown - 0.35f) {
            float k = (m_hurtTimer - (kHurtCooldown - 0.35f)) / 0.35f;
            camera.position += vec3(std::sin(m_clock * 63.0f), 0.0f, std::cos(m_clock * 71.0f)) * 0.18f * k;
        }
        m_camFocus = math::damp(m_camFocus, focus, 6.0f, dt);
        camera.lookAt(m_camFocus);
    }

    void renderOverlay(Renderer& r) override {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);

        // Light meter
        float frac = math::saturate(m_light / kLightMax);
        vec2 pos{24.0f, 24.0f}, bar{280.0f, 18.0f};
        ov.text({pos.x, pos.y}, "LIGHT", {1, 1, 1, 0.85f}, 2.0f);
        vec2 barPos = pos + vec2(70.0f, -2.0f);
        ov.rect(barPos - vec2(2.0f), bar + vec2(4.0f), {0, 0, 0, 0.6f});
        vec3 fill = glm::mix(color::hex(0xd8473a), kLanternColor, math::saturate((frac - 0.1f) / 0.4f));
        float flash = (frac < 0.25f) ? 0.6f + 0.4f * std::sin(m_clock * 10.0f) : 1.0f;
        if (m_hurtTimer > 0.0f && std::fmod(m_hurtTimer, 0.2f) > 0.1f) fill = vec3(1.0f);
        ov.rect(barPos, {bar.x * frac, bar.y}, vec4(fill, flash));
        ov.rectOutline(barPos - vec2(2.0f), bar + vec2(4.0f), {1, 1, 1, 0.35f});

        char buf[64];
        std::snprintf(buf, sizeof(buf), "Sparks %d / %d", m_result.sparks, m_result.totalSparks);
        ov.text({24.0f, 54.0f}, buf, vec4(kSparkColor, 0.95f), 2.0f);
        if (m_gateOpen) {
            ov.text({24.0f, 78.0f}, "Gate open", vec4(kGateColor, 0.95f), 2.0f);
        } else {
            std::snprintf(buf, sizeof(buf), "Gate opens at %d sparks", kSparksToOpenGate);
            ov.text({24.0f, 78.0f}, buf, {0.7f, 0.6f, 0.85f, 0.9f}, 2.0f);
        }
        if (m_gateMessage > 0.0f && !m_ending)
            textCentered(ov, w * 0.5f, h * 0.24f, "The gate is open!", vec4(kGateColor, math::saturate(m_gateMessage)), 4.0f);
        std::string time = "Time " + formatTime(m_playTime);
        vec2 ts = ov.measureText(time, 2.0f);
        ov.text({w - ts.x - 24.0f, 24.0f}, time, {1, 1, 1, 0.85f}, 2.0f);

        if (frac < 0.25f && !m_ending)
            textCentered(ov, w * 0.5f, h * 0.16f, "Your light is fading", {1.0f, 0.55f, 0.45f, flash * 0.9f}, 3.0f);

        if (m_playTime < 7.0f && !m_ending) {
            float a = math::saturate(7.0f - m_playTime);
            textCentered(ov, w * 0.5f, h - 48.0f, "WASD or arrows to drift.  Gather sparks to open the gate, and avoid the moths.",
                         {1, 1, 1, 0.8f * a}, 2.0f);
        }

        if (m_paused) {
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.55f});
            textCentered(ov, w * 0.5f, h * 0.42f, "PAUSED", {1, 1, 1, 1}, 5.0f);
            textCentered(ov, w * 0.5f, h * 0.42f + 60.0f, "P to resume     Esc for title", {1, 1, 1, 0.8f}, 2.0f);
        }

        // Fade in at the start and out at the end.
        float fadeIn = math::saturate(1.0f - m_clock / 0.8f);
        float fadeOut = m_ending ? math::saturate(m_endTimer / kEndDelay) : 0.0f;
        float fade = std::max(fadeIn, fadeOut);
        if (fade > 0.0f) ov.rect({0, 0}, {w, h}, {0, 0, 0, fade});
    }

private:
    void buildLevel() {
        World& w = world();
        vec3 lvl = m_level.size();
        Entity floor = w.create(Transform{{lvl.x * 0.5f, 0.0f, lvl.z * 0.5f}, quat(1, 0, 0, 0), vec3(1.0f)}, "Floor");
        w.add<MeshRenderer>(floor, m_floor, Material{color::hex(0x34313a, 1.0f)});

        // One cube per wall cell, all drawn as a single instanced batch. Cells
        // buried inside solid rock are skipped since they can never be seen.
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        std::mt19937 rocks(1234);
        for (int z = 0; z < m_level.height; ++z) {
            for (int x = 0; x < m_level.width; ++x) {
                if (!m_level.solid(x, z)) continue;
                bool buried = m_level.solid(x - 1, z) && m_level.solid(x + 1, z) && m_level.solid(x, z - 1) &&
                              m_level.solid(x, z + 1);
                float jitterH = u(rocks), jitterC = u(rocks);
                if (buried && x > 0 && z > 0 && x < m_level.width - 1 && z < m_level.height - 1) continue;
                float hgt = kWallHeight * (0.85f + 0.3f * jitterH);
                Transform t;
                t.position = Level::cellCenter(x, z) + vec3(0.0f, hgt * 0.5f, 0.0f);
                t.scale = {kCell, hgt, kCell};
                Entity e = w.create(t);
                vec3 c = glm::mix(color::hex(0x4a4652), color::hex(0x5d5047), jitterC);
                w.add<MeshRenderer>(e, m_cube, Material{vec4(c, 1.0f)});
            }
        }

        // Exit gate: two glowing pillars, a lintel and a translucent veil.
        vec3 g = m_level.exit;
        const Material stone{color::hex(0x6b7488, 1.0f), kGateColor * 0.25f};
        auto block = [&](vec3 p, vec3 s, const Material& m) {
            Entity e = w.create(Transform{p, quat(1, 0, 0, 0), s});
            w.add<MeshRenderer>(e, m_cube, m);
            return e;
        };
        block(g + vec3(-0.75f, 1.0f, 0.0f), {0.3f, 2.0f, 0.3f}, stone);
        block(g + vec3(0.75f, 1.0f, 0.0f), {0.3f, 2.0f, 0.3f}, stone);
        block(g + vec3(0.0f, 2.1f, 0.0f), {1.9f, 0.3f, 0.35f}, stone);
        // Sealed until enough sparks are gathered: a dim violet veil and a weak light.
        const vec3 sealed = color::hex(0x6a4c93);
        m_gateVeil = block(g + vec3(0.0f, 1.0f, 0.0f), {1.2f, 1.9f, 0.08f}, Material{vec4(sealed, 0.6f), sealed * 0.4f, true});
        m_gate = w.create(Transform{g}, "Gate");
        w.add<PointLightComponent>(m_gate, PointLightComponent{sealed, 0.6f, 4.0f, {0, 1.2f, 0.8f}});
    }

    void spawnActors() {
        World& w = world();
        m_light = kLightStart;
        m_result = RunResult{};
        m_result.totalSparks = static_cast<int>(m_level.sparks.size());

        Transform pt{m_level.playerStart + vec3(0.0f, kPlayerHeight, 0.0f), quat(1, 0, 0, 0), vec3(kPlayerRadius * 2.0f)};
        m_player = w.create(pt, "Player");
        w.add<MeshRenderer>(m_player, m_sphere, Material{vec4(1.0f, 0.88f, 0.6f, 1.0f), kLanternColor, false});
        w.add<PointLightComponent>(m_player, PointLightComponent{kLanternColor, 2.5f, 10.0f, {0, 1.1f, 0}});
        m_camFocus = pt.position;

        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        for (const vec3& p : m_level.sparks) {
            Entity e = w.create(Transform{p + vec3(0, 0.8f, 0), quat(1, 0, 0, 0), vec3(kSparkRadius * 1.2f)});
            w.add<MeshRenderer>(e, m_lowSphere, Material{vec4(kSparkColor, 1.0f), vec3(0.0f), true});
            w.add<PointLightComponent>(e, PointLightComponent{kSparkColor, 1.0f, 3.0f, {0, 0.2f, 0}, false});
            w.add<Spark>(e, Spark{p, u(m_rng) * math::kTau});
        }

        const Material body{color::hex(0xb9b0c9, 1.0f), color::hex(0x2a2236)};
        const Material wing{color::hex(0xd8d0e4, 0.8f), color::hex(0x1c1726)};
        for (const vec3& p : m_level.moths) {
            Entity e = w.create(Transform{p + vec3(0, 1.1f, 0), quat(1, 0, 0, 0), vec3(0.32f, 0.22f, 0.6f)});
            w.add<MeshRenderer>(e, m_sphere, body);
            Moth m;
            float a = u(m_rng) * math::kTau;
            m.wanderDir = {std::cos(a), 0.0f, std::sin(a)};
            m.wanderTimer = 1.0f + 2.0f * u(m_rng);
            m.phase = u(m_rng) * math::kTau;
            m.leftWing = w.create(Transform{p, quat(1, 0, 0, 0), vec3(0.6f, 0.03f, 0.45f)});
            m.rightWing = w.create(Transform{p, quat(1, 0, 0, 0), vec3(0.6f, 0.03f, 0.45f)});
            w.add<MeshRenderer>(m.leftWing, m_cube, wing);
            w.add<MeshRenderer>(m.rightWing, m_cube, wing);
            w.add<Moth>(e, m);
        }
    }

    void updatePlayer(float dt) {
        Input& in = app().input();
        vec3 dir{in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) + in.axis(SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT), 0.0f,
                 in.axis(SDL_SCANCODE_W, SDL_SCANCODE_S) + in.axis(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN)};
        if (g_options.autopilot) dir = autopilotDirection();
        if (m_freeCam) dir = vec3(0.0f);
        if (glm::dot(dir, dir) > 1e-4f) dir = glm::normalize(dir);

        m_velocity = math::damp(m_velocity, dir * kPlayerSpeed, kPlayerAccel, dt);

        auto& t = world().get<Transform>(m_player);
        vec3 pos{t.position.x, 0.0f, t.position.z};
        pos += m_velocity * dt;
        collideWithWalls(m_level, pos, m_velocity, kPlayerRadius);
        t.position = {pos.x, kPlayerHeight + 0.12f * std::sin(m_time * 2.2f), pos.z};

        // A gentle wobble as it drifts.
        float speed = glm::length(m_velocity);
        t.rotation = glm::angleAxis(m_time * 0.7f, math::kUp) *
                     glm::angleAxis(speed * 0.03f * std::sin(m_time * 3.0f), math::kRight);
    }

    // Breadth-first search over the level grid: head for the nearest spark
    // when the light is low, otherwise for the gate.
    vec3 autopilotDirection() {
        const vec3 pos = world().get<Transform>(m_player).position;
        const int W = m_level.width, H = m_level.height;
        auto cellOf = [](const vec3& p) { return ivec2(int(std::floor(p.x / kCell)), int(std::floor(p.z / kCell))); };
        ivec2 start = cellOf(pos);
        std::vector<int> parent(W * H, -2);
        std::vector<int> queue{start.y * W + start.x};
        parent[queue[0]] = -1;
        for (size_t i = 0; i < queue.size(); ++i) {
            int c = queue[i];
            const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; ++k) {
                int x = c % W + dx[k], z = c / W + dz[k];
                if (m_level.solid(x, z) || parent[z * W + x] != -2) continue;
                parent[z * W + x] = c;
                queue.push_back(z * W + x);
            }
        }
        ivec2 exitCell = cellOf(m_level.exit);
        int target = exitCell.y * W + exitCell.x;
        // Distance to the gate in cells, to decide whether there's enough light to make it.
        int exitSteps = 0;
        for (int c = target; c >= 0 && parent[c] != -2; c = parent[c]) ++exitSteps;
        float lightNeeded = exitSteps * kCell / kPlayerSpeed * kLightDrain + 15.0f;
        if (!m_gateOpen || m_light < lightNeeded) {
            // queue is in BFS order, so the first spark cell found is the closest by path.
            std::vector<char> sparkCell(W * H, 0);
            for (auto [e, t, sp] : world().view<Transform, Spark>().each()) {
                ivec2 c = cellOf(sp.base);
                sparkCell[c.y * W + c.x] = 1;
            }
            for (int c : queue)
                if (sparkCell[c]) { target = c; break; }
        }
        if (parent[target] == -2) return vec3(0.0f);
        int next = target;
        while (parent[next] >= 0 && parent[next] != queue[0]) next = parent[next];
        vec3 goal = Level::cellCenter(next % W, next / W);
        if (next == queue[0]) goal = Level::cellCenter(target % W, target / W);
        vec3 d{goal.x - pos.x, 0.0f, goal.z - pos.z};
        return glm::dot(d, d) > 1e-4f ? glm::normalize(d) : vec3(0.0f);
    }

    void updateLantern(float dt) {
        m_light = std::max(0.0f, m_light - kLightDrain * dt);
        float frac = m_light / kLightMax;
        auto& lantern = world().get<PointLightComponent>(m_player);
        lantern.radius = 2.5f + 9.5f * frac;
        float intensity = 1.0f + 2.0f * frac;
        if (m_hurtTimer > 0.0f) intensity *= 0.45f + 0.55f * std::abs(std::sin(m_hurtTimer * 30.0f));
        if (frac < 0.2f) {
            std::uniform_real_distribution<float> flicker(0.75f, 1.0f);
            intensity *= flicker(m_rng);
        }
        lantern.intensity = intensity;
        world().get<MeshRenderer>(m_player).material.emissive = kLanternColor * (0.25f + 0.85f * frac);
        float s = kPlayerRadius * 2.0f * (0.8f + 0.2f * frac);
        world().get<Transform>(m_player).scale = vec3(s);
    }

    void updateSparks(float dt) {
        (void)dt;
        World& w = world();
        vec3 player = w.get<Transform>(m_player).position;

        struct Near {
            Entity e;
            float d;
        };
        std::vector<Near> near;
        for (auto [e, t, sp] : w.view<Transform, Spark>().each()) {
            if (w.pendingDestroy(e)) continue;
            t.position = sp.base + vec3(0.0f, 0.8f + 0.2f * std::sin(m_time * 2.5f + sp.phase), 0.0f);
            float pulse = 1.0f + 0.15f * std::sin(m_time * 6.0f + sp.phase);
            t.scale = vec3(kSparkRadius * 1.2f * pulse);

            float d = distanceXZ(player, t.position);
            if (d < kPlayerRadius + kSparkRadius + 0.15f) {
                collectSpark(e, t.position);
                continue;
            }
            near.push_back({e, d});
        }

        // Only the closest sparks cast light, to stay within the renderer's light budget.
        std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
        for (size_t i = 0; i < near.size(); ++i) {
            auto& light = w.get<PointLightComponent>(near[i].e);
            light.enabled = i < static_cast<size_t>(kMaxSparkLights) && near[i].d < 18.0f;
        }
    }

    void collectSpark(Entity e, const vec3& at) {
        world().destroy(e);
        m_light = std::min(kLightMax, m_light + kSparkFuel);
        m_result.sparks++;
        burst(at, kSparkColor, 14, 3.5f);
        if (!m_gateOpen && m_result.sparks >= kSparksToOpenGate) openGate();
        std::uniform_real_distribution<float> pitch(0.94f, 1.08f);
        app().audio().play(g_sfx.spark, 0.6f, pitch(m_rng));
    }

    void updateMoths(float dt) {
        World& w = world();
        auto& pt = w.get<Transform>(m_player);
        float lanternRadius = w.get<PointLightComponent>(m_player).radius;
        std::uniform_real_distribution<float> u(0.0f, 1.0f);

        for (auto [e, t, m] : w.view<Transform, Moth>().each()) {
            vec3 pos{t.position.x, 0.0f, t.position.z};
            vec3 toPlayer{pt.position.x - pos.x, 0.0f, pt.position.z - pos.z};
            float dist = glm::length(toPlayer);

            // Moths notice you from farther away when your light is bright.
            float senseRange = 2.5f + lanternRadius * 0.55f;
            vec3 desired;
            m.stunned = std::max(0.0f, m.stunned - dt);
            m.wanderTimer -= dt;
            if (m.wanderTimer <= 0.0f) {
                float a = u(m_rng) * math::kTau;
                m.wanderDir = {std::cos(a), 0.0f, std::sin(a)};
                m.wanderTimer = 1.5f + 2.0f * u(m_rng);
            }
            if (m.stunned <= 0.0f && dist < senseRange && dist > 1e-3f) {
                // Flutter toward the light with a sideways wobble.
                vec3 dir = toPlayer / dist;
                vec3 side{-dir.z, 0.0f, dir.x};
                desired = (dir + side * 0.6f * std::sin(m_time * 4.0f + m.phase)) * kMothChaseSpeed;
            } else {
                desired = m.wanderDir * kMothWanderSpeed;
            }
            m.velocity = math::damp(m.velocity, desired, 2.5f, dt);
            pos += m.velocity * dt;
            if (collideWithWalls(m_level, pos, m.velocity, kMothRadius) && m.stunned <= 0.0f && dist >= senseRange) {
                m.wanderDir = -m.wanderDir; // turn around when wandering into a wall
                m.wanderTimer = 1.0f + u(m_rng);
            }

            // Touching the lantern drains light and knocks both apart.
            if (dist < kPlayerRadius + kMothRadius + 0.1f && m_hurtTimer <= 0.0f && dist > 1e-3f) {
                vec3 away = toPlayer / dist;
                m_light = std::max(0.0f, m_light - kMothDrain);
                m_hurtTimer = kHurtCooldown;
                m_velocity += away * 7.0f;
                m.velocity = -away * 4.0f;
                m.stunned = 1.5f;
                burst(pt.position, color::hex(0xc9b8ff), 10, 2.5f);
                app().audio().play(g_sfx.hit, 0.8f);
            }

            // Pose: face the direction of travel, bob, and flap the wings.
            float bob = 1.1f + 0.25f * std::sin(m_time * 3.0f + m.phase);
            t.position = {pos.x, bob, pos.z};
            vec3 v = m.velocity;
            float yaw = (glm::dot(v, v) > 1e-4f) ? std::atan2(-v.x, -v.z) : 0.0f;
            quat facing = glm::angleAxis(yaw, math::kUp);
            t.rotation = facing;
            float flap = 0.75f * std::sin(m_time * 22.0f + m.phase);
            vec3 right = facing * math::kRight;
            for (int side = 0; side < 2; ++side) {
                Entity wingE = side == 0 ? m.leftWing : m.rightWing;
                float sgn = side == 0 ? -1.0f : 1.0f;
                quat tilt = glm::angleAxis(sgn * flap, facing * math::kForward);
                vec3 offset = tilt * (right * sgn * 0.32f);
                auto& wt = w.get<Transform>(wingE);
                wt.position = t.position + offset + vec3(0.0f, 0.04f, 0.0f);
                wt.rotation = tilt * facing;
            }
        }
    }

    void openGate() {
        m_gateOpen = true;
        m_gateMessage = 4.0f;
        auto& veil = world().get<MeshRenderer>(m_gateVeil);
        veil.material = Material{vec4(kGateColor, 0.45f), kGateColor * 0.9f, true};
        auto& light = world().get<PointLightComponent>(m_gate);
        light.color = kGateColor;
        light.radius = 7.0f;
        burst(m_level.exit + vec3(0, 1.0f, 0), kGateColor, 24, 3.0f);
        app().audio().play(g_sfx.start, 0.8f, 1.25f);
    }

    void updateGate(float dt) {
        m_gateMessage = std::max(0.0f, m_gateMessage - dt);
        auto& veil = world().get<Transform>(m_gateVeil);
        float pulse = 0.5f + 0.5f * std::sin(m_time * 2.0f);
        veil.scale = {1.2f, 1.9f, 0.06f + 0.04f * pulse};
        world().get<PointLightComponent>(m_gate).intensity = m_gateOpen ? 1.8f + 0.8f * pulse : 0.6f + 0.2f * pulse;
    }

    void burst(const vec3& at, const vec3& color, int count, float speed) {
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        for (int i = 0; i < count; ++i) {
            float a = u(m_rng) * math::kTau;
            float up = 0.4f + u(m_rng) * 1.2f;
            vec3 v = vec3(std::cos(a), up, std::sin(a)) * speed * (0.5f + 0.5f * u(m_rng));
            float size = 0.08f + 0.08f * u(m_rng);
            Entity e = world().create(Transform{at, quat(1, 0, 0, 0), vec3(size)});
            world().add<MeshRenderer>(e, m_lowSphere, Material{vec4(color, 1.0f), vec3(0.0f), true});
            float life = 0.5f + 0.4f * u(m_rng);
            world().add<Particle>(e, Particle{v, life, life, size});
        }
    }

    void updateParticles(float dt) {
        for (auto [e, t, p] : world().view<Transform, Particle>().each()) {
            p.life -= dt;
            if (p.life <= 0.0f) {
                world().destroy(e);
                continue;
            }
            p.velocity.y -= 6.0f * dt;
            p.velocity *= std::exp(-2.0f * dt);
            t.position += p.velocity * dt;
            t.scale = vec3(p.size * (p.life / p.maxLife));
        }
    }

    void finish(bool won) {
        m_ending = true;
        m_endTimer = 0.0f;
        m_result.won = won;
        m_result.seconds = m_playTime;
        m_result.lightLeft = m_light;
        m_velocity = vec3(0.0f);
        if (won) burst(m_level.exit + vec3(0, 1.0f, 0), kGateColor, 30, 4.0f);
        app().audio().play(won ? g_sfx.win : g_sfx.lose, 0.8f);
        app().audio().fadeMusicTo(0.25f, 1.0f);
        SD_INFO("Lantern Drift: {} after {:.1f}s with {}/{} sparks", won ? "won" : "lost", m_playTime, m_result.sparks,
                    m_result.totalSparks);
    }

    Level m_level;
    std::mt19937 m_rng;
    MeshRef m_cube, m_sphere, m_lowSphere, m_floor;
    Entity m_player = kNullEntity;
    Entity m_gate = kNullEntity;
    Entity m_gateVeil = kNullEntity;
    vec3 m_velocity{0.0f};
    vec3 m_camFocus{0.0f};
    float m_light = kLightStart;
    float m_hurtTimer = 0.0f;
    float m_time = 0.0f;      // simulation time
    float m_playTime = 0.0f;  // time spent playing (for the score)
    float m_clock = 0.0f;     // real time since the scene started
    float m_endTimer = 0.0f;
    bool m_ending = false;
    bool m_paused = false;
    bool m_gateOpen = false;
    float m_gateMessage = 0.0f;
    bool m_freeCam = false;
    FreeCameraController m_freeController;
    RunResult m_result;
};

std::unique_ptr<Scene> makeTitle() { return std::make_unique<TitleScene>(); }
std::unique_ptr<Scene> makePlay() { return std::make_unique<PlayScene>(); }
std::unique_ptr<Scene> makeResult(const RunResult& result) { return std::make_unique<ResultScene>(result); }

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--play")) g_options.startInPlay = true;
        else if (!std::strcmp(argv[i], "--autopilot")) g_options.startInPlay = g_options.autopilot = true;

    AppConfig config;
    config.window.title = "Lantern Drift";
    Application app(config, argc, argv);
    app.setDebugOverlayVisible(false);
    app.setScene(g_options.startInPlay ? makePlay() : makeTitle());
    return app.run();
}
