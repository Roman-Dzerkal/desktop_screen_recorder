#ifndef DESKTOP_SCREEN_RECORDER_LINUX_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_LINUX_SESSION_FACTORY_H_

#include <functional>
#include <memory>
#include <vector>

#include "audio_source.h"
#include "capture_factory.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Creates the audio sources of a recording. Throws RecorderErrorException.
using AudioSourceFactory =
    std::function<std::vector<std::unique_ptr<IAudioSource>>(const AudioCaptureOptions&)>;

// Creates sessions that record a capture, and audio, into an H.264/MP4 file.
class LinuxSessionFactory {
 public:
  LinuxSessionFactory(std::shared_ptr<const ICaptureFactory> captures, AudioSourceFactory audio);

  // Throws RecorderErrorException, e.g. for an unknown source or microphone.
  std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options) const;

 private:
  std::shared_ptr<const ICaptureFactory> captures_;
  AudioSourceFactory audio_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_LINUX_SESSION_FACTORY_H_
