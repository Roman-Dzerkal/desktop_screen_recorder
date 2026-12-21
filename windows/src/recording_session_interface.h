#ifndef DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_
#define DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_

#include <cstdint>
#include <functional>
#include <string>

#include "recorder_error.h"

namespace desktop_screen_recorder {

struct RecordingOptions {
  std::wstring output_path;
  uint32_t fps;
  // MonitorInfo::id of the display to record; empty for the primary one.
  // Used by the session factory to pick the capture source.
  std::wstring monitor_id;
};

struct RecordingSummary {
  uint32_t width;
  uint32_t height;
  int64_t duration_hns;  // Length of the video timeline.
};

// One recording from start to a finalized file.
class IRecordingSession {
 public:
  using ErrorHandler = std::function<void(const RecorderError&)>;

  virtual ~IRecordingSession() = default;

  // Opens the output and starts recording. |on_error| is called at most once,
  // from a background thread, if recording fails later.
  // Throws RecorderErrorException.
  virtual void Start(const RecordingOptions& options, ErrorHandler on_error) = 0;

  // Stops recording and returns only after the file is complete.
  // Throws RecorderErrorException, including an error that ended the
  // recording early. No handler is invoked after it returns.
  virtual RecordingSummary Stop() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_
