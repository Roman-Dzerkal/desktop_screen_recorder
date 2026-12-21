#ifndef DESKTOP_SCREEN_RECORDER_MONITOR_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_MONITOR_PROVIDER_H_

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace desktop_screen_recorder {

// A connected display. Coordinates are physical pixels of the virtual
// desktop.
struct MonitorInfo {
  std::wstring id;    // GDI device name, e.g. "\\.\DISPLAY1".
  std::wstring name;  // Friendly name such as the monitor model; may be empty.
  int32_t x;
  int32_t y;
  uint32_t width;
  uint32_t height;
  bool is_primary;
  HMONITOR handle;  // Valid until the display configuration changes.
};

// Lists the displays that can be recorded.
class IMonitorProvider {
 public:
  virtual ~IMonitorProvider() = default;

  // Current displays, primary first. Never throws; empty on failure.
  virtual std::vector<MonitorInfo> List() const = 0;
};

// Returns the monitor with |id|, or the primary monitor if |id| is empty.
// Throws RecorderErrorException(kMonitorNotFound) if there is none.
MonitorInfo ResolveMonitor(const IMonitorProvider& provider, const std::wstring& id);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MONITOR_PROVIDER_H_
