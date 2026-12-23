// Acceptance of the capture sources other than a whole monitor: windows (the
// app's titled window and a window of a child process), regions and the
// system picker (a fake dialog that chooses the main display: the real one
// needs a user). See acceptance_test.mm for how to run them.
#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <gtest/gtest.h>

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include <chrono>
#include <optional>
#include <string>

#include "acceptance_app.h"
#include "acceptance_recorder.h"
#include "acceptance_utils.h"
#include "cg_monitor_provider.h"
#include "sck_window_provider.h"
#include "shareable_content.h"
#include "temp_dir.h"
#include "video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

using std::chrono::milliseconds;

CGWindowID TestWindowId() {
  __block CGWindowID id = 0;
  OnMain(^{
    id = static_cast<CGWindowID>(TestWindow().windowNumber);
  });
  return id;
}

std::optional<WindowInfo> FindWindow(CGWindowID id) {
  for (const WindowInfo& window : SckWindowProvider().List()) {
    if (window.handle == id) return window;
  }
  return std::nullopt;
}

std::optional<WindowInfo> FindWindow(const std::string& title) {
  for (const WindowInfo& window : SckWindowProvider().List()) {
    if (window.title == title) return window;
  }
  return std::nullopt;
}

// Waits up to 3 s until the test window is (not) minimized in the list.
bool WaitMinimized(bool minimized) {
  for (int i = 0; i < 30; ++i) {
    const auto window = FindWindow(TestWindowId());
    if (window && window->is_minimized == minimized) return true;
    Sleep(0.1);
  }
  return false;
}

RecordingOptions WindowOptions(const std::string& path, CGWindowID id) {
  RecordingOptions options = OptionsFor(path, 30, true);
  options.source = WindowTarget{id};
  return options;
}

RecordingResult StopOk(Recorder& recorder) {
  auto outcome = recorder.Stop();
  if (auto* error = std::get_if<RecorderError>(&outcome)) {
    ADD_FAILURE() << error->message;
    return {};
  }
  return std::get<RecordingResult>(outcome);
}

// A window of another process that closes after |seconds|.
class ChildWindow {
 public:
  ChildWindow(const char* title, double seconds) {
    const std::string duration = std::to_string(seconds);
    char* argv[] = {const_cast<char*>(ProgramPath().c_str()),
                    const_cast<char*>("--child-window"), const_cast<char*>(title),
                    const_cast<char*>(duration.c_str()), nullptr};
    if (posix_spawn(&pid_, ProgramPath().c_str(), nullptr, nullptr, argv, nullptr) != 0) pid_ = 0;
  }
  ~ChildWindow() {
    if (pid_ == 0) return;
    kill(pid_, SIGKILL);
    waitpid(pid_, nullptr, 0);
  }

 private:
  pid_t pid_ = 0;
};

std::optional<WindowInfo> WaitForWindow(const std::string& title) {
  for (int i = 0; i < 50; ++i) {
    if (auto window = FindWindow(title)) return window;
    Sleep(0.1);
  }
  return std::nullopt;
}

TEST(WindowAcceptanceTest, ListsTheTestWindow) {
  const auto window = FindWindow(TestWindowId());
  ASSERT_TRUE(window);
  EXPECT_EQ(window->title, kTestWindowTitle);
  EXPECT_EQ(window->process_name, "dsr_macos_acceptance");
  EXPECT_FALSE(window->is_minimized);
  // One scale. ScreenCaptureKit adds a point or two of border to the frame of
  // an active window; the height includes the title bar.
  EXPECT_NEAR(window->width, 501, 2);
  EXPECT_GT(window->height, 301u);
  for (const WindowInfo& other : SckWindowProvider().List()) EXPECT_FALSE(other.title.empty());
}

TEST(WindowAcceptanceTest, ListsWindowsOnTheMainThread) {
  // The channel handler lists them there: the answer must not need it.
  __block size_t count = 0;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  dispatch_async(dispatch_get_main_queue(), ^{
    count = SckWindowProvider().List().size();
    dispatch_semaphore_signal(done);
  });
  ASSERT_EQ(dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)), 0);
  EXPECT_GT(count, 0u);
}

TEST(WindowAcceptanceTest, RecordsTheTestWindow) {
  const auto window = FindWindow(TestWindowId());
  ASSERT_TRUE(window);
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(recorder.Start(WindowOptions(dir.File("a.mp4"), window->handle)));
  Sleep(1);
  const RecordingResult result = StopOk(recorder);
  EXPECT_EQ(result.width, window->width & ~1u);
  EXPECT_EQ(result.height, window->height & ~1u);
  const VideoFileInfo file = ReadVideoFile(result.path);
  EXPECT_EQ(file.width, static_cast<int>(result.width));
  EXPECT_GE(file.frames, 27);
}

TEST(WindowAcceptanceTest, KeepsTheVideoSizeWhenTheWindowIsResized) {
  const auto window = FindWindow(TestWindowId());
  ASSERT_TRUE(window);
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(recorder.Start(WindowOptions(dir.File("a.mp4"), window->handle)));
  __block NSRect frame;
  OnMain(^{
    frame = TestWindow().frame;
    [TestWindow() setFrame:NSInsetRect(frame, -100, -50) display:YES];
  });
  Sleep(0.7);
  const RecordingResult result = StopOk(recorder);
  OnMain(^{
    [TestWindow() setFrame:frame display:YES];
  });
  EXPECT_EQ(result.width, window->width & ~1u);
  EXPECT_EQ(result.height, window->height & ~1u);
  EXPECT_TRUE(ReadVideoFile(result.path).readable);
}

TEST(WindowAcceptanceTest, GoesOnWhileTheWindowIsMinimized) {
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(recorder.Start(WindowOptions(dir.File("a.mp4"), TestWindowId())));
  Sleep(0.5);
  OnMain(^{
    [TestWindow() miniaturize:nil];
  });
  EXPECT_TRUE(WaitMinimized(true));
  Sleep(0.5);
  OnMain(^{
    [TestWindow() deminiaturize:nil];
  });
  EXPECT_TRUE(WaitMinimized(false));
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  EXPECT_EQ(result.end_reason, EndReason::kStopRequested);
  EXPECT_GT(result.duration_hns, 15'000'000);
}

TEST(WindowAcceptanceTest, AMinimizedWindowCannotBeStarted) {
  OnMain(^{
    [TestWindow() miniaturize:nil];
  });
  ASSERT_TRUE(WaitMinimized(true));
  TempDir dir;
  Recorder recorder;
  const auto error = recorder.Start(WindowOptions(dir.File("a.mp4"), TestWindowId()));
  OnMain(^{
    [TestWindow() deminiaturize:nil];
  });
  EXPECT_TRUE(WaitMinimized(false));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->code, ErrorCode::kCaptureUnavailable);
}

TEST(WindowAcceptanceTest, AnUnknownWindowFails) {
  TempDir dir;
  Recorder recorder;
  const auto error = recorder.Start(WindowOptions(dir.File("a.mp4"), 0xFFFFFFF0u));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->code, ErrorCode::kWindowNotFound);
}

TEST(WindowAcceptanceTest, TheEndOfTheWindowsProcessEndsTheRecording) {
  ChildWindow child("DSR child window", 3);
  const auto window = WaitForWindow("DSR child window");
  ASSERT_TRUE(window);
  EXPECT_EQ(window->process_name, "dsr_macos_acceptance");
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(recorder.Start(WindowOptions(dir.File("a.mp4"), window->handle)));
  const auto result = recorder.WaitFinished(milliseconds(10000));
  ASSERT_TRUE(result);
  EXPECT_EQ(result->end_reason, EndReason::kSourceClosed);
  EXPECT_TRUE(ReadVideoFile(result->path).readable);
  const auto stop = recorder.Stop();
  ASSERT_TRUE(std::holds_alternative<RecorderError>(stop));
  EXPECT_EQ(std::get<RecorderError>(stop).code, ErrorCode::kNotRecording);
}

TEST(WindowAcceptanceTest, AFilterOfAnEndedProcessIsNotCapturable) {
  SCContentFilter* filter = nil;
  {
    ChildWindow child("DSR probe window", 30);
    const auto window = WaitForWindow("DSR probe window");
    ASSERT_TRUE(window);
    for (SCWindow* candidate in GetShareableContent().windows) {
      if (candidate.windowID == window->handle) {
        filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:candidate];
      }
    }
    ASSERT_TRUE(filter);
    EXPECT_TRUE(IsFilterCapturable(filter));
  }  // Killed.
  Sleep(1);
  EXPECT_FALSE(IsFilterCapturable(filter));
}

RecordingOptions RegionOptions(const std::string& path, FrameRect rect) {
  RecordingOptions options = OptionsFor(path, 30, true);
  options.source = RegionTarget{"", rect};
  return options;
}

TEST(RegionAcceptanceTest, RecordsARegionAndCutsOffAnOddColumn) {
  const MonitorInfo primary = CgMonitorProvider().List().front();
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(
      recorder.Start(RegionOptions(dir.File("a.mp4"), {primary.width - 641, 100, 641, 361})));
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  EXPECT_EQ(result.width, 640u);
  EXPECT_EQ(result.height, 360u);
  const VideoFileInfo file = ReadVideoFile(result.path);
  EXPECT_EQ(file.width, 640);
  EXPECT_EQ(file.height, 360);
}

// The test window is red with a white bar of 40 points: a region inside it
// is red (Cr far above 128), wherever the bar is.
TEST(RegionAcceptanceTest, CropsThePlaceItWasGiven) {
  // Another app may have come to the front when a child process ended.
  OnMain(^{
    [NSApp activateIgnoringOtherApps:YES];
    [TestWindow() orderFrontRegardless];
  });
  Sleep(0.3);
  const auto window = FindWindow(TestWindowId());
  ASSERT_TRUE(window);
  const MonitorInfo primary = CgMonitorProvider().List().front();
  const uint32_t x = static_cast<uint32_t>(window->x - primary.x) + 50;
  // Below the title bar: the window's height includes it.
  const uint32_t y = static_cast<uint32_t>(window->y - primary.y) + window->height - 250;
  TempDir dir;
  Recorder recorder;
  ASSERT_FALSE(recorder.Start(RegionOptions(dir.File("a.mp4"), {x, y, 400, 200})));
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  const VideoFileInfo file = ReadVideoFile(result.path);
  printf("average Y Cb Cr of the region: %.1f %.1f %.1f\n", file.y, file.cb, file.cr);
  EXPECT_GT(file.cr, 190);
  EXPECT_LT(file.cb, 128);
}

TEST(RegionAcceptanceTest, ARegionOutsideTheMonitorFails) {
  const MonitorInfo primary = CgMonitorProvider().List().front();
  TempDir dir;
  Recorder recorder;
  for (const FrameRect rect : {FrameRect{primary.width - 10, 0, 11, 10},
                               FrameRect{0, primary.height - 1, 10, 2}, FrameRect{0, 0, 1, 10},
                               FrameRect{0xFFFFFFF0u, 0, 0x20, 10}}) {
    const auto error = recorder.Start(RegionOptions(dir.File("a.mp4"), rect));
    ASSERT_TRUE(error);
    EXPECT_EQ(error->code, ErrorCode::kInvalidRegion) << error->message;
  }
}

TEST(RegionAcceptanceTest, ScalesARegionToTheResolutionLimit) {
  const MonitorInfo primary = CgMonitorProvider().List().front();
  TempDir dir;
  Recorder recorder;
  RecordingOptions options = RegionOptions(dir.File("a.mp4"), {0, 0, primary.width, primary.height});
  options.resolution = VideoResolution::kP720;
  ASSERT_FALSE(recorder.Start(options));
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  EXPECT_LE(result.width, 1280u);
  EXPECT_LE(result.height, 720u);
}

SCContentFilter* MainDisplayFilter() {
  for (SCDisplay* display in GetShareableContent().displays) {
    if (display.displayID == CGMainDisplayID()) {
      return [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
    }
  }
  return nil;
}

TEST(PickerAcceptanceTest, RecordsWhatWasChosen) {
  auto picker = std::make_shared<FakePickerControl>();
  picker->choice = MainDisplayFilter();
  ASSERT_TRUE(picker->choice);
  TempDir dir;
  Recorder recorder(picker);
  RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, true);
  options.source = SystemPickerTarget{};
  ASSERT_FALSE(recorder.Start(options));
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  const MonitorInfo primary = CgMonitorProvider().List().front();
  EXPECT_EQ(result.width, primary.width & ~1u);
  EXPECT_EQ(result.height, primary.height & ~1u);
  EXPECT_EQ(picker->shown, 1);
}

TEST(PickerAcceptanceTest, ReusesTheChoiceWhileItCanBeCaptured) {
  auto picker = std::make_shared<FakePickerControl>();
  picker->choice = MainDisplayFilter();
  TempDir dir;
  Recorder recorder(picker);
  RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, true);
  options.source = SystemPickerTarget{true};
  for (int i = 0; i < 2; ++i) {
    ASSERT_FALSE(recorder.Start(options));
    Sleep(0.3);
    StopOk(recorder);
  }
  EXPECT_EQ(picker->shown, 1);
}

TEST(PickerAcceptanceTest, ClosingTheDialogGoesBackToIdle) {
  auto picker = std::make_shared<FakePickerControl>();
  TempDir dir;
  Recorder recorder(picker);
  RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, true);
  options.source = SystemPickerTarget{};
  const auto error = recorder.Start(options);
  ASSERT_TRUE(error);
  EXPECT_EQ(error->code, ErrorCode::kSelectionCancelled);
  EXPECT_EQ(recorder.controller().state(), RecordingState::kIdle);
}

// 200 recordings of the test window: open files, threads and memory must not
// grow.
TEST(AcceptanceStress, DISABLED_TwoHundredWindowRecordingsDoNotLeak) {
  TempDir dir;
  Recorder recorder;
  const CGWindowID id = TestWindowId();
  auto record = [&] {
    @autoreleasepool {
      ASSERT_FALSE(recorder.Start(WindowOptions(dir.File("a.mp4"), id)));
      Sleep(0.2);
      ASSERT_TRUE(std::holds_alternative<RecordingResult>(recorder.Stop()));
    }
  };
  for (int i = 0; i < 5; ++i) record();
  Sleep(1);
  const int files = OpenFileCount();
  const int threads = ThreadCount();
  const double memory = PhysFootprintMb();
  printf("start: %d files, %d threads, %.1f MB\n", files, threads, memory);
  for (int i = 0; i < 200; ++i) {
    record();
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
