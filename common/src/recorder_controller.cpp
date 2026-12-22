#include "recorder_controller.h"

#include <string>
#include <utility>

#include "error_from_exception.h"
#include "executor_thread.h"

namespace desktop_screen_recorder {

namespace {

bool IsSupportedFps(uint32_t fps) {
  return fps == 15 || fps == 24 || fps == 30 || fps == 60;
}

std::optional<RecorderError> Validate(const RecordingOptions& options) {
  if (options.output_path.empty()) {
    return RecorderError{ErrorCode::kInvalidOutputPath,
                         "The output path is empty.", std::nullopt};
  }
  if (!IsSupportedFps(options.fps)) {
    return RecorderError{ErrorCode::kInvalidFps,
                         "FPS " + std::to_string(options.fps) +
                             " is not supported. Use 15, 24, 30 or 60.",
                         std::nullopt};
  }
  return std::nullopt;
}

}  // namespace

const char* EndReasonName(EndReason reason) {
  switch (reason) {
    case EndReason::kStopRequested: return "stopRequested";
    case EndReason::kSourceClosed: return "sourceClosed";
  }
  return "stopRequested";
}

const char* RecordingStateName(RecordingState state) {
  switch (state) {
    case RecordingState::kIdle: return "idle";
    case RecordingState::kStarting: return "starting";
    case RecordingState::kRecording: return "recording";
    case RecordingState::kPaused: return "paused";
    case RecordingState::kStopping: return "stopping";
    case RecordingState::kError: return "error";
  }
  return "error";
}

RecorderController::RecorderController(SessionFactory factory, StateListener listener,
                                       FinishedListener on_finished)
    : factory_(std::move(factory)),
      listener_(std::move(listener)),
      on_finished_(std::move(on_finished)),
      executor_(InitializeExecutorThread, UninitializeExecutorThread) {}

RecorderController::~RecorderController() {
  executor_.Post([this] { DiscardSession(); });
  executor_.Shutdown();
}

RecordingState RecorderController::state() const {
  std::lock_guard lock(mutex_);
  return state_;
}

void RecorderController::SetStateLocked(RecordingState state,
                                        const RecorderError* async_error) {
  state_ = state;
  if (listener_) listener_(state, async_error);
}

void RecorderController::Start(RecordingOptions options, StartCallback done) {
  if (auto invalid = Validate(options)) {
    done(std::move(invalid));
    return;
  }

  uint64_t generation = 0;
  {
    std::lock_guard lock(mutex_);
    if (state_ != RecordingState::kIdle && state_ != RecordingState::kError) {
      done(RecorderError{ErrorCode::kAlreadyRecording,
                         "A recording is already in progress.", std::nullopt});
      return;
    }
    generation = ++generation_;
    close_pending_ = false;
    SetStateLocked(RecordingState::kStarting);
  }

  executor_.Post([this, options = std::move(options), done = std::move(done),
                  generation] {
    std::optional<RecorderError> error;
    try {
      auto session = factory_(options);
      session->Start(
          options, [this, generation](const RecorderError& e) { OnSessionError(generation, e); },
          [this, generation] { OnSourceClosed(generation); });
      session_ = std::move(session);
      output_path_ = options.output_path;
      audio_path_.reset();
      if (options.audio && !options.audio->separate_audio_path.empty()) {
        audio_path_ = options.audio->separate_audio_path;
      }
    } catch (...) {
      error = ErrorFromCurrentException(ErrorCode::kCaptureUnavailable);
    }

    {
      std::lock_guard lock(mutex_);
      if (error) {
        // A user who closes the dialog of the system causes no failure.
        SetStateLocked(error->code == ErrorCode::kSelectionCancelled ? RecordingState::kIdle
                                                                     : RecordingState::kError);
      } else if (state_ == RecordingState::kStarting) {
        SetStateLocked(RecordingState::kRecording);
        if (close_pending_) {
          // The source closed while starting: finish right away. Queued
          // behind this task, so Start() still reports success first.
          SetStateLocked(RecordingState::kStopping);
          executor_.Post([this] { FinishSession(EndReason::kSourceClosed); });
        }
      } else {
        // The session failed while starting; OnSessionError already moved
        // to the error state and queued its cleanup.
        error = RecorderError{ErrorCode::kRecordingFailed,
                              "Recording failed right after it started.",
                              std::nullopt};
      }
    }
    done(std::move(error));
  });
}

std::optional<RecorderError> RecorderController::RunWhenIdle(std::function<void()> task) {
  std::lock_guard lock(mutex_);
  if (state_ != RecordingState::kIdle && state_ != RecordingState::kError) {
    return RecorderError{ErrorCode::kAlreadyRecording,
                         "Not available while a recording is in progress.", std::nullopt};
  }
  // Under the lock: a Start() that follows queues its session behind |task|.
  executor_.Post(std::move(task));
  return std::nullopt;
}

void RecorderController::Stop(StopCallback done) {
  {
    std::lock_guard lock(mutex_);
    if (state_ != RecordingState::kRecording && state_ != RecordingState::kPaused) {
      done(RecorderError{ErrorCode::kNotRecording,
                         "There is no active recording.", std::nullopt});
      return;
    }
    SetStateLocked(RecordingState::kStopping);
  }

  executor_.Post([this, done = std::move(done)] {
    done(FinishSession(EndReason::kStopRequested));
  });
}

std::optional<RecorderError> RecorderController::Pause() {
  std::lock_guard lock(mutex_);
  if (state_ != RecordingState::kRecording) {
    return RecorderError{ErrorCode::kNotRecording, "There is no running recording to pause.",
                         std::nullopt};
  }
  SetStateLocked(RecordingState::kPaused);
  // Under the lock: a Stop() or Resume() that follows is queued behind it.
  executor_.Post([this] {
    if (session_) session_->Pause();
  });
  return std::nullopt;
}

std::optional<RecorderError> RecorderController::Resume() {
  std::lock_guard lock(mutex_);
  if (state_ != RecordingState::kPaused) {
    return RecorderError{ErrorCode::kNotPaused, "The recording is not paused.", std::nullopt};
  }
  SetStateLocked(RecordingState::kRecording);
  executor_.Post([this] {
    if (session_) session_->Resume();
  });
  return std::nullopt;
}

std::variant<RecordingResult, RecorderError> RecorderController::FinishSession(
    EndReason reason) {
  std::variant<RecordingResult, RecorderError> outcome;
  try {
    const RecordingSummary summary = session_->Stop();
    outcome = RecordingResult{output_path_, summary.width, summary.height,
                              summary.duration_hns, reason, audio_path_, summary.encoder};
  } catch (...) {
    outcome = ErrorFromCurrentException(ErrorCode::kFinalizationFailed);
  }
  session_.reset();

  const auto* result = std::get_if<RecordingResult>(&outcome);
  {
    std::lock_guard lock(mutex_);
    // A failure after the source closed has no Stop() call to report it to.
    SetStateLocked(result ? RecordingState::kIdle : RecordingState::kError,
                   !result && reason == EndReason::kSourceClosed
                       ? &std::get<RecorderError>(outcome)
                       : nullptr);
  }
  if (result && on_finished_) on_finished_(*result);
  return outcome;
}

void RecorderController::OnSourceClosed(uint64_t generation) {
  {
    std::lock_guard lock(mutex_);
    if (generation != generation_) return;
    if (state_ == RecordingState::kStarting) {
      close_pending_ = true;  // Start() finishes the recording once it is up.
      return;
    }
    // A pending Stop() finalizes it anyway.
    if (state_ != RecordingState::kRecording && state_ != RecordingState::kPaused) return;
    SetStateLocked(RecordingState::kStopping);
  }
  executor_.Post([this] { FinishSession(EndReason::kSourceClosed); });
}

void RecorderController::OnSessionError(uint64_t generation,
                                        const RecorderError& error) {
  {
    std::lock_guard lock(mutex_);
    if (generation != generation_ ||
        (state_ != RecordingState::kStarting && state_ != RecordingState::kRecording &&
         state_ != RecordingState::kPaused)) {
      return;  // A pending Stop() reports it, or the session is gone.
    }
    SetStateLocked(RecordingState::kError, &error);
  }
  // Release the capture, encoder and file without waiting for the app.
  executor_.Post([this] { DiscardSession(); });
}

void RecorderController::DiscardSession() {
  if (!session_) return;
  try {
    session_->Stop();
  } catch (...) {
    // The failure was already reported.
  }
  session_.reset();
}

}  // namespace desktop_screen_recorder
