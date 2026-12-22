#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_TARGET_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_TARGET_H_

#include <variant>

#include "geometry.h"
#include "platform_types.h"

namespace desktop_screen_recorder {

// A whole monitor. Mirrors MonitorSource in Dart.
struct MonitorTarget {
  PlatformString monitor_id;  // MonitorInfo::id; empty for the primary monitor.
};

// A top-level window. Mirrors WindowSource in Dart.
struct WindowTarget {
  PlatformWindow window;
};

// A rectangle of a monitor. Mirrors RegionSource in Dart.
struct RegionTarget {
  PlatformString monitor_id;  // MonitorInfo::id; empty for the primary monitor.
  FrameRect rect;           // Relative to the monitor, physical pixels.
};

// What the user chooses in the dialog of the system. Mirrors
// SystemPickerSource in Dart.
struct SystemPickerTarget {
  bool reuse_selection = false;  // Do not ask again if possible.
};

// What a recording captures.
using CaptureTarget = std::variant<MonitorTarget, WindowTarget, RegionTarget, SystemPickerTarget>;

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_TARGET_H_
