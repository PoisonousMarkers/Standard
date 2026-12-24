#include "core/Profile.h"
#include <algorithm>
#include <cstring>
#include <utility>

namespace sd {

ProfileStats& ProfileStats::global() {
    static ProfileStats stats;
    return stats;
}

ProfileStats::Slot& ProfileStats::slot(const char* name) {
    // Names are usually the same literal every time: compare pointers first.
    for (Slot& s : m_slots)
        if (s.name == name) return s;
    for (Slot& s : m_slots) {
        if (s.key == name) {
            s.name = name;
            return s;
        }
    }
    Slot& s = m_slots.emplace_back();
    s.name = name;
    s.key = name;
    return s;
}

void ProfileStats::add(const char* name, double seconds) {
    if (!m_enabled || !name) return;
    Slot& s = slot(name);
    s.current += seconds;
    s.calls++;
}

void ProfileStats::endFrame() {
    const auto now = std::chrono::steady_clock::now();
    m_lastFrameMs = std::chrono::duration<double, std::milli>(now - std::exchange(m_frameStart, now)).count();
    for (Slot& s : m_slots) {
        s.history[s.head] = static_cast<float>(s.current * 1000.0);
        s.head = (s.head + 1) % kHistory;
        s.filled = std::min(s.filled + 1, kHistory);
        s.lastCalls = s.calls;
        s.current = 0.0;
        s.calls = 0;
    }
    m_frames++;
}

ProfileStats::Entry ProfileStats::summarize(const Slot& s) {
    Entry e;
    e.name = s.name; // a literal (see Profile.h), so it outlives the slot
    e.lastCalls = s.lastCalls;
    if (s.filled == 0) return e;
    e.lastMs = s.history[(s.head + kHistory - 1) % kHistory];
    double sum = 0.0;
    for (size_t i = 0; i < s.filled; ++i) {
        // The valid entries are the `filled` most recent ones before head.
        const double ms = s.history[(s.head + kHistory - 1 - i) % kHistory];
        sum += ms;
        e.maxMs = std::max(e.maxMs, ms);
    }
    e.averageMs = sum / static_cast<double>(s.filled);
    return e;
}

std::vector<ProfileStats::Entry> ProfileStats::top(size_t count) const {
    std::vector<Entry> out;
    out.reserve(m_slots.size());
    for (const Slot& s : m_slots)
        if (s.filled > 0) out.push_back(summarize(s));
    std::stable_sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.averageMs > b.averageMs; });
    if (count > 0 && out.size() > count) out.resize(count);
    return out;
}

ProfileStats::Entry ProfileStats::find(std::string_view name) const {
    for (const Slot& s : m_slots)
        if (s.key == name) return summarize(s);
    return {};
}

void ProfileStats::clear() {
    m_slots.clear();
    m_frames = 0;
}

// --- ProfileRecorder ---------------------------------------------------------------

ProfileRecorder& ProfileRecorder::global() {
    static ProfileRecorder recorder;
    return recorder;
}

void ProfileRecorder::setEnabled(bool on) {
    if (on && !m_enabled) {
        m_owner = std::this_thread::get_id();
        // Start a fresh frame: what ran while off isn't in it.
        m_current.zones.clear();
        m_stack.clear();
        m_frameStart = Clock::now();
    }
    m_enabled = on;
}

float ProfileRecorder::msSince(Clock::time_point t) const {
    return std::chrono::duration<float, std::milli>(Clock::now() - t).count();
}

int ProfileRecorder::begin(const char* name) {
    if (!m_enabled || std::this_thread::get_id() != m_owner) return -1;
    Zone z;
    z.name = name ? name : "";
    z.startMs = msSince(m_frameStart);
    z.depth = static_cast<int>(m_stack.size());
    z.parent = m_stack.empty() ? -1 : m_stack.back();
    const int index = static_cast<int>(m_current.zones.size());
    m_current.zones.push_back(z);
    m_stack.push_back(index);
    return index;
}

void ProfileRecorder::end(int zone) {
    // Only the innermost open zone can end (a zone cut by endFrame is gone already).
    if (m_stack.empty() || m_stack.back() != zone || std::this_thread::get_id() != m_owner) return;
    m_stack.pop_back();
    Zone& z = m_current.zones[static_cast<size_t>(zone)];
    z.ms = std::max(0.0f, msSince(m_frameStart) - z.startMs);
}

void ProfileRecorder::endFrame() {
    ++m_frames;
    if (!m_enabled) return;
    const float now = msSince(m_frameStart);
    for (int open : m_stack) {
        Zone& z = m_current.zones[static_cast<size_t>(open)];
        z.ms = std::max(0.0f, now - z.startMs);
    }
    m_stack.clear();
    m_current.ms = now;
    m_current.index = m_frames;
    Frame& slot = m_ring[m_head];
    std::swap(slot, m_current); // the slot's old zone list is reused for the next frame
    m_current.zones.clear();
    m_current.gpuMs = -1.0f;
    m_current.gpuPasses.clear();
    m_head = (m_head + 1) % kFrames;
    m_count = std::min(m_count + 1, kFrames);
    m_frameStart = Clock::now();
}

bool ProfileRecorder::attachGpu(u64 index, float gpuMs, const std::vector<GpuPassTime>& passes) {
    auto attach = [&](Frame& f) {
        f.gpuMs = gpuMs;
        f.gpuPasses = passes;
        return true;
    };
    if (m_enabled && index == m_frames + 1) return attach(m_current);
    for (size_t i = 0; i < m_count; ++i) {
        Frame& f = m_ring[(m_head + kFrames - 1 - i) % kFrames]; // newest first: GPU data is a frame or two late
        if (f.index == index) return attach(f);
        if (f.index < index) break;
    }
    return false;
}

const ProfileRecorder::Frame& ProfileRecorder::frame(size_t i) const {
    const size_t oldest = (m_head + kFrames - m_count) % kFrames;
    return m_ring[(oldest + std::min(i, m_count ? m_count - 1 : 0)) % kFrames];
}

void ProfileRecorder::clear() {
    for (Frame& f : m_ring) {
        f.zones.clear();
        f.ms = 0.0f;
        f.index = 0;
        f.gpuMs = -1.0f;
        f.gpuPasses.clear();
    }
    m_head = m_count = 0;
    m_current.zones.clear();
    m_stack.clear();
    m_frameStart = Clock::now();
}

} // namespace sd
