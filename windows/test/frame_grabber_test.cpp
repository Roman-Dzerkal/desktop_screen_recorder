// Grabs real monitors and windows. Needs an interactive desktop session.

#include <gtest/gtest.h>

#include <functional>
#include <memory>

#include "src/capture_planner.h"
#include "src/wgc_capture.h"
#include "src/wgc_frame_grabber.h"
#include "src/win32_monitor_provider.h"
#include "test/test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

class WgcFrameGrabberTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }

  MonitorInfo Primary() { return ResolveMonitor(*monitors_, L""); }

  std::shared_ptr<const Win32MonitorProvider> monitors_ =
      std::make_shared<const Win32MonitorProvider>();
  WgcFrameGrabber grabber_{std::make_shared<CapturePlanner>(monitors_)};
};

ErrorCode CodeOf(const std::function<void()>& action) {
  try {
    action();
  } catch (const RecorderErrorException& e) {
    return e.error().code;
  }
  ADD_FAILURE() << "Expected an exception.";
  return ErrorCode::kRecordingFailed;
}

const uint8_t* PixelAt(const BgraImage& image, uint32_t x, uint32_t y) {
  return image.pixels.data() + (size_t{y} * image.width + x) * 4;
}

}  // namespace

TEST_F(WgcFrameGrabberTest, GrabsThePrimaryMonitorAtItsSize) {
  const MonitorInfo monitor = Primary();
  const BgraImage image = grabber_.Grab(MonitorTarget{}, true, VideoResolution::kOriginal);
  EXPECT_EQ(image.width, monitor.width);
  EXPECT_EQ(image.height, monitor.height);
  ASSERT_EQ(image.pixels.size(), size_t{image.width} * image.height * 4);
  EXPECT_EQ(PixelAt(image, image.width / 2, image.height / 2)[3], 255);
}

TEST_F(WgcFrameGrabberTest, ScalesDownToTheResolution) {
  const MonitorInfo monitor = Primary();
  const VideoSize expected = FitResolution(monitor.width, monitor.height, VideoResolution::kP720);
  const BgraImage image = grabber_.Grab(MonitorTarget{}, false, VideoResolution::kP720);
  EXPECT_EQ(image.width, expected.width);
  EXPECT_EQ(image.height, expected.height);
}

TEST_F(WgcFrameGrabberTest, GrabsARegion) {
  const BgraImage image = grabber_.Grab(RegionTarget{L"", FrameRect{10, 20, 300, 200}}, true,
                                        VideoResolution::kOriginal);
  EXPECT_EQ(image.width, 300u);
  EXPECT_EQ(image.height, 200u);
}

TEST_F(WgcFrameGrabberTest, RegionOutsideTheMonitorIsInvalidRegion) {
  const MonitorInfo monitor = Primary();
  EXPECT_EQ(CodeOf([&] {
              grabber_.Grab(RegionTarget{L"", FrameRect{monitor.width - 10, 0, 20, 20}}, true,
                            VideoResolution::kOriginal);
            }),
            ErrorCode::kInvalidRegion);
}

TEST_F(WgcFrameGrabberTest, GrabsAWindowWithItsContent) {
  TestWindow window(L"Screenshot test", 400, 300, RGB(255, 0, 0));
  const BgraImage image =
      grabber_.Grab(WindowTarget{window.handle()}, false, VideoResolution::kOriginal);
  EXPECT_GE(image.width, 300u);
  EXPECT_GE(image.height, 200u);
  const uint8_t* center = PixelAt(image, image.width / 2, image.height / 2);
  EXPECT_EQ(center[0], 0);    // B
  EXPECT_EQ(center[1], 0);    // G
  EXPECT_EQ(center[2], 255);  // R
}

TEST_F(WgcFrameGrabberTest, MinimizedWindowIsCaptureUnavailable) {
  TestWindow window(L"Minimized screenshot test", 400, 300, RGB(0, 0, 255));
  ShowWindow(window.handle(), SW_MINIMIZE);
  Sleep(300);
  EXPECT_EQ(CodeOf([&] {
              grabber_.Grab(WindowTarget{window.handle()}, true, VideoResolution::kOriginal);
            }),
            ErrorCode::kCaptureUnavailable);
}

TEST_F(WgcFrameGrabberTest, ClosedWindowIsWindowNotFound) {
  HWND handle;
  {
    TestWindow window(L"Closed screenshot test", 400, 300, RGB(0, 255, 0));
    handle = window.handle();
  }
  EXPECT_EQ(CodeOf([&] {
              grabber_.Grab(WindowTarget{handle}, true, VideoResolution::kOriginal);
            }),
            ErrorCode::kWindowNotFound);
}

TEST_F(WgcFrameGrabberTest, RepeatedGrabsWork) {
  for (int i = 0; i < 10; ++i) {
    const BgraImage image = grabber_.Grab(MonitorTarget{}, true, VideoResolution::kP720);
    EXPECT_GT(image.width, 0u);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
