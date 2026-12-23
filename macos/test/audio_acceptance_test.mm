// Records the real system audio and microphone through the real controller
// and session factory. The tests play a 1 kHz tone from this process on the
// default output device (ScreenCaptureKit records it at any volume, also
// when the output is muted) and look for it in the file. Needs the Screen
// Recording permission; the microphone tests also the Microphone permission
// of the app that starts them, and are skipped without it or without a
// microphone.
#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "acceptance_app.h"
#include "acceptance_recorder.h"
#include "acceptance_utils.h"
#include "audio_test_utils.h"
#include "av_audio_device_provider.h"
#include "temp_dir.h"
#include "video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

using namespace std::chrono_literals;

// Plays a tone on the default output device.
class TonePlayer {
 public:
  TonePlayer() {
    engine_ = [[AVAudioEngine alloc] init];
    player_ = [[AVAudioPlayerNode alloc] init];
    format_ = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000 channels:2];
    [engine_ attachNode:player_];
    [engine_ connect:player_ to:engine_.mainMixerNode format:format_];
    NSError* error = nil;
    started_ = [engine_ startAndReturnError:&error];
    if (started_) [player_ play];
  }
  ~TonePlayer() { [engine_ stop]; }

  bool started() const { return started_; }

  // Waits until it has been played.
  void Play(double seconds, float amplitude = 0.5f) {
    const auto frames = static_cast<AVAudioFrameCount>(seconds * 48000);
    AVAudioPCMBuffer* buffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:format_
                                                             frameCapacity:frames];
    buffer.frameLength = frames;
    for (AVAudioFrameCount i = 0; i < frames; ++i) {
      const float v = amplitude * static_cast<float>(std::sin(2 * M_PI * 1000 * i / 48000.0));
      buffer.floatChannelData[0][i] = buffer.floatChannelData[1][i] = v;
    }
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [player_ scheduleBuffer:buffer
                     atTime:nil
                    options:0
        completionCallbackType:AVAudioPlayerNodeCompletionDataPlayedBack
             completionHandler:^(AVAudioPlayerNodeCompletionCallbackType) {
               dispatch_semaphore_signal(done);
             }];
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, (seconds + 2) * NSEC_PER_SEC));
  }

 private:
  AVAudioEngine* engine_;
  AVAudioPlayerNode* player_;
  AVAudioFormat* format_;
  bool started_ = false;
};

// Levels of the 1 kHz tone in windows of 5 ms.
std::vector<double> ToneLevels(const AudioFileInfo& audio) {
  constexpr size_t kWindow = 240;
  std::vector<double> levels;
  for (size_t first = 0; first + kWindow <= audio.samples.size() / 2; first += kWindow) {
    levels.push_back(ToneAmplitude(audio.samples, 1000, first, kWindow));
  }
  return levels;
}

// Onset of the tone in seconds, or -1: the first 5 ms window with at least
// half the peak level. Other apps may be playing: look for the tone itself.
double FindToneSeconds(const AudioFileInfo& audio) {
  const std::vector<double> levels = ToneLevels(audio);
  const double peak = levels.empty() ? 0 : *std::max_element(levels.begin(), levels.end());
  for (size_t w = 0; w < levels.size() && peak > 0.02; ++w) {
    if (levels[w] >= peak / 2) return w * 0.005;
  }
  return -1;
}

// Seconds of the file in which the tone plays at more than |level|.
double ToneSeconds(const AudioFileInfo& audio, double level = 0.05) {
  const std::vector<double> levels = ToneLevels(audio);
  return std::count_if(levels.begin(), levels.end(), [level](double l) { return l > level; }) *
         0.005;
}

// Presentation time of the first frame brighter than mid gray, or -1.
double FindFlashSeconds(const std::string& path) {
  @autoreleasepool {
    AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:@(path.c_str())]
                                            options:nil];
    AVAssetTrack* track = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
    if (!track) return -1;
    AVAssetReader* reader = [AVAssetReader assetReaderWithAsset:asset error:nil];
    AVAssetReaderTrackOutput* output = [AVAssetReaderTrackOutput
        assetReaderTrackOutputWithTrack:track
                         outputSettings:@{
                           (id)kCVPixelBufferPixelFormatTypeKey :
                               @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
                         }];
    [reader addOutput:output];
    [reader startReading];
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer]) {
      CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sample);
      const double time = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
      double luma = 0;
      if (pixels) {
        CVPixelBufferLockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
        const auto* y = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixels, 0));
        const size_t stride = CVPixelBufferGetBytesPerRowOfPlane(pixels, 0);
        const size_t width = CVPixelBufferGetWidthOfPlane(pixels, 0);
        const size_t height = CVPixelBufferGetHeightOfPlane(pixels, 0);
        // The middle, away from the border the system draws around windows.
        luma = y[(height / 2) * stride + width / 2];
        CVPixelBufferUnlockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
      }
      CFRelease(sample);
      if (luma > 128) {
        [reader cancelReading];
        return time;
      }
    }
  }
  return -1;
}

// A borderless black window above the others, to flash white.
NSWindow* MakeFlashWindow() {
  __block NSWindow* window = nil;
  OnMain(^{
    window = [[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, 320, 240)
                                         styleMask:NSWindowStyleMaskBorderless
                                           backing:NSBackingStoreBuffered
                                             defer:NO];
    window.releasedWhenClosed = NO;
    window.level = NSStatusWindowLevel;
    window.backgroundColor = NSColor.blackColor;
    [window orderFrontRegardless];
  });
  Sleep(0.3);
  return window;
}

void SetFlash(NSWindow* window, NSColor* color) {
  OnMain(^{
    window.backgroundColor = color;
    [window display];
  });
}

void CloseWindow(NSWindow* window) {
  OnMain(^{
    [window close];
  });
}

RecordingOptions AudioOptions(const std::string& path, bool system_audio,
                              std::optional<MicrophoneOptions> microphone = std::nullopt,
                              std::string separate = {}) {
  RecordingOptions options = OptionsFor(path, 30, true);
  options.audio = AudioCaptureOptions{system_audio, microphone, separate};
  return options;
}

RecordingResult StopOk(Recorder& recorder) {
  auto outcome = recorder.Stop();
  if (!std::holds_alternative<RecordingResult>(outcome)) {
    ADD_FAILURE() << std::get<RecorderError>(outcome).message;
    return {};
  }
  return std::get<RecordingResult>(outcome);
}

double Seconds(const RecordingResult& result) { return result.duration_hns / 1e7; }

// Records a window with system audio. With |pause|, a tone plays while the
// recording is paused, which must not be in the file. Then the window
// flashes white while a tone plays; both must be at the same time in the
// file.
void RecordInSync(bool pause) {
  TonePlayer tone;
  ASSERT_TRUE(tone.started()) << "No output device to play the tone on.";
  NSWindow* window = MakeFlashWindow();
  TempDir dir;
  Recorder recorder;
  RecordingOptions options = AudioOptions(dir.File("sync.mp4"), true);
  options.fps = 60;
  options.source = WindowTarget{static_cast<PlatformWindow>(window.windowNumber)};
  const auto start_error = recorder.Start(options);
  ASSERT_FALSE(start_error) << start_error->message;
  Sleep(1);
  if (pause) {
    ASSERT_FALSE(recorder.controller().Pause());
    tone.Play(0.3);  // Left out of the file.
    Sleep(0.7);
    ASSERT_FALSE(recorder.controller().Resume());
    Sleep(0.7);
  }
  std::thread beep([&tone] { tone.Play(0.3); });
  SetFlash(window, NSColor.whiteColor);
  beep.join();
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  CloseWindow(window);

  const double flash = FindFlashSeconds(result.path);
  const AudioFileInfo audio = ReadAudioFile(result.path);
  ASSERT_TRUE(audio.readable);
  const double beep_at = FindToneSeconds(audio);
  ASSERT_GE(flash, 0) << "The flash is not in the video.";
  ASSERT_GE(beep_at, 0) << "The tone is not in the audio.";
  const double offset_ms = (beep_at - flash) * 1000;
  printf("  flash at %.3f s, tone at %.3f s: audio %+.0f ms relative to video\n", flash, beep_at,
         offset_ms);
  // Includes the output latency of the tone and a frame or two of the
  // window server for the flash. A tone from the pause would be found about
  // 700 ms early.
  EXPECT_LT(std::abs(offset_ms), 150.0);
  EXPECT_NEAR(audio.Seconds(), Seconds(result), 0.1);
  // Only the second tone.
  EXPECT_NEAR(ToneSeconds(audio), 0.3, 0.1);
  if (pause) {
    // 1 s + 0.7 s + the tone (0.3 s) + 0.5 s, without the ~1 s pause.
    EXPECT_NEAR(Seconds(result), 2.5, 0.3);
  }
}

}  // namespace

TEST(AudioAcceptanceTest, SystemAudioIsInSyncWithVideo) { RecordInSync(false); }

TEST(AudioAcceptanceTest, StaysInSyncAfterAPause) { RecordInSync(true); }

class SeparateAudioAcceptanceTest : public ::testing::TestWithParam<const char*> {};

// The separate file has the same track as the video.
TEST_P(SeparateAudioAcceptanceTest, WritesTheSameTrackToTheFile) {
  TonePlayer tone;
  ASSERT_TRUE(tone.started());
  TempDir dir;
  Recorder recorder;
  const std::string separate = dir.File(std::string("audio.") + GetParam());
  const auto start_error =
      recorder.Start(AudioOptions(dir.File("video.mp4"), true, std::nullopt, separate));
  ASSERT_FALSE(start_error) << start_error->message;
  Sleep(0.5);
  tone.Play(1.0);
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  EXPECT_EQ(result.audio_path, separate);
  const AudioFileInfo in_video = ReadAudioFile(result.path);
  const AudioFileInfo file = ReadAudioFile(separate);
  ASSERT_TRUE(in_video.readable);
  ASSERT_TRUE(file.readable);
  EXPECT_EQ(file.codec, std::string(GetParam()) == "wav" ? "lpcm" : "aac ");
  EXPECT_NEAR(file.Seconds(), Seconds(result), 0.1);
  EXPECT_NEAR(in_video.Seconds(), Seconds(result), 0.1);
  EXPECT_NEAR(ToneSeconds(file), 1.0, 0.1);
  EXPECT_NEAR(ToneSeconds(in_video), 1.0, 0.1);
  EXPECT_NEAR(FindToneSeconds(file), FindToneSeconds(in_video), 0.01);
}

INSTANTIATE_TEST_SUITE_P(Formats, SeparateAudioAcceptanceTest, ::testing::Values("m4a", "wav"));

// What the default microphone hears, mixed with the system audio.
TEST(MicrophoneAcceptanceTest, RecordsTheDefaultMicrophoneWithTheSystemAudio) {
  const auto devices = AvAudioDeviceProvider().List();
  if (devices.empty()) GTEST_SKIP() << "No microphone.";
  printf("  default microphone: %s\n", devices.front().name.c_str());
  TonePlayer tone;
  ASSERT_TRUE(tone.started());
  TempDir dir;
  Recorder recorder;
  const auto start_error =
      recorder.Start(AudioOptions(dir.File("mic.mp4"), true, MicrophoneOptions{}));
  if (start_error && start_error->code == ErrorCode::kAudioUnavailable) {
    GTEST_SKIP() << start_error->message;
  }
  ASSERT_FALSE(start_error) << start_error->message;
  Sleep(0.5);
  tone.Play(1.0);
  Sleep(0.5);
  const RecordingResult result = StopOk(recorder);
  const AudioFileInfo audio = ReadAudioFile(result.path);
  ASSERT_TRUE(audio.readable);
  EXPECT_NEAR(audio.Seconds(), Seconds(result), 0.1);
  // The system audio's tone is still there, whatever the microphone hears.
  EXPECT_GT(ToneSeconds(audio, 0.1), 0.8);
}

TEST(MicrophoneAcceptanceTest, RecordsAMicrophoneById) {
  const auto devices = AvAudioDeviceProvider().List();
  if (devices.empty()) GTEST_SKIP() << "No microphone.";
  TempDir dir;
  for (const AudioDeviceInfo& device : devices) {
    Recorder recorder;
    const auto start_error =
        recorder.Start(AudioOptions(dir.File("mic.mp4"), false, MicrophoneOptions{device.id}));
    if (start_error && start_error->code == ErrorCode::kAudioUnavailable) {
      GTEST_SKIP() << start_error->message;
    }
    ASSERT_FALSE(start_error) << device.name << ": " << start_error->message;
    Sleep(1);
    const RecordingResult result = StopOk(recorder);
    const AudioFileInfo audio = ReadAudioFile(result.path);
    ASSERT_TRUE(audio.readable) << device.name;
    double peak = 0;
    for (float s : audio.samples) peak = std::max(peak, std::abs(static_cast<double>(s)));
    printf("  %s: %.2f s of audio, peak %.4f\n", device.name.c_str(), audio.Seconds(), peak);
    EXPECT_NEAR(audio.Seconds(), Seconds(result), 0.1) << device.name;
  }
}

TEST(MicrophoneAcceptanceTest, AnUnknownMicrophoneFails) {
  TempDir dir;
  Recorder recorder;
  const auto start_error =
      recorder.Start(AudioOptions(dir.File("mic.mp4"), true, MicrophoneOptions{"no such id"}));
  ASSERT_TRUE(start_error);
  EXPECT_EQ(start_error->code, ErrorCode::kAudioDeviceNotFound);
  EXPECT_EQ(recorder.controller().state(), RecordingState::kError);
}

// Prints what the audio costs: 30 fps, hardware encoder, the main display.
TEST(AudioAcceptanceTest, PrintsTheCostOfAudio) {
  const bool has_microphone = !AvAudioDeviceProvider().List().empty();
  const double seconds = AcceptanceSeconds();
  for (int what = 0; what < 4; ++what) {
    const bool system_audio = what == 1 || what == 3;
    const bool microphone = what >= 2;
    if (microphone && !has_microphone) continue;
    TempDir dir;
    Recorder recorder;
    RecordingOptions options = OptionsFor(dir.File("a.mp4"), 30, true);
    if (what > 0) {
      options.audio = AudioCaptureOptions{
          system_audio, microphone ? std::optional(MicrophoneOptions{}) : std::nullopt, {}};
    }
    const double cpu_before = RecordingCpuSeconds();
    const auto wall_before = std::chrono::steady_clock::now();
    const auto start_error = recorder.Start(options);
    ASSERT_FALSE(start_error) << start_error->message;
    Sleep(seconds);
    const double memory = PhysFootprintMb();
    const RecordingResult result = StopOk(recorder);
    const double wall =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_before).count();
    const double cpu = RecordingCpuSeconds() - cpu_before;
    const char* names[] = {"no audio", "system audio", "microphone", "system audio + microphone"};
    printf("  [ %s ] CPU %.0f %% of one core, memory %.0f MB, %.2f s\n", names[what],
           100 * cpu / wall, memory, Seconds(result));
  }
}

// System audio, the default microphone if there is one, and a separate file
// that alternates between .m4a and .wav.
TEST(AcceptanceStress, DISABLED_TwoHundredAudioRecordingsDoNotLeak) {
  TempDir dir;
  Recorder recorder;
  std::optional<MicrophoneOptions> microphone;
  if (!AvAudioDeviceProvider().List().empty()) microphone = MicrophoneOptions{};
  auto record = [&](int i) {
    @autoreleasepool {
      const auto error = recorder.Start(AudioOptions(dir.File("a.mp4"), true, microphone,
                                                     dir.File(i % 2 ? "a.wav" : "a.m4a")));
      ASSERT_FALSE(error) << error->message;
      Sleep(0.2);
      ASSERT_TRUE(std::holds_alternative<RecordingResult>(recorder.Stop()));
    }
  };
  for (int i = 0; i < 5; ++i) record(i);  // Warm up caches.
  Sleep(1);
  const int files = OpenFileCount();
  const int threads = ThreadCount();
  const double memory = PhysFootprintMb();
  printf("start: %d files, %d threads, %.1f MB, microphone %s\n", files, threads, memory,
         microphone ? "yes" : "no");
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

}  // namespace test
}  // namespace desktop_screen_recorder
