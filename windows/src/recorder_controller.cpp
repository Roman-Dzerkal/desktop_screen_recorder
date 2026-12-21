#include "recorder_controller.h"

#include <windows.h>
#include <unknwn.h>

#include <winrt/base.h>

#include <exception>
#include <utility>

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

// Converts any exception thrown by session code into a RecorderError.
RecorderError CurrentError(ErrorCode fallback) {
  try {
    throw;
  } catch (const RecorderErrorException& e) {
    return e.error();
  } catch (const winrt::hresult_error& e) {
    return {fallback, winrt::to_string(e.message()), e.code()};
  } catch (const std::exception& e) {
    return {fallback, e.what(), std::nullopt};
  } catch (...) {
    return {fallback, "Unknown native error.", std::nullopt};
  }
}

}  // namespace

const char* RecordingStateName(RecordingState state) {
  switch (state) {
    case RecordingState::kIdle: return "idle";
    case RecordingState::kStarting: return "starting";
    case RecordingState::kRecording: return "recording";
    case RecordingState::kStopping: return "stopping";
    case RecordingState::kError: return "error";
  }
  return "error";
}

RecorderController::RecorderController(SessionFactory factory,
                                       StateListener listener)
    : factory_(std::move(factory)),
      listener_(std::move(listener)),
      // Sessions use WinRT/COM objects from this thread.
      executor_([] { winrt::init_apartment(winrt::apartment_type::multi_threaded); },
                [] { winrt::uninit_apartment(); }) {}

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
    SetStateLocked(RecordingState::kStarting);
  }

  executor_.Post([this, options = std::move(options), done = std::move(done),
                  generation] {
    std::optional<RecorderError> error;
    try {
      auto session = factory_(options);
      session->Start(options, [this, generation](const RecorderError& e) {
        OnSessionError(generation, e);
      });
      session_ = std::move(session);
      output_path_ = options.output_path;
    } catch (...) {
      error = CurrentError(ErrorCode::kCaptureUnavailable);
    }

    {
      std::lock_guard lock(mutex_);
      if (error) {
        SetStateLocked(RecordingState::kError);
      } else if (state_ == RecordingState::kStarting) {
        SetStateLocked(RecordingState::kRecording);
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

void RecorderController::Stop(StopCallback done) {
  {
    std::lock_guard lock(mutex_);
    if (state_ != RecordingState::kRecording) {
      done(RecorderError{ErrorCode::kNotRecording,
                         "There is no active recording.", std::nullopt});
      return;
    }
    SetStateLocked(RecordingState::kStopping);
  }

  executor_.Post([this, done = std::move(done)] {
    std::variant<RecordingResult, RecorderError> outcome;
    try {
      const RecordingSummary summary = session_->Stop();
      outcome = RecordingResult{output_path_, summary.width, summary.height,
                                summary.duration_hns};
    } catch (...) {
      outcome = CurrentError(ErrorCode::kFinalizationFailed);
    }
    session_.reset();

    {
      std::lock_guard lock(mutex_);
      SetStateLocked(std::holds_alternative<RecordingResult>(outcome)
                         ? RecordingState::kIdle
                         : RecordingState::kError);
    }
    done(std::move(outcome));
  });
}

void RecorderController::OnSessionError(uint64_t generation,
                                        const RecorderError& error) {
  {
    std::lock_guard lock(mutex_);
    if (generation != generation_ ||
        (state_ != RecordingState::kStarting &&
         state_ != RecordingState::kRecording)) {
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
