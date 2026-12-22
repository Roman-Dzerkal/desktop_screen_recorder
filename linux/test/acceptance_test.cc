// Records the virtual screen through the real controller and backend, and
// prints what it costs. See CLAUDE.md for how to run it.

#include <gtest/gtest.h>
#include <sys/resource.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <optional>
#include <thread>
#include <variant>

#include "src/backend.h"
#include "src/media_time.h"
#include "src/recorder_controller.h"
#include "test/temp_dir.h"
#include "test/x11_test_screen.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr uint32_t kStep = 8;  // Pixels the bar moves per tick.
constexpr uint32_t kBarWidth = 64;

double CpuSeconds() {
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  return static_cast<double>(usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) +
         static_cast<double>(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
}

double PrivateMegabytes() {
  std::ifstream file("/proc/self/statm");
  long total = 0;
  long resident = 0;
  long shared = 0;
  file >> total >> resident >> shared;
  return static_cast<double>((resident - shared) * sysconf(_SC_PAGESIZE)) / 1e6;
}

long EntriesIn(const char* directory) {
  return std::distance(std::filesystem::directory_iterator(directory), {});
}
long OpenFiles() { return EntriesIn("/proc/self/fd"); }
long Threads() { return EntriesIn("/proc/self/task"); }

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

// Runs whole recordings and waits for each step.
class Recorder {
 public:
  Recorder()
      : controller_(CreateBackend(DisplayServer::kX11).session_factory,
                    [](RecordingState, const RecorderError*) {}) {}

  void Start(const RecordingOptions& options) {
    std::promise<std::optional<RecorderError>> done;
    controller_.Start(options, [&](std::optional<RecorderError> error) { done.set_value(error); });
    const auto error = done.get_future().get();
    if (error) throw RecorderErrorException(*error);
  }

  RecordingResult Stop() {
    std::promise<std::variant<RecordingResult, RecorderError>> done;
    controller_.Stop([&](auto outcome) { done.set_value(outcome); });
    const auto outcome = done.get_future().get();
    if (const auto* error = std::get_if<RecorderError>(&outcome)) {
      throw RecorderErrorException(*error);
    }
    return std::get<RecordingResult>(outcome);
  }

 private:
  RecorderController controller_;
};

RecordingOptions Options(const std::string& path, uint32_t fps) {
  RecordingOptions options;
  options.output_path = path;
  options.fps = fps;
  return options;
}

std::chrono::milliseconds Length() {
  const char* seconds = std::getenv("DSR_ACCEPTANCE_SECONDS");
  return std::chrono::seconds(seconds ? std::atoi(seconds) : 3);
}

struct Setup {
  const char* name;
  uint32_t fps;
  VideoResolution resolution;
};

class AcceptanceTest : public X11Test, public ::testing::WithParamInterface<Setup> {};
class AcceptanceMotion : public X11Test {};
class AcceptanceStress : public X11Test {};

}  // namespace

TEST_P(AcceptanceTest, RecordsInRealTime) {
  const TempDir dir;
  RecordingOptions options = Options(dir.File("video.mp4"), GetParam().fps);
  options.resolution = GetParam().resolution;
  const Animation animation;
  Recorder recorder;
  recorder.Start(options);
  const double cpu = CpuSeconds();
  const auto start = std::chrono::steady_clock::now();
  std::this_thread::sleep_for(Length());
  const double memory = PrivateMegabytes();
  const double percent =
      100 * (CpuSeconds() - cpu) /
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  const RecordingResult result = recorder.Stop();

  const size_t frames = CountMp4Frames(options.output_path);
  const double seconds = static_cast<double>(result.duration_hns) / kHnsPerSecond;
  const double expected = seconds * GetParam().fps;
  std::printf("[ measured ] %-10s %ux%u: %zu of %.0f frames, CPU %.0f %% of one core, %.0f MB\n",
              GetParam().name, result.width, result.height, frames, expected,
              percent, memory);
  EXPECT_NEAR(seconds, std::chrono::duration<double>(Length()).count(), 0.3);
  // A slow machine may skip frames, but the file must keep up with the clock.
  EXPECT_GE(static_cast<double>(frames), expected * 0.25);
  EXPECT_LE(static_cast<double>(frames), expected + 1);
}

INSTANTIATE_TEST_SUITE_P(All, AcceptanceTest,
                         ::testing::Values(Setup{"15fps", 15, VideoResolution::kOriginal},
                                           Setup{"24fps", 24, VideoResolution::kOriginal},
                                           Setup{"30fps", 30, VideoResolution::kOriginal},
                                           Setup{"60fps", 60, VideoResolution::kOriginal},
                                           Setup{"60fps720p", 60, VideoResolution::kP720}),
                         [](const auto& info) { return std::string(info.param.name); });

// The bar moves two steps per frame. A repeated or a missed picture shows
// that the capture and the encoder do not run in step.
TEST_F(AcceptanceMotion, IsSmooth) {
  const TempDir dir;
  const Animation animation;
  std::this_thread::sleep_for(200ms);
  RecordingOptions options = Options(dir.File("video.mp4"), 30);
  options.resolution = VideoResolution::kP720;
  Recorder recorder;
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
  Recorder recorder;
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
  constexpr int kBlocks = 8;
  constexpr int kPerBlock = 25;
  const TempDir dir;
  Recorder recorder;
  long files = 0;
  long threads = 0;
  double memory = 0;
  for (int block = 0; block < kBlocks; ++block) {
    for (int i = 0; i < kPerBlock; ++i) {
      RecordingOptions options = Options(dir.File("video.mp4"), 60);
      if (i % 2) options.resolution = VideoResolution::kP720;
      recorder.Start(options);
      std::this_thread::sleep_for(100ms);
      recorder.Stop();
    }
    std::printf("[ measured ] after %3d: %ld files, %ld threads, %.0f MB\n",
                (block + 1) * kPerBlock, OpenFiles(), Threads(), PrivateMegabytes());
    if (block == 0) {  // Caches are filled.
      files = OpenFiles();
      threads = Threads();
      memory = PrivateMegabytes();
    }
  }
  EXPECT_LE(OpenFiles(), files);
  EXPECT_LE(Threads(), threads);
  EXPECT_LE(PrivateMegabytes(), memory + 30);
}

}  // namespace test
}  // namespace desktop_screen_recorder
