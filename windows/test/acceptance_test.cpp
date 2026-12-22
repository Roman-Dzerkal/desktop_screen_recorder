// Release acceptance checks on the real primary monitor: every fps with the
// software encoder and with the hardware encoder allowed.
//
// The stress tests (200 recordings each, under a minute) are disabled by
// default. Run them with:
//   desktop_screen_recorder_test.exe --gtest_also_run_disabled_tests
//       --gtest_filter=Acceptance*

#include <gtest/gtest.h>
#include <windows.h>
#include <psapi.h>
#include <dxgi.h>
#include <mfapi.h>

#include <chrono>
#include <cstdio>
#include <future>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <variant>

#include "src/capture_planner.h"
#include "src/d3d11_device.h"
#include "src/hardware_h264_encoder.h"
#include "src/mf_common.h"
#include "src/recorder_controller.h"
#include "src/screenshot_service.h"
#include "src/wasapi_audio_device_provider.h"
#include "src/session_factory.h"
#include "src/string_utils.h"
#include "src/video_processor_scaler.h"
#include "src/wgc_capture.h"
#include "src/wgc_frame_grabber.h"
#include "src/wic_image_encoder.h"
#include "src/win32_clipboard.h"
#include "src/win32_monitor_provider.h"
#include "test/test_utils.h"
#include "test/test_window.h"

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

// Length of the acceptance recordings: DSR_ACCEPTANCE_SECONDS, 3 s by default.
// Longer recordings give steadier CPU numbers.
std::chrono::seconds RecordingLength() {
  wchar_t value[16] = {};
  const DWORD length = GetEnvironmentVariableW(L"DSR_ACCEPTANCE_SECONDS", value, 16);
  const int seconds = length > 0 && length < 16 ? _wtoi(value) : 0;
  return std::chrono::seconds(seconds > 0 ? seconds : 3);
}

// Whether this machine has a hardware H.264 encoder that takes GPU frames,
// i.e. whether hardwareEncoder recordings must really use the hardware.
bool GpuEncoderAvailable() {
  static const bool available = [] {
    EnsureMediaFoundationStarted();
    auto device = CreateD3D11Device();
    winrt::com_ptr<IMFDXGIDeviceManager> manager;
    UINT token = 0;
    if (FAILED(MFCreateDXGIDeviceManager(&token, manager.put())) ||
        FAILED(manager->ResetDevice(device.get(), token)) || !CanOutputNv12(device.get())) {
      return false;
    }
    try {
      HardwareH264Encoder encoder(manager.get(), {1280, 720, 30, 4'000'000});
      return true;
    } catch (const RecorderErrorException&) {
      return false;
    }
  }();
  return available;
}

std::string Narrow(const std::wstring& text) { return WideToUtf8(text); }

// Records through the full native stack (controller -> session -> WGC + MF).
std::variant<RecordingResult, RecorderError> RecordWithController(
    RecorderController& controller, const RecordingOptions& options,
    std::chrono::milliseconds length, double* memory_mb = nullptr) {
  std::promise<std::optional<RecorderError>> started;
  controller.Start(options, [&](std::optional<RecorderError> error) {
    started.set_value(std::move(error));
  });
  if (auto error = started.get_future().get()) return *error;

  std::this_thread::sleep_for(length);
  // Private memory while recording, just before the stop.
  if (memory_mb) *memory_mb = CurrentUsage().private_bytes / (1024.0 * 1024.0);

  std::promise<std::variant<RecordingResult, RecorderError>> stopped;
  controller.Stop([&](std::variant<RecordingResult, RecorderError> outcome) {
    stopped.set_value(std::move(outcome));
  });
  return stopped.get_future().get();
}

// A controller wired to the production session factory.
std::unique_ptr<RecorderController> MakeController() {
  auto factory = std::make_shared<WgcSessionFactory>(
      std::make_shared<const Win32MonitorProvider>());
  return std::make_unique<RecorderController>(
      [factory](const RecordingOptions& options) { return factory->Create(options); }, nullptr);
}

// Parameters: fps, hardware encoder allowed.
class AcceptanceTest : public ::testing::TestWithParam<std::tuple<uint32_t, bool>> {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }
};

}  // namespace

// Prints what the recordings on this machine run on: the GPU and its driver,
// whether frames are converted to NV12 on the GPU, the hardware H.264
// encoders Windows lists and which one the hardware path opens.
TEST(AcceptanceDiagnostics, PrintsGpuAndEncoders) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  EnsureMediaFoundationStarted();
  auto device = CreateD3D11Device();
  winrt::com_ptr<IDXGIAdapter> adapter;
  ASSERT_TRUE(SUCCEEDED(device.as<IDXGIDevice>()->GetAdapter(adapter.put())));
  DXGI_ADAPTER_DESC desc{};
  adapter->GetDesc(&desc);
  const char* vendor = desc.VendorId == 0x10DE   ? "NVIDIA"
                       : desc.VendorId == 0x1002 ? "AMD"
                       : desc.VendorId == 0x8086 ? "Intel"
                       : desc.VendorId == 0x1414 ? "Microsoft (WARP)"
                                                 : "other";
  LARGE_INTEGER driver{};
  adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
  std::printf("  GPU: %s (%s, vendor 0x%04X), %llu MB video memory\n",
              Narrow(desc.Description).c_str(), vendor, desc.VendorId,
              static_cast<unsigned long long>(desc.DedicatedVideoMemory >> 20));
  std::printf("  driver: %u.%u.%u.%u\n", HIWORD(driver.HighPart), LOWORD(driver.HighPart),
              HIWORD(driver.LowPart), LOWORD(driver.LowPart));
  std::printf("  frames: %s\n", CanOutputNv12(device.get())
                                    ? "NV12, converted on the GPU"
                                    : "BGRA, converted by the CPU (no GPU NV12 output)");

  MFT_REGISTER_TYPE_INFO h264{MFMediaType_Video, MFVideoFormat_H264};
  IMFActivate** activates = nullptr;
  UINT32 count = 0;
  ASSERT_TRUE(SUCCEEDED(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
                                  MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, nullptr,
                                  &h264, &activates, &count)));
  std::printf("  hardware H.264 encoders: %u\n", count);
  for (UINT32 i = 0; i < count; ++i) {
    wchar_t name[256] = L"?";
    activates[i]->GetString(MFT_FRIENDLY_NAME_Attribute, name, 256, nullptr);
    std::printf("    %u. %s\n", i + 1, Narrow(name).c_str());
    activates[i]->Release();
  }
  CoTaskMemFree(activates);

  std::printf("  hardwareEncoder recordings: %s\n",
              GpuEncoderAvailable() ? "GPU frames straight to the hardware encoder"
                                    : "software encoder (fallback)");
}

TEST_P(AcceptanceTest, RecordsAtEachSupportedFps) {
  const auto [fps, hardware] = GetParam();
  TempFile file((L"fps_" + std::to_wstring(fps) + (hardware ? L"_hw" : L"_sw") + L".mp4").c_str());
  auto controller = MakeController();
  RecordingOptions options{file.path(), fps};
  options.hardware_encoder = hardware;

  const double cpu_before = CpuSeconds();
  const auto wall_before = std::chrono::steady_clock::now();
  double memory_mb = 0;
  auto outcome = RecordWithController(*controller, options, RecordingLength(), &memory_mb);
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
  std::printf(
      "  fps=%u %s: %ux%u, %.2f s, %d frames (%.0f%% of %.0f), CPU %.0f%% of one core, %.0f MB, "
      "%s encoder %s\n",
      fps, hardware ? "hw-allowed" : "software", result.width, result.height, seconds, info.frames,
      100.0 * info.frames / expected_frames, expected_frames, cpu_load * 100, memory_mb,
      result.encoder.hardware ? "hardware" : "software", Narrow(result.encoder.name).c_str());

  // The software encoder unless asked; with the opt-in, the hardware one
  // whenever this machine has one (no silent fallback).
  EXPECT_EQ(result.encoder.hardware, hardware && GpuEncoderAvailable());

  EXPECT_EQ(info.subtype, MFVideoFormat_H264);
  EXPECT_NEAR(seconds, static_cast<double>(RecordingLength().count()), 0.3);
  // Skipped frames are allowed when the encoder cannot keep up, but most
  // frames must make it into the file.
  EXPECT_GE(info.frames, expected_frames * 0.8);
  EXPECT_LE(info.frames, expected_frames + 2);
}

INSTANTIATE_TEST_SUITE_P(Fps, AcceptanceTest,
                         ::testing::Combine(::testing::Values(15u, 24u, 30u, 60u),
                                            ::testing::Bool()));

// Scaling to 720p at 60 fps: frames go through the GPU video processor and
// the encoder gets fewer pixels, so CPU should drop compared with the
// original size.
TEST(ScaledAcceptanceTest, RecordsScaledDownAt60Fps) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  TempFile file(L"scaled_60.mp4");
  auto controller = MakeController();
  RecordingOptions options{file.path(), 60};
  options.resolution = VideoResolution::kP720;

  const double cpu_before = CpuSeconds();
  const auto wall_before = std::chrono::steady_clock::now();
  auto outcome = RecordWithController(*controller, options, RecordingLength());
  const double cpu_load =
      (CpuSeconds() - cpu_before) /
      std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_before).count();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome))
      << std::get<RecorderError>(outcome).message;
  const auto& result = std::get<RecordingResult>(outcome);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  std::printf("  fps=60 software, p720: %ux%u, %d frames, CPU %.0f%% of one core\n", result.width,
              result.height, info.frames, cpu_load * 100);
  EXPECT_LE(result.width, 1280u);
  EXPECT_LE(result.height, 720u);
  EXPECT_EQ(info.width, result.width);
  EXPECT_GE(info.frames, 60 * 3 * 0.8);
}

namespace {

struct StressUsage {
  ProcessUsage before;  // After warm-up.
  ProcessUsage after;
  double first_half_mb = 0;
  double second_half_mb = 0;
};

// Records 200 times in a row (100 ms each) and samples handles and memory.
// |before_each| may change the audio options before every recording.
StressUsage RunStress(bool hardware, VideoResolution resolution = VideoResolution::kOriginal,
                      std::optional<AudioCaptureOptions> audio = std::nullopt,
                      std::function<void(AudioCaptureOptions*)> before_each = nullptr) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  TempFile file(L"stress.mp4");
  auto controller = MakeController();
  RecordingOptions options{file.path(), 30};
  options.hardware_encoder = hardware;
  options.resolution = resolution;
  options.audio = audio;

  StressUsage usage;
  auto record = [&] {
    if (before_each && options.audio) before_each(&*options.audio);
    auto outcome = RecordWithController(*controller, options, 100ms);
    if (auto error = std::get_if<RecorderError>(&outcome)) {
      ADD_FAILURE() << error->message;
      return false;
    }
    return true;
  };

  // Warm up: the first sessions load codecs and driver state.
  for (int i = 0; i < 5; ++i) {
    if (!record()) return usage;
  }
  usage.before = CurrentUsage();

  // D3D and Media Foundation free memory lazily, so private memory swings by
  // a few hundred MB between samples. A leak shows up as steady growth across
  // all samples; noise does not.
  constexpr int kBlocks = 8;
  constexpr int kPerBlock = 25;
  double mb[kBlocks];
  for (int block = 0; block < kBlocks; ++block) {
    for (int i = 0; i < kPerBlock; ++i) {
      if (!record()) {
        ADD_FAILURE() << "block " << block << ", iteration " << i;
        return usage;
      }
    }
    mb[block] = CurrentUsage().private_bytes / (1024.0 * 1024.0);
    std::printf("  after %3d recordings: %lu handles, %.0f MB\n",
                (block + 1) * kPerBlock, CurrentUsage().handles, mb[block]);
  }

  usage.after = CurrentUsage();
  for (int b = 0; b < kBlocks / 2; ++b) usage.first_half_mb += mb[b] / (kBlocks / 2);
  for (int b = kBlocks / 2; b < kBlocks; ++b) usage.second_half_mb += mb[b] / (kBlocks / 2);
  std::printf("  mean memory: first half %.0f MB, second half %.0f MB\n", usage.first_half_mb,
              usage.second_half_mb);
  return usage;
}

}  // namespace

TEST(AcceptanceStressTest, DISABLED_TwoHundredSequentialRecordingsDoNotLeak) {
  const StressUsage usage = RunStress(/*hardware=*/false);
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  // Compare the second half with the first half: a leak of even 1 MB per
  // recording would add 100 MB between the halves.
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// The GPU scaler (video processor, its views and textures) is created per
// session, so it must not leak either.
TEST(AcceptanceStressTest, DISABLED_ScaledRecordingsDoNotLeak) {
  const StressUsage usage = RunStress(/*hardware=*/false, VideoResolution::kP720);
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// The WASAPI loopback client and the AAC encoder are created per recording.
TEST(AcceptanceStressTest, DISABLED_AudioRecordingsDoNotLeak) {
  const StressUsage usage =
      RunStress(/*hardware=*/false, VideoResolution::kOriginal, AudioCaptureOptions{true});
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// System audio and the default microphone mixed, when there is a microphone.
TEST(AcceptanceStressTest, DISABLED_MicrophoneRecordingsDoNotLeak) {
  if (WasapiAudioDeviceProvider().List().empty()) GTEST_SKIP() << "No microphone.";
  const StressUsage usage = RunStress(/*hardware=*/false, VideoResolution::kOriginal,
                                      AudioCaptureOptions{true, MicrophoneOptions{}});
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// System audio also written to a separate file: an .m4a (Media Foundation
// Sink Writer) for even recordings and a .wav for odd ones.
TEST(AcceptanceStressTest, DISABLED_SeparateAudioRecordingsDoNotLeak) {
  TempFile m4a(L"stress_audio.m4a");
  TempFile wav(L"stress_audio.wav");
  int recording = 0;
  const StressUsage usage = RunStress(
      /*hardware=*/false, VideoResolution::kOriginal, AudioCaptureOptions{true},
      [&](AudioCaptureOptions* audio) {
        audio->separate_audio_path = (recording++ % 2 == 0) ? m4a.path() : wav.path();
      });
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// The opt-in hardware encoder (MfGpuVideoEncoder, or the software fallback).
// Through the Sink Writer the NVIDIA encoder MFT leaked ~8 handles per
// recording (1938 after 200 in 0.4.0); driven by our own code it leaks none.
TEST(AcceptanceStressTest, DISABLED_HardwareRecordingsDoNotLeak) {
  const StressUsage usage = RunStress(/*hardware=*/true);
  const long growth = static_cast<long>(usage.after.handles) - static_cast<long>(usage.before.handles);
  std::printf("  hardware encoder: %+ld handles over 200 recordings (%.1f per recording)\n",
              growth, growth / 200.0);
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// The hardware path with what goes with it in real use: the GPU scaler and
// system audio muxed with the hardware H.264.
TEST(AcceptanceStressTest, DISABLED_HardwareScaledAudioRecordingsDoNotLeak) {
  const StressUsage usage =
      RunStress(/*hardware=*/true, VideoResolution::kP720, AudioCaptureOptions{true});
  EXPECT_LE(usage.after.handles, usage.before.handles + 50);
  EXPECT_LT(usage.second_half_mb - usage.first_half_mb, 100.0);
}

// Report only: every window gets a new capture item, and Windows keeps a
// few handles per item for the life of the process. Records 60 different
// windows, then the same window 60 times (its item is cached).
TEST(AcceptanceStressTest, DISABLED_WindowRecordingsLeakReport) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  TempFile file(L"window_stress.mp4");
  auto controller = MakeController();
  auto record = [&](HWND window) {
    RecordingOptions options{file.path(), 30, WindowTarget{window}};
    auto outcome = RecordWithController(*controller, options, 100ms);
    if (auto error = std::get_if<RecorderError>(&outcome)) ADD_FAILURE() << error->message;
  };

  {
    TestWindow warm_up(L"dsr stress warm-up", 400, 300, RGB(0, 0, 255));
    for (int i = 0; i < 3; ++i) record(warm_up.handle());
  }
  const ProcessUsage before = CurrentUsage();
  for (int i = 0; i < 60; ++i) {
    TestWindow window(L"dsr stress " + std::to_wstring(i), 400, 300, RGB(0, 0, 255));
    record(window.handle());
  }
  const ProcessUsage after_new = CurrentUsage();
  {
    TestWindow window(L"dsr stress same", 400, 300, RGB(0, 0, 255));
    for (int i = 0; i < 60; ++i) record(window.handle());
  }
  const ProcessUsage after_same = CurrentUsage();

  const long new_growth = static_cast<long>(after_new.handles) - static_cast<long>(before.handles);
  const long same_growth =
      static_cast<long>(after_same.handles) - static_cast<long>(after_new.handles);
  std::printf("  60 new windows: %+ld handles (%.1f per window), %.0f -> %.0f MB\n", new_growth,
              new_growth / 60.0, before.private_bytes / 1048576.0,
              after_new.private_bytes / 1048576.0);
  std::printf("  same window 60 times: %+ld handles, %.0f MB\n", same_growth,
              after_same.private_bytes / 1048576.0);
}

// 200 screenshots of the primary monitor to PNG, JPEG and WebP files (scaled
// to 720p every other time) must not leak handles or memory.
TEST(AcceptanceStressTest, DISABLED_ScreenshotsDoNotLeak) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  TempFile file(L"stress_shot.img");
  ScreenshotService service(
      std::make_unique<WgcFrameGrabber>(
          std::make_shared<CapturePlanner>(std::make_shared<const Win32MonitorProvider>())),
      std::make_unique<Win32Clipboard>(WicImageEncoder::Png()));
  const ImageFormat formats[] = {ImageFormat::kPng, ImageFormat::kJpeg, ImageFormat::kWebp};
  auto take = [&](int i) {
    ScreenshotRequest request{MonitorTarget{}, FileDestination{file.path()}, formats[i % 3]};
    if (i % 2) request.resolution = VideoResolution::kP720;
    service.Take(request);
  };
  for (int i = 0; i < 6; ++i) take(i);  // Warm-up: device, item, encoders.

  const ProcessUsage before = CurrentUsage();
  double first_half_mb = 0;
  for (int i = 1; i <= 200; ++i) {
    take(i);
    if (i % 25 == 0) {
      const ProcessUsage usage = CurrentUsage();
      std::printf("  after %3d screenshots: %lu handles, %.0f MB\n", i, usage.handles,
                  usage.private_bytes / 1048576.0);
      if (i == 100) first_half_mb = usage.private_bytes / 1048576.0;
    }
  }
  const ProcessUsage after = CurrentUsage();
  EXPECT_LE(after.handles, before.handles + 50);
  EXPECT_LT(after.private_bytes / 1048576.0 - first_half_mb, 100.0);
}

}  // namespace test
}  // namespace desktop_screen_recorder
