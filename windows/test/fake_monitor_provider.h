#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_MONITOR_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_MONITOR_PROVIDER_H_

#include <vector>

#include "src/monitor_provider.h"

namespace desktop_screen_recorder {
namespace test {

// Returns |monitors| as set by the test. By default: a 4K primary monitor
// and a 1080p monitor to its left.
class FakeMonitorProvider final : public IMonitorProvider {
 public:
  std::vector<MonitorInfo> List() const override { return monitors; }

  std::vector<MonitorInfo> monitors = {
      {L"\\\\.\\DISPLAY1", L"Primary Display", 0, 0, 3840, 2160, true, nullptr},
      {L"\\\\.\\DISPLAY2", L"", -1920, 120, 1920, 1080, false, nullptr},
  };
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_MONITOR_PROVIDER_H_
