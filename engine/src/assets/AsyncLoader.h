#pragma once
// Asynchronous asset loading without touching the GPU: the slow CPU part (file read,
// image decode, glTF parse) runs on a JobSystem worker, the result is handed to the
// main thread and "uploaded" there within a per-frame budget (bytes and ms), so a
// burst of loads spreads over several frames.
//
// The Renderer uses it for loadModelAsync / loadTextureAsync (render/Renderer.h); it
// is GPU-free so games and tests can use it for their own asset types:
//
//   std::unordered_map<std::string, std::weak_ptr<Sound>> cache;
//   Ref<Sound> s = loader.load<Sound, SoundData>(cache, "sfx/boom.wav",
//       [] { return std::make_shared<Sound>(); },                  // placeholder, now
//       [] { return decodeWav("sfx/boom.wav"); },                  // worker: optional<SoundData>
//       [](Sound& s, SoundData* d) { if (d) s.upload(*d); },       // main thread (d null on failure)
//       [](const SoundData& d) { return d.bytes.size(); });        // size for the budget
//
// The same key loads once: while it is in flight, or while anything still holds the
// returned object, load() returns that same object. finish(key) completes one load
// right away (the synchronous APIs use it when asked for an asset that is still
// loading). Without a JobSystem everything happens inside load().
//
// Not more is decoded ahead than update() gets rid of in a few frames: what has been decoded lies in memory until it
// is uploaded, and a scene can ask for a gigabyte at once.
#include "core/Jobs.h"
#include "core/Types.h"
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sd {

// Per-frame numbers for HUDs and budget tuning.
struct AssetLoadStats {
    size_t decoding = 0;          // loads whose worker part is queued or running
    size_t waitingForUpload = 0;  // decoded, waiting for update()
    u64 uploadedBytesLastFrame = 0;
    double uploadMsLastFrame = 0.0;
    size_t uploadsLastFrame = 0;
    u64 budgetBytes = 0;          // per frame (0 = unlimited)
    double budgetMs = 0.0;        // per frame (0 = unlimited)
    u64 totalLoaded = 0;          // uploads run since construction
    u64 totalFailed = 0;
};

class AsyncLoader {
public:
    // What a worker hands back: the size to charge against the budget and the
    // main-thread step.
    struct Decoded {
        u64 bytes = 0;
        bool failed = false;
        std::function<void()> upload;
    };

    explicit AsyncLoader(JobSystem* jobs = nullptr) : m_jobs(jobs) {}
    ~AsyncLoader();
    AsyncLoader(const AsyncLoader&) = delete;
    AsyncLoader& operator=(const AsyncLoader&) = delete;

    void setJobSystem(JobSystem* jobs) { m_jobs = jobs; }
    JobSystem* jobSystem() const { return m_jobs; }
    // Per-frame upload budget; at least one upload runs per update() whatever the size.
    // 0 = unlimited. Default: 24 MiB and 4 ms.
    void setBudget(u64 bytesPerFrame, double msPerFrame);
    // Decoding pauses while this much waits to be uploaded (0 = never). Default: 96 MiB.
    void setAhead(u64 bytes) { m_ahead = bytes; }

    // Starts a load unless `key` is already in flight (then returns false). `decode`
    // runs on a worker; the Decoded::upload it returns runs on the main thread.
    bool request(const std::string& key, std::function<Decoded()> decode);
    bool inFlight(const std::string& key) const;
    // Completes one in-flight load now (waits for its worker part, then uploads).
    // False if `key` is not in flight.
    bool finish(const std::string& key);
    // Completes every load now.
    void finishAll();
    // Main thread, once per frame: runs decoded uploads in request order within the
    // budget. Returns how many ran.
    size_t update();
    size_t inFlightCount() const;

    AssetLoadStats stats() const;

    // Cached, deduplicated typed load (see the top of this file).
    // `cache` must live as long as its loads are in flight.
    template <typename T, typename Data>
    Ref<T> load(std::unordered_map<std::string, std::weak_ptr<T>>& cache, const std::string& key,
                const std::function<Ref<T>()>& placeholder, std::function<std::optional<Data>()> decode,
                std::function<void(T&, Data*)> upload, std::function<u64(const Data&)> bytes) {
        if (auto it = cache.find(key); it != cache.end())
            if (Ref<T> alive = it->second.lock()) return alive;
        Ref<T> object = placeholder();
        if (!object) return nullptr;
        cache[key] = object;
        std::weak_ptr<T> weak = object;
        request(key, [weak, &cache, key, decode = std::move(decode), upload = std::move(upload), bytes = std::move(bytes)]() {
            Decoded out;
            std::optional<Data> data = decode();
            out.failed = !data;
            auto shared = data ? std::make_shared<Data>(std::move(*data)) : nullptr;
            out.bytes = shared && bytes ? bytes(*shared) : 0;
            out.upload = [weak, &cache, key, shared, upload] {
                Ref<T> target = weak.lock();
                if (!target) // let go of while it loaded, and perhaps asked for again since: that one waits for this load
                    if (const auto it = cache.find(key); it != cache.end()) target = it->second.lock();
                if (target) upload(*target, shared.get());
            };
            return out;
        });
        return object;
    }

private:
    struct Entry {
        std::function<Decoded()> decode; // empty once somebody has begun with it
        JobHandle job;
        bool decoded = false;
        Decoded result;
        u64 order = 0;
    };
    void runUpload(const std::string& key, Decoded& result);
    void begin(); // hands waiting loads to the workers, as many as there is room for
    void work(const std::string& key, const std::function<Decoded()>& decode); // any thread

    JobSystem* m_jobs = nullptr;
    mutable std::mutex m_mutex;
    std::unordered_map<std::string, Entry> m_entries; // in flight
    std::vector<std::string> m_ready;                 // decoded, in completion order
    std::deque<std::string> m_waiting;                // not begun, in request order; may name ones finish() has taken
    u64 m_ahead = 96ull << 20, m_readyBytes = 0;
    size_t m_working = 0;
    u64 m_nextOrder = 0;
    u64 m_budgetBytes = 24ull << 20;
    double m_budgetMs = 4.0;
    AssetLoadStats m_stats;
};

} // namespace sd
