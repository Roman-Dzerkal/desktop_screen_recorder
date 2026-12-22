#ifndef DESKTOP_SCREEN_RECORDER_WINDOW_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_WINDOW_PROVIDER_H_

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace desktop_screen_recorder {

// A top-level window that can be recorded. Coordinates are physical pixels
// of the virtual desktop.
struct WindowInfo {
  HWND handle;
  std::wstring title;
  std::wstring process_name;  // Executable file name; empty if unknown.
  int32_t x;
  int32_t y;
  uint32_t width;
  uint32_t height;
  bool is_minimized;
};

// The id Dart uses for a window (DesktopWindow.id).
inline int64_t WindowId(HWND handle) {
  return static_cast<int64_t>(reinterpret_cast<intptr_t>(handle));
}
inline HWND WindowHandle(int64_t id) {
  return reinterpret_cast<HWND>(static_cast<intptr_t>(id));
}

// Lists the windows that can be recorded.
class IWindowProvider {
 public:
  virtual ~IWindowProvider() = default;

  // Current windows, topmost first. Never throws; empty on failure.
  virtual std::vector<WindowInfo> List() const = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WINDOW_PROVIDER_H_
