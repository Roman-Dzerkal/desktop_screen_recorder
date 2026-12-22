#ifndef DESKTOP_SCREEN_RECORDER_MEDIA_CLOCK_H_
#define DESKTOP_SCREEN_RECORDER_MEDIA_CLOCK_H_

#include <windows.h>

#include <cstdint>

namespace desktop_screen_recorder {

constexpr int64_t kHnsPerSecond = 10'000'000;

// The current QueryPerformanceCounter time in 100 ns units: the clock of
// WASAPI packet timestamps and of std::chrono::steady_clock, so audio and
// video share one timeline.
inline int64_t QpcNowHns() {
  static const int64_t frequency = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart;
  }();
  LARGE_INTEGER counter;
  QueryPerformanceCounter(&counter);
  // Split to avoid overflowing counter * 10^7.
  return counter.QuadPart / frequency * kHnsPerSecond +
         counter.QuadPart % frequency * kHnsPerSecond / frequency;
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MEDIA_CLOCK_H_
