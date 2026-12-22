#ifndef DESKTOP_SCREEN_RECORDER_RECORDER_CONTROLLER_H_
#define DESKTOP_SCREEN_RECORDER_RECORDER_CONTROLLER_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>

#include "platform_types.h"
#include "recorder_error.h"
#include "recording_session_interface.h"
#include "serial_executor.h"

namespace desktop_screen_recorder {

// Mirrors RecordingState in lib/src/enums/recording_state.dart.
enum class RecordingState { kIdle, kStarting, kRecording, kPaused, kStopping, kError };

// Name sent to Dart. Must match the Dart enum.
const char* RecordingStateName(RecordingState state);

// Mirrors RecordingEndReason in lib/src/enums/recording_end_reason.dart.
enum class EndReason { kStopRequested, kSourceClosed };

// Name sent to Dart. Must match the Dart enum.
const char* EndReasonName(EndReason reason);

struct RecordingResult {
  PlatformString path;
  uint32_t width;
  uint32_t height;
  int64_t duration_hns;
  EndReason end_reason = EndReason::kStopRequested;
  std::optional<PlatformString> audio_path;  // The separate audio file, if any.
  EncoderInfo encoder;  // The H.264 encoder that was used.
};

// Owns the recorder state machine and enforces one session at a time:
//
//   idle/error --Start--> starting --> recording --Stop--> stopping --> idle
//   recording --Pause--> paused --Resume--> recording
//   paused --Stop--> stopping
//
// A failed start or stop, or a failure while recording or paused, moves to
// error; a new recording can be started from there. When the recorded
// monitor or window goes away, the recording finishes on its own: recording
// or paused -> stopping -> idle, with the file finalized. Session work runs
// on a background thread, so callbacks are invoked from background threads.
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
  // Called for every finalized recording, whether stopped by Stop() or
  // because its source was closed, after the state is idle. Not called with
  // the state lock held.
  using FinishedListener = std::function<void(const RecordingResult& result)>;
  using StartCallback = std::function<void(std::optional<RecorderError> error)>;
  using StopCallback =
      std::function<void(std::variant<RecordingResult, RecorderError> outcome)>;

  RecorderController(SessionFactory factory, StateListener listener,
                     FinishedListener on_finished = nullptr);

  // Stops an active recording (best effort) and waits for background work.
  ~RecorderController();

  RecorderController(const RecorderController&) = delete;
  RecorderController& operator=(const RecorderController&) = delete;

  RecordingState state() const;

  // Fails with kInvalidOutputPath, kInvalidFps or kAlreadyRecording
  // synchronously; otherwise completes from a background thread.
  void Start(RecordingOptions options, StartCallback done);

  // Fails with kNotRecording synchronously if nothing is being recorded;
  // a paused recording is stopped too.
  void Stop(StopCallback done);

  // Pauses the recording (state paused). Fails with kNotRecording unless the
  // state is recording. The session is paused on the session thread, in
  // order with Stop().
  std::optional<RecorderError> Pause();
  // Resumes a paused recording. Fails with kNotPaused unless paused.
  std::optional<RecorderError> Resume();

  // Runs |task| on the session thread (on Windows in the multithreaded COM
  // apartment), unless a recording is in progress: then it fails with
  // kAlreadyRecording and |task| is dropped. A recording started later waits
  // until |task| has finished. |task| must not throw.
  std::optional<RecorderError> RunWhenIdle(std::function<void()> task);

 private:
  void SetStateLocked(RecordingState state,
                      const RecorderError* async_error = nullptr);
  void OnSessionError(uint64_t generation, const RecorderError& error);
  void OnSourceClosed(uint64_t generation);
  // Finalizes the session on the executor thread and moves to idle or error.
  std::variant<RecordingResult, RecorderError> FinishSession(EndReason reason);
  void DiscardSession();

  SessionFactory factory_;
  StateListener listener_;
  FinishedListener on_finished_;

  mutable std::mutex mutex_;
  RecordingState state_ = RecordingState::kIdle;
  uint64_t generation_ = 0;  // Identifies the current session's callbacks.
  bool close_pending_ = false;  // The source closed while starting.

  // Touched only on the executor thread.
  std::unique_ptr<IRecordingSession> session_;
  PlatformString output_path_;
  std::optional<PlatformString> audio_path_;

  SerialExecutor executor_;  // Last: destroyed first, joining its thread.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDER_CONTROLLER_H_
