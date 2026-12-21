#ifndef DESKTOP_SCREEN_RECORDER_WIN32_MONITOR_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_WIN32_MONITOR_PROVIDER_H_

#include "monitor_provider.h"

namespace desktop_screen_recorder {

// Lists monitors with EnumDisplayMonitors. Friendly names come from the
// display configuration API (QueryDisplayConfig). Thread-safe.
class Win32MonitorProvider final : public IMonitorProvider {
 public:
  std::vector<MonitorInfo> List() const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WIN32_MONITOR_PROVIDER_H_
