// Release acceptance: records the real main display through the real
// controller and session factory while a bar moves across a window, and
// prints frames, CPU and memory. Needs the Screen Recording permission (a
// plain executable uses the one of the app that started it). Built as its own
// program, dsr_macos_acceptance, because the window needs the main thread.
//
//   DSR_ACCEPTANCE_SECONDS=15 ./build/macos-test/dsr_macos_acceptance
//   ... --gtest_also_run_disabled_tests --gtest_filter='AcceptanceStress*'
#import <AppKit/AppKit.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <tuple>

#include "acceptance_utils.h"
#include "cg_monitor_provider.h"
#include "recorder_controller.h"
#include "sck_session_factory.h"
#include "temp_dir.h"
#include "video_test_utils.h"

@interface DSRMovingBarView : NSView
@end

@implementation DSRMovingBarView
- (void)drawRect:(NSRect)rect {
  [[NSColor blackColor] setFill];
  NSRectFill(self.bounds);
  const double now = std::chrono::duration<double>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count();
  const CGFloat width = self.bounds.size.width;
  const CGFloat x = std::fmod(now * width / 2, width);
  [[NSColor whiteColor] setFill];
  NSRectFill(NSMakeRect(x, 0, 40, self.bounds.size.height));
}
@end

namespace desktop_screen_recorder {
namespace test {
namespace {

// The controller with blocking calls.
class Recorder {
 public:
  Recorder()
      : controller_(
            [factory = SckSessionFactory(std::make_shared<CgMonitorProvider>())](
                const RecordingOptions& options) { return factory.Create(options); },
            [](RecordingState, const RecorderError* error) {
              if (error) ADD_FAILURE() << "async error: " << error->message;
            }) {}

  std::optional<RecorderError> Start(RecordingOptions options) {
    std::promise<std::optional<RecorderError>> done;
    controller_.Start(std::move(options),
                      [&done](std::optional<RecorderError> error) { done.set_value(error); });
    return done.get_future().get();
  }

  std::variant<RecordingResult, RecorderError> Stop() {
    std::promise<std::variant<RecordingResult, RecorderError>> done;
    controller_.Stop([&done](std::variant<RecordingResult, RecorderError> outcome) {
      done.set_value(std::move(outcome));
    });
    return done.get_future().get();
  }

  RecorderController& controller() { return controller_; }

 private:
  RecorderController controller_;
};

RecordingOptions OptionsFor(const std::string& path, uint32_t fps, bool hardware) {
  RecordingOptions options;
  options.output_path = path;
  options.fps = fps;
  options.hardware_encoder = hardware;
  return options;
}

void Sleep(double seconds) {
  std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
}

class AcceptanceTest : public ::testing::TestWithParam<std::tuple<uint32_t, bool>> {};

TEST_P(AcceptanceTest, RecordsTheMainDisplay) {
  const auto [fps, hardware] = GetParam();
  const double seconds = AcceptanceSeconds();
  TempDir dir;
  Recorder recorder;

  const double cpu_before = RecordingCpuSeconds();
  const auto wall_before = std::chrono::steady_clock::now();
  const auto start_error = recorder.Start(OptionsFor(dir.File("a.mp4"), fps, hardware));
  ASSERT_FALSE(start_error) << start_error->message;
  Sleep(seconds);
  const double memory = PhysFootprintMb();
  auto outcome = recorder.Stop();
  const double wall =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_before).count();
  const double cpu = RecordingCpuSeconds() - cpu_before;
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome))
      << std::get<RecorderError>(outcome).message;
  const auto& result = std::get<RecordingResult>(outcome);

  const VideoFileInfo file = ReadVideoFile(result.path);
  ASSERT_TRUE(file.readable);
  printf("[ %u fps %s ] %ux%u, %d frames in %.2f s (expected %.0f), CPU %.0f %% of one core, "
         "memory %.0f MB, encoder %s\n",
         fps, hardware ? "hardware" : "software", result.width, result.height, file.frames,
         file.duration, fps * file.duration, 100 * cpu / wall, memory,
         result.encoder.name.c_str());
  EXPECT_EQ(file.codec, "avc1");
  EXPECT_EQ(result.encoder.hardware, hardware);
  EXPECT_NEAR(file.duration, seconds, 0.5);
  EXPECT_NEAR(result.duration_hns / 1e7, file.duration, 0.05);
  EXPECT_GE(file.frames, static_cast<int>(fps * file.duration * 0.98));
}

INSTANTIATE_TEST_SUITE_P(Fps, AcceptanceTest,
                         ::testing::Combine(::testing::Values(15u, 24u, 30u, 60u),
                                            ::testing::Bool()),
                         [](const auto& info) {
                           return std::to_string(std::get<0>(info.param)) +
                                  (std::get<1>(info.param) ? "Hardware" : "Software");
                         });

TEST(ScaledAcceptanceTest, RecordsScaledDownTo720pAt60Fps) {
  TempDir dir;
  Recorder recorder;
  RecordingOptions options = OptionsFor(dir.File("a.mp4"), 60, false);
  options.resolution = VideoResolution::kP720;
  const double cpu_before = RecordingCpuSeconds();
  const auto wall_before = std::chrono::steady_clock::now();
  ASSERT_FALSE(recorder.Start(options));
  Sleep(AcceptanceSeconds());
  auto outcome = recorder.Stop();
  const double wall =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_before).count();
  const double cpu = RecordingCpuSeconds() - cpu_before;
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  const auto& result = std::get<RecordingResult>(outcome);
  printf("[ 720p60 software ] %ux%u, CPU %.0f %% of one core\n", result.width, result.height,
         100 * cpu / wall);
  EXPECT_LE(result.width, 1280u);
  EXPECT_LE(result.height, 720u);
  const VideoFileInfo file = ReadVideoFile(result.path);
  EXPECT_EQ(file.width, static_cast<int>(result.width));
  EXPECT_EQ(file.height, static_cast<int>(result.height));
}

TEST(PauseAcceptanceTest, LeavesThePauseOut) {
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(recorder.Start(OptionsFor(dir.File("a.mp4"), 30, true)));
  Sleep(1);
  ASSERT_FALSE(recorder.controller().Pause());
  Sleep(1);
  ASSERT_FALSE(recorder.controller().Resume());
  Sleep(1);
  auto outcome = recorder.Stop();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  const VideoFileInfo file = ReadVideoFile(std::get<RecordingResult>(outcome).path);
  EXPECT_NEAR(file.duration, 2.0, 0.3);
}

TEST(MonitorAcceptanceTest, AnUnknownMonitorFails) {
  TempDir dir;
  Recorder recorder;
  RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, false);
  options.source = MonitorTarget{"4242424242"};
  const auto error = recorder.Start(options);
  ASSERT_TRUE(error);
  EXPECT_EQ(error->code, ErrorCode::kMonitorNotFound);
}

TEST(MonitorAcceptanceTest, RecordsEveryListedMonitor) {
  const auto monitors = CgMonitorProvider().List();
  ASSERT_FALSE(monitors.empty());
  for (const auto& monitor : monitors) {
    TempDir dir;
    Recorder recorder;
    RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, true);
    options.source = MonitorTarget{monitor.id};
    ASSERT_FALSE(recorder.Start(options)) << monitor.id;
    Sleep(0.5);
    auto outcome = recorder.Stop();
    ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome)) << monitor.id;
    const auto& result = std::get<RecordingResult>(outcome);
    EXPECT_EQ(result.width, monitor.width & ~1u) << monitor.id;
    EXPECT_EQ(result.height, monitor.height & ~1u) << monitor.id;
  }
}

// 200 short recordings: open files, threads and memory must not grow.
TEST(AcceptanceStress, DISABLED_TwoHundredRecordingsDoNotLeak) {
  TempDir dir;
  Recorder recorder;
  auto record = [&](int i) {
    @autoreleasepool {
      ASSERT_FALSE(recorder.Start(OptionsFor(dir.File("a.mp4"), 30, i % 2 == 0)));
      Sleep(0.2);
      ASSERT_TRUE(std::holds_alternative<RecordingResult>(recorder.Stop()));
    }
  };
  for (int i = 0; i < 5; ++i) record(i);  // Warm up caches.
  Sleep(1);
  const int files = OpenFileCount();
  const int threads = ThreadCount();
  const double memory = PhysFootprintMb();
  printf("start: %d files, %d threads, %.1f MB\n", files, threads, memory);
  for (int i = 0; i < 200; ++i) {
    record(i);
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

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder

// The main thread runs the app (the window with the moving bar), the tests
// run on another one.
int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    DSRMovingBarView* view = [[DSRMovingBarView alloc] init];
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(200, 200, 800, 450)
                                                   styleMask:NSWindowStyleMaskBorderless
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];
    window.releasedWhenClosed = NO;
    window.level = NSFloatingWindowLevel;
    window.contentView = view;
    [window makeKeyAndOrderFront:nil];
    [NSTimer scheduledTimerWithTimeInterval:1.0 / 120
                                    repeats:YES
                                      block:^(NSTimer*) {
                                        view.needsDisplay = YES;
                                      }];
    [NSApp activateIgnoringOtherApps:YES];
    std::thread([] {
      int code;
      @autoreleasepool {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));  // Let the window appear.
        code = RUN_ALL_TESTS();
      }
      fflush(stdout);
      dispatch_async(dispatch_get_main_queue(), ^{
        exit(code);
      });
    }).detach();
    [NSApp run];
  }
  return 0;
}
