// Standard Editor.
//
//   editor [--project DIR] [--scene FILE]
//
// --project  folder with the project's assets (default: editor/assets in the source tree)
// --scene    scene file to open, relative to the project folder
// --remote-port N  remote control port for tools/mcp (default 47321); --no-remote turns it off.
// Test options: --capture-ui FILE --ui-frames N (save the whole editor window after
// N frames, then quit), --autoplay N (press Play after N frames), --self-test,
// --focus WINDOW (e.g. "Game Data"), --game-data-tab TAB (Items, NPCs, Sequences),
// --select NAME, --rebuild-example (rebuild and save the example scene and data),
// --palette commands|goto|scenes [--palette-query TEXT] (open the command palette),
// --preferences, --shortcuts (open those windows), --theme dark|light, --notify TEXT, --menu NAME,
// --prefs-file FILE (editor preferences to use instead of editor_prefs.json).
// Selection captures: --select-many A,B,C (the last is active), --hide NAMES, --lock NAMES,
// --gizmo-center, --ui-input SCRIPT (scripted mouse / keys, see editor/src/UiScript.cpp).
// Console captures: --console (sample lines), --console-search TEXT, --console-collapse, --console-hide LEVELS,
// --console-select TEXT. Prefab override captures: --prefab-overrides-demo, --prefab-overrides-list, --select-child N.
// Viewport captures: --view persp|top|bottom|front|back|left|right, --ortho, --shading NAME
// (lit, unlit, wireframe, lighting, normals, depth...), --stats, --overlay-menu View|Shading|Gizmos|Camera,
// --select-game-camera, --work-light, --camera-pos X,Y,Z --camera-look X,Y,Z.
// Particles and physics captures: --particles-demo (a campfire with smoke and sparks, selected),
// --simulate (start the edit-mode particle preview), --physics-demo (bodies and joints; the door is
// selected), --physics-debug (physics wireframes on), --inspector-scroll PIXELS.
// Scripts, animation and materials: --script-demo (a scripted entity selected, script errors in the
// console), --anim-demo CLIP [--anim-time SECONDS] (the figure previews a clip; with a time, paused
// there), --material-demo (a textured sphere selected).
// Terrain: --terrain-demo (a generated, painted terrain with foliage; the Terrain tool is on).
// Liquids: --fluid-demo (a flooded yard with a block of water, a tap and a drain; the Fluid is selected).
// Play tools: --play-here N (Play from Here after N frames), --pause-at N, --keep NAMES (mark them Keep
// Changes once playing), --time-scale X. --history (a few undo steps, two undone, History panel shown),
// --project-settings General|Input|Physics|Rendering [--bind-capture ACTION], --build-dialog, --build-demo
// (the dialog streams a build), --build-now [--build-target T] [--build-out DIR] (a real build + copy).
// Audio, navigation and snapping: --audio-demo (a speaker and a reverb zone, the Audio Mixer with sounds
// playing; a dummy audio device), --preview-sound FILE, --nav-demo (bake the scene, show the Navigation
// panel and a test path) [--nav-path-tool], --snap-per-axis X,Y,Z (per-axis move increments).
// Lighting: --lighting-demo (a two-room gallery, the east room turned 20 degrees, a reflection probe and a
// light probe volume per room (the east ones turned with it), the turned probe selected; baked
// over the first frames; saved to a temp folder) [--lighting-no-bake], --lighting-preset Day|Overcast|Dusk|
// Night|Interior, --lighting-section Environment|Sun|Fog|Exposure|Shadows|Probes|Lights (opens the
// Lighting window there), --shading "light complexity" / "probe influence".
// Tabs, search, tags and profiler: --tabs-demo (two more scene tabs, one with unsaved changes; saved to a
// temp folder), --close-prompt (also asks to close the unsaved one), --tag-demo (tags and layers on a few
// entities, the Keeper selected), --hierarchy-search TEXT, --palette find (the Find Entity palette),
// --profiler (the Profiler panel) [--profiler-select N: inspect an older frame at editor frame N].
// Timeline: --timeline FILE (open a .timeline.json) [--timeline-time SECONDS] [--timeline-camera].
// UI Editor: --ui-doc FILE (open a .ui.json; repeat for more tabs), --ui-screen WxH, --ui-zoom F (0 = fit),
// --ui-select NAMES (comma-separated), --ui-maximize, --ui-anchor-popup (the anchor preset grid), --ui-preview,
// --ui-show-in-play (with --autoplay: the document over the running game).
//
// This app also registers a tiny example game so Play does something: entities
// with Spin rotate, Bob makes them float, and the entity named "Player" moves
// with WASD while playing. A GameplaySystem runs the project's game data:
// left-click an Interactable (the Relic) or the Keeper to use it. A real game registers its own components and scene
// type the same way (see registerExampleGame) and attaches the Editor.
#include <Standard.h>
#include "Editor.h"
#include "AnimationPreview.h"
#include "AudioTools.h"
#include "FluidTools.h"
#include "NavigationTools.h"
#include "LightingTools.h"
#include "SnapTools.h"
#include "TerrainTools.h"
#include "BuildDialog.h"
#include "ProjectSettingsPanel.h"
#include "MaterialEditor.h"
#include "ParticleWidgets.h"
#include "ScriptTools.h"
#include "RemoteControl.h"
#include "Theme.h"
#include "Thumbnails.h"
#include "TimelinePanel.h"
#include "UiEditor.h"
#include "scene/SceneRegistry.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <thread>

using namespace sd;

namespace {

struct Spin {
    vec3 axis{0.0f, 1.0f, 0.0f};
    float degreesPerSecond = 45.0f;
};

struct Bob {
    float height = 0.25f;
    float speed = 1.5f;
    float baseY = 0.0f; // runtime: set when play starts
};

// The editor's game data while it runs (set in onStart): Play uses the unsaved edits.
// Without an editor the game loads <assets>/data.
const GameData* g_editorData = nullptr;

class ExampleGame : public Scene, public GameplayHost {
public:
    void onEnter() override {
        for (auto [e, t, bob] : world().view<Transform, Bob>().each()) bob.baseY = t.position.y;
        m_player = world().findByName("Player");
        // A PlayerStart puts the Player there (feet on its position), e.g. after Play from Here.
        for (auto [e, t, ps] : world().view<Transform, PlayerStart>().each()) {
            (void)ps;
            if (m_player == kNullEntity || !world().valid(m_player) || world().parent(m_player) != kNullEntity) break;
            Transform& pt = world().get<Transform>(m_player);
            pt.position = vec3(world().worldMatrix(e)[3]) + vec3(0.0f, pt.scale.y * 0.5f, 0.0f);
            break;
        }
        if (g_editorData) {
            m_data = *g_editorData;
        } else {
            std::vector<std::string> errors;
            m_data.load(assets::root(), &errors);
            for (const std::string& e : errors) SD_WARN("Game data: {}", e);
        }
        m_play.begin(world(), tweens, m_data);
        SD_INFO("ExampleGame started{}", m_player != kNullEntity ? " (WASD moves Player, click to interact)" : "");
    }

    void onExit() override { m_play.end(); }

    void update(float dt) override {
        if (m_messageTime > 0.0f) m_messageTime -= dt;
        Input& in = app().input();
        if (m_talking) {
            m_lineTime -= dt;
            if (m_lineTime <= 0.0f || in.pressed(MouseButton::Left)) nextLine();
            return;
        }
        // Hover prompt and click: a ray through the mouse (or the screen centre).
        m_prompt.clear();
        Ray ray = mouseRay();
        RayHit hit = world().raycast(ray, 200.0f);
        Entity target = hit ? m_play.clickable(hit.entity) : kNullEntity;
        if (target != kNullEntity) m_prompt = m_play.prompt(target);
        if (in.pressed(MouseButton::Left) && target != kNullEntity) m_play.interact(target);
    }

    void renderOverlay(Renderer& renderer) override {
        Overlay2D& o = renderer.overlay();
        const vec2 size = vec2(renderer.viewportSize());
        TextStyle style;
        style.align = TextAlign::Center;
        style.shadowColor = vec4(0, 0, 0, 0.8f);
        if (!m_prompt.empty()) o.textCentered(vec2(size.x * 0.5f, size.y * 0.5f + 24.0f), m_prompt, style);
        o.rect(vec2(size.x * 0.5f - 2.0f, size.y * 0.5f - 2.0f), vec2(4.0f), vec4(1, 1, 1, 0.6f)); // crosshair
        std::string text;
        vec4 color(1.0f);
        if (m_talking && m_line < m_lines.size()) {
            text = m_speaker + ": " + m_lines[m_line];
            color = vec4(m_speakerColor, 1.0f);
        } else if (m_messageTime > 0.0f) {
            text = m_message;
        }
        if (!text.empty()) {
            style.color = color;
            style.scale = 2.5f;
            o.textBlock(vec2(size.x * 0.5f, size.y - 90.0f), text, size.x * 0.8f, style);
        }
    }

    // --- GameplayHost ---
    void look(const std::string& text) override {
        SD_INFO("Look: {}", text);
        m_message = text;
        m_messageTime = 3.0f;
    }
    void say(const NpcDef& npc, const DialogueNode& node, std::function<void()> done) override {
        for (const std::string& line : node.lines) SD_INFO("{}: {}", npc.name, line);
        m_speaker = npc.name;
        m_speakerColor = npc.color;
        m_lines = node.lines;
        m_line = 0;
        m_done = std::move(done);
        m_talking = true;
        m_lineTime = lineSeconds(npc);
        m_cps = npc.charsPerSecond;
    }
    void sound(const std::string& id, float volume, float pitch) override {
        if (SoundRef s = app().audio().load("sounds/" + id + ".wav")) app().audio().play(s, volume, pitch);
    }
    bool hook(const std::string& name, const Action& action) override {
        SD_INFO("Hook '{}' (target {}, value {})", name, action.target, action.value);
        return true;
    }
    void nothingHappens() override { look("Nothing happens."); }
    void inventoryFull(const std::string& item) override { look("No room for " + item + "."); }

    void fixedUpdate(float dt) override {
        m_time += dt;
        for (auto [e, t, spin] : world().view<Transform, Spin>().each()) {
            vec3 axis = glm::length(spin.axis) > 0.0f ? glm::normalize(spin.axis) : math::kUp;
            t.rotation = glm::normalize(glm::angleAxis(math::radians(spin.degreesPerSecond) * dt, axis) * t.rotation);
        }
        for (auto [e, t, bob] : world().view<Transform, Bob>().each())
            t.position.y = bob.baseY + std::sin(m_time * bob.speed * math::kTau) * bob.height;

        if (m_player != kNullEntity && world().valid(m_player)) {
            // Movement through the project's input actions (Project Settings > Input), WASD without them.
            Input& in = app().input();
            const InputMap& map = app().inputMap();
            auto axis = [&](const char* negative, const char* positive, Key fallbackNeg, Key fallbackPos) {
                if (!map.find(negative) && !map.find(positive)) return in.axis(fallbackNeg, fallbackPos);
                return (map.down(positive, in) ? 1.0f : 0.0f) - (map.down(negative, in) ? 1.0f : 0.0f);
            };
            vec3 move{axis("move_left", "move_right", SDL_SCANCODE_A, SDL_SCANCODE_D), 0.0f,
                      axis("move_forward", "move_back", SDL_SCANCODE_W, SDL_SCANCODE_S)};
            if (glm::dot(move, move) > 0.0f) world().get<Transform>(m_player).position += glm::normalize(move) * 4.0f * dt;
        }
        if (app().input().pressedSinceLastStep(SDL_SCANCODE_ESCAPE)) app().quit(); // ends Play in the editor

        vec3 feet = camera.position;
        if (m_player != kNullEntity && world().valid(m_player)) {
            const Transform& t = world().get<Transform>(m_player);
            feet = t.position - vec3(0.0f, t.scale.y * 0.5f, 0.0f);
        }
        m_play.update(dt, feet);
    }

private:
    Ray mouseRay() {
        const vec2 size = glm::max(vec2(app().renderer().viewportSize()), vec2(1.0f));
        vec2 mouse = app().input().mousePosition();
        if (mouse.x < 0 || mouse.y < 0 || mouse.x > size.x || mouse.y > size.y) mouse = size * 0.5f;
        const vec2 ndc{mouse.x / size.x * 2.0f - 1.0f, 1.0f - mouse.y / size.y * 2.0f};
        const mat4 inv = glm::inverse(camera.viewProjection(size.x / size.y));
        const vec4 n = inv * vec4(ndc, 0.0f, 1.0f), f = inv * vec4(ndc, 1.0f, 1.0f);
        const vec3 a = vec3(n) / n.w, b = vec3(f) / f.w;
        return Ray{a, glm::normalize(b - a)};
    }
    float lineSeconds(const NpcDef& npc) const {
        if (m_line >= m_lines.size()) return 0.0f;
        return 1.2f + static_cast<float>(m_lines[m_line].size()) / std::max(npc.charsPerSecond, 1.0f);
    }
    void nextLine() {
        ++m_line;
        if (m_line < m_lines.size()) {
            m_lineTime = 1.2f + static_cast<float>(m_lines[m_line].size()) / std::max(m_cps, 1.0f);
            return;
        }
        m_talking = false;
        auto done = std::move(m_done);
        m_done = nullptr;
        if (done) done(); // runs the node's actions
    }

    Entity m_player = kNullEntity;
    float m_time = 0.0f;
    GameData m_data;
    GameplaySystem m_play{*this};
    // Feedback shown with the overlay.
    std::string m_message, m_prompt;
    float m_messageTime = 0.0f;
    bool m_talking = false;
    std::string m_speaker;
    vec3 m_speakerColor{1.0f};
    std::vector<std::string> m_lines;
    size_t m_line = 0;
    float m_lineTime = 0.0f, m_cps = 40.0f;
    std::function<void()> m_done;
};

void registerExampleGame() {
    reflect<Spin>("Spin")
        .category("Example Game")
        .field("Axis", &Spin::axis)
        .field("Degrees Per Second", &Spin::degreesPerSecond, {.min = -720.0f, .max = 720.0f, .tooltip = "Rotation speed while playing"});
    reflect<Bob>("Bob")
        .category("Example Game")
        .field("Height", &Bob::height, {.min = 0.0f, .max = 5.0f, .speed = 0.01f})
        .field("Speed", &Bob::speed, {.min = 0.0f, .max = 10.0f, .speed = 0.01f, .tooltip = "Bobs per second"});
    registerScene<ExampleGame>("ExampleGame");
}

Action makeAction(ActionType type, std::string target = {}, float at = 0.0f) {
    Action a;
    a.type = type;
    a.target = std::move(target);
    a.at = at;
    return a;
}

DialogueNode makeNode(std::string id, std::vector<std::string> lines, std::string when = {}, NodeMode mode = NodeMode::Normal) {
    DialogueNode n;
    n.id = std::move(id);
    n.lines = std::move(lines);
    n.when = std::move(when);
    n.mode = mode;
    return n;
}

// The example project's items, npc and sequence (saved to <project>/data).
GameData buildExampleData() {
    GameData d;
    d.items.push_back({"coin", "Old coin", "Worn smooth. Warm, somehow.", vec3(0.85f, 0.7f, 0.3f), vec3(0.0f), ""});
    d.items.push_back({"key", "Brass key", "It hums faintly.", vec3(0.7f, 0.55f, 0.25f), vec3(1.0f, 0.6f, 0.2f), ""});

    NpcDef keeper;
    keeper.id = "keeper";
    keeper.name = "KEEPER";
    keeper.color = {0.95f, 0.8f, 0.45f};
    keeper.blip = "blip";
    keeper.charsPerSecond = 36.0f;
    DialogueNode hello = makeNode("keeper_hello", {"Welcome, traveller.", "The relic has slept for a long time."}, "", NodeMode::Once);
    Action met = makeAction(ActionType::SetFlag, "met_keeper");
    met.value = 1;
    hello.actions.push_back(met);
    keeper.talk.push_back(hello);
    keeper.talk.push_back(makeNode("keeper_woke", {"You woke it. Show me what it gave you."}, "relic_touched && !has(key)"));
    keeper.talk.push_back(makeNode("keeper_idle", {"Hm.", "Mind the pillars.", "Still here?"}, "", NodeMode::Cycle));
    ShowRule coin;
    coin.items = {"coin"};
    coin.node = makeNode("keeper_coin", {"An old coin. Give it back to the relic."});
    keeper.show.push_back(coin);
    keeper.fallback = "I have no use for that.";
    keeper.fallbackId = "keeper_no";
    d.npcs.push_back(keeper);

    Sequence wake;
    wake.id = "relic_wake";
    wake.notes = "Plays when the coin is given back to the relic.";
    Action light = makeAction(ActionType::TweenLight, "Relic Glow", 0.0f);
    light.amount = 8.0f;
    light.duration = 1.0f;
    light.color = vec4(1.0f, 0.55f, 0.2f, 1.0f);
    wake.actions.push_back(light);
    Action look = makeAction(ActionType::Look, {}, 0.6f);
    look.text = "The relic flares and drops a key.";
    wake.actions.push_back(look);
    Action glow = makeAction(ActionType::TweenEmissive, "Relic", 1.0f);
    glow.color = vec4(1.0f, 0.6f, 0.2f, 0.0f);
    glow.amount = 3.0f;
    glow.duration = 1.5f;
    wake.actions.push_back(glow);
    Action awake = makeAction(ActionType::SetFlag, "relic_awake", 2.5f);
    awake.value = 1;
    wake.actions.push_back(awake);
    d.sequences.push_back(wake);
    return d;
}

// The scene the editor opens on first run: a small courtyard that uses the
// example game's components. Saved to scenes/example.scene.json.
void buildExampleScene(editor::Editor& ed, bool forceData) {
    GameData& data = ed.gameData();
    if (forceData || (data.items.empty() && data.npcs.empty() && data.sequences.empty())) data = buildExampleData();
    World& w = ed.world();
    w.clear();
    MeshLibrary& lib = ed.meshes();
    SceneSettings& s = ed.settings();
    s = SceneSettings{};
    s.sceneType = "ExampleGame";
    s.environment.clearColor = color::hex(0x0e1016);
    s.environment.ambient = color::hex(0x23262f);
    s.environment.fog = true;
    s.environment.fogColor = color::hex(0x0e1016);
    s.environment.fogStart = 14.0f;
    s.environment.fogEnd = 40.0f;
    s.camera.position = {0.0f, 7.0f, 11.0f};
    s.camera.lookAt({0.0f, 0.5f, 0.0f});

    auto box = [&](const char* name, vec3 pos, vec3 scale, u32 hex, Entity parent = kNullEntity) {
        Entity e = w.create(Transform{pos, quat(1, 0, 0, 0), scale}, name);
        w.add<MeshRenderer>(e, lib.get("cube"), editor::solidMaterial(color::hex(hex, 1.0f)));
        if (parent != kNullEntity) w.setParent(e, parent, false);
        return e;
    };
    Entity floor = w.create(Transform{{0, 0, 0}, quat(1, 0, 0, 0), vec3(24, 1, 24)}, "Floor");
    w.add<MeshRenderer>(floor, lib.get("plane"), editor::solidMaterial(color::hex(0x343a48, 1.0f)));

    Entity walls = w.create("Walls");
    for (int i = 0; i < 4; ++i) {
        float a = static_cast<float>(i) * math::kPi * 0.5f;
        vec3 p{std::sin(a) * 8.0f, 1.0f, std::cos(a) * 8.0f};
        vec3 sc = (i % 2 == 0) ? vec3(10, 2, 0.5f) : vec3(0.5f, 2, 10);
        box("Wall", p, sc, 0x59606f, walls);
    }
    Entity pillars = w.create("Pillars");
    for (int i = 0; i < 4; ++i) {
        float a = math::kPi * 0.25f + static_cast<float>(i) * math::kPi * 0.5f;
        box("Pillar", {std::sin(a) * 4.5f, 1.25f, std::cos(a) * 4.5f}, {0.6f, 2.5f, 0.6f}, 0x8a7a66, pillars);
    }

    Entity relic = w.create(Transform{{0, 1.2f, 0}, quat(1, 0, 0, 0), vec3(0.8f)}, "Relic");
    w.add<MeshRenderer>(relic, lib.get("cube"), editor::solidMaterial(vec4(0.95f, 0.75f, 0.4f, 1.0f), vec3(0.6f, 0.35f, 0.1f), false));
    w.add<Spin>(relic, Spin{{0.3f, 1.0f, 0.2f}, 60.0f});
    w.add<Bob>(relic, Bob{0.3f, 0.4f});
    w.add<Collider>(relic, Collider::box(vec3(0.6f)));
    {
        // Empty hands: take a coin (once). With the coin: give it back, get the key, wake the relic.
        Interactable it;
        it.prompt = "Relic";
        it.look = "A warm, humming stone.";
        UseRule touch;
        touch.when = "!relic_touched";
        Action set = makeAction(ActionType::SetFlag, "relic_touched");
        set.value = 1;
        Action say = makeAction(ActionType::Look);
        say.text = "It hums under your hand. A coin drops out.";
        touch.actions = {set, say, makeAction(ActionType::Give, "coin")};
        UseRule give;
        give.items = {"coin"};
        give.actions = {makeAction(ActionType::Take, "coin"), makeAction(ActionType::Give, "key"),
                        makeAction(ActionType::PlaySequence, "relic_wake")};
        it.rules = {touch, give};
        w.add<Interactable>(relic, std::move(it));
    }
    Entity glow = w.create(Transform{{0, 0.8f, 0}, quat(1, 0, 0, 0), vec3(1)}, "Relic Glow");
    w.add<PointLightComponent>(glow, PointLightComponent{color::hex(0xffb35c), 3.0f, 9.0f});
    w.setParent(glow, relic, false);

    Entity player = w.create(Transform{{0, 0.5f, 4.0f}, quat(1, 0, 0, 0), vec3(0.7f)}, "Player");
    w.add<MeshRenderer>(player, lib.get("sphere"), editor::solidMaterial(vec4(0.55f, 0.75f, 1.0f, 1.0f), vec3(0.1f, 0.2f, 0.4f), false));
    Entity lantern = w.create(Transform{{0, 1.2f, 0}, quat(1, 0, 0, 0), vec3(1)}, "Lantern");
    w.add<PointLightComponent>(lantern, PointLightComponent{color::hex(0x9cc8ff), 2.0f, 7.0f});
    w.setParent(lantern, player, false);

    Entity keeper = box("Keeper", {-3.0f, 0.9f, -3.0f}, {0.6f, 1.8f, 0.6f}, 0xc9a46b);
    w.add<NpcSpawn>(keeper, NpcSpawn{"keeper"});
    w.add<Collider>(keeper, Collider::box(vec3(0.5f)));

    // Walk the Player into the north end of the courtyard.
    Entity draft = w.create(Transform{{0.0f, 1.0f, -5.5f}, quat(1, 0, 0, 0), vec3(1)}, "North Draft");
    {
        Trigger t;
        t.size = {6.0f, 2.0f, 2.5f};
        t.when = "!felt_draft";
        Action look = makeAction(ActionType::Look);
        look.text = "A cold draft from the north wall.";
        Action set = makeAction(ActionType::SetFlag, "felt_draft");
        set.value = 1;
        t.actions = {look, set};
        w.add<Trigger>(draft, std::move(t));
    }

    const u32 lampColors[2] = {0x6fa8ff, 0xff6f91};
    for (int i = 0; i < 2; ++i) {
        Entity lamp = w.create(Transform{{i == 0 ? -6.0f : 6.0f, 2.5f, -6.0f}, quat(1, 0, 0, 0), vec3(1)}, "Lamp");
        w.add<PointLightComponent>(lamp, PointLightComponent{color::hex(lampColors[i]), 2.0f, 10.0f});
    }
    ed.viewport().camera.position = {9.0f, 8.0f, 12.0f};
    ed.viewport().camera.lookAt({0.0f, 0.5f, 0.0f});
    vec3 f = ed.viewport().camera.forward();
    ed.viewport().yaw = std::atan2(-f.x, -f.z);
    ed.viewport().pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
    ed.saveSceneAs("scenes/example.scene.json");
}

// For captures: a campfire (fire with a smoke child) and sparks next to the relic; the campfire is selected.
void buildParticlesDemo(editor::Editor& ed) {
    World& w = ed.world();
    Entity fire = w.create(Transform{{2.2f, 0.05f, 1.6f}}, "Campfire");
    w.add<ParticleEmitter>(fire, ParticleEmitter::preset("fire"));
    Entity smoke = w.create(Transform{{0.0f, 0.9f, 0.0f}}, "Smoke");
    w.add<ParticleEmitter>(smoke, ParticleEmitter::preset("smoke"));
    w.setParent(smoke, fire, false);
    Entity sparks = w.create(Transform{{-2.4f, 0.4f, 1.8f}}, "Sparks");
    w.add<ParticleEmitter>(sparks, ParticleEmitter::preset("sparks"));
    ed.markDirty();
    ed.select(fire);
}

// For captures: a few bodies and joints (a hinged door, a hanging lamp on a rope, a crate, a ball).
void buildPhysicsDemo(editor::Editor& ed) {
    World& w = ed.world();
    MeshLibrary& lib = ed.meshes();
    auto body = [&](const char* name, vec3 pos, vec3 scale, const char* mesh, RigidBody rb, CollisionShape shape, u32 hex) {
        Entity e = w.create(Transform{pos, quat(1, 0, 0, 0), scale}, name);
        w.add<MeshRenderer>(e, lib.get(mesh), editor::solidMaterial(color::hex(hex, 1.0f)));
        w.add<RigidBody>(e, rb);
        w.add<CollisionShape>(e, shape);
        return e;
    };
    Entity ground = w.create(Transform{{0.0f, -0.25f, 0.0f}}, "Ground Body");
    w.add<RigidBody>(ground, RigidBody::fixed());
    w.add<CollisionShape>(ground, CollisionShape::box({12.0f, 0.25f, 12.0f}));
    Entity door = body("Door", {2.5f, 1.1f, 2.0f}, {1.2f, 2.2f, 0.12f}, "cube", RigidBody::dynamic(8.0f), CollisionShape::box(vec3(0.5f)), 0x8a5a3c);
    PhysicsJoint hinge = PhysicsJoint::hinge(kNullEntity, {-0.5f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    hinge.limited = true;
    hinge.minLimit = -100.0f;
    hinge.maxLimit = 100.0f;
    w.add<PhysicsJoint>(door, hinge);
    Entity beam = body("Beam", {-2.5f, 3.2f, 2.0f}, {2.0f, 0.2f, 0.2f}, "cube", RigidBody::fixed(), CollisionShape::box(vec3(0.5f)), 0x59606f);
    Entity lamp = body("Hanging Lamp", {-2.5f, 1.8f, 2.0f}, vec3(0.4f), "sphere", RigidBody::dynamic(2.0f), CollisionShape::sphere(0.5f), 0xffc46b);
    w.add<PhysicsJoint>(lamp, PhysicsJoint::distance(beam, 0.0f, 1.3f, {0.0f, 0.5f, 0.0f}, {0.0f, -0.5f, 0.0f}));
    body("Crate", {0.0f, 0.4f, 3.0f}, vec3(0.8f), "cube", RigidBody::dynamic(4.0f), CollisionShape::box(vec3(0.5f)), 0xa07850);
    body("Ball", {1.0f, 0.35f, 4.0f}, vec3(0.7f), "sphere", RigidBody::dynamic(1.0f), CollisionShape::sphere(0.5f), 0x6fa8ff);
    body("Platform", {-1.0f, 0.15f, 4.2f}, {1.5f, 0.3f, 1.0f}, "cube", RigidBody::kinematic(), CollisionShape::box(vec3(0.5f)), 0xc9a46b);
    ed.markDirty();
    ed.select(door);
}

// --terrain-demo: hills with rock on the slopes, grass and trees, and the Terrain tool on.
void buildTerrainDemo(editor::Editor& ed) {
    const Entity e = editor::createTerrain(ed);
    if (e == kNullEntity) return;
    editor::editTerrain(ed, e, "Generate Terrain", [](Terrain& t, TerrainData& data) {
        terrain::generateFbm(data, {.seed = 5, .frequency = 0.018f, .amplitude = 0.7f});
        const terrain::TerrainPaintRule rules[] = {{.layer = 2, .maxHeight = 9.0f, .blend = 2.0f, .noise = 0.3f},
                                                   {.layer = 1, .minSlope = 27.0f, .blend = 6.0f, .noise = 0.2f}};
        terrain::autoPaint(data, rules);
        FoliageLayer grass;
        grass.density = 1.2f;
        grass.layerMask = 1u;
        FoliageLayer trees;
        trees.name = "Pines";
        trees.mesh = "builtin:tree";
        trees.density = 0.012f;
        trees.layerMask = 1u;
        trees.cullDistance = 300.0f;
        trees.collider = true;
        t.foliage = {grass, trees};
        terrain::scatterFoliage(data, 0, grass, 1);
        terrain::scatterFoliage(data, 1, trees, 2);
    });
    // Daylight: the example scene is a foggy night.
    Environment& env = ed.settings().environment;
    env.fog = false;
    env.sky = true;
    env.sun = true;
    env.sunDirection = glm::normalize(vec3(-0.5f, -0.65f, -0.4f));
    env.sunIntensity = 3.0f;
    env.ambient = color::hex(0x7f8fa8);
    env.ambientIntensity = 0.6f;
    editor::terrainTool().mode = editor::TerrainBrushMode::Raise;
    editor::terrainTool().radius = 9.0f;
    editor::setTerrainToolActive(ed, true);
}

// --fluid-demo: a yard with shallow water at the back, a block of water held by its
// bounds, a tap above it and a drain beside it. The Fluid is selected.
void buildFluidDemo(editor::Editor& ed) {
    World& w = ed.world();
    const vec3 at{60.0f, 0.0f, 0.0f}; // beside the example scene
    Entity floor = ed.createEntity("plane");
    w.get<Transform>(floor).position = at;
    w.get<Transform>(floor).scale = {24.0f, 1.0f, 24.0f};
    w.get<Name>(floor).value = "Yard";
    const Entity water = editor::createFluidEntity(ed, "water");
    w.get<Transform>(water).position = at + vec3(0.0f, 0.3f, -7.0f);
    WaterVolume& volume = w.get<WaterVolume>(water);
    volume.size = {24.0f, 10.0f};
    volume.depth = 0.3f;
    volume.waveHeight = 0.05f;
    volume.waveLength = 3.0f;
    const Entity fluid = editor::createFluidEntity(ed, "fluid");
    w.get<Transform>(fluid).position = at + vec3(0.0f, 0.0f, 1.0f);
    const Entity tap = editor::createFluidEntity(ed, "fluidEmitter"); // feeds the selected Fluid
    w.get<Transform>(tap).position = at + vec3(0.8f, 2.4f, 1.0f);
    ed.select(fluid);
    const Entity drain = editor::createFluidEntity(ed, "fluidDrain");
    w.get<Transform>(drain).position = at + vec3(-1.0f, 0.25f, 1.0f);
    ed.select(fluid);
    // Daylight: the example scene is a foggy night.
    Environment& env = ed.settings().environment;
    env.fog = false;
    env.sky = true;
    env.sun = true;
    env.sunDirection = glm::normalize(vec3(-0.5f, -0.65f, -0.4f));
    env.sunIntensity = 3.0f;
    env.ambient = color::hex(0x7f8fa8);
    env.ambientIntensity = 0.6f;
}

// Scripted checks of the editor's commands (run with --self-test; exits 1 on failure).
// --lighting-demo: a small gallery in a new tab (saved to a temp folder), two rooms with a
// reflection probe each, a light probe volume over both, a few lights, chrome and gold spheres
// on a glossy floor. The bake starts at once (one capture per frame) unless bake is false.
void buildLightingDemo(editor::Editor& ed, bool bake) {
    namespace fs = std::filesystem;
    ed.newSceneTab();
    World& w = ed.world();
    {
        std::vector<Entity> start; // the new scene's starter entities
        for (auto [e, t] : w.view<Transform>().each()) {
            (void)t;
            start.push_back(e);
        }
        for (Entity e : start)
            if (w.valid(e)) w.destroy(e);
        w.flushDestroyed();
    }
    MeshRef cube = ed.meshes().get("cube"), sphere = ed.meshes().get("sphere");
    auto add = [&](const char* name, MeshRef mesh, vec3 pos, vec3 scale, Material m) {
        Transform t;
        t.position = pos;
        t.scale = scale;
        Entity e = w.create(t, name);
        w.add<MeshRenderer>(e, mesh, m);
        return e;
    };
    auto mat = [](u32 hex, float roughness, float metallic = 0.0f) {
        Material m;
        m.color = vec4(color::hex(hex), 1.0f);
        m.roughness = roughness;
        m.metallic = metallic;
        return m;
    };
    // Two rooms side by side (west warm, east cool), open to the south where the camera is.
    // The east room is turned 20 degrees: its reflection probe and light probe volume turn with
    // it (oriented boxes). Each room has its own floor, ceiling and back wall: a mesh takes the
    // probe whose box holds its centre; the two volumes blend where they meet.
    struct Room {
        vec3 centre;
        quat turn;
    };
    const Room rooms[2] = {{{-5.0f, 0.0f, 0.0f}, quat(1, 0, 0, 0)}, {{6.6f, 0.0f, 0.6f}, glm::angleAxis(math::radians(-20.0f), math::kUp)}};
    auto addIn = [&](const Room& room, const char* name, MeshRef mesh, vec3 local, vec3 scale, Material m) {
        Entity e = add(name, mesh, room.centre + room.turn * local, scale, m);
        w.get<Transform>(e).rotation = room.turn;
        return e;
    };
    add("Ground", cube, {0.8f, -0.32f, 0.0f}, {32, 0.4f, 24}, mat(0x2a2c31, 0.5f));
    for (int side = 0; side < 2; ++side) {
        const Room& room = rooms[side];
        const bool west = side == 0;
        addIn(room, west ? "West Floor" : "East Floor", cube, {0, -0.1f, 0}, {10, 0.2f, 10}, mat(0x3a3d44, 0.12f));
        addIn(room, west ? "West Ceiling" : "East Ceiling", cube, {0, 4.6f, -0.5f}, {10, 0.2f, 9}, mat(0xd8d4cc, 0.9f));
        addIn(room, west ? "West Back Wall" : "East Back Wall", cube, {0, 2.25f, -5}, {10, 4.5f, 0.3f}, mat(0xe9e4da, 0.8f));
        addIn(room, west ? "West Wall" : "East Wall", cube, {west ? -5.0f : 5.0f, 2.25f, 0}, {0.3f, 4.5f, 10},
              mat(west ? 0xc4502e : 0x2e7fa8, 0.7f));
        addIn(room, west ? "West Divider" : "East Divider", cube, {west ? 5.0f : -5.0f, 2.25f, -2.5f}, {0.3f, 4.5f, 5}, mat(0xe9e4da, 0.8f));
    }
    add("Chrome Ball", sphere, {-5.5f, 1.0f, -1.0f}, vec3(2.0f), mat(0xf4f4f4, 0.04f, 1.0f));
    add("Gold Ball", sphere, {-2.5f, 0.7f, 0.8f}, vec3(1.4f), mat(0xf2c46b, 0.22f, 1.0f));
    addIn(rooms[1], "Steel Ball", sphere, {-0.5f, 1.0f, -1.0f}, vec3(2.0f), mat(0xd9dde2, 0.12f, 1.0f));
    addIn(rooms[1], "Clay Ball", sphere, {-3.0f, 0.7f, 1.2f}, vec3(1.4f), mat(0xd8d0c4, 0.9f));
    add("Pedestal", cube, {-7.5f, 0.5f, -3.5f}, {1.2f, 1.0f, 1.2f}, mat(0x23252b, 0.35f));
    addIn(rooms[1], "Crate", cube, {2.5f, 0.6f, -3.2f}, {1.2f, 1.2f, 1.2f}, mat(0x9a6b42, 0.65f));
    auto light = [&](const char* name, vec3 pos, u32 hex, float intensity, float radius, float spot = 0.0f) {
        Transform t;
        t.position = pos;
        if (spot > 0.0f) t.rotation = glm::angleAxis(math::radians(-90.0f), vec3(1, 0, 0));
        Entity e = w.create(t, name);
        PointLightComponent l{color::hex(hex), intensity, radius};
        l.spotAngle = spot;
        w.add<PointLightComponent>(e, l);
        return e;
    };
    light("Warm Lamp", {-5.0f, 3.6f, 0.5f}, 0xffb36b, 5.0f, 9.0f);
    light("Cool Lamp", rooms[1].centre + rooms[1].turn * vec3(0.0f, 3.6f, 0.5f), 0x9cc8ff, 4.0f, 9.0f);
    light("Pedestal Spot", {-7.5f, 4.3f, -3.5f}, 0xfff1d6, 14.0f, 6.0f, 38.0f);
    for (int i = 0; i < 4; ++i) { // small sconces along the back walls
        const Room& room = rooms[i < 2 ? 0 : 1];
        light("Sconce", room.centre + room.turn * vec3(i % 2 == 0 ? -2.5f : 2.5f, 2.6f, -4.6f), i < 2 ? 0xffc27a : 0xa9d4ff, 1.5f, 3.5f);
    }
    auto probe = [&](const char* name, const Room& room, vec3 size) {
        Transform t;
        t.position = room.centre + room.turn * vec3(0.0f, 2.25f, 0.0f);
        t.rotation = room.turn;
        Entity e = w.create(t, name);
        w.add<ReflectionProbe>(e, ReflectionProbe{.size = size, .blendDistance = 0.75f});
        return e;
    };
    probe("West Probe", rooms[0], {10.4f, 5.2f, 10.4f});
    Entity eastProbe = probe("East Probe (turned)", rooms[1], {10.4f, 5.2f, 10.4f});
    auto volume = [&](const char* name, const Room& room) {
        Transform t;
        t.position = room.centre + room.turn * vec3(0.0f, 2.2f, 0.0f);
        t.rotation = room.turn;
        Entity e = w.create(t, name);
        w.add<LightProbeVolume>(e, LightProbeVolume{.size = {10.5f, 4.0f, 9.5f}, .countX = 4, .countY = 2, .countZ = 3, .blendDistance = 1.0f});
        return e;
    };
    volume("West Light Probes", rooms[0]);
    volume("East Light Probes (turned)", rooms[1]);
    ed.select(eastProbe);
    editor::applyLightingPreset(ed, editor::LightingPreset::Interior);
    ed.settings().camera.position = {1.0f, 3.2f, 14.5f};
    ed.settings().camera.lookAt({1.0f, 1.3f, -1.0f});
    editor::Editor::ViewportState& vp = ed.viewport();
    vp.camera.position = {1.0f, 3.2f, 14.5f};
    vp.camera.lookAt({1.0f, 1.3f, -1.0f});
    const vec3 f = vp.camera.forward();
    vp.yaw = std::atan2(-f.x, -f.z);
    vp.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
    vp.camera.rotation = math::fromYawPitch(vp.yaw, vp.pitch);
    const fs::path dir = fs::temp_directory_path() / "sd_lighting_demo";
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::remove(dir / "gallery.lighting", ec);
    ed.saveSceneAs((dir / "gallery.scene").string());
    editor::panels().lighting = true;
    if (bake) editor::startLightingBake(ed);
    // Captures: the toasts (opened, saved, baked) go once the bake is done.
    if (!ed.hasFrameHook())
        ed.setFrameHook([](editor::Editor& e) {
            if (editor::lightingBaking()) return true;
            e.clearNotifications();
            return false;
        });
}

int g_selfTestFailures = 0;
void runSelfTestFrames(editor::Editor& ed);

void runSelfTest(editor::Editor& ed) {
    int& failures = g_selfTestFailures;
    auto check = [&](bool ok, const char* what) {
        if (!ok) ++failures;
        if (ok) SD_INFO("self-test ok: {}", what);
        else SD_ERROR("self-test FAILED: {}", what);
    };
    auto count = [&] {
        size_t n = 0;
        for (auto [e, t] : ed.world().view<Transform>().each()) {
            (void)t;
            if (!ed.world().pendingDestroy(e)) ++n;
        }
        return n;
    };
    const size_t start = count();
    Entity cube = ed.createEntity("cube");
    check(count() == start + 1 && ed.world().has<MeshRenderer>(cube), "create cube");
    ed.undo();
    check(count() == start, "undo create");
    ed.redo();
    check(count() == start + 1, "redo create");
    Entity relic = ed.world().findByName("Relic");
    Entity copy = ed.duplicate(relic);
    check(copy != kNullEntity && ed.world().children(relic).size() == 1 && ed.world().children(copy).size() == 1,
          "duplicate keeps children");
    check(ed.reparent(copy, ed.world().findByName("Player")), "reparent");
    check(!ed.reparent(ed.world().findByName("Player"), copy), "reparent refuses a cycle");
    const size_t beforePlay = count();
    const vec3 relicPos = ed.world().get<Transform>(relic).position;
    ed.play();
    check(ed.playing() && count() == beforePlay && ed.world().valid(relic), "play copies the world with the same ids");
    ed.world().get<Transform>(relic).position.y += 5.0f;
    ed.world().destroy(relic);
    ed.world().flushDestroyed();
    ed.stop();
    check(!ed.playing() && ed.world().valid(relic) && ed.world().get<Transform>(relic).position == relicPos,
          "stop restores the edit world");
    ed.destroy(copy);
    ed.world().flushDestroyed();
    check(count() == beforePlay - 2, "delete removes children");
    while (ed.canUndo()) ed.undo();
    check(count() == start, "undo everything");

    // --- Selection: several entities at once ---
    {
        World& w = ed.world();
        auto worldPos = [&](Entity e) { return vec3(w.worldMatrix(e)[3]); };
        auto near = [](const vec3& a, const vec3& b) { return glm::length(a - b) < 1e-3f; };
        const Entity player = w.findByName("Player"), keeper = w.findByName("Keeper"), lantern = w.findByName("Lantern");
        const Entity walls = w.findByName("Walls"), pillars = w.findByName("Pillars");

        ed.select(player);
        ed.toggleSelect(keeper);
        ed.addToSelection(lantern);
        check(ed.selection().size() == 3 && ed.selected() == lantern && ed.isSelected(player) && ed.isSelected(keeper),
              "multi-select: toggle and add, the last one is active");
        ed.toggleSelect(keeper);
        check(ed.selection().size() == 2 && !ed.isSelected(keeper) && ed.selected() == lantern, "multi-select: toggle removes");
        check(ed.selectionRoots() == std::vector<Entity>{player}, "selection roots leave out children of a selected parent");
        const std::vector<Entity> order = ed.hierarchyOrder();
        check(order.size() == count(), "hierarchy order lists every entity");
        ed.select(order[1]);
        ed.selectRange(order[4]);
        check(ed.selection().size() == 4 && ed.selected() == order[4] && ed.isSelected(order[2]), "shift-range selects the rows in between");
        ed.selectRange(order[0]);
        check(ed.selection().size() == 2 && ed.isSelected(order[0]) && ed.isSelected(order[1]), "a second range pivots on the same anchor");
        ed.selectAll();
        check(ed.selection().size() == count(), "select all");
        ed.clearSelection();
        check(ed.selection().empty() && ed.selected() == kNullEntity && !ed.canUndo(), "clear selection (selecting is not an undo step)");

        // Group
        const vec3 playerAt = worldPos(player), keeperAt = worldPos(keeper);
        ed.setSelection({player, keeper});
        const Entity group = ed.groupSelection();
        check(group != kNullEntity && w.parent(player) == group && w.parent(keeper) == group && count() == start + 1 &&
                  ed.selection() == std::vector<Entity>{group},
              "group: one new parent, selected");
        check(near(worldPos(player), playerAt) && near(worldPos(keeper), keeperAt), "group keeps world positions");
        ed.undo();
        check(count() == start && w.valid(player) && w.parent(player) == kNullEntity && w.parent(keeper) == kNullEntity, "undo group");

        // Duplicate and delete several
        ed.setSelection({player, keeper, lantern}); // the lantern is the player's child: it comes along
        const std::vector<Entity> copies = ed.duplicateSelection();
        check(copies.size() == 2 && count() == start + 3 && ed.selection() == copies, "multi-duplicate: the copies are selected");
        check(copies.size() == 2 && near(worldPos(copies[0]), playerAt) && near(worldPos(copies[1]), keeperAt) &&
                  w.children(copies[0]).size() == 1,
              "multi-duplicate keeps the layout and the children");
        ed.deleteSelection();
        w.flushDestroyed();
        check(count() == start && ed.selection().empty(), "multi-delete");
        ed.undo();
        check(count() == start + 3, "undo multi-delete is one step");
        ed.undo();
        check(count() == start && !ed.canUndo(), "undo multi-duplicate is one step");

        // Hierarchy drag and drop: reorder and reparent
        const std::vector<Entity> kids = w.children(pillars);
        check(kids.size() == 4, "pillars has four children");
        if (kids.size() == 4) {
            check(ed.moveEntities({kids[3]}, pillars, kids[0]) &&
                      w.children(pillars) == std::vector<Entity>{kids[3], kids[0], kids[1], kids[2]},
                  "reorder: move the last sibling to the front");
            const vec3 at = worldPos(kids[0]);
            check(ed.moveEntities({kids[1], kids[0]}, walls) && w.parent(kids[0]) == walls && w.parent(kids[1]) == walls,
                  "reparent two entities at once");
            const std::vector<Entity> wallKids = w.children(walls);
            check(wallKids.size() == 6 && wallKids[4] == kids[0] && wallKids[5] == kids[1] && near(worldPos(kids[0]), at),
                  "reparent appends in order and keeps world positions");
            check(!ed.moveEntities({walls}, kids[0]), "move refuses a cycle");
            check(ed.moveEntities({keeper}, kNullEntity, w.roots().front()) && w.roots().front() == keeper &&
                      ed.hierarchyOrder().front() == keeper,
                  "reorder the roots");
            // The order is saved with the scene.
            World reloaded;
            sceneFromString(sceneToString(w, ed.settings(), ed.serializeContext()), reloaded, nullptr, ed.serializeContext());
            const std::vector<Entity> saved = reloaded.children(reloaded.findByName("Pillars"));
            check(reloaded.roots().front() == reloaded.findByName("Keeper") && saved.size() == 2 && saved.front() == kids[3],
                  "sibling order survives save and load");
            ed.undo();
            ed.undo();
            ed.undo();
            check(!ed.canUndo() && w.children(pillars) == kids && !w.has<SiblingIndex>(kids[0]), "undo restores the order");
        }

        // Hidden / locked are editor-only: nothing saved, nothing to undo.
        const std::string before = sceneToString(w, ed.settings(), ed.serializeContext());
        const Entity wall = w.children(walls).front();
        ed.setHidden(walls, true);
        ed.setLocked(player, true);
        check(ed.isHidden(wall) && !ed.hiddenSelf(wall) && ed.isLocked(lantern) && !ed.isHidden(player) && !ed.isLocked(keeper),
              "hidden and locked apply to children");
        ed.applyHidden(true);
        check(!w.get<MeshRenderer>(wall).visible, "hidden entities are switched off for the editor's draw");
        ed.applyHidden(false);
        check(w.get<MeshRenderer>(wall).visible && sceneToString(w, ed.settings(), ed.serializeContext()) == before && !ed.canUndo(),
              "hidden and locked don't change the saved scene");
        ed.setHidden(walls, false);
        ed.setLocked(player, false);
        check(!ed.isHidden(wall) && !ed.isLocked(lantern), "show and unlock");
        ed.clearSelection();
    }

    // --- Viewport: orthographic views, view switching, bookmarks, drop to floor, game camera ---
    {
        World& w = ed.world();
        editor::Editor::ViewportState& v = ed.viewport();
        auto near = [](const vec3& a, const vec3& b, float eps = 1e-3f) { return glm::length(a - b) < eps; };
        auto clip = [](const mat4& m, const vec3& p) {
            vec4 c = m * vec4(p, 1.0f);
            return vec3(c) / c.w;
        };
        Camera ortho;
        ortho.orthographic = true;
        ortho.orthoSize = 4.0f;
        const mat4 op = ortho.projection(2.0f);
        check(near(clip(op, {8, 4, -10}), vec3(1, 1, clip(op, {8, 4, -10}).z)) && near(clip(op, {8, 4, -300}), vec3(1, 1, clip(op, {8, 4, -300}).z)) &&
                  std::abs((op * vec4(1, 2, -50, 1)).w - 1.0f) < 1e-5f,
              "orthographic projection: orthoSize is the half height at every depth, aspect widens it");

        ed.clearSelection();
        const vec3 startPos = v.camera.position;
        const quat startRot = v.camera.rotation;
        const float startYaw = v.yaw, startPitch = v.pitch;
        check(ed.runCommand("view.top") && v.move.active, "view switch starts a smooth camera move");
        ed.finishCameraMove();
        check(v.camera.orthographic && v.viewAxis == editor::ViewAxis::Top && near(v.camera.forward(), {0, -1, 0}) &&
                  near(v.camera.up(), {0, 0, -1}),
              "top view: orthographic, looking down with -Z up the screen");
        ed.runCommand("view.front");
        ed.finishCameraMove();
        check(v.camera.orthographic && near(v.camera.forward(), {0, 0, -1}), "front view looks along -Z");
        const float frontSize = v.camera.orthoSize;
        ed.runCommand("view.right");
        ed.finishCameraMove();
        check(v.camera.orthographic && near(v.camera.forward(), {-1, 0, 0}) && std::abs(v.camera.orthoSize - frontSize) < 1e-3f,
              "right view looks along -X and keeps the view size");
        ed.setViewAxis(editor::ViewAxis::Bottom, false);
        check(near(v.camera.forward(), {0, 1, 0}) && !v.move.active, "bottom view (no animation)");
        ed.setOrthographic(false, false);
        check(!v.camera.orthographic && near(v.camera.forward(), {0, 1, 0}) && v.viewAxis == editor::ViewAxis::Perspective,
              "orthographic off keeps the direction");
        ed.runCommand("view.orthographic");
        ed.finishCameraMove();
        check(v.camera.orthographic && ed.commands().find("view.orthographic")->checked(ed), "orthographic toggle command");
        ed.setViewAxis(editor::ViewAxis::Perspective, false);
        check(!v.camera.orthographic && std::abs(v.pitch) < 1.5f, "back to a perspective view");

        // Bookmarks: stored per scene in the preferences, recalled exactly.
        v.camera.position = {3, 4, 5};
        v.yaw = 0.7f;
        v.pitch = -0.3f;
        v.camera.rotation = math::fromYawPitch(v.yaw, v.pitch);
        const vec3 markPos = v.camera.position, markFwd = v.camera.forward();
        ed.storeBookmark(3);
        editor::EditorPrefs saved;
        check(ed.hasBookmark(3) && saved.load(ed.prefsPath()) && saved.bookmarks[ed.scenePath()][2].set &&
                  std::abs(saved.bookmarks[ed.scenePath()][2].yaw - 0.7f) < 1e-5f,
              "store a camera bookmark (saved in the preferences)");
        ed.setViewAxis(editor::ViewAxis::Top, false);
        check(ed.recallBookmark(3, false) && near(v.camera.position, markPos) && near(v.camera.forward(), markFwd) && !v.camera.orthographic,
              "recall a camera bookmark");
        check(!ed.hasBookmark(9) && !ed.recallBookmark(9) && ed.runCommand("view.bookmark.recall3"), "empty bookmarks are refused");
        ed.finishCameraMove();

        // Drop to floor: a cube in the air lands on the floor (y = 0) in an empty corner.
        const Entity cube = ed.createEntity("cube");
        Transform t = w.get<Transform>(cube);
        t.position = {10.0f, 5.0f, -10.0f};
        w.setTransformImmediate(cube, t);
        ed.select(cube);
        AABB before, after;
        ed.entityWorldBounds(cube, before);
        check(before.min.y > 4.0f && ed.runCommand("edit.dropToFloor") && ed.entityWorldBounds(cube, after) && std::abs(after.min.y) < 0.02f &&
                  near(vec3(after.center().x, 0, after.center().z), vec3(before.center().x, 0, before.center().z)),
              "drop to floor puts the cube on the floor");
        const RayHit under = ed.raycastScene(Ray{vec3(10.0f, 3.0f, -10.0f), vec3(0, -1, 0)}, {});
        check(under && under.entity == cube && std::abs(under.point.y - after.max.y) < 0.02f && near(under.normal, {0, 1, 0}),
              "scene raycast hits the dropped cube's top face");
        check(!ed.dropSelectionToFloor(), "drop to floor again does nothing");
        ed.undo();
        check(std::abs(w.get<Transform>(cube).position.y - 5.0f) < 1e-4f, "undo drop to floor");
        ed.undo(); // the cube
        w.flushDestroyed();

        // Game camera and view.
        ed.alignViewWithGameCamera(false);
        check(near(v.camera.position, ed.settings().camera.position) && near(v.camera.forward(), ed.settings().camera.forward()),
              "align view with game camera");
        const Camera gameBefore = ed.settings().camera;
        v.camera.position = {1, 2, 3};
        v.yaw = -0.4f;
        v.pitch = -0.2f;
        v.camera.rotation = math::fromYawPitch(v.yaw, v.pitch);
        check(ed.runCommand("view.alignGameCamera") && near(ed.settings().camera.position, {1, 2, 3}) &&
                  near(ed.settings().camera.forward(), v.camera.forward()) && ed.dirty(),
              "align game camera with view");
        ed.undo();
        check(near(ed.settings().camera.position, gameBefore.position) && !ed.canUndo(), "undo align game camera");
        v.camera.position = startPos;
        v.camera.rotation = startRot;
        v.yaw = startYaw;
        v.pitch = startPitch;
    }

    // Game data.
    GameData& data = ed.gameData();
    check(data.findItem("coin") && data.findItem("key") && data.findNpc("keeper") && data.findSequence("relic_wake") &&
              data.findNpc("keeper")->talk.size() == 3 && data.findSequence("relic_wake")->actions.size() == 4,
          "game data loads");
    const std::string coinName = data.items[0].name;
    ed.recordUndo("Edit Item.Name");
    data.items[0].name = "Self-test coin";
    ed.markDirty();
    ed.undo();
    check(ed.gameData().items[0].name == coinName, "undo restores a data edit");
    ed.redo();
    check(ed.gameData().items[0].name == "Self-test coin", "redo reapplies a data edit");
    ed.undo();
    check(!ed.gameDataChanged(), "data back to what is on disk");

    // Save writes data files (only when changed), and undo + save restores them.
    std::string tmpScene = ed.projectDir() + "selftest-data.scene.json";
    std::string itemsFile = ed.projectDir() + "data/items.json";
    auto fileHas = [](const std::string& path, const std::string& text) {
        std::ifstream f(path);
        std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return all.find(text) != std::string::npos;
    };
    ed.recordUndo("Add item");
    ed.gameData().items.push_back({"selftest_item", "Self-test item", "", vec3(1.0f), vec3(0.0f), ""});
    ed.markDirty();
    check(ed.gameDataChanged() && ed.saveSceneAs(tmpScene) && fileHas(itemsFile, "selftest_item") && !ed.gameDataChanged(),
          "save writes data files");
    ed.undo();
    check(ed.saveSceneAs(tmpScene) && !fileHas(itemsFile, "selftest_item"), "undo and save restores data files");
    std::remove(tmpScene.c_str());

    // Interacting with the example interactable runs its rules.
    Entity exampleRelic = ed.world().findByName("Relic");
    ed.play();
    GameplaySystem* game = activeGameplay();
    check(game != nullptr, "the example game runs a GameplaySystem");
    if (game) {
        check(game->interact(exampleRelic) && game->state().get("relic_touched") == 1 && game->state().has("coin"),
              "interact runs the first rule (flag set, coin given)");
        game->state().select(0);
        check(game->state().selectedItem() == "coin" && game->interact(exampleRelic) && game->state().has("key") &&
                  !game->state().has("coin"),
              "interact with the coin runs the second rule");
        const NpcDef* keeper = ed.gameData().findNpc("keeper");
        const DialogueNode* node = keeper ? game->pickTalkNode(*keeper) : nullptr;
        check(node && node->id == "keeper_hello", "dialogue preview picks the first node");
    }
    ed.stop();
    check(activeGameplay() == nullptr, "stop ends the GameplaySystem");
    failures += editor::runRemoteControlChecks(ed); // the commands tools/mcp (Claude) uses
    std::string tmp = ed.projectDir() + "selftest.scene.json";
    check(ed.saveSceneAs(tmp), "save");
    check(!ed.prefs().recentScenes.empty() && ed.prefs().recentScenes.front() == ed.scenePath(), "save adds the scene to recent scenes");

    // Command registry: built-in commands run by id, custom ones can be added.
    check(ed.commands().find("file.save") && ed.commands().find("edit.undo") && ed.commands().find("play.toggle") &&
              ed.commands().find("view.commandPalette") && ed.commands().find("view.resetLayout"),
          "command registry has the built-in commands");
    const size_t beforeCommand = count();
    check(ed.runCommand("entity.create.cube") && count() == beforeCommand + 1, "run a command by id (create cube)");
    check(ed.runCommand("edit.undo") && count() == beforeCommand, "run undo by id");
    check(!ed.runCommand("no.such.command"), "an unknown command id is refused");
    bool customRan = false;
    ed.commands().add({.id = "selftest.custom", .label = "Self-test", .run = [&](editor::Editor&) { customRan = true; }});
    ed.commands().add({.id = "selftest.disabled", .label = "Disabled", .run = [&](editor::Editor&) { customRan = false; },
                       .enabled = [](editor::Editor&) { return false; }});
    check(ed.runCommand("selftest.custom") && customRan && !ed.runCommand("selftest.disabled") && customRan,
          "custom commands run; disabled ones don't");
    check(ed.runCommand("play.toggle") && ed.playing() && ed.runCommand("play.toggle") && !ed.playing(), "play toggle by id");
    // The Edit menu's selection commands act on the whole selection.
    {
        const Entity player = ed.world().findByName("Player"), keeper = ed.world().findByName("Keeper");
        ed.setSelection({player, keeper});
        const size_t beforeDup = count();
        check(ed.runCommand("edit.duplicate") && count() > beforeDup && ed.selection().size() == 2 && !ed.isSelected(player),
              "duplicate command duplicates the whole selection");
        ed.undo();
        check(count() == beforeDup, "undo duplicate command");
        check(ed.runCommand("edit.selectAll") && ed.selection().size() == count() && ed.runCommand("edit.deselectAll") &&
                  ed.selection().empty() && !ed.runCommand("edit.group"),
              "select all / deselect all commands; group needs a selection");
    }
    check(editor::fuzzyScore("svs", "Save Scene As") > 0 && editor::fuzzyScore("xyz", "Save Scene") < 0 &&
              editor::fuzzyScore("rel", "Relic") > editor::fuzzyScore("rel", "Point Light Relay"),
          "fuzzy matching");

    // Preferences round trip.
    {
        editor::EditorPrefs p;
        p.uiScale = 1.25f;
        p.theme = editor::ThemeKind::Light;
        p.accent[0] = 0.5f;
        p.playModeTint = false;
        p.autosaveMinutes = 3.0f;
        p.flySpeed = 12.5f;
        p.addRecent("/a.scene.json");
        p.addRecent("/b.scene.json");
        p.addRecent("/a.scene.json");
        std::string prefsFile = ed.projectDir() + "selftest-prefs.json";
        editor::EditorPrefs q;
        check(p.save(prefsFile) && q.load(prefsFile) && q == p && q.recentScenes.size() == 2 && q.recentScenes.front() == "/a.scene.json",
              "preferences save and load");
        std::remove(prefsFile.c_str());
    }

    // Autosave writes a backup next to the scene and never the scene itself; saving removes it.
    {
        ed.createEntity("sphere");
        const std::string backup = ed.autosavePath();
        std::ifstream sceneBefore(ed.scenePath());
        std::string before((std::istreambuf_iterator<char>(sceneBefore)), std::istreambuf_iterator<char>());
        check(backup != ed.scenePath() && ed.writeAutosave() && std::filesystem::exists(backup) && fileHas(ed.scenePath(), before) &&
                  !fileHas(ed.scenePath(), "\"Sphere\"") && fileHas(backup, "\"Sphere\""),
              "autosave writes a backup next to the scene");
        ed.undo();
        check(ed.saveScene() && !std::filesystem::exists(backup), "saving removes the autosave backup");
    }

    // Fonts: Inter with the icon font merged in.
    check(editor::theme::fonts().loaded && editor::theme::fonts().icons && ImGui::GetIO().Fonts->Fonts[0]->IsGlyphInFont(0xf04b),
          "UI and icon fonts load");

    // --- Prefabs, placing models, thumbnails ---
    {
        namespace fs = std::filesystem;
        auto worldPos = [&](Entity e) { return vec3(ed.world().worldMatrix(e)[3]); };
        auto near = [](const vec3& a, const vec3& b) { return glm::length(a - b) < 1e-3f; };
        auto kids = [&](Entity e) { return ed.world().children(e).size(); };
        const std::string folder = ed.projectDir() + "selftest-prefabs/";
        fs::remove_all(folder);
        const size_t before = count();
        const Entity pillars = ed.world().findByName("Pillars"), walls = ed.world().findByName("Walls");

        check(editor::assetKind("a.prefab.json") == editor::AssetKind::Prefab && editor::assetKind("a.scene.json") == editor::AssetKind::Scene &&
                  editor::assetKind("a.GLB") == editor::AssetKind::Model && editor::assetKind("a.png") == editor::AssetKind::Texture &&
                  editor::assetKind("a.wav") == editor::AssetKind::Sound && editor::assetKind("a.json") == editor::AssetKind::Data,
              "asset kinds by file name");
        check(ed.assetRelative(ed.projectDir() + "models/crate.glb") == "models/crate.glb" && ed.assetRelative("/somewhere/else.glb").empty(),
              "project-relative asset paths");

        // Create: the file is written, the entity becomes an instance of it.
        const std::string rel = ed.createPrefab(pillars, "selftest-prefabs/Pillars");
        const std::string file = ed.projectDir() + rel;
        check(rel == "selftest-prefabs/Pillars.prefab.json" && fs::exists(file) && ed.world().has<PrefabInstance>(pillars) &&
                  ed.world().get<PrefabInstance>(pillars).source == rel && count() == before,
              "create prefab: file written, the entity is linked to it");
        check(fileHas(file, "standard.entities") && fileHas(file, "\"Pillar\"") && !fileHas(file, "PrefabInstance"),
              "prefab file is an entity list without the instance link");
        ed.undo();
        check(!ed.world().has<PrefabInstance>(pillars) && fs::exists(file), "undo create prefab removes the link (the file stays)");
        ed.redo();
        check(ed.world().has<PrefabInstance>(pillars), "redo create prefab");

        // Instantiate twice: at a point, and as a child.
        const vec3 at{3.0f, 0.0f, 3.5f};
        const Entity a = ed.instantiatePrefab(rel, kNullEntity, &at);
        check(a != kNullEntity && count() == before + 5 && kids(a) == 4 && ed.world().has<PrefabInstance>(a) && near(worldPos(a), at) &&
                  ed.selected() == a && ed.world().get<Name>(a).value == "Pillars",
              "instantiate prefab at a point");
        const Entity b = ed.instantiatePrefab(rel, walls);
        check(b != kNullEntity && count() == before + 10 && ed.world().parent(b) == walls && near(ed.world().get<Transform>(b).position, vec3(0.0f)),
              "instantiate prefab as a child");
        ed.undo();
        ed.world().flushDestroyed();
        check(count() == before + 5 && !ed.world().valid(b), "undo instantiate");
        ed.redo();
        check(count() == before + 10 && ed.world().valid(b) && ed.world().parent(b) == walls, "redo instantiate");

        // Edit one instance and apply: the file and the other instances follow; roots keep their place.
        ed.world().get<Transform>(b).position = {1.0f, 0.0f, -2.0f};
        ed.world().get<Name>(b).value = "Second";
        ed.recordUndo("Edit instance");
        ed.world().get<MeshRenderer>(ed.world().children(a).front()).material.color = vec4(1.0f, 0.0f, 0.0f, 1.0f);
        const Entity extra = ed.createEntity("sphere", a);
        ed.world().get<Name>(extra).value = "Finial";
        check(ed.applyPrefab(a) && fileHas(file, "\"Finial\""), "apply writes the instance to the prefab file");
        check(ed.world().valid(b) && kids(b) == 5 && kids(pillars) == 5 && ed.world().parent(b) == walls && ed.world().get<Name>(b).value == "Second" &&
                  near(ed.world().get<Transform>(b).position, vec3(1.0f, 0.0f, -2.0f)) && ed.world().has<PrefabInstance>(b),
              "apply updates the other instances (root transform, name and parent kept)");
        bool red = false;
        for (Entity c : ed.world().children(b))
            if (auto* mr = ed.world().tryGet<MeshRenderer>(c); mr && near(vec3(mr->material.color), vec3(1.0f, 0.0f, 0.0f))) red = true;
        check(red && kids(a) == 5 && ed.world().valid(extra), "apply carries component values; the applied instance is untouched");
        ed.undo();
        ed.world().flushDestroyed();
        check(kids(b) == 4 && kids(pillars) == 4 && kids(a) == 5 && fileHas(file, "\"Finial\""),
              "undo apply restores the other instances (the file is not rolled back)");
        ed.redo();
        check(kids(b) == 5 && kids(pillars) == 5, "redo apply");

        // Revert: contents come back from the file; the root keeps its transform and name.
        ed.destroy(ed.world().children(b).front());
        ed.world().flushDestroyed();
        ed.world().add<PointLightComponent>(b);
        check(kids(b) == 4 && ed.revertPrefab(b) && kids(b) == 5 && !ed.world().has<PointLightComponent>(b) && ed.world().get<Name>(b).value == "Second" &&
                  near(ed.world().get<Transform>(b).position, vec3(1.0f, 0.0f, -2.0f)) && ed.world().parent(b) == walls,
              "revert reloads the instance and keeps the root's transform and name");
        ed.undo();
        ed.world().flushDestroyed();
        check(kids(b) == 4 && ed.world().has<PointLightComponent>(b), "undo revert");
        ed.redo();
        check(kids(b) == 5, "redo revert");

        // Unpack.
        check(ed.unpackPrefab(b) && !ed.world().has<PrefabInstance>(b) && kids(b) == 5 && ed.prefabInstanceRoot(ed.world().children(b).front()) == kNullEntity,
              "unpack removes the link and keeps the entities");
        check(!ed.applyPrefab(b) && !ed.revertPrefab(b), "apply / revert need an instance");
        ed.undo();
        check(ed.world().has<PrefabInstance>(b) && ed.prefabInstanceRoot(ed.world().children(b).front()) == b, "undo unpack");

        // A renamed prefab file keeps its instances.
        ed.retargetPrefabInstances(rel, "selftest-prefabs/Columns.prefab.json");
        check(ed.world().get<PrefabInstance>(a).source == "selftest-prefabs/Columns.prefab.json", "instances follow a renamed prefab");
        ed.retargetPrefabInstances("selftest-prefabs/Columns.prefab.json", rel);

        // Opening a scene refreshes its instances from the files as they are then.
        const std::string prefabScene = ed.projectDir() + "selftest-prefabs/scene.scene.json";
        check(ed.saveSceneAs(prefabScene), "save a scene with prefab instances");
        const Entity more = ed.createEntity("cube", a);
        ed.world().get<Name>(more).value = "Plinth";
        check(ed.applyPrefab(a) && kids(b) == 6, "apply again (the saved scene still has the old contents)");
        ed.discardChanges();
        check(ed.openScene(prefabScene) && ed.world().valid(b) && kids(b) == 6 && kids(a) == 6 && kids(pillars) == 6 &&
                  ed.world().get<Name>(b).value == "Second" && near(ed.world().get<Transform>(b).position, vec3(1.0f, 0.0f, -2.0f)) && !ed.dirty(),
              "reopening a scene refreshes its prefab instances");
        // A missing prefab leaves the instance alone.
        fs::rename(file, file + ".gone");
        ed.discardChanges();
        check(ed.openScene(prefabScene) && ed.world().valid(b) && kids(b) == 5 && ed.world().has<PrefabInstance>(b), "a missing prefab file leaves instances as saved");
        fs::rename(file + ".gone", file);

        // Drop points and models.
        const vec3 ground = ed.dropPoint(Ray{{30.0f, 10.0f, 30.0f}, {0.0f, -1.0f, 0.0f}});
        const Entity relicNow = ed.world().findByName("Relic");
        const vec3 onRelic = ed.dropPoint(Ray{worldPos(relicNow) + vec3(0.0f, 10.0f, 0.0f), {0.0f, -1.0f, 0.0f}});
        check(near(ground, vec3(30.0f, 0.0f, 30.0f)) && onRelic.y > worldPos(relicNow).y && std::abs(onRelic.x - worldPos(relicNow).x) < 1e-3f,
              "drop point: on the surface under the ray, else on the ground plane");
        const vec3 spot{-3.0f, 0.0f, 2.0f};
        const Entity crate = ed.placeModel("models/crate.glb", kNullEntity, &spot);
        AABB crateBounds;
        check(crate != kNullEntity && ed.world().has<ModelRenderer>(crate) && ed.world().get<ModelRenderer>(crate).model && ed.entityWorldBounds(crate, crateBounds) &&
                  std::abs(crateBounds.min.y - spot.y) < 1e-3f && std::abs(crateBounds.center().x - spot.x) < 0.6f,
              "place a model: it rests on the drop point");
        check(ed.placeAsset("models/crate.glb") != kNullEntity && ed.placeAsset(rel) != kNullEntity &&
                  ed.placeAsset("sounds/blip.wav") == kNullEntity && ed.instantiatePrefab("selftest-prefabs/none.prefab.json") == kNullEntity,
              "place by file kind; other files and missing prefabs are refused");
        check(ed.commands().find("prefab.create") && ed.commands().find("prefab.place") && ed.commands().find("prefab.apply") &&
                  ed.commands().find("prefab.revert") && ed.commands().find("prefab.unpack"),
              "prefab commands are registered");
        ed.select(b);
        check(ed.runCommand("prefab.unpack") && !ed.world().has<PrefabInstance>(b) && !ed.runCommand("prefab.unpack"), "unpack by command id");

        // Thumbnails: rendered previews for models and prefabs, cached on disk.
        editor::Thumbnails& thumbs = ed.thumbnails();
        auto covered = [](const Image& img) {
            size_t solid = 0, colours = 0;
            u32 last = 0;
            for (size_t i = 0; i + 3 < img.pixels.size(); i += 4) {
                if (img.pixels[i + 3] > 128) ++solid;
                const u32 c = static_cast<u32>(img.pixels[i] >> 4) << 8 | static_cast<u32>(img.pixels[i + 1] >> 4) << 4 | (img.pixels[i + 2] >> 4);
                if (img.pixels[i + 3] > 128 && c != last) ++colours, last = c;
            }
            const size_t total = img.pixels.size() / 4;
            return total > 0 && solid > total / 50 && solid < total * 9 / 10 && colours > 50;
        };
        const std::string crateFile = ed.projectDir() + "models/crate.glb";
        const Image modelThumb = thumbs.render(crateFile);
        check(modelThumb.width == editor::Thumbnails::kSize && modelThumb.height == editor::Thumbnails::kSize && covered(modelThumb),
              "model thumbnail: a rendered image with a transparent background");
        const Image prefabThumb = thumbs.render(file);
        check(prefabThumb.width == editor::Thumbnails::kSize && covered(prefabThumb), "prefab thumbnail renders the prefab's meshes");
        check(thumbs.render(ed.projectDir() + "project.json").width == 0 && !editor::Thumbnails::supports("theme.mp3") &&
                  !editor::Thumbnails::supports("notes.txt") &&
                  editor::Thumbnails::supports("crate.glb") && editor::Thumbnails::supports("a.prefab.json"),
              "files without a preview have no thumbnail");
        const std::string cached = thumbs.cacheDir() + thumbs.cacheFile(crateFile);
        std::remove(cached.c_str());
        thumbs.clear();
        check(thumbs.get(crateFile) == nullptr && thumbs.pending(crateFile), "a thumbnail is queued, not made, when first asked for");
        for (int i = 0; i < 200 && thumbs.pending(crateFile); ++i) thumbs.update();
        const Texture* tex = thumbs.get(crateFile);
        check(tex && tex->width() == editor::Thumbnails::kSize && fs::exists(cached) && fs::file_size(cached) > 500,
              "the thumbnail cache makes the image and stores it in .thumbs");
        thumbs.clear();
        thumbs.get(crateFile);
        for (int i = 0; i < 200 && thumbs.pending(crateFile); ++i) thumbs.update();
        check(thumbs.get(crateFile) != nullptr, "a cached thumbnail loads from disk");
        for (int i = 0; i < 4; ++i) thumbs.update(); // let replaced textures go

        ed.discardChanges();
        std::remove((prefabScene.substr(0, prefabScene.size() - 5) + ".autosave.json").c_str());
        fs::remove_all(folder);
    }

    check(ed.openScene(tmp) && count() == start, "reopen");

    // --- Prefab overrides: detect, save / load, refresh, revert / apply one, added entities, revert all, undo ---
    {
        namespace fs = std::filesystem;
        World* wp = &ed.world();
        auto W = [&]() -> World& { return (wp = &ed.world(), *wp); };
        auto near = [](const vec3& a, const vec3& b) { return glm::length(a - b) < 1e-3f; };
        auto kid = [&](Entity e, size_t i) { auto k = W().children(e); return i < k.size() ? k[i] : kNullEntity; };
        auto findOverride = [&](Entity inst, const std::string& target, const std::string& component, const std::string& key) {
            for (const PrefabOverride& o : ed.prefabOverrides(inst))
                if (o.target == target && o.component == component && o.key == key) return o;
            return PrefabOverride{};
        };
        const std::string folder = ed.projectDir() + "selftest-overrides/";
        fs::remove_all(folder);
        const std::string rel = ed.createPrefab(W().findByName("Walls"), "selftest-overrides/Walls");
        const std::string file = ed.projectDir() + rel;
        const vec3 at{0.0f, 0.0f, 20.0f}, at2{0.0f, 0.0f, -20.0f};
        Entity a = ed.instantiatePrefab(rel, kNullEntity, &at);
        Entity b = ed.instantiatePrefab(rel, kNullEntity, &at2);
        W().get<Name>(a).value = "Instance A";
        W().get<Name>(b).value = "Instance B";
        check(a != kNullEntity && b != kNullEntity && W().children(a).size() == 4 && ed.prefabOverrides(a).empty() &&
                  ed.prefabAddedObjects(a).empty() && W().get<PrefabInstance>(a).parts.size() == 5,
              "overrides: a new instance has none (root name and transform are the instance's own)");

        // Detect: a field, a child's transform, an added component, an added entity.
        const vec4 red{1.0f, 0.0f, 0.0f, 1.0f};
        const Entity a0 = kid(a, 0), a1 = kid(a, 1), a2 = kid(a, 2);
        ed.recordUndo("Edit");
        W().get<MeshRenderer>(a1).material.color = red;
        W().get<Transform>(a0).position = {1.0f, 2.0f, 3.0f};
        W().add<PointLightComponent>(a2);
        ed.markDirty();
        const Entity extra = ed.createEntity("sphere", a);
        W().get<Name>(extra).value = "Lamp Post";
        std::string path;
        check(ed.prefabOverrides(a).size() == 3 && !findOverride(a, "1", "MeshRenderer", "Color").component.empty() &&
                  !findOverride(a, "0", "Transform", "Position").component.empty() &&
                  findOverride(a, "2", "PointLight", "").value != "null" && !findOverride(a, "2", "PointLight", "").component.empty() &&
                  ed.prefabOverrides(b).empty(),
              "overrides: detected per entity and field by comparing with the prefab file");
        check(ed.prefabAddedObjects(a) == std::vector<Entity>{extra} && !ed.prefabPartPath(extra, path) && ed.prefabPartPath(a1, path) && path == "1",
              "overrides: an entity created under an instance is an added object");
        check(ed.prefabOverrideLabel(a, findOverride(a, "1", "MeshRenderer", "Color")).find("MeshRenderer") != std::string::npos,
              "overrides: readable labels");

        // Save / load round trip.
        const std::string scene = folder + "overrides.scene.json";
        check(ed.saveSceneAs(scene) && fileHas(scene, "\"Overrides\"") && fileHas(scene, "\"Parts\""), "overrides: saved with the scene");
        ed.discardChanges();
        check(ed.openScene(scene), "overrides: reopen the scene");
        a = W().findByName("Instance A");
        b = W().findByName("Instance B");
        check(a != kNullEntity && W().children(a).size() == 5 && ed.prefabOverrides(a).size() == 3 && ed.prefabAddedObjects(a).size() == 1 &&
                  near(vec3(W().get<MeshRenderer>(kid(a, 1)).material.color), vec3(red)) &&
                  near(W().get<Transform>(kid(a, 0)).position, {1.0f, 2.0f, 3.0f}) && W().has<PointLightComponent>(kid(a, 2)) &&
                  ed.prefabOverrides(b).empty(),
              "overrides: refreshed on open, the overrides and the added entity are kept");

        // Apply one value from B: the file and A follow, A keeps its own overrides.
        const Entity b3 = kid(b, 3);
        ed.recordUndo("Edit");
        W().get<Transform>(b3).scale = vec3(2.0f);
        ed.markDirty();
        const Entity a3 = kid(a, 3), a1Before = kid(a, 1);
        check(ed.applyPrefabOverride(b, findOverride(b, "3", "Transform", "Scale")) && ed.prefabOverrides(b).empty() &&
                  near(W().get<Transform>(a3).scale, vec3(2.0f)) && ed.prefabOverrides(a).size() == 3 &&
                  near(vec3(W().get<MeshRenderer>(kid(a, 1)).material.color), vec3(red)) && kid(a, 1) == a1Before && W().children(a).size() == 5,
              "overrides: apply one value; other instances refresh, keep their overrides and their entity ids");
        ed.undo();
        check(!near(W().get<Transform>(kid(a, 3)).scale, vec3(2.0f)) && near(W().get<Transform>(kid(b, 3)).scale, vec3(2.0f)),
              "overrides: undo apply restores the other instances");
        ed.redo();

        // Revert one value.
        const vec4 fileColor = W().get<MeshRenderer>(kid(b, 1)).material.color;
        check(ed.revertPrefabOverride(a, findOverride(a, "1", "MeshRenderer", "Color")) &&
                  near(vec3(W().get<MeshRenderer>(kid(a, 1)).material.color), vec3(fileColor)) && ed.prefabOverrides(a).size() == 2 &&
                  kid(a, 1) == a1Before,
              "overrides: revert one value to the prefab's");
        ed.undo();
        check(near(vec3(W().get<MeshRenderer>(kid(a, 1)).material.color), vec3(red)) && ed.prefabOverrides(a).size() == 3, "overrides: undo revert");
        ed.redo();

        // Apply one value from A: B gets it, A has one override less.
        check(ed.applyPrefabOverride(a, findOverride(a, "0", "Transform", "Position")) && near(W().get<Transform>(kid(b, 0)).position, {1.0f, 2.0f, 3.0f}) &&
                  ed.prefabOverrides(a).size() == 1 && fileHas(file, "\"Position\": [1, 2, 3]"),
              "overrides: apply one value to the prefab file");

        // Added entity: apply it to the file, the other instance gets it, A doesn't get it twice.
        const Entity post = ed.prefabAddedObjects(a).front();
        check(ed.applyAddedObject(post) && W().children(a).size() == 5 && W().children(b).size() == 5 && ed.prefabAddedObjects(a).empty() &&
                  ed.prefabPartPath(post, path) && fileHas(file, "Lamp Post"),
              "overrides: apply an added entity to the prefab");

        // Revert all: the added component goes; undo brings it back.
        const Entity spare = ed.createEntity("cube", kid(a, 0));
        check(ed.prefabAddedObjects(a).size() == 1 && ed.revertPrefab(a) && ed.prefabOverrides(a).empty() && ed.prefabAddedObjects(a).empty() &&
                  !W().has<PointLightComponent>(kid(a, 2)) && (W().flushDestroyed(), !W().valid(spare)),
              "overrides: revert all drops overrides and added entities");
        ed.undo();
        check(W().has<PointLightComponent>(kid(a, 2)) && ed.prefabOverrides(a).size() == 1 && ed.prefabAddedObjects(a).size() == 1,
              "overrides: undo revert all");
        ed.redo();

        // Revert an added entity, and the stored list follows undo steps.
        const Entity gone = ed.createEntity("cube", a);
        check(ed.revertAddedObject(gone) && (W().flushDestroyed(), !W().valid(gone)), "overrides: revert an added entity");
        ed.undo();
        check(ed.prefabAddedObjects(a).size() == 1, "overrides: undo revert of an added entity");

        ed.discardChanges();
        check(ed.openScene(tmp), "overrides: back to the test scene");
        fs::remove_all(folder);
    }

    // --- Console: capture, counts, filter, collapse, ring buffer, threads, clear on play ---
    {
        ed.clearLog();
        const editor::LogCounts zero = editor::logCounts();
        const bool emptied = zero.info == 0 && zero.warn == 0 && zero.error == 0;
        SD_INFO("console-test alpha");
        SD_WARN("console-test beta");
        SD_ERROR("console-test gamma\nwith a second line");
        for (int i = 0; i < 3; ++i) SD_WARN("console-test repeated");
        const editor::LogCounts counts = editor::logCounts();
        editor::ConsoleFilter f;
        f.search = "CONSOLE-TEST";
        const auto all = editor::filterLog(f);
        f.collapse = true;
        const auto collapsed = editor::filterLog(f);
        f.collapse = false;
        f.warn = false;
        const auto noWarn = editor::filterLog(f);
        f = {};
        f.search = "gamma";
        const auto gamma = editor::filterLog(f);
        check(emptied && counts.info == 1 && counts.warn == 4 && counts.error == 1, "console: counts per level, cleared by Clear");
        check(all.size() == 6 && collapsed.size() == 4 && collapsed.back().count == 3 && collapsed.back().lastSeq > collapsed.back().seq &&
                  noWarn.size() == 2 && gamma.size() == 1,
              "console: text search, level filter and collapse of repeated messages");
        editor::LogLine line;
        {
            std::lock_guard lock(editor::capturedLogMutex()); // (nothing may log while it is held)
            for (const editor::LogLine& l : editor::capturedLog())
                if (!gamma.empty() && l.seq == gamma.front().seq) line = l;
        }
        check(line.text == "console-test gamma\nwith a second line" && line.level == spdlog::level::err && line.source == "Editor" &&
                  line.file.rfind("main.cpp:", 0) == 0 && line.time.size() == 12,
              "console: lines keep time, level, source, file and the whole message");
        check(editor::formatLogLines({gamma.front().seq}).find("[error] Editor: console-test gamma") != std::string::npos,
              "console: copy format");

        // A second logger through the same sink, from several threads, past the ring size.
        auto sink = spdlog::default_logger()->sinks().back();
        auto quiet = std::make_shared<spdlog::logger>("quiet", sink);
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t)
            threads.emplace_back([quiet, t] {
                for (int i = 0; i < 1300; ++i) quiet->info("thread {} line {}", t, i);
            });
        for (std::thread& t : threads) t.join();
        size_t size;
        bool fromQuiet;
        {
            std::lock_guard lock(editor::capturedLogMutex());
            size = editor::capturedLog().size();
            fromQuiet = editor::capturedLog().back().logger == "quiet" && editor::capturedLog().back().source == "quiet";
        }
        const editor::LogCounts many = editor::logCounts();
        check(size == editor::kMaxLogLines && many.info + many.warn + many.error == static_cast<int>(editor::kMaxLogLines) && fromQuiet,
              "console: a ring of the last 5000 lines, filled from several threads");

        ed.prefs().consoleClearOnPlay = true;
        ed.play();
        f = {};
        f.search = "thread 3 line";
        const bool clearedOnPlay = editor::filterLog(f).empty();
        ed.stop();
        ed.prefs().consoleClearOnPlay = false;
        check(clearedOnPlay, "console: clear on play");
        check(ed.commands().find("window.console") && ed.commands().find("console.clear") && ed.commands().find("console.collapse") &&
                  ed.commands().find("console.clearOnPlay") && ed.commands().find("window.console")->chord == (ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_C),
              "console: commands are registered (Ctrl+Shift+C)");
        SD_WARN("console-test after");
        check(ed.runCommand("console.clear") && editor::logCounts().warn == 0, "console: clear by command id");
    }
    {
        // Particle widgets: key edits land in the reflected fields, a drag is one undo step,
        // the edit-mode preview simulates; the physics debug toggle.
        World& w = ed.world();
        const ComponentInfo* pe = components().find("ParticleEmitter");
        auto fieldF = [&](Entity e, const char* name) { return pe->findField(name)->as<float>(pe->get(w, e)); };
        auto fieldI = [&](Entity e, const char* name) { return pe->findField(name)->as<int>(pe->get(w, e)); };
        auto field2 = [&](Entity e, const char* name) { return pe->findField(name)->as<vec2>(pe->get(w, e)); };
        auto field4 = [&](Entity e, const char* name) { return pe->findField(name)->as<vec4>(pe->get(w, e)); };
        auto close = [](float a, float b) { return std::abs(a - b) < 1e-4f; };
        Entity fx = ed.createEntity("empty");
        Entity fx2 = ed.createEntity("empty");
        w.add<ParticleEmitter>(fx);
        w.add<ParticleEmitter>(fx2);
        const std::vector<Entity> both{fx, fx2};
        auto apply = [&](const ColorGradient& g, const std::string& key) {
            editor::editEmitters(ed, both, "Edit gradient", key, [&](ParticleEmitter& em) { em.colorOverLife = g; });
        };
        check(pe && pe->findField("Color 2 Time") && pe->findField("Size 3"), "particles: key fields are reflected");

        ColorGradient g = w.get<ParticleEmitter>(fx).colorOverLife; // white at 0, transparent at 1
        const int added = editor::gradientAddKey(g, 0.5f);
        ed.endUndoMerge();
        apply(g, "selftest/add");
        check(added == 1 && fieldI(fx, "Color Keys") == 3 && close(fieldF(fx, "Color 2 Time"), 0.5f) &&
                  close(field4(fx, "Color 2").a, 0.5f) && close(fieldF(fx, "Color 3 Time"), 1.0f) && fieldI(fx2, "Color Keys") == 3,
              "gradient: a key added at 50% lands in Color 2 / Color 2 Time (on every selected emitter)");
        // A drag: three frames of moves past the first key, then release.
        ed.endUndoMerge();
        const ColorGradient beforeDrag = g;
        int dragged = 0;
        for (float t : {0.3f, 0.1f, 0.0f}) {
            dragged = editor::gradientMoveKey(g, dragged, t);
            apply(g, "selftest/drag");
        }
        ed.endUndoMerge();
        g.colors[0] = vec4(1.0f, 0.0f, 0.0f, 1.0f);
        dragged = editor::gradientMoveKey(g, 0, 0.75f); // past the 0.5 key: the keys swap slots
        apply(g, "selftest/move");
        ed.endUndoMerge();
        check(dragged == 1 && close(fieldF(fx, "Color 1 Time"), 0.5f) && close(fieldF(fx, "Color 2 Time"), 0.75f) &&
                  close(field4(fx, "Color 2").r, 1.0f) && close(field4(fx, "Color 2").g, 0.0f),
              "gradient: moving a key past another re-sorts the Color N fields");
        ed.undo(); // the move
        ed.undo(); // the whole drag
        const ColorGradient& now = w.get<ParticleEmitter>(fx).colorOverLife;
        check(now.count == beforeDrag.count && close(now.times[0], beforeDrag.times[0]) && close(now.times[1], beforeDrag.times[1]) &&
                  close(w.get<ParticleEmitter>(fx2).colorOverLife.times[1], beforeDrag.times[1]),
              "gradient: a drag over several frames is one undo step");
        ed.undo(); // the add
        check(w.get<ParticleEmitter>(fx).colorOverLife.count == 2, "gradient: undo the added key");
        g = w.get<ParticleEmitter>(fx).colorOverLife;
        check(editor::gradientRemoveKey(g, 0) && g.count == 1 && !editor::gradientRemoveKey(g, 0), "gradient: remove a key; the last one stays");
        for (int i = 0; i < 3; ++i) editor::gradientAddKey(g, 0.2f * static_cast<float>(i + 1));
        check(g.count == ColorGradient::kMaxKeys && editor::gradientAddKey(g, 0.9f) == -1, "gradient: no more keys than slots");
        apply(g, "selftest/remove");
        ed.endUndoMerge();
        check(fieldI(fx, "Color Keys") == 4 && close(fieldF(fx, "Color 4 Time"), 1.0f) && close(fieldF(fx, "Color 1 Time"), 0.2f),
              "gradient: removed and added keys map to the fields");

        FloatCurve c = w.get<ParticleEmitter>(fx).sizeOverLife; // one key (0, 1)
        editor::curveAddKey(c, 1.0f, 0.0f);
        const int moved = editor::curveMoveKey(c, 0, {0.8f, 2.5f}); // still before the key at 1
        editor::editEmitters(ed, {fx}, "Edit curve", "selftest/curve", [&](ParticleEmitter& em) { em.sizeOverLife = c; });
        ed.endUndoMerge();
        check(moved == 0 && fieldI(fx, "Size Keys") == 2 && field2(fx, "Size 1") == vec2(0.8f, 2.5f) && field2(fx, "Size 2") == vec2(1.0f, 0.0f) &&
                  w.get<ParticleEmitter>(fx2).sizeOverLife.count == 1,
              "curve: key edits map to Size Keys / Size N (only the targets change)");
        editor::curveAddKey(c, 0.1f, 0.5f);
        check(c.count == 3 && c.keys[0] == vec2(0.1f, 0.5f) && editor::curveRemoveKey(c, 2) && c.count == 2 && c.keys[1] == vec2(0.8f, 2.5f),
              "curve: add sorts by time, remove shifts the rest down");

        // Edit-mode preview: only the selection simulates, and it changes nothing that is saved.
        ed.select(fx);
        const u64 serial = ed.changeSerial();
        check(ed.runCommand("particles.simulate") && ed.viewport().simulateParticles, "particles: simulate command starts the preview");
        for (int i = 0; i < 10; ++i) editor::updateParticleSimulation(ed, 0.05f);
        check(w.get<ParticleEmitter>(fx).particleCount() > 0 && w.get<ParticleEmitter>(fx2).particleCount() == 0 &&
                  ed.viewport().simulateTime > 0.4f && ed.changeSerial() == serial && editor::particleCount(w) > 0,
              "particles: edit-mode simulate advances the selected emitter only");
        ed.viewport().simulatePaused = true;
        const size_t paused = w.get<ParticleEmitter>(fx).particleCount();
        editor::updateParticleSimulation(ed, 0.05f);
        check(w.get<ParticleEmitter>(fx).particleCount() == paused, "particles: paused preview holds still");
        ed.select(fx2);
        ed.viewport().simulatePaused = false;
        editor::updateParticleSimulation(ed, 0.05f);
        check(w.get<ParticleEmitter>(fx).particleCount() == 0 && w.get<ParticleEmitter>(fx2).particleCount() > 0,
              "particles: the preview follows the selection");
        check(ed.runCommand("particles.simulate") && !ed.viewport().simulateParticles && editor::particleCount(w) == 0,
              "particles: stopping the preview clears the particles");

        // Physics debug draw: a preferences toggle, and edit-mode wireframes from the components.
        const bool debugBefore = ed.prefs().physicsDebug;
        check(ed.commands().find("view.physicsDebug") && !ed.commands().find("view.physicsDebug")->shortcut.empty() &&
                  ed.runCommand("view.physicsDebug") && ed.prefs().physicsDebug != debugBefore &&
                  ed.commands().find("view.physicsDebug")->checked(ed) == ed.prefs().physicsDebug,
              "physics debug: the command flips the setting");
        editor::EditorPrefs savedPrefs;
        check(savedPrefs.load(ed.prefsPath()) && savedPrefs.physicsDebug == ed.prefs().physicsDebug, "physics debug: saved in the preferences");
        ed.runCommand("view.physicsDebug");
        check(ed.prefs().physicsDebug == debugBefore, "physics debug: toggles back");
        w.add<RigidBody>(fx, RigidBody::fixed());
        w.add<CollisionShape>(fx, CollisionShape::box(vec3(0.5f)));
        w.add<PhysicsJoint>(fx2, PhysicsJoint::hinge(fx, vec3(0.0f), vec3(0, 1, 0)));
        std::vector<DebugLine> lines;
        editor::physicsShapeLines(w, lines);
        check(lines.size() >= 12 + 3, "physics debug: edit-mode wireframes for shapes and joints");
        ed.destroy(fx);
        ed.destroy(fx2);
        w.flushDestroyed();
    }
    {
        // --- Scripts: new script from the template, assignment, external editor, errors in the console ---
        namespace fs = std::filesystem;
        World& w = ed.world();
        editor::setExternalEditorDryRun(true);
        const std::string scriptDir = "selftest-scripts";
        fs::create_directories(ed.projectDir() + scriptDir);
        Entity holder = ed.createEntity("empty");
        Entity holder2 = ed.createEntity("empty");
        ed.recordUndo("Add Script");
        w.add<Script>(holder);
        w.add<Script>(holder2);
        const std::string rel = editor::createScript(ed, scriptDir, "self test mover");
        std::string text;
        {
            std::ifstream in(ed.assetAbsolute(rel));
            text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        const std::vector<std::string> fns = editor::scriptFunctions(text);
        check(rel == scriptDir + "/SelfTestMover.luau" && text.find("local SelfTestMover = {}") != std::string::npos &&
                  text.find("return SelfTestMover") != std::string::npos && fns.size() == 5 && fns.front() == "start",
              "scripts: a new script from the template (an identifier, five hook stubs)");
        check(editor::createScript(ed, scriptDir, "self test mover") == scriptDir + "/SelfTestMover1.luau", "scripts: new script names are made unique");
        check(editor::checkScript(ed, rel), "scripts: the template compiles and loads");
        ed.endUndoMerge();
        ed.recordUndo("Set Script");
        for (Entity e : {holder, holder2}) w.get<Script>(e).path = rel;
        ed.markDirty();
        check(w.get<Script>(holder).path == rel && w.get<Script>(holder2).path == rel, "scripts: assigned to every selected Script");
        ed.undo();
        check(w.get<Script>(holder).path.empty() && w.get<Script>(holder2).path.empty(), "scripts: assignment is one undo step");
        ed.redo();
        check(w.get<Script>(holder).path == rel, "scripts: redo the assignment");
        const std::string viaInspector = editor::newScriptFor(ed, {holder}, "Door Opener");
        check(!viaInspector.empty() && w.get<Script>(holder).path == viaInspector && fs::exists(ed.assetAbsolute(viaInspector)),
              "scripts: New Script... creates the file in scripts/ and assigns it");
        ed.undo();
        check(w.get<Script>(holder).path == rel, "scripts: undo New Script's assignment");
        fs::remove(ed.assetAbsolute(viaInspector));

        const std::string savedEditor = ed.prefs().externalEditor;
        ed.prefs().externalEditor = "code -g {file}:{line}";
        check(editor::openInExternalEditor(ed, rel, 7) &&
                  editor::lastExternalCommand() == "code -g \"" + fs::absolute(ed.assetAbsolute(rel)).make_preferred().string() + "\":7",
              "scripts: the external editor command gets the file and the line");
        ed.prefs().externalEditor.clear();
        check(editor::openInExternalEditor(ed, rel) && editor::lastExternalCommand().rfind("open file://", 0) == 0 &&
                  !editor::openInExternalEditor(ed, scriptDir + "/missing.luau"),
              "scripts: without a command the system opens the file; missing files are refused");
        ed.prefs().externalEditor = savedEditor;

        // A script with a compile error on line 3 and one that fails at run time on line 2.
        const std::string broken = scriptDir + "/Broken.luau", throws = scriptDir + "/Throws.luau";
        std::ofstream(ed.assetAbsolute(broken)) << "local Broken = {}\n\nlocal x = = 1\nreturn Broken\n";
        std::ofstream(ed.assetAbsolute(throws)) << "local Throws = {}\nlocal y = nil + 1\nreturn Throws\n";
        auto scriptLine = [&](const std::string& path, int line) {
            std::lock_guard lock(editor::capturedLogMutex());
            for (const editor::LogLine& l : editor::capturedLog())
                if (l.source == "Script" && l.scriptPath == path && l.scriptLine == line && l.level >= 4 && l.file == path + ":" + std::to_string(line))
                    return true;
            return false;
        };
        std::string error;
        check(!editor::checkScript(ed, broken, &error) && error.rfind(broken + ":3:", 0) == 0 && scriptLine(broken, 3),
              "scripts: a compile error reaches the console as Script, with its file and line");
        check(!editor::checkScript(ed, throws, &error) && scriptLine(throws, 2), "scripts: a run-time error reaches the console with its file and line");
        {
            editor::ConsoleFilter f;
            f.search = "Broken.luau:3";
            check(!editor::filterLog(f).empty(), "scripts: the console's search finds the script location");
        }
        // While playing: an error in start() of an entity's script.
        std::ofstream(ed.assetAbsolute(scriptDir + "/StartFails.luau")) << "local S = {}\nfunction S.start(self)\n    self.entity:nope()\nend\nreturn S\n";
        ed.recordUndo("Set Script");
        w.get<Script>(holder2).path = scriptDir + "/StartFails.luau";
        ed.play();
        ed.app().scene()->scriptFixedUpdate(1.0f / 60.0f);
        const bool failedInPlay = ed.app().scene()->scripts().failed(holder2);
        ed.stop();
        check(failedInPlay && scriptLine(scriptDir + "/StartFails.luau", 3), "scripts: a run-time error while playing is linked to its line");
        ed.undo();
        ed.destroy(holder);
        ed.destroy(holder2);
        w.flushDestroyed();
        fs::remove_all(ed.projectDir() + scriptDir);
        check(editor::Thumbnails::supports("a.material.json") && editor::assetKind("door.luau") == editor::AssetKind::Script &&
                  editor::assetKind("brick.material.json") == editor::AssetKind::Material,
              "assets: scripts and materials are their own kinds");
    }
    {
        // --- Animation preview: edit mode only, never saved, cleared on Play and when deselected ---
        World& w = ed.world();
        const vec3 at{4.0f, 0.0f, -2.0f};
        Entity fig = ed.placeModel("models/figure.glb", kNullEntity, &at);
        const Model* model = editor::animatedModel(ed, fig);
        check(model && model->animations.size() >= 3 && model->findAnimation("walk"), "animation: the figure's clips are listed");
        if (model) {
            const u64 serial = ed.changeSerial();
            const std::string before = ed.world().has<Animator>(fig) ? "?" : "none";
            ed.select(fig);
            check(editor::startAnimationPreview(ed, fig, "walk") && editor::animationPreview().active && editor::animationPreview().time == 0.0f,
                  "animation: preview starts at 0");
            for (int i = 0; i < 4; ++i) editor::updateAnimationPreview(ed, 0.05f);
            const float duration = editor::animationPreviewDuration(ed);
            check(duration > 0.3f && std::abs(editor::animationPreview().time - 0.2f) < 1e-3f, "animation: preview advances with the frame time");
            auto skin = [&] {
                editor::applyAnimationPreview(ed, true);
                std::vector<mat4> out;
                if (const Animator* a = w.tryGet<Animator>(fig)) out.assign(a->skinMatrices().begin(), a->skinMatrices().end());
                editor::applyAnimationPreview(ed, false);
                return out;
            };
            const std::vector<mat4> at02 = skin();
            check(!at02.empty() && !w.has<Animator>(fig), "animation: the pose is swapped in only for the draw");
            editor::setAnimationPreviewTime(ed, duration * 0.5f);
            const std::vector<mat4> mid = skin();
            check(std::abs(editor::animationPreview().time - duration * 0.5f) < 1e-4f && mid.size() == at02.size() && mid != at02,
                  "animation: scrubbing moves the pose");
            editor::pauseAnimationPreview(true);
            editor::updateAnimationPreview(ed, 0.1f);
            check(std::abs(editor::animationPreview().time - duration * 0.5f) < 1e-4f, "animation: a paused preview holds still");
            editor::setAnimationPreviewLoop(false);
            editor::pauseAnimationPreview(false);
            for (int i = 0; i < 40; ++i) editor::updateAnimationPreview(ed, 0.1f);
            check(!editor::animationPreview().playing && std::abs(editor::animationPreview().time - duration) < 1e-4f,
                  "animation: a one-shot preview stops on its last frame");
            editor::setAnimationPreviewLoop(true);
            std::vector<std::pair<vec3, vec3>> bones;
            editor::skeletonSegments(ed, bones);
            check(bones.size() == model->skeleton.joints.size(), "animation: bones of the selected skinned model");
            check(ed.changeSerial() == serial && before == "none", "animation: previewing changes nothing in the scene");

            // An Animator's saved clip stays as it was while another clip is previewed.
            ed.recordUndo("Add Animator");
            Animator& anim = w.add<Animator>(fig);
            anim.play("idle", 0.0f, true);
            check(editor::startAnimationPreview(ed, fig, "wave"), "animation: preview another clip than the Animator's");
            editor::applyAnimationPreview(ed, true);
            const std::string shown = w.get<Animator>(fig).clip();
            editor::applyAnimationPreview(ed, false);
            check(shown == "wave" && w.get<Animator>(fig).clip() == "idle", "animation: the Animator keeps its own clip");
            Json saved = Json::object();
            components().find<Animator>()->toJson(&w.get<Animator>(fig), saved, ed.serializeContext());
            check(saved["Clip"] == "idle", "animation: the saved clip is the Animator's, not the preview's");

            ed.play();
            check(!editor::animationPreview().active, "animation: Play clears the preview");
            ed.stop();
            editor::startAnimationPreview(ed, fig, "walk");
            ed.clearSelection();
            editor::updateAnimationPreview(ed, 0.05f);
            check(!editor::animationPreview().active, "animation: deselecting clears the preview");
            ed.undo(); // the Animator
        }
        ed.destroy(fig);
        w.flushDestroyed();
    }
    {
        // --- Material editor: grouped edits on every selected renderer, undo, texture maps, preview, assets ---
        namespace fs = std::filesystem;
        World& w = ed.world();
        Entity a = ed.createEntity("sphere");
        Entity b = ed.createEntity("cube");
        const float rough0 = w.get<MeshRenderer>(a).material.roughness;
        const std::vector<Entity> both{a, b};
        ed.endUndoMerge();
        for (float r : {0.5f, 0.3f, 0.15f}) editor::editMaterials(ed, both, "Edit Material.Roughness", "selftest/mat/rough", [&](Material& m) { m.roughness = r; });
        ed.endUndoMerge();
        check(w.get<MeshRenderer>(a).material.roughness == 0.15f && w.get<MeshRenderer>(b).material.roughness == 0.15f,
              "material: an edit applies to every selected renderer");
        ed.undo();
        check(w.get<MeshRenderer>(a).material.roughness == rough0 && w.get<MeshRenderer>(b).material.roughness != 0.15f,
              "material: a drag is one undo step");
        ed.redo();
        TextureRef bricks = ed.app().renderer().loadTexture("textures/bricks.png", true);
        editor::editMaterials(ed, {a}, "Set Albedo Map", {}, [&](Material& m) { m.albedo = bricks; });
        Json mrJson = Json::object();
        components().find<MeshRenderer>()->toJson(&w.get<MeshRenderer>(a), mrJson, ed.serializeContext());
        check(bricks && mrJson.value("Albedo Map", std::string()) == "textures/bricks.png" && mrJson.value("Normal Map", std::string("?")).empty(),
              "material: texture maps are saved by path");
        ed.undo();
        check(!w.get<MeshRenderer>(a).material.albedo, "material: undo removes the texture");
        ed.redo();
        check(w.get<MeshRenderer>(a).material.albedo && w.get<MeshRenderer>(a).material.albedo->path() == "textures/bricks.png",
              "material: redo loads it back from the snapshot");

        // Live preview: rendered, cached while nothing changes, throttled while values change.
        Material m = w.get<MeshRenderer>(a).material;
        const u64 renders = editor::materialPreviewRenders();
        Texture* first = editor::materialPreview(ed, "selftest", m);
        Texture* again = editor::materialPreview(ed, "selftest", m);
        m.color = vec4(0.2f, 0.6f, 1.0f, 1.0f);
        editor::materialPreview(ed, "selftest", m);
        const u64 throttled = editor::materialPreviewRenders();
        std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(editor::kPreviewInterval * 1000.0) + 20));
        editor::materialPreview(ed, "selftest", m);
        check(first && first == again && throttled == renders + 1 && editor::materialPreviewRenders() == renders + 2,
              "material: the preview renders once, then again after a change (throttled)");
        const Image sphere = ed.thumbnails().renderMaterial(m);
        size_t lit = 0;
        for (size_t i = 3; i < sphere.pixels.size(); i += 4) lit += sphere.pixels[i] > 128 ? 1 : 0;
        check(sphere.width == editor::Thumbnails::kSize && lit > sphere.pixels.size() / 4 / 4, "material: the preview sphere is drawn");

        // Material assets: save, thumbnail, apply (values are copied, one undo step).
        const std::string folder = "selftest-materials";
        const std::string asset = editor::createMaterialAsset(ed, folder, "Glossy Bricks", &w.get<MeshRenderer>(a).material);
        Material loaded;
        check(asset == folder + "/Glossy Bricks.material.json" && editor::loadMaterialAsset(ed, asset, loaded) && loaded.roughness == 0.15f &&
                  loaded.albedo == bricks,
              "material: save and load a material asset");
        check(ed.thumbnails().render(ed.assetAbsolute(asset)).width == editor::Thumbnails::kSize, "material: material assets have a thumbnail");
        check(editor::applyMaterialAsset(ed, {b}, asset) && w.get<MeshRenderer>(b).material.albedo == bricks, "material: apply an asset");
        ed.undo();
        check(!w.get<MeshRenderer>(b).material.albedo, "material: undo the applied asset");
        fs::remove_all(ed.projectDir() + folder);

        // Prefab overrides see texture maps like any field.
        const std::string prefab = ed.createPrefab(a, "selftest-materials/MatPrefab");
        editor::editMaterials(ed, {a}, "Set Normal Map", {}, [&](Material& mm) { mm.normalMap = ed.app().renderer().loadTexture("textures/bricks_normal.png", false); });
        bool marked = false;
        for (const PrefabOverride& o : ed.prefabOverrides(a)) marked = marked || (o.component == "MeshRenderer" && o.key == "Normal Map");
        PrefabOverride normal{"", "MeshRenderer", "Normal Map", ""};
        for (const PrefabOverride& o : ed.prefabOverrides(a))
            if (o.key == "Normal Map") normal = o;
        check(!prefab.empty() && marked && ed.revertPrefabOverride(a, normal) && !w.get<MeshRenderer>(a).material.normalMap,
              "material: a texture map is a prefab override and reverts");
        ed.discardChanges();
        fs::remove_all(ed.projectDir() + "selftest-materials");
        ed.destroy(a);
        ed.destroy(b);
        w.flushDestroyed();
    }
    // --- Play tools: Play from Here, game speed, Keep Changes ---
    {
        auto near = [](const vec3& a, const vec3& b) { return glm::length(a - b) < 1e-3f; };
        World& w = ed.world();
        const Entity relic = w.findByName("Relic"), keeper = w.findByName("Keeper"), player = w.findByName("Player");
        const vec3 relicPos = w.get<Transform>(relic).position, keeperPos = w.get<Transform>(keeper).position;
        const vec4 relicColor = w.get<MeshRenderer>(relic).material.color;
        const int stepsBefore = ed.historySize();
        ed.play();
        World& pw = ed.world();
        pw.get<Transform>(relic).position += vec3(1.0f, 2.0f, 3.0f);
        pw.get<MeshRenderer>(relic).material.color = vec4(0.1f, 0.9f, 0.2f, 1.0f);
        pw.get<Transform>(keeper).position.y += 4.0f; // not kept
        ed.select(relic);
        check(ed.runCommand("play.keepChanges") && ed.keepsChanges(relic) && !ed.keepsChanges(keeper), "keep changes: marks the selection");
        const vec3 keptPos = pw.get<Transform>(relic).position;
        pw.get<Transform>(relic).position.x += 0.5f; // values at Stop are what is kept
        ed.stop();
        World& ew = ed.world();
        check(near(ew.get<Transform>(relic).position, keptPos + vec3(0.5f, 0.0f, 0.0f)) &&
                  near(vec3(ew.get<MeshRenderer>(relic).material.color), vec3(0.1f, 0.9f, 0.2f)) && near(ew.get<Transform>(keeper).position, keeperPos),
              "keep changes: applied after Stop, only to the kept entity");
        check(ed.historySize() == stepsBefore + 1 && ed.historyLabel(ed.historyPosition()).find("Keep Play Mode Changes") != std::string::npos &&
                  ed.dirty() && ed.keptEntities().empty(),
              "keep changes: one undo step");
        ed.undo();
        check(near(ed.world().get<Transform>(relic).position, relicPos) && near(vec3(ed.world().get<MeshRenderer>(relic).material.color), vec3(relicColor)),
              "keep changes: undo restores the edit values");
        ed.redo();
        check(near(ed.world().get<Transform>(relic).position, keptPos + vec3(0.5f, 0.0f, 0.0f)), "keep changes: redo");
        ed.undo();

        // Game speed is applied while playing and kept between plays; the app runs at 1x in Edit mode.
        ed.setTimeScale(0.5f);
        ed.play();
        check(ed.app().timeScale() == 0.5f && ed.playFrame() == 0, "game speed: applied on Play; the frame counter starts at 0");
        check(ed.runCommand("play.faster") && ed.timeScale() == 1.0f && ed.app().timeScale() == 1.0f, "game speed: faster command");
        ed.setTimeScale(0.25f);
        ed.stop();
        check(ed.app().timeScale() == 1.0f && ed.timeScale() == 0.25f, "game speed: reset on Stop, remembered for the next Play");
        ed.setTimeScale(1.0f);

        // Play from Here: no PlayerStart -> only the camera; with one -> it goes under the view.
        editor::Editor::ViewportState& v = ed.viewport();
        const Camera savedView = v.camera;
        const float savedYaw = v.yaw, savedPitch = v.pitch;
        v.camera.position = {1.5f, 3.0f, 2.0f};
        v.yaw = 0.6f;
        v.pitch = -0.3f;
        v.camera.rotation = math::fromYawPitch(v.yaw, v.pitch);
        ed.playFromHere();
        check(ed.playing() && near(ed.app().scene()->camera.position, v.camera.position) &&
                  near(ed.world().get<Transform>(player).position, w.get<Transform>(player).position),
              "play from here: the game camera starts at the view (no PlayerStart)");
        ed.stop();
        const Entity start = ed.createEntity("empty");
        ed.world().get<Name>(start).value = "Player Start";
        ed.world().add<PlayerStart>(start);
        ed.world().get<Transform>(start).position = {0.0f, 0.0f, 6.0f};
        ed.playFromHere();
        {
            World& pw2 = ed.world();
            const vec3 at = vec3(pw2.worldMatrix(start)[3]);
            const vec3 feet = pw2.get<Transform>(player).position - vec3(0.0f, pw2.get<Transform>(player).scale.y * 0.5f, 0.0f);
            check(ed.playing() && std::abs(at.x - 1.5f) < 1e-3f && std::abs(at.z - 2.0f) < 1e-3f && at.y < 0.1f &&
                      std::abs(pw2.get<PlayerStart>(start).yaw - math::degrees(0.6f)) < 1e-2f && near(feet, at),
                  "play from here: the PlayerStart goes on the ground under the view, the game spawns the player there");
        }
        ed.stop();
        check(near(ed.world().get<Transform>(start).position, vec3(0.0f, 0.0f, 6.0f)), "play from here: the edit scene is unchanged");
        ed.undo(); // the PlayerStart entity
        ed.world().flushDestroyed();
        v.camera = savedView;
        v.yaw = savedYaw;
        v.pitch = savedPitch;
        check(ed.commands().find("play.fromHere") && ed.commands().find("play.fromHere")->chord == (ImGuiMod_Ctrl | ImGuiKey_F5),
              "play from here: Ctrl+F5");
    }

    // --- History: jump back several steps and forward again; the saved state is marked ---
    {
        check(ed.saveSceneAs(tmp), "history: save");
        const int saved = ed.historyPosition();
        check(ed.savedHistoryPosition() == saved, "history: the saved state is marked");
        const size_t n0 = count();
        Entity a = ed.createEntity("cube");
        ed.world().get<Name>(a).value = "History A";
        ed.createEntity("sphere");
        ed.createEntity("light");
        const int now = ed.historyPosition();
        check(now == saved + 3 && count() == n0 + 3 && ed.historyLabel(now) == "Create light" && ed.historyLabel(now - 2) == "Create cube",
              "history: labels per step");
        ed.jumpToHistory(saved);
        check(ed.historyPosition() == saved && count() == n0 && ed.historySize() == now && !ed.dirty(), "history: jump back three steps (clean again)");
        check(ed.historyLabel(saved + 3) == "Create light" && ed.historyLabel(saved + 1) == "Create cube", "history: redo steps keep their labels");
        ed.jumpToHistory(saved + 2);
        check(ed.historyPosition() == saved + 2 && count() == n0 + 2 && ed.dirty(), "history: jump forward two");
        ed.jumpToHistory(now);
        check(ed.historyPosition() == now && count() == n0 + 3 && ed.world().findByName("History A") != kNullEntity, "history: jump to the newest step");
        ed.jumpToHistory(saved + 1);
        ed.createEntity("plane"); // a new step drops the redo steps
        check(ed.historySize() == saved + 2 && ed.savedHistoryPosition() == saved, "history: a new step drops the redo steps");
        ed.jumpToHistory(saved);
        ed.createEntity("cube");
        ed.jumpToHistory(saved + 1);
        check(ed.savedHistoryPosition() == saved && ed.commands().find("window.history"), "history: window.history command");
        ed.jumpToHistory(saved);
        check(count() == n0, "history: back to the saved state");
    }

    // --- Project settings: press to bind, save / load round trip, applied to the app ---
    {
        namespace fs = std::filesystem;
        const std::string path = ed.projectPath();
        std::string original;
        const bool hadFile = fs::exists(path);
        if (hadFile) {
            std::ifstream f(path, std::ios::binary);
            original.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        ProjectSettings& p = ed.project();
        p.input.add("selftest_jump");
        editor::beginBindCapture(ed, "selftest_jump");
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.scancode = SDL_SCANCODE_SPACE;
        key.key.down = true;
        check(editor::bindCaptureActive() && ed.onEvent(key) && !editor::bindCaptureActive(), "project: press to bind takes the key");
        editor::beginBindCapture(ed, "selftest_jump");
        SDL_Event pad{};
        pad.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        pad.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
        pad.gbutton.down = true;
        ed.onEvent(pad);
        editor::beginBindCapture(ed, "selftest_jump");
        SDL_Event esc{};
        esc.type = SDL_EVENT_KEY_DOWN;
        esc.key.scancode = SDL_SCANCODE_ESCAPE;
        ed.onEvent(esc);
        const InputAction* jump = p.input.find("selftest_jump");
        check(jump && jump->bindings.size() == 2 && jump->bindings[0] == InputBinding::key(SDL_SCANCODE_SPACE) &&
                  jump->bindings[1] == InputBinding::gamepad(SDL_GAMEPAD_BUTTON_SOUTH) && !editor::bindCaptureActive(),
              "project: key and gamepad bindings; Esc cancels");
        p.gravity = {0.0f, -3.5f, 0.0f};
        p.setLayersCollide(4, 1, false);
        ed.projectChanged();
        Input& in = ed.app().input();
        in.beginFrame();
        in.onKey(SDL_SCANCODE_SPACE, true);
        check(ed.app().inputMap().pressed("selftest_jump", in) && std::abs(ed.app().scene()->physics().gravity().y + 3.5f) < 1e-4f,
              "project: applied to the app (input map, gravity)");
        in.onKey(SDL_SCANCODE_SPACE, false);
        in.beginFrame();
        check(ed.projectDirty() && ed.saveProject() && !ed.projectDirty(), "project: saved");
        ProjectSettings loaded;
        check(loaded.load(path) && loaded == ed.project() && !loaded.layersCollide(1, 4), "project: save / load round trip");
        ed.play();
        check(std::abs(ed.app().scene()->physics().gravity().y + 3.5f) < 1e-4f, "project: the play scene gets the project's gravity");
        ed.stop();
        check(ed.commands().find("window.projectSettings") && ed.commands().find("build.dialog"), "project: commands");
        // Put the file back as it was.
        if (hadFile) {
            std::ofstream f(path, std::ios::binary | std::ios::trunc);
            f << original;
        } else {
            fs::remove(path);
        }
        ed.reloadProject();
        check(!ed.project().input.find("selftest_jump") && std::abs(ed.app().scene()->physics().gravity().y + 9.81f) < 1e-3f,
              "project: reloaded from disk");
    }
    // --- Audio: mixer faders, mute / solo, sound preview, silent Edit mode, waveforms ---
    {
        Audio& audio = ed.app().audio();
        check(audio.available(), "audio: a (dummy) device for the self-test");
        const float music = audio.busVolume(Bus::Music);
        editor::setMixerVolume(ed, Bus::Music, editor::dbToVolume(-6.0f));
        check(std::abs(audio.busVolume(Bus::Music) - 0.501f) < 0.005f, "mixer: the fader sets the bus volume (-6 dB)");
        editor::setMixerVolume(ed, Bus::Music, editor::dbToVolume(-80.0f));
        check(audio.busVolume(Bus::Music) == 0.0f, "mixer: the fader's bottom is silence");
        audio.setBusVolume(Bus::Music, music);
        editor::setMixerMute(ed, Bus::Sfx, true);
        check(audio.busMuted(Bus::Sfx) && editor::mixerMute(Bus::Sfx) && !audio.busMuted(Bus::Music), "mixer: mute");
        editor::setMixerMute(ed, Bus::Sfx, false);
        check(!audio.busMuted(Bus::Sfx), "mixer: unmute");
        editor::setMixerSolo(ed, Bus::Music, true);
        check(audio.busMuted(Bus::Sfx) && audio.busMuted(Bus::Voice) && !audio.busMuted(Bus::Music) && !audio.busMuted(Bus::Master),
              "mixer: solo mutes the other buses");
        editor::setMixerSolo(ed, Bus::Music, false);
        check(!audio.busMuted(Bus::Sfx) && !audio.busMuted(Bus::Voice), "mixer: solo off");
        check(ed.commands().find("window.audioMixer") && ed.commands().find("audio.stopPreview"), "mixer: commands");

        check(editor::startSoundPreview(ed, "sounds/blip.wav") && editor::soundPreviewPlaying(ed, "sounds/blip.wav") &&
                  !editor::soundPreviewPlaying(ed, "sounds/drone_loop.wav"),
              "sound preview: starts");
        check(editor::startSoundPreview(ed, "sounds/drone_loop.wav", 0.5f, 1.0f, Bus::Ambience, true) &&
                  editor::soundPreviewPlaying(ed, "sounds/drone_loop.wav") && !editor::soundPreviewPlaying(ed, "sounds/blip.wav") &&
                  audio.stats().voices >= 1,
              "sound preview: a new preview replaces the old one");
        editor::stopSoundPreview(ed);
        check(!editor::soundPreviewPlaying(ed), "sound preview: stops");
        check(!editor::startSoundPreview(ed, "sounds/no_such_sound.wav") && !editor::soundPreviewPlaying(ed), "sound preview: a missing file plays nothing");

        // Edit mode stays silent: an auto-playing source doesn't start until Play.
        Entity speaker = ed.createEntity("empty");
        AudioSource src;
        src.sound = "sounds/drone_loop.wav";
        src.loop = true;
        ed.world().add<AudioSource>(speaker, src);
        editor::updateAudioTools(ed);
        updateAudio(audio, ed.world(), ed.app().scene()->camera, nullptr, 0.016f);
        check(ed.world().get<AudioSource>(speaker).voice() == kNoVoice, "audio: Edit mode doesn't auto-play AudioSources");
        ed.undo();
        check(!ed.world().valid(speaker), "audio: undo the speaker");

        SoundRef blip = editor::editorSound(ed, "sounds/blip.wav");
        bool drawn = false;
        if (blip) {
            const Image img = editor::soundWaveformImage(*blip, 64, 32, vec4(1.0f));
            for (size_t i = 3; i < img.pixels.size(); i += 4) drawn = drawn || img.pixels[i] > 200;
            check(img.width == 64 && img.height == 32 && drawn, "sound thumbnails: a waveform image");
        } else {
            check(false, "sound thumbnails: a waveform image");
        }
        check(editor::Thumbnails::supports("blip.wav") && editor::Thumbnails::supports("theme.ogg") &&
                  !editor::Thumbnails::supports("theme.mp3"),
              "sound thumbnails: WAV and Ogg Vorbis files get one (the formats Audio reads), MP3 doesn't");
    }

    // --- Terrain: create, strokes as single undo steps, paint, foliage, the sidecar file ---
    {
        const int historyStart = ed.historyPosition();
        const Entity created = editor::createTerrain(ed);
        check(ed.world().valid(created) && ed.world().has<Terrain>(created) && !ed.world().get<Terrain>(created).path.empty() &&
                  ed.historyPosition() == historyStart + 1,
              "terrain: Create Terrain adds a terrain with a sidecar path as one undo step");
        const vec3 mid = terrain::origin(ed.world(), created) + vec3(64.0f, 0.0f, 64.0f);
        auto terrainEntity = [&] { return terrain::findAt(ed.world(), mid.x, mid.z); };
        auto heightAt = [&] { return terrain::height(ed.world(), mid.x, mid.z, -1000.0f); };
        auto layerAt = [&] {
            const Entity t = terrainEntity();
            if (t == kNullEntity) return -1;
            const vec3 o = terrain::origin(ed.world(), t);
            return ed.world().get<Terrain>(t).ensureData().dominantLayer(mid.x - o.x, mid.z - o.z);
        };
        auto stroke = [&](editor::TerrainBrushMode mode, int dabs) {
            editor::terrainTool().mode = mode;
            if (!editor::beginTerrainStroke(ed, terrainEntity())) return false;
            for (int i = 0; i < dabs; ++i) editor::terrainStrokeDab(ed, mid + vec3(static_cast<float>(i) * 0.1f, 0.0f, 0.0f), 1.0f / 60.0f);
            editor::endTerrainStroke(ed);
            return true;
        };
        editor::TerrainToolState& tool = editor::terrainTool();
        tool.radius = 10.0f;
        tool.strength = 1.0f;
        tool.falloff = 0.5f;
        const float h0 = heightAt();
        int position = ed.historyPosition();
        const bool raised = stroke(editor::TerrainBrushMode::Raise, 40);
        const float h1 = heightAt();
        check(raised && h1 > h0 + 3.0f && ed.historyPosition() == position + 1 && ed.dirty(), "terrain: a raise stroke of 40 dabs is one undo step");
        ed.undo();
        check(std::abs(heightAt() - h0) < 0.01f, "terrain: undo restores the heights under the stroke");
        ed.redo();
        check(std::abs(heightAt() - h1) < 0.01f, "terrain: redo applies the stroke again");

        tool.layer = 1;
        position = ed.historyPosition();
        stroke(editor::TerrainBrushMode::Paint, 40);
        check(layerAt() == 1 && ed.historyPosition() == position + 1, "terrain: a paint stroke paints the layer");
        stroke(editor::TerrainBrushMode::Smooth, 20);
        const float h2 = heightAt();
        check(h2 < h1 && ed.historyPosition() == position + 2, "terrain: a smooth stroke rounds the hill off");
        ed.undo();
        ed.undo();
        check(std::abs(heightAt() - h1) < 0.01f && layerAt() == 0, "terrain: two undos step back through smooth and paint");
        ed.redo();
        ed.redo();
        check(std::abs(heightAt() - h2) < 0.01f && layerAt() == 1, "terrain: two redos bring both back");

        // Flatten to a picked height; a stroke that misses the terrain leaves no step.
        tool.flattenPicked = true;
        tool.flattenHeight = 2.0f;
        stroke(editor::TerrainBrushMode::Flatten, 60);
        const vec3 origin = terrain::origin(ed.world(), terrainEntity());
        check(std::abs(heightAt() - (origin.y + 2.0f)) < 0.05f, "terrain: flatten reaches the picked height");
        tool.flattenPicked = false;
        position = ed.historyPosition();
        tool.mode = editor::TerrainBrushMode::Raise;
        editor::beginTerrainStroke(ed, terrainEntity());
        editor::terrainStrokeDab(ed, mid + vec3(5000.0f, 0.0f, 0.0f), 1.0f / 60.0f);
        editor::endTerrainStroke(ed);
        check(ed.historyPosition() == position, "terrain: a stroke beside the terrain is no undo step");

        // Foliage: a layer, a placing stroke, undo.
        {
            ed.recordUndo("Add Foliage Layer");
            FoliageLayer bushes;
            bushes.name = "Bushes";
            bushes.mesh = "builtin:bush";
            bushes.density = 0.5f;
            bushes.slope = {0.0f, 90.0f};
            ed.world().get<Terrain>(terrainEntity()).foliage.push_back(bushes);
            ed.markDirty();
        }
        tool.foliageLayer = 0;
        stroke(editor::TerrainBrushMode::PlaceFoliage, 1);
        auto foliageCount = [&] {
            const Entity t = terrainEntity();
            return t == kNullEntity ? size_t{0} : ed.world().get<Terrain>(t).ensureData().foliageCount();
        };
        const size_t placed = foliageCount();
        check(placed > 20, "terrain: the foliage brush places instances");
        ed.undo();
        check(foliageCount() == 0, "terrain: undo removes them");
        ed.redo();
        check(foliageCount() == placed, "terrain: redo places the same ones");
        stroke(editor::TerrainBrushMode::EraseFoliage, 1);
        check(foliageCount() < placed, "terrain: the erase brush removes foliage");

        // Whole-terrain edits are steps too.
        const float beforeGenerate = heightAt();
        position = ed.historyPosition();
        editor::editTerrain(ed, terrainEntity(), "Generate Terrain", [](Terrain&, TerrainData& data) { terrain::generateFbm(data, {.seed = 3}); });
        check(ed.historyPosition() == position + 1 && std::abs(heightAt() - beforeGenerate) > 0.01f, "terrain: generate replaces the heights as one step");
        ed.undo();
        check(std::abs(heightAt() - beforeGenerate) < 0.01f, "terrain: undo of generate");
        check(!editor::importTerrainHeightmap(ed, terrainEntity(), "/no/such/heightmap.png") && ed.historyPosition() == position,
              "terrain: a heightmap that cannot be read changes nothing");

        // Undo past the terrain's creation and come back: the sculpted terrain returns.
        const int end = ed.historyPosition();
        const float sculpted = heightAt();
        ed.jumpToHistory(historyStart);
        check(terrainEntity() == kNullEntity, "terrain: undo to before Create Terrain removes it");
        ed.jumpToHistory(end);
        check(terrainEntity() != kNullEntity && std::abs(heightAt() - sculpted) < 0.01f && layerAt() == 1,
              "terrain: redo to the end brings the sculpted, painted terrain back");

        // The sidecar file: written on demand (and with the scene), read back the same.
        const std::string file = assets::path(ed.world().get<Terrain>(terrainEntity()).path);
        const bool saved = editor::saveTerrains(ed, ed.world());
        TerrainData fromDisk;
        const bool loaded = fromDisk.load(file);
        check(saved && loaded && fromDisk.serialize() == ed.world().get<Terrain>(terrainEntity()).ensureData().serialize(),
              "terrain: saving writes the sidecar file");
        std::error_code ec;
        std::filesystem::remove(file, ec);
        std::filesystem::remove(std::filesystem::path(file).parent_path(), ec); // only if it is empty

        // The tool takes the viewport's clicks while it is on, and Play turns it off.
        editor::setTerrainToolActive(ed, true);
        check(editor::terrainTool().active && editor::terrainTool().panelOpen, "terrain: the tool turns on and opens its panel");
        editor::setTerrainToolActive(ed, false);
        check(ed.runCommand("terrain.brush.smooth") && editor::terrainTool().active && editor::terrainTool().mode == editor::TerrainBrushMode::Smooth,
              "terrain: brush commands select the brush");
        editor::setTerrainToolActive(ed, false);
        ed.jumpToHistory(historyStart); // leave the scene as it was for the checks below
        check(terrainEntity() == kNullEntity, "terrain: cleaned up");
    }

    // --- Liquids: create commands, undo, the initial fill and the wave preview in Edit mode ---
    {
        World& w = ed.world();
        FluidSystem& fluids = ed.app().scene()->fluids();
        const int historyStart = ed.historyPosition();
        auto first = [&](auto&& view) {
            for (auto e : view)
                if (!w.pendingDestroy(e)) return e;
            return Entity{kNullEntity};
        };
        check(ed.runCommand("entity.create.fluid"), "fluid: the create command runs");
        const Entity fluid = first(w.view<Fluid>());
        check(fluid != kNullEntity && ed.selected() == fluid && ed.historyPosition() == historyStart + 1, "fluid: Create Fluid is one undo step and selects it");
        fluids.sync();
        const size_t filled = fluids.particleCount(fluid);
        check(filled > 500 && filled < 2000, "fluid: Edit mode shows the initial fill (a cubic metre of water)");
        const float clock = fluids.time();
        const vec3 before = fluids.solver(fluid) ? fluids.solver(fluid)->positions()[0] : vec3(0.0f);
        editor::updateFluidPreview(ed, 0.5f);
        check(std::abs(fluids.time() - clock - 0.5f) < 1e-4f && fluids.solver(fluid) && fluids.solver(fluid)->positions()[0] == before,
              "fluid: the Edit mode preview moves the waves on, not the liquid");
        w.get<Fluid>(fluid).fillSize = vec3(0.5f);
        fluids.sync();
        check(fluids.particleCount(fluid) < filled / 4, "fluid: an edited fill box is filled again");
        check(ed.runCommand("entity.create.fluidEmitter"), "fluid: the emitter command runs");
        const Entity emitter = first(w.view<FluidEmitter>());
        check(emitter != kNullEntity && w.get<FluidEmitter>(emitter).fluid == fluid, "fluid: a new emitter feeds the selected Fluid");
        check(ed.runCommand("entity.create.water") && first(w.view<WaterVolume>()) != kNullEntity && ed.runCommand("entity.create.fluidDrain") &&
                  first(w.view<FluidDrain>()) != kNullEntity,
              "fluid: water volume and drain commands");
        ed.jumpToHistory(historyStart);
        fluids.sync();
        check(first(w.view<Fluid>()) == kNullEntity && first(w.view<WaterVolume>()) == kNullEntity && fluids.totalParticles() == 0,
              "fluid: undo to before removes them and their particles");
    }

    // --- Navigation: background bake, polygons, a path around a wall, Play gets the navmesh ---
    {
        World& w = ed.world();
        editor::updateNavigationTools(ed, 0.016f); // takes note of the open scene
        // A 12 x 12 m floor far from the example, split by a wall with a gap at its east end.
        Entity floor = ed.createEntity("plane");
        w.get<Transform>(floor).position = {100.0f, 0.0f, 0.0f};
        w.get<Transform>(floor).scale = {12.0f, 1.0f, 12.0f};
        Entity wall = ed.createEntity("cube");
        w.get<Transform>(wall).position = {98.5f, 1.0f, 0.0f};
        w.get<Transform>(wall).scale = {9.0f, 2.0f, 0.4f};
        NavMeshSettings& set = editor::navBakeSettings();
        set = NavMeshSettings{};
        set.includeAllMeshes = true;
        set.tileSize = 32;
        const bool started = editor::startNavBake(ed);
        check(started && editor::navBaking(ed) && editor::navBakeProgress(ed) < 1.0f, "navmesh: the bake starts in the background");
        int frames = 0;
        while (editor::navBaking(ed) && frames < 10000) {
            editor::updateNavigationTools(ed, 0.016f); // what each editor frame does
            ++frames;
        }
        Navigation& nav = editor::editorNavigation(ed);
        SD_INFO("self-test: navmesh baked over {} frames: {} polygons", frames, nav.polygonCount());
        check(!editor::navBaking(ed) && nav.hasNavMesh() && nav.polygonCount() > 0 && frames >= 1, "navmesh: the bake produces polygons");
        std::vector<vec3> tris;
        nav.debugTriangles(tris);
        check(!tris.empty(), "navmesh: triangles for the viewport");
        editor::setNavTestPoint(ed, 0, {98.0f, 0.0f, 3.0f});
        editor::setNavTestPoint(ed, 1, {98.0f, 0.0f, -3.0f});
        std::vector<vec3> path;
        const bool found = editor::navTestPath(ed, path);
        float east = -1e9f;
        for (const vec3& c : path) east = std::max(east, c.x);
        check(found && path.size() >= 3 && east > 103.0f, "navmesh: the test path goes around the wall through the gap");
        vec3 hit;
        check(editor::raycastNavMesh(ed, Ray{{101.0f, 5.0f, 3.0f}, {0.0f, -1.0f, 0.0f}}, hit) && std::abs(hit.y) < 0.3f,
              "navmesh: clicks hit the navmesh surface");
        check(!editor::navMeshFile(ed).empty() && std::filesystem::exists(editor::navMeshFile(ed)), "navmesh: saved next to the scene");
        ed.play();
        check(ed.app().scene()->navigation().hasNavMesh() && !ed.app().scene()->navigation().findPath({98.0f, 0.0f, 3.0f}, {98.0f, 0.0f, -3.0f}).empty(),
              "navmesh: Play gets the baked navmesh");
        ed.stop();
        editor::clearNavMesh(ed);
        check(!nav.hasNavMesh() && !std::filesystem::exists(Navigation::pathForScene(ed.scenePath())), "navmesh: Clear removes it and its file");
        editor::clearNavTestPath();
        check(ed.commands().find("nav.bake") && ed.commands().find("window.navigation") && ed.commands().find("nav.testPath"), "navmesh: commands");
        ed.undo();
        ed.undo();
    }

    // --- Vertex snapping and grid placement ---
    {
        World& w = ed.world();
        Entity a = ed.createEntity("cube");
        Entity b = ed.createEntity("cube");
        const vec3 pa{50.0f, 0.5f, 50.0f}, pb{53.0f, 0.7f, 51.0f};
        w.get<Transform>(a).position = pa;
        w.get<Transform>(b).position = pb;
        ed.select(a);
        // a's corner (+x, +y, +z) onto b's corner (-x, +y, -z).
        const vec3 expected = (pb + vec3(-0.5f, 0.5f, -0.5f)) - (pa + vec3(0.5f, 0.5f, 0.5f)); // (2, 0.2, 0)
        const std::optional<vec3> off = editor::snapSelectionVertex(ed, pa + vec3(0.6f, 0.6f, 0.6f), pb + vec3(-0.6f, 0.6f, -0.6f));
        check(off && glm::length(*off - expected) < 1e-4f && glm::length(w.get<Transform>(a).position - (pa + expected)) < 1e-4f &&
                  w.get<Transform>(b).position == pb,
              "vertex snap: moves the selection by the vertex offset");
        ed.undo();
        check(glm::length(w.get<Transform>(a).position - pa) < 1e-5f, "vertex snap: undo");
        check(editor::snapVertices(ed, a).size() == 8, "vertex snap: a cube has 8 distinct vertices");

        editor::Editor::ViewportState& v = ed.viewport();
        const bool perAxis = v.snapPerAxis;
        const vec3 axis = v.snapAxis;
        v.snapPerAxis = true;
        v.snapAxis = {0.5f, 0.25f, 1.0f};
        w.get<Transform>(a).position = {1.26f, 0.6f, -2.74f};
        const int moved = editor::snapSelectionToGrid(ed);
        check(moved == 1 && glm::length(w.get<Transform>(a).position - vec3(1.5f, 0.5f, -3.0f)) < 1e-5f, "snap to grid: per-axis increments");
        check(ed.historyLabel(ed.historyPosition()) == "Snap to Grid", "snap to grid: one undo step");
        ed.undo();
        check(glm::length(w.get<Transform>(a).position - vec3(1.26f, 0.6f, -2.74f)) < 1e-5f, "snap to grid: undo");
        check(ed.runCommand("edit.snapToGrid") && glm::length(w.get<Transform>(a).position - vec3(1.5f, 0.5f, -3.0f)) < 1e-5f,
              "snap to grid: the edit.snapToGrid command");
        check(editor::snapSelectionToGrid(ed) == 0, "snap to grid: nothing to do when already on the grid");
        v.snapPerAxis = perAxis;
        v.snapAxis = axis;
        ed.destroy(a);
        ed.destroy(b);
    }

    // --- Scene tabs: two scenes, per-tab selection / undo / camera / dirty, the close prompt, reopen ---
    {
        namespace fs = std::filesystem;
        const std::string dir = (fs::temp_directory_path() / "sd_editor_tabs").generic_string() + "/";
        fs::remove_all(dir);
        fs::create_directories(dir);
        const std::string pathA = dir + "tab_a.scene.json", pathB = dir + "tab_b.scene.json";
        const int startTabs = ed.tabCount(), home = ed.activeTab();
        const std::string homePath = ed.scenePath();
        const bool homeDirty = ed.dirty();
        auto has = [&](const char* name) { return ed.world().findByName(name) != kNullEntity; };

        ed.newSceneTab();
        check(ed.tabCount() == startTabs + 1 && ed.activeTab() == startTabs && ed.scenePath().empty() && !ed.canUndo(),
              "tabs: a new scene opens in a new tab");
        Entity cubeA = ed.createEntity("cube");
        ed.world().get<Name>(cubeA).value = "Tab A Cube";
        check(ed.saveSceneAs(pathA) && ed.sceneTabs()[static_cast<size_t>(ed.activeTab())].title == "tab_a", "tabs: save the first scene");
        ed.newSceneTab();
        Entity sphereB = ed.createEntity("sphere");
        ed.world().get<Name>(sphereB).value = "Tab B Sphere";
        const vec3 sphereAt = ed.world().get<Transform>(sphereB).position;
        check(ed.saveSceneAs(pathB) && ed.tabCount() == startTabs + 2, "tabs: a second scene in a second tab");
        const int tabA = ed.findTab(pathA), tabB = ed.findTab(pathB);
        check(tabA == startTabs && tabB == startTabs + 1 && ed.findTab("no/such.scene.json") < 0, "tabs: find a tab by path");

        // Tab B: a move (one undo step), a camera, a selection; unsaved.
        ed.recordUndo("Move Sphere");
        ed.world().get<Transform>(sphereB).position = {5.0f, 0.5f, 0.0f};
        ed.markDirty();
        ed.select(sphereB);
        ed.viewport().camera.position = {11.0f, 12.0f, 13.0f};
        check(ed.dirty() && ed.sceneTabs()[static_cast<size_t>(tabB)].dirty, "tabs: the edited tab is dirty");

        check(ed.switchTab(tabA) && has("Tab A Cube") && !has("Tab B Sphere") && !ed.dirty() &&
                  ed.isSelectedValid() && ed.entityLabel(ed.selected()) == "Tab A Cube" && ed.historyLabel(ed.historyPosition()) == "Create cube",
              "tabs: switching shows the other scene with its own selection, history and dirty state");
        check(glm::length(ed.viewport().camera.position - vec3(11.0f, 12.0f, 13.0f)) > 0.1f, "tabs: each tab keeps its own camera");
        ed.undo();
        check(!has("Tab A Cube") && ed.dirty() && ed.sceneTabs()[static_cast<size_t>(tabB)].dirty, "tabs: undo in one tab");
        check(ed.switchTab(tabB) && has("Tab B Sphere") && ed.historyLabel(ed.historyPosition()) == "Move Sphere" &&
                  glm::length(ed.world().get<Transform>(ed.world().findByName("Tab B Sphere")).position - vec3(5.0f, 0.5f, 0.0f)) < 1e-4f &&
                  glm::length(ed.viewport().camera.position - vec3(11.0f, 12.0f, 13.0f)) < 1e-4f && ed.isSelectedValid() &&
                  ed.entityLabel(ed.selected()) == "Tab B Sphere",
              "tabs: switching back restores the scene, selection, camera and history");
        ed.undo();
        check(glm::length(ed.world().get<Transform>(ed.world().findByName("Tab B Sphere")).position - sphereAt) < 1e-4f && !ed.dirty(),
              "tabs: undo in the other tab is its own");
        ed.redo();
        check(ed.switchTab(tabA) && !has("Tab A Cube") && ed.canRedo(), "tabs: the first tab's undo stayed undone");
        ed.redo();
        check(has("Tab A Cube") && !ed.dirty(), "tabs: redo there brings it back (and it matches the file again)");

        check(ed.openScene(pathB) && ed.activeTab() == tabB && ed.tabCount() == startTabs + 2, "tabs: opening an open scene switches to its tab");
        ed.play();
        check(ed.playing() && has("Tab B Sphere") && !has("Tab A Cube"), "tabs: Play plays the active tab");
        check(!ed.switchTab(tabA) && ed.activeTab() == tabB, "tabs: no switching while playing");
        ed.stop();

        // Closing a tab with unsaved changes asks first.
        check(ed.dirty() && !ed.closeTab(tabB) && ed.closeTabPending() && ed.tabCount() == startTabs + 2, "tabs: close asks about unsaved changes");
        ed.resolveCloseTab(editor::Editor::CloseChoice::Cancel);
        check(!ed.closeTabPending() && ed.tabCount() == startTabs + 2 && ed.activeTab() == tabB, "tabs: Cancel keeps the tab");
        ed.closeTab(tabB);
        ed.resolveCloseTab(editor::Editor::CloseChoice::Discard);
        check(ed.tabCount() == startTabs + 1 && ed.findTab(pathB) < 0 && ed.activeTab() == tabA && has("Tab A Cube"),
              "tabs: Discard closes it; the neighbour becomes active");
        check(ed.canReopenClosedTab() && ed.reopenClosedTab() && ed.scenePath() == pathB && !ed.dirty() &&
                  glm::length(ed.world().get<Transform>(ed.world().findByName("Tab B Sphere")).position - sphereAt) < 1e-4f,
              "tabs: reopen the closed tab (Ctrl+Shift+T) from the file");
        check(ed.runCommand("scene.prevTab") && ed.findTab(pathA) == ed.activeTab() && ed.runCommand("scene.nextTab") &&
                  ed.findTab(pathB) == ed.activeTab(),
              "tabs: next / previous tab commands");

        // Save from the prompt.
        ed.switchTab(ed.findTab(pathA));
        Entity extra = ed.createEntity("empty");
        ed.world().get<Name>(extra).value = "Saved On Close";
        ed.closeTab(ed.activeTab());
        ed.resolveCloseTab(editor::Editor::CloseChoice::Save);
        check(ed.findTab(pathA) < 0 && fileHas(pathA, "Saved On Close") && ed.tabCount() == startTabs + 1, "tabs: Save writes the scene, then closes");

        // Order and preferences.
        check(ed.openScene(pathA) && ed.tabCount() == startTabs + 2, "tabs: open again");
        const int a = ed.findTab(pathA), b = ed.findTab(pathB);
        ed.moveTab(a, b);
        check(ed.findTab(pathA) == b && ed.findTab(pathB) == a && ed.scenePath() == pathA, "tabs: reorder keeps the active scene");
        editor::EditorPrefs saved;
        check(saved.load(ed.prefsPath()) && std::find(saved.openScenes.begin(), saved.openScenes.end(), pathA) != saved.openScenes.end() &&
                  std::find(saved.openScenes.begin(), saved.openScenes.end(), pathB) != saved.openScenes.end() &&
                  saved.openScenes[static_cast<size_t>(saved.activeScene)] == pathA,
              "tabs: the open tabs are saved in the preferences");
        check(ed.commands().find("file.closeScene") && ed.commands().find("file.reopenClosed"), "tabs: commands");

        while (ed.tabCount() > startTabs) ed.closeTab(ed.tabCount() - 1, true);
        ed.switchTab(home);
        check(ed.activeTab() == home && ed.scenePath() == homePath && ed.dirty() == homeDirty, "tabs: back to the first tab as it was");
        fs::remove_all(dir);
    }

    // --- Tags and layers, hierarchy search and filters ---
    {
        World& w = ed.world();
        const Entity player = w.findByName("Player"), keeper = w.findByName("Keeper");
        const int before = ed.historyPosition();
        check(ed.tagOf(player).empty() && ed.layerOf(player) == 0 && ed.layerName(1) == "Wall", "tags: none by default; layer names from the project");
        ed.setTag({player}, "Player");
        check(ed.tagOf(player) == "Player" && ed.historyLabel(ed.historyPosition()) == "Set Tag Player" && ed.dirty(), "tags: set a tag (one undo step)");
        ed.setTag({keeper}, "Enemy");
        ed.setLayer({player, keeper}, 2);
        check(ed.layerOf(player) == 2 && ed.layerOf(keeper) == 2 && ed.historyPosition() == before + 3, "layers: one step for several entities");
        ed.undo();
        check(ed.layerOf(player) == 0 && ed.layerOf(keeper) == 0 && ed.tagOf(keeper) == "Enemy", "layers: undo");
        ed.redo();
        check(ed.layerOf(keeper) == 2 && w.findAllByTag("Enemy") == std::vector<Entity>{keeper}, "layers: redo; findAllByTag");

        // Saved with the scene and read back.
        const std::string file = (std::filesystem::temp_directory_path() / "sd_editor_tags.scene.json").generic_string();
        check(static_cast<bool>(saveSceneFile(file, w, ed.settings(), ed.serializeContext())), "tags: save");
        World loaded;
        check(static_cast<bool>(loadSceneFile(file, loaded, nullptr, ed.serializeContext())) && loaded.findAllByTag("Enemy").size() == 1 &&
                  loaded.get<EntityLayer>(loaded.findByName("Keeper")).index == 2 &&
                  loaded.get<EntityTag>(loaded.findByName("Player")).value == "Player",
              "tags: save / load round trip");
        std::filesystem::remove(file);

        auto names = [&](const std::string& q) {
            std::vector<std::string> out;
            for (Entity e : ed.searchEntities(q)) out.push_back(ed.entityLabel(e));
            return out;
        };
        size_t pillars = 0, lights = 0;
        for (auto [e, n] : w.view<Name>().each())
            if (n.value == "Pillar" && !w.pendingDestroy(e)) ++pillars;
        for (auto [e, l] : w.view<PointLightComponent>().each()) {
            (void)l;
            if (!w.pendingDestroy(e)) ++lights;
        }
        check(pillars == 4 && names("pillar").size() == 5 && names("PILLAR t:MeshRenderer").size() == 4, "search: by name (any case), with a type");
        check(names("t:PointLight").size() == lights && lights > 0, "search: t:Component");
        check(names("tag:enemy") == std::vector<std::string>{"Keeper"} && names("tag:Player") == std::vector<std::string>{"Player"},
              "search: tag:");
        check(names("layer:Interactable").size() == 2 && names("layer:2").size() == 2 && names("layer:interactable keep") == std::vector<std::string>{"Keeper"},
              "search: layer: by name or number, with a name word");
        check(names("").empty() && names("zzz-no-such").empty(), "search: an empty query or no match finds nothing");
        const std::vector<Entity> order = ed.hierarchyOrder();
        const std::vector<Entity> found = ed.searchEntities("pillar");
        check(std::is_sorted(found.begin(), found.end(),
                             [&](Entity x, Entity y) {
                                 return std::find(order.begin(), order.end(), x) < std::find(order.begin(), order.end(), y);
                             }),
              "search: matches in hierarchy order");
        ed.hierarchySearch() = "tag:enemy layer:interactable";
        check(ed.selectSearchMatches() == 1 && ed.selection() == std::vector<Entity>{keeper}, "search: select all matches");
        ed.hierarchySearch() = "t:PointLight";
        check(ed.runCommand("hierarchy.selectMatches") && ed.selection().size() == lights, "search: the select-matches command");
        ed.hierarchySearch().clear();
        check(!ed.runCommand("hierarchy.selectMatches") && ed.commands().find("edit.findEntity"), "search: nothing to select without a search");
        check(editor::searchHighlight(editor::parseEntitySearch("lar t:Mesh"), "Pillar") == std::vector<int>{3, 4, 5},
              "search: highlight the matched letters");
        ed.jumpToHistory(before);
        check(ed.tagOf(player).empty() && ed.layerOf(keeper) == 0 && ed.historyPosition() == before, "tags: undo everything");
        ed.clearSelection();
    }

    // UI Editor: documents, widgets, layout edits with undo, anchors, save / load, preview.
    {
        namespace fs = std::filesystem;
        const std::string dir = (fs::temp_directory_path() / "sd-ui-selftest").generic_string();
        std::error_code ec;
        fs::remove_all(dir, ec);
        const std::string path = editor::createUiDocument(ed, dir, "Menu");
        check(!path.empty() && fs::exists(path) && path.ends_with("Menu.ui.json"), "ui: create a document");
        check(editor::createUiDocument(ed, dir, "Menu").ends_with("Menu 2.ui.json"), "ui: new documents get unique names");
        check(editor::openUiDocument(ed, path) && editor::uiDocumentCount() >= 1 && editor::uiDocRoot(), "ui: open the document");
        editor::uiSetScreenSize({1920.0f, 1080.0f});
        UiNode* root = editor::uiDocRoot();
        const size_t rootKids = root ? root->children().size() : 0;
        UiNode* panel = editor::uiAddWidget(ed, "column", root);
        UiNode* button = editor::uiAddWidget(ed, "button", root);
        UiNode* label = editor::uiAddWidget(ed, "label", root);
        UiNode* slider = editor::uiAddWidget(ed, "slider", panel);
        check(panel && button && label && slider && root->children().size() == rootKids + 3 && slider->parent() == panel &&
                  !slider->layout.absolute && button->layout.absolute,
              "ui: add widgets (absolute in the root, in the flow of a column)");
        check(button && button->id() == "Button2" && editor::uiAddWidget(ed, "button", root)->id() == "Button3",
              "ui: added widgets get unique names");
        editor::uiUndo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        button = root->find("Button2");
        check(button && !root->find("Button3"), "ui: undo add");
        // Reparent: the label goes into the column (flow) at the front, then back; undo restores it.
        panel = root->find("Column");
        label = root->find("Label");
        check(editor::uiReparent(ed, label, panel, 0) && label->parent() == panel && panel->children().front().get() == label,
              "ui: reparent into a container at an index");
        check(!editor::uiReparent(ed, panel, label), "ui: reparent refuses a cycle");
        editor::uiUndo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        label = root->find("Label");
        check(label && label->parent() == root, "ui: undo reparent");
        // Move / resize the button; a drag (same merge key) is one undo step.
        button = root->find("Button2");
        editor::uiLayoutNow();
        const UiRect r0 = editor::uiNodeRect(button);
        editor::uiSetRect(ed, button, {r0.pos + vec2(10.0f, 0.0f), r0.size}, "drag");
        editor::uiSetRect(ed, button, {r0.pos + vec2(40.0f, 30.0f), r0.size}, "drag");
        editor::uiEndMerge();
        editor::uiLayoutNow();
        UiRect r1 = editor::uiNodeRect(button);
        check(glm::length(r1.pos - (r0.pos + vec2(40.0f, 30.0f))) < 0.6f && glm::length(r1.size - r0.size) < 0.01f, "ui: move");
        editor::uiSetRect(ed, button, {r1.pos, r1.size + vec2(60.0f, 20.0f)}, "resize");
        editor::uiEndMerge();
        editor::uiLayoutNow();
        check(glm::length(editor::uiNodeRect(button).size - (r0.size + vec2(60.0f, 20.0f))) < 0.6f, "ui: resize");
        editor::uiUndo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        button = root->find("Button2");
        editor::uiLayoutNow();
        check(glm::length(editor::uiNodeRect(button).size - r0.size) < 0.6f, "ui: undo resize");
        editor::uiUndo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        button = root->find("Button2");
        editor::uiLayoutNow();
        check(glm::length(editor::uiNodeRect(button).pos - r0.pos) < 0.6f, "ui: a merged drag undoes in one step");
        editor::uiRedo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        button = root->find("Button2");
        editor::uiLayoutNow();
        check(glm::length(editor::uiNodeRect(button).pos - r1.pos) < 0.6f && editor::uiCanUndo(), "ui: redo move");
        // Anchor preset: bottom-right keeping the position, then centre moving to the anchor.
        r1 = editor::uiNodeRect(button);
        editor::uiApplyAnchorPreset(ed, button, 2, 2, true);
        editor::uiLayoutNow();
        check(button->layout.anchor == vec2(1.0f) && button->layout.pivot == vec2(1.0f) &&
                  glm::length(editor::uiNodeRect(button).pos - r1.pos) < 1.5f, // offsets are whole pixels
              "ui: anchor preset keeps the node in place");
        editor::uiApplyAnchorPreset(ed, button, 3, 1, false);
        editor::uiLayoutNow();
        check(button->layout.width.unit == UiUnit::Fill && std::fabs(editor::uiNodeRect(button).size.x - root->rect().size.x) < 1.0f &&
                  std::fabs(editor::uiNodeRect(button).center().y - root->rect().center().y) < 1.0f,
              "ui: stretch / centre preset");
        editor::uiUndo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        button = root->find("Button2");
        check(button->layout.anchor == vec2(1.0f), "ui: undo anchor preset");
        // Duplicate and delete.
        editor::uiSelect(button);
        const std::vector<UiNode*> dup = editor::uiDuplicateSelection(ed);
        check(dup.size() == 1 && dup[0]->id() != "Button2" && root->find(dup[0]->id()), "ui: duplicate");
        const std::string dupName = dup.empty() ? std::string() : dup[0]->id();
        editor::uiDeleteSelection(ed);
        check(!root->find(dupName), "ui: delete");
        editor::uiUndo(ed);
        root = editor::uiDocRoot(); // undo rebuilds the tree
        check(root->find(dupName), "ui: undo delete");
        // Save, close, reopen: the same document.
        root->find("Button2")->setText("Resume");
        editor::uiChanged();
        check(editor::uiDocumentDirty(editor::activeUiDocument()), "ui: edits mark the document unsaved");
        const std::string before = ui::saveDocument(*root, *editor::uiDocInfo()).dump();
        check(editor::saveUiDocument(ed) && !editor::uiDocumentDirty(editor::activeUiDocument()), "ui: save");
        check(editor::closeUiDocument(ed, editor::activeUiDocument()), "ui: close a saved document without asking");
        check(editor::openUiDocument(ed, path) && editor::uiDocRoot() &&
                  ui::saveDocument(*editor::uiDocRoot(), *editor::uiDocInfo()).dump() == before &&
                  editor::uiDocRoot()->find("Button2")->text() == "Resume",
              "ui: save / load round trip");
        {
            UiContext game;
            ui::DocumentInfo info;
            std::string error;
            UiNode* loaded = ui::loadDocumentFile(path, game.root(), {}, &info, &error);
            check(loaded && loaded->find("Slider") && loaded->find("Column") && info.reference == vec2(1920.0f, 1080.0f),
                  "ui: a game loads the saved document");
        }
        // Preview: a click on the button fires; leaving the preview restores the document.
        root = editor::uiDocRoot();
        editor::uiSetPreview(ed, true);
        editor::uiLayoutNow();
        const vec2 c = editor::uiNodeRect(root->find("Button2")).center();
        editor::uiPreviewPointer(c, false);
        editor::uiPreviewPointer(c, true);
        editor::uiPreviewPointer(c, false);
        check(editor::uiPreview() && editor::uiPreviewClicks() == 1 && editor::uiPreviewLog().find("Clicked") != std::string::npos,
              "ui: preview button click fires");
        UiNode* s = editor::uiDocRoot()->find("Slider");
        editor::uiLayoutNow();
        const UiRect sr = editor::uiNodeRect(s);
        editor::uiPreviewPointer(sr.pos + vec2(sr.size.x * 0.9f, sr.size.y * 0.5f), false);
        editor::uiPreviewPointer(sr.pos + vec2(sr.size.x * 0.9f, sr.size.y * 0.5f), true);
        editor::uiPreviewPointer(sr.pos + vec2(sr.size.x * 0.9f, sr.size.y * 0.5f), false);
        check(s->value() > 0.6f, "ui: preview drags a slider");
        editor::uiSetPreview(ed, false);
        check(!editor::uiPreview() && editor::uiDocRoot()->find("Slider")->value() < 0.6f &&
                  !editor::uiDocumentDirty(editor::activeUiDocument()),
              "ui: leaving the preview restores the document");
        const Image thumb = editor::renderUiThumbnail(ed, path, 128);
        check(thumb.width == 128 && thumb.height == 72 && !thumb.pixels.empty(), "ui: thumbnail");
        while (editor::uiDocumentCount() > 0) editor::closeUiDocument(ed, 0, true);
        fs::remove_all(dir, ec);
    }


    // --- Lighting (LightingTools.cpp): presets, light handles ---
    {
        Environment& env = ed.environment();
        const Environment before = env;
        editor::applyLightingPreset(ed, editor::LightingPreset::Night);
        check(!env.sky && env.sunIntensity < 0.5f && env.fog && env.post.exposure > 0.5f, "lighting: Night preset sets sky, moon, fog and exposure");
        editor::applyLightingPreset(ed, editor::LightingPreset::Dusk);
        float az = 0.0f, el = 0.0f;
        editor::sunAnglesFromDirection(env.sunDirection, az, el);
        check(env.sky && std::abs(el - 7.0f) < 0.5f && std::abs(az - 255.0f) < 0.5f && env.sunColor.b < env.sunColor.r,
              "lighting: Dusk preset puts a low, warm sun");
        ed.undo();
        check(!ed.environment().sky && ed.environment().sunIntensity < 0.5f, "lighting: undo a preset brings the previous one back");
        ed.undo();
        const Environment& restored = ed.environment();
        check(restored.sky == before.sky && restored.sunIntensity == before.sunIntensity && restored.sunDirection == before.sunDirection &&
                  restored.fog == before.fog && restored.post.exposure == before.post.exposure,
              "lighting: undo restores the environment");
        editor::LightingPreset parsed{};
        check(editor::lightingPresetFromName("overcast", parsed) && parsed == editor::LightingPreset::Overcast &&
                  ed.commands().find("lighting.preset.interior") && ed.commands().find("window.lighting"),
              "lighting: preset names and commands");

        // Radius handle: drag it out 2 m, one undo step puts it back.
        World& w = ed.world();
        Entity light = ed.createEntity("light");
        const float r0 = w.get<PointLightComponent>(light).radius;
        const Camera& cam = ed.viewport().camera;
        vec3 handle;
        const bool has = editor::lightHandlePosition(ed, light, editor::LightHandle::Radius, cam, handle);
        const vec3 lightPos = vec3(w.worldMatrix(light)[3]);
        check(has && std::abs(glm::length(handle - lightPos) - r0) < 1e-3f, "lighting: radius handle sits on the range sphere");
        auto rayTo = [&](const vec3& p) { return Ray{cam.position, glm::normalize(p - cam.position)}; };
        const bool began = editor::beginLightHandleDrag(ed, light, editor::LightHandle::Radius, cam);
        editor::updateLightHandleDrag(ed, rayTo(lightPos + cam.right() * (r0 + 1.0f)));
        editor::updateLightHandleDrag(ed, rayTo(lightPos + cam.right() * (r0 + 2.0f)));
        editor::endLightHandleDrag(ed);
        const float dragged = w.get<PointLightComponent>(light).radius;
        check(began && std::abs(dragged - (r0 + 2.0f)) < 0.02f && !editor::lightHandleDragging(), "lighting: dragging the radius handle edits PointLight radius");
        ed.undo();
        check(ed.world().valid(light) && std::abs(ed.world().get<PointLightComponent>(light).radius - r0) < 1e-4f,
              "lighting: one undo step reverts the whole handle drag");
        // Spot angle handle.
        {
            World& w2 = ed.world();
            w2.get<PointLightComponent>(light).spotAngle = 40.0f;
            const vec3 dir = -vec3(w2.worldMatrix(light)[2]);
            vec3 tip;
            editor::lightHandlePosition(ed, light, editor::LightHandle::SpotAngle, cam, tip);
            const vec3 side = glm::normalize((tip - lightPos) - dir * glm::dot(tip - lightPos, dir));
            editor::beginLightHandleDrag(ed, light, editor::LightHandle::SpotAngle, cam);
            // 60 degrees: 30 off the axis.
            editor::updateLightHandleDrag(ed, rayTo(lightPos + dir * 3.0f + side * (3.0f * std::tan(math::radians(30.0f)))));
            editor::endLightHandleDrag(ed);
            check(std::abs(w2.get<PointLightComponent>(light).spotAngle - 60.0f) < 1.0f, "lighting: dragging the cone handle sets the spot angle");
        }
        // Solo / all lights.
        editor::soloLight(ed, light);
        int on = 0, total = 0;
        for (auto [e, l] : ed.world().view<PointLightComponent>().each()) {
            ++total;
            on += l.enabled ? 1 : 0;
            (void)e;
        }
        check(total > 1 && on == 1 && ed.world().get<PointLightComponent>(light).enabled, "lighting: solo leaves one light on");
        ed.undo();
        int onAfter = 0;
        for (auto [e, l] : ed.world().view<PointLightComponent>().each()) {
            onAfter += l.enabled ? 1 : 0;
            (void)e;
        }
        check(onAfter > 1, "lighting: undo solo");
        ed.undo(); // the cone drag
        ed.undo(); // the light's creation
        check(!ed.world().valid(light) || ed.world().pendingDestroy(light), "lighting: undo create light");
        check(std::abs(color::fromKelvin(6500.0f).g - 1.0f) < 0.05f && color::fromKelvin(2000.0f).b < 0.4f, "lighting: Kelvin colours");
    }

    std::remove(tmp.c_str());
    // The rest needs frames to pass (a step, a build's output): runSelfTestFrames.
    runSelfTestFrames(ed);
}

// Checks that run over frames, then exit.
void runSelfTestFrames(editor::Editor& ed) {
    auto check = [](bool ok, const char* what) {
        if (!ok) ++g_selfTestFailures;
        if (ok) SD_INFO("self-test ok: {}", what);
        else SD_ERROR("self-test FAILED: {}", what);
    };
    struct State {
        int phase = 0;
        u64 frame = 0;
        u64 stepFrame = 0;
        u64 startedAt = 0;
        double startCallMs = 0.0;
        std::chrono::steady_clock::time_point cancelAt{};
        u32 probeKey = 0, volumeKey = 0, turnedKey = 0;
        std::string dir;
        std::shared_ptr<const BakedLighting> baked;
    };
    auto st = std::make_shared<State>();
    ed.setFrameHook([st, check](editor::Editor& ed) {
        ++st->frame;
        switch (st->phase) {
        case 0: // pause and step
            ed.play();
            ed.pause(true);
            st->stepFrame = ed.playFrame();
            ed.step();
            st->phase = 1;
            return true;
        case 1:
            check(ed.mode() == editor::Mode::Paused && ed.playFrame() == st->stepFrame + 1, "pause / step: Step advances exactly one frame");
            st->phase = 2;
            return true;
        case 2: {
            check(ed.playFrame() == st->stepFrame + 1, "pause / step: nothing runs while paused");
            ed.stop();
            st->startedAt = st->frame;
            st->phase = 60;
            return true;
        }
        case 60: {
            // The first frames where nothing moves can take a second on a software renderer that
            // compiles shaders as it goes (lavapipe): have that done before frames are counted.
            if (st->frame - st->startedAt < 6) return true;
            ed.showBuildDialog(true);
            const auto t0 = std::chrono::steady_clock::now();
            const bool started = editor::startBuildCommand(
                ed, {{"cmake", "-E", "echo", "selftest-build-line"}, {"cmake", "-E", "sleep", "1"}, {"cmake", "--version"}}, "Self-test command");
            st->startCallMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            check(started && editor::buildRunner().running(), "build: a command starts in the background");
            st->startedAt = st->frame;
            st->phase = 3;
            return true;
        }
        case 3: {
            if (editor::buildRunner().running() && st->frame - st->startedAt < 2000) return true;
            editor::updateBuild(ed);
            const auto& log = editor::buildLog();
            bool echo = false, version = false;
            for (const std::string& l : log) {
                echo = echo || l == "selftest-build-line";
                version = version || l.rfind("cmake version", 0) == 0;
            }
            bool inConsole = false;
            {
                std::lock_guard lock(editor::capturedLogMutex());
                for (const editor::LogLine& l : editor::capturedLog()) inConsole = inConsole || (l.source == "Build" && l.text == "selftest-build-line");
            }
            check(editor::buildRunner().state() == editor::BuildRunner::State::Succeeded && echo && version,
                  "build: the commands' output streams into the dialog");
            check(inConsole, "build: output lines reach the Console with source \"Build\"");
            SD_INFO("self-test: build start call {:.1f} ms, {} frames while it ran", st->startCallMs, st->frame - st->startedAt);
            check(st->startCallMs < 250.0 && st->frame - st->startedAt >= 3,
                  "build: the UI keeps running while the command does (no blocking)");
            editor::startBuildCommand(ed, {{"cmake", "-E", "sleep", "20"}}, "Self-test cancel");
            st->cancelAt = std::chrono::steady_clock::now();
            st->phase = 4;
            return true;
        }
        case 4:
            editor::buildRunner().cancel();
            st->phase = 5;
            return true;
        case 5:
            if (editor::buildRunner().running() && std::chrono::steady_clock::now() - st->cancelAt < std::chrono::seconds(15)) return true;
            check(editor::buildRunner().state() == editor::BuildRunner::State::Cancelled &&
                      std::chrono::steady_clock::now() - st->cancelAt < std::chrono::seconds(10),
                  "build: Cancel stops the process");
            check(!editor::buildTargets(editor::buildConfig().buildDir).empty(), "build: lists the build folder's targets");
            // Profiler: the panel records while it is open.
            editor::panels().profiler = true;
            editor::setProfilerPaused(false);
            ProfileRecorder::global().clear();
            st->startedAt = st->frame;
            st->phase = 6;
            return true;
        case 6: {
            if (st->frame - st->startedAt < 8) return true;
            const ProfileRecorder& rec = ProfileRecorder::global();
            const ProfileRecorder::Frame* f = rec.latest();
            auto findZone = [](const ProfileRecorder::Frame* fr, const char* name) -> const ProfileRecorder::Zone* {
                if (fr)
                    for (const ProfileRecorder::Zone& z : fr->zones)
                        if (std::strcmp(z.name, name) == 0) return &z;
                return nullptr;
            };
            const ProfileRecorder::Zone* ui = findZone(f, "Editor UI");
            const ProfileRecorder::Zone* hier = findZone(f, "Hierarchy panel");
            check(rec.enabled() && rec.frameCount() >= 5 && f && f->ms > 0.0f, "profiler: records frames while open");
            check(ui && hier && findZone(f, "Scene render") && hier->depth > ui->depth && f->zones[static_cast<size_t>(hier->parent)].name == ui->name,
                  "profiler: named scopes, nested (Hierarchy panel inside Editor UI)");
            {
                // GPU pass timings (fence-timed while the panel is open) reach the recorded frames.
                const ProfileRecorder::Frame* timed = nullptr;
                for (size_t i = 0; i < rec.frameCount(); ++i)
                    if (rec.frame(i).gpuMs >= 0.0f) timed = &rec.frame(i);
                bool lighting = false, ui = false;
                if (timed)
                    for (const GpuPassTime& g : timed->gpuPasses) {
                        lighting = lighting || std::strcmp(g.name, "Lighting") == 0;
                        ui = ui || std::strcmp(g.name, "UI + present") == 0;
                    }
                const GpuFrameTiming& gft = ed.app().renderer().gpuFrameTiming();
                check(ed.app().renderer().gpuTiming() && timed && timed->gpuMs > 0.0f && lighting && ui && gft.frame != 0 && gft.passes.size() >= 10,
                      "profiler: GPU time per render pass attached to the recorded frames");
            }
            editor::setProfilerPaused(true);
            st->stepFrame = rec.latest()->index;
            st->startedAt = st->frame;
            st->phase = 7;
            return true;
        }
        case 7: {
            if (st->frame - st->startedAt < 3) return true;
            const ProfileRecorder& rec = ProfileRecorder::global();
            check(!rec.enabled() && rec.latest()->index == st->stepFrame, "profiler: pause keeps the frames as they are");
            editor::setProfilerPaused(false);
            editor::selectProfilerFrame(0); // clicking a frame: inspect it, recording pauses
            st->phase = 9;
            return true;
        }
        case 9:
            check(editor::profilerPaused() && !ProfileRecorder::global().enabled(), "profiler: selecting a frame pauses recording");
            ed.play();
            editor::setProfilerPaused(false);
            st->startedAt = st->frame;
            st->phase = 8;
            return true;
        case 8: {
            if (st->frame - st->startedAt < 8) return true;
            bool fixed = false;
            const ProfileRecorder& rec = ProfileRecorder::global();
            for (size_t i = 0; i < rec.frameCount(); ++i)
                for (const ProfileRecorder::Zone& z : rec.frame(i).zones) fixed = fixed || std::strcmp(z.name, "Fixed steps") == 0;
            check(ed.playing() && fixed && rec.latest()->index > st->stepFrame, "profiler: records in play mode (fixed steps)");
            ed.stop();
            editor::panels().profiler = false;
            editor::drawProfiler(ed); // closed: recording stops
            check(!rec.enabled() && ed.commands().find("window.profiler"), "profiler: closing the panel stops recording");
            st->phase = 20;
            return true;
        }
        // --- Lighting bake (LightingTools.cpp): a room with a reflection probe and a light probe volume ---
        case 20: {
            namespace fs = std::filesystem;
            ed.newSceneTab();
            World& w = ed.world();
            Environment& env = ed.environment();
            env.sky = false;
            env.sun = false;
            env.clearColor = {0.02f, 0.02f, 0.03f};
            auto box = [&](const char* name, vec3 pos, vec3 scale, vec4 color) {
                Transform t;
                t.position = pos;
                t.scale = scale;
                Entity e = w.create(t, name);
                w.add<MeshRenderer>(e, ed.meshes().get("cube"), Material{.color = color});
                return e;
            };
            box("Floor", {0, -0.25f, 0}, {8, 0.5f, 8}, {0.6f, 0.6f, 0.6f, 1});
            box("Red Wall", {-4, 2, 0}, {0.5f, 4, 8}, {0.9f, 0.1f, 0.1f, 1});
            box("Green Wall", {4, 2, 0}, {0.5f, 4, 8}, {0.1f, 0.9f, 0.1f, 1});
            Transform lt;
            lt.position = {0, 3, 0};
            Entity lamp = w.create(lt, "Lamp");
            w.add<PointLightComponent>(lamp, PointLightComponent{vec3(1.0f), 6.0f, 12.0f});
            // A reflection probe turned 30 degrees, and two light probe volumes: one axis-aligned
            // over the left half, one turned 45 degrees over the right half (overlapping in the middle).
            Transform pt;
            pt.position = {0, 1.5f, 0};
            pt.rotation = glm::angleAxis(math::radians(30.0f), math::kUp);
            Entity probe = w.create(pt, "Probe");
            w.add<ReflectionProbe>(probe, ReflectionProbe{.size = {8, 4, 8}});
            Transform vt;
            vt.position = {-1.5f, 1.5f, 0};
            Entity volume = w.create(vt, "Volume");
            w.add<LightProbeVolume>(volume, LightProbeVolume{.size = {4, 3, 7}, .countX = 2, .countY = 2, .countZ = 2});
            vt.position = {1.5f, 1.5f, 0};
            vt.rotation = glm::angleAxis(math::radians(45.0f), math::kUp);
            Entity turned = w.create(vt, "Turned Volume");
            w.add<LightProbeVolume>(turned, LightProbeVolume{.size = {4, 3, 4}, .countX = 2, .countY = 2, .countZ = 2});
            st->probeKey = static_cast<u32>(entt::to_integral(probe));
            st->volumeKey = static_cast<u32>(entt::to_integral(volume));
            st->turnedKey = static_cast<u32>(entt::to_integral(turned));
            {
                // Face handles of the turned probe sit on its turned faces, and dragging one
                // resizes the box along the probe's own axis.
                const Camera cam = ed.viewport().camera;
                vec3 h;
                const vec3 axisX = pt.rotation * vec3(1, 0, 0);
                const bool has = editor::lightHandlePosition(ed, probe, editor::LightHandle::BoxPX, cam, h);
                check(has && glm::length(h - (pt.position + axisX * 4.0f)) < 1e-3f, "lighting: a turned probe's face handle sits on its turned face");
                const bool began = editor::beginLightHandleDrag(ed, probe, editor::LightHandle::BoxPX, cam);
                const vec3 target = pt.position + axisX * 5.0f;
                const vec3 from = target + vec3(0.0f, 6.0f, 0.0f) + glm::cross(axisX, math::kUp) * 3.0f;
                editor::updateLightHandleDrag(ed, Ray{from, glm::normalize(target - from)});
                editor::endLightHandleDrag(ed);
                check(began && std::abs(w.get<ReflectionProbe>(probe).size.x - 10.0f) < 0.05f && std::abs(w.get<ReflectionProbe>(probe).size.z - 8.0f) < 1e-4f,
                      "lighting: dragging a turned probe's face resizes it along its own axis");
                ed.undo();
                check(std::abs(ed.world().get<ReflectionProbe>(probe).size.x - 8.0f) < 1e-4f, "lighting: undo the turned probe's resize");
            }
            st->dir = (fs::temp_directory_path() / "sd_lighting_selftest").string();
            std::error_code ec;
            fs::remove_all(st->dir, ec);
            fs::create_directories(st->dir, ec);
            check(ed.saveSceneAs(st->dir + "/room.scene"), "lighting bake: save the test scene");
            editor::lightingBakeSettings().probeResolution = 64;
            editor::lightingBakeSettings().volumeProbeResolution = 16;
            check(editor::startLightingBake(ed) && editor::lightingBaking(), "lighting bake: starts");
            st->startedAt = st->frame;
            st->phase = 21;
            return true;
        }
        case 21: {
            namespace fs = std::filesystem;
            if (st->frame - st->startedAt == 3) {
                const float p = editor::lightingBakeProgress();
                check(p > 0.0f && p < 1.0f, "lighting bake: progress moves while the editor keeps running");
            }
            if (editor::lightingBaking() && st->frame - st->startedAt < 600) return true;
            const std::string file = editor::bakedLightingFile(ed);
            std::error_code ec;
            std::shared_ptr<const BakedLighting> baked = editor::editorBakedLighting(ed);
            check(!editor::lightingBaking() && editor::lightingBakeCaptures() == 17, "lighting bake: one capture per probe (1 + 2 x 2x2x2)");
            check(!file.empty() && fs::exists(file, ec) && fs::file_size(file, ec) > 1000 && !fs::exists(file + ".tmp", ec),
                  "lighting bake: writes <scene>.lighting next to the scene (no temporary file left)");
            const BakedReflectionProbe* p = baked ? baked->findProbe(st->probeKey) : nullptr;
            const BakedLightVolume* va = baked ? baked->findVolume(st->volumeKey) : nullptr;
            const BakedLightVolume* vb = baked ? baked->findVolume(st->turnedKey) : nullptr;
            check(p && p->size == 64 && p->valid() && baked->volumes.size() == 2 && va && vb && va->probes.size() == 8 && vb->probes.size() == 8,
                  "lighting bake: probe and both volumes' data");
            if (vb) {
                const vec3 corner = vb->probePosition(1, 0, 0) - vb->box.center; // local (+2, -1.5, -2) turned 45 degrees
                const vec3 expect = glm::angleAxis(math::radians(45.0f), math::kUp) * vec3(2.0f, -1.5f, -2.0f);
                check(glm::length(corner - expect) < 1e-3f, "lighting bake: a turned volume's grid turns with it");
            }
            if (p && va && vb) {
                // The red wall is at -X, the green one at +X: the probe's irradiance sees them.
                const vec3 left = sh::irradiance(p->irradiance, {-1, 0, 0}), right = sh::irradiance(p->irradiance, {1, 0, 0});
                check(left.r > left.g && right.g > right.r, "lighting bake: captured irradiance sees the coloured walls");
                float weight = 0.0f;
                const vec3 up = sh::irradiance(baked->sampleVolumes(vec3(0, 2, 0), 0.5f, &weight), {0, 1, 0});
                check(up.r + up.g + up.b > 0.0f && weight > 1.0f, "lighting bake: the light probe volumes hold light (and overlap in the middle)");
                const vec3 west = sh::irradiance(va->sample(vec3(-3, 1.5f, 0)), {-1, 0, 0});
                check(west.r > west.g, "lighting bake: the left volume sees the red wall");
            }
            st->baked = baked;
            check(editor::startLightingBake(ed), "lighting bake: a second bake starts");
            st->phase = 22;
            return true;
        }
        case 22: {
            namespace fs = std::filesystem;
            std::error_code ec;
            const auto before = fs::last_write_time(editor::bakedLightingFile(ed), ec);
            editor::cancelLightingBake(ed);
            check(!editor::lightingBaking() && editor::editorBakedLighting(ed) == st->baked && !ed.app().renderer().probeCapturePending(),
                  "lighting bake: Cancel stops it and keeps the previous bake");
            check(fs::last_write_time(editor::bakedLightingFile(ed), ec) == before, "lighting bake: Cancel leaves the file alone");
            // Bake Selected: only the probe; both volumes stay as they were.
            ed.select(static_cast<Entity>(st->probeKey));
            const editor::LightingBakeEstimate est = editor::lightingBakeEstimate(ed, true);
            check(est.captures == 1 && est.seconds > 0.0 && est.measured, "lighting bake: estimate for the selection (1 capture, measured)");
            check(editor::lightingBakeEstimate(ed, false).captures == 17, "lighting bake: estimate for everything");
            check(editor::startLightingBakeSelected(ed) && editor::lightingBaking(), "lighting bake: Bake Selected starts");
            // A capture that answers someone else's request (id 999999) is never taken for the bake's.
            ed.app().renderer().requestProbeCapture({vec3(0.0f, -50.0f, 0.0f), 16, 999999});
            st->startedAt = st->frame;
            st->phase = 30;
            return true;
        }
        case 30: {
            if (editor::lightingBaking() && st->frame - st->startedAt < 200) return true;
            std::shared_ptr<const BakedLighting> baked = editor::editorBakedLighting(ed);
            const BakedReflectionProbe* rp = baked ? baked->findProbe(st->probeKey) : nullptr;
            check(!editor::lightingBaking() && editor::lightingBakeCaptures() == 1 && rp && rp->size == 64 && rp->position.y > 1.0f,
                  "lighting bake: Bake Selected captures only the selected probe (its own capture, at the probe size already baked)");
            const BakedLightVolume* va = baked ? baked->findVolume(st->volumeKey) : nullptr;
            const BakedLightVolume* oldVa = st->baked ? st->baked->findVolume(st->volumeKey) : nullptr;
            check(baked && baked != st->baked && baked->probes.size() == 1 && baked->findProbe(st->probeKey) && baked->volumes.size() == 2 && va &&
                      oldVa && va->probes == oldVa->probes,
                  "lighting bake: Bake Selected keeps the other volumes' data");
            check(ed.openScene(st->dir + "/room.scene"), "lighting bake: reopen the scene");
            st->startedAt = st->frame;
            st->phase = 23;
            return true;
        }
        case 23: {
            if (st->frame - st->startedAt < 4) return true;
            std::shared_ptr<const BakedLighting> baked = editor::editorBakedLighting(ed);
            const RenderStats& rs = ed.app().renderer().stats();
            check(baked && baked != st->baked && baked->findProbe(st->probeKey) && baked->volumes.size() == 2, "lighting bake: reopening the scene loads its .lighting file");
            check(rs.localProbes == 1 && rs.lightVolumes == 2 && rs.probeInstances > 0 && rs.volumeInstances > 0,
                  "lighting bake: the renderer uses the baked probe and both volumes");
            ed.play();
            st->startedAt = st->frame;
            st->phase = 24;
            return true;
        }
        case 24: {
            namespace fs = std::filesystem;
            if (st->frame - st->startedAt < 4) return true;
            const RenderStats& rs = ed.app().renderer().stats();
            check(ed.playing() && ed.app().scene()->bakedLighting && rs.localProbes == 1 && rs.lightVolumes == 2, "lighting bake: Play uses the baked lighting");
            ed.stop();
            editor::clearBakedLighting(ed);
            std::error_code ec;
            check(!editor::editorBakedLighting(ed) && !fs::exists(BakedLighting::pathForScene(st->dir + "/room.scene"), ec), "lighting bake: Clear removes the file");
            ed.closeTab(ed.activeTab(), true);
            fs::remove_all(st->dir, ec);
            break;
        }
        }
        const int failures = g_selfTestFailures;
        SD_INFO("self-test {} ({} failures)", failures ? "FAILED" : "passed", failures);
        editor::shutdownBuild();
        editor::clearPrefabCache();
        editor::clearMaterialPreviews();
        editor::stopAnimationPreview(ed);
        std::exit(failures ? 1 : 0);
    });
}

} // namespace

int main(int argc, char** argv) {
    editor::EditorOptions options;
#ifdef SD_EDITOR_PROJECT_DIR
    options.projectDir = SD_EDITOR_PROJECT_DIR;
#endif
    options.openScene = "scenes/example.scene.json";
    bool sceneGiven = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--project") && i + 1 < argc) options.projectDir = argv[++i];
        else if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) { options.openScene = argv[++i]; sceneGiven = true; }
        else if (!std::strcmp(argv[i], "--capture-ui") && i + 1 < argc) options.capturePath = argv[++i];
        else if (!std::strcmp(argv[i], "--autoplay") && i + 1 < argc) options.autoPlayAfterFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--ui-frames") && i + 1 < argc) options.captureAfterFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--remote-port") && i + 1 < argc) options.remotePort = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--no-remote")) options.remotePort = 0;
    }
    // Test runs (self-test, captures) don't take the remote control port from a real editor.
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--self-test") || !std::strcmp(argv[i], "--capture-ui")) options.remotePort = 0;
    // First run: there is no example scene yet; onStart builds it.
    if (!sceneGiven && !std::filesystem::exists(std::filesystem::path(options.projectDir) / options.openScene)) options.openScene.clear();
    bool selfTest = false;
    // Audio, navigation and snapping captures (see the comment at the top).
    bool audioDemo = false, navDemo = false, navPathTool = false;
    std::string previewSound, snapPerAxis;
    // Lighting captures (LightingTools.cpp).
    bool lightingDemo = false, lightingBake = true;
    std::string lightingPreset, lightingSection;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--audio-demo")) audioDemo = true;
        else if (!std::strcmp(argv[i], "--nav-demo")) navDemo = true;
        else if (!std::strcmp(argv[i], "--nav-path-tool")) navPathTool = true;
        else if (!std::strcmp(argv[i], "--lighting-demo")) lightingDemo = true;
        else if (!std::strcmp(argv[i], "--lighting-no-bake")) lightingBake = false;
        else if (!std::strcmp(argv[i], "--lighting-preset") && i + 1 < argc) lightingPreset = argv[++i];
        else if (!std::strcmp(argv[i], "--lighting-section") && i + 1 < argc) lightingSection = argv[++i];
        else if (!std::strcmp(argv[i], "--preview-sound") && i + 1 < argc) previewSound = argv[++i];
        else if (!std::strcmp(argv[i], "--snap-per-axis") && i + 1 < argc) snapPerAxis = argv[++i];
    }
    // Play tools, history, project settings and build captures (see the comment at the top).
    // Scene tabs, search, tags / layers and profiler captures (see the comment at the top).
    bool tabsDemo = false, closePrompt = false, tagDemo = false, profiler = false;
    std::string hierarchySearch;
    int profilerSelect = 0;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--tabs-demo")) tabsDemo = true;
        else if (!std::strcmp(argv[i], "--close-prompt")) closePrompt = tabsDemo = true;
        else if (!std::strcmp(argv[i], "--tag-demo")) tagDemo = true;
        else if (!std::strcmp(argv[i], "--profiler")) profiler = true;
        else if (!std::strcmp(argv[i], "--profiler-select") && i + 1 < argc) profiler = (profilerSelect = std::atoi(argv[++i])) > 0;
        else if (!std::strcmp(argv[i], "--hierarchy-search") && i + 1 < argc) hierarchySearch = argv[++i];
    }
    bool historyDemo = false, buildDemo = false, buildDialog = false, buildNow = false;
    std::string buildTarget, buildOut;
    std::string projectSection, keepNames, bindCapture;
    int playHereFrame = 0, pauseFrame = 0;
    float timeScale = 0.0f;
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--self-test")) selfTest = true;
    // UI Editor captures (see the comment at the top).
    std::vector<std::string> uiDocs;
    std::string uiSelectNames;
    vec2 uiScreen{0.0f};
    float uiZoom = -1.0f;
    bool uiPreviewOn = false, uiShowInPlay = false, uiAnchorPopup = false, uiMaximize = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--ui-doc") && i + 1 < argc) uiDocs.push_back(argv[++i]);
        else if (!std::strcmp(argv[i], "--ui-select") && i + 1 < argc) uiSelectNames = argv[++i];
        else if (!std::strcmp(argv[i], "--ui-screen") && i + 1 < argc) {
            int w = 0, h = 0;
            if (std::sscanf(argv[++i], "%dx%d", &w, &h) == 2) uiScreen = vec2(static_cast<float>(w), static_cast<float>(h));
        } else if (!std::strcmp(argv[i], "--ui-zoom") && i + 1 < argc) uiZoom = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--ui-preview")) uiPreviewOn = true;
        else if (!std::strcmp(argv[i], "--ui-show-in-play")) uiShowInPlay = true;
        else if (!std::strcmp(argv[i], "--ui-anchor-popup")) uiAnchorPopup = true;
        else if (!std::strcmp(argv[i], "--ui-maximize")) uiMaximize = true;
    }
    // Timeline captures: --timeline FILE (open it), --timeline-time SECONDS, --timeline-camera.
    std::string timelineFile;
    float timelineAt = -1.0f;
    bool timelineCamera = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--timeline") && i + 1 < argc) timelineFile = argv[++i];
        else if (!std::strcmp(argv[i], "--timeline-time") && i + 1 < argc) timelineAt = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--timeline-camera")) timelineCamera = true;
    }
    std::string selectName, selectMany, hideNames, lockNames, gameDataTab, palette, paletteQuery, theme, notifyText, menu;
    bool rebuildExample = false, gizmoCenter = false, showPrefs = false, showShortcuts = false;
    editor::AssetBrowserView assetView;
    std::vector<std::string> makePrefabs, placeFiles;
    std::string viewName, shadingName, overlayMenu, cameraPos, cameraLook;
    bool orthoView = false, showStats = false, selectGameCamera = false, workLight = false;
    bool consoleDemo = false, consoleCollapse = false, overridesDemo = false, overridesList = false;
    std::string consoleSearch, consoleHide, consoleSelectText;
    int selectChild = -1;
    bool particlesDemo = false, simulate = false, physicsDemo = false, physicsDebug = false;
    bool terrainDemo = false, fluidDemo = false;
    float inspectorScroll = -1.0f;
    bool scriptDemo = false, materialDemo = false;
    std::string animDemo;
    float animTime = -1.0f;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--select") && i + 1 < argc) selectName = argv[++i];
        else if (!std::strcmp(argv[i], "--palette") && i + 1 < argc) palette = argv[++i];
        else if (!std::strcmp(argv[i], "--palette-query") && i + 1 < argc) paletteQuery = argv[++i];
        else if (!std::strcmp(argv[i], "--preferences")) showPrefs = true;
        else if (!std::strcmp(argv[i], "--shortcuts")) showShortcuts = true;
        else if (!std::strcmp(argv[i], "--theme") && i + 1 < argc) theme = argv[++i];
        else if (!std::strcmp(argv[i], "--notify") && i + 1 < argc) notifyText = argv[++i];
        else if (!std::strcmp(argv[i], "--menu") && i + 1 < argc) menu = argv[++i];
        else if (!std::strcmp(argv[i], "--prefs-file") && i + 1 < argc) options.prefsPath = argv[++i];
        else if (!std::strcmp(argv[i], "--focus") && i + 1 < argc) options.focusWindow = argv[++i];
        else if (!std::strcmp(argv[i], "--game-data-tab") && i + 1 < argc) gameDataTab = argv[++i];
        else if (!std::strcmp(argv[i], "--rebuild-example")) rebuildExample = true;
        // For captures: "--select-many Player,Keeper,Relic" (the last one is the active entity),
        // "--hide Walls", "--lock Floor,Pillars" (editor-only flags), "--gizmo-center".
        else if (!std::strcmp(argv[i], "--select-many") && i + 1 < argc) selectMany = argv[++i];
        else if (!std::strcmp(argv[i], "--hide") && i + 1 < argc) hideNames = argv[++i];
        else if (!std::strcmp(argv[i], "--lock") && i + 1 < argc) lockNames = argv[++i];
        else if (!std::strcmp(argv[i], "--gizmo-center")) gizmoCenter = true;
        else if (!std::strcmp(argv[i], "--ui-input") && i + 1 < argc) options.inputScript = argv[++i]; // see editor/src/UiScript.cpp
        // Asset browser, for captures: "--assets-folder models", "--assets-kind prefabs", "--assets-search lamp",
        // "--assets-select models/crate.glb", "--assets-list", "--assets-size 96".
        else if (!std::strcmp(argv[i], "--assets-folder") && i + 1 < argc) assetView.folder = argv[++i];
        else if (!std::strcmp(argv[i], "--assets-kind") && i + 1 < argc) assetView.kind = argv[++i];
        else if (!std::strcmp(argv[i], "--assets-search") && i + 1 < argc) assetView.search = argv[++i];
        else if (!std::strcmp(argv[i], "--assets-select") && i + 1 < argc) assetView.select = argv[++i];
        else if (!std::strcmp(argv[i], "--assets-list")) assetView.list = 1;
        else if (!std::strcmp(argv[i], "--assets-grid")) assetView.list = 0;
        else if (!std::strcmp(argv[i], "--assets-size") && i + 1 < argc) assetView.tileSize = static_cast<float>(std::atof(argv[++i]));
        // Prefabs, for captures: "--make-prefab Pillars" saves the named entity as a prefab (in prefabs/),
        // "--place models/crate.glb" (repeatable) puts a prefab or model in the scene, side by side.
        else if (!std::strcmp(argv[i], "--make-prefab") && i + 1 < argc) makePrefabs.push_back(argv[++i]);
        else if (!std::strcmp(argv[i], "--place") && i + 1 < argc) placeFiles.push_back(argv[++i]);
        else if (!std::strcmp(argv[i], "--view") && i + 1 < argc) viewName = argv[++i];
        else if (!std::strcmp(argv[i], "--ortho")) orthoView = true;
        else if (!std::strcmp(argv[i], "--shading") && i + 1 < argc) shadingName = argv[++i];
        else if (!std::strcmp(argv[i], "--stats")) showStats = true;
        else if (!std::strcmp(argv[i], "--overlay-menu") && i + 1 < argc) overlayMenu = argv[++i];
        else if (!std::strcmp(argv[i], "--select-game-camera")) selectGameCamera = true;
        else if (!std::strcmp(argv[i], "--work-light")) workLight = true;
        else if (!std::strcmp(argv[i], "--camera-pos") && i + 1 < argc) cameraPos = argv[++i];
        else if (!std::strcmp(argv[i], "--camera-look") && i + 1 < argc) cameraLook = argv[++i];
        // Console, for captures: "--console" shows it with a few sample lines, "--console-search TEXT",
        // "--console-collapse", "--console-hide info,warn,error", "--console-select TEXT" (the newest line containing TEXT).
        else if (!std::strcmp(argv[i], "--console")) consoleDemo = true;
        else if (!std::strcmp(argv[i], "--console-search") && i + 1 < argc) consoleSearch = argv[++i];
        else if (!std::strcmp(argv[i], "--console-collapse")) consoleCollapse = true;
        else if (!std::strcmp(argv[i], "--console-hide") && i + 1 < argc) consoleHide = argv[++i];
        else if (!std::strcmp(argv[i], "--console-select") && i + 1 < argc) consoleSelectText = argv[++i];
        // Prefab overrides, for captures: "--prefab-overrides-demo" makes Pillars a prefab with two instances and
        // gives one of them overrides (then --select "Pillar Override Demo" or a part of it), "--prefab-overrides-list"
        // opens the instance's list of overrides. Writes into the project: use a copy (--project).
        else if (!std::strcmp(argv[i], "--prefab-overrides-demo")) overridesDemo = true;
        else if (!std::strcmp(argv[i], "--prefab-overrides-list")) overridesList = true;
        else if (!std::strcmp(argv[i], "--select-child") && i + 1 < argc) selectChild = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--particles-demo")) particlesDemo = true;
        else if (!std::strcmp(argv[i], "--simulate")) simulate = true;
        else if (!std::strcmp(argv[i], "--physics-demo")) physicsDemo = true;
        else if (!std::strcmp(argv[i], "--terrain-demo")) terrainDemo = true;
        else if (!std::strcmp(argv[i], "--fluid-demo")) fluidDemo = true;
        else if (!std::strcmp(argv[i], "--physics-debug")) physicsDebug = true;
        else if (!std::strcmp(argv[i], "--inspector-scroll") && i + 1 < argc) inspectorScroll = static_cast<float>(std::atof(argv[++i]));
        // Script / animation / material captures: a scripted entity selected and a script error in
        // the console; the figure previewing a clip ("--anim-demo walk"); a textured sphere selected.
        else if (!std::strcmp(argv[i], "--script-demo")) scriptDemo = true;
        else if (!std::strcmp(argv[i], "--anim-demo") && i + 1 < argc) animDemo = argv[++i];
        else if (!std::strcmp(argv[i], "--anim-time") && i + 1 < argc) animTime = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--material-demo")) materialDemo = true;
        else if (!std::strcmp(argv[i], "--history")) historyDemo = true;
        else if (!std::strcmp(argv[i], "--project-settings") && i + 1 < argc) projectSection = argv[++i];
        else if (!std::strcmp(argv[i], "--build-dialog")) buildDialog = true;
        else if (!std::strcmp(argv[i], "--bind-capture") && i + 1 < argc) bindCapture = argv[++i];
        else if (!std::strcmp(argv[i], "--build-demo")) buildDemo = buildDialog = true;
        else if (!std::strcmp(argv[i], "--build-now")) buildNow = buildDialog = true;
        else if (!std::strcmp(argv[i], "--build-target") && i + 1 < argc) buildTarget = argv[++i];
        else if (!std::strcmp(argv[i], "--build-out") && i + 1 < argc) buildOut = argv[++i];
        else if (!std::strcmp(argv[i], "--play-here") && i + 1 < argc) playHereFrame = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--pause-at") && i + 1 < argc) pauseFrame = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--keep") && i + 1 < argc) keepNames = argv[++i];
        else if (!std::strcmp(argv[i], "--time-scale") && i + 1 < argc) timeScale = static_cast<float>(std::atof(argv[++i]));
    }
    // A normal start reopens the scene tabs of the last session.
    options.restoreTabs = !sceneGiven && !selfTest && options.capturePath.empty();
    // The self-test must not touch the user's preferences (recent scenes etc.).
    if (selfTest && options.prefsPath.empty())
        options.prefsPath = (std::filesystem::temp_directory_path() / "sd_editor_selftest_prefs.json").string();
    // Entities named in a comma-separated list (unknown names are skipped).
    auto named = [](editor::Editor& ed, const std::string& list) {
        std::vector<Entity> out;
        size_t start = 0;
        while (start <= list.size()) {
            size_t comma = list.find(',', start);
            if (comma == std::string::npos) comma = list.size();
            Entity e = ed.world().findByName(list.substr(start, comma - start));
            if (e != kNullEntity) out.push_back(e);
            start = comma + 1;
        }
        return out;
    };
    options.onStart = [=](editor::Editor& ed) {
        g_editorData = &ed.gameData();
        // First run: the example scene doesn't exist yet, so build and save it.
        if (rebuildExample || (!sceneGiven && ed.scenePath().empty())) buildExampleScene(ed, rebuildExample);
        if (!gameDataTab.empty()) editor::requestGameDataTab(gameDataTab);
        if (particlesDemo) buildParticlesDemo(ed);
        if (physicsDemo) buildPhysicsDemo(ed);
        if (terrainDemo) buildTerrainDemo(ed);
        if (fluidDemo) buildFluidDemo(ed);
        for (const std::string& name : makePrefabs)
            if (Entity e = ed.world().findByName(name); e != kNullEntity) ed.createPrefab(e);
        for (size_t i = 0; i < placeFiles.size(); ++i) {
            const vec3 at{-3.0f + 2.5f * static_cast<float>(i), 0.0f, 3.0f};
            ed.placeAsset(placeFiles[i], kNullEntity, &at);
        }
        if (!makePrefabs.empty() || !placeFiles.empty()) ed.clearSelection();
        if (overridesDemo) {
            // Pillars becomes a prefab; a second instance gets a red pillar, a tall pillar, a light and a new entity.
            const std::string rel = ed.createPrefab(ed.world().findByName("Pillars"), "prefabs/Pillars");
            const vec3 at{0.0f, 0.0f, 0.0f};
            const Entity inst = ed.instantiatePrefab(rel, kNullEntity, &at);
            if (inst != kNullEntity) {
                World& w = ed.world();
                w.get<Name>(inst).value = "Pillar Override Demo";
                w.get<Transform>(inst).scale = vec3(0.6f);
                const std::vector<Entity> kids = w.children(inst);
                w.get<MeshRenderer>(kids[1]).material.color = vec4(0.85f, 0.25f, 0.2f, 1.0f);
                w.get<MeshRenderer>(kids[1]).material.roughness = 0.25f;
                w.get<Transform>(kids[2]).scale.y = 4.0f;
                w.add<PointLightComponent>(kids[3], PointLightComponent{vec3(1.0f, 0.6f, 0.3f), 2.0f, 6.0f});
                const Entity crown = ed.createEntity("sphere", inst);
                w.get<Name>(crown).value = "Crown";
                w.get<Transform>(crown).position = {0.0f, 3.2f, 0.0f};
                ed.markDirty();
            }
            ed.clearSelection();
        }
        if (scriptDemo || !animDemo.empty() || materialDemo) editor::setExternalEditorDryRun(true);
        if (scriptDemo) {
            World& w = ed.world();
            Entity e = ed.createEntity("cube");
            w.get<Name>(e).value = "Spinning Crate";
            w.get<Transform>(e).position = {2.5f, 0.6f, 1.5f};
            w.add<Script>(e, "scripts/spinner.luau");
            ed.prefs().externalEditor = "code -g {file}:{line}";
            // A real error from the script engine, as a game in development produces them.
            Scene scratch;
            scratch.scripts().run("local Enemy = {}\nfunction Enemy.start(self)\n    self.target = nil\nend\nlocal speed = = 4\nreturn Enemy\n",
                                  "scripts/enemy.luau");
            scratch.scripts().run("local Door = {}\nlocal open = nil\nprint('door ready')\nlocal t = open.angle\nreturn Door\n", "scripts/door.luau");
            ed.markDirty();
            ed.select(e);
            u64 seq = 0;
            {
                std::lock_guard lock(editor::capturedLogMutex());
                for (const editor::LogLine& l : editor::capturedLog())
                    if (l.source == "Script" && l.level >= 4 && seq == 0) seq = l.seq;
            }
            editor::consoleSelect(seq);
        }
        if (!animDemo.empty()) {
            const vec3 at{0.0f, 0.0f, 0.0f};
            Entity fig = ed.placeModel("models/figure.glb", kNullEntity, &at);
            if (fig != kNullEntity) {
                ed.world().get<Name>(fig).value = "Figure";
                ed.world().add<Animator>(fig).play("idle", 0.0f, true);
                ed.select(fig);
                if (cameraPos.empty()) ed.focus(fig);
                editor::startAnimationPreview(ed, fig, animDemo);
                if (animTime >= 0.0f) {
                    editor::setAnimationPreviewTime(ed, animTime);
                    editor::pauseAnimationPreview(true);
                }
            }
        }
        if (materialDemo) {
            World& w = ed.world();
            Entity e = ed.createEntity("sphere");
            w.get<Name>(e).value = "Brick Ball";
            w.get<Transform>(e).position = {0.0f, 1.0f, 2.0f};
            Material& m = w.get<MeshRenderer>(e).material;
            m.color = vec4(1.0f, 0.93f, 0.88f, 1.0f);
            m.roughness = 0.75f;
            m.albedo = ed.app().renderer().loadTexture("textures/bricks.png", true);
            m.normalMap = ed.app().renderer().loadTexture("textures/bricks_normal.png", false);
            ed.markDirty();
            ed.select(e);
            ed.focus(e);
        }
        if (physicsDebug) ed.prefs().physicsDebug = true; // not saved: a capture doesn't change the preferences
        if (inspectorScroll >= 0.0f) editor::requestInspectorScroll(inspectorScroll);
        editor::setAssetBrowserView(ed, assetView);
        if (lightingDemo) buildLightingDemo(ed, lightingBake);
        if (!lightingPreset.empty()) {
            if (editor::LightingPreset preset; editor::lightingPresetFromName(lightingPreset, preset)) editor::applyLightingPreset(ed, preset);
            else SD_WARN("Unknown lighting preset '{}'", lightingPreset);
        }
        if (!lightingSection.empty()) {
            editor::panels().lighting = true;
            editor::requestLightingSection(lightingSection);
        }
        if (!selectName.empty()) ed.select(ed.world().findByName(selectName));
        if (selectChild >= 0 && ed.isSelectedValid()) {
            const std::vector<Entity> kids = ed.world().children(ed.selected());
            if (static_cast<size_t>(selectChild) < kids.size()) ed.select(kids[static_cast<size_t>(selectChild)]);
        }
        if (overridesList) editor::openPrefabOverrides();
        if (consoleDemo) {
            // Sample lines as a game in development logs them: repeats, a script error with a traceback.
            auto sink = spdlog::default_logger()->sinks().back();
            auto script = std::make_shared<spdlog::logger>("Scripts", sink);
            SD_INFO("Loaded 3 prefabs, 2 models, 14 textures");
            for (int i = 0; i < 4; ++i) SD_WARN("Scene load: unknown mesh 'barrel_lod2', keeping the default");
            SD_DEBUG("Thumbnail cache: 12 hits, 2 misses");
            script->info("scripts/door.luau: started on 'North Door'");
            script->error("scripts/door.luau:12: attempt to index nil with 'position'\nstack traceback:\n  scripts/door.luau:12 function fixedUpdate\n  [C] function pcall\n  scripts/door.luau:3");
            SD_WARN("Interactable 'Relic': rule 2 gives 'key', which no item defines");
            for (int i = 0; i < 3; ++i) script->info("scripts/door.luau: opened (wanted = 1)");
            SD_INFO("Saved scene scenes/example.scene.json");
            SD_ERROR("Could not load the model models/statue.glb: file not found");
            SD_INFO("Autosaved a backup to scenes/example.scene.autosave.json");
        }
        if (consoleCollapse) editor::consoleFilter().collapse = ed.prefs().consoleCollapse = true;
        editor::consoleFilter().search = consoleSearch;
        for (const char* level : {"info", "warn", "error"})
            if (consoleHide.find(level) != std::string::npos) {
                if (!std::strcmp(level, "info")) editor::consoleFilter().info = false;
                if (!std::strcmp(level, "warn")) editor::consoleFilter().warn = false;
                if (!std::strcmp(level, "error")) editor::consoleFilter().error = false;
            }
        if (!consoleSelectText.empty()) {
            u64 seq = 0;
            {
                std::lock_guard lock(editor::capturedLogMutex());
                for (const editor::LogLine& l : editor::capturedLog())
                    if (l.text.find(consoleSelectText) != std::string::npos) seq = l.seq;
            }
            editor::consoleSelect(seq);
        }
        if (!selectMany.empty()) ed.setSelection(named(ed, selectMany));
        for (Entity e : named(ed, hideNames)) ed.setHidden(e, true);
        for (Entity e : named(ed, lockNames)) ed.setLocked(e, true);
        if (gizmoCenter) ed.viewport().gizmoCenter = true;
        editor::Editor::ViewportState& vp = ed.viewport();
        auto vec3Arg = [](const std::string& text, vec3& out) {
            return std::sscanf(text.c_str(), "%f,%f,%f", &out.x, &out.y, &out.z) == 3;
        };
        if (vec3 p; vec3Arg(cameraPos, p)) {
            vp.camera.position = p;
            vec3 target;
            if (!vec3Arg(cameraLook, target)) target = p + vp.camera.forward();
            vp.camera.lookAt(target);
            const vec3 f = vp.camera.forward();
            vp.yaw = std::atan2(-f.x, -f.z);
            vp.pitch = std::asin(math::clamp(f.y, -1.0f, 1.0f));
            vp.camera.rotation = math::fromYawPitch(vp.yaw, vp.pitch);
        }
        const char* viewNames[] = {"persp", "top", "bottom", "front", "back", "left", "right"};
        for (int i = 0; i < 7; ++i)
            if (viewName == viewNames[i]) ed.setViewAxis(static_cast<editor::ViewAxis>(i), false);
        if (orthoView && !vp.camera.orthographic) ed.setOrthographic(true, false);
        for (int i = 0; i < static_cast<int>(editor::ViewShading::Count); ++i) {
            std::string name = editor::viewShadingName(static_cast<editor::ViewShading>(i));
            std::string lower;
            for (char c : name) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (!shadingName.empty() && lower.rfind(shadingName, 0) == 0) {
                vp.shading = static_cast<editor::ViewShading>(i);
                break;
            }
        }
        if (showStats) vp.showStats = true;
        if (workLight) vp.workLight = true;
        if (selectGameCamera) {
            ed.clearSelection();
            vp.gameCameraSelected = true;
        }
        if (!overlayMenu.empty()) vp.openMenu = overlayMenu;
        if (!theme.empty()) {
            ed.prefs().theme = theme == "light" ? editor::ThemeKind::Light : editor::ThemeKind::Dark;
            ed.applyPrefs();
        }
        if (showPrefs) ed.showPreferences(true);
        if (showShortcuts) ed.showShortcuts(true);
        if (tagDemo || tabsDemo) {
            // Tags and layers on a few entities (the Keeper selected: the inspector header shows them).
            World& w = ed.world();
            const Entity keeper = w.findByName("Keeper"), player = w.findByName("Player"), relic = w.findByName("Relic");
            ed.setTag({player}, "Player");
            ed.setTag({keeper}, "Enemy");
            ed.setLayer({keeper, relic}, 2);
            ed.setTag({relic}, "Pickup");
            ed.select(keeper);
        }
        if (tabsDemo) {
            // Two more scenes in tabs (saved to a temp folder, not the project), the example one active and edited.
            const std::string dir = (std::filesystem::temp_directory_path() / "sd_tabs_demo").generic_string() + "/";
            std::filesystem::create_directories(dir);
            const int example = ed.activeTab();
            ed.newSceneTab();
            for (int i = 0; i < 6; ++i) {
                const Entity c = ed.createEntity(i % 2 ? "sphere" : "cube");
                ed.world().get<Transform>(c).position = {static_cast<float>(i) * 1.5f - 4.0f, 0.5f, 0.0f};
                ed.world().get<Name>(c).value = "Crate " + std::to_string(i + 1);
            }
            ed.saveSceneAs(dir + "dungeon.scene.json");
            ed.createEntity("light"); // unsaved: the tab shows a dot
            ed.newSceneTab();
            ed.saveSceneAs(dir + "main_menu.scene.json");
            ed.switchTab(example);
            if (closePrompt) ed.closeTab(ed.findTab(dir + "dungeon.scene.json"));
        }
        if (!hierarchySearch.empty()) ed.hierarchySearch() = hierarchySearch;
        if (profiler) {
            editor::panels().profiler = true;
            if (profilerSelect > 0)
                ed.setFrameHook([profilerSelect, frame = 0](editor::Editor&) mutable {
                    if (++frame != profilerSelect) return true;
                    const size_t n = ProfileRecorder::global().frameCount();
                    editor::selectProfilerFrame(n > 12 ? static_cast<int>(n - 12) : 0);
                    return false;
                });
        }
        if (!palette.empty())
            ed.openCommandPalette(palette == "goto" ? editor::PaletteMode::GoTo
                                  : palette == "find" ? editor::PaletteMode::FindEntity
                                  : palette == "place" ? editor::PaletteMode::Place
                                  : palette == "scenes" ? editor::PaletteMode::Scenes
                                                        : editor::PaletteMode::Commands,
                                  paletteQuery);
        if (!notifyText.empty()) ed.notify(notifyText, editor::NotifyKind::Success);
        if (!menu.empty()) ed.openMenu(menu);
        if (simulate) editor::setParticleSimulation(ed, true);
        if (historyDemo) {
            // A few steps, two of them undone (they show as redo steps).
            World& w = ed.world();
            Entity crate = ed.createEntity("cube");
            ed.recordUndo("Rename Entity");
            w.get<Name>(crate).value = "Crate";
            ed.recordUndo("Edit Transform.Position");
            w.get<Transform>(crate).position = {2.0f, 0.5f, 2.0f};
            ed.markDirty();
            ed.duplicateSelection();
            ed.createEntity("light");
            ed.setSelection({crate});
            ed.deleteSelection();
            ed.jumpToHistory(ed.historyPosition() - 2);
            editor::panels().history = true;
        }
        if (!projectSection.empty()) ed.showProjectSettings(true, projectSection);
        if (!bindCapture.empty()) editor::beginBindCapture(ed, bindCapture);
        if (timeScale > 0.0f) ed.setTimeScale(timeScale);
        if (buildDialog) ed.showBuildDialog(true);
        if (!buildTarget.empty()) editor::buildConfig().target = buildTarget;
        if (!buildOut.empty()) editor::buildConfig().outputDir = buildOut;
        if (buildNow) editor::startBuild(ed);
        if (buildDemo) {
            editor::buildConfig().target = "sandbox";
            editor::startBuildCommand(ed, {{"cmake", "--build", editor::buildConfig().buildDir, "--target", "sandbox"}, {"cmake", "--version"}},
                                      "Build sandbox (Debug)");
        }
        if (playHereFrame > 0 || pauseFrame > 0 || !keepNames.empty()) {
            ed.setFrameHook([=, frame = 0, kept = false](editor::Editor& ed) mutable {
                ++frame;
                if (frame == playHereFrame) ed.playFromHere();
                if (!kept && ed.playing() && !keepNames.empty()) {
                    // Move the kept entities a little so the capture shows a change worth keeping.
                    const std::vector<Entity> list = named(ed, keepNames);
                    for (Entity e : list) ed.world().get<Transform>(e).position.y += 0.6f;
                    ed.setSelection(list);
                    ed.keepChanges(list);
                    kept = true;
                }
                if (frame == pauseFrame && ed.playing()) ed.pause(true);
                return true;
            });
        }
        if (audioDemo) {
            // A looping speaker by the relic (selected: its ranges show), a reverb zone, the mixer open
            // and sounds playing on three buses so the meters move.
            World& w = ed.world();
            Entity speaker = w.create(Transform{{2.5f, 1.0f, 1.0f}}, "Drone Speaker");
            AudioSource src;
            src.sound = "sounds/drone_loop.wav";
            src.loop = true;
            src.bus = Bus::Ambience;
            src.minDistance = 1.5f;
            src.maxDistance = 6.0f;
            w.add<AudioSource>(speaker, src);
            Entity cave = w.create(Transform{{-3.0f, 1.5f, -1.5f}}, "Cave Reverb");
            w.add<ReverbZone>(cave, ReverbZone{.size = {4.0f, 3.0f, 3.5f}, .blendDistance = 1.0f, .decay = 3.5f, .wet = 0.45f});
            ed.markDirty();
            ed.select(speaker);
            editor::panels().audioMixer = true;
            editor::startSoundPreview(ed, src.sound, 0.8f, 1.0f, Bus::Ambience, true);
            Audio& audio = ed.app().audio();
            if (SoundRef blip = editor::editorSound(ed, "sounds/blip.wav")) {
                PlayParams p;
                p.loop = true;
                p.spatial = false;
                p.volume = 0.5f;
                audio.play(blip, p);
                audio.playMusic(editor::editorSound(ed, "sounds/drone_loop.wav"), 0.35f);
            }
            editor::setMixerVolume(ed, Bus::Music, editor::dbToVolume(-9.0f));
            editor::setMixerSolo(ed, Bus::Voice, false);
            editor::setMixerMute(ed, Bus::Voice, true);
        }
        if (!previewSound.empty()) editor::startSoundPreview(ed, previewSound, 1.0f, 1.0f, Bus::Sfx, true);
        if (!snapPerAxis.empty()) {
            vec3 inc{0.5f};
            if (std::sscanf(snapPerAxis.c_str(), "%f,%f,%f", &inc.x, &inc.y, &inc.z) == 3) {
                ed.viewport().snapPerAxis = true;
                ed.viewport().snapAxis = inc;
                ed.viewport().snap = true;
            }
        }
        if (navDemo) {
            // Bake the example scene (its meshes), show the Navigation panel and a test path.
            editor::updateNavigationTools(ed, 0.0f);
            editor::panels().navigation = true;
            editor::navBakeSettings().includeAllMeshes = true;
            if (editor::bakeNavMeshNow(ed)) {
                editor::setNavTestPoint(ed, 0, {-6.0f, 0.0f, 4.5f});
                editor::setNavTestPoint(ed, 1, {5.5f, 0.0f, -5.0f});
            }
            ed.viewport().navPathTool = navPathTool;
        }
        if (!uiDocs.empty()) {
            if (uiScreen.x > 0.0f) editor::uiSetScreenSize(uiScreen);
            for (const std::string& doc : uiDocs) editor::openUiDocument(ed, doc);
            editor::uiLayoutNow();
            if (uiZoom >= 0.0f) editor::uiSetZoom(uiZoom);
            for (size_t start = 0; !uiSelectNames.empty() && start <= uiSelectNames.size();) {
                size_t comma = uiSelectNames.find(',', start);
                if (comma == std::string::npos) comma = uiSelectNames.size();
                if (UiNode* n = editor::uiDocRoot()->find(uiSelectNames.substr(start, comma - start))) editor::uiSelect(n, start > 0);
                start = comma + 1;
            }
            if (uiAnchorPopup) editor::uiOpenAnchorPresets();
            if (uiPreviewOn) editor::uiSetPreview(ed, true);
            if (uiShowInPlay) editor::uiSetShowInPlay(true);
            if (uiMaximize) editor::uiSetMaximized(true);
        }
        if (!timelineFile.empty() && editor::openTimeline(ed, timelineFile)) {
            if (timelineAt >= 0.0f) editor::setTimelineTime(timelineAt);
            editor::setTimelineCameraView(timelineCamera);
        }
        if (selfTest) runSelfTest(ed);
    };

    registerExampleGame();
    // Self-test (and audio captures): a silent dummy audio device, so sound previews and meters
    // run without speakers (an SDL_AUDIO_DRIVER from the environment wins).
    if ((selfTest || audioDemo) && !SDL_getenv("SDL_AUDIO_DRIVER")) SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");

    AppConfig cfg;
    cfg.window.title = "Standard Editor";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    cfg.srgbSwapchain = false; // ImGui draws straight to the swapchain
    Application app(cfg, argc, argv);
    app.setScene(std::make_unique<Scene>());
    app.attachLayer(std::make_unique<editor::Editor>(options));
    return app.run();
}
