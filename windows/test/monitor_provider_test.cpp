#include <gtest/gtest.h>
#include <windows.h>

#include <algorithm>

#include "src/monitor_provider.h"
#include "src/recorder_error.h"
#include "src/win32_monitor_provider.h"
#include "test/fake_monitor_provider.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

ErrorCode ResolveError(const IMonitorProvider& provider, const std::wstring& id) {
  try {
    ResolveMonitor(provider, id);
  } catch (const RecorderErrorException& e) {
    return e.error().code;
  }
  ADD_FAILURE() << "ResolveMonitor() should have thrown";
  return ErrorCode::kRecordingFailed;
}

}  // namespace

TEST(ResolveMonitorTest, EmptyIdMeansPrimary) {
  FakeMonitorProvider provider;
  EXPECT_EQ(ResolveMonitor(provider, L"").id, L"\\\\.\\DISPLAY1");
}

TEST(ResolveMonitorTest, FindsMonitorById) {
  FakeMonitorProvider provider;
  const MonitorInfo monitor = ResolveMonitor(provider, L"\\\\.\\DISPLAY2");
  EXPECT_EQ(monitor.x, -1920);
  EXPECT_FALSE(monitor.is_primary);
}

TEST(ResolveMonitorTest, UnknownIdIsMonitorNotFound) {
  FakeMonitorProvider provider;
  EXPECT_EQ(ResolveError(provider, L"\\\\.\\DISPLAY9"), ErrorCode::kMonitorNotFound);
}

TEST(ResolveMonitorTest, NoMonitorsIsMonitorNotFound) {
  FakeMonitorProvider provider;
  provider.monitors.clear();
  EXPECT_EQ(ResolveError(provider, L""), ErrorCode::kMonitorNotFound);
}

// Uses the real display configuration.
TEST(Win32MonitorProviderTest, ListsConnectedMonitorsPrimaryFirst) {
  const auto monitors = Win32MonitorProvider().List();
  ASSERT_FALSE(monitors.empty());
  EXPECT_EQ(monitors.size(), static_cast<size_t>(GetSystemMetrics(SM_CMONITORS)));

  EXPECT_TRUE(monitors.front().is_primary);
  EXPECT_EQ(monitors.front().handle, MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
  EXPECT_EQ(std::count_if(monitors.begin(), monitors.end(),
                          [](const MonitorInfo& m) { return m.is_primary; }),
            1);

  for (const MonitorInfo& monitor : monitors) {
    EXPECT_EQ(monitor.id.rfind(L"\\\\.\\DISPLAY", 0), 0u) << monitor.id;
    EXPECT_GT(monitor.width, 0u);
    EXPECT_GT(monitor.height, 0u);
    EXPECT_NE(monitor.handle, nullptr);
    std::wprintf(L"  %ls \"%ls\" %ux%u at (%d, %d)%ls\n", monitor.id.c_str(),
                 monitor.name.c_str(), monitor.width, monitor.height, monitor.x, monitor.y,
                 monitor.is_primary ? L", primary" : L"");
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
