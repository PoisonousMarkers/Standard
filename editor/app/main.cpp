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
// Viewport captures: --view persp|top|bottom|front|back|left|right, --ortho, --shading NAME
// (lit, unlit, wireframe, lighting, normals, depth...), --stats, --overlay-menu View|Shading|Gizmos|Camera,
// --select-game-camera, --work-light, --camera-pos X,Y,Z --camera-look X,Y,Z.
//
// This app also registers a tiny example game so Play does something: entities
// with Spin rotate, Bob makes them float, and the entity named "Player" moves
// with WASD while playing. A GameplaySystem runs the project's game data:
// left-click an Interactable (the Relic) or the Keeper to use it. A real game registers its own components and scene
// type the same way (see registerExampleGame) and attaches the Editor.
#include <Standard.h>
#include "Editor.h"
#include "RemoteControl.h"
#include "Theme.h"
#include "scene/SceneRegistry.h"
#include <SDL3/SDL_main.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>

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
            Input& in = app().input();
            vec3 move{in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D), 0.0f, in.axis(SDL_SCANCODE_W, SDL_SCANCODE_S)};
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

// Scripted checks of the editor's commands (run with --self-test; exits 1 on failure).
void runSelfTest(editor::Editor& ed) {
    int failures = 0;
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

    check(ed.openScene(tmp) && count() == start, "reopen");
    std::remove(tmp.c_str());
    SD_INFO("self-test {} ({} failures)", failures ? "FAILED" : "passed", failures);
    std::exit(failures ? 1 : 0);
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
    for (int i = 1; i < argc; ++i)
        if (!std::strcmp(argv[i], "--self-test")) selfTest = true;
    std::string selectName, selectMany, hideNames, lockNames, gameDataTab, palette, paletteQuery, theme, notifyText, menu;
    bool rebuildExample = false, gizmoCenter = false, showPrefs = false, showShortcuts = false;
    std::string viewName, shadingName, overlayMenu, cameraPos, cameraLook;
    bool orthoView = false, showStats = false, selectGameCamera = false, workLight = false;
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
        else if (!std::strcmp(argv[i], "--view") && i + 1 < argc) viewName = argv[++i];
        else if (!std::strcmp(argv[i], "--ortho")) orthoView = true;
        else if (!std::strcmp(argv[i], "--shading") && i + 1 < argc) shadingName = argv[++i];
        else if (!std::strcmp(argv[i], "--stats")) showStats = true;
        else if (!std::strcmp(argv[i], "--overlay-menu") && i + 1 < argc) overlayMenu = argv[++i];
        else if (!std::strcmp(argv[i], "--select-game-camera")) selectGameCamera = true;
        else if (!std::strcmp(argv[i], "--work-light")) workLight = true;
        else if (!std::strcmp(argv[i], "--camera-pos") && i + 1 < argc) cameraPos = argv[++i];
        else if (!std::strcmp(argv[i], "--camera-look") && i + 1 < argc) cameraLook = argv[++i];
    }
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
        if (!selectName.empty()) ed.select(ed.world().findByName(selectName));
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
        if (!palette.empty())
            ed.openCommandPalette(palette == "goto" ? editor::PaletteMode::GoTo
                                  : palette == "scenes" ? editor::PaletteMode::Scenes
                                                        : editor::PaletteMode::Commands,
                                  paletteQuery);
        if (!notifyText.empty()) ed.notify(notifyText, editor::NotifyKind::Success);
        if (!menu.empty()) ed.openMenu(menu);
        if (selfTest) runSelfTest(ed);
    };

    registerExampleGame();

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
