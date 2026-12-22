#include <gtest/gtest.h>

#include <atomic>
#include <future>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>
#include <vector>

#include "src/recorder_controller.h"
#include "test/fake_recording_session.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr auto kPlatformError = static_cast<PlatformErrorCode>(0x80004005);  // E_FAIL

class RecorderControllerTest : public ::testing::Test {
 protected:
  RecorderControllerTest()
      : control_(std::make_shared<FakeSessionControl>()),
        controller_(std::make_unique<RecorderController>(
            FakeFactory(control_),
            [this](RecordingState state, const RecorderError* async_error) {
              std::lock_guard lock(mutex_);
              states_.push_back(state);
              if (async_error) async_errors_.push_back(*async_error);
            },
            [this](const RecordingResult& result) {
              std::lock_guard lock(mutex_);
              finished_.push_back(result);
            })) {}

  std::optional<RecorderError> Start(uint32_t fps = 30,
                                     PlatformString path = DSR_TEXT("C:\\v\\a.mp4")) {
    return Start(RecordingOptions{std::move(path), fps});
  }

  std::optional<RecorderError> Start(RecordingOptions options) {
    std::promise<std::optional<RecorderError>> done;
    controller_->Start(std::move(options),
                       [&done](std::optional<RecorderError> error) {
                         done.set_value(std::move(error));
                       });
    return done.get_future().get();
  }

  std::variant<RecordingResult, RecorderError> Stop() {
    std::promise<std::variant<RecordingResult, RecorderError>> done;
    controller_->Stop([&done](std::variant<RecordingResult, RecorderError> outcome) {
      done.set_value(std::move(outcome));
    });
    return done.get_future().get();
  }

  std::vector<RecordingResult> finished() {
    std::lock_guard lock(mutex_);
    return finished_;
  }

  std::vector<RecordingState> states() {
    std::lock_guard lock(mutex_);
    return states_;
  }

  std::shared_ptr<FakeSessionControl> control_;
  std::mutex mutex_;
  std::vector<RecordingState> states_;
  std::vector<RecorderError> async_errors_;
  std::vector<RecordingResult> finished_;
  std::unique_ptr<RecorderController> controller_;
};

ErrorCode CodeOf(const std::optional<RecorderError>& error) {
  EXPECT_TRUE(error.has_value());
  return error ? error->code : ErrorCode::kRecordingFailed;
}

}  // namespace

TEST_F(RecorderControllerTest, StartThenStopReturnsResultAndGoesThroughStates) {
  EXPECT_EQ(controller_->state(), RecordingState::kIdle);
  EXPECT_FALSE(Start().has_value());
  EXPECT_EQ(controller_->state(), RecordingState::kRecording);

  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  const auto& result = std::get<RecordingResult>(outcome);
  EXPECT_EQ(result.path, DSR_TEXT("C:\\v\\a.mp4"));
  EXPECT_EQ(result.width, 1920u);
  EXPECT_EQ(result.height, 1080u);
  EXPECT_EQ(result.duration_hns, 20'000'000);

  EXPECT_EQ(controller_->state(), RecordingState::kIdle);
  EXPECT_EQ(states(), (std::vector<RecordingState>{
                          RecordingState::kStarting, RecordingState::kRecording,
                          RecordingState::kStopping, RecordingState::kIdle}));
  EXPECT_EQ(control_->stopped, 1);
}

TEST_F(RecorderControllerTest, ResultTellsWhichEncoderWasUsed) {
  control_->summary.encoder = {true, DSR_TEXT("NVIDIA H.264 Encoder MFT")};
  ASSERT_FALSE(Start().has_value());
  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  EXPECT_TRUE(std::get<RecordingResult>(outcome).encoder.hardware);
  EXPECT_EQ(std::get<RecordingResult>(outcome).encoder.name, DSR_TEXT("NVIDIA H.264 Encoder MFT"));
}

TEST_F(RecorderControllerTest, ResultHasTheSeparateAudioPath) {
  RecordingOptions options{DSR_TEXT("C:\\v\\a.mp4"), 30};
  options.audio = AudioCaptureOptions{true, std::nullopt, DSR_TEXT("C:\\v\\a.wav")};
  ASSERT_FALSE(Start(options).has_value());
  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  EXPECT_EQ(std::get<RecordingResult>(outcome).audio_path, std::optional<PlatformString>(DSR_TEXT("C:\\v\\a.wav")));

  // The next recording without a separate file has none.
  ASSERT_FALSE(Start().has_value());
  outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  EXPECT_FALSE(std::get<RecordingResult>(outcome).audio_path.has_value());
}

TEST_F(RecorderControllerTest, InvalidOptionsFailSynchronously) {
  EXPECT_EQ(CodeOf(Start(25)), ErrorCode::kInvalidFps);
  EXPECT_EQ(CodeOf(Start(30, DSR_TEXT(""))), ErrorCode::kInvalidOutputPath);
  EXPECT_EQ(control_->created, 0);
  EXPECT_TRUE(states().empty());
}

TEST_F(RecorderControllerTest, SecondStartIsAlreadyRecording) {
  ASSERT_FALSE(Start().has_value());
  EXPECT_EQ(CodeOf(Start()), ErrorCode::kAlreadyRecording);
  EXPECT_EQ(control_->created, 1);
  EXPECT_EQ(controller_->state(), RecordingState::kRecording);
}

TEST_F(RecorderControllerTest, StopWithoutRecordingIsNotRecording) {
  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecorderError>(outcome));
  EXPECT_EQ(std::get<RecorderError>(outcome).code, ErrorCode::kNotRecording);
}

TEST_F(RecorderControllerTest, StartFailureMovesToErrorAndAllowsRetry) {
  control_->start_error =
      RecorderError{ErrorCode::kCaptureUnavailable, "no capture", kPlatformError};
  const auto error = Start();
  EXPECT_EQ(CodeOf(error), ErrorCode::kCaptureUnavailable);
  EXPECT_EQ(error->hresult, kPlatformError);
  EXPECT_EQ(controller_->state(), RecordingState::kError);

  control_->start_error.reset();
  EXPECT_FALSE(Start().has_value());
  EXPECT_EQ(controller_->state(), RecordingState::kRecording);
}

TEST_F(RecorderControllerTest, FailureWhileRecordingIsReportedAndCleanedUp) {
  ASSERT_FALSE(Start().has_value());
  control_->FailAsync({ErrorCode::kCaptureUnavailable, "monitor gone", std::nullopt});

  EXPECT_EQ(controller_->state(), RecordingState::kError);
  ASSERT_TRUE(WaitUntil([this] { return control_->stopped == 1; }))
      << "Session resources were not released";
  {
    std::lock_guard lock(mutex_);
    ASSERT_EQ(async_errors_.size(), 1u);
    EXPECT_EQ(async_errors_[0].code, ErrorCode::kCaptureUnavailable);
  }

  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecorderError>(outcome));
  EXPECT_EQ(std::get<RecorderError>(outcome).code, ErrorCode::kNotRecording);
  EXPECT_FALSE(Start().has_value()) << "A new recording must be possible";
}

TEST_F(RecorderControllerTest, StopFailureMovesToError) {
  ASSERT_FALSE(Start().has_value());
  control_->stop_error =
      RecorderError{ErrorCode::kFinalizationFailed, "disk full", std::nullopt};
  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecorderError>(outcome));
  EXPECT_EQ(std::get<RecorderError>(outcome).code, ErrorCode::kFinalizationFailed);
  EXPECT_EQ(controller_->state(), RecordingState::kError);
}

TEST_F(RecorderControllerTest, DestructorReleasesActiveSession) {
  ASSERT_FALSE(Start().has_value());
  controller_.reset();
  EXPECT_EQ(control_->stopped, 1);
}

TEST_F(RecorderControllerTest, CancelledSelectionReturnsToIdle) {
  control_->create_error =
      RecorderError{ErrorCode::kSelectionCancelled, "cancelled", std::nullopt};
  const auto error = Start();
  ASSERT_TRUE(error.has_value());
  EXPECT_EQ(error->code, ErrorCode::kSelectionCancelled);
  EXPECT_EQ(states(), (std::vector<RecordingState>{RecordingState::kStarting,
                                                   RecordingState::kIdle}));
  EXPECT_TRUE(async_errors_.empty());
}

TEST_F(RecorderControllerTest, ClosedSourceFinishesTheRecordingNormally) {
  ASSERT_FALSE(Start().has_value());
  control_->CloseSourceAsync();
  ASSERT_TRUE(WaitUntil([&] { return controller_->state() == RecordingState::kIdle; }));

  EXPECT_EQ(states(), (std::vector<RecordingState>{RecordingState::kStarting,
                                                   RecordingState::kRecording,
                                                   RecordingState::kStopping,
                                                   RecordingState::kIdle}));
  EXPECT_EQ(control_->stopped, 1) << "The file must be finalized";
  EXPECT_TRUE(async_errors_.empty());
  const auto results = finished();
  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].end_reason, EndReason::kSourceClosed);
  EXPECT_EQ(results[0].duration_hns, 20'000'000);

  const auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecorderError>(outcome));
  EXPECT_EQ(std::get<RecorderError>(outcome).code, ErrorCode::kNotRecording);
  EXPECT_FALSE(Start().has_value()) << "A new recording must be possible";
}

TEST_F(RecorderControllerTest, PauseAndResumeGoThroughStatesInOrder) {
  ASSERT_FALSE(Start().has_value());
  EXPECT_FALSE(controller_->Pause().has_value());
  EXPECT_EQ(controller_->state(), RecordingState::kPaused);
  EXPECT_FALSE(controller_->Resume().has_value());
  EXPECT_EQ(controller_->state(), RecordingState::kRecording);
  EXPECT_FALSE(controller_->Pause().has_value());

  // A paused recording can be stopped; the session work is in order.
  auto outcome = Stop();
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(outcome));
  EXPECT_EQ(control_->paused, 2);
  EXPECT_EQ(control_->resumed, 1);
  EXPECT_EQ(control_->stopped, 1);
  EXPECT_EQ(states(), (std::vector<RecordingState>{
                          RecordingState::kStarting, RecordingState::kRecording,
                          RecordingState::kPaused, RecordingState::kRecording,
                          RecordingState::kPaused, RecordingState::kStopping,
                          RecordingState::kIdle}));
}

TEST_F(RecorderControllerTest, PauseAndResumeFailInTheWrongState) {
  EXPECT_EQ(controller_->Pause()->code, ErrorCode::kNotRecording);
  EXPECT_EQ(controller_->Resume()->code, ErrorCode::kNotPaused);
  ASSERT_FALSE(Start().has_value());
  EXPECT_EQ(controller_->Resume()->code, ErrorCode::kNotPaused);
  ASSERT_FALSE(controller_->Pause().has_value());
  EXPECT_EQ(controller_->Pause()->code, ErrorCode::kNotRecording);
  EXPECT_TRUE(controller_->RunWhenIdle([] {}).has_value()) << "Paused is not idle";
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(Stop()));
  EXPECT_EQ(controller_->Resume()->code, ErrorCode::kNotPaused);
  EXPECT_EQ(control_->paused, 1);
  EXPECT_EQ(control_->resumed, 0);
}

TEST_F(RecorderControllerTest, ClosedSourceWhilePausedFinishesTheRecording) {
  ASSERT_FALSE(Start().has_value());
  ASSERT_FALSE(controller_->Pause().has_value());
  control_->CloseSourceAsync();
  ASSERT_TRUE(WaitUntil([&] { return controller_->state() == RecordingState::kIdle; }));
  const auto results = finished();
  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].end_reason, EndReason::kSourceClosed);
}

TEST_F(RecorderControllerTest, FailureWhilePausedIsReported) {
  ASSERT_FALSE(Start().has_value());
  ASSERT_FALSE(controller_->Pause().has_value());
  control_->FailAsync({ErrorCode::kCaptureUnavailable, "monitor gone", std::nullopt});
  EXPECT_EQ(controller_->state(), RecordingState::kError);
  ASSERT_TRUE(WaitUntil([this] { return control_->stopped == 1; }));
  std::lock_guard lock(mutex_);
  ASSERT_EQ(async_errors_.size(), 1u);
}

TEST_F(RecorderControllerTest, StopReportsAFinishedRecording) {
  ASSERT_FALSE(Start().has_value());
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(Stop()));
  const auto results = finished();
  ASSERT_EQ(results.size(), 1u);
  EXPECT_EQ(results[0].end_reason, EndReason::kStopRequested);
  EXPECT_EQ(results[0].path, DSR_TEXT("C:\\v\\a.mp4"));
}

TEST_F(RecorderControllerTest, FinalizationFailureAfterCloseIsReportedAsync) {
  ASSERT_FALSE(Start().has_value());
  control_->stop_error = RecorderError{ErrorCode::kFinalizationFailed, "disk full", kPlatformError};
  control_->CloseSourceAsync();
  ASSERT_TRUE(WaitUntil([&] { return controller_->state() == RecordingState::kError; }));
  std::lock_guard lock(mutex_);
  ASSERT_EQ(async_errors_.size(), 1u);
  EXPECT_EQ(async_errors_[0].code, ErrorCode::kFinalizationFailed);
  EXPECT_TRUE(finished_.empty());
}

TEST_F(RecorderControllerTest, CloseAfterStopIsIgnored) {
  ASSERT_FALSE(Start().has_value());
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(Stop()));
  control_->CloseSourceAsync();  // A late event from the old session.
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  EXPECT_EQ(controller_->state(), RecordingState::kIdle);
  EXPECT_EQ(control_->stopped, 1);
  EXPECT_EQ(finished().size(), 1u);
}

TEST_F(RecorderControllerTest, RunWhenIdleRunsTheTaskOnTheSessionThread) {
  std::promise<std::thread::id> ran;
  EXPECT_FALSE(controller_->RunWhenIdle([&ran] { ran.set_value(std::this_thread::get_id()); }));
  EXPECT_NE(ran.get_future().get(), std::this_thread::get_id());
}

TEST_F(RecorderControllerTest, RunWhenIdleFailsWhileRecording) {
  ASSERT_FALSE(Start().has_value());
  bool ran = false;
  EXPECT_EQ(CodeOf(controller_->RunWhenIdle([&ran] { ran = true; })),
            ErrorCode::kAlreadyRecording);
  ASSERT_TRUE(std::holds_alternative<RecordingResult>(Stop()));
  EXPECT_FALSE(ran);
  // Idle again.
  std::promise<void> done;
  EXPECT_FALSE(controller_->RunWhenIdle([&done] { done.set_value(); }));
  done.get_future().get();
}

TEST_F(RecorderControllerTest, RecordingStartedAfterATaskWaitsForIt) {
  std::promise<void> release;
  auto released = release.get_future().share();
  std::atomic<bool> task_done{false};
  ASSERT_FALSE(controller_->RunWhenIdle([released, &task_done] {
    released.wait();
    task_done = true;
  }));
  std::promise<std::optional<RecorderError>> started;
  controller_->Start({DSR_TEXT("C:\\v\\a.mp4"), 30}, [&started](std::optional<RecorderError> error) {
    started.set_value(std::move(error));
  });
  EXPECT_EQ(control_->created.load(), 0);  // Queued behind the task.
  release.set_value();
  EXPECT_FALSE(started.get_future().get().has_value());
  EXPECT_TRUE(task_done);
  EXPECT_EQ(control_->created.load(), 1);
}

}  // namespace test
}  // namespace desktop_screen_recorder
