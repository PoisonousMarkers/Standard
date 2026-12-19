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
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

struct ImGuiContext;

namespace sd::editor {

class RemoteControl;

enum class Mode { Edit, Play, Paused };

// Transient message in the corner of the editor (see Editor::notify).
enum class NotifyKind { Info, Success, Warning, Error };

// What the command palette lists: editor commands (Ctrl+Shift+P), entities and
// scenes (Ctrl+P), or only scene files (Ctrl+O).
// ... or the project's prefabs and models, to place one in the scene.
// ... or every entity of the open scene, with the hierarchy's search syntax (Ctrl+Shift+F).
enum class PaletteMode { Commands, GoTo, Scenes, Place, FindEntity };

// What a project file is to the editor (by its name).
enum class AssetKind { Folder, Scene, Prefab, Model, Texture, Sound, Data, Script, Material, UiDocument, Other };
AssetKind assetKind(const std::string& fileName); // never Folder
inline constexpr const char* kPrefabExtension = ".prefab.json";
inline constexpr const char* kMaterialExtension = ".material.json"; // MaterialEditor.h
inline constexpr const char* kScriptExtension = ".luau";
// Drag and drop payload of a project file: its path relative to the project, NUL-terminated.
inline constexpr const char* kAssetPayload = "SD_ASSET";

class Thumbnails;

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
    // Scripted mouse / keyboard input for UI tests and captures (see UiScript.cpp):
    // "10:move:600,300; 12:down; 14:move:900,520; 30:up".
    std::string inputScript;
    // Windows to bring to the front after the first frames ("Game Data,Inspector"), for captures.
    std::string focusWindow;
    // Editor preferences file; "" = editor_prefs.json next to the executable.
    std::string prefsPath;
    // Remote control port on 127.0.0.1 (RemoteControl.h; tools/mcp connects Claude
    // to it). 0 turns it off.
    int remotePort = 47321;
    // Reopen the scene tabs that were open when the editor last closed (EditorPrefs::openScenes)
    // instead of openScene. Off for tests and captures.
    bool restoreTabs = false;
    // Called once after the first scene is open (e.g. to build a sample scene).
    std::function<void(class Editor&)> onStart;
};

// Viewport view directions: the overlay's View menu, numpad 1 / 3 / 7 (Ctrl: the
// opposite side), the axis gizmo. The fixed directions switch to an orthographic view.
enum class ViewAxis { Perspective, Top, Bottom, Front, Back, Left, Right, User };
const char* viewAxisName(ViewAxis axis);

// Viewport shading (edit mode only; never saved with the scene).
enum class ViewShading { Lit, Unlit, Wireframe, LightingOnly, Normals, Depth, Roughness, Metallic, AO, Shadows, Reflections, LightComplexity, ProbeInfluence, Count };
const char* viewShadingName(ViewShading shading);

// One line in the console panel (captured from spdlog by installLogCapture).
struct LogLine {
    u64 seq = 0;        // 1, 2, 3... in the order logged; never reused (Clear doesn't reset it)
    int level = 2;      // spdlog::level (0 trace .. 5 critical)
    std::string time;   // local time, "14:03:07.125"
    std::string source; // where it came from: "Editor", "Scene", "Render"... (engine folder), "Game"
    std::string logger; // spdlog logger name
    std::string file;   // source file name and line ("Prefabs.cpp:120"), "" if unknown
    std::string text;   // the message (may have several lines)
    // Script messages (source "Script"): the script file and line the message is about,
    // from "scripts/door.luau:12: ..." ("" / 0 if it names none). The console links them.
    std::string scriptPath;
    int scriptLine = 0;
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

    // --- Selection (Selection.cpp) ---
    // An ordered set of entities plus the "active" one (the last one clicked): the
    // inspector shows it, the gizmo sits on it. Selection changes are not undo steps.
    Entity selected() const { return m_selected; } // the active entity, or kNullEntity
    bool isSelectedValid();                        // the active entity exists
    const std::vector<Entity>& selection() const { return m_selection; } // in the order they were selected
    bool isSelected(Entity e) const;
    void select(Entity e);                 // replace the selection (kNullEntity clears it)
    void setSelection(const std::vector<Entity>& entities, Entity active = kNullEntity); // active defaults to the last
    void addToSelection(Entity e);         // and make it the active one
    void removeFromSelection(Entity e);
    void toggleSelect(Entity e);           // Ctrl+click
    // Shift+click: everything between the range anchor (the last plain / Ctrl click)
    // and `to` in `order`, which defaults to hierarchyOrder(). additive keeps the rest.
    void selectRange(Entity to, const std::vector<Entity>* order = nullptr, bool additive = false);
    void clearSelection();
    void selectAll();
    void selectChildren();                 // adds every descendant of the selection
    // The selected entities that have no selected ancestor: what a command acts on
    // (their children come along). In hierarchy order.
    std::vector<Entity> selectionRoots();
    // Every entity as the hierarchy shows it: roots in sibling order, children below their parent.
    std::vector<Entity> hierarchyOrder();
    // --- Tags, layers and entity search (SceneSearch.cpp) ---
    // Tag (EntityTag, free text; the project's list is ProjectSettings::tags) and layer
    // (EntityLayer, one of the project's eight physics layers). Each call is one undo step
    // over all the entities given; "" / layer 0 remove the component.
    std::string tagOf(Entity e);
    int layerOf(Entity e); // 0 (Default) without an EntityLayer
    std::string layerName(int layer) const; // the project's name, or "Layer N"
    void setTag(const std::vector<Entity>& entities, const std::string& tag);
    void setLayer(const std::vector<Entity>& entities, int layer);
    // Entities matching a hierarchy search, in hierarchy order. Words match the name
    // (case-insensitive); "t:PointLight" needs a component whose name contains it,
    // "tag:Enemy" the tag (exact, case-insensitive), "layer:Wall" the layer (name or number).
    // Every term must match. An empty query matches nothing.
    std::vector<Entity> searchEntities(const std::string& query);
    // The hierarchy panel's search box (for captures and tests; Ctrl+F focuses it).
    std::string& hierarchySearch() { return m_hierarchySearch; }
    void focusHierarchySearch() { m_focusHierarchySearch = true; }
    bool takeHierarchySearchFocus() {
        const bool f = m_focusHierarchySearch;
        m_focusHierarchySearch = false;
        return f;
    }
    // Selects every entity the hierarchy search matches (its "Select all" button). Returns how many.
    size_t selectSearchMatches();

    // Goes up whenever the selection changes (the hierarchy scrolls to the active entity).
    u64 selectionSerial() const { return m_selectionSerial; }
    // World-space bounds of the selection (render bounds; a small box around empties). False if empty.
    bool selectionBounds(AABB& out);
    bool entityWorldBounds(Entity e, AABB& out); // same for one entity

    // --- Editor-only visibility and picking (never saved, not part of undo) ---
    // Hidden entities (and their children) aren't drawn in Edit mode and can't be
    // picked; locked ones (and their children) can't be picked in the viewport.
    bool hiddenSelf(Entity e) const { return m_hidden.count(e) != 0; }
    bool lockedSelf(Entity e) const { return m_locked.count(e) != 0; }
    bool isHidden(Entity e); // itself or an ancestor
    bool isLocked(Entity e);
    void setHidden(Entity e, bool hidden);
    void setLocked(Entity e, bool locked);
    // Hiding works by switching renderers and lights off just for the editor's draw:
    // applyHidden(true) before world().render(), applyHidden(false) right after.
    void applyHidden(bool hide);

    // --- Scene files ---
    const std::string& scenePath() const { return m_scenePath; } // absolute, "" if unsaved
    const std::string& appName() const { return m_options.appName; }
    const std::string& projectDir() const { return m_options.projectDir; }
    bool dirty() const { return m_dirty; }
    void markDirty() {
        m_dirty = true;
        ++m_changeSerial;
    }
    // Goes up with every markDirty(): lets a panel see that a widget changed something.
    u64 changeSerial() const { return m_changeSerial; }
    void newScene();
    bool openScene(const std::string& path); // absolute or relative to projectDir
    bool saveScene();                        // to scenePath(); asks for a name if unsaved
    bool saveSceneAs(const std::string& path);
    void requestSaveAs() { m_showSaveAs = true; }

    // --- Scene tabs (SceneTabs.cpp) ---
    // Several scenes can be open at once, one tab each (above the viewport). Each tab keeps
    // its own world, settings, selection, undo history, hidden / locked flags, editor camera
    // and dirty state; only the active tab's scene runs in the app (Play plays it). The game
    // data and the clipboard are shared. openScene() switches to a scene that is already
    // open, reloads the active one, fills an untouched untitled tab, or opens a new tab.
    struct SceneTabInfo {
        u64 id = 0;
        std::string path;  // absolute, "" if unsaved
        std::string title; // file name without ".scene.json", or "Untitled"
        bool dirty = false;
        bool active = false;
    };
    std::vector<SceneTabInfo> sceneTabs() const;
    int activeTab() const { return m_activeTab; }
    int tabCount() const { return static_cast<int>(m_tabs.size()); }
    int findTab(const std::string& path) const; // by absolute or project-relative path; -1 if not open
    bool switchTab(int index);                  // false while playing or out of range
    void newSceneTab();                          // a new untitled scene in a new tab (Ctrl+N)
    bool openSceneInNewTab(const std::string& path);
    // Closes a tab. With unsaved changes (and !force) it asks first: Save / Discard / Cancel
    // (closeTabPending; resolveCloseTab answers without the dialog). Closing the last tab
    // leaves a new untitled scene. Returns true if the tab was closed now.
    bool closeTab(int index, bool force = false);
    enum class CloseChoice { Save, Discard, Cancel };
    bool closeTabPending() const { return m_closeTabId != 0; }
    void resolveCloseTab(CloseChoice choice);
    // Ctrl+Shift+T: reopens the most recently closed saved scene. False if there is none.
    bool reopenClosedTab();
    bool canReopenClosedTab() const { return !m_closedTabs.empty(); }
    void moveTab(int from, int to); // reorders (the tab bar shows the new order)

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
    // preset: "empty", "cube", "sphere", "plane", "light", "spotLight", "reflectionProbe", "lightProbeVolume"
    Entity createEntity(const std::string& preset, Entity parent = kNullEntity);
    Entity duplicate(Entity e); // with children, placed next to the original
    void destroy(Entity e);     // with children
    void copySelection();       // every selected entity, with children
    void paste();               // selects what was pasted
    bool reparent(Entity child, Entity newParent); // keeps the world position
    // Whole-selection commands (Selection.cpp), one undo step each.
    std::vector<Entity> duplicateSelection(); // Ctrl+D: copies keep their layout and become the selection
    void deleteSelection();
    Entity groupSelection();                  // Ctrl+G: new parent at the selection's centre
    // Hierarchy drag and drop: makes `entities` (those without a moved ancestor)
    // children of newParent (kNullEntity = roots), keeping their world transforms,
    // and places them before the sibling `before` (kNullEntity = at the end).
    // Returns false if nothing could be moved (e.g. it would make a cycle).
    bool moveEntities(const std::vector<Entity>& entities, Entity newParent, Entity before = kNullEntity);
    void focusSelection() { m_focusSelection = true; } // frame everything selected
    std::string entityLabel(Entity e);             // name, or "Entity 12"
    // Frame the entity in the viewport camera.
    void focus(Entity e) { m_focusRequest = e; }
    // Moves `cam` to frame the entity and returns the point it looks at. Keeps the view
    // direction, but comes closer or turns when a collider (a wall) would be in the way.
    vec3 frameEntity(Entity e, Camera& cam);

    // --- Project files ---
    // Path relative to the project folder with forward slashes ("prefabs/crate.prefab.json");
    // "" if the path is outside the project. Takes absolute or project-relative paths.
    std::string assetRelative(const std::string& path) const;
    std::string assetAbsolute(const std::string& path) const { return resolvePath(path); }
    // Asset browser (AssetBrowser.cpp): show the folder of this file and select it.
    void revealAsset(const std::string& path);
    // Preview images of project files (Thumbnails.h).
    Thumbnails& thumbnails() { return *m_thumbs; }

    // --- Prefabs (Prefabs.cpp) ---
    // A prefab is an entity with its children saved to <name>.prefab.json (the
    // entitiesToJson format, the root at position 0). Its instances carry a
    // PrefabInstance component on their root with the file's project-relative path,
    // which of the instance's entities come from the file (parts, by child-index path)
    // and the instance's overrides. An instance owns its root's Transform and Name and
    // its place in the hierarchy; every other value that differs from the file is an
    // override (per component field), and entities added below its parts are "added
    // objects". When the file changes (Apply of another instance, a scene is opened)
    // instances are refreshed from it and keep their overrides and added objects.
    // Overrides are found by comparing the instance with the file; they are recorded in
    // the PrefabInstance with every undo step and when the scene is saved.
    // All of these record one undo step (file writes aren't undone).
    //
    // Saves `root` and its children as a prefab and makes `root` an instance of it.
    // path: project-relative or absolute; "" = prefabs/<entity name>.prefab.json, made
    // unique. Returns the project-relative path, "" on failure.
    std::string createPrefab(Entity root, const std::string& path = {});
    // New instance, selected. worldPosition: where the root goes (default: in front of
    // the camera). Returns kNullEntity if the file can't be read.
    Entity instantiatePrefab(const std::string& path, Entity parent = kNullEntity, const vec3* worldPosition = nullptr);
    // New entity with a ModelRenderer for a .glb / .gltf file, selected.
    Entity placeModel(const std::string& path, Entity parent = kNullEntity, const vec3* worldPosition = nullptr);
    // instantiatePrefab or placeModel, by the file's kind (kNullEntity for anything else).
    Entity placeAsset(const std::string& path, Entity parent = kNullEntity, const vec3* worldPosition = nullptr);
    // The instance root that `e` is, or is inside of (kNullEntity if none).
    Entity prefabInstanceRoot(Entity e);
    // Apply All: writes the instance (overrides and added objects included) to its prefab
    // file and refreshes every other instance in the scene.
    bool applyPrefab(Entity instance);
    // Revert All: drops every override and added object; the instance is the file again
    // (its root keeps its Transform, Name and place in the hierarchy).
    bool revertPrefab(Entity instance);
    // The instance's overrides as of now (compared with the file; cached per change).
    std::vector<PrefabOverride> prefabOverrides(Entity instance);
    // Roots of the entities added to the instance (not from the file).
    std::vector<Entity> prefabAddedObjects(Entity instance);
    // The path of `e` inside its prefab instance (a part of it); false if it isn't one.
    bool prefabPartPath(Entity e, std::string& path);
    // "Pillar > MeshRenderer > Color".
    std::string prefabOverrideLabel(Entity instance, const PrefabOverride& o);
    // One override: back to the file's value, or written to the file (other instances refresh).
    bool revertPrefabOverride(Entity instance, const PrefabOverride& o);
    bool applyPrefabOverride(Entity instance, const PrefabOverride& o);
    // One added object: removed, or written to the file under its parent's part.
    bool revertAddedObject(Entity added);
    bool applyAddedObject(Entity added);
    // Records the current overrides of every instance in `w` in their PrefabInstance
    // (done before each undo snapshot and save).
    void capturePrefabOverrides(World& w);
    // Removes the link; the entities stay as they are.
    bool unpackPrefab(Entity instance);
    // Reloads instances from their files without recording undo (doOpen does this).
    // source: only instances of this prefab ("" = all); except: left alone. Returns how many were reloaded.
    int refreshPrefabInstances(const std::string& source = {}, Entity except = kNullEntity);
    // A prefab file was renamed or moved: point its instances at the new path.
    void retargetPrefabInstances(const std::string& oldPath, const std::string& newPath);
    // Where something dropped at this ray lands: the nearest mesh / model bounds, else
    // the ground plane (y = 0), else a few metres along the ray.
    vec3 dropPoint(const Ray& ray);
    // The ray under a window-space position in the viewport (perspective editor camera).
    Ray viewportRay(vec2 windowPos) const;

    // --- Play ---
    void play();
    void pause(bool paused);
    void stop();
    void step();

    // --- Play tools (PlayTools.cpp) ---
    // Play with the game camera at the editor camera, and the scene's PlayerStart (if it
    // has one) on the ground below it, so games that spawn the player there start here.
    // Without a PlayerStart only the camera moves (a toast says so). Edit mode only.
    void playFromHere();
    // Game speed while playing (Application::setTimeScale), 0.05..4. Kept between plays.
    float timeScale() const { return m_timeScale; }
    void setTimeScale(float scale);
    // Fixed simulation steps since Play started (0 in Edit mode). Step adds exactly one.
    u64 playFrame() const;
    // Seconds of game time since Play started (playFrame() * fixed step).
    double playSeconds() const;
    // "Keep Changes" (play mode): when Play stops, the component values these entities have
    // then are copied into the edit scene as one undo step. Entities created while playing
    // can't be kept (they don't exist in the edit scene).
    void keepChanges(const std::vector<Entity>& entities, bool keep = true);
    bool keepsChanges(Entity e) const;
    const std::vector<Entity>& keptEntities() const { return m_keep; }

    // --- History (HistoryPanel.cpp) ---
    // Positions: 0 is the oldest state kept (the scene as opened, unless more than the
    // undo limit happened since), k is the state after the k-th recorded step. Undo and
    // redo move the current position; recording a new step drops the redo steps.
    int historySize() const { return static_cast<int>(m_undo.size() + m_redo.size()); }
    int historyPosition() const { return static_cast<int>(m_undo.size()); }
    std::string historyLabel(int position) const; // the step that leads to `position` (1..historySize())
    // Where the saved file is in the history, -1 if that state is gone (or never was: unsaved scene).
    int savedHistoryPosition() const { return m_savedStep; }
    // Undo or redo as many steps as it takes to reach `position` (no-op while playing).
    void jumpToHistory(int position);

    // --- Project settings (ProjectSettingsPanel.cpp): <project>/project.json ---
    // Not part of the scene or its undo history; saved on their own (shortly after a change).
    ProjectSettings& project() { return m_project; }
    std::string projectPath() const;
    // Call after changing project(): applies it to the app (input map, gravity, layers,
    // timestep; render defaults only when `render`) and saves it a moment later.
    void projectChanged(bool render = false);
    bool saveProject();
    bool reloadProject();
    bool projectDirty() const;
    void showProjectSettings(bool show = true, const std::string& section = {});
    bool projectSettingsVisible() const { return m_showProject; }
    const std::string& projectSection() const { return m_projectSection; }
    void setProjectSection(const std::string& section) { m_projectSection = section; }

    // --- Build (BuildDialog.cpp) ---
    void showBuildDialog(bool show = true) { m_showBuild = show; }
    bool buildDialogVisible() const { return m_showBuild; }

    // --- Console (Console.cpp) ---
    void clearLog();
    void showConsole(); // opens the Console window and brings it to the front
    void requestExit() { m_exitRequested = true; }

    // --- Commands, preferences, notifications (EditorUi.cpp) ---
    CommandRegistry& commands() { return m_commands; }
    bool runCommand(const std::string& id) { return m_commands.run(*this, id); }
    // Shows a short message in the corner (and logs it). Call on save / open / errors.
    void notify(const std::string& text, NotifyKind kind = NotifyKind::Info);
    void clearNotifications() { m_toasts.clear(); } // e.g. for captures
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

    // --- Remote control (RemoteControl.cpp) ---
    // Save the whole editor window to a PNG on the next frame (the editor keeps running).
    void requestUiCapture(const std::string& path) { m_uiCapturePath = path; m_captureNow = true; }
    // Forget unsaved changes, so the next open / new scene doesn't ask first.
    void discardChanges() { m_dirty = false; }
    RemoteControl* remote() { return m_remote.get(); }
    // Goes up whenever a scene is opened or a new one is made (the Scene object is replaced).
    u64 sceneSerial() const { return m_sceneSerial; }
    // Called at the end of every frame until it returns false: scripted tests and captures
    // that need frames to pass (a step to run, a build to stream its output).
    void setFrameHook(std::function<bool(Editor&)> hook) { m_frameHook = std::move(hook); }
    bool hasFrameHook() const { return static_cast<bool>(m_frameHook); }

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
        bool gizmoCenter = false; // gizmo at the selection's centre instead of the active entity's pivot
        mat4 gizmoMatrix{1.0f};   // the gizmo's matrix while it is being dragged
        bool marquee = false;     // box select in progress (left drag that didn't start on the gizmo)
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

        // View direction and projection (ViewportCamera.cpp). camera.orthographic is the
        // projection; viewAxis names the fixed direction it looks along, if any.
        ViewAxis viewAxis = ViewAxis::Perspective;
        // Smooth camera moves (view switches, bookmarks, framing): the camera goes from one
        // focus point / distance / direction to another over `duration` seconds. dist is the
        // perspective distance to the focus; orthographic views show the same size there.
        struct CameraMove {
            bool active = false;
            float time = 0.0f, duration = 0.25f;
            vec3 fromFocus{0.0f}, toFocus{0.0f};
            float fromDist = 10.0f, toDist = 10.0f;
            float fromYaw = 0.0f, toYaw = 0.0f, fromPitch = 0.0f, toPitch = 0.0f;
            bool fromOrtho = false, toOrtho = false;
        } move;

        // Shading and render toggles (edit mode only, not saved).
        ViewShading shading = ViewShading::Lit;
        bool workLight = false;   // a light that follows the camera, for dark scenes
        bool showFog = true;
        bool showPost = true;     // bloom, grading, vignette, grain...
        bool showPainterly = true; // the scene's painted storybook look (PostProcess::painterly)
        bool showShadows = true;

        // Gizmos menu
        float gridSize = 1.0f;    // smallest cell (metres); the grid coarsens by 10x as the camera rises
        float gridFade = 1.0f;    // fade distance multiplier
        bool showCameraIcons = true;
        bool showVolumes = true;  // trigger / area boxes
        bool showProbes = true;   // reflection probes and light probe volumes as spheres (LightingTools.cpp)
        bool showOutline = true;  // selection boxes
        float iconScale = 1.0f;
        bool showStats = false;   // fps / draw calls / triangles in the corner
        bool gameCameraSelected = false; // the scene's game camera was clicked (it gets the gizmo)

        // Surface snapping while moving with the gizmo (also Ctrl+Shift while dragging).
        bool surfaceSnap = false;
        bool surfaceAlign = false; // also turn the entity's up axis to the surface normal
        quat surfaceStartRotation{1.0f, 0.0f, 0.0f, 0.0f};
        std::string openMenu;     // overlay menu to open next frame ("View", "Shading", ...), for captures

        // Particle preview in edit mode (ParticleWidgets.cpp): the selected emitters (and
        // those below the selection) simulate without entering Play. Editor-only state.
        bool simulateParticles = false;
        bool simulatePaused = false;
        float simulateSpeed = 1.0f;
        float simulateTime = 0.0f;      // seconds since the preview (re)started
        bool showEmitterIcons = true;   // Gizmos menu: particle emitter icons and shapes
        bool showJoints = true;         // Gizmos menu: PhysicsJoint anchors and axes of the selection
        bool showBones = true;          // Gizmos menu: skeletons of the selected skinned models

        // Audio, navigation and snapping tools (AudioTools.cpp, NavigationTools.cpp, SnapTools.cpp).
        bool showAudio = true;          // Gizmos menu: AudioSource / ReverbZone icons, ranges and zones
        bool showFluids = true;         // Gizmos menu: Fluid / emitter / drain / WaterVolume icons and the selection's boxes
        bool showNavMesh = true;        // Gizmos menu: the scene's navmesh (filled polygons and edges)
        bool navPathTool = false;       // clicks on the navmesh place the test path's start and end
        bool snapPerAxis = false;       // move snapping uses snapAxis (x, y, z) instead of snapTranslate
        vec3 snapAxis{0.5f};            // move increments per world axis (metres)
        bool vertexSnapping = false;    // V held while moving with the gizmo (this frame)
        bool vertexSnapHasSource = false;
        vec3 vertexSnapSource{0.0f};    // the selection's vertex that is being snapped (world space)
        bool vertexSnapHasTarget = false;
        vec3 vertexSnapTarget{0.0f};    // the vertex under the cursor it snaps to
    };
    ViewportState& viewport() { return m_view; }
    // View direction and projection (ViewportCamera.cpp). animate = false jumps there at once.
    void setViewAxis(ViewAxis axis, bool animate = true);
    void setOrthographic(bool ortho, bool animate = true);
    void finishCameraMove();              // jump to the end of a running camera move
    vec3 viewFocus();                     // what view switches turn around: the selection, or what is ahead
    // Bookmarks (Ctrl+1..9 store, 1..9 recall), saved per scene in the editor preferences.
    void storeBookmark(int slot);         // 1..9
    bool recallBookmark(int slot, bool animate = true);
    bool hasBookmark(int slot) const;
    // The scene's game camera (SceneSettings::camera) and the view.
    void alignGameCameraWithView();       // one undo step
    void alignViewWithGameCamera(bool animate = true);
    // Moves each selected root down until its bounds rest on the first surface below it
    // (render bounds or colliders of other entities; the grid plane y = 0 if there is
    // none). One undo step. Returns false if nothing moved.
    bool dropSelectionToFloor();
    // Nearest hit of a world-space ray against what the viewport shows: render bounds of
    // meshes / models and colliders, leaving out `ignore` and their children.
    RayHit raycastScene(const Ray& ray, const std::vector<Entity>& ignore, float maxDistance = 1000.0f);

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
    void dropLastUndo(); // forgets the last recordUndo (an action that failed after it)
    bool writePrefabFrom(World& scratch, Entity scratchRoot, const std::string& source, Entity except);
    std::string snapshot();
    void updateTitle();
    std::string resolvePath(const std::string& path) const;
    void updateViewportCamera(float dt);
    void updateCameraMove(float dt);
    void startCameraMove(const vec3& focus, float dist, float yaw, float pitch, bool ortho, bool animate);
    void applyViewRender(Renderer& renderer, Environment& env); // shading / toggles for the editor's draw
    void restoreViewRender();
    std::string bookmarkKey() const;
    void updatePlayMouse();
    void drawDiscardPopup();
    void drawCloseTabPopup();
    // Scene tabs (SceneTabs.cpp): the active tab's state lives in the members below; the
    // other tabs keep theirs (and their parked Scene) in SceneTab.
    struct SceneTab {
        u64 id = 0;
        std::unique_ptr<Scene> scene; // inactive tabs only (the active scene is the app's)
        SceneSettings settings;
        std::string path;
        bool dirty = false;
        Entity selected = kNullEntity, rangeAnchor = kNullEntity;
        std::vector<Entity> selection;
        std::unordered_set<Entity> hidden, locked;
        std::vector<std::string> undo, redo, undoLabels, redoLabels;
        std::string savedState;
        int savedStep = 0;
        Camera camera;
        float yaw = 0.0f, pitch = 0.0f;
        ViewAxis viewAxis = ViewAxis::Perspective;
        bool gameCamera = false;
        float autosaveTimer = 0.0f;
    };
    void stashActiveTab();          // the editor's state -> m_tabs[m_activeTab]
    void loadTab(SceneTab& tab);    // m_tabs[i] -> the editor's state (not the scene)
    void activateTab(int index);    // swaps scenes and state; no checks
    int addTabSlot();               // parks the active scene, adds an empty tab and makes it active
    void dropActiveTabSlot(int back); // undoes addTabSlot (an open that failed)
    void afterTabChange();          // serials, previews, prefs
    void saveOpenTabsToPrefs();
    std::vector<SceneTab> m_tabs{1};
    int m_activeTab = 0;
    u64 m_nextTabId = 2;
    u64 m_closeTabId = 0;           // the tab whose close waits for Save / Discard / Cancel
    bool m_askCloseTab = false;
    std::vector<std::string> m_closedTabs; // Ctrl+Shift+T, most recent last
    u64 m_tabBarGeneration = 0;     // a programmatic reorder rebuilds the tab bar
    u64 m_tabSelectSerial = 0;      // the tab bar selects the active tab when this changes
    friend void drawSceneTabs(Editor& ed);
    std::string m_hierarchySearch;
    bool m_focusHierarchySearch = false;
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
    Entity m_selected = kNullEntity;   // the active entity; always in m_selection (or null)
    std::vector<Entity> m_selection;
    Entity m_rangeAnchor = kNullEntity;
    u64 m_selectionSerial = 0;
    u64 m_changeSerial = 0;
    u64 m_sceneSerial = 0;
    std::unordered_set<Entity> m_hidden, m_locked;
    std::vector<std::pair<Entity, int>> m_hiddenApplied; // what applyHidden(true) switched off (bit 1 mesh, 2 model, 4 light)
    void pruneSelection(); // drops destroyed entities from the selection and the hidden / locked sets
    Entity m_focusRequest = kNullEntity;
    bool m_focusSelection = false;
    std::string m_clipboard;

    GameData m_data;
    std::string m_dataSaved; // m_data as JSON when last loaded / saved
    std::string dataJson() const;

    std::vector<std::string> m_undo, m_redo; // JSON snapshots {"scene":..., "data":...}
    std::vector<std::string> m_undoLabels, m_redoLabels;
    std::string m_undoMergeKey;
    std::string m_savedState; // snapshot() when the scene was last opened, created or saved
    int m_savedStep = 0;      // history position of m_savedState (-1: not in the history)

    // Play tools (PlayTools.cpp)
    float m_timeScale = 1.0f;
    u64 m_playStartSteps = 0;      // app fixedSteps when Play started
    bool m_playFromHere = false;   // the next play() starts at the editor camera
    std::vector<Entity> m_keep;    // Keep Changes
    void preparePlayFromHere(Scene& scene); // before the play scene's onEnter
    struct KeptValues {
        Entity entity = kNullEntity;
        std::vector<std::pair<std::string, std::string>> components; // name, JSON
    };
    std::vector<KeptValues> captureKeptChanges();       // from the play world, before Stop
    void applyKeptChanges(const std::vector<KeptValues>& kept); // into the edit world, after Stop

    // Project settings (ProjectSettingsPanel.cpp)
    ProjectSettings m_project;
    std::string m_projectSaved;   // JSON as last loaded / saved
    float m_projectSaveTimer = -1.0f; // seconds until the pending autosave (-1: none)
    bool m_showProject = false;
    std::string m_projectSection;
    void updateProjectAutosave(float dt);
    bool m_showBuild = false;

    ViewportState m_view;
    std::optional<RenderSettings> m_userRenderSettings; // the user's settings while the view's overrides are applied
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
        std::vector<std::string> placeable;   // prefabs and models (relative), refreshed on open
        std::vector<std::string> recentCommands; // most recent first
    } m_palette;

    // Remote control (RemoteControl.cpp)
    std::string m_uiCapturePath; // requestUiCapture: save here instead of capturePath, and keep running
    std::unique_ptr<RemoteControl> m_remote;
    std::function<bool(Editor&)> m_frameHook;

    std::unique_ptr<Thumbnails> m_thumbs; // Thumbnails.cpp
};

// A plain coloured material (brace-initialising Material warns now that it has texture members).
inline Material solidMaterial(const vec4& color, const vec3& emissive = vec3(0.0f), bool unlit = false) {
    Material m;
    m.color = color;
    m.emissive = emissive;
    m.unlit = unlit;
    return m;
}

// A hierarchy / Find Entity search, split into its terms (SceneSearch.cpp): plain words
// match the name, "t:" a component type, "tag:" the tag, "layer:" the layer (name or
// number). Terms are lower case.
struct EntitySearchQuery {
    std::vector<std::string> words, types, tags, layers;
    bool empty() const { return words.empty() && types.empty() && tags.empty() && layers.empty(); }
};
EntitySearchQuery parseEntitySearch(const std::string& query);
bool entityMatches(Editor& ed, Entity e, const EntitySearchQuery& q);
// Where the query's words appear in `label` (byte offsets, for highlighting).
std::vector<int> searchHighlight(const EntitySearchQuery& q, const std::string& label);

// Panels. Each draws one ImGui window (Begin/End inside).
void drawViewport(Editor& ed);
void drawHierarchy(Editor& ed);
void drawInspector(Editor& ed);
void drawAssets(Editor& ed);     // AssetBrowser.cpp
// What the asset browser shows, for captures and tests. Empty / negative fields are left alone.
struct AssetBrowserView {
    std::string folder = {}; // relative to the project; "meshes" = the built-in meshes
    std::string search = {};
    std::string kind = {};   // type chip: "models", "textures", "scenes", "prefabs", "sounds", "data"
    std::string select = {}; // file to select (relative to the project)
    int list = -1;           // 1 details list, 0 tiles
    float tileSize = 0.0f;
};
void setAssetBrowserView(Editor& ed, const AssetBrowserView& view);
void shutdownAssetBrowser();     // releases cached sounds (before the audio device goes)
// Inspector header of a prefab instance (Prefabs.cpp): source, the overrides list,
// Select / Apply All / Revert All / Unpack.
void drawPrefabHeader(Editor& ed, Entity e);
void openPrefabOverrides(); // opens the overrides list of the next header drawn (for captures)
void clearPrefabCache();    // forgets the prefab files loaded for comparing instances (before the GPU goes)
// Call between BeginDragDropTarget / EndDragDropTarget of the viewport image: accepts
// project files (kAssetPayload) and places prefabs / models where the mouse points.
// ray: the pick ray under the mouse, if the caller has one (else the editor camera's).
void viewportAssetDrop(Editor& ed, const Ray* ray = nullptr);
void drawConsole(Editor& ed);
void drawHistory(Editor& ed);          // HistoryPanel.cpp
void drawProfiler(Editor& ed);         // ProfilerPanel.cpp
// Profiler (ProfilerPanel.cpp): recording runs while the panel is open and not paused.
void setProfilerPaused(bool paused);
bool profilerPaused();
void selectProfilerFrame(int index); // index into ProfileRecorder's frames; -1 = follow the newest
// Scene tabs above the viewport (SceneTabs.cpp); called by drawViewport.
void drawSceneTabs(Editor& ed);
void drawProjectSettings(Editor& ed);  // ProjectSettingsPanel.cpp
void drawBuildDialog(Editor& ed);      // BuildDialog.cpp
void drawSceneSettings(Editor& ed);
void drawStats(Editor& ed);
void drawRenderSettings(Editor& ed);
// The reflected fields of a settings struct (not a scene component) as inspector rows,
// without undo steps (Inspector.cpp). Returns true if a value changed this frame.
bool drawSettingsFields(Editor& ed, const ComponentInfo& info, void* object, const char* tableId);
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

// A widget that stands in for several reflected fields of a component in the inspector
// (a gradient editor for "Color 1".."Color 4" and their times, say): those fields are
// hidden and one row labelled `label` is drawn where the first of them would be. `draw`
// fills the row's value column; it edits every entity in `targets` (the active one
// first, `component` is its data) and records its own undo. The inspector draws the
// prefab override marker (and its revert / apply menu on the label) and a note when the
// selected entities differ, both over the listed fields together.
struct FieldGroupWidget {
    std::string label;
    std::string tooltip = {};
    std::vector<std::string> fields = {};
    std::function<void(Editor&, const std::vector<Entity>& targets, void* component)> draw = {};
};
void registerFieldGroupWidget(const std::string& componentName, FieldGroupWidget widget);
// ParticleEmitter gradient / curve widgets (ParticleWidgets.cpp).
void registerParticleInspectors();
// Scrolls the inspector to `pixels` from the top over the next frames (for captures).
void requestInspectorScroll(float pixels);

// Runs the steps of an input script that are due this frame (UiScript.cpp).
void runInputScript(const std::string& script, u64 frame, SDL_Window* window);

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
inline constexpr const char* kHistoryWindow = ICON_FA_CLOCK_ROTATE_LEFT " History###History";
inline constexpr const char* kProjectWindow = ICON_FA_SLIDERS " Project Settings###Project Settings";
inline constexpr const char* kBuildWindow = ICON_FA_HAMMER " Build###Build";
inline constexpr const char* kAudioMixerWindow = ICON_FA_SLIDERS " Audio Mixer###Audio Mixer";
inline constexpr const char* kNavigationWindow = ICON_FA_ROUTE " Navigation###Navigation";
inline constexpr const char* kProfilerWindow = ICON_FA_STOPWATCH " Profiler###Profiler";
// The window constant for a plain panel name ("Game Data", "Inspector"), or the name itself.
const char* panelWindow(const std::string& name);

// Console log capture (Console.cpp): an spdlog sink that keeps the last kMaxLogLines
// lines of every logger (engine, editor, game, scripts) from any thread.
inline constexpr size_t kMaxLogLines = 5000;
void installLogCapture();
std::deque<LogLine>& capturedLog();
std::mutex& capturedLogMutex(); // hold while reading capturedLog()
// Lines per level group since the last Clear (debug and trace count as info).
struct LogCounts {
    int info = 0, warn = 0, error = 0;
};
LogCounts logCounts();
// What the console lists. Rows are in log order; with collapse, identical messages
// (same level and text) make one row at their first occurrence with a repeat count.
struct ConsoleFilter {
    bool info = true, warn = true, error = true;
    std::string search; // case-insensitive, matched against the message, source and file
    bool collapse = false;
};
struct ConsoleRow {
    u64 seq = 0;     // the first line
    u64 lastSeq = 0; // the newest line with the same text (== seq unless collapsed)
    int count = 1;
};
std::vector<ConsoleRow> filterLog(const ConsoleFilter& filter);
// The console panel's own filter and selection (for captures and tests).
ConsoleFilter& consoleFilter();
void consoleSelect(u64 seq); // 0 clears the selection
bool consoleHasFocus();      // the console's list has the keyboard (Ctrl+C copies lines, not entities)
// Lines as the console copies them: "[14:03:07.125] [warning] Editor: text", one per line.
std::string formatLogLines(const std::vector<u64>& seqs);

// Visibility toggles for the View menu.
struct PanelVisibility {
    bool hierarchy = true, inspector = true, assets = true, console = true, scene = true, stats = false, render = true, gameData = true, flags = true,
         history = false, audioMixer = false, navigation = false, profiler = false, uiEditor = false, lighting = false, timeline = false;
};
PanelVisibility& panels();

} // namespace sd::editor
