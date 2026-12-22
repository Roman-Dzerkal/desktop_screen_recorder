#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_TARGET_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_TARGET_H_

#include <string>
#include <variant>

#include "frame_processor.h"

namespace desktop_screen_recorder {

// A whole monitor. Mirrors MonitorSource in Dart.
struct MonitorTarget {
  std::wstring monitor_id;  // MonitorInfo::id; empty for the primary monitor.
};

// A rectangle of a monitor. Mirrors RegionSource in Dart.
struct RegionTarget {
  std::wstring monitor_id;  // MonitorInfo::id; empty for the primary monitor.
  FrameRect rect;           // Relative to the monitor, physical pixels.
};

// What a recording captures.
using CaptureTarget = std::variant<MonitorTarget, RegionTarget>;

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_TARGET_H_
