// Acceptance of the recording options on the real screen: quality (bitrate),
// key frames, cursor. See acceptance_test.mm for how to run them.
#import <AppKit/AppKit.h>

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <tuple>

#include "acceptance_app.h"
#include "acceptance_recorder.h"
#include "bitrate_policy.h"
#include "temp_dir.h"
#include "video_test_utils.h"

// Random gray blocks of 16 points, new on every draw: busy content, so the
// bitrate reaches its target. (Blocks of 4 points are beyond what either
// encoder can bring down to the low target: ~2.7 Mbit/s for 1.24 at 540p.)
@interface DSRNoiseView : NSView
@end

@implementation DSRNoiseView
- (void)drawRect:(NSRect)rect {
  const NSInteger width = 60, height = 34;
  NSBitmapImageRep* bitmap =
      [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                              pixelsWide:width
                                              pixelsHigh:height
                                           bitsPerSample:8
                                         samplesPerPixel:1
                                                hasAlpha:NO
                                                isPlanar:NO
                                          colorSpaceName:NSDeviceWhiteColorSpace
                                             bytesPerRow:width
                                            bitsPerPixel:8];
  arc4random_buf(bitmap.bitmapData, width * height);
  [bitmap drawInRect:self.bounds
            fromRect:NSZeroRect
           operation:NSCompositingOperationCopy
            fraction:1
          respectFlipped:NO
               hints:@{NSImageHintInterpolation : @(NSImageInterpolationNone)}];
}
@end

namespace desktop_screen_recorder {
namespace test {
namespace {

// A window of noise above the others while it lives.
class NoiseWindow {
 public:
  NoiseWindow() {
    __block NSWindow* window;
    __block NSTimer* timer;
    OnMain(^{
      DSRNoiseView* view = [[DSRNoiseView alloc] init];
      window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 960, 540)
                                           styleMask:NSWindowStyleMaskBorderless
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
      window.releasedWhenClosed = NO;
      window.level = NSStatusWindowLevel;
      window.contentView = view;
      [window orderFrontRegardless];
      timer = [NSTimer scheduledTimerWithTimeInterval:1.0 / 60
                                              repeats:YES
                                                block:^(NSTimer*) {
                                                  view.needsDisplay = YES;
                                                }];
    });
    window_ = window;
    timer_ = timer;
    Sleep(0.3);
  }
  ~NoiseWindow() {
    NSWindow* window = window_;
    NSTimer* timer = timer_;
    OnMain(^{
      [timer invalidate];
      [window close];
    });
  }

  // The window's pixels, relative to the main display.
  FrameRect Rect() const {
    __block FrameRect rect;
    NSWindow* window = window_;
    OnMain(^{
      const NSRect frame = window.frame;
      const CGFloat scale = window.backingScaleFactor;
      const CGFloat top = NSScreen.screens.firstObject.frame.size.height;
      rect = {static_cast<uint32_t>(frame.origin.x * scale),
              static_cast<uint32_t>((top - NSMaxY(frame)) * scale),
              static_cast<uint32_t>(frame.size.width * scale),
              static_cast<uint32_t>(frame.size.height * scale)};
    });
    return rect;
  }

 private:
  NSWindow* window_;
  NSTimer* timer_;
};

RecordingResult RecordFor(Recorder& recorder, const RecordingOptions& options, double seconds) {
  const auto error = recorder.Start(options);
  if (error) {
    ADD_FAILURE() << error->message;
    return {};
  }
  Sleep(seconds);
  auto outcome = recorder.Stop();
  if (auto* failure = std::get_if<RecorderError>(&outcome)) {
    ADD_FAILURE() << failure->message;
    return {};
  }
  return std::get<RecordingResult>(outcome);
}

class QualityAcceptanceTest : public ::testing::TestWithParam<bool> {};

// The bitrate follows the quality; rate control needs a few seconds, so the
// recordings are 8 s long. Measured at 540p30: hardware 100 % of the target,
// software 89-129 % (it overshoots the low ones, undershoots the high one).
TEST_P(QualityAcceptanceTest, TheBitrateFollowsTheQuality) {
  const bool hardware = GetParam();
  NoiseWindow noise;
  TempDir dir;
  Recorder recorder;
  double previous = 0;
  for (const VideoQuality quality : {VideoQuality::kLow, VideoQuality::kMedium, VideoQuality::kHigh}) {
    RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, hardware);
    options.quality = quality;
    options.source = RegionTarget{"", noise.Rect()};
    const RecordingResult result = RecordFor(recorder, options, 8);
    const VideoFileInfo file = ReadVideoFile(result.path);
    const double target = BitrateFor(quality, result.width, result.height, 30);
    printf("[ %s quality %d ] %ux%u, %.2f Mbit/s of %.2f (%.0f %%)\n",
           hardware ? "hardware" : "software", static_cast<int>(quality), result.width,
           result.height, file.bitrate / 1e6, target / 1e6, 100 * file.bitrate / target);
    EXPECT_GT(file.bitrate, previous);
    EXPECT_GT(file.bitrate, 0.6 * target);
    EXPECT_LT(file.bitrate, 1.5 * target);
    previous = file.bitrate;
  }
}

INSTANTIATE_TEST_SUITE_P(Encoders, QualityAcceptanceTest, ::testing::Bool(),
                         [](const auto& info) { return info.param ? "Hardware" : "Software"; });

class KeyFrameAcceptanceTest : public ::testing::TestWithParam<bool> {};

TEST_P(KeyFrameAcceptanceTest, AKeyFrameEveryTwoSeconds) {
  TempDir dir;
  Recorder recorder;
  const RecordingResult result =
      RecordFor(recorder, OptionsFor(dir.File("a.mp4"), 30, GetParam()), 7);
  const VideoFileInfo file = ReadVideoFile(result.path);
  std::string times;
  for (double t : file.key_frames) times += std::to_string(t) + " ";
  printf("key frames at %s\n", times.c_str());
  ASSERT_GE(file.key_frames.size(), 4u);
  EXPECT_EQ(file.key_frames.front(), 0);
  for (size_t i = 1; i < file.key_frames.size(); ++i) {
    EXPECT_LE(file.key_frames[i] - file.key_frames[i - 1], 2.0 + 1e-6);
  }
}

INSTANTIATE_TEST_SUITE_P(Encoders, KeyFrameAcceptanceTest, ::testing::Bool(),
                         [](const auto& info) { return info.param ? "Hardware" : "Software"; });

// A plain red window above the others with the cursor in its middle, while
// it lives; the cursor goes back where it was afterwards.
class CursorOnRedWindow {
 public:
  CursorOnRedWindow() {
    CGEventRef event = CGEventCreate(nullptr);
    saved_ = CGEventGetLocation(event);
    CFRelease(event);
    __block NSWindow* window;
    __block CGPoint center;
    __block FrameRect rect;
    OnMain(^{
      window = [[NSWindow alloc] initWithContentRect:NSMakeRect(300, 300, 300, 200)
                                           styleMask:NSWindowStyleMaskBorderless
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
      window.releasedWhenClosed = NO;
      window.level = NSStatusWindowLevel;
      window.backgroundColor = [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1];
      [window orderFrontRegardless];
      const NSRect frame = window.frame;
      const CGFloat top = NSScreen.screens.firstObject.frame.size.height;
      const CGFloat scale = window.backingScaleFactor;
      // Global coordinates of CoreGraphics: points, origin at the top left.
      center = CGPointMake(NSMidX(frame), top - NSMidY(frame));
      // The arrow points up left from its tip: a small region there is
      // mostly arrow.
      rect = {static_cast<uint32_t>((center.x - 4) * scale),
              static_cast<uint32_t>((center.y - 4) * scale), static_cast<uint32_t>(40 * scale),
              static_cast<uint32_t>(40 * scale)};
    });
    window_ = window;
    rect_ = rect;
    center_ = center;
    MoveTo(center);
    Sleep(0.3);
  }
  ~CursorOnRedWindow() {
    CGWarpMouseCursorPosition(saved_);
    NSWindow* window = window_;
    OnMain(^{
      [window close];
    });
  }

  // 40x40 points at the cursor's tip, in pixels of the main display.
  FrameRect Rect() const { return rect_; }

  // Moves the cursor by a point and back for |seconds|: ScreenCaptureKit
  // sends a new frame (with the cursor) only when something changes.
  void Wiggle(double seconds) {
    for (int i = 0; i < seconds * 20; ++i) {
      MoveTo(CGPointMake(center_.x + (i % 2), center_.y));
      Sleep(0.05);
    }
    MoveTo(center_);
  }

 private:
  // A move event also shows a cursor that was hidden while typing.
  static void MoveTo(CGPoint point) {
    CGWarpMouseCursorPosition(point);
    CGEventRef move =
        CGEventCreateMouseEvent(nullptr, kCGEventMouseMoved, point, kCGMouseButtonLeft);
    CGEventPost(kCGHIDEventTap, move);
    CFRelease(move);
  }

  CGPoint saved_;
  CGPoint center_;
  NSWindow* window_;
  FrameRect rect_;
};

// The cursor is drawn only with showCursor.
TEST(CursorAcceptanceTest, TheCursorIsDrawnOnlyWhenAsked) {
  CursorOnRedWindow cursor;
  TempDir dir;
  Recorder recorder;
  double cr[2] = {};
  for (const bool show : {false, true}) {
    RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, true);
    options.source = RegionTarget{"", cursor.Rect()};
    options.show_cursor = show;
    ASSERT_FALSE(recorder.Start(options));
    cursor.Wiggle(1);
    auto outcome = recorder.Stop();
    ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
    const VideoFileInfo file = ReadVideoFile(std::get<RecordingResult>(outcome).path);
    printf("showCursor %d: Cr of the first frame %.1f, average Y of the frames %.1f..%.1f\n",
           show, file.cr, file.y_min, file.y_max);
    cr[show] = file.cr;
  }
  // The red window (Cr 220), not something in front of it. The arrow, black
  // and white, covers ~6 % of the region: Cr 220 -> 214.
  EXPECT_GT(cr[0], 215);
  EXPECT_GT(cr[0] - cr[1], 3);
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
