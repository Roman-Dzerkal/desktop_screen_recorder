#ifndef DESKTOP_SCREEN_RECORDER_SCK_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_SCK_SESSION_FACTORY_H_

#include <functional>
#include <memory>
#include <vector>

#include "audio_source.h"

#include "monitor_provider.h"
#include "recording_session_interface.h"
#include "system_picker.h"

namespace desktop_screen_recorder {

// Builds a recording of a capture target: a ScreenCaptureKit stream that
// delivers frames of the video size, VideoToolbox, the audio sources and a
// MacRecordingSession. Runs on the controller's executor thread.
class SckSessionFactory {
 public:
  using AudioSourceFactory = std::function<std::vector<std::unique_ptr<IAudioSource>>(
      const AudioCaptureOptions& options)>;

  SckSessionFactory(std::shared_ptr<const IMonitorProvider> monitors,
                    std::shared_ptr<RememberingPicker> picker, AudioSourceFactory audio);

  // Throws RecorderErrorException: kMonitorNotFound, kWindowNotFound,
  // kInvalidRegion, kCaptureUnavailable (a minimized or hidden window),
  // kSelectionCancelled, kPermissionDenied, kAudioDeviceNotFound,
  // kAudioUnavailable, kInvalidOutputPath (the audio file).
  std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options) const;

 private:
  std::shared_ptr<const IMonitorProvider> monitors_;
  std::shared_ptr<RememberingPicker> picker_;
  AudioSourceFactory audio_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_SESSION_FACTORY_H_
