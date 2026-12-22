// Records every connected monitor through MonitorSessionFactory. Needs an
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

class MonitorSessionFactoryTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }

  std::shared_ptr<const IMonitorProvider> monitors_ =
      std::make_shared<const Win32MonitorProvider>();
  MonitorSessionFactory factory_{monitors_};
};

}  // namespace

TEST_F(MonitorSessionFactoryTest, RecordsEachMonitorAtItsSize) {
  for (const MonitorInfo& monitor : monitors_->List()) {
    SCOPED_TRACE(monitor.id);
    TempFile file(L"monitor.mp4");
    const RecordingOptions options{file.path(), 30, monitor.id};

    // Twice: the second session reuses the cached capture item.
    for (int i = 0; i < 2; ++i) {
      auto session = factory_.Create(options);
      session->Start(options, nullptr);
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

TEST_F(MonitorSessionFactoryTest, EmptyIdRecordsPrimaryMonitor) {
  const MonitorInfo primary = ResolveMonitor(*monitors_, L"");
  TempFile file(L"primary.mp4");
  const RecordingOptions options{file.path(), 30, L""};
  auto session = factory_.Create(options);
  session->Start(options, nullptr);
  std::this_thread::sleep_for(200ms);
  EXPECT_EQ(session->Stop().width, primary.width & ~1u);
}

TEST_F(MonitorSessionFactoryTest, ResolutionScalesThePrimaryMonitorDown) {
  const MonitorInfo primary = ResolveMonitor(*monitors_, L"");
  RecordingOptions options{L"", 30};
  options.resolution = VideoResolution::kP720;
  const VideoSize expected = FitResolution(primary.width, primary.height, options.resolution);
  if (expected.width == primary.width) GTEST_SKIP() << "The primary monitor is already small.";

  TempFile file(L"scaled.mp4");
  options.output_path = file.path();
  auto session = factory_.Create(options);
  session->Start(options, nullptr);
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

TEST_F(MonitorSessionFactoryTest, UnknownMonitorIsMonitorNotFound) {
  try {
    factory_.Create({L"unused.mp4", 30, L"\\\\.\\DISPLAY_MISSING"});
    FAIL() << "Create() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kMonitorNotFound);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
