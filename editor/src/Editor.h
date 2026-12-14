#pragma once
// The Standard editor: a Dear ImGui tool layer that runs on top of the engine's
// Application. It edits a scene file (entities + components + scene settings),
// shows it in a dockable viewport, and can Play it with a registered game scene.
//
//   sd::Application app(cfg, argc, argv);
//   app.setScene(std::make_unique<sd::Scene>());
//   app.attachLayer(std::make_unique<sd::editor::Editor>(options));
//   return app.run();
//
// Panels (Panels.cpp, Viewport.cpp) get the Editor& and use the public API below.
#include <Standard.h>
#include "gameplay/GameData.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct ImGuiContext;

namespace sd::editor {

class RemoteControl;

enum class Mode { Edit, Play, Paused };

struct EditorOptions {
    // Folder that holds the project's assets (scenes, sounds...). Scenes are
    // opened from and saved to here. Defaults to the engine's assets folder.
    std::string projectDir;
    // Name of this program, so a remote client can tell editor builds apart (a game's
    // own editor, e.g. "relief_editor").
    std::string appName = "editor";
    // Scene file to open at start (relative to projectDir or absolute).
    std::string openScene;
    // Headless test support: write the whole editor window to a PNG after
    // this many frames, then quit (0 = off).
    int captureAfterFrames = 0;
    std::string capturePath;
    // Simulated clicks for automated tests: press Play after N frames (0 = off).
    int autoPlayAfterFrames = 0;
    // Windows to bring to the front after the first frames ("Game Data,Inspector"), for captures.
    std::string focusWindow;
    // Remote control port on 127.0.0.1 (RemoteControl.h; tools/mcp connects Claude
    // to it). 0 turns it off.
    int remotePort = 47321;
    // Called once after the first scene is open (e.g. to build a sample scene).
    std::function<void(class Editor&)> onStart;
};

// One line in the console panel.
struct LogLine {
    int level = 2; // spdlog::level (0 trace .. 5 critical)
    std::string text;
};

class Editor : public AppLayer {
public:
    explicit Editor(EditorOptions options = {});
    ~Editor() override;

    // --- AppLayer ---
    void onAttach(Application& app) override;
    void onDetach() override;
    bool onEvent(SDL_Event& event) override;
    void onFrame(float dt) override;
    bool onRender(Renderer& renderer, float alpha) override;
    bool onQuitRequested() override;

    // --- State ---
    Application& app() { return *m_app; }
    Mode mode() const { return m_mode; }
    bool playing() const { return m_mode != Mode::Edit; }

    // The world being shown: the edit world in Edit mode, the running game's
    // world while playing. Edits while playing are thrown away on Stop.
    World& world();
    // Settings saved with the scene: game scene type, environment, game camera.
    SceneSettings& settings() { return m_settings; }
    Environment& environment();

    SerializeContext serializeContext();
    MeshLibrary& meshes();

    Entity selected() const { return m_selected; }
    void select(Entity e) { m_selected = e; }
    bool isSelectedValid();

    // --- Scene files ---
    const std::string& scenePath() const { return m_scenePath; } // absolute, "" if unsaved
    const std::string& appName() const { return m_options.appName; }
    const std::string& projectDir() const { return m_options.projectDir; }
    bool dirty() const { return m_dirty; }
    void markDirty() { m_dirty = true; }
    void newScene();
    bool openScene(const std::string& path); // absolute or relative to projectDir
    bool saveScene();                        // to scenePath(); asks for a name if unsaved
    bool saveSceneAs(const std::string& path);
    void requestSaveAs() { m_showSaveAs = true; }

    // --- Project game data (<project>/data: items, npcs, sequences) ---
    // Loaded when the editor starts, saved with the scene (when it changed), and
    // part of every undo snapshot. Edit it like the world: recordUndo() first,
    // then change it, then markDirty().
    GameData& gameData() { return m_data; }
    bool reloadGameData();        // from disk; errors go to the console
    bool saveGameData();          // writes <project>/data if it changed since load / save
    bool gameDataChanged() const; // differs from what is on disk

    // --- Undo ---
    // Call BEFORE changing the world or settings. It records the current state
    // as one undo step. Consecutive calls with the same non-empty mergeKey
    // inside one interaction collapse into a single step (pass e.g. the widget id
    // while dragging). While playing, undo is not recorded.
    void recordUndo(const std::string& label, const std::string& mergeKey = {});
    // Ends a merge run (call when a drag/edit is released).
    void endUndoMerge() { m_undoMergeKey.clear(); }
    void undo();
    void redo();
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }

    // --- Entity commands (all record undo and mark dirty) ---
    // preset: "empty", "cube", "sphere", "plane", "light"
    Entity createEntity(const std::string& preset, Entity parent = kNullEntity);
    Entity duplicate(Entity e); // with children, placed next to the original
    void destroy(Entity e);     // with children
    void copySelection();
    void paste();
    bool reparent(Entity child, Entity newParent); // keeps the world position
    std::string entityLabel(Entity e);             // name, or "Entity 12"
    // Frame the entity in the viewport camera.
    void focus(Entity e) { m_focusRequest = e; }
    // Moves `cam` to frame the entity and returns the point it looks at. Keeps the view
    // direction, but comes closer or turns when a collider (a wall) would be in the way.
    vec3 frameEntity(Entity e, Camera& cam);

    // --- Play ---
    void play();
    void pause(bool paused);
    void stop();
    void step();

    // --- Console ---
    void clearLog();
    void requestExit() { m_exitRequested = true; }

    // --- Remote control (RemoteControl.cpp) ---
    // Save the whole editor window to a PNG on the next frame (the editor keeps running).
    void requestUiCapture(const std::string& path) { m_uiCapturePath = path; m_captureNow = true; }
    // Forget unsaved changes, so the next open / new scene doesn't ask first.
    void discardChanges() { m_dirty = false; }
    RemoteControl* remote() { return m_remote.get(); }

    // --- Viewport (Viewport.cpp) ---
    struct ViewportState {
        Camera camera;            // the editor's own fly camera (not saved with the scene)
        float yaw = 0.0f, pitch = -0.5f;
        float moveSpeed = 8.0f;
        bool flying = false;      // right mouse held
        bool hovered = false;
        bool focused = false;
        vec2 origin{0.0f};        // viewport image top-left, window pixels
        vec2 size{0.0f};          // viewport image size, pixels
        int gizmoOperation = 0;   // 0 translate, 1 rotate, 2 scale
        bool gizmoLocal = false;
        bool snap = false;
        float snapTranslate = 0.5f, snapRotateDeg = 15.0f, snapScale = 0.1f;
        bool showGrid = true;
        bool showIcons = true;
        bool workLight = true;    // edit mode: no fog, bright ambient + soft sun (Play shows the real lighting)
        bool gameCamera = false;  // edit mode: preview through the scene's game camera
        bool gizmoWasUsing = false;
        // Mouse polish (Viewport.cpp)
        vec2 rawDelta{0.0f};      // relative mouse motion this frame (valid while the cursor is captured)
        vec2 flyRestore{0.0f};    // cursor position to put back when flying ends
        bool captured = false;    // editor holds relative mouse mode (flying / orbiting)
        bool orbiting = false;    // Alt + left mouse
        vec3 pivot{0.0f};         // orbit / zoom target
        bool pressed = false;     // left button went down on the viewport (select on release if it didn't drag)
        vec2 pressPos{0.0f};
        Entity hoverEntity = kNullEntity;
        std::vector<Entity> pickStack; // everything under the last click, nearest first (click again to cycle)
        vec2 pickStackPos{-1.0f};
        float speedToast = 0.0f;  // seconds left to show the fly speed
        bool releaseGame = false; // Shift+F1 while playing: give the mouse back to the editor
    };
    ViewportState& viewport() { return m_view; }

private:
    friend void drawViewport(Editor& ed);

    void setupStyle();
    void drawDockspace();
    void drawMenuBar();
    void drawToolbar();
    void drawSaveAsPopup();
    void drawStatusBar();
    void handleShortcuts();
    void renderUi(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32 width, u32 height);
    void restoreSnapshot(const std::string& json);
    std::string snapshot();
    void updateTitle();
    std::string resolvePath(const std::string& path) const;
    void updateViewportCamera(float dt);
    void updatePlayMouse();
    void drawDiscardPopup();
    void doOpen(const std::string& path);
    void doNew();
    void captureUi(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, u32 width, u32 height);
    void finishCapture();
    struct PendingCapture {
        SDL_GPUDevice* dev = nullptr;
        SDL_GPUTexture* tex = nullptr;
        SDL_GPUTransferBuffer* buf = nullptr;
        u32 w = 0, h = 0;
        bool bgra = false;
    } m_capture;

    EditorOptions m_options;
    Application* m_app = nullptr;
    ImGuiContext* m_imgui = nullptr;
    bool m_imguiBackendsReady = false;
    std::string m_iniPath;

    Mode m_mode = Mode::Edit;
    std::unique_ptr<Scene> m_editScene; // parked here while a play scene runs
    SceneSettings m_settings;
    std::string m_scenePath;
    bool m_dirty = false;
    Entity m_selected = kNullEntity;
    Entity m_focusRequest = kNullEntity;
    std::string m_clipboard;

    GameData m_data;
    std::string m_dataSaved; // m_data as JSON when last loaded / saved
    std::string dataJson() const;

    std::vector<std::string> m_undo, m_redo; // JSON snapshots {"scene":..., "data":...}
    std::vector<std::string> m_undoLabels, m_redoLabels;
    std::string m_undoMergeKey;
    std::string m_savedState; // snapshot() when the scene was last opened, created or saved

    ViewportState m_view;
    bool m_gameMouseCaptured = false; // the game had relative mouse on when the editor took it back
    bool m_showSaveAs = false;
    bool m_exitRequested = false;
    bool m_stopRequested = false;
    std::string m_pendingOpen;   // waits for "discard changes?" confirmation
    bool m_pendingNew = false;
    bool m_askDiscard = false;
    std::string m_saveAsBuffer;
    bool m_captureNow = false;
    bool m_showDemo = false;
    bool m_firstLayout = true;
    u64 m_frames = 0;
    std::string m_lastTitle;
    std::string m_uiCapturePath; // requestUiCapture: save here instead of capturePath, and keep running
    std::unique_ptr<RemoteControl> m_remote;
};

// A plain coloured material (brace-initialising Material warns now that it has texture members).
inline Material solidMaterial(const vec4& color, const vec3& emissive = vec3(0.0f), bool unlit = false) {
    Material m;
    m.color = color;
    m.emissive = emissive;
    m.unlit = unlit;
    return m;
}

// Panels. Each draws one ImGui window (Begin/End inside).
void drawViewport(Editor& ed);
void drawHierarchy(Editor& ed);
void drawInspector(Editor& ed);
void drawAssets(Editor& ed);
void drawConsole(Editor& ed);
void drawSceneSettings(Editor& ed);
void drawStats(Editor& ed);
void drawRenderSettings(Editor& ed);
void drawGameData(Editor& ed);  // GameDataPanel.cpp
void drawFlags(Editor& ed);     // GameDataPanel.cpp: the running game's flags and inventory
// Game Data window tab to show next ("Items", "NPCs", "Sequences"), e.g. for captures.
void requestGameDataTab(const std::string& tab);

// Extra inspector drawing for a component whose data isn't plain fields (rules,
// action lists...). Called after the reflected fields, inside the component's
// section. Register once at startup; a second call for the same name replaces it.
using ComponentInspectorFn = std::function<void(Editor&, Entity, void* component)>;
void registerComponentInspector(const std::string& componentName, ComponentInspectorFn fn);
// Inspectors for the engine's gameplay components (GameplayWidgets.cpp).
void registerGameplayInspectors();

// Window names, shared by the dock layout and the View menu.
inline constexpr const char* kViewportWindow = "Viewport";
inline constexpr const char* kHierarchyWindow = "Hierarchy";
inline constexpr const char* kInspectorWindow = "Inspector";
inline constexpr const char* kAssetsWindow = "Assets";
inline constexpr const char* kConsoleWindow = "Console";
inline constexpr const char* kSceneWindow = "Scene";
inline constexpr const char* kStatsWindow = "Stats";
inline constexpr const char* kRenderWindow = "Render";
inline constexpr const char* kGameDataWindow = "Game Data";
inline constexpr const char* kFlagsWindow = "Flags";

// Console log capture (Panels.cpp): installs an spdlog sink that keeps the last
// few thousand lines.
void installLogCapture();
std::deque<LogLine>& capturedLog();
std::mutex& capturedLogMutex(); // hold while reading capturedLog()

// Visibility toggles for the View menu.
struct PanelVisibility {
    bool hierarchy = true, inspector = true, assets = true, console = true, scene = true, stats = false, render = true, gameData = true, flags = true;
};
PanelVisibility& panels();

} // namespace sd::editor
