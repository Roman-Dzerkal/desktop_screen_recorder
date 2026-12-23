#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "src/polled_capture.h"
#include "src/randr_monitor_provider.h"
#include "src/x11_grabber.h"
#include "src/x11_monitor_source.h"
#include "src/x11_session_factory.h"
#include "test/capture_probe.h"
#include "test/temp_dir.h"
#include "test/x11_test_screen.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr Rgb kRed{220, 20, 30};
constexpr Rgb kGreen{10, 200, 60};
constexpr Rgb kBlue{20, 40, 210};
constexpr FrameRect kSecond{960, 0, 960, 1080};

std::vector<std::unique_ptr<IAudioSource>> NoMicrophone(const AudioCaptureOptions&) {
  throw RecorderErrorException(ErrorCode::kAudioDeviceNotFound, "");
}

class X11CaptureTest : public X11Test {
 protected:
  void TearDown() override {
    if (screen_) screen_->RemoveMonitor("SECOND");
  }

  static MonitorInfo Find(const std::string& id) {
    return ResolveMonitor(RandrMonitorProvider(), id);
  }

  static PolledCapture Capture(const std::string& id, uint32_t fps = 60,
                               bool show_cursor = false) {
    return PolledCapture(std::make_unique<X11MonitorSource>(
                             Find(id), [id] { return FindRandrMonitor(id); }, show_cursor),
                         fps);
  }
};

}  // namespace

TEST_F(X11CaptureTest, ListsMonitors) {
  screen_->SetMonitor("SECOND", kSecond);
  const auto monitors = RandrMonitorProvider().List();
  ASSERT_EQ(monitors.size(), 2u);
  EXPECT_TRUE(monitors[0].is_primary);
  EXPECT_EQ(monitors[0].width, screen_->width());
  EXPECT_EQ(monitors[0].height, screen_->height());
  EXPECT_FALSE(monitors[1].is_primary);
  EXPECT_EQ(monitors[1].id, "SECOND");
  EXPECT_EQ(monitors[1].name, "SECOND");
  EXPECT_EQ(monitors[1].x, 960);
  EXPECT_EQ(monitors[1].width, 960u);

  EXPECT_EQ(Find("").id, monitors[0].id);
  EXPECT_EQ(Find("SECOND").x, 960);
  EXPECT_EQ(FindRandrMonitor("SECOND")->x, 960);
  EXPECT_FALSE(FindRandrMonitor("THIRD"));
  try {
    Find("THIRD");
    FAIL() << "should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kMonitorNotFound);
  }
}

TEST_F(X11CaptureTest, GrabsAPartOfTheScreen) {
  screen_->Fill(kRed);
  screen_->Fill({100, 50, 10, 10}, kGreen);
  X11Grabber grabber;
  const GstBufferPtr frame = grabber.Grab(grabber.display().root(), 90, 50, {40, 20});
  ASSERT_TRUE(frame);
  EXPECT_TRUE(Near(PixelAt(frame.get(), 40, 9, 0), kRed, 0));
  EXPECT_TRUE(Near(PixelAt(frame.get(), 40, 10, 0), kGreen, 0));
  EXPECT_TRUE(Near(PixelAt(frame.get(), 40, 19, 9), kGreen, 0));
  EXPECT_TRUE(Near(PixelAt(frame.get(), 40, 20, 9), kRed, 0));
}

TEST_F(X11CaptureTest, GrabbedFramesDoNotChangeAndOutliveTheGrabber) {
  GstBufferPtr first;
  {
    X11Grabber grabber;
    screen_->Fill(kRed);
    first = grabber.Grab(grabber.display().root(), 0, 0, {64, 64});
    screen_->Fill(kBlue);
    const GstBufferPtr second = grabber.Grab(grabber.display().root(), 0, 0, {64, 64});
    EXPECT_TRUE(Near(PixelAt(second.get(), 64, 5, 5), kBlue, 0));
  }
  EXPECT_TRUE(Near(PixelAt(first.get(), 64, 5, 5), kRed, 0));
}

// ximagesrc and plain Xlib end the whole process here.
TEST_F(X11CaptureTest, GrabbingOutsideTheScreenIsNotFatal) {
  X11Grabber grabber;
  const xcb_window_t root = grabber.display().root();
  EXPECT_FALSE(grabber.Grab(root, static_cast<int32_t>(screen_->width()) - 10, 0, {20, 20}));
  EXPECT_FALSE(grabber.Grab(root, -5, 0, {20, 20}));
  EXPECT_FALSE(grabber.Grab(root, 100'000, 0, {20, 20}));
  EXPECT_FALSE(grabber.Grab(root, 0, 0, {0, 20}));
  EXPECT_TRUE(grabber.Grab(root, 0, 0, {20, 20}));
}

TEST_F(X11CaptureTest, CapturesOneMonitorAtTheFrameRate) {
  screen_->SetMonitor("SECOND", kSecond);
  screen_->Fill(kRed);
  screen_->Fill(kSecond, kBlue);
  PolledCapture capture = Capture("SECOND", 30);
  EXPECT_EQ(capture.size().width, 960u);
  CaptureProbe probe(capture);
  std::this_thread::sleep_for(1s);
  capture.Stop();
  EXPECT_TRUE(Near(probe.center_, kBlue, 0));
  EXPECT_EQ(probe.size_.width, 960u);
  EXPECT_LE(probe.frames_, 32);
  EXPECT_GE(probe.frames_, 15);  // A busy machine skips some.
  EXPECT_FALSE(probe.closed_);
  EXPECT_FALSE(probe.error_);
}

TEST_F(X11CaptureTest, ShowsTheCursorOnlyIfAsked) {
  screen_->Fill(kGreen);
  const MonitorInfo monitor = Find("");
  const uint32_t center_x = monitor.width / 2;
  screen_->MovePointer(static_cast<int>(center_x), static_cast<int>(monitor.height / 2));
  for (const bool show : {true, false}) {
    std::atomic<int> different = 0;
    std::atomic<bool> done = false;
    PolledCapture capture = Capture("", 30, show);
    capture.Start(
        [&](const CapturedFrame& frame) {
          int count = 0;
          for (uint32_t y = monitor.height / 2 - 16; y < monitor.height / 2 + 16; ++y) {
            for (uint32_t x = center_x - 16; x < center_x + 16; ++x) {
              count += !Near(PixelAt(frame.buffer, monitor.width, x, y), kGreen, 0);
            }
          }
          different = count;
          done = true;
        },
        [](const RecorderError&) {}, [] {});
    while (!done) std::this_thread::sleep_for(5ms);
    capture.Stop();
    if (show) {
      EXPECT_GT(different, 10);
    } else {
      EXPECT_EQ(different, 0);
    }
  }
}

TEST_F(X11CaptureTest, FollowsAMonitorThatChanges) {
  screen_->SetMonitor("SECOND", kSecond);
  screen_->Fill(kBlue);
  screen_->Fill({0, 0, 640, 480}, kRed);
  PolledCapture capture = Capture("SECOND");
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.frames_ > 3; }));
  screen_->SetMonitor("SECOND", {0, 0, 640, 480});
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.size_.width == 640; }));
  EXPECT_TRUE(Near(probe.center_, kRed, 0));
  capture.Stop();
  EXPECT_FALSE(probe.error_);
}

TEST_F(X11CaptureTest, ReportsAnUnpluggedMonitorAsClosed) {
  screen_->SetMonitor("SECOND", kSecond);
  PolledCapture capture = Capture("SECOND");
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.frames_ > 3; }));
  screen_->RemoveMonitor("SECOND");
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.closed_; }));
  EXPECT_FALSE(probe.error_);
  capture.Stop();
}

TEST_F(X11CaptureTest, AMonitorThatIsGoneForAMomentIsNotClosed) {
  const MonitorInfo monitor = Find("");
  std::atomic<int> calls = 0;
  PolledCapture capture(
      std::make_unique<X11MonitorSource>(
          monitor, [&] { return ++calls == 1 ? std::nullopt : std::optional(monitor); }, false),
      30);
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([&](auto& p) { return calls >= 3 || p.closed_; }));
  EXPECT_FALSE(probe.closed_);
  capture.Stop();
}

TEST_F(X11CaptureTest, RecordsAMonitorToAFile) {
  const TempDir dir;
  screen_->SetMonitor("SECOND", kSecond);
  screen_->Fill(kRed);
  screen_->Fill(kSecond, kBlue);
  RecordingOptions options;
  options.output_path = dir.File("video.mp4");
  options.fps = 30;
  options.source = MonitorTarget{"SECOND"};
  options.show_cursor = false;
  options.resolution = VideoResolution::kP720;
  auto session =
      X11SessionFactory(std::make_shared<RandrMonitorProvider>(), nullptr).Create(options);
  std::atomic<int> errors = 0;
  session->Start(options, [&](const RecorderError&) { ++errors; }, nullptr);
  std::this_thread::sleep_for(1s);
  screen_->Fill(kGreen);
  std::this_thread::sleep_for(1s);
  const RecordingSummary summary = session->Stop();
  EXPECT_EQ(errors, 0);

  const DecodedVideo video = DecodeMp4(options.output_path);
  EXPECT_EQ(video.width, summary.width);
  EXPECT_EQ(video.height, summary.height);
  // The short side, 960, is limited to 720.
  EXPECT_EQ(video.width, 720u);
  EXPECT_NEAR(video.seconds, 2.0, 0.25);
  EXPECT_NEAR(video.seconds, static_cast<double>(summary.duration_hns) / 1e7, 0.01);
  EXPECT_TRUE(Near(video.frames.front().picture.At(100, 100), kBlue, 6));
  EXPECT_TRUE(Near(video.frames.back().picture.At(100, 100), kGreen, 6));
  size_t changed = 0;
  while (!Near(video.frames[changed].picture.At(100, 100), kGreen, 20)) ++changed;
  EXPECT_NEAR(video.frames[changed].seconds, 1.0, 0.1);
}

TEST_F(X11CaptureTest, RecordsARegionOfAMonitor) {
  const TempDir dir;
  screen_->SetMonitor("SECOND", kSecond);
  screen_->Fill(kRed);
  screen_->Fill({960 + 100, 50, 320, 240}, kBlue);
  RecordingOptions options;
  options.output_path = dir.File("video.mp4");
  options.fps = 30;
  options.source = RegionTarget{"SECOND", {100, 50, 321, 241}};
  options.show_cursor = false;
  auto session =
      X11SessionFactory(std::make_shared<RandrMonitorProvider>(), nullptr).Create(options);
  session->Start(options, nullptr, nullptr);
  std::this_thread::sleep_for(300ms);
  session->Stop();
  const DecodedVideo video = DecodeMp4(options.output_path);
  ASSERT_EQ(video.width, 320u);
  ASSERT_EQ(video.height, 240u);
  EXPECT_TRUE(Near(video.frames.front().picture.At(4, 4), kBlue, 6));
  EXPECT_TRUE(Near(video.frames.front().picture.At(315, 235), kBlue, 6));
}

TEST_F(X11CaptureTest, AnUnpluggedMonitorEndsTheRecording) {
  const TempDir dir;
  screen_->SetMonitor("SECOND", kSecond);
  RecordingOptions options;
  options.output_path = dir.File("video.mp4");
  options.fps = 30;
  options.source = MonitorTarget{"SECOND"};
  auto session =
      X11SessionFactory(std::make_shared<RandrMonitorProvider>(), nullptr).Create(options);
  std::atomic<bool> closed = false;
  session->Start(options, nullptr, [&] { closed = true; });
  screen_->RemoveMonitor("SECOND");
  for (int i = 0; i < 300 && !closed; ++i) std::this_thread::sleep_for(10ms);
  EXPECT_TRUE(closed);
  session->Stop();
  EXPECT_GE(DecodeMp4(options.output_path).frames.size(), 1u);
}

TEST_F(X11CaptureTest, FactoryRejectsWhatCannotBeRecorded) {
  X11SessionFactory factory(std::make_shared<RandrMonitorProvider>(), NoMicrophone);
  RecordingOptions options;
  options.fps = 30;
  const auto code = [&] {
    try {
      factory.Create(options);
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
    return ErrorCode::kRecordingFailed;
  };
  options.source = WindowTarget{1};
  EXPECT_EQ(code(), ErrorCode::kWindowNotFound);
  options.source = RegionTarget{"", {screen_->width() - 10, 0, 11, 10}};
  EXPECT_EQ(code(), ErrorCode::kInvalidRegion);
  options.source = RegionTarget{"NO_SUCH", {0, 0, 10, 10}};
  EXPECT_EQ(code(), ErrorCode::kMonitorNotFound);
  options.source = SystemPickerTarget{};
  EXPECT_EQ(code(), ErrorCode::kUnsupportedPlatform);
  options.source = MonitorTarget{"NO_SUCH"};
  EXPECT_EQ(code(), ErrorCode::kMonitorNotFound);
  options.source = MonitorTarget{};
  options.audio = AudioCaptureOptions{false, MicrophoneOptions{"gone"}, ""};
  EXPECT_EQ(code(), ErrorCode::kAudioDeviceNotFound);
}

}  // namespace test
}  // namespace desktop_screen_recorder
