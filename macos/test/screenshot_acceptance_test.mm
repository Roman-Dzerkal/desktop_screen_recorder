// Takes screenshots of the real screen through SckFrameGrabber and
// ScreenshotService: a monitor, a region (also an odd size), the titled test
// window, the cursor, the picker path with a fake dialog, and 200
// screenshots for leaks. The window server clips the window's sRGB red to
// the display's gamut (255 50 0 on the test monitor).
#import <AppKit/AppKit.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>

#include "acceptance_app.h"
#include "acceptance_recorder.h"
#include "acceptance_utils.h"
#include "cg_monitor_provider.h"
#include "cursor_window.h"
#include "fake_system_picker.h"
#include "image_test_utils.h"
#include "pasteboard_clipboard.h"
#include "sck_frame_grabber.h"
#include "screenshot_service.h"
#include "shareable_content.h"
#include "stream_configuration.h"
#include "temp_dir.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

class ScreenshotAcceptanceTest : public ::testing::Test {
 protected:
  SckFrameGrabber Grabber() {
    return SckFrameGrabber(SckContentPlanner(
        std::make_shared<CgMonitorProvider>(),
        std::make_shared<RememberingPicker>(std::make_unique<FakeSystemPicker>(picker_),
                                            IsFilterCapturable)));
  }

  ErrorCode ErrorOf(const CaptureTarget& target) {
    try {
      Grabber().Grab(target, false, VideoResolution::kOriginal);
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
    return ErrorCode::kRecordingFailed;
  }

  const MonitorInfo primary_ = CgMonitorProvider().List().front();
  std::shared_ptr<FakePickerControl> picker_ = std::make_shared<FakePickerControl>();
};

CGWindowID TestWindowId() {
  __block CGWindowID id = 0;
  OnMain(^{
    id = static_cast<CGWindowID>(TestWindow().windowNumber);
    [TestWindow() orderFrontRegardless];
  });
  return id;
}

// Pixels that are clearly not the red of the window.
int NotRed(const BgraImage& image) {
  int count = 0;
  for (uint32_t y = 0; y < image.height; ++y) {
    for (uint32_t x = 0; x < image.width; ++x) {
      const Rgb p = PixelOf(image, x, y);
      if (p.r < 180 || p.g > 120 || p.b > 120) ++count;
    }
  }
  return count;
}

}  // namespace

TEST_F(ScreenshotAcceptanceTest, TakesTheMonitorAtItsSizeOrScaledDown) {
  const auto start = std::chrono::steady_clock::now();
  const BgraImage full = Grabber().Grab(MonitorTarget{}, true, VideoResolution::kOriginal);
  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  printf("  %ux%u in %.0f ms\n", full.width, full.height, ms);
  EXPECT_EQ(full.width, primary_.width);
  EXPECT_EQ(full.height, primary_.height);
  const BgraImage small = Grabber().Grab(MonitorTarget{primary_.id}, true, VideoResolution::kP720);
  const VideoSize fitted = FitResolution(primary_.width, primary_.height, VideoResolution::kP720);
  EXPECT_EQ(small.width, fitted.width);
  EXPECT_EQ(small.height, fitted.height);
}

TEST_F(ScreenshotAcceptanceTest, ARegionKeepsAnOddSize) {
  const BgraImage image = Grabber().Grab(
      RegionTarget{"", {primary_.width - 641, 100, 641, 361}}, false, VideoResolution::kOriginal);
  EXPECT_EQ(image.width, 641u);
  EXPECT_EQ(image.height, 361u);
}

// The region is inside a red window; the cursor is drawn only when asked.
TEST_F(ScreenshotAcceptanceTest, CropsTheRegionAndDrawsTheCursor) {
  CursorOnRedWindow window;
  const FrameRect rect = window.Rect();
  const BgraImage without = Grabber().Grab(RegionTarget{"", rect}, false, VideoResolution::kOriginal);
  const BgraImage with = Grabber().Grab(RegionTarget{"", rect}, true, VideoResolution::kOriginal);
  ASSERT_EQ(without.width, rect.width);
  ASSERT_EQ(with.width, rect.width);
  const Rgb corner = PixelOf(without, rect.width - 2, rect.height - 2);
  printf("  red window: %d %d %d; pixels not red: %d without the cursor, %d with it\n", corner.r,
         corner.g, corner.b, NotRed(without), NotRed(with));
  EXPECT_EQ(NotRed(without), 0);
  EXPECT_GT(NotRed(with), 50);
}

TEST_F(ScreenshotAcceptanceTest, TakesTheWindowAtItsSize) {
  const CGWindowID id = TestWindowId();
  Sleep(0.3);
  SCContentFilter* filter = nil;
  for (SCWindow* window in GetShareableContent().windows) {
    if (window.windowID == id) {
      filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:window];
    }
  }
  ASSERT_TRUE(filter);
  const VideoSize size = FilterPixelSize(filter);
  const BgraImage image = Grabber().Grab(WindowTarget{id}, false, VideoResolution::kOriginal);
  // ScreenCaptureKit adds a point or two of border to an active window's
  // frame, which can change between the two calls.
  EXPECT_NEAR(image.width, size.width, 4);
  EXPECT_NEAR(image.height, size.height, 4);
  // Below the title bar, away from the moving bar's start.
  const Rgb inside = PixelOf(image, image.width / 2, image.height * 3 / 4);
  printf("  window %ux%u, inside %d %d %d\n", image.width, image.height, inside.r, inside.g,
         inside.b);
  EXPECT_GT(inside.r, 200);
  EXPECT_LT(inside.b, 60);
}

TEST_F(ScreenshotAcceptanceTest, AMinimizedWindowIsCaptureUnavailable) {
  const CGWindowID id = TestWindowId();
  OnMain(^{
    [TestWindow() miniaturize:nil];
  });
  Sleep(1);
  const ErrorCode code = ErrorOf(WindowTarget{id});
  OnMain(^{
    [TestWindow() deminiaturize:nil];
  });
  Sleep(1);
  EXPECT_EQ(code, ErrorCode::kCaptureUnavailable);
  EXPECT_EQ(ErrorOf(WindowTarget{0xFFFFFFF0u}), ErrorCode::kWindowNotFound);
  EXPECT_EQ(ErrorOf(MonitorTarget{"999999"}), ErrorCode::kMonitorNotFound);
  EXPECT_EQ(ErrorOf(RegionTarget{"", {primary_.width - 1, 0, 2, 2}}), ErrorCode::kInvalidRegion);
}

TEST_F(ScreenshotAcceptanceTest, TakesWhatWasChosenInThePicker) {
  for (SCDisplay* display in GetShareableContent().displays) {
    if (display.displayID == CGMainDisplayID()) {
      picker_->choice = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
    }
  }
  ASSERT_TRUE(picker_->choice);
  const BgraImage image = Grabber().Grab(SystemPickerTarget{}, true, VideoResolution::kOriginal);
  EXPECT_EQ(image.width, primary_.width);
  EXPECT_EQ(picker_->shown, 1);
  picker_->choice = nil;
  EXPECT_EQ(ErrorOf(SystemPickerTarget{}), ErrorCode::kSelectionCancelled);
}

// Files in every format through the service (the clipboard has its unit
// test: it would replace what the user copied).
TEST_F(ScreenshotAcceptanceTest, WritesEveryFormat) {
  TempDir dir;
  ScreenshotService service(std::make_unique<SckFrameGrabber>(Grabber()),
                            std::make_shared<PasteboardClipboard>());
  for (const ImageFormat format : {ImageFormat::kPng, ImageFormat::kJpeg, ImageFormat::kWebp}) {
    const std::string path = dir.File("shot." + std::to_string(static_cast<int>(format)));
    ScreenshotRequest request{MonitorTarget{}, FileDestination{path}, format, 80};
    request.resolution = VideoResolution::kP1080;
    const auto start = std::chrono::steady_clock::now();
    const ScreenshotResult result = service.Take(request);
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const auto bytes = ReadBytes(path);
    printf("  format %d: %ux%u, %zu KB in %.0f ms\n", static_cast<int>(format), result.width,
           result.height, bytes.size() / 1024, ms);
    const BgraImage decoded = DecodeImage(bytes);
    EXPECT_EQ(decoded.width, result.width);
    EXPECT_EQ(decoded.height, result.height);
  }
}

TEST(AcceptanceStress, DISABLED_TwoHundredScreenshotsDoNotLeak) {
  TempDir dir;
  ScreenshotService service(
      std::make_unique<SckFrameGrabber>(SckContentPlanner(
          std::make_shared<CgMonitorProvider>(),
          std::make_shared<RememberingPicker>(
              std::make_unique<FakeSystemPicker>(std::make_shared<FakePickerControl>()),
              IsFilterCapturable))),
      std::make_shared<PasteboardClipboard>());
  const ImageFormat formats[] = {ImageFormat::kPng, ImageFormat::kJpeg, ImageFormat::kWebp};
  auto take = [&](int i) {
    @autoreleasepool {
      service.Take({MonitorTarget{}, FileDestination{dir.File("a")}, formats[i % 3], 80});
    }
  };
  for (int i = 0; i < 5; ++i) take(i);  // Warm up caches.
  Sleep(1);
  const int files = OpenFileCount();
  const int threads = ThreadCount();
  const double memory = PhysFootprintMb();
  printf("start: %d files, %d threads, %.1f MB\n", files, threads, memory);
  for (int i = 0; i < 200; ++i) {
    take(i);
    if ((i + 1) % 50 == 0) {
      printf("%3d: %d files, %d threads, %.1f MB\n", i + 1, OpenFileCount(), ThreadCount(),
             PhysFootprintMb());
    }
  }
  Sleep(1);
  EXPECT_LE(OpenFileCount(), files + 2);
  EXPECT_LE(ThreadCount(), threads + 4);
  EXPECT_LE(PhysFootprintMb(), memory + 30);
}

}  // namespace test
}  // namespace desktop_screen_recorder
