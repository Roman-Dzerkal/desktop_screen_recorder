// Records the virtual screen through the real controller and backend, and
// prints what it costs. See CLAUDE.md for how to run it.

#include <gtest/gtest.h>

#include <atomic>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "src/backend.h"
#include "test/acceptance_utils.h"
#include "test/temp_dir.h"
#include "test/x11_test_screen.h"
#include "test/x11_test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr uint32_t kStep = 8;  // Pixels the bar moves per tick.
constexpr uint32_t kBarWidth = 64;

// Moves a white bar over the screen 60 times a second.
class Animation {
 public:
  Animation()
      : thread_([this] {
          X11TestScreen screen;
          screen.Fill({40, 60, 90});
          const uint32_t positions = (screen.width() - kBarWidth) / kStep;
          auto next = std::chrono::steady_clock::now();
          for (uint32_t tick = 0; !stop_; ++tick) {
            const uint32_t x = tick % positions * kStep;
            const uint32_t old = (tick + positions - 1) % positions * kStep;
            screen.Lock();
            screen.Fill({old, 0, kBarWidth, screen.height()}, {40, 60, 90});
            screen.Fill({x, 0, kBarWidth, screen.height()}, {255, 255, 255});
            screen.Unlock();
            std::this_thread::sleep_until(next += 16'666'667ns);
          }
        }) {}
  ~Animation() {
    stop_ = true;
    thread_.join();
  }

 private:
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

struct Setup {
  const char* name;
  uint32_t fps;
  VideoResolution resolution;
};

class AcceptanceTest : public X11Test, public ::testing::WithParamInterface<Setup> {};
class AcceptanceSources : public X11Test {};
class AcceptanceMotion : public X11Test {};
class AcceptanceStress : public X11Test {};

}  // namespace

TEST_P(AcceptanceTest, RecordsInRealTime) {
  const TempDir dir;
  RecordingOptions options = Options(dir.File("video.mp4"), GetParam().fps);
  options.resolution = GetParam().resolution;
  const Animation animation;
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  Measure(recorder, options, GetParam().name);
}

INSTANTIATE_TEST_SUITE_P(All, AcceptanceTest,
                         ::testing::Values(Setup{"15fps", 15, VideoResolution::kOriginal},
                                           Setup{"24fps", 24, VideoResolution::kOriginal},
                                           Setup{"30fps", 30, VideoResolution::kOriginal},
                                           Setup{"60fps", 60, VideoResolution::kOriginal},
                                           Setup{"60fps720p", 60, VideoResolution::kP720}),
                         [](const auto& info) { return std::string(info.param.name); });

// The bar is drawn on the whole screen, so also over the window.
TEST_F(AcceptanceSources, RecordsAWindowInRealTime) {
  const TempDir dir;
  X11TestWindow window(0, 0, screen_->width(), screen_->height(), {40, 60, 90});
  RecordingOptions options = Options(dir.File("video.mp4"), 30);
  options.source = WindowTarget{window.id()};
  const Animation animation;
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  Measure(recorder, options, "window30");
}

TEST_F(AcceptanceSources, RecordsTheScreenWithAudioInRealTime) {
  if (!std::getenv("DSR_TEST_PULSE")) GTEST_SKIP() << "Needs a virtual sound card.";
  const TempDir dir;
  RecordingOptions options = Options(dir.File("video.mp4"), 30);
  options.audio = AudioCaptureOptions{true, MicrophoneOptions{""}, ""};
  const Animation animation;
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  Measure(recorder, options, "audio30");
}

TEST_F(AcceptanceSources, TakesScreenshotsQuickly) {
  const TempDir dir;
  const Animation animation;
  const Backend backend = CreateBackend(DisplayServer::kX11);
  for (const auto& [format, name] : {std::pair{ImageFormat::kPng, "png"},
                                     {ImageFormat::kJpeg, "jpeg"},
                                     {ImageFormat::kWebp, "webp"}}) {
    const auto start = std::chrono::steady_clock::now();
    const std::string path = dir.File(name);
    const auto result = backend.screenshots->Take({MonitorTarget{}, FileDestination{path}, format});
    const std::chrono::duration<double, std::milli> time = std::chrono::steady_clock::now() - start;
    std::printf("[ measured ] %-10s %ux%u: %.0f ms, %.0f KB\n", name, result.width, result.height,
                time.count(), static_cast<double>(std::filesystem::file_size(path)) / 1e3);
    EXPECT_LT(time.count(), 3000);
  }
}

// The bar moves two steps per frame. A repeated or a missed picture shows
// that the capture and the encoder do not run in step.
TEST_F(AcceptanceMotion, IsSmooth) {
  const TempDir dir;
  const Animation animation;
  std::this_thread::sleep_for(200ms);
  RecordingOptions options = Options(dir.File("video.mp4"), 30);
  options.resolution = VideoResolution::kP720;
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  recorder.Start(options);
  std::this_thread::sleep_for(3s);
  recorder.Stop();

  int repeated = 0;
  int previous = -1;
  int frames = 0;
  for (const DecodedFrame& frame : DecodeMp4(options.output_path).frames) {
    int bar = 0;
    while (bar < 1279 && frame.picture.At(bar, 300).g < 150) ++bar;
    repeated += bar == previous;
    previous = bar;
    ++frames;
  }
  std::printf("[ measured ] %d of %d frames repeat the previous picture\n", repeated, frames);
  EXPECT_LE(repeated, frames / 10);
}

TEST_F(AcceptanceStress, FewRecordingsKeepNoFilesOpen) {
  const TempDir dir;
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  long files = 0;
  for (int i = 0; i < 6; ++i) {
    recorder.Start(Options(dir.File("video.mp4"), 60));
    recorder.Stop();
    if (i == 1) files = OpenFiles();
  }
  EXPECT_EQ(OpenFiles(), files);
}

// 200 short recordings, about half a minute.
TEST_F(AcceptanceStress, DISABLED_TwoHundredRecordingsDoNotLeak) {
  const TempDir dir;
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  ExpectNoLeaks(recorder, Options(dir.File("video.mp4"), 60), 8, 25);
}

// With two sources and a separate file.
TEST_F(AcceptanceStress, DISABLED_TwoHundredAudioRecordingsDoNotLeak) {
  if (!std::getenv("DSR_TEST_PULSE")) GTEST_SKIP() << "Needs a virtual sound card.";
  const TempDir dir;
  RecordingOptions options = Options(dir.File("video.mp4"), 60);
  options.audio = AudioCaptureOptions{true, MicrophoneOptions{""}, dir.File("sound.m4a")};
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  ExpectNoLeaks(recorder, options, 8, 25);
}

TEST_F(AcceptanceStress, DISABLED_TwoHundredScreenshotsDoNotLeak) {
  const TempDir dir;
  const Backend backend = CreateBackend(DisplayServer::kX11);
  long files = 0;
  long threads = 0;
  double memory = 0;
  for (int i = 1; i <= 200; ++i) {
    const ImageFormat format =
        std::array{ImageFormat::kPng, ImageFormat::kJpeg, ImageFormat::kWebp}[i % 3];
    backend.screenshots->Take({MonitorTarget{}, FileDestination{dir.File("shot")}, format});
    if (i % 25) continue;
    std::printf("[ measured ] after %3d: %ld files, %ld threads, %.0f MB\n", i, OpenFiles(),
                Threads(), PrivateMegabytes());
    if (i > 25) continue;
    files = OpenFiles();
    threads = Threads();
    memory = PrivateMegabytes();
  }
  EXPECT_LE(OpenFiles(), files);
  EXPECT_LE(Threads(), threads);
  EXPECT_LE(PrivateMegabytes(), memory + 30);
}

TEST_F(AcceptanceStress, DISABLED_TwoHundredWindowRecordingsDoNotLeak) {
  const TempDir dir;
  X11TestWindow window(100, 100, 1280, 720, {40, 60, 90});
  RecordingOptions options = Options(dir.File("video.mp4"), 60);
  options.source = WindowTarget{window.id()};
  Recorder recorder(CreateBackend(DisplayServer::kX11).session_factory);
  ExpectNoLeaks(recorder, options, 8, 25);
}

}  // namespace test
}  // namespace desktop_screen_recorder
