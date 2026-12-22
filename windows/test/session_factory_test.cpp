// Records every connected monitor through WgcSessionFactory. Needs an
// interactive desktop session.

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <thread>

#include "src/session_factory.h"
#include "src/wgc_capture.h"
#include "src/win32_monitor_provider.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

class WgcSessionFactoryTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }

  std::shared_ptr<const IMonitorProvider> monitors_ =
      std::make_shared<const Win32MonitorProvider>();
  WgcSessionFactory factory_{monitors_};
};

}  // namespace

TEST_F(WgcSessionFactoryTest, RecordsEachMonitorAtItsSize) {
  for (const MonitorInfo& monitor : monitors_->List()) {
    SCOPED_TRACE(monitor.id);
    TempFile file(L"monitor.mp4");
    const RecordingOptions options{file.path(), 30, MonitorTarget{monitor.id}};

    // Twice: the second session reuses the cached capture item.
    for (int i = 0; i < 2; ++i) {
      auto session = factory_.Create(options);
      session->Start(options, nullptr, nullptr);
      std::this_thread::sleep_for(300ms);
      const RecordingSummary summary = session->Stop();

      // Sizes are rounded down to even for H.264.
      EXPECT_EQ(summary.width, monitor.width & ~1u);
      EXPECT_EQ(summary.height, monitor.height & ~1u);
      Mp4Info info;
      ASSERT_TRUE(InspectMp4(file.path(), &info));
      EXPECT_EQ(info.width, summary.width);
    }
  }
}

TEST_F(WgcSessionFactoryTest, EmptyIdRecordsPrimaryMonitor) {
  const MonitorInfo primary = ResolveMonitor(*monitors_, L"");
  TempFile file(L"primary.mp4");
  const RecordingOptions options{file.path(), 30, MonitorTarget{}};
  auto session = factory_.Create(options);
  session->Start(options, nullptr, nullptr);
  std::this_thread::sleep_for(200ms);
  EXPECT_EQ(session->Stop().width, primary.width & ~1u);
}

TEST_F(WgcSessionFactoryTest, ResolutionScalesThePrimaryMonitorDown) {
  const MonitorInfo primary = ResolveMonitor(*monitors_, L"");
  RecordingOptions options{L"", 30};
  options.resolution = VideoResolution::kP720;
  const VideoSize expected = FitResolution(primary.width, primary.height, options.resolution);
  if (expected.width == primary.width) GTEST_SKIP() << "The primary monitor is already small.";

  TempFile file(L"scaled.mp4");
  options.output_path = file.path();
  auto session = factory_.Create(options);
  session->Start(options, nullptr, nullptr);
  std::this_thread::sleep_for(500ms);
  const RecordingSummary summary = session->Stop();
  EXPECT_EQ(summary.width, expected.width);
  EXPECT_EQ(summary.height, expected.height);
  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.width, expected.width);
  EXPECT_EQ(info.height, expected.height);
  EXPECT_GE(info.frames, 10);
}

TEST_F(WgcSessionFactoryTest, RecordsARegionOfEachMonitor) {
  for (const MonitorInfo& monitor : monitors_->List()) {
    SCOPED_TRACE(monitor.id);
    TempFile file(L"region.mp4");
    // Bottom-right corner, odd size: the encoder rounds it down to even.
    const FrameRect rect{static_cast<uint32_t>(monitor.width) - 641,
                         static_cast<uint32_t>(monitor.height) - 361, 641, 361};
    const RecordingOptions options{file.path(), 30, RegionTarget{monitor.id, rect}};
    auto session = factory_.Create(options);
    session->Start(options, nullptr, nullptr);
    std::this_thread::sleep_for(300ms);
    const RecordingSummary summary = session->Stop();
    EXPECT_EQ(summary.width, 640u);
    EXPECT_EQ(summary.height, 360u);
    Mp4Info info;
    ASSERT_TRUE(InspectMp4(file.path(), &info));
    EXPECT_EQ(info.width, 640u);
    EXPECT_EQ(info.height, 360u);
    EXPECT_GE(info.frames, 5);
  }
}

TEST_F(WgcSessionFactoryTest, RegionIsScaledDownToTheResolutionLimit) {
  const MonitorInfo primary = ResolveMonitor(*monitors_, L"");
  if (primary.width < 1600 || primary.height < 900) GTEST_SKIP() << "Monitor too small.";
  TempFile file(L"region_scaled.mp4");
  RecordingOptions options{file.path(), 30, RegionTarget{L"", FrameRect{0, 0, 1600, 900}}};
  options.resolution = VideoResolution::kP720;
  auto session = factory_.Create(options);
  session->Start(options, nullptr, nullptr);
  std::this_thread::sleep_for(300ms);
  const RecordingSummary summary = session->Stop();
  EXPECT_EQ(summary.width, 1280u);
  EXPECT_EQ(summary.height, 720u);
}

TEST_F(WgcSessionFactoryTest, RegionOutsideTheMonitorIsInvalidRegion) {
  const MonitorInfo primary = ResolveMonitor(*monitors_, L"");
  const uint32_t width = static_cast<uint32_t>(primary.width);
  const uint32_t height = static_cast<uint32_t>(primary.height);
  const FrameRect invalid[] = {
      {1, 0, width, height},           // One pixel too wide.
      {0, 1, width, height},           // One pixel too tall.
      {width, 0, 2, 2},                // Starts right of the monitor.
      {0, 0, 1, 10},                   // Too small.
      {UINT32_MAX - 1, 0, 10, 10},     // x + width wraps around in 32 bits.
  };
  for (const FrameRect& rect : invalid) {
    SCOPED_TRACE(testing::Message() << rect.x << "," << rect.y << " " << rect.width << "x"
                                    << rect.height);
    try {
      factory_.Create({L"unused.mp4", 30, RegionTarget{L"", rect}});
      ADD_FAILURE() << "Create() should have thrown";
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kInvalidRegion);
    }
  }
}

TEST_F(WgcSessionFactoryTest, RegionOnUnknownMonitorIsMonitorNotFound) {
  try {
    factory_.Create({L"unused.mp4", 30, RegionTarget{L"\\\\.\\DISPLAY_MISSING", {0, 0, 10, 10}}});
    FAIL() << "Create() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kMonitorNotFound);
  }
}

TEST_F(WgcSessionFactoryTest, SystemPickerIsUnsupported) {
  try {
    factory_.Create({L"unused.mp4", 30, SystemPickerTarget{}});
    FAIL() << "Create() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kUnsupportedPlatform);
  }
}

TEST_F(WgcSessionFactoryTest, UnknownMonitorIsMonitorNotFound) {
  try {
    factory_.Create({L"unused.mp4", 30, MonitorTarget{L"\\\\.\\DISPLAY_MISSING"}});
    FAIL() << "Create() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kMonitorNotFound);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
