#ifndef DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_
#define DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_

#include <cstdint>
#include <functional>
#include <string>

#include "bitrate_policy.h"
#include "capture_target.h"
#include "resolution_policy.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

struct RecordingOptions {
  std::wstring output_path;
  uint32_t fps;
  // Used by the session factory to set up the capture source; the session
  // itself ignores them.
  // What to record; the primary monitor by default.
  CaptureTarget source;
  bool show_cursor = true;
  bool show_border = true;  // Hiding it is best effort (Windows 11+).
  // Used by the session to pick the encoder bitrate.
  VideoQuality quality = VideoQuality::kMedium;
  // Used by the session factory: upper limit for the video size.
  VideoResolution resolution = VideoResolution::kOriginal;
  // Used by the session factory: try a hardware H.264 encoder before the
  // software one. Off by default because some GPU drivers leak OS handles on
  // every recording.
  bool hardware_encoder = false;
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
