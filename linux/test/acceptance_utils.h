#ifndef DESKTOP_SCREEN_RECORDER_TEST_ACCEPTANCE_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_ACCEPTANCE_UTILS_H_

#include <gtest/gtest.h>
#include <sys/resource.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>

#include "src/media_time.h"
#include "src/recorder_controller.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

inline double CpuSeconds() {
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  return static_cast<double>(usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) +
         static_cast<double>(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
}

inline double PrivateMegabytes() {
  std::ifstream file("/proc/self/statm");
  long total = 0;
  long resident = 0;
  long shared = 0;
  file >> total >> resident >> shared;
  return static_cast<double>((resident - shared) * sysconf(_SC_PAGESIZE)) / 1e6;
}

inline long EntriesIn(const char* directory) {
  return std::distance(std::filesystem::directory_iterator(directory), {});
}
inline long OpenFiles() { return EntriesIn("/proc/self/fd"); }
inline long Threads() { return EntriesIn("/proc/self/task"); }

// Runs whole recordings and waits for each step.
class Recorder {
 public:
  explicit Recorder(RecorderController::SessionFactory factory)
      : controller_(std::move(factory),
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

inline RecordingOptions Options(const std::string& path, uint32_t fps) {
  RecordingOptions options;
  options.output_path = path;
  options.fps = fps;
  return options;
}

inline std::chrono::milliseconds Length() {
  const char* seconds = std::getenv("DSR_ACCEPTANCE_SECONDS");
  return std::chrono::seconds(seconds ? std::atoi(seconds) : 3);
}

// Records for Length() and prints what it costs. Checks that the file keeps up
// with the clock.
inline void Measure(Recorder& recorder, const RecordingOptions& options, const char* name) {
  const auto asked = std::chrono::steady_clock::now();
  recorder.Start(options);
  const double started =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - asked).count();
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
  const double expected = seconds * options.fps;
  std::printf("[ measured ] %-10s %ux%u: %zu of %.0f frames, CPU %.0f %% of one core, %.0f MB, "
              "started in %.0f ms\n",
              name, result.width, result.height, frames, expected,
              percent, memory, started * 1000);
  EXPECT_NEAR(seconds, std::chrono::duration<double>(Length()).count(), 0.3);
  // A slow machine may skip frames, but the file must keep up with the clock.
  EXPECT_GE(static_cast<double>(frames), expected * 0.25);
  EXPECT_LE(static_cast<double>(frames), expected + 1);
}

// Makes many short recordings with |options| and checks that nothing is left
// of them.
inline void ExpectNoLeaks(Recorder& recorder, RecordingOptions options, int blocks,
                          int per_block) {
  long files = 0;
  long threads = 0;
  double memory = 0;
  for (int block = 0; block < blocks; ++block) {
    for (int i = 0; i < per_block; ++i) {
      options.resolution = i % 2 ? VideoResolution::kP720 : VideoResolution::kOriginal;
      recorder.Start(options);
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      recorder.Stop();
    }
    std::printf("[ measured ] after %3d: %ld files, %ld threads, %.0f MB\n",
                (block + 1) * per_block, OpenFiles(), Threads(), PrivateMegabytes());
    if (block == 2) {  // Caches and memory pools are filled.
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

#endif  // DESKTOP_SCREEN_RECORDER_TEST_ACCEPTANCE_UTILS_H_
