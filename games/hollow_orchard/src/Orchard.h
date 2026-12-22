#pragma once
// HOLLOW ORCHARD, M1 prototype: the Lower Row on Hollow Hill.
//
// One row of ten simulated apple trees (TreeSim.h) below the Keeper's House, a dry sapling
// by the trough, the bee wall, the songbird's post, and the Old Grove locked at the top of
// the hill with Mabry's grave behind its bars. The player tends the row in first person
// with three tools (hands, shears, can) and the Inspect verb; the day runs on the
// calendar (Calendar.h) and sleeping steps the trees. Burr, Mabry's dog, watches from the
// Old Grove gate for the first days and then follows you. Three tier 1 hints play: the
// songbird's identical phrase, the hum under a trunk, and bees on a single pitch.
//
// Files: Orchard.cpp (building the hill), OrchardPlay.cpp (player, verbs, the day),
// OrchardBurr.cpp (the dog), OrchardHints.cpp (hint director), OrchardHud.cpp (HUD,
// almanac, page turn), OrchardMenu.cpp (the Esc menu and settings), OrchardSave.cpp (the save
// file).
#include "Calendar.h"
#include "OrchardUi.h"
#include "PlayerSettings.h"
#include "TreeSim.h"
#include "Tuning.h"
#include <Standard.h>
#include <memory>
#include <array>
#include <functional>
#include <optional>
#include <unordered_map>
#include <string>
#include <vector>

namespace ho {

using namespace sd;

extern int g_exitCode; // the self-test's result, returned from main

enum class Tool { Hands, Shears, Can };

struct Options {
    bool selftest = false;       // scripted run: tends the row, sleeps through a year, checks
    int startDay = -1;           // --day N: start a new game on day N (0 = spring day 1, year 1)
    float startHour = -1.0f;     // --hour H: start at this clock hour (5..24)
    int shot = -1;               // --shot N: hold a fixed camera for screenshots
    bool shotHud = false;        // --hud: keep the HUD (and the held tool) on in a --shot
    int tool = 1;                // --tool N: start holding hands (1), shears (2) or the can (3)
    bool newGame = false;        // --new: ignore the save
    bool noTitle = false;        // --play: skip the title page
    // What the player's settings have set so far (applySettings). Handed on with a new scene.
    int qualityInUse = 2;        // sd::Quality::High, the engine's own
    bool vsyncInUse = true;
};

struct TreeSlot {
    Tree tree;
    std::string label;           // "the third tree", for the almanac
    vec3 base{0.0f};             // world position of the trunk's foot
    float yaw = 0.0f;
    bool interactive = true;     // the Old Grove trees are only looked at
    float scale = 1.0f;
    Entity root = kNullEntity, bark = kNullEntity, leaves = kNullEntity, blossom = kNullEntity;
    std::vector<Entity> fruit;   // one per Fruit in tree.fruit, kNullEntity once picked
    float shownLeaves = -1.0f, shownDroop = -1.0f, shownBlossom = -1.0f; // what the meshes were built for
    bool meshDirty = true;
    std::vector<Entity> clusters;   // leaf-card cluster models on the branch tips
    std::vector<Entity> sprays;     // blossom sprays beside them in bloom
    int lod = 0, fruitLod = 0;      // which distance models the clusters and the fruit show
    Entity model = kNullEntity;     // a whole-tree model standing in for the meshes (the Old Grove)
    float pourGlow = 0.0f;       // darkened soil after watering (seconds)
};

// A lower-row tree that repeats one of the grown ones (its meshes copied, not rebuilt).
struct DecorTree {
    int from = 0; // index into OrchardScene::m_decor
    Entity root = kNullEntity, bark = kNullEntity, leaves = kNullEntity, blossom = kNullEntity;
};

struct AlmanacEntry {
    int day = 0;
    std::string text;
    bool sketch = false;          // an unmarked sketch of something odd (a hint found)
};

class OrchardScene : public Scene {
public:
    explicit OrchardScene(Options options) : m_opt(options) {}

    void onEnter() override;
    void onExit() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;

    // For tests and the self-test.
    Calendar& calendar() { return m_cal; }
    std::vector<TreeSlot>& trees() { return m_trees; }

    // Walking and looking about, not on a page or the title: the mouse turns the view.
    bool wantsMouse() const { return m_playing && !m_inputLocked && m_opt.shot < 0; }

    Tuning tuning; // read every frame: change it any time (the settings panel does)

private:
    // --- Orchard.cpp: the hill ---
    void buildWorld();
    void buildTerrain();
    void buildHouse();
    void buildWalls();
    void buildOldGrove();
    void buildRow();
    void buildProps();
    Entity part(Entity parent, const MeshRef& mesh, const vec3& pos, const vec3& scale, uint32_t color,
                const quat& rot = quat(1, 0, 0, 0), float roughness = 0.85f);
    Entity solidBox(const vec3& centre, const vec3& half, uint32_t color, float yawDeg = 0.0f, const char* name = "Box");
    Entity placeModel(const std::string& file, const vec3& pos, float yawDeg, float scale, const char* name);
    void setShown(Entity e, bool shown); // MeshRenderer or ModelRenderer
    // OrchardScenery.cpp: the meadow, the lower rows, the valley, mountains and clouds.
    void buildBackdrop();
    void buildLowerRows();
    void refreshDecor();
    void refreshMeadow();
    void buildGroveLooks(const ModelRef& full);
    ModelRef optionalModel(const std::string& file); // null if the file isn't there
    // OrchardLod.cpp: lighter models for things further away.
    void registerLods(const std::string& file, const ModelRef& full); // reads models/lod/<name>_lod1 and _lod2.glb
    const ModelRef& lodModel(const ModelRef& full, int level) const;   // the full model where there is no lighter one
    void updateLods();
    void updateClusters(TreeSlot& slot, float leaves, float droop, float blossom, const vec4& tint);
    void updateGlove(Entity tool, bool shown);
    void staticCollider(const vec3& centre, const vec3& half, float yawDeg, const char* name);
    void addTree(Tree tree, const vec3& base, float yaw, std::string label, bool interactive, float scale = 1.0f);
    void refreshTree(TreeSlot& slot);
    void refreshAllTrees();
    void syncFruit(TreeSlot& slot);
    float ground(float x, float z);
    mat4 treeMatrix(const TreeSlot& slot) const;

    // --- OrchardPlay.cpp: the player, verbs and the day ---
    void startGame(bool fromSave);
    void updatePlayer(float dt);
    void updateAim();
    void updateTools(float dt);
    void updateDay(float dt);
    void updateEnvironment();
    void updateAudio(float dt);
    void updateHeldTool(float dt);
    std::vector<std::string> advanceDay(); // one night for the whole hill; returns what changed
    void sleep(bool ledHome);
    void finishSleep();
    void onCut(TreeSlot& slot, int limb);
    void dropCutLimb(TreeSlot& slot, const std::vector<int>& limbs);
    void pickFruit(TreeSlot& slot, int fruitIndex);
    void inspectFinished();
    void addNote(std::string text, bool sketch = false);
    void caption(std::string text, float seconds = 4.0f);
    std::string readTree(const TreeSlot& slot) const;
    void playReal(const std::vector<SoundRef>& takes, const vec3& at, float volume = 1.0f);
    void playRealUi(const std::vector<SoundRef>& takes, float volume = 1.0f);
    SoundRef sound(const std::string& path);
    bool soundReady(const std::string& path); // false while a worker is still decoding it (asks for it the first time)
    void preloadSounds();
    std::vector<SoundRef> takes(const std::string& stem, int count);
    int dayOfYear() const { return m_cal.day % kDaysPerYear; }

    // --- OrchardBurr.cpp ---
    void buildBurr();
    void updateBurr(float dt);

    // --- OrchardHints.cpp ---
    void buildHints();
    void updateHints(float dt);

    // --- OrchardHud.cpp ---
    void buildHud();
    void updateHud(float dt);
    void openAlmanac(bool open);
    void showPage(std::string title, std::vector<std::string> lines); // the morning page
    UiPanel& openPage(float width);                       // an empty sheet of paper (m_page)...
    void finishPage(UiPanel& page, const std::string& go); // ...closed by a button, then m_pageDone
    void showTitle(bool hasSave);
    void showNote();

    // --- OrchardMenu.cpp ---
    enum class MenuPage { None, Menu, Settings };
    void openMenu(MenuPage which); // None closes it
    void closeMenuPage();
    void fillMenu(UiPanel& page);
    void fillSettings(UiPanel& page);
    void applySettings();
    void loadSettings();
    void saveSettings();

    // --- OrchardSave.cpp ---
    std::string savePath() const;
    std::string settingsPath() const;
    bool saveGame();
    bool loadGame();

    // --- selftest (OrchardPlay.cpp) ---
    void runSelftest(float dt);

    // --- walking and looking (OrchardPlay.cpp) ---
    void applyMoveTuning();
    void placeEye(const vec3& feet, float dt);

    Options m_opt;
    Calendar m_cal;
    Rng m_rng{20261219u};

    // World.
    MeshRef m_cube, m_sphere, m_fruitMesh;
    Entity m_terrain = kNullEntity;
    std::vector<TreeSlot> m_trees;
    int m_saplingIndex = -1, m_chokedIndex = -1;
    vec3 m_houseDoor{0.0f}, m_trough{0.0f}, m_crate{0.0f}, m_gate{0.0f}, m_grave{0.0f}, m_birdPost{0.0f};
    std::vector<vec3> m_skeps;
    std::vector<TreeSlot> m_decor;        // the grown lower-row trees (not tended, not saved)
    std::vector<DecorTree> m_decorCopies; // the rest of the lower rows
    Entity m_clouds = kNullEntity;
    Entity m_farMountains = kNullEntity;
    std::array<ModelRef, 3> m_leafModels{}; // spring, summer, autumn leaf-card clusters
    ModelRef m_sprayModel, m_appleModel;
    std::array<ModelRef, 4> m_rowTreeModels{}; // whole trees for the lower rows, by season
    std::vector<Entity> m_rowTrees;
    static constexpr float kFlowerDistance = 40.0f; // metres the meadow's wildflowers are drawn to
    ModelRef m_flowerModel;                         // kept loaded while they are out of season
    // The Old Grove tree through the year; all share the meshes of its one model.
    enum class GroveLook { Blossom, Leaf, Summer, Autumn, Winter };
    std::array<ModelRef, 5> m_groveLooks{};
    // A prop that stands still and has distance models (updateLods picks one).
    struct LodProp {
        Entity entity = kNullEntity;
        vec3 position{0.0f};
        ModelRef full;
        int level = 0;
    };
    std::vector<LodProp> m_lodProps;
    std::unordered_map<const Model*, std::array<ModelRef, 2>> m_lods; // full model -> lighter ones
    Entity m_glove = kNullEntity, m_gloveShears = kNullEntity, m_gloveCan = kNullEntity, m_arm = kNullEntity;
    bool m_gloveIsModel = false;
    std::array<Entity, 4> m_gloveParts{};
    Entity m_noteEntity = kNullEntity, m_doorShears = kNullEntity;

    // Player.
    std::unique_ptr<CharacterController> m_body;
    float m_yaw = 0.0f, m_pitch = 0.0f;
    float m_fov = 75.0f;
    vec2 m_lookOwed{0.0f};         // mouse turn not shown yet (Look Smoothing)
    float m_eyeGround = 0.0f;      // the ground under the eye, with its bumps smoothed
    bool m_eyeSettled = false;     // false: take the real ground at once (start, teleport)
    float m_frameDt = 0.0f;
    Tool m_tool = Tool::Hands;
    bool m_hasShears = false, m_hasCan = false;
    float m_canWater = 0.0f;       // 0..1 of a full can
    int m_basket = 0;              // fruit in the basket (30 to a crate)
    int m_crates = 0;
    std::array<int, 3> m_picked{}; // eating, keeping, pressing picked so far
    float m_beltShown = 4.0f;      // seconds the tool belt stays visible
    bool m_playing = false;        // false on the title page
    bool m_inputLocked = false;    // page turn, almanac, note
    float m_stillTime = 0.0f;

    // Aim.
    int m_aimTree = -1, m_aimLimb = -1, m_aimFruit = -1;
    enum class AimThing { None, Tree, Limb, Fruit, Door, Trough, Crate, Bird, Skep, Grave, Gate, Burr, Sapling } m_aim = AimThing::None;
    float m_aimDist = 0.0f;
    Entity m_cutPreview = kNullEntity; // the limb about to be cut, highlighted
    int m_previewTree = -1, m_previewLimb = -1;
    bool m_cutHeld = false;
    float m_pourTime = 0.0f;
    VoiceId m_pourVoice = kNoVoice;
    Entity m_heldTool = kNullEntity, m_heldShears = kNullEntity, m_heldCan = kNullEntity;
    bool m_heldModelsLoaded = false;
    float m_bob = 0.0f;            // radians, one turn per stride
    float m_bobAmount = 0.0f;      // 0 standing .. 1 at a walk .. more running
    vec2 m_sway{0.0f};             // radians the hand is behind the view: yaw, pitch

    // Inspect.
    bool m_inspecting = false;
    float m_inspectTime = 0.0f;
    std::string m_inspectKey;      // what is being studied (a hint key or a tree)
    bool m_inspectNoted = false;

    // The day.
    float m_dayFade = 0.0f;        // 0..1 black-out while sleeping
    bool m_sleeping = false;
    std::vector<std::string> m_nightChanges;
    std::vector<AlmanacEntry> m_almanac;
    std::vector<std::string> m_flags;  // one-off events seen ("note", "burr_adopts", ...)
    bool flag(const std::string& f) const;
    void setFlag(const std::string& f);

    // Burr.
    Entity m_burr = kNullEntity, m_burrRig = kNullEntity, m_burrModel = kNullEntity, m_burrHead = kNullEntity, m_burrTail = kNullEntity, m_burrBody = kNullEntity;
    std::array<Entity, 4> m_burrLegs{};
    bool m_burrSighed = false;
    bool m_burrRigged = false; // burr_rigged.glb with its clips
    vec3 m_burrPos{0.0f};
    float m_burrYaw = 0.0f, m_burrSpeed = 0.0f, m_burrIdle = 0.0f, m_burrWag = 0.0f;
    enum class BurrMode { Grave, Wary, Follow, Sleep } m_burrMode = BurrMode::Grave;
    VoiceId m_burrPaws = kNoVoice;
    float m_burrBarkCooldown = 0.0f;

    // Hints.
    Entity m_bird = kNullEntity;
    VoiceId m_birdVoice = kNoVoice, m_humVoice = kNoVoice;
    std::vector<VoiceId> m_beeVoices;
    float m_humLevel = 0.0f;

    // Audio.
    SoundRef m_ambience;
    std::string m_ambienceName, m_musicName;
    bool m_musicPlaying = false;
    // Decoded sounds by path; null while a worker is on it. Shared with those jobs, which may outlive the scene.
    std::shared_ptr<std::unordered_map<std::string, SoundRef>> m_sounds = std::make_shared<std::unordered_map<std::string, SoundRef>>();

    // HUD.
    OrchardUi m_art;
    HudNodes m_hud;
    UiNode* m_page = nullptr;      // page turn / note / title
    UiNode* m_almanacPanel = nullptr;
    std::string m_captionText;
    float m_captionTime = 0.0f;
    std::function<void()> m_pageDone;
    UiNode* m_menu = nullptr;      // the Esc menu or the settings, over everything else
    MenuPage m_menuPage = MenuPage::None;
    PlayerSettings m_settings, m_savedSettings;
    float m_uiScale = 1.0f;        // m_settings.interfaceScale(), once the slider is let go

    // Selftest.
    float m_testTime = 0.0f;
    int m_testStep = 0;
    vec3 m_testFrom{0.0f};
    bool m_testFailed = false;
    float m_testDay = 0.0f;
};

} // namespace ho
