#ifndef DESKTOP_SCREEN_RECORDER_SESSION_BUILDER_H_
#define DESKTOP_SCREEN_RECORDER_SESSION_BUILDER_H_

#include <functional>
#include <memory>
#include <vector>

#include "audio_source.h"
#include "capture_source.h"
#include "linux_recording_session.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Creates the audio sources of a recording. Throws RecorderErrorException.
using AudioSourceFactory =
    std::function<std::vector<std::unique_ptr<IAudioSource>>(const AudioCaptureOptions&)>;

// Prepares the audio that |options| ask for. Call it before the capture is
// created, which may ask the user: it throws RecorderErrorException, e.g. for
// an unknown microphone.
SessionAudio BuildAudio(const RecordingOptions& options, const AudioSourceFactory& sources);

// A session that records |capture| and |audio| into an H.264/MP4 file.
std::unique_ptr<IRecordingSession> BuildSession(std::unique_ptr<ICaptureSource> capture,
                                                SessionAudio audio,
                                                const RecordingOptions& options);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SESSION_BUILDER_H_
