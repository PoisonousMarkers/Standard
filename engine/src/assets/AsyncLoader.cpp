#include "assets/AsyncLoader.h"
#include "core/Log.h"
#include "core/Profile.h"
#include <algorithm>
#include <chrono>

namespace sd {

AsyncLoader::~AsyncLoader() {
    // Worker parts refer to this loader: let them finish (their uploads are dropped).
    std::vector<JobHandle> jobs;
    {
        std::lock_guard lock(m_mutex);
        for (auto& [key, e] : m_entries) jobs.push_back(e.job);
    }
    if (m_jobs)
        for (const JobHandle& h : jobs) m_jobs->wait(h);
}

void AsyncLoader::setBudget(u64 bytesPerFrame, double msPerFrame) {
    m_budgetBytes = bytesPerFrame;
    m_budgetMs = msPerFrame;
}

bool AsyncLoader::request(const std::string& key, std::function<Decoded()> decode) {
    if (!m_jobs) {
        Decoded d = decode();
        runUpload(key, d);
        return true;
    }
    {
        std::lock_guard lock(m_mutex);
        if (m_entries.count(key)) return false;
        Entry& e = m_entries[key];
        e.order = m_nextOrder++;
    }
    JobHandle h = m_jobs->submit([this, key, decode = std::move(decode)] {
        SD_PROFILE_SCOPE("Asset decode");
        Decoded d;
        try {
            d = decode();
        } catch (const std::exception& ex) {
            SD_WARN("Async load of '{}' failed: {}", key, ex.what());
            d = Decoded{};
            d.failed = true;
        }
        std::lock_guard lock(m_mutex);
        auto it = m_entries.find(key);
        if (it == m_entries.end()) return;
        it->second.result = std::move(d);
        it->second.decoded = true;
        m_ready.push_back(key);
    });
    std::lock_guard lock(m_mutex);
    if (auto it = m_entries.find(key); it != m_entries.end()) it->second.job = h;
    return true;
}

bool AsyncLoader::inFlight(const std::string& key) const {
    std::lock_guard lock(m_mutex);
    return m_entries.count(key) != 0;
}

size_t AsyncLoader::inFlightCount() const {
    std::lock_guard lock(m_mutex);
    return m_entries.size();
}

void AsyncLoader::runUpload(const std::string& key, Decoded& result) {
    if (result.failed) {
        m_stats.totalFailed++;
        SD_WARN("Async load of '{}' failed", key);
    } else {
        m_stats.totalLoaded++;
    }
    if (result.upload) {
        SD_PROFILE_SCOPE("Asset upload");
        result.upload();
    }
}

bool AsyncLoader::finish(const std::string& key) {
    JobHandle job;
    {
        std::lock_guard lock(m_mutex);
        auto it = m_entries.find(key);
        if (it == m_entries.end()) return false;
        job = it->second.job;
    }
    if (m_jobs) m_jobs->wait(job);
    Decoded d;
    {
        std::lock_guard lock(m_mutex);
        auto it = m_entries.find(key);
        if (it == m_entries.end()) return true; // uploaded meanwhile (only if called re-entrantly)
        if (!it->second.decoded) return false;  // cancelled by a JobSystem shutdown
        d = std::move(it->second.result);
        m_entries.erase(it);
        m_ready.erase(std::remove(m_ready.begin(), m_ready.end(), key), m_ready.end());
    }
    runUpload(key, d);
    return true;
}

void AsyncLoader::finishAll() {
    for (;;) {
        std::string key;
        {
            std::lock_guard lock(m_mutex);
            if (m_entries.empty()) return;
            // Oldest first.
            auto it = std::min_element(m_entries.begin(), m_entries.end(),
                                       [](const auto& a, const auto& b) { return a.second.order < b.second.order; });
            key = it->first;
        }
        if (!finish(key)) {
            std::lock_guard lock(m_mutex);
            m_entries.erase(key); // its job was dropped: nothing will ever arrive
        }
    }
}

size_t AsyncLoader::update() {
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    m_stats.uploadedBytesLastFrame = 0;
    m_stats.uploadsLastFrame = 0;
    size_t ran = 0;
    for (;;) {
        Decoded d;
        std::string key;
        {
            std::lock_guard lock(m_mutex);
            if (m_ready.empty()) break;
            key = m_ready.front();
            auto it = m_entries.find(key);
            if (it == m_entries.end()) {
                m_ready.erase(m_ready.begin());
                continue;
            }
            // Over the byte budget: wait for the next frame (but always do one).
            if (ran > 0 && m_budgetBytes > 0 &&
                m_stats.uploadedBytesLastFrame + it->second.result.bytes > m_budgetBytes)
                break;
            d = std::move(it->second.result);
            m_entries.erase(it);
            m_ready.erase(m_ready.begin());
        }
        runUpload(key, d);
        m_stats.uploadedBytesLastFrame += d.bytes;
        ++ran;
        if (m_budgetMs > 0.0 && std::chrono::duration<double, std::milli>(clock::now() - start).count() >= m_budgetMs)
            break;
    }
    m_stats.uploadsLastFrame = ran;
    m_stats.uploadMsLastFrame = std::chrono::duration<double, std::milli>(clock::now() - start).count();
    return ran;
}

AssetLoadStats AsyncLoader::stats() const {
    AssetLoadStats s = m_stats;
    s.budgetBytes = m_budgetBytes;
    s.budgetMs = m_budgetMs;
    std::lock_guard lock(m_mutex);
    s.waitingForUpload = m_ready.size();
    s.decoding = m_entries.size() - std::min(m_entries.size(), m_ready.size());
    return s;
}

} // namespace sd
