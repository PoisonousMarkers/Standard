#include "core/Jobs.h"
#include "core/Log.h"
#include "core/Profile.h"
#include <utility>
#include <algorithm>
#include <chrono>
#include <string>

namespace sd {

JobSystem::JobSystem(int workers) {
    if (workers < 0) {
        const int hw = static_cast<int>(std::thread::hardware_concurrency());
        workers = std::max(1, hw - 2);
    }
    m_workers.reserve(static_cast<size_t>(workers));
    for (int i = 0; i < workers; ++i) m_workers.emplace_back([this, i] { workerLoop(i); });
}

JobSystem::~JobSystem() { shutdown(); }

void JobSystem::shutdown() {
    std::deque<Job> dropped;
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
        dropped.swap(m_queue);
    }
    m_wake.notify_all();
    for (Job& job : dropped) {
        job.state->cancelled.store(true, std::memory_order_release);
        job.state->done.store(true, std::memory_order_release);
        m_pending.fetch_sub(1, std::memory_order_acq_rel);
    }
    dropped.clear(); // their captures die here, on the calling thread
    for (std::thread& t : m_workers)
        if (t.joinable()) t.join();
    m_workers.clear();
    m_finished.notify_all();
    std::deque<std::function<void()>> mainDropped;
    {
        std::lock_guard lock(m_mainMutex);
        mainDropped.swap(m_mainQueue);
    }
}

JobHandle JobSystem::submit(std::function<void()> fn) { return submit(std::move(fn), {}); }

JobHandle JobSystem::submit(std::function<void()> fn, std::function<void()> then) {
    Job job{std::move(fn), std::move(then), std::make_shared<detail::JobState>()};
    JobHandle handle(job.state);
    m_pending.fetch_add(1, std::memory_order_acq_rel);
    bool inline_ = false;
    {
        std::lock_guard lock(m_mutex);
        if (m_workers.empty() || m_stopping) inline_ = true;
        else m_queue.push_back(std::move(job));
    }
    if (inline_) execute(job);
    else m_wake.notify_one();
    return handle;
}

void JobSystem::runOnMainThread(std::function<void()> fn) {
    if (!fn) return;
    std::lock_guard lock(m_mainMutex);
    m_mainQueue.push_back(std::move(fn));
}

size_t JobSystem::pendingMainThreadTasks() const {
    std::lock_guard lock(m_mainMutex);
    return m_mainQueue.size();
}

size_t JobSystem::runMainThreadTasks(double budgetMs) {
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    size_t ran = 0;
    for (;;) {
        std::function<void()> fn;
        {
            std::lock_guard lock(m_mainMutex);
            if (m_mainQueue.empty()) break;
            fn = std::move(m_mainQueue.front());
            m_mainQueue.pop_front();
        }
        {
            SD_PROFILE_SCOPE("Job continuations");
            fn();
        }
        ++ran;
        if (budgetMs > 0.0) {
            const double ms = std::chrono::duration<double, std::milli>(clock::now() - start).count();
            if (ms >= budgetMs) break;
        }
    }
    return ran;
}

void JobSystem::execute(Job& job) {
    try {
        SD_PROFILE_SCOPE("Job");
        if (job.fn) job.fn();
    } catch (const std::exception& ex) {
        SD_ERROR("Job threw: {}", ex.what());
    } catch (...) {
        SD_ERROR("Job threw an unknown exception");
    }
    if (job.then) runOnMainThread(std::move(job.then));
    job.fn = nullptr; // release captures before reporting completion
    {
        // Under the lock so a waiter can't miss the notification between its check and its wait.
        std::lock_guard lock(m_mutex);
        job.state->done.store(true, std::memory_order_release);
        m_pending.fetch_sub(1, std::memory_order_acq_rel);
        m_completed.fetch_add(1, std::memory_order_acq_rel);
    }
    m_finished.notify_all();
}

bool JobSystem::tryRunOne() {
    Job job;
    {
        std::lock_guard lock(m_mutex);
        if (m_queue.empty()) return false;
        job = std::move(m_queue.front());
        m_queue.pop_front();
    }
    execute(job);
    return true;
}

void JobSystem::workerLoop(int index) {
    tl_profileWorkerThread = true;
#if defined(SD_PROFILE_TRACY)
    const std::string name = "Job worker " + std::to_string(index);
    tracy::SetThreadName(name.c_str());
#else
    (void)index;
#endif
    for (;;) {
        Job job;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stopping || !m_queue.empty(); });
            if (m_queue.empty()) return; // stopping
            job = std::move(m_queue.front());
            m_queue.pop_front();
        }
        execute(job);
    }
}

void JobSystem::wait(const JobHandle& handle) {
    while (!handle.done()) {
        if (tryRunOne()) continue;
        std::unique_lock lock(m_mutex);
        // Wake up for a finished job or a newly queued one we could help with.
        m_finished.wait_for(lock, std::chrono::milliseconds(1),
                            [&] { return handle.done() || !m_queue.empty(); });
    }
}

void JobSystem::waitIdle() {
    while (pendingJobs() > 0) {
        if (tryRunOne()) continue;
        std::unique_lock lock(m_mutex);
        m_finished.wait_for(lock, std::chrono::milliseconds(1),
                            [&] { return m_pending.load(std::memory_order_acquire) == 0 || !m_queue.empty(); });
    }
}

void AheadJob::State::work() {
    int asked = 0;
    if (!stage.compare_exchange_strong(asked, 1)) return;
    try {
        fn();
    } catch (...) {
        error = std::current_exception();
    }
    fn = nullptr;
    stage.store(2);
    stage.notify_all();
}

void AheadJob::start(JobSystem* jobs, std::function<void()> fn) {
    m_state = std::make_shared<State>();
    m_state->fn = std::move(fn);
    if (jobs) jobs->submit([state = m_state] { state->work(); });
}

void AheadJob::finish() {
    if (!m_state) return;
    m_state->work();
    m_state->stage.wait(1);
    if (std::exception_ptr error = std::exchange(m_state->error, nullptr)) std::rethrow_exception(error);
}

} // namespace sd
