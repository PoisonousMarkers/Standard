#include "save/SaveSystem.h"
#include "app/Application.h"
#include "app/Scene.h"
#include "core/Log.h"
#include "core/WallClock.h"
#include "scene/SceneRegistry.h"
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

namespace sd {

namespace fs = std::filesystem;

namespace {
constexpr const char* kExtension = ".save";

bool readFile(const std::string& path, std::string& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::stringstream text;
    text << file.rdbuf();
    out = text.str();
    return static_cast<bool>(file) || file.eof();
}

// The file is a save this engine can read the meta data of (what a backup must be).
bool readableSave(const std::string& path) {
    std::string text;
    if (!readFile(path, text)) return false;
    const Json j = Json::parse(text, nullptr, false);
    SaveMeta meta;
    return !j.is_discarded() && saveMetaFromJson(j, meta).ok();
}

constexpr const char* kBackup = ".bak";
constexpr const char* kCorrupt = ".corrupt";

// Copies next to `to` and renames over it: a full disk leaves what was there before.
bool replaceWithCopy(const std::string& from, const std::string& to, std::error_code& ec) {
    const std::string temp = to + ".tmp";
    fs::copy_file(from, temp, fs::copy_options::overwrite_existing, ec);
    if (!ec) fs::rename(temp, to, ec);
    if (!ec) return true;
    std::error_code ignored;
    fs::remove(temp, ignored);
    return false;
}
} // namespace

SaveSystem::SaveSystem(std::string organization, std::string application)
    : m_org(std::move(organization)), m_app(std::move(application)) {}

SaveSystem::SaveSystem(std::string directory) : m_dir(std::move(directory)), m_dirResolved(true) {
    if (!m_dir.empty() && m_dir.back() != '/' && m_dir.back() != '\\') m_dir += '/';
}

std::string SaveSystem::resolveDirectory() const {
    if (m_dirResolved) return m_dir;
    m_dirResolved = true;
    if (char* pref = SDL_GetPrefPath(m_org.c_str(), m_app.c_str())) {
        m_dir = std::string(pref) + "saves/";
        SDL_free(pref);
    } else {
        SD_ERROR("Saves: no preferences folder for '{}/{}': {}", m_org, m_app, SDL_GetError());
    }
    return m_dir;
}

const std::string& SaveSystem::directory() const {
    resolveDirectory();
    return m_dir;
}

void SaveSystem::setGameVersion(int version, int oldestLoadable) {
    m_gameVersion = version;
    m_oldestLoadable = std::min(oldestLoadable, version);
}

bool SaveSystem::validSlotName(const std::string& slot) {
    if (slot.empty() || slot.size() > 64) return false;
    return std::all_of(slot.begin(), slot.end(),
                       [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'; });
}

std::string SaveSystem::pathOf(const std::string& slot) const { return resolveDirectory() + slot + kExtension; }

void SaveSystem::note(std::string message) {
    m_lastMessage = std::move(message);
    m_messageSerial++;
}

SaveResult SaveSystem::check(const SaveData& data) const {
    SaveResult r;
    if (data.meta.gameVersion > m_gameVersion)
        r.error = "the save is from a newer version of the game (" + std::to_string(data.meta.gameVersion) + " > " +
                  std::to_string(m_gameVersion) + ")";
    else if (data.meta.gameVersion < m_oldestLoadable)
        r.error = "the save is from an old version of the game that can no longer be loaded (" +
                  std::to_string(data.meta.gameVersion) + " < " + std::to_string(m_oldestLoadable) + ")";
    return r;
}

// --- Writing and reading ------------------------------------------------------------

SaveResult SaveSystem::write(const std::string& slot, SaveData data) {
    settle();
    return writeFile(resolveDirectory(), slot, std::move(data));
}

void SaveSystem::writeLater(const std::string& slot, SaveData data, JobSystem& jobs) {
    settle();
    m_written = std::make_shared<SaveResult>();
    m_writing.start(&jobs, [out = m_written, dir = resolveDirectory(), slot, data = std::make_shared<SaveData>(std::move(data))] {
        try {
            *out = writeFile(dir, slot, std::move(*data));
        } catch (const std::exception& e) {
            out->error = e.what();
        }
        if (!*out) SD_ERROR("Save to slot '{}' failed: {}", slot, out->error);
    });
}

SaveResult SaveSystem::settle() const {
    m_writing.finish();
    return m_written ? *m_written : SaveResult{};
}

SaveResult SaveSystem::writeFile(const std::string& dir, const std::string& slot, SaveData data) {
    SaveResult r;
    if (!validSlotName(slot)) {
        r.error = "invalid slot name '" + slot + "' (use letters, digits, '-' and '_')";
        return r;
    }
    if (dir.empty()) {
        r.error = "no folder to save in";
        return r;
    }
    data.meta.slot = slot;
    if (data.meta.timestamp == 0) data.meta.timestamp = wallClockSeconds();
    std::error_code ec;
    fs::create_directories(dir, ec);

    const std::string path = dir + slot + kExtension;
    const std::string temp = path + ".tmp";
    std::string text;
    try {
        text = saveDataToString(data);
    } catch (const std::exception& ex) {
        r.error = std::string("can't encode the save: ") + ex.what();
        return r;
    }
    // Write next to the target and rename over it: the old save survives any failure.
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (file) file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.close();
        if (!file) {
            r.error = "can't write '" + temp + "'";
            fs::remove(temp, ec);
            return r;
        }
    }
    // Only now, with the new save safely written, the old one becomes the backup (a damaged one
    // is set aside instead).
    if (fs::is_regular_file(path, ec)) {
        if (!replaceWithCopy(path, path + (readableSave(path) ? kBackup : kCorrupt), ec))
            SD_WARN("Saves: can't keep a backup of '{}': {}", path, ec.message());
        ec.clear();
    }
    fs::rename(temp, path, ec);
    if (ec) {
        r.error = "can't replace '" + path + "': " + ec.message();
        fs::remove(temp, ec);
    }
    return r;
}

SaveResult SaveSystem::read(const std::string& slot, SaveData& out) const {
    settle();
    SaveResult r;
    if (!validSlotName(slot)) {
        r.error = "invalid slot name '" + slot + "'";
        return r;
    }
    std::string text;
    if (!readFile(pathOf(slot), text)) {
        r.error = "no save in slot '" + slot + "'";
        return r;
    }
    SaveData data;
    if (r = saveDataFromString(text, data); !r) {
        r.error = slot + ": " + r.error;
        return r;
    }
    if (r = check(data); !r) {
        r.error = slot + ": " + r.error;
        return r;
    }
    out = std::move(data);
    return r;
}

SaveResult SaveSystem::readMeta(const std::string& slot, SaveMeta& out) const {
    settle();
    SaveResult r;
    std::string text;
    if (!validSlotName(slot)) r.error = "invalid slot name '" + slot + "'";
    else if (!readFile(pathOf(slot), text)) r.error = "no save in slot '" + slot + "'";
    if (!r) return r;
    const Json j = Json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        r.error = slot + ": the save is not valid JSON (damaged file?)";
        return r;
    }
    SaveMeta meta;
    if (r = saveMetaFromJson(j, meta); !r) return r;
    meta.slot = slot;
    out = std::move(meta);
    return r;
}

bool SaveSystem::exists(const std::string& slot) const {
    settle();
    std::error_code ec;
    return validSlotName(slot) && fs::is_regular_file(pathOf(slot), ec);
}

bool SaveSystem::remove(const std::string& slot) {
    settle();
    if (!validSlotName(slot)) return false;
    std::error_code ec;
    const bool removed = fs::remove(pathOf(slot), ec);
    fs::remove(resolveDirectory() + slot + ".png", ec);
    fs::remove(pathOf(slot) + kBackup, ec);
    fs::remove(pathOf(slot) + kCorrupt, ec);
    return removed;
}

bool SaveSystem::hasBackup(const std::string& slot) const {
    settle();
    std::error_code ec;
    return validSlotName(slot) && fs::is_regular_file(pathOf(slot) + kBackup, ec);
}

SaveResult SaveSystem::restoreBackup(const std::string& slot) {
    SaveResult r;
    if (!hasBackup(slot)) {
        r.error = validSlotName(slot) ? "no backup of slot '" + slot + "'" : "invalid slot name '" + slot + "'";
        return r;
    }
    const std::string path = pathOf(slot);
    if (!readableSave(path + kBackup)) {
        r.error = "the backup of '" + slot + "' is damaged";
        SD_ERROR("{}", r.error);
        return r;
    }
    std::error_code ec;
    if (fs::is_regular_file(path, ec) && !readableSave(path)) replaceWithCopy(path, path + kCorrupt, ec);
    ec.clear();
    if (!replaceWithCopy(path + kBackup, path, ec)) r.error = "can't restore the backup of '" + slot + "': " + ec.message();
    if (r) SD_INFO("Restored the backup of slot '{}'", slot);
    else SD_ERROR("{}", r.error);
    return r;
}

std::vector<SaveMeta> SaveSystem::list(std::vector<std::string>* problems) const {
    settle();
    std::vector<SaveMeta> out;
    const std::string dir = resolveDirectory();
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) return out;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::directory_entry& entry = *it;
        std::error_code fileEc;
        const fs::path& p = entry.path();
        if (p.extension() != kExtension || !entry.is_regular_file(fileEc)) continue;
        const std::string slot = p.stem().string();
        if (!validSlotName(slot)) continue;
        std::string text, error;
        SaveMeta meta;
        if (!readFile(p.string(), text)) {
            error = "can't read the file";
        } else {
            const Json j = Json::parse(text, nullptr, false);
            if (j.is_discarded()) error = "the save is not valid JSON (damaged file?)";
            else if (SaveResult r = saveMetaFromJson(j, meta); !r) error = r.error;
            else {
                SaveData probe;
                probe.meta = meta;
                if (SaveResult c = check(probe); !c) error = c.error;
            }
        }
        if (!error.empty()) {
            SD_WARN("Saves: skipping slot '{}': {}", slot, error);
            if (problems) problems->push_back(slot + ": " + error);
            continue;
        }
        meta.slot = slot; // the file name wins over what is inside
        out.push_back(std::move(meta));
    }
    std::sort(out.begin(), out.end(), [](const SaveMeta& a, const SaveMeta& b) {
        if (a.timestamp != b.timestamp) return a.timestamp > b.timestamp;
        return a.slot < b.slot;
    });
    return out;
}

// --- Scenes -------------------------------------------------------------------------

SaveResult SaveSystem::save(const std::string& slot, Scene& scene, const std::string& summary, SaveOptions options) {
    SaveResult r;
    if (!validSlotName(slot)) {
        r.error = "invalid slot name '" + slot + "'";
    } else {
        SaveData data = options.world ? captureScene(scene, m_ctx) : captureSceneData(scene);
        data.meta.gameVersion = m_gameVersion;
        data.meta.playTime = m_playTime;
        if (!summary.empty()) data.meta.summary = summary;
        data.globals = m_globals;
        const bool thumbnail = m_thumbnail && m_thumbnailsEnabled && options.thumbnail;
        if (thumbnail) data.meta.thumbnail = slot + ".png";
        r = write(slot, std::move(data));
        if (r && thumbnail) m_thumbnail(resolveDirectory() + slot + ".png");
    }
    if (r) SD_INFO("Saved slot '{}'", slot);
    else SD_ERROR("Save to slot '{}' failed: {}", slot, r.error);
    note(r ? "Saved " + slot : "Save failed: " + r.error);
    return r;
}

SaveResult SaveSystem::load(const std::string& slot, Scene& scene) {
    SaveData data;
    SaveResult r = read(slot, data);
    if (r) {
        // Before the restore, so Scene::onLoad and the scripts' onLoad(self) see them.
        SaveGlobals oldGlobals = std::move(m_globals);
        const double oldPlayTime = m_playTime;
        m_globals = data.globals;
        m_playTime = data.meta.playTime;
        r = restoreScene(scene, data, m_ctx);
        if (!r) {
            m_globals = std::move(oldGlobals);
            m_playTime = oldPlayTime;
        }
    }
    if (r) {
        m_lastAutosave = m_playTime;
        SD_INFO("Loaded slot '{}'", slot);
    } else {
        SD_ERROR("Load of slot '{}' failed: {}", slot, r.error);
    }
    note(r ? "Loaded " + slot : "Load failed: " + r.error);
    return r;
}

bool SaveSystem::autosave(Scene& scene, double minIntervalSeconds, const std::string& summary, SaveOptions options) {
    // Play time that went back is a new game: its first autosave is due.
    if (m_lastAutosave && m_playTime >= *m_lastAutosave && m_playTime - *m_lastAutosave < minIntervalSeconds) return false;
    m_lastAutosave = m_playTime;
    return save(kAutoSlot, scene, summary, options).ok();
}

// --- Deferred -----------------------------------------------------------------------

void SaveSystem::requestSave(const std::string& slot, const std::string& summary, SaveOptions options) {
    // One per slot: the last request for a slot wins, others are all written.
    std::erase_if(m_pendingSaves, [&](const PendingSave& p) { return p.slot == slot; });
    m_pendingSaves.push_back({slot, summary, options});
}

void SaveSystem::requestLoad(const std::string& slot) { m_pendingLoad = slot; }

void SaveSystem::processRequests(Scene& scene) {
    for (const PendingSave& p : std::exchange(m_pendingSaves, {})) save(p.slot, scene, p.summary, p.options);
    if (m_pendingLoad) {
        const std::string slot = *m_pendingLoad;
        m_pendingLoad.reset();
        load(slot, scene);
    }
}

void SaveSystem::processRequests(Application& app) {
    if (!hasRequests() || !app.scene()) return;
    for (const PendingSave& p : std::exchange(m_pendingSaves, {})) save(p.slot, *app.scene(), p.summary, p.options);
    if (m_pendingLoad) {
        const std::string slot = *m_pendingLoad;
        m_pendingLoad.reset();
        // A save from another (registered) scene switches to that scene first.
        SaveData data;
        if (SaveResult r = read(slot, data); !r) {
            SD_ERROR("Load of slot '{}' failed: {}", slot, r.error);
            note("Load failed: " + r.error);
            return;
        }
        const std::string& wanted = data.meta.sceneName;
        if (!wanted.empty() && wanted != app.scene()->name && isSceneRegistered(wanted))
            app.replaceSceneNow(createScene(wanted));
        load(slot, *app.scene());
    }
}

} // namespace sd
