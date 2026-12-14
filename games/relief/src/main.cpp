// RELIEF: a first-person exploration game for the Standard engine.
//
// You are the relief keeper for one night at Sallow Reach Wayhouse. The
// design is in the project's game/design.md; section numbers in comments
// refer to it. This file is milestone 1: the hall, kitchen, pantry, dormitory
// and Lamp Room, Wick and Tallow, and the hidden sequence up to step 5.
//
// Everything runs in Scene::update at frame rate (first-person cameras need
// per-frame input), so the fixed step is unused.
#include <Standard.h>
#include <SDL3/SDL_main.h> // provides WinMain on Windows
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

using namespace sd;

namespace {

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

vec3 rgb(unsigned hex) { return color::hex(hex); }
vec4 rgba(unsigned hex, float a = 1.0f) { return color::hex(hex, a); }

constexpr float kEyeHeight = 1.6f;
constexpr float kPlayerRadius = 0.3f;
constexpr float kWalkSpeed = 2.4f;
constexpr float kReach = 2.2f;
constexpr float kWallH = 3.0f;
constexpr float kWallT = 0.2f;
constexpr float kLookSensitivity = 0.0024f;

AABB box(vec3 center, vec3 size) { return AABB::fromCenterHalf(center, size * 0.5f); }
AABB span(vec3 mn, vec3 mx) { return {glm::min(mn, mx), glm::max(mn, mx)}; }

float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

// Word wrap for the overlay's bitmap font. Explicit '\n' starts a new line.
std::vector<std::string> wrapText(const Overlay2D& ov, const std::string& text, float maxWidth, float scale) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t nl = text.find('\n', start);
        std::string para = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::string line;
        size_t i = 0;
        while (i < para.size()) {
            size_t sp = para.find(' ', i);
            std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && ov.measureText(candidate, scale).x > maxWidth) {
                out.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        out.push_back(line);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Items (section 6)
// ---------------------------------------------------------------------------

struct ItemDef {
    const char* id;
    const char* name;
    const char* examine;
    unsigned color;
    unsigned dot; // flame dot colour, 0 = none
};

const ItemDef kItems[] = {
    {"papers", "Relief papers", "", 0xD8D0B8, 0},
    {"can_empty", "Oil can", "An oil can. Empty. Dented.", 0x7A7A70, 0},
    {"can_full", "Oil can (full)", "Pale oil. It smells of nothing.", 0xB8B49A, 0},
    {"charcoal", "Charcoal stub", "Charcoal from the stove. Still warm.", 0x1A1A1A, 0},
    {"lantern_unlit", "Lantern", "A small lantern. Cold. The brass tag is blank.", 0x3A3020, 0},
    {"lantern_named", "Lantern", "A small lantern. Cold. The tag says FLINT.", 0x3A3020, 0},
    {"lantern_pale", "Lantern", "Full of pale oil. The wick will not take it.", 0x3A3020, 0xB8B49A},
    {"lantern_dark", "Lantern", "Full of something dark. It is warmer than it should be.", 0x3A3020, 0x301008},
    {"lantern_lit", "Lantern (lit)", "It burns without flickering. You feel slightly less cold. Slightly less.", 0x3A3020, 0xFFD9A0},
    {"snuff_tag", "Brass tag", "SNUFF. It pulls, very gently, toward the stair.", 0xB09040, 0},
    {"snuff_lantern", "Old lantern", "The flame is the size of a seed. It leans away from you.", 0xA01808, 0},
};

const ItemDef* findItem(const std::string& id) {
    for (const auto& it : kItems)
        if (id == it.id) return &it;
    return nullptr;
}

bool isLantern(const std::string& id) { return id.rfind("lantern_", 0) == 0; }

// ---------------------------------------------------------------------------
// Game state (section 11.1 / 11.2)
// ---------------------------------------------------------------------------

struct GameState {
    std::unordered_map<std::string, int> flags;
    std::array<std::string, 4> slots;
    int selected = -1;

    int get(const std::string& k) const {
        auto it = flags.find(k);
        return it == flags.end() ? 0 : it->second;
    }
    void set(const std::string& k, int v) { flags[k] = v; }
    int seq() const { return get("seq"); }

    bool has(const std::string& id) const {
        for (const auto& s : slots)
            if (s == id) return true;
        return false;
    }
    std::string selectedItem() const { return selected >= 0 ? slots[selected] : std::string(); }
    bool give(const std::string& id) {
        for (auto& s : slots)
            if (s.empty()) {
                s = id;
                return true;
            }
        return false;
    }
    void take(const std::string& id) {
        for (int i = 0; i < 4; ++i)
            if (slots[i] == id) {
                slots[i].clear();
                if (selected == i) selected = -1;
            }
    }
    // Replace an item in place (keeps its slot and selection).
    void swap(const std::string& from, const std::string& to) {
        for (auto& s : slots)
            if (s == from) s = to;
    }
    std::string lantern() const {
        for (const auto& s : slots)
            if (isLantern(s)) return s;
        return {};
    }
};

// ---------------------------------------------------------------------------
// Dialogue data (section 7)
// ---------------------------------------------------------------------------

enum class NodeMode { Normal, Once, Cycle };

struct DialogueNode {
    std::string id;
    std::function<bool(const GameState&)> when; // empty = always
    NodeMode mode = NodeMode::Normal;
    std::vector<std::string> lines;
    std::function<void()> effect; // runs after the last line
};

struct NpcDef {
    std::string name;
    vec3 color;
    std::string blip;
    float charsPerSecond = 40.0f;
    std::vector<DialogueNode> talk;
    std::map<std::string, DialogueNode> show;
    std::string fallback;
};

// ---------------------------------------------------------------------------
// Runtime structures
// ---------------------------------------------------------------------------

struct Solid {
    AABB box;
    bool enabled = true;
};

struct Interactable {
    std::string id;
    AABB box;
    bool enabled = true;
    std::function<void(const std::string& selected)> use;
};

// A light whose intensity the game drives: base * flicker * global dip.
struct LightCtl {
    float base = 1.0f;
    float flicker = 0.0f; // fraction, e.g. 0.15 = +-15%
    float hz = 1.0f;
    float phase = 0.0f;
};

// A group of primitive entities that move together (NPC bodies, doors).
struct Rig {
    vec3 position{0.0f};
    float yaw = 0.0f; // radians, 0 faces -Z
    struct Part {
        Entity e;
        Transform local;
    };
    std::vector<Part> parts;
};

struct Area {
    std::string id;
    AABB box;
    vec3 ambient;
    vec3 fogColor;
    float fogStart;
    float fogEnd;
    float music;
};

struct Tween {
    float t = 0.0f;
    float duration = 1.0f;
    std::function<void(float)> apply; // receives eased 0..1
};

struct Delayed {
    float remaining;
    std::function<void()> fn;
};

struct DialogueLine {
    std::string speaker;
    vec3 color;
    std::string text;
    float cps;
    std::string blip;
    std::string voice; // assets/voice/<voice>.wav, played when the line starts (silent if missing)
};

struct Options {
    bool selftest = false; // --selftest plays the sequence by script and captures screenshots
};
Options g_options;

// ---------------------------------------------------------------------------
// The game scene
// ---------------------------------------------------------------------------

class ReliefScene : public Scene {
public:
    void onEnter() override {
        auto& r = app().renderer();
        m_cube = r.createMesh(primitives::cube());
        m_sphere = r.createMesh(primitives::sphere(0.5f, 24, 12));
        m_rng.seed(1907);

        camera.fovY = math::radians(70.0f);
        camera.nearPlane = 0.05f;
        camera.farPlane = 120.0f;
        environment.clearColor = rgb(0x15130F);

        buildAreas();
        buildHall();
        buildKitchen();
        buildPantry();
        buildDormitory();
        buildLampRoom();
        buildNpcs();

        m_state.give("papers");
        m_state.set("door_barred", 1);
        m_state.set("entered", 1);
        m_state.set("clock_min", 340);

        m_pos = {0.0f, 0.0f, 4.0f};
        m_yaw = 0.0f;
        m_pitch = -0.05f;
        applyAreaImmediate(areaAt(m_pos));

        app().audio().playMusic(sound("mus_dusk"), 0.9f, 3.0f);
        // You have just stepped in: the door shuts and bars behind you.
        after(0.6f, [this] { sfx("door_slam", 0.8f); });
        after(1.1f, [this] { sfx("bar_drop", 0.7f); });

        m_fade = 1.0f;
        tween(2.5f, [this](float t) { m_fade = 1.0f - t; });
        m_titleTimer = 6.0f;

        if (!g_options.selftest) app().window().setRelativeMouse(true);
        else buildSelftest();
    }

    void onExit() override { app().window().setRelativeMouse(false); }

    void update(float dtRaw) override {
        float dt = std::min(dtRaw, 0.1f);
        Input& in = app().input();

        if (in.pressed(SDL_SCANCODE_ESCAPE)) {
            m_paused = !m_paused;
            app().window().setRelativeMouse(!m_paused && !g_options.selftest);
            app().audio().fadeMusicTo(m_paused ? 0.25f : currentMusicVolume(), 0.3f);
        }
        if (m_paused) {
            if (in.pressed(SDL_SCANCODE_Q)) app().quit();
            if (in.pressed(MouseButton::Left)) {
                m_paused = false;
                app().window().setRelativeMouse(!g_options.selftest);
                app().audio().fadeMusicTo(currentMusicVolume(), 0.3f);
            }
            updateCamera();
            return;
        }
        if (in.pressed(SDL_SCANCODE_F2)) m_showFlags = !m_showFlags;

        m_time += dt;
        m_titleTimer = std::max(0.0f, m_titleTimer - dt);
        m_lookTimer = std::max(0.0f, m_lookTimer - dt);
        m_invTimer = std::max(0.0f, m_invTimer - dt);
        m_flash = std::max(0.0f, m_flash - dt * 6.0f);

        runTimers(dt);
        if (g_options.selftest) runSelftest(dt);

        bool uiOpen = dialogueActive() || m_panelOpen;
        if (!uiOpen && !m_inputLocked) {
            updateLook(in);
            updateMovement(in, dt);
            updateInventoryKeys(in);
        }
        updateCamera();
        updateHover();

        bool interactPressed = in.pressed(SDL_SCANCODE_E) || in.pressed(MouseButton::Left);
        if (interactPressed) {
            if (dialogueActive()) advanceDialogue();
            else if (m_panelOpen) closePanel();
            else if (!m_inputLocked && m_hover) interact(*m_hover);
        }
        updateDialogue(dt);
        updateAreas(dt);
        updateWorld(dt);
        updateLights();
    }

    void renderOverlay(Renderer& r) override { drawUi(r); }

private:
    // ----- construction helpers ------------------------------------------------

    Entity block(vec3 center, vec3 size, const Material& m, bool solid = false) {
        Entity e = world().create(Transform{center, quat(1, 0, 0, 0), size});
        world().add<MeshRenderer>(e, m_cube, m);
        if (solid) m_solids.push_back({box(center, size)});
        return e;
    }
    Entity ball(vec3 center, float radius, const Material& m) {
        Entity e = world().create(Transform{center, quat(1, 0, 0, 0), vec3(radius * 2.0f)});
        world().add<MeshRenderer>(e, m_sphere, m);
        return e;
    }
    Entity light(vec3 pos, unsigned color, float intensity, float radius, float flicker = 0.0f, float hz = 1.0f) {
        Entity e = world().create(Transform{pos});
        world().add<PointLightComponent>(e, PointLightComponent{rgb(color), intensity, radius});
        world().add<LightCtl>(e, LightCtl{intensity, flicker, hz, m_time + static_cast<float>(e) * 1.7f});
        return e;
    }
    Interactable& addInteractable(const std::string& id, AABB b, std::function<void(const std::string&)> use) {
        m_interactables.push_back(std::make_unique<Interactable>(Interactable{id, b, true, std::move(use)}));
        return *m_interactables.back();
    }
    Interactable* findInteractable(const std::string& id) {
        for (auto& i : m_interactables)
            if (i->id == id) return i.get();
        return nullptr;
    }
    void setVisible(Entity e, bool v) {
        if (auto* mr = world().tryGet<MeshRenderer>(e)) mr->visible = v;
    }
    Material mat(unsigned hex, float a = 1.0f) { return Material{rgba(hex, a)}; }
    Material glow(unsigned hex, float strength = 1.0f) { return Material{rgba(hex), rgb(hex) * strength}; }

    // Wall along X (constant z) from x0 to x1, with optional doorway gaps.
    void wallX(float z, float x0, float x1, unsigned color, std::vector<std::pair<float, float>> gaps = {}) {
        std::sort(gaps.begin(), gaps.end());
        float cur = x0;
        for (auto [g0, g1] : gaps) {
            if (g0 > cur) block({(cur + g0) * 0.5f, kWallH * 0.5f, z}, {g0 - cur, kWallH, kWallT}, mat(color), true);
            block({(g0 + g1) * 0.5f, 2.2f + (kWallH - 2.2f) * 0.5f, z}, {g1 - g0, kWallH - 2.2f, kWallT}, mat(color));
            cur = g1;
        }
        if (x1 > cur) block({(cur + x1) * 0.5f, kWallH * 0.5f, z}, {x1 - cur, kWallH, kWallT}, mat(color), true);
    }
    // Wall along Z (constant x).
    void wallZ(float x, float z0, float z1, unsigned color, std::vector<std::pair<float, float>> gaps = {}) {
        std::sort(gaps.begin(), gaps.end());
        float cur = z0;
        for (auto [g0, g1] : gaps) {
            if (g0 > cur) block({x, kWallH * 0.5f, (cur + g0) * 0.5f}, {kWallT, kWallH, g0 - cur}, mat(color), true);
            block({x, 2.2f + (kWallH - 2.2f) * 0.5f, (g0 + g1) * 0.5f}, {kWallT, kWallH - 2.2f, g1 - g0}, mat(color));
            cur = g1;
        }
        if (z1 > cur) block({x, kWallH * 0.5f, (cur + z1) * 0.5f}, {kWallT, kWallH, z1 - cur}, mat(color), true);
    }
    void floorAndCeiling(float x0, float x1, float z0, float z1, unsigned floorColor, unsigned ceilColor, float ceilY = kWallH) {
        vec3 c{(x0 + x1) * 0.5f, 0.0f, (z0 + z1) * 0.5f};
        block({c.x, -0.05f, c.z}, {x1 - x0, 0.1f, z1 - z0}, mat(floorColor));
        block({c.x, ceilY + 0.05f, c.z}, {x1 - x0, 0.1f, z1 - z0}, mat(ceilColor));
    }

    // ----- world (section 4) -----------------------------------------------------

    void buildAreas() {
        m_areas = {
            {"hall", span({-4, -1, -5}, {4, 4, 5}), rgb(0x14110F), rgb(0x15130F), 4.0f, 26.0f, 1.0f},
            {"kitchen", span({-10, -1, -5}, {-4, 4, 1}), rgb(0x100C0A), rgb(0x120E0B), 3.0f, 18.0f, 0.9f},
            {"pantry", span({-10, -1, 1}, {-7, 4, 5}), rgb(0x0A0C10), rgb(0x0C0E12), 2.0f, 12.0f, 0.8f},
            {"dorm", span({4, -1, -4}, {10, 4, 4}), rgb(0x0C0E14), rgb(0x0E1018), 3.0f, 16.0f, 0.6f},
            {"lamp", span({-3, -1, -11}, {3, 7, -5}), rgb(0x181408), rgb(0x1A1608), 5.0f, 22.0f, 1.0f},
        };
    }

    void buildHall() {
        const unsigned wall = 0x3B342C;
        floorAndCeiling(-4, 4, -5, 5, 0x2B2622, 0x1E1A17);
        wallX(-5, -4, 4, wall, {{-0.6f, 0.6f}});          // north, Lamp door
        wallX(5, -4, 4, wall, {{-0.6f, 0.6f}});           // south, front door
        wallZ(-4, -5, 5, wall, {{-4.1f, -2.9f}});         // west, kitchen arch
        wallZ(4, -5, 5, wall, {{-2.6f, -1.4f}});          // east, dormitory arch

        // Front door: barred until six (milestone 2 adds the porch beyond it).
        m_frontDoor = block({0, 1.1f, 5}, {1.2f, 2.2f, 0.1f}, mat(0x2A1E14), true);
        m_frontDoorSolid = m_solids.size() - 1;
        block({0, 1.2f, 4.92f}, {1.3f, 0.12f, 0.08f}, mat(0x1A1A1A)); // the bar
        addInteractable("front_door", box({0, 1.1f, 4.95f}, {1.2f, 2.2f, 0.2f}), [this](const std::string&) {
            sfx("door_rattle");
        });

        // Lamp Room door, hinged on its west edge.
        m_lampDoor.position = {-0.6f, 0.0f, -5.0f};
        Entity ld = world().create();
        world().add<MeshRenderer>(ld, m_cube, mat(0x2A1E14));
        m_lampDoor.parts.push_back({ld, Transform{{0.6f, 1.1f, 0.0f}, quat(1, 0, 0, 0), {1.2f, 2.2f, 0.08f}}});
        m_solids.push_back({box({0, 1.1f, -5}, {1.2f, 2.2f, 0.2f})});
        m_lampDoorSolid = m_solids.size() - 1;
        addInteractable("lamp_door", box({0, 1.1f, -5}, {1.2f, 2.2f, 0.3f}), [this](const std::string&) {
            sfx("door_creak", 0.8f);
            bool open = !m_lampDoorOpen;
            m_lampDoorOpen = open;
            m_solids[m_lampDoorSolid].enabled = !open;
            findInteractable("lamp_door")->box = open ? box({-0.6f, 1.1f, -5.6f}, {0.3f, 2.2f, 1.2f}) : box({0, 1.1f, -5}, {1.2f, 2.2f, 0.3f});
            float from = m_lampDoor.yaw, to = open ? -math::kPi * 0.5f : 0.0f;
            tween(1.0f, [this, from, to](float t) { m_lampDoor.yaw = math::lerp(from, to, t); });
        });

        // Desk and the note.
        block({1.6f, 0.4f, -3.2f}, {1.6f, 0.8f, 0.7f}, mat(0x4A3A28), true);
        m_note = block({1.4f, 0.805f, -3.2f}, {0.2f, 0.01f, 0.3f}, mat(0xD8D0B8));
        addInteractable("note", box({1.4f, 0.82f, -3.2f}, {0.3f, 0.06f, 0.4f}), [this](const std::string&) {
            sfx("page", 0.6f);
            openPanel([this] { return noteText(); });
        });

        // Ledger on its lectern.
        block({3.2f, 0.55f, -4.2f}, {0.5f, 1.1f, 0.4f}, mat(0x3A2C1E), true);
        Entity ledger = block({3.2f, 1.13f, -4.2f}, {0.4f, 0.06f, 0.3f}, mat(0x5A1F1A));
        world().get<Transform>(ledger).rotation = glm::angleAxis(math::radians(20.0f), math::kRight);
        addInteractable("ledger", box({3.2f, 1.15f, -4.2f}, {0.5f, 0.2f, 0.4f}), [this](const std::string& sel) { useLedger(sel); });

        // Clock on the east wall, stopped at 5:40.
        block({3.85f, 1.5f, 0.5f}, {0.25f, 1.8f, 0.5f}, mat(0x2A1C12), true);
        block({3.72f, 1.9f, 0.5f}, {0.02f, 0.36f, 0.36f}, glow(0xC8C0A0, 0.35f));
        m_hourHand.position = {3.70f, 1.9f, 0.5f};
        m_minuteHand.position = {3.69f, 1.9f, 0.5f};
        Entity hh = world().create();
        world().add<MeshRenderer>(hh, m_cube, mat(0x101010));
        m_hourHand.parts.push_back({hh, Transform{{0, 0.05f, 0}, quat(1, 0, 0, 0), {0.01f, 0.10f, 0.02f}}});
        Entity mh = world().create();
        world().add<MeshRenderer>(mh, m_cube, mat(0x101010));
        m_minuteHand.parts.push_back({mh, Transform{{0, 0.07f, 0}, quat(1, 0, 0, 0), {0.01f, 0.14f, 0.02f}}});
        setClockHands(340);
        addInteractable("clock", box({3.75f, 1.5f, 0.5f}, {0.4f, 1.8f, 0.6f}), [this](const std::string& sel) {
            if (m_state.seq() >= 9) return sfx("clunk");
            if (!m_state.get("clock_wound") && sel.empty()) {
                sfx("clock_wind");
                m_state.set("clock_wound", 1);
                return;
            }
            tap();
        });

        // Bell rope with seven knots, the lowest one dark.
        block({-1.2f, 1.8f, 4.5f}, {0.05f, 2.4f, 0.05f}, mat(0x8A7A5A));
        for (int i = 0; i < 7; ++i)
            ball({-1.2f, 2.6f - 0.25f * i, 4.5f}, 0.05f, mat(i == 6 ? 0x1A1412 : 0xB8A888));
        addInteractable("bell_rope", box({-1.2f, 1.6f, 4.5f}, {0.3f, 2.4f, 0.3f}), [this](const std::string&) { pullBell(); });

        // Coat hooks: seven pegs, six identical coats.
        for (int i = 0; i < 7; ++i) {
            float x = 1.2f + i * (2.2f / 6.0f);
            block({x, 1.7f, 4.85f}, {0.04f, 0.04f, 0.1f}, mat(0x6A5A40));
            if (i < 6) block({x, 1.25f, 4.82f}, {0.35f, 0.9f, 0.1f}, mat(0x22252B));
        }
        addInteractable("coat_hooks", box({2.3f, 1.4f, 4.8f}, {2.6f, 1.0f, 0.3f}), [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look(m_state.seq() < 9 ? "Seven hooks. Six coats. They are all the same coat." : "Seven hooks. Seven coats.");
        });

        // The Row: a shelf with six lanterns and one empty place.
        block({-3.85f, 1.3f, 0.6f}, {0.25f, 0.05f, 4.6f}, mat(0x3A2C1E));
        struct RowDef {
            unsigned flame;
            float strength;
            float flameSize;
        };
        const RowDef defs[6] = {{0xA01808, 0.5f, 0.06f}, {0xC05010, 0.4f, 0.03f}, {0xC05010, 0.4f, 0.03f},
                                {0xC05010, 0.4f, 0.03f}, {0xE0A030, 0.8f, 0.06f}, {0xFFE0B0, 1.0f, 0.06f}};
        for (int n = 1; n <= 7; ++n) {
            float z = -1.5f + 0.7f * (n - 1);
            vec3 base{-3.8f, 1.325f, z};
            if (n <= 6) {
                const RowDef& d = defs[n - 1];
                block(base + vec3(0, 0.1f, 0), {0.12f, 0.2f, 0.12f}, mat(0x3A3020));
                Entity flame = block(base + vec3(0, 0.12f, 0), vec3(d.flameSize), glow(d.flame, d.strength));
                block(base + vec3(0.07f, 0.04f, 0), {0.01f, 0.03f, 0.06f}, mat(0xB09040));
                m_rowFlames[n - 1] = flame;
                std::string id = "row_" + std::to_string(n);
                addInteractable(id, box(base + vec3(0, 0.1f, 0), {0.25f, 0.3f, 0.25f}), [this](const std::string& sel) {
                    if (sel.empty()) {
                        sfx("sting", 0.7f);
                        m_flash = 0.6f;
                        return;
                    }
                    if (sel == "snuff_tag") return sfx("hiss");
                    tap();
                });
            } else {
                // Position 7 is empty: the lantern placed there slides back (the Row holds six).
                m_row7Body = block(base + vec3(0, 0.1f, 0), {0.12f, 0.2f, 0.12f}, mat(0x3A3020));
                m_row7Flame = block(base + vec3(0, 0.12f, 0), vec3(0.06f), glow(0xFFD9A0, 1.2f));
                setVisible(m_row7Body, false);
                setVisible(m_row7Flame, false);
                addInteractable("row_slot_7", box(base + vec3(0, 0.1f, 0), {0.25f, 0.3f, 0.4f}), [this](const std::string& sel) {
                    if (sel == "lantern_lit" && m_state.seq() < 8) {
                        setVisible(m_row7Body, true);
                        setVisible(m_row7Flame, true);
                        after(0.6f, [this] {
                            setVisible(m_row7Body, false);
                            setVisible(m_row7Flame, false);
                            sfx("clunk");
                        });
                        return;
                    }
                    tap();
                });
            }
        }

        light({0, 2.7f, 0}, 0xFFB070, 0.8f, 9.0f, 0.04f, 0.6f);
        light({-3.5f, 1.4f, 2.2f}, 0xFFD9A0, 0.5f, 3.0f, 0.08f, 2.0f);
        m_rowGlowB = light({-3.5f, 1.4f, -1.2f}, 0xA01808, 0.4f, 3.0f, 0.12f, 1.3f);
    }

    void buildKitchen() {
        const unsigned wall = 0x34362E;
        floorAndCeiling(-10, -4, -5, 1, 0x26231F, 0x1A1714);
        wallX(-5, -10, -4, wall);
        wallX(1, -10, -4, wall, {{-9.1f, -7.9f}}); // pantry arch
        wallZ(-10, -5, 1, wall);

        block({-9.4f, 0.45f, -3.0f}, {0.7f, 0.9f, 1.2f}, mat(0x1C1C1C), true);
        block({-9.04f, 0.5f, -3.0f}, {0.02f, 0.3f, 0.5f}, glow(0xFF5A10, 1.0f));
        ball({-9.4f, 1.15f, -3.0f}, 0.25f, mat(0x2A2A2A));
        addInteractable("pot", box({-9.4f, 1.15f, -3.0f}, {0.6f, 0.5f, 0.6f}), [this](const std::string& sel) {
            if (!sel.empty()) return tap();
            look("It is not soup.");
        });
        block({-6.5f, 0.375f, -2.0f}, {1.8f, 0.75f, 0.9f}, mat(0x3E3022), true);
        block({-6.9f, 0.8f, -2.1f}, {0.25f, 0.1f, 0.25f}, mat(0x5A5048)); // a bowl
        light({-8.9f, 0.8f, -3.0f}, 0xFF6A20, 1.4f, 6.0f, 0.15f, 7.0f);
    }

    void buildPantry() {
        const unsigned wall = 0x2E3036;
        floorAndCeiling(-10, -7, 1, 5, 0x22221F, 0x18181A);
        wallX(5, -10, -7, wall);
        wallZ(-10, 1, 5, wall);
        wallZ(-7, 1, 5, wall);
        // Shelves on the west wall.
        for (int i = 0; i < 3; ++i) block({-9.8f, 0.7f + i * 0.55f, 3.2f}, {0.35f, 0.04f, 1.6f}, mat(0x3A2E22));
        for (int i = 0; i < 5; ++i) block({-9.8f, 0.82f + (i % 3) * 0.55f, 2.6f + i * 0.3f}, {0.15f, 0.2f, 0.15f}, mat(0x4A4A40));

        block({-9.5f, 0.5f, 2.0f}, {0.7f, 1.0f, 0.7f}, mat(0xB8B49A), true);
        addInteractable("drum_pale", box({-9.5f, 0.5f, 2.0f}, {0.8f, 1.1f, 0.8f}), [this](const std::string& sel) {
            if (sel == "can_empty") {
                sfx("pour");
                m_state.swap("can_empty", "can_full");
                return;
            }
            if (sel == "lantern_named") {
                sfx("pour");
                m_state.swap("lantern_named", "lantern_pale");
                return;
            }
            if (sel == "lantern_unlit") return sfx("clunk");
            tap();
        });

        block({-9.6f, 0.3f, 4.4f}, {0.45f, 0.6f, 0.45f}, mat(0x0C0C0E), true);
        m_caskLid = block({-9.6f, 0.62f, 4.4f}, {0.42f, 0.04f, 0.42f}, mat(0x141416));
        for (int i = 0; i < 7; ++i) {
            Entity t = block({-9.75f + i * 0.05f, 0.645f, 4.4f}, {0.012f, 0.01f, 0.14f}, mat(0xB09040));
            if (i == 6) {
                setVisible(t, false);
                m_caskTally7 = t;
            }
        }
        addInteractable("cask_black", box({-9.6f, 0.35f, 4.4f}, {0.55f, 0.75f, 0.55f}), [this](const std::string& sel) {
            if (m_state.seq() == 3 && (sel == "lantern_named" || sel == "lantern_pale")) {
                vec3 p0 = world().get<Transform>(m_caskLid).position;
                tween(0.8f, [this, p0](float t) { world().get<Transform>(m_caskLid).position = p0 + vec3(0.0f, 0.0f, -0.3f * t); });
                sfx("pour_dark");
                m_state.swap(sel, "lantern_dark");
                setVisible(m_caskTally7, true);
                after(2.0f, [this] { advance(4); });
                return;
            }
            if (sel == "can_empty" || sel == "can_full") return sfx("hiss");
            sfx("clunk");
        });

        // The hatch, flush in the floor, with an iron ring.
        m_hatch = block({-8.5f, 0.03f, 3.5f}, {1.2f, 0.06f, 1.2f}, mat(0x3A2A1A));
        block({-8.5f, 0.065f, 3.8f}, {0.25f, 0.01f, 0.04f}, mat(0x2A2A2A));
        addInteractable("hatch", box({-8.5f, 0.05f, 3.5f}, {1.2f, 0.15f, 1.2f}), [this](const std::string&) { useHatch(); });

        light({-8.5f, 2.6f, 3.0f}, 0x8090A0, 0.5f, 4.0f, 0.03f, 0.4f);
    }

    void buildDormitory() {
        const unsigned wall = 0x2A2E38;
        floorAndCeiling(4, 10, -4, 4, 0x24242A, 0x18191E);
        wallX(-4, 4, 10, wall);
        wallX(4, 4, 10, wall);
        wallZ(10, -4, 4, wall);
        // The hall's east wall closes off z -5..-4 and 4..5 beyond the dorm.

        const char* tags[6] = {"SNUFF.", "The name is scratched off.", "The name is scratched off.",
                               "The name is scratched off.", "TALLOW.", "WICK."};
        for (int i = 0; i < 7; ++i) {
            float z = -3.3f + 1.1f * i;
            vec3 c{8.95f, 0.0f, z};
            block(c + vec3(0, 0.2f, 0), {1.9f, 0.4f, 0.8f}, mat(0x2A2018), true);
            block(c + vec3(-0.97f, 0.35f, 0), {0.04f, 0.1f, 0.2f}, mat(0xB09040)); // foot tag
            if (i < 6) {
                block(c + vec3(0, 0.46f, 0), {1.85f, 0.12f, 0.75f}, mat(0x6A6A66));
                std::string text = std::string(tags[i]) + " The dust is undisturbed.";
                addInteractable("bed_" + std::to_string(i + 1), box(c + vec3(0, 0.3f, 0), {1.9f, 0.6f, 0.8f}),
                                [this, text](const std::string& sel) {
                                    if (!sel.empty()) return tap();
                                    look(text);
                                });
            } else {
                // Bed 7 starts as a bare frame. After step 1 it is made up, with something under the blanket.
                m_bed7Mattress = block(c + vec3(0, 0.46f, 0), {1.85f, 0.12f, 0.75f}, mat(0xC8C4B8));
                m_bed7Blanket = block(c + vec3(-0.25f, 0.56f, 0), {1.2f, 0.06f, 0.78f}, mat(0x5A1F1A));
                m_bed7Lump = block(c + vec3(-0.25f, 0.62f, 0), {0.15f, 0.2f, 0.15f}, mat(0x5A1F1A));
                m_bed7Lantern = block(c + vec3(-0.25f, 0.62f, 0), {0.12f, 0.2f, 0.12f}, mat(0x3A3020));
                for (Entity e : {m_bed7Mattress, m_bed7Blanket, m_bed7Lump, m_bed7Lantern}) setVisible(e, false);
                Interactable& bed = addInteractable("bed7_blanket", box(c + vec3(0, 0.4f, 0), {1.9f, 0.6f, 0.8f}),
                                                    [this](const std::string& sel) { useBed7(sel); });
                (void)bed;
            }
        }
        m_dormLight = light({7.0f, 2.7f, 0.0f}, 0x6070A0, 0.6f, 8.0f, 0.02f, 0.3f);
    }

    void buildLampRoom() {
        const unsigned wall = 0x302C24;
        floorAndCeiling(-3, 3, -11, -5, 0x2A2620, 0x14120E, 6.0f);
        auto tallWallX = [&](float z, float x0, float x1) {
            block({(x0 + x1) * 0.5f, 3.0f, z}, {x1 - x0, 6.0f, kWallT}, mat(wall), true);
        };
        auto tallWallZ = [&](float x, float z0, float z1) {
            block({x, 3.0f, (z0 + z1) * 0.5f}, {kWallT, 6.0f, z1 - z0}, mat(wall), true);
        };
        tallWallX(-11, -3, 3);
        tallWallZ(-3, -11, -5);
        tallWallZ(3, -11, -5);
        // Above the hall's north wall the Lamp Room is taller: close the gap.
        block({0, 4.5f, -5.0f}, {6.0f, 3.0f, kWallT}, mat(wall));
        for (int i = -1; i <= 1; ++i) block({i * 1.6f, 3.2f, -10.88f}, {0.9f, 1.6f, 0.05f}, mat(0x8090A0, 0.25f));

        block({0, 0.5f, -8.0f}, {1.2f, 1.0f, 1.2f}, mat(0x3A3A3A), true);
        m_lampSphere = ball({0, 2.2f, -8.0f}, 0.7f, glow(0xFFD070, 0.6f));
        for (int i = 0; i < 8; ++i) {
            float a = i * math::kTau / 8.0f;
            block({std::cos(a) * 0.85f, 2.2f, -8.0f + std::sin(a) * 0.85f}, {0.04f, 2.0f, 0.04f}, mat(0x2A2620));
        }
        m_canOnPlinth = block({0.35f, 1.12f, -7.7f}, {0.15f, 0.24f, 0.1f}, mat(0x7A7A70));
        setVisible(m_canOnPlinth, false);
        m_lampLight = light({0, 2.2f, -8.0f}, 0xFFD070, 0.6f, 14.0f, 0.3f, 0.5f);
        addInteractable("lamp", box({0, 2.0f, -8.0f}, {1.8f, 2.4f, 1.8f}), [this](const std::string& sel) { useLamp(sel); });
    }

    // ----- NPCs (section 7) ----------------------------------------------------------

    void addPart(Rig& rig, MeshRef mesh, const Material& m, vec3 local, vec3 scale) {
        Entity e = world().create();
        world().add<MeshRenderer>(e, mesh, m);
        rig.parts.push_back({e, Transform{local, quat(1, 0, 0, 0), scale}});
    }

    void buildNpcs() {
        // Wick: seven primitives.
        m_wick.position = {1.2f, 0.0f, -2.0f};
        addPart(m_wick, m_cube, mat(0x1E232B), {-0.11f, 0.35f, 0}, {0.14f, 0.7f, 0.16f});
        addPart(m_wick, m_cube, mat(0x1E232B), {0.11f, 0.35f, 0}, {0.14f, 0.7f, 0.16f});
        addPart(m_wick, m_cube, mat(0x2C3440), {0, 1.05f, 0}, {0.45f, 0.7f, 0.25f});
        addPart(m_wick, m_cube, mat(0x2C3440), {-0.29f, 1.08f, 0}, {0.1f, 0.6f, 0.12f});
        addPart(m_wick, m_cube, mat(0x2C3440), {0.29f, 1.08f, 0}, {0.1f, 0.6f, 0.12f});
        addPart(m_wick, m_sphere, mat(0xC8B8A0), {0, 1.58f, 0}, vec3(0.32f));
        addPart(m_wick, m_cube, glow(0xFFE0B0, 1.0f), {0, 1.15f, -0.13f}, vec3(0.07f));
        m_wickLight = light({0, 0, 0}, 0xFFE0B0, 0.4f, 2.5f, 0.06f, 3.0f);
        addInteractable("wick", span({0.85f, 0.0f, -2.35f}, {1.55f, 1.8f, -1.65f}), [this](const std::string& sel) { talkTo(m_wickDef, sel); });

        // Tallow: four primitives, one arm, back to the room.
        m_tallow.position = {-8.9f, 0.0f, -3.0f};
        m_tallow.yaw = math::kPi * 0.5f; // faces west, toward the stove
        addPart(m_tallow, m_cube, mat(0x8A7E5A), {0, 0.675f, 0}, {0.5f, 1.35f, 0.4f});
        addPart(m_tallow, m_sphere, mat(0xB0A888), {0, 1.52f, 0}, vec3(0.34f));
        addPart(m_tallow, m_cube, mat(0x8A7E5A), {0.3f, 1.0f, -0.12f}, {0.1f, 0.55f, 0.12f});
        addPart(m_tallow, m_cube, glow(0xE0A030, 0.8f), {0, 1.0f, -0.21f}, vec3(0.07f));
        m_tallowLight = light({0, 0, 0}, 0xE0A030, 0.35f, 2.5f, 0.08f, 2.0f);
        addInteractable("tallow", span({-9.25f, 0.0f, -3.35f}, {-8.55f, 1.8f, -2.65f}), [this](const std::string& sel) { talkTo(m_tallowDef, sel); });

        defineDialogue();
    }

    void defineDialogue() {
        auto seqAtLeast = [](int n) { return [n](const GameState& s) { return s.seq() >= n; }; };

        // ---- Wick
        m_wickDef.name = "WICK";
        m_wickDef.color = rgb(0xFFE0B0);
        m_wickDef.blip = "blip_wick";
        m_wickDef.fallback = "Keep that.";
        m_wickDef.talk = {
            {"W_SEATED", seqAtLeast(9), NodeMode::Cycle,
             {"That's it, then.", "Flint.", "I would have stopped you. It doesn't count if I stop you.", "Go down. Your chair is cold. It warms."}},
            {"W_HATCH", seqAtLeast(6), NodeMode::Once,
             {"The hatch is open. I can feel the cold of it from here.", "My chair is down there. I have never sat in it."}},
            {"W_ANSWERED", seqAtLeast(1), NodeMode::Once,
             {"You answered it.", "Why would you answer it.", "Somebody has made up the seventh bed. I didn't make it up."}},
            {"W_DAWN", [](const GameState& s) { return s.get("rung_out") && s.seq() < 9; }, NodeMode::Once,
             {"Six. Door's open. Go on.", "Don't turn round on the causeway. Not for knocking."}},
            {"W_INTRO", [](const GameState& s) { return !s.get("met_wick"); }, NodeMode::Normal,
             {"You're the relief? Good.", "Fill the Lamp. Wind the clock. Ring out at six.", "Touch nothing else."},
             [this] {
                 m_state.give("can_empty");
                 m_state.set("met_wick", 1);
                 sfx("take");
                 m_invTimer = 3.0f;
             }},
            {"W_IDLE", nullptr, NodeMode::Cycle,
             {"Pale drum. In the pantry. The pale one.", "Two hundred and twelve nights. I keep a count. The others stopped.",
              "If you hear knocking, it's the pipes.", "We don't have pipes.", "I can't tell you anything. It doesn't count if you're told."}},
        };
        auto wshow = [](std::vector<std::string> lines) { return DialogueNode{"", nullptr, NodeMode::Normal, std::move(lines)}; };
        m_wickDef.show = {
            {"papers", wshow({"One night. That is what mine said."})},
            {"can_empty", wshow({"Pale drum, then the Lamp. Then leave it alone."})},
            {"can_full", wshow({"Pale drum, then the Lamp. Then leave it alone."})},
            {"charcoal", wshow({"She gave you that. Of course she did."})},
            {"lantern_unlit", wshow({"Where did you -- that was under a blanket.", "Put it back. Make the bed over it. Ring out at six."})},
            {"lantern_named", wshow({"Flint. Who told you Flint?", "Nobody tells. That's the rule.", "Leave it cold. A cold lantern is only brass."})},
            {"lantern_pale", wshow({"Flint. Who told you Flint?", "Nobody tells. That's the rule.", "Leave it cold. A cold lantern is only brass."})},
            {"lantern_dark", wshow({"Flint. Who told you Flint?", "Nobody tells. That's the rule.", "Leave it cold. A cold lantern is only brass."})},
            {"lantern_lit", wshow({"It took.", "They were all lit off the big one. Every one of us.", "Them. Every one of them."})},
            {"snuff_tag", wshow({"It gave you its tag.", "Put it back.", "No. You can't, can you."})},
            {"snuff_lantern", wshow({"Don't hold that up to me.", "That is all of it. That is the whole of Snuff, in there."})},
        };

        nameShowNodes(m_wickDef, {{"papers", "W_PAPERS"}, {"can_empty", "W_CAN"}, {"can_full", "W_CAN"}, {"charcoal", "W_CHAR"},
                                  {"lantern_unlit", "W_UNLIT"}, {"lantern_named", "W_NAMED"}, {"lantern_pale", "W_NAMED"},
                                  {"lantern_dark", "W_NAMED"}, {"lantern_lit", "W_LIT"}, {"snuff_tag", "W_TAG"}, {"snuff_lantern", "W_SNUFFL"}});

        // ---- Tallow
        m_tallowDef.name = "TALLOW";
        m_tallowDef.color = rgb(0xE0A030);
        m_tallowDef.blip = "blip_tallow";
        m_tallowDef.fallback = "That's yours, dear.";
        m_tallowDef.talk = {
            {"T_SEATED", seqAtLeast(9), NodeMode::Cycle,
             {"There. Doesn't that sit better.", "Snuff has been so tired, dear.",
              "I'm oldest now. Somebody will be thorough for me. Somebody always is."}},
            {"T_ANSWERED", seqAtLeast(1), NodeMode::Once,
             {"Did you knock back? Oh, you did. I felt it in the pots.", "That's manners.",
              "The dormitory's through the hall, dear, if you're tired. You will be tired."}},
            {"T_DAWN", [](const GameState& s) { return s.get("rung_out") && s.seq() < 9; }, NodeMode::Once,
             {"Six already. You could go. Most do.", "Most."}},
            {"T_INTRO", [](const GameState& s) { return !s.get("met_tallow"); }, NodeMode::Normal,
             {"Relief. They do keep sending relief.", "It knocks in threes, you'll notice. Nobody answers.",
              "It would be rude to answer, wouldn't it.", "Nobody's used Flint. I only mention it."},
             [this] { m_state.set("met_tallow", 1); }},
            {"T_IDLE", nullptr, NodeMode::Cycle,
             {"It's not for you, dear. It's not soup.", "Wick still counts his nights. Sweet. I stopped at three thousand.",
              "I can't tell you a thing. It doesn't count if I tell you.", "It knocks in threes. Nobody answers."}},
        };
        m_tallowDef.show = {
            {"papers", wshow({"One night. Yes. They all say one."})},
            {"can_empty", wshow({"Pale drum for the big one. Not the black. The black isn't for the Lamp."})},
            {"can_full", wshow({"Pale drum for the big one. Not the black. The black isn't for the Lamp."})},
            {"lantern_unlit",
             DialogueNode{"T_UNLIT", nullptr, NodeMode::Normal,
                          {"Blank tag. Poor thing doesn't know who it is.", "Wick won't lend his pen. Stove's full of charcoal, though.",
                           "Charcoal writes."},
                          [this] {
                              if (m_state.seq() == 2 && !m_state.get("charcoal_given")) {
                                  m_state.give("charcoal");
                                  m_state.set("charcoal_given", 1);
                                  sfx("take");
                                  m_invTimer = 3.0f;
                              }
                          }}},
            {"lantern_named", wshow({"Flint. Suits.", "The big Lamp drinks pale. The little ones never would.",
                                     "Don't ask what's in the black cask. I render it. I don't name it."})},
            {"lantern_pale", wshow({"Flint. Suits.", "The big Lamp drinks pale. The little ones never would.",
                                    "Don't ask what's in the black cask. I render it. I don't name it."})},
            {"lantern_dark", wshow({"Heavy, isn't it. For what it is.", "They were all lit the same place, dear."})},
            {"lantern_lit", wshow({"Look at you. All lit up.", "Wick rings six and thinks that's all the bell knows.", "Six is for the door, dear."})},
            {"snuff_tag", wshow({"Oh, it let go. Good for Snuff.", "Nothing leaves the Row without its tag. I tried once.",
                                 "I used to have two of these."})},
            {"snuff_lantern", wshow({"Careful. That's a person, more or less.", "Less."})},
        };
        nameShowNodes(m_tallowDef, {{"papers", "T_PAPERS"}, {"can_empty", "T_CAN"}, {"can_full", "T_CAN"}, {"lantern_unlit", "T_UNLIT"},
                                    {"lantern_named", "T_NAMED"}, {"lantern_pale", "T_NAMED"}, {"lantern_dark", "T_DARK"},
                                    {"lantern_lit", "T_LIT"}, {"snuff_tag", "T_TAG"}, {"snuff_lantern", "T_SNUFFL"}});

        // ---- Snuff: a whisper at 12 characters a second. Its rules are in talkToSnuff().
        m_snuffDef.name = "SNUFF";
        m_snuffDef.color = rgb(0xA01808);
        m_snuffDef.blip = "blip_snuff";
        m_snuffDef.charsPerSecond = 12.0f;
        m_snuffDef.fallback = "...";
    }

    static void nameShowNodes(NpcDef& npc, const std::map<std::string, std::string>& ids) {
        for (auto& [item, node] : npc.show) {
            auto it = ids.find(item);
            if (node.id.empty() && it != ids.end()) node.id = it->second;
        }
    }

    // ----- interaction rules (section 11.4 / 11.5) ------------------------------------

    void interact(Interactable& it) {
        if (!it.enabled) return;
        it.use(m_state.selectedItem());
    }

    void useHatch() {
        int seq = m_state.seq();
        if (seq == 0) {
            int count = (m_time - m_lastHatchHit <= 4.0f) ? m_state.get("hatch_count") + 1 : 1;
            m_lastHatchHit = m_time;
            m_state.set("hatch_count", count);
            sfx("knock_player");
            if (count == 3) {
                m_state.set("hatch_count", 0);
                m_lastHatchHit = -100.0f;
                after(1.5f, [this] { sfx("knock4"); });
                after(3.6f, [this] { advance(1); });
            }
            return;
        }
        if (seq <= 5) {
            sfx("knock_player");
            after(2.0f, [this] { sfx("knock1", 0.4f); });
            return;
        }
        sfx("clunk");
    }

    void useBed7(const std::string& sel) {
        if (m_state.seq() >= 1 && !m_state.get("bed_open") && sel.empty()) {
            sfx("blanket");
            m_state.set("bed_open", 1);
            vec3 b0 = world().get<Transform>(m_bed7Blanket).position;
            vec3 l0 = world().get<Transform>(m_bed7Lump).position;
            tween(0.7f, [this, b0, l0](float t) {
                world().get<Transform>(m_bed7Blanket).position = b0 + vec3(-0.6f * t, 0.0f, 0.0f);
                world().get<Transform>(m_bed7Lump).position = l0 + vec3(-0.6f * t, 0.0f, 0.0f);
            });
            after(0.4f, [this] {
                setVisible(m_bed7Lump, false);
                setVisible(m_bed7Lantern, true);
            });
            return;
        }
        if (m_state.get("bed_open") && m_state.seq() == 1 && sel.empty()) {
            setVisible(m_bed7Lantern, false);
            m_state.give("lantern_unlit");
            m_invTimer = 3.0f;
            sfx("take");
            advance(2);
            return;
        }
        if (m_state.seq() == 0) return look("A bare frame. No mattress.");
        tap();
    }

    void useLedger(const std::string& sel) {
        int seq = m_state.seq();
        if (sel == "charcoal" && seq == 2 && m_state.has("lantern_unlit")) {
            sfx("scratch");
            m_ledgerWriteTime = m_time;
            openPanel([this] { return ledgerText(true); });
            m_state.take("charcoal");
            m_state.swap("lantern_unlit", "lantern_named");
            after(1.4f, [this] { sfx("whisper", 0.7f); });
            after(1.6f, [this] { advance(3); });
            return;
        }
        if (sel == "lantern_unlit" && seq < 3) return look("The tag is blank. The line is blank.");
        sfx("page", 0.6f);
        openPanel([this, seq] { return ledgerText(seq >= 3); });
    }

    void useLamp(const std::string& sel) {
        int seq = m_state.seq();
        bool fed = m_state.get("lamp_fed");
        if (!fed && sel == "can_full") {
            sfx("pour");
            m_state.take("can_full");
            setVisible(m_canOnPlinth, true);
            m_state.set("lamp_fed", 1);
            auto& lc = world().get<LightCtl>(m_lampLight);
            float b0 = lc.base;
            tween(2.0f, [this, b0](float t) {
                auto& l = world().get<LightCtl>(m_lampLight);
                l.base = math::lerp(b0, 2.2f, t);
                l.flicker = math::lerp(0.3f, 0.03f, t);
                world().get<MeshRenderer>(m_lampSphere).material.emissive = rgb(0xFFD070) * math::lerp(0.6f, 1.2f, t);
            });
            return;
        }
        if (sel == "can_empty") return sfx("clunk");
        if (sel == "lantern_dark" && seq == 4) {
            if (fed) {
                sfx("flame_catch");
                m_state.swap("lantern_dark", "lantern_lit");
                after(0.6f, [this] { advance(5); });
            } else {
                auto& lc = world().get<LightCtl>(m_lampLight);
                float b0 = lc.base;
                tween(0.3f, [this, b0](float t) { world().get<LightCtl>(m_lampLight).base = math::lerp(b0, 0.2f, t); });
                after(0.3f, [this, b0] {
                    tween(0.7f, [this, b0](float t) { world().get<LightCtl>(m_lampLight).base = math::lerp(0.2f, b0, t); });
                });
                sfx("hiss");
            }
            return;
        }
        if (sel == "lantern_pale") {
            sfx("flame_catch");
            after(1.0f, [this] {
                sfx("hiss");
                m_state.swap("lantern_pale", "lantern_named");
            });
            return;
        }
        tap();
    }

    void pullBell() {
        int seq = m_state.seq();
        if (seq >= 9) return sfx("clunk");
        if (m_state.get("six_reached") && !m_state.get("rung_out")) {
            // Ring out at six (the full dawn and the open front door arrive in milestone 2).
            m_state.set("rung_out", 1);
            m_state.set("door_barred", 0);
            sfx("bell_six");
            after(1.0f, [this] { sfx("bar_lift"); });
            app().audio().stopMusic(2.0f);
            after(2.0f, [this] { app().audio().playMusic(sound("mus_dawn"), currentMusicVolume(), 2.0f); });
            return;
        }
        int count = (m_time - m_lastBellPull <= 3.0f) ? m_state.get("bell_count") + 1 : 1;
        m_lastBellPull = m_time;
        bool armed = seq == 5 && m_state.has("lantern_lit");
        if (count < 7) {
            m_state.set("bell_count", count);
            if (armed) sfx("bell_dull", 0.3f + 0.08f * count);
            else sfx("clunk", 1.0f, 1.0f - 0.04f * count);
            return;
        }
        m_state.set("bell_count", 0);
        if (armed) {
            // Step 6 (the open hatch and the cellar arrive in milestone 3).
            sfx("bell_seven");
            after(2.0f, [this] { sfx("bolt"); });
            after(2.6f, [this] { sfx("hatch_open"); });
            after(3.0f, [this] { advance(6); });
        } else {
            sfx("clunk");
            after(0.5f, [this] { sfx("hiss", 0.5f); });
        }
    }

    // advance n: set seq, play the "right" cue, fire on_seq n (section 11.1, 11.7).
    void advance(int n) {
        m_state.set("seq", n);
        sfx("knock1");
        m_dipTimer = 0.4f;
        SD_INFO("RELIEF: seq -> {}", n);
        onSeq(n);
    }

    void onSeq(int n) {
        // Snuff's lantern on the Row dims a little with every step.
        if (n < 8) {
            auto& flame = world().get<MeshRenderer>(m_rowFlames[0]).material;
            flame.emissive = rgb(0xA01808) * std::max(0.1f, 0.5f - 0.04f * n);
        }
        switch (n) {
        case 1: {
            for (Entity e : {m_bed7Mattress, m_bed7Blanket, m_bed7Lump}) setVisible(e, true);
            Entity f = m_rowFlames[0];
            tween(0.2f, [this, f](float t) { world().get<MeshRenderer>(f).material.emissive = rgb(0xA01808) * math::lerp(0.46f, 1.5f, t); });
            after(0.2f, [this, f] {
                tween(0.8f, [this, f](float t) { world().get<MeshRenderer>(f).material.emissive = rgb(0xA01808) * math::lerp(1.5f, 0.46f, t); });
            });
            break;
        }
        case 2: {
            vec3 c0 = rgb(0x6070A0), c1 = rgb(0xB08060);
            tween(3.0f, [this, c0, c1](float t) { world().get<PointLightComponent>(m_dormLight).color = glm::mix(c0, c1, t); });
            break;
        }
        case 5: {
            auto& lc = world().get<LightCtl>(m_lampLight);
            float b0 = lc.base;
            vec3 c0 = rgb(0xFFD070), c1 = rgb(0xD8D060);
            tween(2.0f, [this, b0, c0, c1](float t) {
                world().get<LightCtl>(m_lampLight).base = math::lerp(b0, 1.6f, t);
                world().get<PointLightComponent>(m_lampLight).color = glm::mix(c0, c1, t);
            });
            app().audio().stopMusic(2.0f);
            after(2.0f, [this] { app().audio().playMusic(sound("mus_lit"), currentMusicVolume(), 2.0f); });
            m_hallFogEnd = 20.0f;
            m_carriedLight = light(camera.position, 0xFFD9A0, 1.2f, 7.0f, 0.02f, 5.0f);
            break;
        }
        default: break;
        }
    }

    // ----- dialogue ------------------------------------------------------------------

    void talkTo(NpcDef& npc, const std::string& sel) {
        if (!sel.empty()) {
            auto it = npc.show.find(sel);
            if (it != npc.show.end()) return playNode(npc, it->second);
            return playLines(npc, {npc.fallback}, nullptr, npc.name.substr(0, 1) + "_FALLBACK", 0);
        }
        for (auto& node : npc.talk) {
            if (node.when && !node.when(m_state)) continue;
            if (node.mode == NodeMode::Once && m_state.get("once_" + node.id)) continue;
            return playNode(npc, node);
        }
    }

    void playNode(NpcDef& npc, DialogueNode& node) {
        if (node.mode == NodeMode::Once) m_state.set("once_" + node.id, 1);
        if (node.mode == NodeMode::Cycle) {
            int i = m_state.get("cycle_" + node.id);
            m_state.set("cycle_" + node.id, i + 1);
            int k = i % static_cast<int>(node.lines.size());
            return playLines(npc, {node.lines[k]}, node.effect, node.id, k);
        }
        playLines(npc, node.lines, node.effect, node.id, 0);
    }

    // firstLine: index of lines[0] within its node, for the voice file name.
    void playLines(const NpcDef& npc, const std::vector<std::string>& lines, std::function<void()> onDone,
                   const std::string& nodeId = {}, int firstLine = 0, bool autoAdvance = false) {
        m_dialogue.clear();
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string voice = nodeId.empty() ? std::string() : nodeId + "_" + std::to_string(firstLine + static_cast<int>(i) + 1);
            m_dialogue.push_back({npc.name, npc.color, lines[i], npc.charsPerSecond, npc.blip, voice});
        }
        m_dialogueIndex = 0;
        m_dialogueShown = 0.0f;
        m_dialogueAuto = autoAdvance;
        m_dialogueHold = 0.0f;
        m_dialogueDone = std::move(onDone);
        startLineVoice();
    }

    void startLineVoice() {
        m_lineVoiced = false;
        if (!dialogueActive()) return;
        const std::string& v = m_dialogue[m_dialogueIndex].voice;
        if (v.empty()) return;
        SoundRef s = voice(v);
        if (s) {
            app().audio().play(s, 1.0f);
            m_lineVoiced = true;
        }
    }

    bool dialogueActive() const { return m_dialogueIndex < m_dialogue.size(); }

    void advanceDialogue() {
        const DialogueLine& line = m_dialogue[m_dialogueIndex];
        if (m_dialogueShown < static_cast<float>(line.text.size())) {
            m_dialogueShown = static_cast<float>(line.text.size()); // reveal the rest at once
            return;
        }
        ++m_dialogueIndex;
        m_dialogueShown = 0.0f;
        m_dialogueHold = 0.0f;
        startLineVoice();
        if (!dialogueActive()) {
            m_dialogue.clear();
            m_dialogueIndex = 0;
            if (m_dialogueDone) {
                auto fn = std::move(m_dialogueDone);
                m_dialogueDone = nullptr;
                fn();
            }
        }
    }

    void updateDialogue(float dt) {
        if (!dialogueActive()) return;
        const DialogueLine& line = m_dialogue[m_dialogueIndex];
        int before = static_cast<int>(m_dialogueShown);
        m_dialogueShown = std::min(static_cast<float>(line.text.size()), m_dialogueShown + dt * line.cps);
        int after = static_cast<int>(m_dialogueShown);
        if (!m_lineVoiced)
            for (int c = before + 1; c <= after; ++c)
                if (c % 3 == 0 && line.text[c - 1] != ' ') sfx(line.blip, 0.25f);
        if (m_dialogueAuto && m_dialogueShown >= static_cast<float>(line.text.size())) {
            m_dialogueHold += dt;
            if (m_dialogueHold > 1.6f) advanceDialogue();
        }
    }

    // ----- panels and look lines -----------------------------------------------------

    void openPanel(std::function<std::vector<std::string>()> content) {
        m_panelOpen = true;
        m_panel = std::move(content);
    }
    void closePanel() {
        m_panelOpen = false;
        m_panel = nullptr;
    }
    void look(const std::string& text) {
        m_lookText = text;
        m_lookTimer = 3.5f;
    }
    void tap() { sfx("tap", 0.6f); }

    std::vector<std::string> noteText() const {
        return {"RELIEF KEEPER --", "", "Fill the Lamp.", "Wind the clock.", "Ring out at six.", "Touch nothing else.", "",
                m_state.seq() >= 9 ? "-- F." : "-- W."};
    }
    std::vector<std::string> papersText() const {
        if (m_state.seq() >= 9) return {"SALLOW REACH WAYHOUSE", "KEEPER", "", "Name: FLINT", "Relieving: SNUFF"};
        return {"SALLOW REACH WAYHOUSE", "RELIEF KEEPER -- ONE NIGHT", "",
                std::string("Name: ") + (m_state.seq() >= 3 ? "FLINT" : "________"), "Relieving: ________"};
    }
    std::vector<std::string> ledgerText(bool named) const {
        std::vector<std::string> lines = {"KEEPERS OF THE LAMP AT SALLOW REACH", "", "~E. Marsh  ->  SNUFF", "(scratched out)",
                                          "(scratched out)", "(scratched out)", "Ines Koval  ->  TALLOW", "Peter Lund  ->  WICK"};
        if (!named) {
            lines.push_back("");
            return lines;
        }
        // While it writes itself, FLINT appears one letter at a time.
        float t = m_time - m_ledgerWriteTime;
        int letters = std::clamp(static_cast<int>(t / 0.22f), 0, 5);
        lines.push_back("________  ->  " + std::string("FLINT").substr(0, letters));
        lines.push_back("");
        if (letters == 5) lines.push_back("`Six for the door. Seven for the seat.");
        return lines;
    }

    // ----- player --------------------------------------------------------------------

    void updateLook(Input& in) {
        vec2 d = in.mouseDelta();
        m_yaw -= d.x * kLookSensitivity;
        m_pitch = math::clamp(m_pitch - d.y * kLookSensitivity, math::radians(-80.0f), math::radians(80.0f));
    }

    void updateMovement(Input& in, float dt) {
        vec3 fwd{-std::sin(m_yaw), 0.0f, -std::cos(m_yaw)};
        vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
        vec3 move = fwd * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W) + right * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D);
        if (glm::dot(move, move) < 1e-4f) return;
        move = glm::normalize(move) * kWalkSpeed * dt;
        vec3 before = m_pos;
        m_pos += move;
        collide(m_pos);
        float moved = glm::length(m_pos - before);
        m_stepDistance += moved;
        if (m_stepDistance > 0.55f) {
            m_stepDistance = 0.0f;
            std::uniform_int_distribution<int> pick(1, 4);
            std::uniform_real_distribution<float> pitch(0.9f, 1.1f);
            sfx("step_wood_" + std::to_string(pick(m_rng)), 0.35f, pitch(m_rng));
        }
    }

    // Collide-and-slide against every enabled solid, treating them as columns.
    void collide(vec3& p) {
        for (int iteration = 0; iteration < 3; ++iteration) {
            bool any = false;
            for (const Solid& s : m_solids) {
                if (!s.enabled) continue;
                if (s.box.max.y < 0.15f || s.box.min.y > 1.9f) continue; // floor plates and lintels
                Sphere sp{{p.x, glm::clamp(1.0f, s.box.min.y, s.box.max.y), p.z}, kPlayerRadius};
                auto c = geom::contact(sp, s.box);
                if (!c) continue;
                vec3 n{c->normal.x, 0.0f, c->normal.z};
                float len = glm::length(n);
                if (len < 1e-5f) continue;
                p += n / len * c->depth;
                any = true;
            }
            if (!any) break;
        }
    }

    void updateCamera() {
        camera.position = m_pos + vec3(0.0f, kEyeHeight, 0.0f);
        camera.rotation = math::fromYawPitch(m_yaw, m_pitch);
    }

    void updateInventoryKeys(Input& in) {
        const Key keys[4] = {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4};
        for (int i = 0; i < 4; ++i) {
            if (!in.pressed(keys[i])) continue;
            m_invTimer = 3.0f;
            if (m_state.selected == i || m_state.slots[i].empty()) m_state.selected = -1;
            else m_state.selected = i;
        }
        if (in.pressed(SDL_SCANCODE_Q) || in.pressed(MouseButton::Right)) {
            m_state.selected = -1;
            m_invTimer = 3.0f;
        }
        if (in.pressed(SDL_SCANCODE_F)) {
            std::string sel = m_state.selectedItem();
            if (sel == "papers") openPanel([this] { return papersText(); });
            else if (const ItemDef* d = findItem(sel)) {
                std::string text = d->examine;
                openPanel([text] { return std::vector<std::string>{text}; });
            }
        }
    }

    void updateHover() {
        Ray ray{camera.position, camera.forward()};
        float wallHit = kReach + 1.0f;
        for (const Solid& s : m_solids) {
            if (!s.enabled) continue;
            if (auto t = geom::raycast(ray, s.box)) wallHit = std::min(wallHit, *t);
        }
        m_hover = nullptr;
        float best = kReach;
        for (auto& it : m_interactables) {
            if (!it->enabled) continue;
            auto t = geom::raycast(ray, it->box);
            if (!t || *t > best || *t > wallHit + 0.05f) continue;
            best = *t;
            m_hover = it.get();
        }
    }

    // ----- world updates ---------------------------------------------------------------

    void runTimers(float dt) {
        // Tweens and delayed calls. Callbacks may add more, so iterate over a moved-out list.
        auto tweens = std::move(m_tweens);
        m_tweens.clear();
        for (auto& tw : tweens) {
            tw.t += dt;
            float k = math::saturate(tw.t / tw.duration);
            tw.apply(smooth(k));
            if (k < 1.0f) m_tweens.push_back(std::move(tw));
        }
        auto delayed = std::move(m_delayed);
        m_delayed.clear();
        for (auto& d : delayed) {
            d.remaining -= dt;
            if (d.remaining <= 0.0f) d.fn();
            else m_delayed.push_back(std::move(d));
        }
    }

    void tween(float duration, std::function<void(float)> apply) {
        apply(0.0f);
        m_tweens.push_back({0.0f, std::max(duration, 1e-3f), std::move(apply)});
    }
    void after(float seconds, std::function<void()> fn) { m_delayed.push_back({seconds, std::move(fn)}); }

    void updateWorld(float dt) {
        int seq = m_state.seq();
        vec3 hatchPos{-8.5f, 0.0f, 3.5f};

        // The hook: three knocks from under the pantry floor every 35 s until answered.
        if (seq == 0) {
            m_knockTimer -= dt;
            if (m_knockTimer <= 0.0f) {
                m_knockTimer = 35.0f;
                float d = glm::length(m_pos - hatchPos);
                sfx("knock3", std::max(0.15f, 1.0f - d / 20.0f));
            }
        }

        // The clock runs from 5:40 to 6:00, one minute every 6 s, once wound.
        if (m_state.get("clock_wound") && seq < 9 && m_state.get("clock_min") < 360) {
            m_clockTimer += dt;
            m_tickTimer += dt;
            if (m_tickTimer >= 1.0f) {
                m_tickTimer -= 1.0f;
                m_tickAlt = !m_tickAlt;
                if (m_area == "hall") sfx("clock_tick", 0.5f, m_tickAlt ? 1.0f : 0.94f);
            }
            if (m_clockTimer >= 6.0f) {
                m_clockTimer -= 6.0f;
                int minute = m_state.get("clock_min") + 1;
                m_state.set("clock_min", minute);
                setClockHands(minute);
                if (minute >= 360) {
                    m_state.set("six_reached", 1);
                    sfx("clock_six");
                }
            }
        }

        // Kitchen pot.
        if (m_area == "kitchen" && seq < 9) {
            m_bubbleTimer -= dt;
            if (m_bubbleTimer <= 0.0f) {
                std::uniform_real_distribution<float> u(5.0f, 9.0f);
                m_bubbleTimer = u(m_rng);
                sfx("bubble", 0.5f);
            }
        }

        // NPC poses. Wick turns to face you; Tallow stirs with her one arm and never turns.
        vec3 toPlayer = m_pos - m_wick.position;
        float targetYaw = std::atan2(-toPlayer.x, -toPlayer.z);
        float diff = std::remainder(targetYaw - m_wick.yaw, math::kTau);
        m_wick.yaw += diff * (1.0f - std::exp(-4.0f * dt));
        applyRig(m_wick);
        m_tallow.parts[2].local.position.y = 1.0f + 0.05f * std::sin(m_time * math::kTau * 0.5f);
        applyRig(m_tallow);
        applyRig(m_lampDoor);
        placeLight(m_wickLight, m_wick, {0, 1.15f, -0.4f});
        placeLight(m_tallowLight, m_tallow, {0, 1.0f, -0.4f});

        if (world().valid(m_carriedLight)) {
            bool lit = m_state.has("lantern_lit");
            world().get<PointLightComponent>(m_carriedLight).enabled = lit;
            world().get<Transform>(m_carriedLight).position = camera.position + camera.rotation * vec3(0.25f, -0.3f, -0.4f);
        }
    }

    void applyRig(Rig& rig) {
        quat q = glm::angleAxis(rig.yaw, math::kUp);
        for (auto& p : rig.parts) {
            Transform& t = world().get<Transform>(p.e);
            t.position = rig.position + q * p.local.position;
            t.rotation = q * p.local.rotation;
            t.scale = p.local.scale;
        }
    }
    void placeLight(Entity light, const Rig& rig, vec3 local) {
        world().get<Transform>(light).position = rig.position + glm::angleAxis(rig.yaw, math::kUp) * local;
    }

    void setClockHands(int minuteOfDay) {
        float minute = static_cast<float>(minuteOfDay % 60);
        float hour = static_cast<float>((minuteOfDay / 60) % 12) + minute / 60.0f;
        // The face looks west (-X); hands rotate about the X axis.
        m_minuteHand.parts[0].local.rotation = glm::angleAxis(minute / 60.0f * math::kTau, vec3(1, 0, 0));
        m_hourHand.parts[0].local.rotation = glm::angleAxis(hour / 12.0f * math::kTau, vec3(1, 0, 0));
        // Rotate the offset too so the hand pivots at the centre of the face.
        m_minuteHand.parts[0].local.position = m_minuteHand.parts[0].local.rotation * vec3(0, 0.07f, 0);
        m_hourHand.parts[0].local.position = m_hourHand.parts[0].local.rotation * vec3(0, 0.05f, 0);
        applyRig(m_minuteHand);
        applyRig(m_hourHand);
    }

    void updateLights() {
        float dip = m_dipTimer > 0.0f ? 0.3f : 1.0f;
        m_dipTimer = std::max(0.0f, m_dipTimer - static_cast<float>(app().timing().frameSeconds));
        for (auto [e, light, ctl] : world().view<PointLightComponent, LightCtl>().each()) {
            float t = m_time * ctl.hz + ctl.phase;
            float noise = 0.6f * std::sin(t * 6.283f) + 0.3f * std::sin(t * 13.7f + 1.3f) + 0.1f * std::sin(t * 29.1f + 0.4f);
            light.intensity = ctl.base * (1.0f + ctl.flicker * noise) * dip;
        }
    }

    // ----- areas -----------------------------------------------------------------------

    const Area* areaAt(vec3 p) const {
        for (const auto& a : m_areas)
            if (p.x >= a.box.min.x && p.x <= a.box.max.x && p.z >= a.box.min.z && p.z <= a.box.max.z) return &a;
        return nullptr;
    }
    float currentMusicVolume() const {
        const Area* a = areaAt(m_pos);
        return 0.9f * (a ? a->music : 1.0f);
    }
    void applyAreaImmediate(const Area* a) {
        if (!a) return;
        m_area = a->id;
        environment.ambient = a->ambient;
        environment.fog = true;
        environment.fogColor = a->fogColor;
        environment.clearColor = a->fogColor;
        environment.fogStart = a->fogStart;
        environment.fogEnd = a->id == "hall" ? m_hallFogEnd : a->fogEnd;
    }
    void updateAreas(float dt) {
        const Area* a = areaAt(m_pos);
        if (!a) return;
        if (a->id != m_area) {
            m_area = a->id;
            app().audio().fadeMusicTo(currentMusicVolume(), 1.0f);
        }
        // Ease the environment toward the current area's look (about a second).
        float k = 1.0f - std::exp(-3.0f * dt);
        float fogEnd = a->id == "hall" ? m_hallFogEnd : a->fogEnd;
        environment.ambient = glm::mix(environment.ambient, a->ambient, k);
        environment.fogColor = glm::mix(environment.fogColor, a->fogColor, k);
        environment.clearColor = environment.fogColor;
        environment.fogStart = math::lerp(environment.fogStart, a->fogStart, k);
        environment.fogEnd = math::lerp(environment.fogEnd, fogEnd, k);
    }

    // ----- audio -----------------------------------------------------------------------

    SoundRef sound(const std::string& id) {
        auto it = m_sounds.find(id);
        if (it != m_sounds.end()) return it->second;
        SoundRef s = app().audio().load("sounds/" + id + ".wav");
        m_sounds[id] = s;
        return s;
    }
    void sfx(const std::string& id, float volume = 1.0f, float pitch = 1.0f) { app().audio().play(sound(id), volume, pitch); }
    // Voice lines are optional: look once, remember a miss, and never log about it.
    SoundRef voice(const std::string& id) {
        auto it = m_voices.find(id);
        if (it != m_voices.end()) return it->second;
        SoundRef s;
        if (assets::readBytes("voice/" + id + ".wav")) s = app().audio().load("voice/" + id + ".wav");
        m_voices[id] = s;
        return s;
    }

    // ----- UI (section 5) ----------------------------------------------------------------

    void drawUi(Renderer& r) {
        Overlay2D& ov = r.overlay();
        ivec2 size = r.frameSize();
        float w = static_cast<float>(size.x), h = static_cast<float>(size.y);
        float ui = std::max(1.0f, h / 720.0f); // scale with window height

        bool uiOpen = dialogueActive() || m_panelOpen;

        // Cursor: a dot, or a hollow square over anything interactable.
        if (!uiOpen && !m_paused) {
            vec2 c{w * 0.5f, h * 0.5f};
            if (m_hover) ov.rectOutline(c - vec2(5.0f * ui), vec2(10.0f * ui), {1, 1, 1, 0.6f}, 1.5f * ui);
            else ov.rect(c - vec2(1.5f * ui), vec2(3.0f * ui), {1, 1, 1, 0.35f});
        }

        // Inventory: four squares, bottom centre.
        bool showInv = m_state.selected >= 0 || m_invTimer > 0.0f;
        if (showInv && !uiOpen) {
            float s = 40.0f * ui, gap = 8.0f * ui;
            float x0 = w * 0.5f - (4 * s + 3 * gap) * 0.5f, y0 = h - s - 48.0f * ui;
            for (int i = 0; i < 4; ++i) {
                vec2 p{x0 + i * (s + gap), y0};
                ov.rect(p, {s, s}, {0, 0, 0, 0.45f});
                const ItemDef* d = findItem(m_state.slots[i]);
                if (d) {
                    ov.rect(p + vec2(6.0f * ui), vec2(s - 12.0f * ui), rgba(d->color, 0.95f));
                    if (d->dot) ov.rect(p + vec2(s * 0.5f - 4.0f * ui, 10.0f * ui), vec2(8.0f * ui), rgba(d->dot));
                }
                char key[2] = {static_cast<char>('1' + i), 0};
                ov.text(p + vec2(3.0f * ui, 2.0f * ui), key, {1, 1, 1, 0.45f}, 1.2f * ui);
                ov.rectOutline(p, {s, s}, m_state.selected == i ? vec4(1, 1, 1, 0.9f) : vec4(1, 1, 1, 0.15f), m_state.selected == i ? 2.0f * ui : 1.0f);
            }
            if (const ItemDef* d = findItem(m_state.selectedItem())) {
                vec2 ts = ov.measureText(d->name, 2.0f * ui);
                ov.text({w * 0.5f - ts.x * 0.5f, y0 + s + 8.0f * ui}, d->name, {1, 1, 1, 0.8f}, 2.0f * ui);
            }
        }

        // Look line.
        if (m_lookTimer > 0.0f && !uiOpen) {
            float a = math::saturate(m_lookTimer / 0.8f);
            auto lines = wrapText(ov, m_lookText, w * 0.6f, 2.2f * ui);
            float y = h * 0.68f;
            for (const auto& l : lines) {
                vec2 ts = ov.measureText(l, 2.2f * ui);
                ov.text({w * 0.5f - ts.x * 0.5f, y}, l, {0.85f, 0.83f, 0.78f, 0.9f * a}, 2.2f * ui);
                y += ts.y + 6.0f * ui;
            }
        }

        // Dialogue box.
        if (dialogueActive()) {
            const DialogueLine& line = m_dialogue[m_dialogueIndex];
            float bw = std::min(w * 0.7f, 900.0f * ui), bh = 130.0f * ui;
            vec2 p{w * 0.5f - bw * 0.5f, h - bh - 30.0f * ui};
            ov.rect(p, {bw, bh}, {0.02f, 0.02f, 0.03f, 0.82f});
            ov.rectOutline(p, {bw, bh}, vec4(line.color, 0.35f), 1.0f);
            ov.text(p + vec2(18.0f * ui, 14.0f * ui), line.speaker, vec4(line.color, 1.0f), 2.2f * ui);
            std::string shown = line.text.substr(0, static_cast<size_t>(m_dialogueShown));
            auto lines = wrapText(ov, shown, bw - 36.0f * ui, 2.4f * ui);
            float y = p.y + 44.0f * ui;
            for (const auto& l : lines) {
                ov.text({p.x + 18.0f * ui, y}, l, {0.92f, 0.9f, 0.86f, 1.0f}, 2.4f * ui);
                y += 24.0f * ui;
            }
            if (m_dialogueShown >= static_cast<float>(line.text.size()) && std::fmod(m_time, 1.0f) < 0.6f)
                ov.text(p + vec2(bw - 30.0f * ui, bh - 24.0f * ui), ">", {1, 1, 1, 0.6f}, 2.0f * ui);
        }

        // Reading panel: parchment in the middle of the screen.
        if (m_panelOpen && m_panel) {
            std::vector<std::string> raw = m_panel();
            float pw = std::min(w * 0.5f, 560.0f * ui), scale = 2.2f * ui;
            std::vector<std::pair<std::string, int>> lines; // text, style: 0 normal, 1 struck, 2 margin
            for (const auto& l : raw) {
                int style = 0;
                std::string text = l;
                if (!text.empty() && text[0] == '~') style = 1, text = text.substr(1);
                else if (!text.empty() && text[0] == '`') style = 2, text = text.substr(1);
                if (text.empty()) {
                    lines.push_back({"", 0});
                    continue;
                }
                for (auto& wl : wrapText(ov, text, pw - 60.0f * ui, scale)) lines.push_back({wl, style});
            }
            float lh = 24.0f * ui;
            float ph = lines.size() * lh + 60.0f * ui;
            vec2 p{w * 0.5f - pw * 0.5f, h * 0.5f - ph * 0.5f};
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.45f});
            ov.rect(p, {pw, ph}, rgba(0xD8D0B8, 0.97f));
            ov.rectOutline(p + vec2(6.0f * ui), {pw - 12.0f * ui, ph - 12.0f * ui}, rgba(0x8A7A5A, 0.6f), 1.0f);
            float y = p.y + 30.0f * ui;
            for (auto& [text, style] : lines) {
                float sc = style == 2 ? scale * 0.8f : scale;
                vec2 ts = ov.measureText(text, sc);
                float x = w * 0.5f - ts.x * 0.5f;
                vec4 col = style == 2 ? rgba(0x7A2A20, 0.9f) : rgba(0x2A2018);
                ov.text({x, y}, text, col, sc);
                if (style == 1) ov.line({x - 4.0f, y + ts.y * 0.45f}, {x + ts.x + 4.0f, y + ts.y * 0.45f}, rgba(0x2A2018), 1.5f * ui);
                y += lh;
            }
        }

        // Title card at the start.
        if (m_titleTimer > 0.0f) {
            float a = m_titleTimer > 4.5f ? (6.0f - m_titleTimer) / 1.5f : math::saturate(m_titleTimer / 1.5f);
            const char* t = "RELIEF";
            vec2 ts = ov.measureText(t, 6.0f * ui);
            ov.text({w * 0.5f - ts.x * 0.5f, h * 0.3f}, t, {0.85f, 0.8f, 0.7f, a * 0.9f}, 6.0f * ui);
        }

        if (m_showFlags) drawFlags(ov, ui);

        if (m_paused) {
            ov.rect({0, 0}, {w, h}, {0, 0, 0, 0.6f});
            const char* lines[] = {"PAUSED", "", "Click or Esc to resume", "Q to quit", "",
                                   "WASD walk   Mouse look   E / click interact", "1-4 select item   Q / right click put away   F examine"};
            float y = h * 0.3f;
            for (const char* l : lines) {
                float sc = (l == lines[0] ? 5.0f : 2.2f) * ui;
                vec2 ts = ov.measureText(l, sc);
                ov.text({w * 0.5f - ts.x * 0.5f, y}, l, {1, 1, 1, 0.85f}, sc);
                y += ts.y + 12.0f * ui;
            }
        }

        if (m_flash > 0.0f) ov.rect({0, 0}, {w, h}, {0.8f, 0.0f, 0.0f, 0.35f * m_flash});
        if (m_fade > 0.0f) ov.rect({0, 0}, {w, h}, {0, 0, 0, m_fade});
    }

    void drawFlags(Overlay2D& ov, float ui) {
        std::vector<std::string> keys;
        for (auto& [k, v] : m_state.flags) keys.push_back(k);
        std::sort(keys.begin(), keys.end());
        std::string text = "area " + m_area + "\n";
        for (auto& k : keys) text += k + " = " + std::to_string(m_state.get(k)) + "\n";
        text += "inv:";
        for (auto& s : m_state.slots) text += " [" + s + "]";
        ov.rect({8, 8}, {360.0f * ui, (keys.size() + 3) * 14.0f * ui}, {0, 0, 0, 0.6f});
        ov.text({14, 14}, text, {0.7f, 1.0f, 0.7f, 0.9f}, 1.5f * ui);
    }

    // ----- self test -------------------------------------------------------------------
    // Plays the sequence up to step 5 by calling the same rules the player would trigger,
    // checks the results and saves a few screenshots. Run with --selftest.

    struct TestStep {
        float at;
        std::function<void()> fn;
    };

    void buildSelftest() {
        auto use = [this](const std::string& id, const std::string& item) {
            return [this, id, item] {
                m_state.selected = -1;
                for (int i = 0; i < 4; ++i)
                    if (!item.empty() && m_state.slots[i] == item) m_state.selected = i;
                if (Interactable* it = findInteractable(id)) interact(*it);
                else SD_ERROR("selftest: no interactable {}", id);
                skipUi();
            };
        };
        auto pose = [this](vec3 pos, float yawDeg, float pitchDeg) {
            return [this, pos, yawDeg, pitchDeg] {
                m_pos = pos;
                m_yaw = math::radians(yawDeg);
                m_pitch = math::radians(pitchDeg);
            };
        };
        auto shot = [this](const std::string& name) { return [this, name] { app().renderer().requestCapture("relief_" + name + ".png"); }; };
        auto expect = [this](const std::string& flag, int value) {
            return [this, flag, value] {
                int v = m_state.get(flag);
                if (v != value) {
                    SD_ERROR("selftest FAILED: {} = {} (expected {})", flag, v, value);
                    m_testFailed = true;
                } else {
                    SD_INFO("selftest ok: {} = {}", flag, v);
                }
            };
        };
        auto expectItem = [this](const std::string& item) {
            return [this, item] {
                if (!m_state.has(item)) {
                    SD_ERROR("selftest FAILED: missing item {}", item);
                    m_testFailed = true;
                } else {
                    SD_INFO("selftest ok: has {}", item);
                }
            };
        };

        float t = 3.0f;
        auto at = [&](float dt, std::function<void()> fn) {
            t += dt;
            m_test.push_back({t, std::move(fn)});
        };
        at(0.0f, pose({0, 0, 3.5f}, 0, -4));
        at(0.5f, shot("hall"));
        at(0.2f, use("wick", ""));
        at(0.2f, expectItem("can_empty"));
        // Step 1: knock back three times.
        at(0.2f, pose({-8.5f, 0, 2.2f}, 180, -40));
        at(0.3f, use("hatch", ""));
        at(0.5f, use("hatch", ""));
        at(0.5f, use("hatch", ""));
        at(4.5f, expect("seq", 1));
        // Step 2: the seventh bed.
        at(0.2f, pose({7.6f, 0, 2.4f}, -90, -30));
        at(0.3f, use("bed7_blanket", ""));
        at(1.2f, shot("bed7"));
        at(0.2f, use("bed7_blanket", ""));
        at(0.5f, expect("seq", 2));
        // Step 3: Tallow gives charcoal for the blank tag; the ledger writes the name.
        at(0.2f, pose({-7.3f, 0, -2.2f}, 70, -8));
        at(0.4f, shot("kitchen"));
        at(0.2f, use("tallow", ""));
        at(0.2f, use("tallow", "lantern_unlit"));
        at(0.2f, expectItem("charcoal"));
        at(0.2f, pose({3.2f, 0, -3.0f}, 0, -30));
        at(0.2f, [this] {
            for (int i = 0; i < 4; ++i)
                if (m_state.slots[i] == "charcoal") m_state.selected = i;
            interact(*findInteractable("ledger"));
        });
        at(1.8f, shot("ledger"));
        at(0.3f, [this] { closePanel(); });
        at(0.5f, expect("seq", 3));
        // Chores: fill the can at the pale drum, open the Lamp door, feed the Lamp.
        at(0.2f, use("drum_pale", "can_empty"));
        at(0.2f, expectItem("can_full"));
        at(0.2f, use("lamp_door", ""));
        at(1.2f, use("lamp", "can_full"));
        at(0.2f, expect("lamp_fed", 1));
        // Step 4: fill the lantern from the black cask.
        at(0.2f, use("cask_black", "lantern_named"));
        at(2.5f, expect("seq", 4));
        // Step 5: light it from the Lamp.
        at(0.2f, pose({0, 0, -5.8f}, 0, 12));
        at(0.2f, use("lamp", "lantern_dark"));
        at(1.5f, expect("seq", 5));
        at(0.2f, expectItem("lantern_lit"));
        at(2.0f, shot("lamp"));
        at(0.3f, pose({0, 0, 2.5f}, 90, -6));
        at(1.5f, shot("row"));
        at(0.5f, [this] {
            SD_INFO("selftest {}", m_testFailed ? "FAILED" : "PASSED");
            app().quit();
        });
    }

    void skipUi() {
        while (dialogueActive()) {
            m_dialogueShown = 1e6f;
            advanceDialogue();
        }
        closePanel();
    }

    void runSelftest(float dt) {
        m_testTime += dt;
        while (m_testIndex < m_test.size() && m_test[m_testIndex].at <= m_testTime) m_test[m_testIndex++].fn();
    }

    // ----- data ------------------------------------------------------------------------

    MeshRef m_cube, m_sphere;
    std::mt19937 m_rng;
    GameState m_state;

    std::vector<Solid> m_solids;
    std::vector<std::unique_ptr<Interactable>> m_interactables;
    std::vector<Area> m_areas;
    std::string m_area;
    Interactable* m_hover = nullptr;

    std::vector<Tween> m_tweens;
    std::vector<Delayed> m_delayed;
    std::unordered_map<std::string, SoundRef> m_sounds;
    std::unordered_map<std::string, SoundRef> m_voices;

    // Player
    vec3 m_pos{0.0f};
    float m_yaw = 0.0f, m_pitch = 0.0f;
    float m_stepDistance = 0.0f;
    bool m_inputLocked = false;

    // UI
    std::vector<DialogueLine> m_dialogue;
    size_t m_dialogueIndex = 0;
    float m_dialogueShown = 0.0f;
    std::function<void()> m_dialogueDone;
    bool m_dialogueAuto = false, m_lineVoiced = false;
    float m_dialogueHold = 0.0f;
    bool m_panelOpen = false;
    std::function<std::vector<std::string>()> m_panel;
    std::string m_lookText;
    float m_lookTimer = 0.0f, m_invTimer = 0.0f, m_flash = 0.0f, m_fade = 0.0f, m_titleTimer = 0.0f;
    bool m_paused = false, m_showFlags = false;

    // World entities
    Rig m_wick, m_tallow, m_lampDoor, m_hourHand, m_minuteHand;
    NpcDef m_wickDef, m_tallowDef, m_snuffDef;
    Entity m_wickLight = kNullEntity, m_tallowLight = kNullEntity;
    Entity m_frontDoor = kNullEntity, m_note = kNullEntity, m_hatch = kNullEntity;
    size_t m_frontDoorSolid = 0, m_lampDoorSolid = 0;
    bool m_lampDoorOpen = false;
    std::array<Entity, 6> m_rowFlames{};
    Entity m_row7Body = kNullEntity, m_row7Flame = kNullEntity, m_rowGlowB = kNullEntity;
    Entity m_caskLid = kNullEntity, m_caskTally7 = kNullEntity;
    Entity m_bed7Mattress = kNullEntity, m_bed7Blanket = kNullEntity, m_bed7Lump = kNullEntity, m_bed7Lantern = kNullEntity;
    Entity m_dormLight = kNullEntity, m_lampLight = kNullEntity, m_lampSphere = kNullEntity, m_canOnPlinth = kNullEntity;
    Entity m_carriedLight = kNullEntity;

    // Timers and state
    float m_time = 0.0f;
    float m_dipTimer = 0.0f;
    float m_knockTimer = 12.0f; // first knock comes soon after you arrive
    float m_clockTimer = 0.0f, m_tickTimer = 0.0f, m_bubbleTimer = 6.0f;
    bool m_tickAlt = false;
    float m_lastHatchHit = -100.0f, m_lastBellPull = -100.0f;
    float m_ledgerWriteTime = 0.0f;
    float m_hallFogEnd = 26.0f;

    // Self test
    std::vector<TestStep> m_test;
    size_t m_testIndex = 0;
    float m_testTime = 0.0f;
    bool m_testFailed = false;
};

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--selftest")) g_options.selftest = true;

    AppConfig config;
    config.window.title = "RELIEF";
    Application app(config, argc, argv);
    app.setDebugOverlayVisible(false);
    app.setScene(std::make_unique<ReliefScene>());
    return app.run();
}
