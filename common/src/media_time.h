#ifndef DESKTOP_SCREEN_RECORDER_MEDIA_TIME_H_
#define DESKTOP_SCREEN_RECORDER_MEDIA_TIME_H_

#include <cstdint>

namespace desktop_screen_recorder {

// Media times are in 100 ns units.
constexpr int64_t kHnsPerSecond = 10'000'000;

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MEDIA_TIME_H_
