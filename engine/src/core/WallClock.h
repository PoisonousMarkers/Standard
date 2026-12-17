#pragma once
// The wall clock (seconds since the Unix epoch, UTC) that save timestamps and the Luau
// os.time() / os.date() read. Tests and self-test modes move it with an offset, so
// offline progress ("you were away for 3 hours") can be tested without waiting:
//
//   setWallClockOffset(3 * 3600.0);   // the game now thinks it is three hours later
//   i64 now = wallClockSeconds();
//
// Luau: time.setWallClockOffset(seconds), time.wallClockOffset(), time.wallClock().
// The offset is process-wide and starts at 0.
#include "core/Types.h"

namespace sd {

// Whole seconds since the epoch, offset included.
i64 wallClockSeconds();
// The same with sub-second precision.
double wallClockPrecise();
void setWallClockOffset(double seconds);
double wallClockOffset();

} // namespace sd
