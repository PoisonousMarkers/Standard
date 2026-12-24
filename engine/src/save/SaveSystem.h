#pragma once
// Save slots on disk, quicksave / quickload, autosave and the game's globals store.
// The Application owns one (Application::saves()), saving under
// SDL_GetPrefPath(AppConfig::orgName, AppConfig::appName)/saves:
//
//   SaveSystem& saves = app().saves();
//   saves.setGameVersion(3, 2);                     // our data version; 2 still loads
//   saves.globals().setBool("mill.doorOpen", true); // quest flags, saved with every slot
//   saves.save("slot1", *this, "Chapter 2 - The Mill");
//   for (const SaveMeta& m : saves.list()) ...      // newest first
//   if (SaveResult r = saves.load("slot1", *this); !r) showError(r.error);
//   saves.autosave(*this, 120.0);                   // at most every two minutes of play
//
// Each slot is <dir>/<slot>.save (compact JSON, see save/SaveGame.h) plus an optional
// <slot>.png thumbnail. Writes go to <slot>.save.tmp first and are renamed over the
// old file, so a crash or a full disk never leaves a half-written save behind. Before
// that, the old file is copied to <slot>.save.bak if it is a readable save (so the
// backup is always one that loads; restoreBackup puts it back), or to
// <slot>.save.corrupt if it is not (a damaged file is kept, not overwritten silently).
// A file that can't be read (corrupt, not a save, from a newer engine, or a game
// version outside [minGameVersion, gameVersion]) is reported in SaveResult::error,
// logged and skipped by list(); nothing here throws.
//
// Loading and saving from inside a script call, or from the middle of a frame, is
// done with requestSave / requestLoad: the Application performs them at the end of
// the frame (and pending saves once more when the app quits, after onQuit). A
// requested load whose SaveMeta::sceneName names a registered scene other than the
// current one switches to that scene first (SceneRegistry.h).
//
// A load replaces globals() and the play time *before* the scene is restored, so
// Scene::onLoad and the scripts' onLoad(self) already see the loaded values; if the
// restore fails they are put back.
//
// Data-only saves (save(slot, scene, summary, {.world = false})) keep the globals, the
// scripts' data and SaveData::game but no world snapshot: right for scenes built by code
// that may change between versions (see save/SaveGame.h). load() handles both kinds.
// Timestamps come from the wall clock of core/WallClock.h (which tests can offset).
#include "core/Jobs.h"
#include "save/SaveGame.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sd {

class Application;

class SaveSystem {
public:
    static constexpr const char* kQuickSlot = "quicksave";
    static constexpr const char* kAutoSlot = "autosave";

    // Saves under SDL_GetPrefPath(organization, application) + "saves/", found on first use.
    SaveSystem(std::string organization, std::string application);
    // Saves in `directory` (tests, tools); created on first write.
    explicit SaveSystem(std::string directory);
    ~SaveSystem() { settle(); }

    // The folder the slots are in ("" if the pref path is unavailable).
    const std::string& directory() const;

    // The game's own data version, stored in every save. Saves with a higher version
    // than `version`, or lower than `oldestLoadable`, are refused.
    void setGameVersion(int version, int oldestLoadable = 0);
    int gameVersion() const { return m_gameVersion; }
    int oldestLoadableVersion() const { return m_oldestLoadable; }

    // Mesh library and model loader for saving and loading entities (the Application
    // sets both from its Renderer).
    void setSerializeContext(SerializeContext ctx) { m_ctx = std::move(ctx); }
    // Called with the full path of <slot>.png when a slot is saved, to write a
    // thumbnail (the Application captures the next frame through the Renderer).
    // SaveOptions::thumbnail = false skips it for one save.
    void setThumbnailWriter(std::function<void(const std::string& pngPath)> writer) { m_thumbnail = std::move(writer); }
    // Off: saves get no thumbnail at all (the Application turns them off while the app
    // quits: no frame follows to capture). On by default.
    void setThumbnailsEnabled(bool on) { m_thumbnailsEnabled = on; }

    // Typed key/value store for game-wide flags; saved with every slot and replaced
    // by the slot's on load.
    SaveGlobals& globals() { return m_globals; }
    const SaveGlobals& globals() const { return m_globals; }

    // Seconds of play; the Application adds the frame time while the simulation runs.
    // A load sets it to the save's.
    double playTime() const { return m_playTime; }
    void setPlayTime(double seconds) { m_playTime = seconds; }
    void addPlayTime(double seconds) { m_playTime += seconds; }

    // --- Slots (names: letters, digits, '-' and '_') ---
    SaveResult save(const std::string& slot, Scene& scene, const std::string& summary = {}, SaveOptions options = {});
    SaveResult load(const std::string& slot, Scene& scene);
    SaveResult quicksave(Scene& scene, const std::string& summary = {}) { return save(kQuickSlot, scene, summary); }
    SaveResult quickload(Scene& scene) { return load(kQuickSlot, scene); }
    // Saves to kAutoSlot if at least minIntervalSeconds of play passed since the last
    // autosave (or none was made yet). True if it saved.
    bool autosave(Scene& scene, double minIntervalSeconds = 60.0, const std::string& summary = {},
                  SaveOptions options = {});

    // Lower level: write data as it is (meta.timestamp 0 = now) / read and check a slot.
    SaveResult write(const std::string& slot, SaveData data);
    // The same on a worker, for a save in the middle of play: the disk takes a frame's time. Whatever else is done
    // with a slot, the next write too, waits until it is there. What goes wrong is logged, and settle() returns it.
    void writeLater(const std::string& slot, SaveData data, JobSystem& jobs);
    SaveResult settle() const; // waits for the last writeLater(); what became of it
    SaveResult read(const std::string& slot, SaveData& out) const;
    // Only the slot's meta data (summary, timestamp, play time) for a load menu.
    SaveResult readMeta(const std::string& slot, SaveMeta& out) const;

    bool exists(const std::string& slot) const;
    // The save, its thumbnail, its backup and a set-aside damaged file; false if there
    // was no save.
    bool remove(const std::string& slot);
    // Puts <slot>.save.bak (the slot's previous readable save) back as the slot; the
    // current file, if any, goes to <slot>.save.corrupt when it doesn't load, else it
    // is dropped. Error if there is no backup or it doesn't load.
    SaveResult restoreBackup(const std::string& slot);
    bool hasBackup(const std::string& slot) const;
    // Every readable slot, newest first (ties by name). Unreadable files are skipped;
    // their problems are appended to `problems` if given (and logged).
    std::vector<SaveMeta> list(std::vector<std::string>* problems = nullptr) const;
    std::string pathOf(const std::string& slot) const; // <dir>/<slot>.save
    static bool validSlotName(const std::string& slot);

    // --- Deferred (scripts, mid-frame code) ---
    // Several slots can be asked for in one frame; asking for one twice keeps the later request.
    void requestSave(const std::string& slot, const std::string& summary = {}, SaveOptions options = {});
    void requestLoad(const std::string& slot);
    void cancelLoadRequest() { m_pendingLoad.reset(); }
    bool hasRequests() const { return !m_pendingSaves.empty() || m_pendingLoad.has_value(); }
    // Runs the requests on the application's current scene (the Application calls
    // this at the end of every frame). A save request runs before a load request.
    void processRequests(Application& app);
    // The same on a given scene, without switching scenes (tests, tools).
    void processRequests(Scene& scene);

    // What the last save / load did, for a toast: "Saved quicksave", "Load failed: ...".
    const std::string& lastMessage() const { return m_lastMessage; }
    // Increases with every save or load attempt (success or not), so UI can notice one.
    u64 messageSerial() const { return m_messageSerial; }

private:
    std::string resolveDirectory() const;
    SaveResult check(const SaveData& data) const;
    static SaveResult writeFile(const std::string& dir, const std::string& slot, SaveData data);
    void note(std::string message);

    std::string m_org, m_app;
    mutable std::string m_dir;
    mutable bool m_dirResolved = false;
    int m_gameVersion = 0;
    int m_oldestLoadable = 0;
    SerializeContext m_ctx;
    std::function<void(const std::string&)> m_thumbnail;
    bool m_thumbnailsEnabled = true;
    SaveGlobals m_globals;
    double m_playTime = 0.0;
    std::optional<double> m_lastAutosave;
    struct PendingSave {
        std::string slot, summary;
        SaveOptions options;
    };
    std::vector<PendingSave> m_pendingSaves; // at most one per slot
    std::optional<std::string> m_pendingLoad;
    std::string m_lastMessage;
    u64 m_messageSerial = 0;
    mutable AheadJob m_writing; // writeLater()
    std::shared_ptr<SaveResult> m_written;
};

} // namespace sd
