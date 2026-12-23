#include <gtest/gtest.h>

#include <thread>

#import <AppKit/AppKit.h>

#include "src/cg_monitor_provider.h"
#include "src/stream_configuration.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

TEST(ParseDisplayIdTest, AcceptsOnlyDisplayIds) {
  EXPECT_EQ(ParseDisplayId("1"), 1u);
  EXPECT_EQ(ParseDisplayId("4294967295"), 4294967295u);
  for (const char* bad : {"", "0", "-1", "4294967296", "12345678901", "1a", " 1", "HDMI-1"}) {
    EXPECT_FALSE(ParseDisplayId(bad).has_value()) << bad;
  }
}

TEST(VideoSizeForTest, LimitsTheSizeAndKeepsItEven) {
  const auto size = [](uint32_t w, uint32_t h, VideoResolution r) {
    const VideoSize s = VideoSizeFor({w, h}, r);
    return std::make_pair(s.width, s.height);
  };
  EXPECT_EQ(size(1920, 1080, VideoResolution::kOriginal), std::make_pair(1920u, 1080u));
  EXPECT_EQ(size(3024, 1964, VideoResolution::kP1080), std::make_pair(1662u, 1080u));
  EXPECT_EQ(size(1921, 1081, VideoResolution::kOriginal), std::make_pair(1920u, 1080u))
      << "H.264 needs even sizes";
  EXPECT_EQ(size(640, 392, VideoResolution::kP1080), std::make_pair(640u, 392u))
      << "Never scaled up";
  EXPECT_EQ(size(1, 1, VideoResolution::kOriginal), std::make_pair(2u, 2u));
}

// The displays of this Mac.
TEST(CgMonitorProviderTest, ListsTheMainDisplayFirst) {
  const auto monitors = CgMonitorProvider().List();
  ASSERT_FALSE(monitors.empty());
  EXPECT_TRUE(monitors.front().is_primary);
  EXPECT_EQ(monitors.front().x, 0);
  EXPECT_EQ(monitors.front().y, 0);
  EXPECT_EQ(monitors.front().id, std::to_string(CGMainDisplayID()));
  int primaries = 0;
  for (const MonitorInfo& monitor : monitors) {
    primaries += monitor.is_primary;
    EXPECT_GT(monitor.width, 0u);
    EXPECT_GT(monitor.height, 0u);
    const auto id = ParseDisplayId(monitor.id);
    ASSERT_TRUE(id.has_value()) << monitor.id;
    EXPECT_TRUE(IsDisplayOnline(*id));
    printf("monitor %s \"%s\" %dx%d at (%d, %d)%s\n", monitor.id.c_str(), monitor.name.c_str(),
           monitor.width, monitor.height, monitor.x, monitor.y,
           monitor.is_primary ? ", primary" : "");
  }
  EXPECT_EQ(primaries, 1);
  EXPECT_FALSE(monitors.front().name.empty()) << "The test runs on the main thread";
  EXPECT_FALSE(IsDisplayOnline(0x7fffffff));
}

TEST(CgMonitorProviderTest, NamesAreEmptyOffTheMainThread) {
  std::vector<MonitorInfo> monitors;
  std::thread([&] { monitors = CgMonitorProvider().List(); }).join();
  ASSERT_FALSE(monitors.empty());
  EXPECT_EQ(monitors.front().name, "");
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
