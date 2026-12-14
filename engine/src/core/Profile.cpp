#include "core/Profile.h"
#include <algorithm>
#include <cstring>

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

} // namespace sd
