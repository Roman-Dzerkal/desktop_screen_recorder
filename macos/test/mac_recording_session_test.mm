#include "src/mac_recording_session.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "src/media_time.h"
#include "test/fake_audio_source.h"
#include "test/fake_capture.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

// The tests of LinuxRecordingSession: the timeline rules are the same.
class MacRecordingSessionTest : public ::testing::Test {
 protected:
  std::unique_ptr<MacRecordingSession> Create() {
    return std::make_unique<MacRecordingSession>(std::make_unique<FakeCapture>(&capture_),
                                                 std::make_unique<FakeEncoder>(&encoder_),
                                                 VideoSize{64, 48});
  }

  std::unique_ptr<MacRecordingSession> CreateWithAudio(
      std::unique_ptr<IAudioSource> source, std::unique_ptr<IAudioFileWriter> file = nullptr) {
    return std::make_unique<MacRecordingSession>(
        std::make_unique<FakeCapture>(&capture_), std::make_unique<FakeEncoder>(&encoder_),
        VideoSize{64, 48},
        SessionAudio{std::make_unique<AudioRecorder>(std::move(source)), std::move(file)});
  }

  static RecordingOptions Options(uint32_t fps) {
    RecordingOptions options;
    options.output_path = "video.mp4";
    options.fps = fps;
    return options;
  }

  FakeCaptureControl capture_;
  FakeEncoderControl encoder_;
};

double Seconds(int64_t hns) { return static_cast<double>(hns) / kHnsPerSecond; }

class FakeAudioFile final : public IAudioFileWriter {
 public:
  explicit FakeAudioFile(FakeEncoderControl* control) : control_(control) {}
  void Open(const AudioStreamConfig&) override {
    if (control_->open_error) throw RecorderErrorException(*control_->open_error);
  }
  void WriteAudio(const float*, uint32_t frames, int64_t) override {
    control_->audio_frames += frames;
  }
  void Finalize() override { ++control_->finalized; }

 private:
  FakeEncoderControl* control_;
};

}  // namespace

TEST_F(MacRecordingSessionTest, RecordsAudioAsLongAsTheVideo) {
  FakeEncoderControl file;
  auto session = CreateWithAudio(std::make_unique<FakeAudioSource>(),
                                 std::make_unique<FakeAudioFile>(&file));
  session->Start(Options(50), nullptr, nullptr);
  std::this_thread::sleep_for(300ms);
  session->Pause();
  std::this_thread::sleep_for(300ms);
  session->Resume();
  std::this_thread::sleep_for(200ms);
  const RecordingSummary summary = session->Stop();
  EXPECT_NEAR(Seconds(summary.duration_hns), 0.5, 0.15);
  EXPECT_NEAR(static_cast<double>(encoder_.audio_frames) / 48000, Seconds(summary.duration_hns),
              0.05);
  EXPECT_EQ(file.audio_frames, encoder_.audio_frames);
  EXPECT_EQ(file.finalized, 1);
  EXPECT_EQ(encoder_.finalized, 1);
  ASSERT_TRUE(encoder_.config->audio);
  EXPECT_EQ(encoder_.config->audio->sample_rate, 48000u);
  EXPECT_EQ(encoder_.config->audio->bitrate, 128'000u);
}

TEST_F(MacRecordingSessionTest, AudioFailuresFailTheStart) {
  const auto start_error = [](MacRecordingSession& session) {
    try {
      session.Start(Options(50), nullptr, nullptr);
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
    return ErrorCode::kRecordingFailed;
  };
  EXPECT_EQ(start_error(*CreateWithAudio(std::make_unique<FakeAudioSource>(
                0.5f, RecorderError{ErrorCode::kAudioUnavailable, "", std::nullopt}))),
            ErrorCode::kAudioUnavailable);
  EXPECT_TRUE(capture_.stopped);
  FakeEncoderControl file;
  file.open_error = RecorderError{ErrorCode::kFileAccessDenied, "", std::nullopt};
  EXPECT_EQ(start_error(*CreateWithAudio(std::make_unique<FakeAudioSource>(),
                                         std::make_unique<FakeAudioFile>(&file))),
            ErrorCode::kFileAccessDenied);
}

TEST_F(MacRecordingSessionTest, AVideoWithoutAudioHasNoTrack) {
  auto session = Create();
  session->Start(Options(30), nullptr, nullptr);
  session->Stop();
  EXPECT_FALSE(encoder_.config->audio);
  EXPECT_EQ(encoder_.audio_frames, 0);
}

TEST_F(MacRecordingSessionTest, PassesTheEncoderFlag) {
  RecordingOptions options = Options(30);
  options.hardware_encoder = true;
  auto session = Create();
  session->Start(options, nullptr, nullptr);
  session->Stop();
  EXPECT_TRUE(encoder_.config->hardware);
  EXPECT_EQ(encoder_.config->size.width, 64u);
  EXPECT_EQ(encoder_.config->size.height, 48u);
}

TEST_F(MacRecordingSessionTest, RepeatsTheLastFrameAtAConstantRate) {
  auto session = Create();
  session->Start(Options(50), nullptr, nullptr);
  std::this_thread::sleep_for(500ms);
  const RecordingSummary summary = session->Stop();

  EXPECT_EQ(summary.width, 64u);
  EXPECT_EQ(summary.height, 48u);
  EXPECT_EQ(summary.encoder.name, "fake");
  EXPECT_NEAR(Seconds(summary.duration_hns), 0.5, 0.15);
  EXPECT_EQ(encoder_.config->output_path, "video.mp4");
  EXPECT_EQ(encoder_.config->fps, 50u);
  EXPECT_EQ(encoder_.config->bitrate, BitrateFor(VideoQuality::kMedium, 64, 48, 50));
  EXPECT_EQ(encoder_.finalized, 1);
  EXPECT_GT(capture_.stopped, 0);
  EXPECT_GE(encoder_.frames.size(), 15u);
  EXPECT_EQ(encoder_.frames.front().timestamp, 0);
  EXPECT_EQ(encoder_.frames.back().timestamp + encoder_.frames.back().duration,
            summary.duration_hns);
  for (const auto& frame : encoder_.frames) {
    EXPECT_EQ(frame.timestamp % (kHnsPerSecond / 50), 0);
    EXPECT_EQ(frame.duration, kHnsPerSecond / 50);
  }
}

TEST_F(MacRecordingSessionTest, AnImmediateStopStillWritesAFrame) {
  auto session = Create();
  session->Start(Options(30), nullptr, nullptr);
  EXPECT_GT(session->Stop().duration_hns, 0);
  EXPECT_GE(encoder_.frames.size(), 1u);
}

TEST_F(MacRecordingSessionTest, SkipsFramesWhenTheEncoderIsSlow) {
  encoder_.write_time = 50ms;
  auto session = Create();
  session->Start(Options(60), nullptr, nullptr);
  std::this_thread::sleep_for(600ms);
  const RecordingSummary summary = session->Stop();
  EXPECT_LE(encoder_.frames.size(), 14u);
  EXPECT_NEAR(Seconds(summary.duration_hns), 0.6, 0.15);  // Still in real time.
}

TEST_F(MacRecordingSessionTest, LeavesThePausedTimeOut) {
  auto session = Create();
  session->Start(Options(50), nullptr, nullptr);
  std::this_thread::sleep_for(300ms);
  session->Pause();
  std::this_thread::sleep_for(50ms);
  const size_t before = encoder_.Count();
  std::this_thread::sleep_for(500ms);
  EXPECT_EQ(encoder_.Count(), before);
  session->Resume();
  std::this_thread::sleep_for(300ms);
  EXPECT_NEAR(Seconds(session->Stop().duration_hns), 0.6, 0.15);
  // The first frame after the pause follows on without a gap.
  ASSERT_GT(encoder_.frames.size(), before);
  EXPECT_LE(encoder_.frames[before].timestamp - encoder_.frames[before - 1].timestamp,
            3 * kHnsPerSecond / 50);
}

TEST_F(MacRecordingSessionTest, CanBeStoppedWhilePaused) {
  auto session = Create();
  session->Start(Options(50), nullptr, nullptr);
  session->Pause();
  EXPECT_GT(session->Stop().duration_hns, 0);
  EXPECT_EQ(encoder_.finalized, 1);
}

TEST_F(MacRecordingSessionTest, ReportsACaptureErrorOnce) {
  auto session = Create();
  std::atomic<int> errors = 0;
  session->Start(Options(50), [&](const RecorderError&) { ++errors; }, nullptr);
  capture_.on_error({ErrorCode::kCaptureUnavailable, "gone", std::nullopt});
  capture_.on_error({ErrorCode::kRecordingFailed, "later", std::nullopt});
  EXPECT_EQ(errors, 1);
  try {
    session->Stop();
    FAIL() << "Stop() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kCaptureUnavailable);
  }
  EXPECT_EQ(encoder_.finalized, 1);  // What was recorded is kept.
}

TEST_F(MacRecordingSessionTest, ReportsAnEncoderError) {
  encoder_.write_error = RecorderError{ErrorCode::kRecordingFailed, "disk full", 28};
  auto session = Create();
  std::atomic<int> errors = 0;
  session->Start(Options(50), [&](const RecorderError&) { ++errors; }, nullptr);
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(errors, 1);
  EXPECT_THROW(session->Stop(), RecorderErrorException);
}

TEST_F(MacRecordingSessionTest, AClosedSourceEndsTheVideoNormally) {
  auto session = Create();
  std::atomic<int> closed = 0;
  std::atomic<int> errors = 0;
  session->Start(Options(50), [&](const RecorderError&) { ++errors; }, [&] { ++closed; });
  std::this_thread::sleep_for(100ms);
  capture_.on_closed();
  EXPECT_EQ(closed, 1);
  std::this_thread::sleep_for(50ms);
  const size_t frames = encoder_.Count();
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(encoder_.Count(), frames);
  EXPECT_GT(session->Stop().duration_hns, 0);
  EXPECT_EQ(errors, 0);
}

TEST_F(MacRecordingSessionTest, DoesNotCaptureIfTheEncoderCannotBeOpened) {
  encoder_.open_error = RecorderError{ErrorCode::kEncoderUnavailable, "", std::nullopt};
  EXPECT_THROW(Create()->Start(Options(50), nullptr, nullptr), RecorderErrorException);
  EXPECT_EQ(capture_.started, 0);
}

TEST_F(MacRecordingSessionTest, FailsWithoutAFirstFrame) {
  capture_.deliver_first_frame = false;
  auto session = Create();
  try {
    session->Start(Options(50), nullptr, nullptr);
    FAIL() << "Start() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kCaptureUnavailable);
  }
  EXPECT_GT(capture_.stopped, 0);
}

}  // namespace test
}  // namespace desktop_screen_recorder
