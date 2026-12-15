#include "render/GpuTimer.h"
#include "core/Log.h"
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <chrono>

namespace sd {

GpuTimer::GpuTimer(SDL_GPUDevice* device) : m_device(device) {
    m_thread = std::thread([this] { run(); });
}

GpuTimer::~GpuTimer() {
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable()) m_thread.join();
    // The thread drains the queue before it stops; anything left was never waited for.
    for (Pending& p : m_queue) {
        SDL_WaitForGPUFences(m_device, true, &p.fence, 1);
        SDL_ReleaseGPUFence(m_device, p.fence);
    }
}

double GpuTimer::passMs(u64 submitNs, u64 signalNs, u64 previousSignalNs) {
    const u64 start = std::max(submitNs, previousSignalNs);
    return signalNs > start ? static_cast<double>(signalNs - start) * 1e-6 : 0.0;
}

void GpuTimer::beginFrame(u64 frame, u64 profileFrame) {
    m_frame = frame;
    m_profileFrame = profileFrame;
}

bool GpuTimer::submit(SDL_GPUCommandBuffer* cmd, const char* name, float cpuMs, bool last) {
    Pending p;
    p.submitNs = SDL_GetTicksNS();
    p.fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!p.fence) {
        SD_ERROR("GPU timing: submit failed: {}", SDL_GetError());
        return false;
    }
    p.name = name;
    p.cpuMs = cpuMs;
    p.frame = m_frame;
    p.profileFrame = m_profileFrame;
    p.last = last;
    {
        std::lock_guard lock(m_mutex);
        m_queue.push_back(p);
    }
    m_wake.notify_one();
    return true;
}

std::vector<GpuFrameTiming> GpuTimer::takeFinished() {
    std::lock_guard lock(m_mutex);
    std::vector<GpuFrameTiming> out;
    out.swap(m_finished);
    return out;
}

void GpuTimer::run() {
    for (;;) {
        Pending p;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [&] { return m_stop || !m_queue.empty(); });
            if (m_queue.empty()) return; // stopping, nothing in flight
            p = m_queue.front();
            m_queue.pop_front();
        }
        // Poll rather than SDL_WaitForGPUFences: that one also cleans up finished command
        // buffers under the device's submit lock, which would hold the render thread's
        // submissions up (and delay the timestamps). Querying is a plain fence status read.
        while (!SDL_QueryGPUFence(m_device, p.fence)) std::this_thread::sleep_for(std::chrono::microseconds(25));
        const u64 signalNs = SDL_GetTicksNS();
        SDL_ReleaseGPUFence(m_device, p.fence);

        if (m_building.passes.empty() || m_building.frame != p.frame) { // (a frame cut short is dropped)
            m_building = {};
            m_building.frame = p.frame;
            m_building.profileFrame = p.profileFrame;
            m_firstSubmitNs = p.submitNs;
        }
        const float ms = static_cast<float>(passMs(p.submitNs, signalNs, m_lastSignalNs));
        m_lastSignalNs = signalNs;
        m_building.passes.push_back({p.name, ms, p.cpuMs});
        m_building.gpuMs += ms;
        m_building.cpuMs += p.cpuMs;
        if (p.last) {
            m_building.spanMs = static_cast<float>(static_cast<double>(signalNs - std::min(signalNs, m_firstSubmitNs)) * 1e-6);
            std::lock_guard lock(m_mutex);
            m_finished.push_back(std::move(m_building));
            if (m_finished.size() > 16) m_finished.erase(m_finished.begin()); // nobody is collecting
            m_building = {};
        }
    }
}

} // namespace sd
