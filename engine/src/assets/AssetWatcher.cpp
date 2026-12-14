#include "assets/AssetWatcher.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include "core/Profile.h"
#include <algorithm>
#include <system_error>

namespace sd {

namespace {
// Modification time, or false if the file can't be read (missing, mid-rename).
bool stampOf(const std::filesystem::path& file, std::filesystem::file_time_type& out) {
    std::error_code ec;
    auto t = std::filesystem::last_write_time(file, ec);
    if (ec) return false;
    out = t;
    return true;
}
} // namespace

std::filesystem::path AssetWatcher::resolve(const std::string& path) {
    std::filesystem::path p(path);
    if (p.is_absolute()) return p.lexically_normal();
    return std::filesystem::path(assets::path(path)).lexically_normal();
}

WatchId AssetWatcher::add(const std::string& path, std::function<void()> onChange, std::weak_ptr<const void> owner,
                          bool hasOwner) {
    if (path.empty() || !onChange) return kNullWatch;
    Watch w;
    w.id = m_nextId++;
    w.file = resolve(path);
    w.exists = stampOf(w.file, w.stamp);
    w.hasOwner = hasOwner;
    w.owner = std::move(owner);
    w.onChange = std::move(onChange);
    m_watches.push_back(std::move(w));
    return m_watches.back().id;
}

WatchId AssetWatcher::watch(const std::string& path, std::function<void()> onChange) {
    return add(path, std::move(onChange), {}, false);
}

WatchId AssetWatcher::watch(const std::string& path, std::function<void()> onChange, std::weak_ptr<const void> owner) {
    return add(path, std::move(onChange), std::move(owner), true);
}

void AssetWatcher::unwatch(WatchId id) {
    for (Watch& w : m_watches)
        if (w.id == id) w.dead = true;
    if (!m_polling) std::erase_if(m_watches, [](const Watch& w) { return w.dead; });
}

void AssetWatcher::clear() {
    for (Watch& w : m_watches) w.dead = true;
    if (!m_polling) m_watches.clear();
}

size_t AssetWatcher::size() const {
    return static_cast<size_t>(std::count_if(m_watches.begin(), m_watches.end(), [](const Watch& w) {
        return !w.dead && !(w.hasOwner && w.owner.expired());
    }));
}

void AssetWatcher::update(double dt) {
    if (!m_enabled) return;
    m_elapsed += dt;
    if (m_elapsed < m_interval) return;
    m_elapsed = 0.0;
    poll();
}

void AssetWatcher::poll() {
    if (m_polling) return; // a callback called poll()
    SD_PROFILE_SCOPE("Hot reload poll");
    m_polling = true;
    std::vector<std::filesystem::path> logged;
    // Index loop: callbacks may add watches (the vector can grow and move).
    const size_t count = m_watches.size();
    for (size_t i = 0; i < count; ++i) {
        if (m_watches[i].dead) continue;
        if (m_watches[i].hasOwner && m_watches[i].owner.expired()) {
            m_watches[i].dead = true;
            continue;
        }
        std::filesystem::file_time_type stamp{};
        const bool exists = stampOf(m_watches[i].file, stamp);
        Watch& w = m_watches[i];
        if (!exists) {
            w.exists = false; // deleted or being replaced: wait for it to come back
            continue;
        }
        if (w.exists && stamp == w.stamp) continue;
        w.exists = true;
        w.stamp = stamp;
        if (std::find(logged.begin(), logged.end(), w.file) == logged.end()) {
            SD_INFO("Hot reload: '{}' changed", w.file.generic_string());
            logged.push_back(w.file);
        }
        std::function<void()> fn = w.onChange; // copy: the callback may add watches
        fn();
    }
    m_polling = false;
    std::erase_if(m_watches, [](const Watch& w) { return w.dead; });
}

} // namespace sd
