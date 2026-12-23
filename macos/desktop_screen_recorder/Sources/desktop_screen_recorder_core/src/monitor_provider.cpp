#include "monitor_provider.h"

#include "recorder_error.h"

namespace desktop_screen_recorder {

MonitorInfo ResolveMonitor(const IMonitorProvider& provider, const std::string& id) {
  for (const MonitorInfo& monitor : provider.List()) {
    if (id.empty() ? monitor.is_primary : monitor.id == id) return monitor;
  }
  throw RecorderErrorException(ErrorCode::kMonitorNotFound,
                               id.empty() ? std::string("No primary monitor found.")
                                          : "Monitor \"" + id +
                                                "\" was not found. It may have been "
                                                "disconnected; call getMonitors() again.");
}

}  // namespace desktop_screen_recorder
