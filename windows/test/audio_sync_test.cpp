// Records with an audio track through the real session, encoder and (for
// the sync test) WASAPI. Needs an interactive desktop session; the sync
// test plays a short beep on the default output device.

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>
#include <memory>
#include <thread>

#include "src/audio_file_writer_factory.h"
#include "src/audio_recorder.h"
#include "src/d3d11_device.h"
#include "src/mf_video_encoder.h"
#include "src/recording_session.h"
#include "src/session_factory.h"
#include "src/wgc_capture.h"
#include "src/win32_monitor_provider.h"
#include "test/audio_test_utils.h"
#include "test/fake_audio_source.h"
#include "test/test_utils.h"
#include "test/test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

class AudioRecordingTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }

  // Records the primary monitor with |audio| for |length|.
  static RecordingSummary Record(const std::wstring& path, std::unique_ptr<AudioRecorder> audio,
                                 std::chrono::milliseconds length, int* errors,
                                 std::unique_ptr<IAudioFileWriter> audio_file = nullptr) {
    auto device = CreateD3D11Device();
    auto encoder = std::make_unique<MfVideoEncoder>(device, false);
    IAudioSink* sink = encoder.get();
    RecordingSession session(WgcCapture::ForPrimaryMonitor(device), std::move(encoder), device,
                             nullptr, std::move(audio), sink, std::move(audio_file));
    session.Start({path, 30}, [errors](const RecorderError&) { ++*errors; }, nullptr);
    std::this_thread::sleep_for(length);
    return session.Stop();
  }
};

// Level of |frequency| in consecutive windows of |window| frames of the
// first channel (Goertzel algorithm).
std::vector<float> ToneLevels(const AudioTrack& track, float frequency, size_t window) {
  std::vector<float> levels;
  const size_t frames = track.samples.size() / track.channels;
  const double coefficient =
      2.0 * std::cos(2.0 * 3.14159265358979 * frequency / track.sample_rate);
  for (size_t start = 0; start + window <= frames; start += window) {
    double s1 = 0, s2 = 0;
    for (size_t i = 0; i < window; ++i) {
      const double s0 = track.samples[(start + i) * track.channels] + coefficient * s1 - s2;
      s2 = s1;
      s1 = s0;
    }
    const double power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
    levels.push_back(static_cast<float>(2.0 * std::sqrt(std::max(power, 0.0)) / window));
  }
  return levels;
}

}  // namespace

TEST_F(AudioRecordingTest, WritesAnAacTrackAsLongAsTheVideo) {
  TempFile file(L"audio_fake.mp4");
  int errors = 0;
  const RecordingSummary summary =
      Record(file.path(),
             std::make_unique<AudioRecorder>(std::make_unique<FakeAudioSource>(0.5f)), 1500ms,
             &errors);
  EXPECT_EQ(errors, 0);

  AudioTrack track;
  ASSERT_TRUE(ReadAudioTrack(file.path(), &track));
  EXPECT_EQ(track.subtype, MFAudioFormat_AAC);
  EXPECT_EQ(track.sample_rate, 48000u);
  EXPECT_EQ(track.channels, 2u);
  EXPECT_LE(track.first_sample_hns, 0);
  // AAC adds a little priming and padding.
  EXPECT_NEAR(track.duration_hns / 1e7, summary.duration_hns / 1e7, 0.1);
  // The constant signal survives encoding in the middle of the track.
  const size_t middle = track.samples.size() / 2;
  EXPECT_NEAR(track.samples[middle], 0.5f, 0.05f);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.subtype, MFVideoFormat_H264);
}

TEST_F(AudioRecordingTest, MixesSystemAudioAndMicrophoneIntoOneTrack) {
  TempFile file(L"audio_mix.mp4");
  std::vector<std::unique_ptr<IAudioSource>> sources;
  sources.push_back(std::make_unique<FakeAudioSource>(0.25f));
  sources.push_back(std::make_unique<FakeAudioSource>(0.375f));
  int errors = 0;
  Record(file.path(), std::make_unique<AudioRecorder>(std::move(sources)), 1s, &errors);
  EXPECT_EQ(errors, 0);

  AudioTrack track;
  ASSERT_TRUE(ReadAudioTrack(file.path(), &track));
  EXPECT_EQ(track.channels, 2u);
  EXPECT_NEAR(track.samples[track.samples.size() / 2], 0.625f, 0.05f);
}

TEST_F(AudioRecordingTest, WritesTheSameTrackToASeparateFile) {
  for (const wchar_t* name : {L"separate_track.m4a", L"separate_track.wav"}) {
    TempFile video(L"separate_track.mp4");
    TempFile audio(name);
    int errors = 0;
    const RecordingSummary summary =
        Record(video.path(),
               std::make_unique<AudioRecorder>(std::make_unique<FakeAudioSource>(0.5f)), 1500ms,
               &errors, CreateAudioFileWriter(audio.path()));
    EXPECT_EQ(errors, 0);

    AudioTrack in_video, separate;
    ASSERT_TRUE(ReadAudioTrack(video.path(), &in_video));
    ASSERT_TRUE(ReadAudioTrack(audio.path(), &separate)) << audio.path();
    EXPECT_EQ(separate.sample_rate, 48000u);
    EXPECT_EQ(separate.channels, 2u);
    EXPECT_NEAR(separate.duration_hns / 1e7, summary.duration_hns / 1e7, 0.1);
    EXPECT_NEAR(separate.duration_hns / 1e7, in_video.duration_hns / 1e7, 0.1);
    EXPECT_NEAR(separate.samples[separate.samples.size() / 2], 0.5f, 0.05f);
  }
}

TEST_F(AudioRecordingTest, UnwritableSeparateFileFailsTheStart) {
  TempFile video(L"separate_fail.mp4");
  wchar_t dir[MAX_PATH];
  GetTempPathW(MAX_PATH, dir);
  auto device = CreateD3D11Device();
  auto encoder = std::make_unique<MfVideoEncoder>(device, false);
  IAudioSink* sink = encoder.get();
  RecordingSession session(
      WgcCapture::ForPrimaryMonitor(device), std::move(encoder), device, nullptr,
      std::make_unique<AudioRecorder>(std::make_unique<FakeAudioSource>(0.5f)), sink,
      CreateAudioFileWriter(std::wstring(dir) + L"dsr_no_such_directory\\audio.wav"));
  try {
    session.Start({video.path(), 30}, nullptr, nullptr);
    FAIL() << "Start() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath) << e.error().message;
  }
}

TEST_F(AudioRecordingTest, AudioStartFailureFailsTheRecording) {
  TempFile file(L"audio_fail.mp4");
  auto device = CreateD3D11Device();
  auto encoder = std::make_unique<MfVideoEncoder>(device, false);
  IAudioSink* sink = encoder.get();
  RecordingSession session(
      WgcCapture::ForPrimaryMonitor(device), std::move(encoder), device, nullptr,
      std::make_unique<AudioRecorder>(std::make_unique<FakeAudioSource>(
          0.5f, RecorderError{ErrorCode::kAudioUnavailable, "no device", std::nullopt})),
      sink);
  try {
    session.Start({file.path(), 30}, nullptr, nullptr);
    FAIL() << "Start() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kAudioUnavailable);
  }
}

// A white flash of a window and a beep start at the same moment; in the
// file they must be close together.
namespace {

// Time of the first video frame whose center is bright, or -1.
int64_t FindFlashHns(const std::wstring& path) {
  for (const VideoFrameSample& frame : ReadCenterRed(path)) {
    if (frame.center_red > 128) return frame.time_hns;
  }
  return -1;
}

// Onset of the 1 kHz beep, or -1. Other apps may be playing sound: look for
// the tone itself. Its onset is the first 5 ms window with at least half its
// peak level.
int64_t FindBeepHns(const AudioTrack& track) {
  constexpr size_t kWindow = 240;
  const std::vector<float> levels = ToneLevels(track, 1000.0f, kWindow);
  const float peak = levels.empty() ? 0.0f : *std::max_element(levels.begin(), levels.end());
  for (size_t w = 0; w < levels.size() && peak > 0.02f; ++w) {
    if (levels[w] >= peak / 2) {
      return track.first_sample_hns +
             static_cast<int64_t>(w * kWindow) * 10'000'000 / track.sample_rate;
    }
  }
  return -1;
}

}  // namespace

// Records a window with system audio. With |pause|, the recording is paused
// for a while and a beep is played then, which must not be in the file.
// Then the window flashes white while a beep plays; both must be at the
// same time in the file.
class AudioSyncTest : public AudioRecordingTest {
 protected:
  void Run(bool pause) {
    TestWindow window(L"dsr audio sync", 400, 300, RGB(0, 0, 0));
    TempFile file(L"audio_sync.mp4");
    WgcSessionFactory factory(std::make_shared<const Win32MonitorProvider>());
    RecordingOptions options{file.path(), 60, WindowTarget{window.handle()}};
    options.audio = AudioCaptureOptions{true};
    std::unique_ptr<IRecordingSession> session;
    try {
      session = factory.Create(options);
      session->Start(options, nullptr, nullptr);
    } catch (const RecorderErrorException& e) {
      if (e.error().code == ErrorCode::kAudioUnavailable) GTEST_SKIP() << e.error().message;
      throw;
    }
    std::this_thread::sleep_for(1s);
    if (pause) {
      session->Pause();
      PlayTone(300, 0.5f);  // Left out of the file.
      std::this_thread::sleep_for(700ms);
      session->Resume();
      std::this_thread::sleep_for(700ms);
    }
    std::thread beep([] { PlayTone(300, 0.5f); });
    window.SetColor(RGB(255, 255, 255));
    beep.join();
    std::this_thread::sleep_for(500ms);
    const RecordingSummary summary = session->Stop();

    const int64_t flash_hns = FindFlashHns(file.path());
    AudioTrack track;
    ASSERT_TRUE(ReadAudioTrack(file.path(), &track));
    const int64_t beep_hns = FindBeepHns(track);
    ASSERT_GE(flash_hns, 0) << "The flash is not in the video.";
    ASSERT_GE(beep_hns, 0) << "The beep is not in the audio. Is the output device muted?";
    const double offset_ms = (beep_hns - flash_hns) / 10'000.0;
    std::printf("  flash at %.3f s, beep at %.3f s: audio %+.0f ms relative to video\n",
                flash_hns / 1e7, beep_hns / 1e7, offset_ms);
    // Includes the output latency of the beep and one or two frames of
    // composition latency of the flash. A beep from the pause would be
    // found about 700 ms early.
    EXPECT_LT(std::abs(offset_ms), 150.0);
    EXPECT_NEAR(track.duration_hns / 1e7, summary.duration_hns / 1e7, 0.1);
    if (pause) {
      // 1 s + 0.7 s + the beep (~0.4 s) + 0.5 s, without the ~1.1 s pause.
      EXPECT_NEAR(summary.duration_hns / 1e7, 2.6, 0.3);
    }
  }
};

TEST_F(AudioSyncTest, SystemAudioIsInSyncWithVideo) { Run(/*pause=*/false); }

TEST_F(AudioSyncTest, StaysInSyncAfterAPause) { Run(/*pause=*/true); }

}  // namespace test
}  // namespace desktop_screen_recorder
