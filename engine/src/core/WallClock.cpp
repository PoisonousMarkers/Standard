#include "core/WallClock.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>

namespace sd {

namespace {
std::atomic<double>& offset() {
    static std::atomic<double> value{0.0};
    return value;
}
} // namespace

double wallClockPrecise() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration<double>(now).count() + offset().load();
}

i64 wallClockSeconds() { return static_cast<i64>(std::floor(wallClockPrecise())); }

void setWallClockOffset(double seconds) {
    // Some 30,000 years either way: what is added to it must still fit a whole number of seconds.
    offset().store(std::isfinite(seconds) ? std::clamp(seconds, -1.0e12, 1.0e12) : 0.0);
}
double wallClockOffset() { return offset().load(); }

} // namespace sd
