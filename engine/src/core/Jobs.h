#pragma once
// Background jobs: a small pool of worker threads for work that must not stall a
// frame (file reads, JSON parsing, image decoding, glTF parsing), plus a queue of
// continuations that run back on the main thread, where the World, Jolt and the GPU
// may be touched.
//
//   JobSystem& jobs = app().jobs();
//   auto text = std::make_shared<std::string>();
//   JobHandle h = jobs.submit([text] { *text = readBigFile(); },        // on a worker
//                             [this, text] { useOnMainThread(*text); }); // main thread, later
//   if (h.done()) ...           // finished (or cancelled by shutdown)
//   jobs.wait(h);               // block (helps with queued jobs while waiting)
//
// The Application owns one (Application::jobs()) and calls runMainThreadTasks() once
// per frame with a time budget (AppConfig::mainThreadTaskBudgetMs), so a burst of
// finished jobs is spread over several frames instead of causing a hitch.
//
// Rules: a job must not touch the World, physics, the Renderer or anything else that
// is main-thread only; do that in the continuation. Jobs run in submission order per
// worker but finish in any order. SD_PROFILE_SCOPE inside a job becomes a Tracy zone
// on the worker's thread (with SD_PROFILE=ON) and is left out of ProfileStats, which
// is main-thread only.
//
// Shutdown (the destructor, or shutdown()): jobs that have not started are dropped
// (their handles report done() and cancelled()) together with all pending
// continuations; running jobs are finished, then the workers are joined.
#include "core/Types.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sd {

namespace detail {
struct JobState {
    std::atomic<bool> done{false};
    std::atomic<bool> cancelled{false};
};
} // namespace detail

// Refers to one submitted job. Cheap to copy; an empty handle counts as done.
class JobHandle {
public:
    JobHandle() = default;
    bool valid() const { return m_state != nullptr; }
    // The job's function has returned (its continuation may still be queued), or the
    // job was dropped by shutdown.
    bool done() const { return !m_state || m_state->done.load(std::memory_order_acquire); }
    // Dropped by shutdown without running.
    bool cancelled() const { return m_state && m_state->cancelled.load(std::memory_order_acquire); }

private:
    friend class JobSystem;
    explicit JobHandle(Ref<detail::JobState> state) : m_state(std::move(state)) {}
    Ref<detail::JobState> m_state;
};

class JobSystem {
public:
    // workers < 0: hardware_concurrency() - 2, at least 1. workers == 0 runs every job
    // inline in submit() (deterministic; for tools and tests).
    explicit JobSystem(int workers = -1);
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    // Runs fn on a worker. Thread-safe; jobs may submit more jobs.
    JobHandle submit(std::function<void()> fn);
    // Runs fn on a worker, then queues `then` for the main thread (runMainThreadTasks).
    JobHandle submit(std::function<void()> fn, std::function<void()> then);
    // Queues fn for the main thread. Thread-safe.
    void runOnMainThread(std::function<void()> fn);

    // Main thread, once per frame: runs queued continuations in order until `budgetMs`
    // is used up (at least one runs if any is queued; budgetMs <= 0 runs them all).
    // Returns how many ran.
    size_t runMainThreadTasks(double budgetMs = 0.0);

    // Blocks until the job is done. While waiting, the calling thread runs queued jobs
    // itself, so waiting from inside a job cannot deadlock the pool.
    void wait(const JobHandle& handle);
    // Blocks until no job is queued or running (continuations are not run).
    void waitIdle();

    // Drops queued jobs and continuations, finishes running ones and joins the workers.
    // Later submits run inline. Called by the destructor.
    void shutdown();

    size_t workerCount() const { return m_workers.size(); }
    // Jobs queued or running.
    size_t pendingJobs() const { return m_pending.load(std::memory_order_acquire); }
    size_t pendingMainThreadTasks() const;
    // Jobs that have finished since construction.
    u64 completedJobs() const { return m_completed.load(std::memory_order_acquire); }

private:
    struct Job {
        std::function<void()> fn;
        std::function<void()> then;
        Ref<detail::JobState> state;
    };
    void workerLoop(int index);
    void execute(Job& job);
    bool tryRunOne(); // pops and runs one queued job on the calling thread

    std::vector<std::thread> m_workers;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;     // workers: a job arrived or stopping
    std::condition_variable m_finished; // waiters: a job finished
    std::deque<Job> m_queue;
    bool m_stopping = false;
    std::atomic<size_t> m_pending{0};
    std::atomic<u64> m_completed{0};

    mutable std::mutex m_mainMutex;
    std::deque<std::function<void()>> m_mainQueue;
};

// One piece of work that will be needed soon: a worker does it ahead, or whoever needs it before one got to it.
// Unlike JobSystem::wait(), finish() never takes up other work, such as a picture that takes 50 ms to read.
class AheadJob {
public:
    void start(JobSystem* jobs, std::function<void()> fn); // without a JobSystem finish() does it
    void finish();                                          // it is done when this returns; nothing without start(). What fn threw comes out here, once
    bool started() const { return m_state != nullptr; }

private:
    struct State {
        std::function<void()> fn;
        std::atomic<int> stage{0}; // asked, running, done
        std::exception_ptr error;
        void work();
    };
    std::shared_ptr<State> m_state; // the worker's too
};

} // namespace sd
