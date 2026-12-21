#ifndef DESKTOP_SCREEN_RECORDER_RECORDER_CONTROLLER_H_
#define DESKTOP_SCREEN_RECORDER_RECORDER_CONTROLLER_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>

#include "recorder_error.h"
#include "recording_session_interface.h"
#include "serial_executor.h"

namespace desktop_screen_recorder {

// Mirrors RecordingState in lib/src/enums/recording_state.dart.
enum class RecordingState { kIdle, kStarting, kRecording, kStopping, kError };

// Name sent to Dart. Must match the Dart enum.
const char* RecordingStateName(RecordingState state);

struct RecordingResult {
  std::wstring path;
  uint32_t width;
  uint32_t height;
  int64_t duration_hns;
};

// Owns the recorder state machine and enforces one session at a time:
//
//   idle/error --Start--> starting --> recording --Stop--> stopping --> idle
//
// A failed start or stop, or a failure while recording, moves to error;
// a new recording can be started from there. Session work runs on a
// background thread, so callbacks are invoked from background threads.
class RecorderController {
 public:
  // Creates the session for the given options. Called on the executor
  // thread; may throw RecorderErrorException (e.g. kMonitorNotFound).
  using SessionFactory =
      std::function<std::unique_ptr<IRecordingSession>(const RecordingOptions& options)>;
  // |async_error| is set only for failures that happen while recording,
  // which no pending Start/Stop call can report. Called with the state lock
  // held: it must not call back into the controller.
  using StateListener =
      std::function<void(RecordingState state, const RecorderError* async_error)>;
  using StartCallback = std::function<void(std::optional<RecorderError> error)>;
  using StopCallback =
      std::function<void(std::variant<RecordingResult, RecorderError> outcome)>;

  RecorderController(SessionFactory factory, StateListener listener);

  // Stops an active recording (best effort) and waits for background work.
  ~RecorderController();

  RecorderController(const RecorderController&) = delete;
  RecorderController& operator=(const RecorderController&) = delete;

  RecordingState state() const;

  // Fails with kInvalidOutputPath, kInvalidFps or kAlreadyRecording
  // synchronously; otherwise completes from a background thread.
  void Start(RecordingOptions options, StartCallback done);

  // Fails with kNotRecording synchronously if nothing is being recorded.
  void Stop(StopCallback done);

 private:
  void SetStateLocked(RecordingState state,
                      const RecorderError* async_error = nullptr);
  void OnSessionError(uint64_t generation, const RecorderError& error);
  void DiscardSession();

  SessionFactory factory_;
  StateListener listener_;

  mutable std::mutex mutex_;
  RecordingState state_ = RecordingState::kIdle;
  uint64_t generation_ = 0;  // Identifies the current session's callbacks.

  // Touched only on the executor thread.
  std::unique_ptr<IRecordingSession> session_;
  std::wstring output_path_;

  SerialExecutor executor_;  // Last: destroyed first, joining its thread.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDER_CONTROLLER_H_
