#ifndef DESKTOP_SCREEN_RECORDER_WINDOW_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_WINDOW_PROVIDER_H_

#include <cstdint>
#include <string>
#include <vector>

#include "platform_types.h"

namespace desktop_screen_recorder {

// A top-level window that can be recorded. Coordinates are physical pixels
// of the virtual desktop.
struct WindowInfo {
  PlatformWindow handle;  // Also the id Dart uses (DesktopWindow.id).
  std::string title;
  std::string process_name;  // Executable file name; empty if unknown.
  int32_t x;
  int32_t y;
  uint32_t width;
  uint32_t height;
  bool is_minimized;
};

// Lists the windows that can be recorded.
class IWindowProvider {
 public:
  virtual ~IWindowProvider() = default;

  // Current windows, topmost first; empty if there are none. Throws
  // RecorderErrorException(kUnsupportedPlatform) where an app may not see
  // other windows (Wayland).
  virtual std::vector<WindowInfo> List() const = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WINDOW_PROVIDER_H_
