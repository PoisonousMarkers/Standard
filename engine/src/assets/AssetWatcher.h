#pragma once
// Asset hot reload: polls the modification time of watched files and calls back
// when one changes. Plain std::filesystem polling (about twice a second), no OS
// file watchers.
//
//   app.assetWatcher().watch("dialogue/intro.json", [this] { reloadDialogue(); });
//
// Renderer::loadTexture and Renderer::loadModel register their files on their own,
// so edited textures and glTF models are swapped in place (existing TextureRef /
// ModelRef holders see the new data). The Application owns one watcher and
// updates it once per frame, before the scene's fixed steps; on by default in
// Debug builds (AppConfig::hotReload), toggled at runtime with setEnabled.
#include "core/Types.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sd {

using WatchId = u64;
inline constexpr WatchId kNullWatch = 0;

class AssetWatcher {
public:
    AssetWatcher() = default;
    AssetWatcher(const AssetWatcher&) = delete;
    AssetWatcher& operator=(const AssetWatcher&) = delete;

    // Call onChange (from update/poll, on the calling thread) each time the file's
    // modification time changes. A relative path is resolved against the assets
    // folder (assets::path); an absolute one is used as is. A file that is missing
    // is not an error: it fires once it appears again. Several watches on one file
    // are fine; each fires.
    WatchId watch(const std::string& path, std::function<void()> onChange);
    // Same, but the watch removes itself once `owner` has expired (used for cached
    // textures and models, so dropped assets stop being polled).
    WatchId watch(const std::string& path, std::function<void()> onChange, std::weak_ptr<const void> owner);
    // Unknown ids are ignored. Safe to call from inside a callback.
    void unwatch(WatchId id);
    void clear();

    // Advance the poll timer by dt seconds; polls when the interval has passed.
    void update(double dt);
    // Check every file now (ignores the interval and the enabled flag).
    void poll();

    // While disabled, update() does nothing; changes made meanwhile are picked up
    // on the first poll after enabling again.
    void setEnabled(bool on) { m_enabled = on; }
    bool enabled() const { return m_enabled; }
    void setInterval(double seconds) { m_interval = seconds; }
    double interval() const { return m_interval; }

    size_t size() const; // live watches
    // The absolute path a watch path resolves to (see watch()).
    static std::filesystem::path resolve(const std::string& path);

private:
    struct Watch {
        WatchId id = kNullWatch;
        std::filesystem::path file;
        std::filesystem::file_time_type stamp{};
        bool exists = false;
        bool hasOwner = false;
        std::weak_ptr<const void> owner;
        std::function<void()> onChange;
        bool dead = false;
    };
    WatchId add(const std::string& path, std::function<void()> onChange, std::weak_ptr<const void> owner, bool hasOwner);

    std::vector<Watch> m_watches;
    WatchId m_nextId = 1;
    double m_interval = 0.5;
    double m_elapsed = 0.0;
    bool m_enabled = true;
    bool m_polling = false;
};

} // namespace sd
