#ifndef DESKTOP_SCREEN_RECORDER_MEDIA_CLOCK_H_
#define DESKTOP_SCREEN_RECORDER_MEDIA_CLOCK_H_

#include <chrono>
#include <cstdint>

#include "media_time.h"

namespace desktop_screen_recorder {

// The current CLOCK_MONOTONIC time in 100 ns units: the clock of
// std::chrono::steady_clock and of the GStreamer system clock, so audio and
// video share one timeline.
inline int64_t MonotonicNowHns() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
             .count() /
         100;
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MEDIA_CLOCK_H_
