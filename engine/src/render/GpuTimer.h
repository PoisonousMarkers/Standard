#pragma once
// GPU time per render pass, measured with fences.
//
// SDL3's GPU API (3.4) has no timestamp queries and doesn't expose the native command
// buffers, so the renderer measures the GPU like this while timing is on
// (Renderer::setGpuTiming): every pass of the frame is recorded into a command buffer of
// its own and submitted with a fence as soon as it is recorded. A waiter thread polls the
// fences in submission order (every 25 us; SDL_WaitForGPUFences would take the device's
// submit lock and hold the render thread up) and notes when each one signals. A pass's GPU
// time is
//
//     signal(pass) - max(submit(pass), signal(previous pass))
//
// i.e. from when the GPU could start on it (submitted, and done with the work before it on
// the same queue) to when it finished. That is the pass's execution time plus the
// submission and wake-up latency (tens of microseconds on desktop drivers), so short passes
// read a little high, and when the waiter thread is starved of CPU (software rasterisers such
// as lavapipe run the "GPU" on the same cores) the numbers get noisy. The frame's GPU time is
// the sum of its passes (GPU busy time). Frames that read back from the GPU (PNG captures,
// probe captures for a bake) are not split and not measured.
//
// The cost of timing: ~17 submissions and fences per frame instead of one. Off by default;
// the editor turns it on while the Profiler panel or the viewport's stats are shown.
#include "core/Profile.h"
#include "core/Types.h"
#include <SDL3/SDL_gpu.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace sd {

// One measured frame.
struct GpuFrameTiming {
    u64 frame = 0;        // the renderer's frame counter (0: nothing measured yet)
    u64 profileFrame = 0; // ProfileRecorder index of the frame it was recorded in
    float gpuMs = 0.0f;   // sum of the passes' GPU times
    float spanMs = 0.0f;  // first submission to last fence (includes CPU recording gaps)
    float cpuMs = 0.0f;   // sum of the passes' recording times
    std::vector<GpuPassTime> passes; // submission order
};

class GpuTimer {
public:
    explicit GpuTimer(SDL_GPUDevice* device);
    ~GpuTimer(); // waits for the fences still in flight
    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;

    // A frame's passes: beginFrame, submit once per pass (the command buffer is submitted
    // here, with a fence), the last one with last = true.
    void beginFrame(u64 frame, u64 profileFrame);
    // False if the submission failed (the command buffer is gone either way).
    bool submit(SDL_GPUCommandBuffer* cmd, const char* name, float cpuMs, bool last = false);
    // Frames whose last fence has signalled since the previous call, oldest first.
    std::vector<GpuFrameTiming> takeFinished();

    // The maths, for tests: GPU time of a pass from its submit time and its fence's signal
    // time and the previous pass's signal time (nanoseconds).
    static double passMs(u64 submitNs, u64 signalNs, u64 previousSignalNs);

private:
    struct Pending {
        SDL_GPUFence* fence = nullptr;
        const char* name = "";
        float cpuMs = 0.0f;
        u64 submitNs = 0;
        u64 frame = 0, profileFrame = 0;
        bool last = false;
    };
    void run();

    SDL_GPUDevice* m_device;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Pending> m_queue;          // submitted, not waited for yet
    std::vector<GpuFrameTiming> m_finished;
    bool m_stop = false;
    u64 m_frame = 0, m_profileFrame = 0;  // the frame being submitted (main thread)
    // Waiter thread only.
    GpuFrameTiming m_building;
    u64 m_firstSubmitNs = 0;
    u64 m_lastSignalNs = 0;
    std::thread m_thread;
};

} // namespace sd
