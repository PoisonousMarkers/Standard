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
#include "Commands.h"
#include "EditorIcons.h"
#include "Prefs.h"
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct ImGuiContext;

namespace sd::editor {

enum class Mode { Edit, Play, Paused };

// Transient message in the corner of the editor (see Editor::notify).
enum class NotifyKind { Info, Success, Warning, Error };

// What the command palette lists: editor commands (Ctrl+Shift+P), entities and
// scenes (Ctrl+P), or only scene files (Ctrl+O).
enum class PaletteMode { Commands, GoTo, Scenes };

struct EditorOptions {
    // Folder that holds the project's assets (scenes, sounds...). Scenes are
    // opened from and saved to here. Defaults to the engine's assets folder.
    std::string projectDir;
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
    // Editor preferences file; "" = editor_prefs.json next to the executable.
    std::string prefsPath;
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

    // --- Play ---
    void play();
    void pause(bool paused);
    void stop();
    void step();

    // --- Console ---
    void clearLog();
    void requestExit() { m_exitRequested = true; }

    // --- Commands, preferences, notifications (EditorUi.cpp) ---
    CommandRegistry& commands() { return m_commands; }
    bool runCommand(const std::string& id) { return m_commands.run(*this, id); }
    // Shows a short message in the corner (and logs it). Call on save / open / errors.
    void notify(const std::string& text, NotifyKind kind = NotifyKind::Info);
    EditorPrefs& prefs() { return m_prefs; }
    const std::string& prefsPath() const { return m_prefsPath; }
    bool savePrefs();
    void applyPrefs() { m_styleDirty = true; } // re-applies theme / scale before the next frame
    void openCommandPalette(PaletteMode mode, const std::string& query = {});
    void showPreferences(bool show = true) { m_showPrefs = show; }
    void openMenu(const std::string& name) { m_openMenu = name; } // e.g. "File" (for captures)
    void showShortcuts(bool show = true) { m_showShortcuts = show; }
    void resetLayout();
    // Backup written while the scene has unsaved changes: <scene>.autosave.json next
    // to the scene (never the scene itself). Removed after a successful save.
    std::string autosavePath() const;
    bool writeAutosave();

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
    void registerCommands();
    void drawCommandPalette();
    void drawPreferences();
    void drawShortcuts();
    void drawNotifications();
    void updateAutosave(float dt);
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

    // Look, commands and preferences (EditorUi.cpp)
    CommandRegistry m_commands;
    EditorPrefs m_prefs;
    std::string m_prefsPath;
    float m_dpiScale = 1.0f;
    bool m_styleDirty = false;
    bool m_showPrefs = false;
    bool m_showShortcuts = false;
    std::string m_openMenu;
    float m_autosaveTimer = 0.0f;
    struct Toast {
        std::string text;
        NotifyKind kind = NotifyKind::Info;
        double time = 0.0; // seconds shown so far
        int id = 0;
    };
    std::deque<Toast> m_toasts;
    int m_toastCounter = 0;
    struct PaletteState {
        bool request = false;
        bool focusInput = false;
        PaletteMode mode = PaletteMode::Commands;
        std::string query;
        int selected = 0;
        bool scrollToSelected = false;
        std::vector<std::string> scenes;      // project scene files (relative), refreshed on open
        std::vector<std::string> recentCommands; // most recent first
    } m_palette;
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

// Window names, shared by the dock layout and the View menu. "Label###Id": the part
// after ### is the window's stable id (dock layout, SetWindowFocus, FindWindowByName),
// the part before it is the tab title (with its icon).
inline constexpr const char* kViewportWindow = ICON_FA_CUBES " Viewport###Viewport";
inline constexpr const char* kHierarchyWindow = ICON_FA_LIST " Hierarchy###Hierarchy";
inline constexpr const char* kInspectorWindow = ICON_FA_CIRCLE_INFO " Inspector###Inspector";
inline constexpr const char* kAssetsWindow = ICON_FA_FOLDER_OPEN " Assets###Assets";
inline constexpr const char* kConsoleWindow = ICON_FA_TERMINAL " Console###Console";
inline constexpr const char* kSceneWindow = ICON_FA_MOUNTAIN_SUN " Scene###Scene";
inline constexpr const char* kStatsWindow = ICON_FA_CHART_LINE " Stats###Stats";
inline constexpr const char* kRenderWindow = ICON_FA_SLIDERS " Render###Render";
inline constexpr const char* kGameDataWindow = ICON_FA_DATABASE " Game Data###Game Data";
inline constexpr const char* kFlagsWindow = ICON_FA_FLAG " Flags###Flags";
// The window constant for a plain panel name ("Game Data", "Inspector"), or the name itself.
const char* panelWindow(const std::string& name);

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
