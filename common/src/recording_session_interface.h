#ifndef DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_
#define DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_

#include <cstdint>
#include <functional>
#include <optional>

#include "bitrate_policy.h"
#include "capture_target.h"
#include "encoder_info.h"
#include "platform_types.h"
#include "resolution_policy.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// What audio to record next to the video. Mirrors AudioOptions in
// lib/src/models/audio_options.dart.
// Mirrors MicrophoneSource in lib/src/models/audio_options.dart.
struct MicrophoneOptions {
  PlatformString device_id;  // Empty: the default microphone.
};

struct AudioCaptureOptions {
  bool system_audio = false;  // What the default output device plays.
  std::optional<MicrophoneOptions> microphone;  // Mixed with the system audio.
  // Also write the mixed track to this .m4a (AAC) or .wav (PCM) file; empty:
  // no separate file.
  PlatformString separate_audio_path;
};

struct RecordingOptions {
  PlatformString output_path;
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
  // Used by the session factory: an AAC track if set.
  std::optional<AudioCaptureOptions> audio;
};

struct RecordingSummary {
  uint32_t width;
  uint32_t height;
  int64_t duration_hns;  // Length of the video timeline.
  EncoderInfo encoder;  // The H.264 encoder that was used.
};

// One recording from start to a finalized file.
class IRecordingSession {
 public:
  using ErrorHandler = std::function<void(const RecorderError&)>;
  using ClosedHandler = std::function<void()>;

  virtual ~IRecordingSession() = default;

  // Opens the output and starts recording. From a background thread,
  // |on_error| is called at most once if recording fails later, and
  // |on_source_closed| at most once if the recorded monitor or window goes
  // away. After |on_source_closed| no more frames are written, and Stop()
  // finalizes the file normally. Either handler may be null.
  // Throws RecorderErrorException.
  virtual void Start(const RecordingOptions& options, ErrorHandler on_error,
                     ClosedHandler on_source_closed) = 0;

  // Pauses: no video or audio is written until Resume(), and the paused
  // time is left out of the file. Called only while recording (not paused).
  virtual void Pause() = 0;
  // Resumes a paused recording. Called only while paused.
  virtual void Resume() = 0;

  // Stops recording and returns only after the file is complete.
  // Throws RecorderErrorException, including an error that ended the
  // recording early. No handler is invoked after it returns.
  virtual RecordingSummary Stop() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_INTERFACE_H_
