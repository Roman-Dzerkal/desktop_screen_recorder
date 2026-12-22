#ifndef DESKTOP_SCREEN_RECORDER_MONITOR_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_MONITOR_PROVIDER_H_

#include <cstdint>
#include <string>
#include <vector>

namespace desktop_screen_recorder {

// A connected display. Coordinates are physical pixels of the virtual
// desktop.
struct MonitorInfo {
  std::string id;    // Connector name, e.g. "HDMI-1".
  std::string name;  // Friendly name such as the monitor model; may be empty.
  int32_t x;
  int32_t y;
  uint32_t width;
  uint32_t height;
  bool is_primary;
};

// Lists the displays that can be recorded.
class IMonitorProvider {
 public:
  virtual ~IMonitorProvider() = default;

  // Current displays, primary first; empty if there are none. Throws
  // RecorderErrorException(kUnsupportedPlatform) where an app may not choose a
  // display itself (Wayland).
  virtual std::vector<MonitorInfo> List() const = 0;
};

// The monitor with the given id, or the primary monitor for an empty id.
// Throws RecorderErrorException(kMonitorNotFound).
MonitorInfo ResolveMonitor(const IMonitorProvider& provider, const std::string& id);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MONITOR_PROVIDER_H_
