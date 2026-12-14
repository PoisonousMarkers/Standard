#pragma once
// Profiling: named CPU scopes, frame marks and plots.
//
//   void Level::fixedUpdate(float dt) {
//       SD_PROFILE_FUNCTION();                      // zone named after the function
//       { SD_PROFILE_SCOPE("AI"); updateEnemies(dt); }
//       SD_PROFILE_PLOT("Enemies", double(m_enemies.size()));
//   }
//
// Every scope always feeds sd::ProfileStats, a small built-in timer whose per-frame
// totals the F3 overlay shows. With the CMake option SD_PROFILE=ON the same scopes
// also become Tracy zones (connect the Tracy GUI to the running game); with it OFF
// nothing from Tracy is compiled in. SD_PROFILE_FRAME() is called by the Application
// once per frame. Names must be string literals (or otherwise outlive the program).
#include "core/Types.h"
#include <array>
#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#if defined(SD_PROFILE_TRACY)
#include <tracy/Tracy.hpp>
#endif

namespace sd {

// Per-frame CPU time of named scopes, kept for the last kHistory frames.
// Not thread-safe: record scopes from the main thread only.
class ProfileStats {
public:
    static constexpr size_t kHistory = 120; // frames (2 s at 60 fps)

    struct Entry {
        const char* name = "";
        double lastMs = 0.0;    // total in the last finished frame
        double averageMs = 0.0; // mean per-frame total over the history
        double maxMs = 0.0;     // worst frame in the history
        u32 lastCalls = 0;      // times the scope ran in the last finished frame
    };

    // The instance the SD_PROFILE_* macros and the Application use.
    static ProfileStats& global();

    // Add time to a scope in the current frame.
    void add(const char* name, double seconds);
    // Close the current frame: every known scope pushes its total (0 if it did
    // not run) into its ring buffer.
    void endFrame();

    // Scopes sorted by averageMs, largest first; at most `count` (0 = all).
    std::vector<Entry> top(size_t count = 0) const;
    // One scope by name; zeros if it never ran.
    Entry find(std::string_view name) const;
    u64 frames() const { return m_frames; }

    // Off: scopes cost a branch and record nothing.
    void setEnabled(bool on) { m_enabled = on; }
    bool enabled() const { return m_enabled; }
    void clear();

private:
    struct Slot {
        const char* name = "";
        std::string key;
        double current = 0.0; // seconds so far this frame
        u32 calls = 0;
        u32 lastCalls = 0;
        std::array<float, kHistory> history{}; // ms per frame
        size_t filled = 0;                       // valid history entries
        size_t head = 0;                         // next write position
    };
    Slot& slot(const char* name);
    static Entry summarize(const Slot& s);

    std::vector<Slot> m_slots;
    u64 m_frames = 0;
    bool m_enabled = true;
};

// True on JobSystem worker threads (core/Jobs.h). ProfileStats is main-thread only,
// so scopes there record nothing (they still become Tracy zones with SD_PROFILE=ON).
inline thread_local bool tl_profileWorkerThread = false;

// RAII timer that adds its lifetime to ProfileStats::global(). Use SD_PROFILE_SCOPE.
class ProfileScope {
public:
    explicit ProfileScope(const char* name) : m_name(name) {
        if (!tl_profileWorkerThread && ProfileStats::global().enabled()) {
            m_active = true;
            m_start = std::chrono::steady_clock::now();
        }
    }
    ~ProfileScope() {
        if (m_active) {
            std::chrono::duration<double> d = std::chrono::steady_clock::now() - m_start;
            ProfileStats::global().add(m_name, d.count());
        }
    }
    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    const char* m_name;
    std::chrono::steady_clock::time_point m_start{};
    bool m_active = false;
};

} // namespace sd

#define SD_PROFILE_CONCAT_(a, b) a##b
#define SD_PROFILE_CONCAT(a, b) SD_PROFILE_CONCAT_(a, b)

#if defined(SD_PROFILE_TRACY)
#define SD_PROFILE_SCOPE(name)                                                         \
    ZoneNamedN(SD_PROFILE_CONCAT(sdTracyZone_, __LINE__), name, true);                 \
    ::sd::ProfileScope SD_PROFILE_CONCAT(sdProfileScope_, __LINE__)(name)
#define SD_PROFILE_FUNCTION()                                                          \
    ZoneNamed(SD_PROFILE_CONCAT(sdTracyZone_, __LINE__), true);                        \
    ::sd::ProfileScope SD_PROFILE_CONCAT(sdProfileScope_, __LINE__)(__func__)
#define SD_PROFILE_FRAME()                                                             \
    do {                                                                               \
        FrameMark;                                                                     \
        ::sd::ProfileStats::global().endFrame();                                       \
    } while (0)
#define SD_PROFILE_PLOT(name, value) TracyPlot(name, static_cast<double>(value))
#else
#define SD_PROFILE_SCOPE(name) ::sd::ProfileScope SD_PROFILE_CONCAT(sdProfileScope_, __LINE__)(name)
#define SD_PROFILE_FUNCTION() ::sd::ProfileScope SD_PROFILE_CONCAT(sdProfileScope_, __LINE__)(__func__)
#define SD_PROFILE_FRAME() ::sd::ProfileStats::global().endFrame()
#define SD_PROFILE_PLOT(name, value) ((void)sizeof(value))
#endif
