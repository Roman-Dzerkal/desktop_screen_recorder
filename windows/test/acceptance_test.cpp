// v0.1.0 acceptance checks on the real primary monitor.
//
// The stress test (200 recordings) takes about a minute and is disabled by default. Run it with:
//   desktop_screen_recorder_test.exe --gtest_also_run_disabled_tests
//       --gtest_filter=Acceptance*

#include <gtest/gtest.h>
#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cstdio>
#include <future>
#include <thread>
#include <variant>

#include "src/recorder_controller.h"
#include "src/session_factory.h"
#include "src/wgc_capture.h"
#include "src/win32_monitor_provider.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr double kHnsPerSecond = 10'000'000.0;

struct ProcessUsage {
  DWORD handles = 0;
  size_t private_bytes = 0;
};

ProcessUsage CurrentUsage() {
  ProcessUsage usage;
  GetProcessHandleCount(GetCurrentProcess(), &usage.handles);
  PROCESS_MEMORY_COUNTERS_EX counters{};
  GetProcessMemoryInfo(GetCurrentProcess(),
                       reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                       sizeof(counters));
  usage.private_bytes = counters.PrivateUsage;
  return usage;
}

// User + kernel CPU time of this process, in seconds.
double CpuSeconds() {
  FILETIME created, exited, kernel, user;
  GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
  auto to_seconds = [](FILETIME t) {
    return (static_cast<double>(t.dwHighDateTime) * 4294967296.0 + t.dwLowDateTime) / 1e7;
  };
  return to_seconds(kernel) + to_seconds(user);
}

// Records through the full native stack (controller -> session -> WGC + MF).
std::variant<RecordingResult, RecorderError> RecordWithController(
    RecorderController& controller, const std::wstring& path, uint32_t fps,
    std::chrono::milliseconds length) {
  std::promise<std::optional<RecorderError>> started;
  controller.Start({path, fps}, [&](std::optional<RecorderError> error) {
    started.set_value(std::move(error));
  });
  if (auto error = started.get_future().get()) return *error;

  std::this_thread::sleep_for(length);

  std::promise<std::variant<RecordingResult, RecorderError>> stopped;
  controller.Stop([&](std::variant<RecordingResult, RecorderError> outcome) {
    stopped.set_value(std::move(outcome));
  });
  return stopped.get_future().get();
}

class AcceptanceTest : public ::testing::TestWithParam<uint32_t> {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }
};

}  // namespace

TEST_P(AcceptanceTest, RecordsAtEachSupportedFps) {
  const uint32_t fps = GetParam();
  TempFile file((L"fps_" + std::to_wstring(fps) + L".mp4").c_str());
  auto factory = std::make_shared<MonitorSessionFactory>(
      std::make_shared<const Win32MonitorProvider>());
  RecorderController controller(
      [factory](const RecordingOptions& options) { return factory->Create(options); }, nullptr);

  const double cpu_before = CpuSeconds();
  const auto wall_before = std::chrono::steady_clock::now();
  auto outcome = RecordWithController(controller, file.path(), fps, 3s);
  const double cpu_load =
      (CpuSeconds() - cpu_before) /
      std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_before).count();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome))
      << std::get<RecorderError>(outcome).message;
  const auto& result = std::get<RecordingResult>(outcome);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  const double seconds = info.duration_hns / kHnsPerSecond;
  const double expected_frames = fps * seconds;
  std::printf("  fps=%u: %ux%u, %.2f s, %d frames (%.0f%% of %.0f), CPU %.0f%% of one core\n",
              fps, result.width, result.height, seconds, info.frames,
              100.0 * info.frames / expected_frames, expected_frames, cpu_load * 100);

  EXPECT_EQ(info.subtype, MFVideoFormat_H264);
  EXPECT_NEAR(seconds, 3.0, 0.3);
  // Skipped frames are allowed when the encoder cannot keep up, but most
  // frames must make it into the file.
  EXPECT_GE(info.frames, expected_frames * 0.8);
  EXPECT_LE(info.frames, expected_frames + 2);
}

INSTANTIATE_TEST_SUITE_P(Fps, AcceptanceTest, ::testing::Values(15u, 24u, 30u, 60u));

TEST(AcceptanceStressTest, DISABLED_TwoHundredSequentialRecordingsDoNotLeak) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  TempFile file(L"stress.mp4");
  auto factory = std::make_shared<MonitorSessionFactory>(
      std::make_shared<const Win32MonitorProvider>());
  RecorderController controller(
      [factory](const RecordingOptions& options) { return factory->Create(options); }, nullptr);

  auto record = [&] {
    auto outcome = RecordWithController(controller, file.path(), 30, 100ms);
    if (auto error = std::get_if<RecorderError>(&outcome)) {
      ADD_FAILURE() << error->message;
      return false;
    }
    return true;
  };

  // Warm up: the first sessions load codecs and driver state.
  for (int i = 0; i < 5; ++i) ASSERT_TRUE(record());
  const ProcessUsage before = CurrentUsage();

  // D3D and Media Foundation free memory lazily, so private memory swings by
  // a few hundred MB between samples. A leak shows up as steady growth across
  // all samples; noise does not.
  constexpr int kBlocks = 8;
  constexpr int kPerBlock = 25;
  double mb[kBlocks];
  for (int block = 0; block < kBlocks; ++block) {
    for (int i = 0; i < kPerBlock; ++i) {
      ASSERT_TRUE(record()) << "block " << block << ", iteration " << i;
    }
    mb[block] = CurrentUsage().private_bytes / (1024.0 * 1024.0);
    std::printf("  after %3d recordings: %lu handles, %.0f MB\n",
                (block + 1) * kPerBlock, CurrentUsage().handles, mb[block]);
  }

  const ProcessUsage after = CurrentUsage();
  EXPECT_LE(after.handles, before.handles + 50);
  // Compare the second half with the first half: a leak of even 1 MB per
  // recording would add 100 MB between the halves.
  double first_half = 0, second_half = 0;
  for (int b = 0; b < kBlocks / 2; ++b) first_half += mb[b] / (kBlocks / 2);
  for (int b = kBlocks / 2; b < kBlocks; ++b) second_half += mb[b] / (kBlocks / 2);
  std::printf("  mean memory: first half %.0f MB, second half %.0f MB\n",
              first_half, second_half);
  EXPECT_LT(second_half - first_half, 100.0);
}

}  // namespace test
}  // namespace desktop_screen_recorder
