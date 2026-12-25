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
//
// ProfileRecorder (off until something turns it on, e.g. the editor's Profiler panel)
// keeps the nested scopes of each of the last kFrames frames: what ran inside what,
// when and for how long, for a frame-by-frame view. Off, a scope costs one branch more.
#include "core/Types.h"
#include <array>
#include <chrono>
#include <string>
#include <string_view>
#include <thread>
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
    // From one endFrame() to the next: the frame that the entries' lastMs belong to.
    double lastFrameMs() const { return m_lastFrameMs; }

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
    double m_lastFrameMs = 0.0;
    std::chrono::steady_clock::time_point m_frameStart = std::chrono::steady_clock::now();
    bool m_enabled = true;
};

// GPU time of one render pass in a frame (render/GpuTimer.h measures them; the renderer
// attaches them to the ProfileRecorder frame they belong to). cpuMs is the time the CPU
// spent recording the pass's commands.
struct GpuPassTime {
    const char* name = ""; // a literal
    float gpuMs = 0.0f;
    float cpuMs = 0.0f;
};

// Nested scope timings per frame, for a frame-by-frame profiler view (the editor's
// Profiler panel). Records the scopes of one thread: the one that called setEnabled(true)
// (the main thread); scopes on other threads are left out. A ring buffer keeps the
// last kFrames finished frames. Off by default.
class ProfileRecorder {
public:
    static constexpr size_t kFrames = 300;

    struct Zone {
        const char* name = "";
        float startMs = 0.0f; // from the start of the frame
        float ms = 0.0f;      // duration
        int depth = 0;        // 0 = not inside another recorded scope
        int parent = -1;      // index in Frame::zones, -1 at depth 0
    };
    struct Frame {
        u64 index = 0;           // frames since the recorder was created (endFrame calls)
        float ms = 0.0f;         // CPU time from one endFrame to the next
        std::vector<Zone> zones; // in the order the scopes started (a parent before its children)
        float gpuMs = -1.0f;     // GPU time of the frame's render passes (< 0: not measured)
        std::vector<GpuPassTime> gpuPasses; // per pass, in submission order
    };

    static ProfileRecorder& global();

    // On: records from the calling thread from now on. Off: keeps what was recorded.
    void setEnabled(bool on);
    bool enabled() const { return m_enabled; }

    // Called by ProfileScope. begin returns the zone's index (-1: not recorded).
    int begin(const char* name);
    void end(int zone);
    // Closes the frame being recorded (SD_PROFILE_FRAME calls it); scopes still open
    // are cut at this point.
    void endFrame();

    // The Frame::index the frame being recorded now will get.
    u64 recordingIndex() const { return m_frames + 1; }
    // GPU timings arrive a frame or two late: attach them to the frame with this index (the
    // one being recorded, or a kept one). False if that frame isn't kept (or wasn't recorded).
    bool attachGpu(u64 index, float gpuMs, const std::vector<GpuPassTime>& passes);

    size_t frameCount() const { return m_count; }
    // 0 = the oldest kept frame, frameCount() - 1 = the newest.
    const Frame& frame(size_t i) const;
    const Frame* latest() const { return m_count ? &frame(m_count - 1) : nullptr; }
    void clear();

private:
    using Clock = std::chrono::steady_clock;
    float msSince(Clock::time_point t) const;

    bool m_enabled = false;
    std::thread::id m_owner{};
    Frame m_current;
    std::vector<int> m_stack; // open zones of the current frame
    Clock::time_point m_frameStart = Clock::now();
    std::vector<Frame> m_ring = std::vector<Frame>(kFrames);
    size_t m_head = 0;  // next slot to write
    size_t m_count = 0; // finished frames kept
    u64 m_frames = 0;
};

// The thread the program started on. ProfileStats is main-thread only, so scopes on any other thread (a JobSystem
// worker's, a std::thread's, std::async's) record nothing; they still become Tracy zones with SD_PROFILE=ON.
inline const std::thread::id kMainThread = std::this_thread::get_id();
inline bool onMainThread() { return std::this_thread::get_id() == kMainThread; }

// RAII timer that adds its lifetime to ProfileStats::global() (and ProfileRecorder::global()
// while it is on). Use SD_PROFILE_SCOPE.
class ProfileScope {
public:
    explicit ProfileScope(const char* name) : m_name(name) {
        if (ProfileRecorder& rec = ProfileRecorder::global(); rec.enabled()) m_zone = rec.begin(name);
        if (onMainThread() && ProfileStats::global().enabled()) {
            m_active = true;
            m_start = std::chrono::steady_clock::now();
        }
    }
    ~ProfileScope() {
        if (m_active) {
            std::chrono::duration<double> d = std::chrono::steady_clock::now() - m_start;
            ProfileStats::global().add(m_name, d.count());
        }
        if (m_zone >= 0) ProfileRecorder::global().end(m_zone);
    }
    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    const char* m_name;
    std::chrono::steady_clock::time_point m_start{};
    int m_zone = -1;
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
        ::sd::ProfileRecorder::global().endFrame();                                    \
    } while (0)
#define SD_PROFILE_PLOT(name, value) TracyPlot(name, static_cast<double>(value))
#else
#define SD_PROFILE_SCOPE(name) ::sd::ProfileScope SD_PROFILE_CONCAT(sdProfileScope_, __LINE__)(name)
#define SD_PROFILE_FUNCTION() ::sd::ProfileScope SD_PROFILE_CONCAT(sdProfileScope_, __LINE__)(__func__)
#define SD_PROFILE_FRAME()                                                             \
    do {                                                                               \
        ::sd::ProfileStats::global().endFrame();                                       \
        ::sd::ProfileRecorder::global().endFrame();                                    \
    } while (0)
#define SD_PROFILE_PLOT(name, value) ((void)sizeof(value))
#endif
