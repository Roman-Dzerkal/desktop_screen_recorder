#ifndef DESKTOP_SCREEN_RECORDER_RANDR_MONITOR_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_RANDR_MONITOR_PROVIDER_H_

#include <optional>
#include <string>
#include <vector>

#include "monitor_provider.h"

namespace desktop_screen_recorder {

// Lists the monitors of the X11 display with RandR. The id is the name of the
// RandR monitor, usually its connector ("HDMI-1").
class RandrMonitorProvider final : public IMonitorProvider {
 public:
  // Throws RecorderErrorException(kCaptureUnavailable) without an X server.
  std::vector<MonitorInfo> List() const override;
};

// The position and size of the monitor |id| now; empty if it is gone. Cheaper
// than List(). Throws like it.
std::optional<MonitorInfo> FindRandrMonitor(const std::string& id);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RANDR_MONITOR_PROVIDER_H_
